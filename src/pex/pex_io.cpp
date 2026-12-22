/*
 * pex_io.cpp - the PEX functions for the caller's screen and keyboard,
 *              done by ProBoard 2.22's own I/O code (io.cpp: ANSI and
 *              Avatar colours, "More?" prompts, input fields) exactly
 *              as LOADPEX.CPP's hooks did, plus the message reader /
 *              editor screens that sit on top of it
 */
#define Use_MsgBase

#include "pex_host.h"

#include <cstring>

#include <tswin.hpp>
#include "proboard.hpp"
#include "fossil.hpp"
#include "session.hpp"
#include "../pb2/pb2_sdk.h"

void readmsg(char *);
void qscan_msg(char *);
void edit_message();

namespace pex {

void messageFromPex(Message& m, const void *pex);   /* pex_msg.cpp */

bool
PexHost::ioFunction(const std::string& fn)
{
   static const char *const names[] = {
      "printf", "vprintf", "putchar", "puts", "getchar", "gets",
      "SetColor", "SetFullColor", "GotoXY", "ClrEol",
      "WaitKey", "WaitKeys", "PeekChar", "ScanKey", "Ask", "Input",
      "IO_SendByte", "IO_ReadByte", "IO_Carrier", "IO_ByteReady", "IO_BufEmpty",
      "IO_DTR", "IO_StartBreak", "IO_StopBreak", "IO_SendBlock", "IO_ReadBlock",
      "ExternalInput", "LocalDisplay", "RemoteDisplay",
      "EnableStop", "DisableStop", "Stopped", "InitLineCounter", "LineCounter",
      "ResetInactivity", "AdjustTime", "SuspendTimer", "RestartTimer",
      "TimeLeft", "TimeOnline", "AddTime", "TimeUntilEvent", "ErrorLevel",
      "HangUp", "Log", "ShowHotkeyFile", "ShowHotkeyANSIFile", "RIP", "ShowRIPscrip",
      "ShowMessage", "ReadMarkedMessages", "ListMarkedMessages", "MsgEd",
      nullptr };

   bool known = false;
   for(int i = 0; names[i]; i++) if(fn == names[i]) known = true;
   if(!known) return false;

   toSession();

   try
   {
      if(fn == "printf" || fn == "vprintf")
      {
         uint32_t args = (fn == "printf") ? linear(cpu.s[Cpu::SS], uint16_t(argBase() + 4)) : lin(argPtr(4));
         std::string s = format(readStr(argPtr(0)), args);
         if(s.size() > 255) s.resize(255);          /* ProBoard: char s[256] */
         if(!s.empty()) io << (char *)s.c_str() << char(0xFF);
         ret16(uint16_t(s.size()));
      }
      else if(fn == "putchar")  { io << char(arg16(0)) << char(255); ret16(uint8_t(arg16(0))); }
      else if(fn == "puts")     { std::string s = readStr(argPtr(0)); io << (char *)s.c_str() << (char *)"\n\xFF"; ret16(1); }
      else if(fn == "getchar" || fn == "WaitKey") ret16(io.wait());
      else if(fn == "WaitKeys") { std::string s = readStr(argPtr(0)); ret16(io.wait((char *)s.c_str())); }
      else if(fn == "gets" || fn == "Input")
      {
         int len    = fn == "gets" ? 79 : int16_t(arg16(4));
         int method = fn == "gets" ? READMODE_NOFIELD : int16_t(arg16(6));
         if(len < 0) len = 0;
         std::vector<char> buf(size_t(len) + 2, '\0');
         io.read(buf.data(), len, byte(method));
         writeStr(argPtr(0), buf.data());
         if(fn == "gets") retPtr(argPtr(0));
      }
      else if(fn == "SetColor")     { char s[2] = { char(arg16(0)), 0 }; io << s << char(0xFF); }
      else if(fn == "SetFullColor") { io.fullcolor(byte(arg16(0))); io.flush(); }
      else if(fn == "GotoXY")       { io.move(int16_t(arg16(0)), int16_t(arg16(2))); io.flush(); }
      else if(fn == "ClrEol")       { io.clreol(); io.flush(); }
      else if(fn == "PeekChar")
      {
         /* PEX programs poll this in a loop (editors): rest a moment when
            nothing came, or the node uses a whole CPU core while it waits */
         int k = io.readkey();
         if(!k) pbx_delay(5);
         ret16(k);
      }
      else if(fn == "ScanKey")      ret16(KB.hit() ? KB.get() : 0);
      else if(fn == "Ask")          ret16(io.ask(arg16(0) & 0xFF) ? 1 : 0);

      else if(fn == "IO_SendByte")  ret16(fos_sendnw(io.port, byte(arg16(0))) ? 1 : 0);
      else if(fn == "IO_ReadByte")  ret16(uint16_t(fos_getchnw(io.port)));
      else if(fn == "IO_Carrier")   ret16(fos_carrier(io.port) ? 1 : 0);
      else if(fn == "IO_ByteReady") ret16(fos_byteready(io.port) ? 1 : 0);
      else if(fn == "IO_BufEmpty")  ret16(fos_outputempty(io.port) ? 1 : 0);
      else if(fn == "IO_DTR")       fos_setdtr(io.port, char(arg16(0) & 0xFF));
      else if(fn == "IO_StartBreak") fos_break(io.port, TRUE);
      else if(fn == "IO_StopBreak") fos_break(io.port, FALSE);
      else if(fn == "IO_SendBlock" || fn == "IO_ReadBlock")
      {
         word n = arg16(4);
         std::vector<byte> buf(n ? n : 1);
         if(fn == "IO_SendBlock") { readBytes(argPtr(0), buf.data(), n); ret16(fos_sendblock(io.port, buf.data(), n)); }
         else { word got = fos_readblock(io.port, buf.data(), n); writeBytes(argPtr(0), buf.data(), got); ret16(got); }
      }
      else if(fn == "ExternalInput") ret16(io.external ? 1 : 0);
      else if(fn == "LocalDisplay")  { bool r = io.show_local;  io.show_local  = arg16(0) & 0xFF; ret16(r ? 1 : 0); }
      else if(fn == "RemoteDisplay") { bool r = io.show_remote; io.show_remote = arg16(0) & 0xFF; ret16(r ? 1 : 0); }

      else if(fn == "EnableStop" || fn == "DisableStop") io.enablestop();   /* sic: 2.22 enables for both */
      else if(fn == "Stopped")         ret16(stopped ? 1 : 0);
      else if(fn == "InitLineCounter") linecounter(0);
      else if(fn == "LineCounter")     ret16(linecounter() ? 0 : 1);

      else if(fn == "ResetInactivity") timer.clearinactivity();
      else if(fn == "AdjustTime")      adjust_limits();
      else if(fn == "SuspendTimer")    timer.suspend();
      else if(fn == "RestartTimer")    timer.restart();
      else if(fn == "TimeLeft")        ret16(uint16_t(timer.left()));
      else if(fn == "TimeOnline")      ret16(uint16_t(timer.online()));
      else if(fn == "TimeUntilEvent")  ret16(uint16_t(event_due - timer.online()));
      else if(fn == "ErrorLevel")      ret16(uint16_t(returnvalue));
      else if(fn == "AddTime")
      {
         int minutes = int16_t(arg16(0));
         if(minutes < 0) for(int i = 0; i < -minutes; i++) timer.decrease();
         else            for(int i = 0; i <  minutes; i++) timer.increase();
      }
      else if(fn == "HangUp")
      {
         io.flush();
         exit_proboard();
      }
      else if(fn == "Log")
      {
         std::string s = format(readStr(argPtr(2)), linear(cpu.s[Cpu::SS], uint16_t(argBase() + 6)));
         if(s.size() > 99) s.resize(99);            /* ProBoard: char s[100] */
         LOG(int16_t(arg16(0)), (char *)"%s", (char *)s.c_str());
      }
      else if(fn == "ShowHotkeyFile")
      {
         std::string f = readStr(argPtr(0)), h = readStr(argPtr(4));
         ret16(io.sendfile((char *)f.c_str(), argPtr(4).null() ? NULL : (char *)h.c_str()));
      }
      else if(fn == "ShowHotkeyANSIFile")
      {
         std::string f = readStr(argPtr(0)), h = readStr(argPtr(4));
         ret16(showansasc((char *)f.c_str(), argPtr(4).null() ? NULL : (char *)h.c_str()));
      }

      else if(fn == "RIP")          ret16((rip_detected && !(::user.uFlags & UFLAG_NORIP)) ? 1 : 0);   /* rip_mode */
      else if(fn == "ShowRIPscrip") { std::string f = readStr(argPtr(0)); ret16(show_rip((char *)f.c_str(), FALSE) ? 1 : 0); }

      /* ---- the message reader and editor screens ---- */
      else if(fn == "ReadMarkedMessages")
      {
         if(trace) fprintf(stderr, "[pex]    %d marked\n", markedmsglist.numMarked());
         readmsg((char *)"0 /N");
      }
      else if(fn == "ListMarkedMessages") qscan_msg((char *)"0 /N");
      else if(fn == "MsgEd")              edit_message();
      else if(fn == "ShowMessage")
      {
         PB2_MESSAGE pm;
         readBytes(argPtr(0), &pm, sizeof pm);
         Message m;
         messageFromPex(m, &pm);
         bool ok = m.setArea(pm.area);
         if(trace) fprintf(stderr, "[pex]    ShowMessage area %d (%s) #%ld \"%s\"\n", pm.area, ok ? "ok" : "not found", long(m.num), m.subj);
         m.show();
      }

      io.flush();     /* ProBoard flushed on its own soon after; a PEX may end first */
      fromSession();
   }
   catch(const PbxExit& e)
   {
      sessionEnded = true;
      try { io.flush(); } catch(...) {}
      err = e.level ? "ProBoard ended the session (exit level " + std::to_string(e.level) + ")"
                    : "the caller hung up or the session ended";
   }
   catch(const PbxFatal& e)
   {
      err = std::string("ProBoard fatal error: ") + e.what();
   }
   return true;
}

} // namespace pex
