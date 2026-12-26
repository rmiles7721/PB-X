/*
 * pex_msg.cpp - the PEX message base functions, done by ProBoard 2.22's
 *               own message code (src/bbs) exactly as its LOADPEX.CPP
 *               hooks did
 *
 * A PEX's Message record is the 16-bit SDK layout (192 bytes, see
 * PB2_MESSAGE); it is converted to and from the 2.22 Message class
 * around each call.
 *
 * Not here yet: ShowMessage, ReadMarkedMessages, ListMarkedMessages and
 * MsgEd.  They are ProBoard's message reader / editor screens, which need
 * the 2.22 I/O layer (IO.CPP: ANSI/Avatar output, "more" prompts) and
 * the language files to be ported first.
 */
#define Use_MsgBase

#include "pex_host.h"

#include <cstring>

#include "proboard.hpp"
#include "session.hpp"
#include <tswin.hpp>
#include "pbx_dbglog.hpp"
#include "pbx_settings.hpp"
#include "../pb2/pb2_sdk.h"

extern int (*pbx_run_pex)(const char *pexFile, int argc, char *argv[]);

long post_message(char *from, char *to, char *subj, int area, int pvt);
long post_netmail_message(char *from, char *to, char *subj, int area, int zone, int net,
                          int node, int point, bool crash, bool attach, bool kill);

