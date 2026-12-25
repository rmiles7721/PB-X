/*
 * netmail.cpp - PB-X: the netmail area in pbxcfg: list, read, write, reply,
 * delete, send (Internet & FidoNet > FidoNet > Netmail).  pbxtoss does the
 * message base work ("pbxtoss netmail ...", src/ftn/netmailtool.cpp).
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#ifdef _WIN32
#  include <windows.h>
#  undef TRUE
#  undef FALSE
#else
#  include <unistd.h>
#  include <sys/wait.h>
#endif
#include <tswin.hpp>
#include "procfg.hpp"
#include "pbx_platform.h"
#include "netmail.hpp"

typedef std::string S;

/* ------------------------------------------------------ running pbxtoss */

static S
own_dir()
{
   char me[1024] = "";
#ifdef _WIN32
   GetModuleFileNameA(NULL, me, sizeof me);
#else
   ssize_t n = readlink("/proc/self/exe", me, sizeof me - 1);
   me[n > 0 ? n : 0] = 0;
#endif
   S d = me;
   size_t p = d.find_last_of("\\/");
   return p == S::npos ? S(".") : d.substr(0, p);
}

static S
sys_dir()
{
   char h[1024];
   pbx_host_path(syspath, h, sizeof h);
   S d = h;
   while(d.size() > 3 && (d.back() == '\\' || d.back() == '/')) d.pop_back();
   return d;
}

int
run_quiet(const S& prog, const S& args, S& out)
{
   out.clear();
#ifdef _WIN32
   S cmd = "\"" + own_dir() + "\\" + prog + ".exe\" -D\"" + sys_dir() + "\" " + args;
   SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, 1 };
   HANDLE rd = NULL, wr = NULL, nul = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
   if(!CreatePipe(&rd, &wr, &sa, 0)) return -1;
   SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
   STARTUPINFOA si;
   PROCESS_INFORMATION pi;
   memset(&si, 0, sizeof si);
   si.cb = sizeof si;
   si.dwFlags = STARTF_USESTDHANDLES;
   si.hStdInput = nul; si.hStdOutput = wr; si.hStdError = wr;
   std::vector<char> c(cmd.begin(), cmd.end());
   c.push_back(0);
   BOOL ok = CreateProcessA(NULL, c.data(), NULL, NULL, 1, CREATE_NO_WINDOW, NULL, sys_dir().c_str(), &si, &pi);
   CloseHandle(wr);
   if(nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
   if(!ok) { CloseHandle(rd); return -1; }
   char b[2048];
   DWORD n;
   while(ReadFile(rd, b, sizeof b, &n, NULL) && n) out.append(b, n);
   CloseHandle(rd);
   WaitForSingleObject(pi.hProcess, INFINITE);
   DWORD rc = 1;
   GetExitCodeProcess(pi.hProcess, &rc);
   CloseHandle(pi.hThread);
   CloseHandle(pi.hProcess);
   return int(rc);
#else
   S dir = own_dir();
   if(access((dir + "/" + prog).c_str(), X_OK) != 0 && prog == "pbxtoss") dir += "/../ftn";       /* a build folder */
   if(access((dir + "/" + prog).c_str(), X_OK) != 0 && prog == "pbxbink") dir += "/../ftn";
   S cmd = "\"" + dir + "/" + prog + "\" -D\"" + sys_dir() + "\" " + args + " 2>&1 </dev/null";
   FILE *p = popen(cmd.c_str(), "r");
   if(!p) return -1;
   char b[2048];
   size_t n;
   while((n = fread(b, 1, sizeof b, p)) > 0) out.append(b, n);
   int rc = pclose(p);
   return WIFEXITED(rc) ? WEXITSTATUS(rc) : -1;
#endif
}

static S
tmp_file(const char *what)
{
#ifdef _WIN32
   char d[MAX_PATH] = "";
   GetTempPathA(sizeof d, d);
   return S(d) + "pbxcfg" + std::to_string(GetCurrentProcessId()) + what;
#else
   return "/tmp/pbxcfg" + std::to_string(getpid()) + what;
#endif
}