namespace pex {

/* Output from the 2.22 code (ShowMessage, ...) goes to the PexBBS */
class BbsConsole : public PbxConsole
{
public:
   explicit BbsConsole(PexBBS& b) : bbs(b) {}
   void out(const std::string& s) override             { bbs.out(s); }
   void flush() override                               { bbs.flush(); }
   bool keyReady() override                            { return bbs.keyReady(); }
   int  readKey() override                             { return bbs.readKey(); }
   bool carrier() override                             { return bbs.carrier() && !bbs.stopRequested(); }
   void log(int level, const char *text) override      { bbs.log(level, text); }
private:
   PexBBS& bbs;
};

/* The host whose PEX is running now; run_sdkfile() starts the next one
   from it */
static PexHost *currentHost = nullptr;

/* PexBBS for a PEX the BBS itself starts (no PEX running yet): the
   caller's connection is ProBoard's, so this only supplies the rest */

class SessionBBS : public PexBBS
{
public:
   void out(const std::string& s) override  { if(pbx_session_console) pbx_session_console->out(s); }
   void flush() override                    { if(pbx_session_console) pbx_session_console->flush(); }
   bool keyReady() override                 { return pbx_session_console && pbx_session_console->keyReady(); }
   int  readKey() override                  { return pbx_session_console ? pbx_session_console->readKey() : -1; }
   bool carrier() override                  { return pbx_session_console && pbx_session_console->carrier(); }
   void log(int level, const std::string& t) override { LOG(level, (char *)"%s", (char *)t.c_str()); }
   bool cursorPos(int& x, int& y) override  { SCREEN.getPos(x, y); return x > 0 && y > 0; }
   std::string mapPath(const std::string& dos) override
   {
      char buf[4096];
      pbx_host_path(dos.c_str(), buf, sizeof buf);
#ifndef _WIN32
      pbx_resolve_case(buf, sizeof buf);
#endif
      return buf;
   }
   /* MenuFunction(): ProBoard's own menu functions, as LOADPEX did */
   void menuFunction(int func, const std::string& data) override
   {
      if(func < 0 || func >= num_menufunctions || !menufunctions[func]) return;
      std::vector<char> buf(data.begin(), data.end());
      buf.resize(std::max<size_t>(buf.size() + 1, 256), '\0');
      (*menufunctions[func])(buf.data());
      io.flush();
   }
   bool readUser(long recno, uint8_t *rec) override
   {
      _User u;
      if(!u.read(recno)) return false;
      memcpy(rec, static_cast<_User *>(&u), 1331);
      return true;
   }
   void writeUser(const uint8_t *rec) override
   {
      _User u;
      memcpy(static_cast<_User *>(&u), rec, 1331);
      pbx_debug_where = "PEX WriteUser";
      u.write(u.record < 0);
   }
};

/* run_sdkfile() -> here: run the PEX inside the one that's running, or
   as the BBS's own */
int
runInSession(const char *pexFile, int argc, char *argv[])
{
   if(currentHost) return currentHost->runChild(pexFile, argc, argv);

   static SessionBBS sessionBBS;
   PexHost root(sessionBBS);
   root.sysPath    = syspath;
   root.myPath     = pbx_node_workdir_dos.empty() ? std::string(mypath) : pbx_node_workdir_dos;
   root.nodeNumber = node_number;
   root.baud       = int(io.baud);
   root.numUsers   = num_users;
   root.curMenu    = curmenu;
   root.firstName  = user_firstname;
   root.lastCaller = lastcaller.name;
   root.pageReason = page_reason;
   root.trace      = getenv("PBX_PEX_TRACE") != nullptr;   /* debugging: every PEX call on stderr */
   {
      /* or PBX.INI [Debug] PexTrace = <file> (node number added): the trace goes there */
      static bool opened = false;
      PbxSettings st;
      st.load(syspath);
      std::string tf = st.get("Debug", "PexTrace");
      if(!tf.empty())
      {
         if(!opened)
         {
            char host[1024];
            pbx_host_path((tf + "." + std::to_string(node_number)).c_str(), host, sizeof host);
            opened = freopen(pbx_log_folder(syspath, host).c_str(), "a", stderr) != nullptr;
            if(opened) setvbuf(stderr, NULL, _IOLBF, 4096);
         }
         root.trace = opened;
      }
   }
   for(int i = 0; i < num_limits; i++)
      root.limits.insert(root.limits.end(), (uint8_t *)&limit[i], (uint8_t *)&limit[i] + sizeof(limits));
   return root.runChild(pexFile, argc, argv);
}

int
PexHost::runChild(const char *pexFile, int argc, char *argv[])
{
   PexHost inner(bbs);

   memcpy(inner.user,   static_cast<_User *>(&::user),   sizeof inner.user);
   memcpy(inner.config, static_cast<_Config *>(&::cfg),  sizeof inner.config);
   inner.limits     = limits;
   inner.userRecNr  = ::user_recnr;
   inner.numUsers   = numUsers;
   inner.nodeNumber = nodeNumber;
   inner.baud       = baud;
   inner.curMenu    = curMenu;
   inner.firstName  = firstName;
   inner.lastCaller = lastCaller;
   inner.sysPath    = sysPath;
   inner.pageReason = pageReason;
   inner.trace      = trace;
   inner.myPath     = myPath;

   if(!inner.load(bbs.mapPath(pexFile)))
   {
      LOG((char *)"PEX file <%s> : %s", (char *)pexFile, (char *)inner.error().c_str());
      return -2;
   }

   std::vector<std::string> args;
   for(int i = 0; i < argc && i < 10; i++) args.push_back(argv[i] ? argv[i] : "");

   /* a buffer ProBoard passed by address (see pbx_share_with_pex) */
   static_assert(PBX_PEX_SHARED_FARPTR == ((unsigned long)DATA_SEG << 16 | 0x5800), "shared buffer address");
   char *shared = pbx_shared_buf;
   int   sharedSize = pbx_shared_size;
   pbx_shared_buf = nullptr;
   pbx_shared_size = 0;
   if(shared) inner.sharedIn(shared, sharedSize);

   PexHost *outer = currentHost;
   int r = inner.run(args);
   if(trace) fprintf(stderr, "[pex] %s ended: %d (%s) cwd MSGTMP %s\n", pexFile, r, inner.error().c_str(),
                     access("MSGTMP", 0) == 0 ? "exists" : "missing");
   if(shared) inner.sharedOut(shared, sharedSize);
   inner.unload();
   currentHost = outer;

   /* what the inner PEX did to CurUser is ProBoard's user now, and a
      SetUser() picks ProBoard's user record (_LOGIN.PEX logs callers in
      that way) */
   memcpy(static_cast<_User *>(&::user), inner.user, sizeof inner.user);
   ::user_recnr = int(inner.userRecNr);

   if(trace) fprintf(stderr, "[pex] %s returned %d%s%s\n", pexFile, r,
                     inner.error().empty() ? "" : ": ", inner.error().c_str());

   if(inner.sessionEnded) throw PbxExit(0);   /* it hung up: so does this one */
   if(!inner.error().empty())
      LOG((char *)"PEX %s stopped: %s", (char *)pexFile, (char *)inner.error().c_str());

   return r;
}

static BbsConsole *console = nullptr;

void
PexHost::releaseSession()
{
   if(currentHost == this) currentHost = nullptr;
   if(ownsSession)
   {
      try { io.flush(); } catch(...) {}
      pbx_session_console = nullptr;
      delete console;
      console = nullptr;
      ownsSession = false;
   }
}

/* Set up the 2.22 globals once, from this host's Config and paths */
void
PexHost::startSession()
{
   currentHost = this;

   toSession();
   if(!pbx_session_active)
   {
      /* no BBS around us (pexrun): set up ProBoard's session ourselves,
         with the caller's connection being our PexBBS */
      pbx_run_pex = ::pbx_pex_run;
      delete console;
      console = new BbsConsole(bbs);
      pbx_session_console = console;
      ownsSession = true;
      pbx_session_start(sysPath.c_str());
   }
   else
      pbx_normalize_config();

   /* the PEX sees Config as ProBoard had it after readconfig() */
   const uint8_t *c = reinterpret_cast<const uint8_t *>(static_cast<_Config *>(&::cfg));
   memcpy(config, c, sizeof config);
   for(size_t i = 0; i < sizeof config; i++) mem.setb(linear(DATA_SEG, D_CONFIG) + i, c[i]);
}

/* CurUser / Config in emulated memory -> the 2.22 globals */
void
PexHost::toSession()
{
   uint32_t d = linear(DATA_SEG, 0);
   uint8_t *u = reinterpret_cast<uint8_t *>(static_cast<_User *>(&::user));
   uint8_t *c = reinterpret_cast<uint8_t *>(static_cast<_Config *>(&::cfg));
   static_assert(sizeof(_User) == 1331 && sizeof(_Config) == 2000, "2.x record sizes");

   for(size_t i = 0; i < 1331; i++) u[i] = mem.b(d + D_USER + i);
   for(size_t i = 0; i < 2000; i++) c[i] = mem.b(d + D_CONFIG + i);
   ::user_recnr = int(userRecNr);
}

/* ... and back (the 2.22 code may have changed the user) */
void
PexHost::fromSession()
{
   uint32_t d = linear(DATA_SEG, 0);
   const uint8_t *u = reinterpret_cast<const uint8_t *>(static_cast<_User *>(&::user));
   for(size_t i = 0; i < 1331; i++) mem.setb(d + D_USER + i, u[i]);
}

/* PEX Message record <-> 2.22 Message */
void
messageFromPex(Message& m, const void *pp)
{
   const PB2_MESSAGE& p = *static_cast<const PB2_MESSAGE *>(pp);
   m.num  = p.num;
   m.id   = dword(p.id);
   memcpy(m.from, p.from, sizeof m.from);
   memcpy(m.to,   p.to,   sizeof m.to);
   memcpy(m.subj, p.subj, sizeof m.subj);
   m.attr = p.attr;
   for(int i = 0; i < 3; i++)
   {
      m.postDate[i] = p.postDate[i]; m.postTime[i] = p.postTime[i];
      m.recvDate[i] = p.recvDate[i]; m.recvTime[i] = p.recvTime[i];
   }
   m.next = p.next;  m.prev = p.prev;
   m.origZone = p.origZone; m.origNet = p.origNet; m.origNode = p.origNode; m.origPoint = p.origPoint;
   m.destZone = p.destZone; m.destNet = p.destNet; m.destNode = p.destNode; m.destPoint = p.destPoint;
   m.cost = p.cost;
}

static void
toPex(PB2_MESSAGE& p, Message& m, int area)
{
   memset(&p, 0, sizeof p);
   p.num  = int32_t(m.num);
   p.id   = int32_t(m.id);
   memcpy(p.from, m.from, sizeof p.from);
   memcpy(p.to,   m.to,   sizeof p.to);
   memcpy(p.subj, m.subj, sizeof p.subj);
   p.attr = m.attr;
   for(int i = 0; i < 3; i++)
   {
      p.postDate[i] = m.postDate[i]; p.postTime[i] = m.postTime[i];
      p.recvDate[i] = m.recvDate[i]; p.recvTime[i] = m.recvTime[i];
   }
   p.next = int32_t(m.next);  p.prev = int32_t(m.prev);
   p.origZone = int16_t(m.origZone); p.origNet = int16_t(m.origNet);
   p.origNode = int16_t(m.origNode); p.origPoint = int16_t(m.origPoint);
   p.destZone = int16_t(m.destZone); p.destNet = int16_t(m.destNet);
   p.destNode = int16_t(m.destNode); p.destPoint = int16_t(m.destPoint);
   p.cost = int16_t(m.cost);
   p.area = int16_t(area);
}

/* Returns true if 'fn' is a message function (handled or failed; a
   failure sets err) */
bool
PexHost::messageFunction(const std::string& fn)
{
   static const char *const names[] = {
      "ReadMessage", "FirstMessage", "NextMessage", "CreateMessageText",
      "CreateMessageTextString", "DeleteMessage", "PostMessage",
      "PostNetmail", "MarkMessage", "UnMarkAllMessages", "GetLastRead",
      "SetLastRead", "MsgId", "MsgNum", "HighMsg", "NumMsgs", "ReadMsgArea",
      "NumMsgAreas", "WriteMSGTMP", "AppendMSGTMP", nullptr };

   bool known = false;
   for(int i = 0; names[i]; i++) if(fn == names[i]) known = true;
   if(!known) return false;

   /* the 2.22 code works on files relative to ProBoard's directory and
      on the globals; bring them up to date */
   toSession();

   try
   {
      if(fn == "WriteMSGTMP" || fn == "AppendMSGTMP")
      {
         File f;
         bool ok = (fn == "WriteMSGTMP") ? f.open("MSGTMP", fmode_create)
                                         : f.open("MSGTMP", fmode_write | fmode_copen | fmode_append);
         if(ok) f << readStr(argPtr(0)).c_str();
         return true;
      }

      if(fn == "ReadMsgArea")
      {
         MsgArea ma;
         bool r = ma.read(int16_t(arg16(0)));
         if(r) writeBytes(argPtr(2), static_cast<_MsgArea *>(&ma), sizeof(_MsgArea));
         ret16(r ? 1 : 0);
         return true;
      }
      if(fn == "NumMsgAreas") { ret16(uint16_t(MsgArea::highAreaNum())); return true; }

      if(fn == "PostMessage")
      {
         long r = post_message((char *)readStr(argPtr(0)).c_str(), (char *)readStr(argPtr(4)).c_str(),
                               (char *)readStr(argPtr(8)).c_str(), int16_t(arg16(12)), arg16(14) & 0xFF);
         ret16(uint16_t(int(r)));
         return true;
      }
      if(fn == "PostNetmail")
      {
         /* from, to, subj, area, unsigned *address, attach, crash, kill */
         FarPtr ad = argPtr(14);
         long r = post_netmail_message((char *)readStr(argPtr(0)).c_str(), (char *)readStr(argPtr(4)).c_str(),
                                       (char *)readStr(argPtr(8)).c_str(), int16_t(arg16(12)),
                                       int16_t(mem.w(lin(ad))), int16_t(mem.w(lin(ad) + 2)),
                                       int16_t(mem.w(lin(ad) + 4)), int16_t(mem.w(lin(ad) + 6)),
                                       arg16(20) & 0xFF, arg16(18) & 0xFF, arg16(22) & 0xFF);
         ret16(uint16_t(int(r)));
         return true;
      }

      if(fn == "MarkMessage")
      {
         MsgArea ma;
         if(ma.read(int16_t(arg16(0)))) markedmsglist.add(MessageIndex(int16_t(arg16(0)), int32_t(arg32(2))));
         if(trace) fprintf(stderr, "[pex]    MarkMessage(area %d, %ld)\n", int16_t(arg16(0)), long(int32_t(arg32(2))));
         return true;
      }
      if(fn == "UnMarkAllMessages") { markedmsglist.clear(); return true; }

      if(fn == "GetLastRead" || fn == "SetLastRead" || fn == "MsgId" || fn == "MsgNum" ||
         fn == "HighMsg" || fn == "NumMsgs")
      {
         MsgArea ma;
         if(!ma.read(int16_t(arg16(0)))) { if(fn != "SetLastRead") ret32(uint32_t(-1)); return true; }
         long v = 0;
         if(fn == "GetLastRead")      v = ma.lastRead(int32_t(arg32(2)));
         else if(fn == "SetLastRead") { ma.setLastRead(int32_t(arg32(2)), int32_t(arg32(6))); return true; }
         else if(fn == "MsgId")       v = ma.msgId(int32_t(arg32(2)));
         else if(fn == "MsgNum")      v = ma.msgNum(int32_t(arg32(2)));
         else if(fn == "HighMsg")     v = ma.highMsg();
         else                         v = ma.numMsgs();
         ret32(uint32_t(int32_t(v)));
         return true;
      }

      /* the rest take a Message* first */
      FarPtr mp = argPtr(0);
      PB2_MESSAGE pm;
      readBytes(mp, &pm, sizeof pm);

      Message m;
      messageFromPex(m, &pm);
      int area = pm.area;
      bool r = false;

      if(fn == "ReadMessage")
      {
         area = int16_t(arg16(8));
         m.clear();
         m.setArea(area);
         r = m.read(int32_t(arg32(4)));
         area = m.areaNum();
      }
      else if(fn == "FirstMessage")
      {
         /* Message *msg, int area, int order, long first */
         area = int16_t(arg16(4));
         m.clear();
         m.setArea(area);
         r = m.readFirst(READMSG_ALL, int16_t(arg16(6)), int32_t(arg32(8)), (char *)"");
         area = m.areaNum();
      }
      else if(fn == "NextMessage")
      {
         area = int16_t(arg16(4));
         m.setArea(area);
         r = m.readNext(READMSG_ALL, int16_t(arg16(6)), (char *)"");
         area = m.areaNum();
      }
      else if(fn == "CreateMessageText")
      {
         m.setArea(area);
         m.createMsgTextFile((char *)"MSGTMP", FALSE);
      }
      else if(fn == "CreateMessageTextString")
      {
         int max = int16_t(arg16(8));
         m.setArea(area);
         if(max > 0)
         {
            std::vector<char> buf(size_t(max) + 1, '\0');
            m.createMsgTextString(buf.data(), word(max));
            writeStr(argPtr(4), std::string(buf.data()));
            if(trace) fprintf(stderr, "[pex]    text (%d max): %.60s\n", max, buf.data());
         }
      }
      else if(fn == "DeleteMessage")
      {
         m.setArea(area);
         m.remove();
      }

      if(trace)
         fprintf(stderr, "[pex]    %s area %d -> %s #%ld \"%s\"\n", fn.c_str(), area, r ? "TRUE" : "FALSE",
                 long(m.num), m.subj);
      toPex(pm, m, area);
      writeBytes(mp, &pm, sizeof pm);
      ret16(r ? 1 : 0);
      fromSession();
      return true;
   }
   catch(const PbxFatal& e)
   {
      err = std::string("PB-X message code: ") + e.what();
      return true;
   }
   catch(const PbxExit&)
   {
      sessionEnded = true;
      err = "the caller hung up or the session ended";
      return true;
   }
}

} // namespace pex

int
pbx_pex_run(const char *pexFile, int argc, char *argv[])
{
   return pex::runInSession(pexFile, argc, argv);
}