static bool
slurp(const S& path, S& text)
{
   text.clear();
   FILE *f = fopen(path.c_str(), "rb");
   if(!f) return false;
   char b[4096];
   size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) text.append(b, n);
   fclose(f);
   return true;
}

static std::vector<S>
cut(const S& s, char at)
{
   std::vector<S> v(1);
   for(char c : s) if(c == at) v.push_back(""); else v.back() += c;
   return v;
}

static S
trim(S s)
{
   while(!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
   while(!s.empty() && isspace((unsigned char)s[0])) s.erase(0, 1);
   return s;
}

void
note(const char *title, const S& text)
{
   std::vector<S> l;
   for(S x : cut(text, '\n'))
   {
      while(!x.empty() && (x.back() == '\r' || x.back() == ' ')) x.pop_back();
      while(x.size() > 68)
      {
         size_t p = x.rfind(' ', 68);
         if(p == S::npos || p < 20) p = 68;
         l.push_back(x.substr(0, p));
         x = trim(x.substr(p));
      }
      l.push_back(x);
   }
   while(!l.empty() && l.back().empty()) l.pop_back();
   if(l.size() > 16) l.erase(l.begin(), l.end() - 16);
   int h = int(l.size()) + 4, y = (25 - h) / 2;
   Window w(4, y, 76, y + h - 1, 0x3F, SHADOW | BRACKETS, CHISEL_BORDER, 0x3B, NULL, 0x31);
   w.open();
   w.title(title, 0x3E);
   for(size_t i = 0; i < l.size(); i++) w.direct(2, int(i) + 2, 0x3F, l[i].c_str());
   tsw_cursoroff();
   tsw_showfooter("Press a key", BAR_NORM, BAR_HIGH);
   KB.get();
}

static S
why(const S& out)
{
   S r;
   for(const S& l : cut(out, '\n')) if(l.find("warning:") == S::npos && !trim(l).empty()) r += trim(l) + "\n";
   return r;
}

bool
netmail_post(const NetMail& m, S& err)
{
   S f = tmp_file(".in"), out;
   FILE *o = fopen(f.c_str(), "wb");
   if(!o) { err = "can't write " + f; return false; }
   fprintf(o, "To: %s\nAddress: %s\nFrom: %s\nSubj: %s\n", m.to.c_str(), m.addr.c_str(), m.from.c_str(), m.subj.c_str());
   if(m.reply) fprintf(o, "Reply: %ld\n", m.reply);
   if(m.crash) fprintf(o, "Crash: Yes\n");
   fprintf(o, "\n%s", m.text.c_str());
   fclose(o);
   int rc = run_quiet("pbxtoss", "netmail post \"" + f + "\"", out);
   remove(f.c_str());
   err = rc == -1 ? S("pbxtoss can't be started") : why(out);
   return rc == 0;
}

void
netmail_send(const S& address)
{
   tsw_showfooter("Sending ...", BAR_COLOR);
   if(tsw_refresh) tsw_refresh();
   S a, b;
   int rc = run_quiet("pbxtoss", "scan", a);
   if(rc >= 0) rc = run_quiet("pbxbink", address.empty() ? S("poll") : "poll " + address, b);
   note("Sending netmail", why(a) + why(b) + (rc == 0 ? "\nDone." : "\nThe call didn't end well; the mail waits and goes with the next call."));
}

/* ---------------------------------------------------- a small text editor */

enum { ED_COLS = 74 };

/* true = keep the text (F2 / Ctrl-Z) */
static bool
edit_text(const char *title, std::vector<S>& t, bool atEnd)
{
   if(t.empty()) t.push_back("");
   std::vector<S> old = t;
   int x = 0, y = atEnd ? int(t.size()) - 1 : 0, top = 0;
   const int rows = 19;
   Window w(1, 1, 80, 23, 0x1F, NOSAVE * 0 | BRACKETS, CHISEL_BORDER, 0x19, NULL, 0x10);
   w.open();
   w.title(title, 0x1E);
   tsw_cursoron();
   auto wrap = [&](int l)
   {
      while(int(t[size_t(l)].size()) > ED_COLS)
      {
         S& s = t[size_t(l)];
         size_t p = s.rfind(' ', ED_COLS);
         bool space = p != S::npos && p > 0;
         if(!space) p = ED_COLS;
         S rest = s.substr(p + (space ? 1 : 0));
         s.resize(p);
         bool mine = l == y && x > int(p);
         if(mine) { x -= int(p) + (space ? 1 : 0); y++; }
         t.insert(t.begin() + l + 1, rest);
         l++;
      }
   };
   for(;;)
   {
      if(y < top) top = y;
      if(y >= top + rows) top = y - rows + 1;
      for(int i = 0; i < rows; i++)
      {
         S s = size_t(top + i) < t.size() ? t[size_t(top + i)] : S();
         size_t q = s.substr(0, 6).find('>');
         s.resize(76, ' ');
         tsw_maputs(3, 3 + i, q == S::npos ? 0x1F : 0x1B, s.c_str());
      }
      char st[40];
      snprintf(st, sizeof st, " Line %d of %d ", y + 1, int(t.size()));
      tsw_maputs(60, 23, 0x1E, st);
      tsw_showfooter("\x1<F2>\x1 Save   \x1<Ctrl-Y>\x1 Delete line   \x1<Ctrl-V>\x1 Paste   \x1<Esc>\x1 Don't save", BAR_NORM, BAR_HIGH);
      tsw_gotoxy(3 + x, 3 + y - top);
      KEY k = KB.get();
      S& l = t[size_t(y)];
      int len = int(l.size());
      switch(k)
      {
         case KEY_F2: case KEY_CTLZ: tsw_cursoroff(); return true;
         case KEY_NONE:
         case KEY_ESC:
            if(k == KEY_NONE || t == old || ask_confirm((char *)"Throw this text away?")) { tsw_cursoroff(); return false; }
            tsw_cursoron();
            break;
         case KEY_UP:   if(y) y--; break;
         case KEY_DN:   if(y + 1 < int(t.size())) y++; break;
         case KEY_LT:   if(x) x--; else if(y) { y--; x = int(t[size_t(y)].size()); } break;
         case KEY_RT:   if(x < len) x++; else if(y + 1 < int(t.size())) { y++; x = 0; } break;
         case KEY_HOME: x = 0; break;
         case KEY_END:  x = len; break;
         case KEY_PGUP: y = std::max(0, y - rows); break;
         case KEY_PGDN: y = std::min(int(t.size()) - 1, y + rows); break;
         case KEY_CTLY:
            t.erase(t.begin() + y);
            if(t.empty()) t.push_back("");
            if(y >= int(t.size())) y = int(t.size()) - 1;
            x = 0;
            break;
         case KEY_ENT:
         {
            S r = l.substr(size_t(x));
            l.resize(size_t(x));
            t.insert(t.begin() + y + 1, r);
            y++; x = 0;
            break;
         }
         case 8:
            if(x) { l.erase(size_t(x) - 1, 1); x--; }
            else if(y)
            {
               S r = l;
               x = int(t[size_t(y) - 1].size());
               t[size_t(y) - 1] += r;
               t.erase(t.begin() + y);
               y--;
               wrap(y);
            }
            break;
         case KEY_DEL:
            if(x < len) l.erase(size_t(x), 1);
            else if(y + 1 < int(t.size())) { l += t[size_t(y) + 1]; t.erase(t.begin() + y + 1); wrap(y); }
            break;
         case KEY_CTLV:
            for(char c : tsw_clip_get())
            {
               if(c == '\n') { S r = t[size_t(y)].substr(size_t(x)); t[size_t(y)].resize(size_t(x)); t.insert(t.begin() + y + 1, r); y++; x = 0; }
               else if((unsigned char)c >= ' ') { t[size_t(y)].insert(size_t(x), 1, c); x++; wrap(y); }
            }
            break;
         default:
            if(k >= 32 && k < 256) { l.insert(size_t(x), 1, char(k)); x++; wrap(y); }
      }
      if(x > int(t[size_t(y)].size())) x = int(t[size_t(y)].size());
   }
}

/* ------------------------------------------------------------ write, reply */

static bool
write_mail(NetMail m, std::vector<S> text, bool isReply)
{
   char to[36], addr[41], from[36], subj[66];
   snprintf(to, sizeof to, "%s", m.to.c_str());
   snprintf(addr, sizeof addr, "%s", m.addr.c_str());
   snprintf(from, sizeof from, "%s", m.from.c_str());
   snprintf(subj, sizeof subj, "%s", m.subj.c_str());
   byte crash = 0;
   Field f[5];
   memset((void *)f, 0, sizeof f);
   for(int i = 0; i < 4; i++) { f[i].type = FRM_STRING; f[i].x = 14; f[i].y = 2 + i; }
   f[0].value = to;   f[0].len = 35; f[0].width = 36;
   f[1].value = addr; f[1].len = 40; f[1].width = 41;
   f[2].value = from; f[2].len = 35; f[2].width = 36;
   f[3].value = subj; f[3].len = 65; f[3].width = 52;
   f[4].type = FRM_YESNO; f[4].value = &crash; f[4].len = 3; f[4].width = 3; f[4].x = 14; f[4].y = 6;
   static void (*help)(int) = [](int i) {
      static const char *t[] = { "The name of the person there; Sysop when you don't know it", "Zone:net/node, e.g. 1:3634/24 or 21:1/157.2",
                                 "Your name", "The subject; for an area manager your AreaFix password",
                                 "Yes: call that system itself right away" };
      tsw_showfooter((S(t[i]) + "    <F2> Go on").c_str(), BAR_COLOR);
   };
   {
      KEY keys[] = { KEY_F2, 0 };
      FormWindow w(5, 8, 75, 15, 0x3F, SHADOW | BRACKETS, CHISEL_BORDER, 0x3B, NULL, 0x31);
      w.define(f, 5, 0x3E, 0x4E, keys, help);
      w.open();
      w.attrib(0x3F);
      w.title(isReply ? "Reply" : "New netmail", 0x3E);
      w << "\n  To       :\n  Address  :\n  From     :\n  Subject  :\n  Crash    :";
      for(;;)
      {
         tsw_cursoron();
         int r = w.process();
         tsw_cursoroff();
         if(r == ED_ESC) return false;
         if(trim(to).empty() || trim(addr).empty()) { tsw_beep(); continue; }
         break;
      }
   }
   if(!edit_text(isReply ? "Reply" : "New netmail", text, isReply)) return false;
   m.to = trim(to); m.addr = trim(addr); m.from = trim(from); m.subj = trim(subj); m.crash = crash != 0;
   while(!text.empty() && trim(text.back()).empty()) text.pop_back();
   m.text.clear();
   for(const S& l : text) m.text += l + "\n";
   S err;
   if(!netmail_post(m, err)) { note("Netmail", "It isn't saved:\n" + err); return false; }
   if(ask_confirm((char *)"Send it now?")) netmail_send("");
   return true;
}

/* ------------------------------------------------------------------ read */

struct Row { long num; S date, from, faddr, to, taddr, flags, subj; };
static std::vector<Row> g_rows;

static void
rowLine(int i, int x, int y)
{
   const Row& r = g_rows[size_t(i)];
   char b[100];
   snprintf(b, sizeof b, "%-10.10s %-17.17s %-17.17s %-20.20s %-7.7s", r.date.c_str(), r.from.c_str(), r.to.c_str(), r.subj.c_str(), r.flags.c_str());
   tsw_maputs(x + 1, y, r.flags.compare(0, 7, "Waiting") == 0 ? 0x1E : 0x1F, b);
}

/* mail to an area manager has the password as its subject */
static bool
toManager(const S& to)
{
   for(const char *m : { "areafix", "areamgr", "filefix", "sbbsecho", "allfix", "hpt", "echomgr" })
      if(!strncasecmp(to.c_str(), m, strlen(m))) return true;
   return false;
}

static bool
load_rows(S& err)
{
   S f = tmp_file(".lst"), out, text;
   int rc = run_quiet("pbxtoss", "netmail list \"" + f + "\"", out);
   bool ok = rc == 0 && slurp(f, text);
   remove(f.c_str());
   g_rows.clear();
   if(!ok) { err = rc == -1 ? S("pbxtoss can't be started") : why(out); return false; }
   for(const S& l : cut(text, '\n'))
   {
      std::vector<S> v = cut(l, '\t');
      if(v.size() >= 8 && v[6].compare(0, 4, "Read") && toManager(v[4])) v[7] = "(password)";
      if(v.size() >= 8) g_rows.push_back({ atol(v[0].c_str()), v[1], v[2], v[3], v[4], v[5], v[6], v[7] });
   }
   std::reverse(g_rows.begin(), g_rows.end());                   /* the newest first */
   return true;
}

static bool
load_text(long num, std::vector<S>& t)
{
   S f = tmp_file(".msg"), out, text;
   bool ok = run_quiet("pbxtoss", "netmail read " + std::to_string(num) + " \"" + f + "\"", out) == 0 && slurp(f, text);
   remove(f.c_str());
   t.clear();
   if(!ok) return false;
   size_t p = text.find("\n\n");
   for(S l : cut(p == S::npos ? S() : text.substr(p + 2), '\n'))
   {
      while(l.size() > 76)
      {
         size_t q = l.rfind(' ', 76);
         if(q == S::npos || q < 10) q = 76;
         t.push_back(l.substr(0, q));
         l = l.substr(q + (l[q] == ' ' ? 1 : 0));
      }
      t.push_back(l);
   }
   while(!t.empty() && trim(t.back()).empty()) t.pop_back();
   return true;
}

static bool
delete_mail(int i)
{
   if(!ask_confirm((char *)("Delete the netmail from " + g_rows[size_t(i)].from + "?").c_str())) return false;
   S out;
   if(run_quiet("pbxtoss", "netmail delete " + std::to_string(g_rows[size_t(i)].num), out) == 0) return true;
   note("Netmail", "It isn't deleted:\n" + why(out));
   return false;
}

static bool
reply_mail(const Row& r, const std::vector<S>& t)
{
   NetMail m;
   m.to = r.from; m.addr = r.faddr; m.reply = r.num;
   m.from = cfg.sysopname;
   S s = r.subj;
   if(strncasecmp(s.c_str(), "re:", 3)) s = "Re: " + s;
   m.subj = s;
   S ini;
   bool start = true;
   for(char c : r.from) { if(start && isalpha((unsigned char)c)) ini += char(toupper((unsigned char)c)); start = c == ' '; }
   std::vector<S> q;
   for(const S& l : t)
   {
      if(l.compare(0, 3, "---") == 0 || l.compare(0, 11, " * Origin: ") == 0) break;
      if(trim(l).empty()) { q.push_back(""); continue; }
      S x = l.substr(0, 6).find('>') != S::npos ? " " + trim(l) : " " + ini + "> " + l;
      while(x.size() > size_t(ED_COLS))
      {
         size_t p = x.rfind(' ', ED_COLS);
         if(p == S::npos || p < 12) p = ED_COLS;
         q.push_back(x.substr(0, p));
         x = " " + ini + "> " + trim(x.substr(p));
      }
      q.push_back(x);
   }
   q.push_back("");
   q.push_back("");
   return write_mail(m, q, true);
}

/* true = the list changed */
static bool
read_mail(int& i)
{
   bool changed = false;
   for(;;)
   {
      const Row r = g_rows[size_t(i)];
      std::vector<S> t;
      if(!load_text(r.num, t)) { note("Netmail", "This netmail can't be read"); return changed; }
      Window w(1, 1, 80, 23, 0x1F, BRACKETS, CHISEL_BORDER, 0x19, NULL, 0x10);
      w.open();
      w.title(("Netmail " + std::to_string(i + 1) + " of " + std::to_string(g_rows.size())).c_str(), 0x1E);
      char b[100];
      snprintf(b, sizeof b, "From: %-35.35s %-18.18s %s", r.from.c_str(), r.faddr.c_str(), r.date.c_str()); tsw_maputs(3, 2, 0x1B, b);
      snprintf(b, sizeof b, "To  : %-35.35s %-18.18s %s", r.to.c_str(), r.taddr.c_str(), r.flags.c_str());  tsw_maputs(3, 3, 0x1B, b);
      snprintf(b, sizeof b, "Subj: %-70.70s", r.subj.c_str());                                             tsw_maputs(3, 4, 0x1E, b);
      const int rows = 17;
      int top = 0;
      bool next = false;
      while(!next)
      {
         for(int k = 0; k < rows; k++)
         {
            S s = size_t(top + k) < t.size() ? t[size_t(top + k)] : S();
            bool q = s.substr(0, 6).find('>') != S::npos;
            for(char& c : s) if((unsigned char)c < ' ') c = ' ';
            s.resize(76, ' ');
            tsw_maputs(3, 6 + k, q ? 0x1B : 0x1F, s.c_str());
         }
         tsw_cursoroff();
         tsw_showfooter("\x1<R>\x1 Reply  \x1<Del>\x1 Delete  \x1<Left>\x1/\x1<Right>\x1 Newer / older  \x1<Up>\x1/\x1<Down>\x1 Scroll  \x1<Esc>\x1 List", BAR_NORM, BAR_HIGH);
         KEY k = KB.get();
         int last = std::max(0, int(t.size()) - rows);
         switch(k)
         {
            case KEY_NONE: case KEY_ESC: return changed;
            case KEY_UP:   if(top) top--; break;
            case KEY_DN:   if(top < last) top++; break;
            case KEY_PGUP: top = std::max(0, top - rows); break;
            case KEY_PGDN: case ' ': case KEY_ENT: top = std::min(last, top + rows); break;
            case KEY_HOME: top = 0; break;
            case KEY_END:  top = last; break;
            case KEY_LT:   if(i > 0) { i--; next = true; } break;
            case KEY_RT:   if(i + 1 < int(g_rows.size())) { i++; next = true; } break;
            case 'r': case 'R': if(reply_mail(r, t)) return true; break;
            case KEY_DEL: case 'd': case 'D':
               if(delete_mail(i))
               {
                  changed = true;
                  g_rows.erase(g_rows.begin() + i);
                  if(g_rows.empty()) return true;
                  if(i >= int(g_rows.size())) i = int(g_rows.size()) - 1;
                  next = true;
               }
               break;
         }
      }
   }
}

void
netmail_menu()
{
   int at = 0;
   bool load = true;
   KEY hot[] = { KEY_INS, KEY_DEL, KEY_ALTS, KEY_ALTR, 0 };
   for(;;)
   {
      S err;
      if(load && !load_rows(err)) { note("Netmail", err); return; }
      load = false;
      int n = int(g_rows.size());
      if(at >= n) at = n - 1;
      if(at < 0) at = 0;
      SelectWindow sw(n, 0x70, rowLine, 0, NULL, hot);
      sw.open(1, 1, 80, 23, 0x1F, BRACKETS, CHISEL_BORDER, 0x19, NULL, 0x10);
      sw.title("Netmail", 0x1E);
      sw.current = at;
      tsw_showfooter("\x1<Enter>\x1 Read  \x1<Ins>\x1 Write  \x1<AltR>\x1 Reply  \x1<Del>\x1 Delete  \x1<AltS>\x1 Send waiting mail", BAR_NORM, BAR_HIGH);
      int c = sw.process();
      at = sw.current;
      bool on = at >= 0 && at < n;
      if(c == SL_ESC) return;
      if(c == SL_HOTKEY)
      {
         switch(sw.hotkey)
         {
            case KEY_INS: { NetMail m; m.from = cfg.sysopname; load = write_mail(m, {}, false); break; }
            case KEY_DEL: if(on) load = delete_mail(at); break;
            case KEY_ALTS: netmail_send(""); load = true; break;
            case KEY_ALTR:
               if(on)
               {
                  std::vector<S> t;
                  if(load_text(g_rows[size_t(at)].num, t)) load = reply_mail(g_rows[size_t(at)], t);
               }
               break;
         }
         continue;
      }
      if(c >= 0 && c < n) { load = read_mail(c); at = c; }
   }
}
