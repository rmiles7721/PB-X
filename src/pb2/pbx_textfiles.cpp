/*
 * pbx_textfiles.cpp - PB-X: .PBL / .PBM as text (see pbx_textfiles.hpp)
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <sys/stat.h>
#ifdef _WIN32
#  include <sys/utime.h>
#else
#  include <utime.h>
#endif
#include <vector>
#include <string>
#include "pb_lib.hpp"
#include "pbx_textfiles.hpp"
#include "pbx_promptnames.inc"
#include "pbx_themes.hpp"
#include "pbx_newprompts.hpp"
#include "pbx_platform.h"
#include <dirent.h>


static_assert(sizeof(LanguageFile) == 813, "LanguageFile");
static_assert(sizeof(_MenuFile)    == 315, "_MenuFile");
static_assert(sizeof(_MenuItem)    == 514, "_MenuItem");
static_assert(sizeof(PbxMenuPrompts) == 404 && sizeof(PbxMenuPrompts) < sizeof(_MenuItem), "PbxMenuPrompts");

/* ------------------------------------------------------------------ */
/* quoting                                                             */
/* ------------------------------------------------------------------ */

static bool ishex(char c) { return isxdigit((unsigned char)c) != 0; }

static std::string quote(const char *s, size_t n)
{
   std::string o = "\"";
   for(size_t i = 0; i < n; i++)
   {
      unsigned char c = (unsigned char)s[i];
      bool esc = c < 0x20 || c == 0x7F || c == '"'
              || (c == '\\' && i + 3 < n + 1 && i + 1 < n && (s[i+1] == 'x' || s[i+1] == 'X')
                  && i + 3 < n && ishex(s[i+2]) && ishex(s[i+3]));
      if(esc) { char b[8]; snprintf(b, sizeof b, "\\x%02X", c); o += b; }
      else o += char(c);
   }
   return o + "\"";
}
static std::string quote(const char *s) { return quote(s, strlen(s)); }

/* reads a "quoted" field at p; p moves past it */
static bool unquote(const char *&p, std::string& out)
{
   while(*p == ' ' || *p == '\t') p++;
   if(*p != '"') return false;
   p++;
   out.clear();
   while(*p && *p != '"')
   {
      if(p[0] == '\\' && (p[1] == 'x' || p[1] == 'X') && ishex(p[2]) && ishex(p[3]))
      {
         char h[3] = { p[2], p[3], 0 };
         out += char(strtol(h, NULL, 16));
         p += 4;
      }
      else out += *p++;
   }
   if(*p != '"') return false;
   p++;
   return true;
}

static bool getword(const char *&p, std::string& out)
{
   while(*p == ' ' || *p == '\t') p++;
   out.clear();
   while(*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') out += *p++;
   return !out.empty();
}

static void put_cstr(char *dst, size_t size, const std::string& s)
{
   memset(dst, 0, size);
   memcpy(dst, s.data(), s.size() < size - 1 ? s.size() : size - 1);
}

static std::string flags_str(AccessFlags f)
{
   std::string s;
   for(int i = 1; i <= 32; i++)
      if(f.getflag(i)) s += char(i > 26 ? i - 27 + '1' : i - 1 + 'A');
   return s;
}

static bool str_flags(const std::string& s, AccessFlags& f)
{
   f.clearall();
   for(char c : s)
   {
      c = char(toupper((unsigned char)c));
      if(c >= 'A' && c <= 'Z') f.setflag(c - 'A' + 1);
      else if(c >= '1' && c <= '6') f.setflag(c - '1' + 27);
      else if(c != '-') return false;
   }
   return true;
}

static std::string hexbytes(const uint8_t *p, size_t n)
{
   std::string o; char b[4];
   for(size_t i = 0; i < n; i++) { snprintf(b, sizeof b, "%02X", p[i]); o += b; }
   return o;
}
static bool unhex(const std::string& s, uint8_t *p, size_t n)
{
   if(s.size() != n * 2) return false;
   for(size_t i = 0; i < n; i++)
   {
      if(!ishex(s[2*i]) || !ishex(s[2*i+1])) return false;
      char h[3] = { s[2*i], s[2*i+1], 0 };
      p[i] = uint8_t(strtol(h, NULL, 16));
   }
   return true;
}
static bool allzero(const uint8_t *p, size_t n) { for(size_t i = 0; i < n; i++) if(p[i]) return false; return true; }

static bool readall(const char *path, std::vector<uint8_t>& d)
{
   FILE *f = fopen(path, "rb");
   if(!f) return false;
   uint8_t b[8192]; size_t n;
   while((n = fread(b, 1, sizeof b, f)) > 0) d.insert(d.end(), b, b + n);
   fclose(f);
   return true;
}

/* write via a temporary file so a failure leaves the old one */
static bool writeall(const char *path, const std::string& data, std::string& err)
{
   std::string tmp = std::string(path) + ".pbxtmp";
   FILE *f = fopen(tmp.c_str(), "wb");
   if(!f) { err = std::string("can't write ") + path; return false; }
   bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
   ok = (fclose(f) == 0) && ok;
   if(!ok) { remove(tmp.c_str()); err = std::string("can't write ") + path; return false; }
   remove(path);
   if(rename(tmp.c_str(), path)) { err = std::string("can't replace ") + path; return false; }
   return true;
}

static std::vector<std::string> lines_of(const std::vector<uint8_t>& d)
{
   std::vector<std::string> v; std::string cur;
   for(uint8_t c : d)
   {
      if(c == '\n') { if(!cur.empty() && cur.back() == '\r') cur.pop_back(); v.push_back(cur); cur.clear(); }
      else cur += char(c);
   }
   if(!cur.empty()) { if(cur.back() == '\r') cur.pop_back(); v.push_back(cur); }
   return v;
}

/* key = value (value quoted or a word) */
static bool keyvalue(const std::string& line, std::string& key, std::string& val)
{
   size_t eq = line.find('=');
   if(eq == std::string::npos) return false;
   key = line.substr(0, eq);
   while(!key.empty() && isspace((unsigned char)key.back())) key.pop_back();
   size_t a = 0; while(a < key.size() && isspace((unsigned char)key[a])) a++;
   key = key.substr(a);
   const char *p = line.c_str() + eq + 1;
   while(*p == ' ' || *p == '\t') p++;
   if(*p == '"') return unquote(p, val);
   val = p;
   while(!val.empty() && isspace((unsigned char)val.back())) val.pop_back();
   return true;
}

static bool ieq(const std::string& a, const char *b)
{
   size_t n = strlen(b);
   if(a.size() != n) return false;
   for(size_t i = 0; i < n; i++) if(toupper((unsigned char)a[i]) != toupper((unsigned char)b[i])) return false;
   return true;
}

/* ------------------------------------------------------------------ */
/* languages                                                           */
/* ------------------------------------------------------------------ */

bool
pbx_lang_to_text(const char *pbl, const char *txt, std::string& err)
{
   std::vector<uint8_t> d;
   if(!readall(pbl, d) || d.size() < sizeof(LanguageFile) + 2) { err = std::string("can't read ") + pbl; return false; }
   LanguageFile h;
   memcpy(&h, d.data(), sizeof h);
   size_t pos = sizeof h;
   unsigned count = d[pos] | (d[pos+1] << 8);
   pos += 2;

   std::string o;
   o += "; PB-X language file - one line per prompt.  Edit freely: PB-X rebuilds the\r\n";
   o += "; .PBL file from this one when this one is newer (and this one from the .PBL\r\n";
   o += "; when that is newer, e.g. after editing in pbxcfg).\r\n";
   o += ";\r\n";
   o += "; Prompt lines:  number  name  colour  highlight  prompt-colour  flags  \"hotkeys\"  \"text\"\r\n";
   o += ";   colours are PC attributes (0-255).  \\x## = a character by its hex code\r\n";
   o += ";   (control codes, a quote).  The older \\0C colour codes and @..@ / ^..^\r\n";
   o += ";   codes, and PB-X's |## pipe codes, are written as they are.\r\n";
   o += "\r\n[Language]\r\n";
   o += "Name        = " + quote(h.name) + "\r\n";
   o += std::string("Available   = ") + (h.avail ? "Yes" : "No") + "\r\n";
   o += "Level       = " + std::to_string(h.level) + "\r\n";
   o += "Flags       = " + quote(flags_str(h.flags).c_str()) + "\r\n";
   o += "MenuPath    = " + quote(h.menuPath) + "\r\n";
   o += "TextPath    = " + quote(h.txtPath) + "\r\n";
   o += "QuestPath   = " + quote(h.questPath) + "\r\n";
   o += "Copyright   = " + quote(h.copyright) + "\r\n";
   o += "Attrib      = " + std::to_string(h.attrib) + "\r\n";
   o += "FallsBackTo = " + quote(pbx_lang_parent(h)) + "\r\n";
   {
      LanguageFile t = h;
      pbx_set_lang_parent(t, "");
      if(!(h.extra[0] == 'P' && h.extra[1] == 'X'))
      {
         if(!allzero(h.extra, sizeof h.extra)) o += "Extra       = " + hexbytes(h.extra, sizeof h.extra) + "\r\n";
      }
      else
      {
         size_t used = 2 + strlen((const char *)&h.extra[2]) + 1;
         if(used < sizeof h.extra && !allzero(h.extra + used, sizeof h.extra - used))
            o += "Extra       = " + hexbytes(h.extra, sizeof h.extra) + "\r\n";
      }
   }
   o += "\r\n[Prompts]\r\n";

   for(unsigned i = 0; i < count; i++)
   {
      if(pos + 8 > d.size()) { err = "the .PBL file is cut short"; return false; }
      const uint8_t *s = &d[pos];
      unsigned len = s[0] | (s[1] << 8), nh = s[2] | (s[3] << 8);
      pos += 8;
      if(pos + len + nh > d.size()) { err = "the .PBL file is cut short"; return false; }
      const char *text = (const char *)&d[pos];
      const char *keys = (const char *)&d[pos + len];
      pos += len + nh;
      /* the stored length counts a trailing NUL in ProBoard's files */
      size_t tl = len; while(tl && text[tl-1] == 0) tl--;
      size_t kl = nh;  while(kl && keys[kl-1] == 0) kl--;
      if(len == 0 && nh == 0 && s[4] == 0xFF && s[5] == 0xFF && s[6] == 0xFF && s[7] == 0xFF)
         continue;                  /* missing from the .TXT: leave it out again */
      char head[96];
      const char *nm = (int)i < pbx_num_prompt_names && pbx_prompt_names[i][0] ? pbx_prompt_names[i] : "-";
      if((int)i >= pbx_num_prompt_names && pbx_new_prompt(int(i))) nm = pbx_new_prompt(int(i))->name;   /* PB-X's own */
      snprintf(head, sizeof head, "%03u %-30s %3u %3u %3u %3u ", i, nm, s[4], s[5], s[6], s[7]);
      o += head;
      o += quote(keys, kl) + " " + quote(text, tl) + "\r\n";
   }
   return writeall(txt, o, err);
}

bool
pbx_text_to_lang(const char *txt, const char *pbl, std::string& err)
{
   std::vector<uint8_t> d;
   if(!readall(txt, d)) { err = std::string("can't read ") + txt; return false; }
   std::vector<std::string> lines = lines_of(d);

   LanguageFile h;
   memset(&h, 0, sizeof h);
   struct P { unsigned c = 0xFF, hl = 0xFF, pc = 0xFF, fl = 0xFF; std::string keys, text; bool set = false; };   /* PB-X: unset = the "missing" mark */
   std::vector<P> prompts;
   std::string parent;
   int section = 0, ln = 0;

   for(const std::string& l : lines)
   {
      ln++;
      std::string t = l;
      size_t a = 0; while(a < t.size() && isspace((unsigned char)t[a])) a++;
      if(a == t.size() || t[a] == ';') continue;
      if(t[a] == '[')
      {
         section = (t.compare(a, 10, "[Language]") == 0) ? 1 : (t.compare(a, 9, "[Prompts]") == 0) ? 2 : 3;
         continue;
      }
      if(section == 1)
      {
         std::string k, v;
         if(!keyvalue(t, k, v)) { err = "line " + std::to_string(ln) + ": expected Name = value"; return false; }
         if(ieq(k, "Name"))           put_cstr(h.name, sizeof h.name, v);
         else if(ieq(k, "Available")) h.avail = !v.empty() && strchr("YyTt1", v[0]);
         else if(ieq(k, "Level"))     h.level = uint16_t(atoi(v.c_str()));
         else if(ieq(k, "Flags"))     { if(!str_flags(v, h.flags)) { err = "line " + std::to_string(ln) + ": flags are A-Z and 1-6"; return false; } }
         else if(ieq(k, "MenuPath"))  put_cstr(h.menuPath, sizeof h.menuPath, v);
         else if(ieq(k, "TextPath"))  put_cstr(h.txtPath, sizeof h.txtPath, v);
         else if(ieq(k, "QuestPath")) put_cstr(h.questPath, sizeof h.questPath, v);
         else if(ieq(k, "Copyright")) put_cstr(h.copyright, sizeof h.copyright, v);
         else if(ieq(k, "Attrib"))    h.attrib = uint8_t(atoi(v.c_str()));
         else if(ieq(k, "FallsBackTo")) parent = v;
         else if(ieq(k, "Extra"))     { if(!unhex(v, h.extra, sizeof h.extra)) { err = "line " + std::to_string(ln) + ": Extra must be 1000 hex digits"; return false; } }
         else { err = "line " + std::to_string(ln) + ": unknown setting " + k; return false; }
      }
      else if(section == 2)
      {
         const char *p = t.c_str();
         std::string w;
         if(!getword(p, w) || !isdigit((unsigned char)w[0])) { err = "line " + std::to_string(ln) + ": a prompt line starts with its number"; return false; }
         unsigned num = unsigned(atoi(w.c_str()));
         if(num > 2000) { err = "line " + std::to_string(ln) + ": prompt number too big"; return false; }
         std::string name; getword(p, name);
         P pr; unsigned *f[4] = { &pr.c, &pr.hl, &pr.pc, &pr.fl };
         for(int i = 0; i < 4; i++)
         {
            if(!getword(p, w) || !isdigit((unsigned char)w[0]) || atoi(w.c_str()) > 255)
            { err = "line " + std::to_string(ln) + ": expected 4 numbers (colour, highlight, prompt colour, flags) after the name"; return false; }
            *f[i] = unsigned(atoi(w.c_str()));
         }
         if(!unquote(p, pr.keys) || !unquote(p, pr.text))
         { err = "line " + std::to_string(ln) + ": expected \"hotkeys\" \"text\" (both in quotes)"; return false; }
         pr.set = true;
         if(prompts.size() <= num) prompts.resize(num + 1);
         prompts[num] = pr;
      }
   }
   if(!h.name[0]) { err = "no Name in [Language]"; return false; }
   if(!parent.empty()) pbx_set_lang_parent(h, parent.c_str());

   std::string o((const char *)&h, sizeof h);
   unsigned count = unsigned(prompts.size());
   o += char(count & 0xFF); o += char(count >> 8);
   for(unsigned i = 0; i < count; i++)
   {
      const P& pr = prompts[i];
      unsigned len = unsigned(pr.text.size());
      unsigned nh  = unsigned(pr.keys.size());
      uint8_t hd[8] = { uint8_t(len), uint8_t(len >> 8), uint8_t(nh), uint8_t(nh >> 8),
                        uint8_t(pr.c), uint8_t(pr.hl), uint8_t(pr.pc), uint8_t(pr.fl) };
      o.append((const char *)hd, 8);
      o += pr.text;
      o += pr.keys;
   }
   return writeall(pbl, o, err);
}

/* ------------------------------------------------------------------ */
/* menus                                                               */
/* ------------------------------------------------------------------ */

static std::string access_str(const AccessRecord& a)
{
   std::string o;
   char b[64];
   if(a.minLevel || a.maxLevel) { snprintf(b, sizeof b, " level=%u-%u", a.minLevel, a.maxLevel); o += b; }
   AccessFlags f = a.flags, fn = a.flagsNot;
   if(dword(f))  o += " flags=" + flags_str(f);
   if(dword(fn)) o += " notflags=" + flags_str(fn);
   if(a.minAge || a.maxAge) { snprintf(b, sizeof b, " age=%u-%u", a.minAge, a.maxAge); o += b; }
   if(a.sex) { snprintf(b, sizeof b, " sex=%u", a.sex); o += b; }
   if(a.minTimeLeft) { snprintf(b, sizeof b, " timeleft=%u", a.minTimeLeft); o += b; }
   if(a.minTimeOnline) { snprintf(b, sizeof b, " timeonline=%u", a.minTimeOnline); o += b; }
   {
      const uint8_t *tf = (const uint8_t *)&a.timeFrame;
      bool all = true; for(size_t i = 0; i < sizeof a.timeFrame; i++) if(tf[i] != 0xFF) all = false;
      if(!all) o += " timeframe=" + hexbytes(tf, sizeof a.timeFrame);
   }
   if(a.terminals) { snprintf(b, sizeof b, " terminals=%u", a.terminals); o += b; }
   if(a.minSpeed || a.maxSpeed) { snprintf(b, sizeof b, " speed=%lu-%lu", (unsigned long)a.minSpeed, (unsigned long)a.maxSpeed); o += b; }
   {
      if(!allzero(a.nodes, 32)) o += " nodes=" + hexbytes(a.nodes, 32);
   }
   if(!allzero(a.extra, sizeof a.extra)) o += " accessextra=" + hexbytes(a.extra, sizeof a.extra);
   return o;
}

static bool set_access(AccessRecord& a, const std::string& k, const std::string& v)
{
   unsigned long x = 0, y = 0;
   if(ieq(k, "level"))        { if(sscanf(v.c_str(), "%lu-%lu", &x, &y) != 2) return false; a.minLevel = uint16_t(x); a.maxLevel = uint16_t(y); }
   else if(ieq(k, "flags"))   { AccessFlags f; if(!str_flags(v, f)) return false; a.flags = f; }
   else if(ieq(k, "notflags")){ AccessFlags f; if(!str_flags(v, f)) return false; a.flagsNot = f; }
   else if(ieq(k, "age"))     { if(sscanf(v.c_str(), "%lu-%lu", &x, &y) != 2) return false; a.minAge = uint8_t(x); a.maxAge = uint8_t(y); }
   else if(ieq(k, "sex"))       a.sex = uint8_t(atoi(v.c_str()));
   else if(ieq(k, "timeleft"))  a.minTimeLeft = uint16_t(atoi(v.c_str()));
   else if(ieq(k, "timeonline"))a.minTimeOnline = uint16_t(atoi(v.c_str()));
   else if(ieq(k, "timeframe")) return unhex(v, (uint8_t *)&a.timeFrame, sizeof a.timeFrame);
   else if(ieq(k, "terminals")) a.terminals = uint8_t(atoi(v.c_str()));
   else if(ieq(k, "speed"))   { if(sscanf(v.c_str(), "%lu-%lu", &x, &y) != 2) return false; a.minSpeed = uint32_t(x); a.maxSpeed = uint32_t(y); }
   else if(ieq(k, "nodes"))     return unhex(v, a.nodes, 32);
   else if(ieq(k, "accessextra")) return unhex(v, a.extra, sizeof a.extra);
   else return false;
   return true;
}

static std::string key_str(uint8_t k)
{
   if(k > ' ' && k < 0x7F && !strchr("\";#[", k)) return std::string(1, char(k));
   char b[8]; snprintf(b, sizeof b, "#%u", k); return b;
}

bool
pbx_menu_to_text(const char *pbm, const char *txt, std::string& err)
{
   std::vector<uint8_t> d;
   if(!readall(pbm, d) || d.size() < sizeof(_MenuFile)) { err = std::string("can't read ") + pbm; return false; }
   _MenuFile h;
   memcpy(&h, d.data(), sizeof h);
   size_t n = (d.size() - sizeof h) / sizeof(_MenuItem);

   std::string o;
   o += "; PB-X menu - edit freely.  PB-X rebuilds the .PBM file from this one when\r\n";
   o += "; this one is newer (and this one from the .PBM after editing in pbxcfg).\r\n";
   o += ";\r\n";
   o += "; [Menu] Prompt.C40 / Prompt.C132: another prompt for callers narrower than 80\r\n";
   o += "; columns / 132 or wider.  Without them everyone gets Prompt.\r\n";
   o += ";\r\n";
   o += "; Item lines:  key  function  colour  \"data\"  \"text\"  [settings]\r\n";
   o += ";   key: the hotkey, or #n for a key by its code (#1 = runs automatically);\r\n";
   o += ";     up to 8 characters (/SYSOP) for a key that is typed; TIMER = Mystic's timer item\r\n";
   o += ";   settings (only when not the default): attr=n  password=\"..\"\r\n";
   o += ";     level=min-max  flags=ABC  notflags=XYZ  age=min-max  sex=n  timeleft=n\r\n";
   o += ";     timeonline=n  terminals=n  speed=min-max  timeframe=<hex>  nodes=<hex>  extra=<hex>\r\n";
   o += ";     ok=yes / ok=no: only after a Yes / a No to the last function 79 question\r\n";
   o += ";     timer=<seconds> timertype=interval|once|redraw: a TIMER item (runs when the\r\n";
   o += ";       caller has typed nothing for that long at this menu)\r\n";
   o += ";     cols=40 / cols=80: the door works on 40 columns / needs 80 (Commodore callers)\r\n";
   o += ";   [Menu] Keys = Hotkeys (one key acts at once; a key that starts a longer one\r\n";
   o += ";     waits for the rest), Typed (the caller types the key and Enter), Fixed <n>\r\n";
   o += ";     (the key is n characters; acts after n keys or Enter)\r\n";
   o += ";   \\x## = a character by its hex code (control codes, a quote).\r\n";
   o += "\r\n[Menu]\r\n";
   o += "Prompt    = " + quote(h.prompt) + "\r\n";
   {
      PbxMenuPrompts mp;
      size_t end = sizeof h + n * sizeof(_MenuItem);
      if(d.size() > end) mp.load(&d[end], d.size() - end);
      if(mp.c40[0])  o += "Prompt.C40 = " + quote(mp.c40) + "\r\n";
      if(mp.c132[0]) o += "Prompt.C132 = " + quote(mp.c132) + "\r\n";
   }
   o += "Color     = " + std::to_string(h.color) + "\r\n";
   o += "Highlight = " + std::to_string(h.highlight) + "\r\n";
   o += "Attr      = " + std::to_string((unsigned long)h.attr) + "\r\n";
   o += "RIP       = " + quote(h.RIPname) + "\r\n";
   if(h.extra[0] == PBX_MKEYS_TYPED) o += "Keys      = Typed\r\n";
   else if(h.extra[0] == PBX_MKEYS_FIXED) o += "Keys      = Fixed " + std::to_string(unsigned(h.extra[1])) + "\r\n";
   {
      uint8_t ex[sizeof h.extra];
      memcpy(ex, h.extra, sizeof ex);
      if(ex[0] == PBX_MKEYS_TYPED || ex[0] == PBX_MKEYS_FIXED) { ex[0] = 0; ex[1] = 0; }
      if(!allzero(ex, sizeof ex)) o += "Extra     = " + hexbytes(ex, sizeof ex) + "\r\n";
   }
   o += "\r\n[Items]\r\n";
   for(size_t i = 0; i < n; i++)
   {
      _MenuItem it;
      memcpy(&it, &d[sizeof h + i * sizeof it], sizeof it);
      char b[64];
      std::string ks = key_str(it.hotKey);
      if(it.extra[PBX_ITEM_KEY]) { char k[9]; memcpy(k, &it.extra[PBX_ITEM_KEY], 8); k[8] = 0; ks = k; }
      snprintf(b, sizeof b, "%-4s %3u %3u ", ks.c_str(), it.function, it.color);
      o += b;
      o += quote(it.data) + " " + quote(it.text);
      if(it.attr) o += " attr=" + std::to_string((unsigned long)it.attr);
      if(it.password[0]) o += " password=" + quote(it.password);
      o += access_str(it.access);
      {
         /* PB-X: extra[0] = answer condition (ok=yes / ok=no), the rest as hex */
         uint8_t ex[sizeof it.extra];
         memcpy(ex, it.extra, sizeof ex);
         uint8_t okc = ex[0];
         if(okc == 1 || okc == 2) ex[0] = 0;
         unsigned tsecs = pbx_item_timer(it);
         uint8_t ttype = it.extra[PBX_ITEM_TIMERTYPE];
         memset(&ex[PBX_ITEM_KEY], 0, PBX_ITEM_COLS + 1 - PBX_ITEM_KEY);       /* written as the key / timer= */
         if(!allzero(ex, sizeof ex)) o += " extra=" + hexbytes(ex, sizeof ex);
         if(okc == 1) o += " ok=yes";
         else if(okc == 2) o += " ok=no";
         if(tsecs) o += " timer=" + std::to_string(tsecs);
         if(ttype == PBX_TIMER_ONCE) o += " timertype=once";
         else if(ttype == PBX_TIMER_REDRAW) o += " timertype=redraw";
         if(it.extra[PBX_ITEM_COLS]) o += " cols=" + std::to_string(unsigned(it.extra[PBX_ITEM_COLS]));
      }
      o += "\r\n";
   }
   return writeall(txt, o, err);
}

bool
pbx_text_to_menu(const char *txt, const char *pbm, std::string& err)
{
   std::vector<uint8_t> d;
   if(!readall(txt, d)) { err = std::string("can't read ") + txt; return false; }
   std::vector<std::string> lines = lines_of(d);
   _MenuFile h;
   memset(&h, 0, sizeof h);
   PbxMenuPrompts mp;
   std::string items;
   int section = 0, ln = 0;

   for(const std::string& t : lines)
   {
      ln++;
      size_t a = 0; while(a < t.size() && isspace((unsigned char)t[a])) a++;
      if(a == t.size() || t[a] == ';') continue;
      if(t.compare(a, 6, "[Menu]") == 0)  { section = 1; continue; }
      if(t.compare(a, 7, "[Items]") == 0) { section = 2; continue; }
      std::string where = "line " + std::to_string(ln) + ": ";
      if(section == 1)
      {
         std::string k, v;
         if(!keyvalue(t, k, v)) { err = where + "expected Name = value"; return false; }
         if(ieq(k, "Prompt"))         put_cstr(h.prompt, sizeof h.prompt, v);
         else if(ieq(k, "Prompt.C40") || ieq(k, "Prompt.C132"))
         {
            char *to = ieq(k, "Prompt.C40") ? mp.c40 : mp.c132;
            if(v.size() >= sizeof mp.c40) { err = where + k + " is longer than 199 characters"; return false; }
            put_cstr(to, sizeof mp.c40, v);
         }
         else if(ieq(k, "Color"))     h.color = uint8_t(atoi(v.c_str()));
         else if(ieq(k, "Highlight")) h.highlight = uint8_t(atoi(v.c_str()));
         else if(ieq(k, "Attr"))      h.attr = uint32_t(strtoul(v.c_str(), NULL, 10));
         else if(ieq(k, "RIP"))       put_cstr(h.RIPname, sizeof h.RIPname, v);
         else if(ieq(k, "Extra"))     { uint8_t m0 = h.extra[0], m1 = h.extra[1];
                                        if(!unhex(v, h.extra, sizeof h.extra)) { err = where + "Extra must be 200 hex digits"; return false; }
                                        if(m0) { h.extra[0] = m0; h.extra[1] = m1; } }
         else if(ieq(k, "Keys"))      { std::string m = v; int n = 0;
                                        size_t sp = m.find_first_of(" \t");
                                        if(sp != std::string::npos) { n = atoi(m.c_str() + sp); m = m.substr(0, sp); }
                                        if(ieq(m, "Hotkeys")) { h.extra[0] = PBX_MKEYS_HOT; h.extra[1] = 0; }
                                        else if(ieq(m, "Typed")) { h.extra[0] = PBX_MKEYS_TYPED; h.extra[1] = 0; }
                                        else if(ieq(m, "Fixed") && n >= 1 && n <= 8) { h.extra[0] = PBX_MKEYS_FIXED; h.extra[1] = uint8_t(n); }
                                        else { err = where + "Keys = Hotkeys, Typed or Fixed <1-8>"; return false; } }
         else { err = where + "unknown setting " + k; return false; }
      }
      else if(section == 2)
      {
         _MenuItem it;
         memset(&it, 0, sizeof it);
         memset(&it.access.timeFrame, 0xFF, sizeof it.access.timeFrame);
         const char *p = t.c_str();
         std::string w;
         getword(p, w);
         std::string longKey;
         if(w[0] == '#' && w.size() > 1 && isdigit((unsigned char)w[1])) it.hotKey = uint8_t(atoi(w.c_str() + 1));
         else if(w.size() == 1) it.hotKey = uint8_t(w[0]);
         else if(w.size() <= 8) longKey = w;                        /* PB-X: /SYSOP, TIMER */
         else { err = where + "the key is up to 8 characters, or #n"; return false; }
         int timerSecs = -1, timerType = -1, itemCols = -1;
         if(!getword(p, w) || !isdigit((unsigned char)w[0])) { err = where + "expected the function number after the key"; return false; }
         it.function = uint16_t(atoi(w.c_str()));
         if(!getword(p, w) || !isdigit((unsigned char)w[0])) { err = where + "expected the colour after the function"; return false; }
         it.color = uint8_t(atoi(w.c_str()));
         std::string data, text;
         if(!unquote(p, data) || !unquote(p, text)) { err = where + "expected \"data\" \"text\" (both in quotes)"; return false; }
         if(data.size() >= sizeof it.data) { err = where + "data is longer than 159 characters"; return false; }
         if(text.size() >= sizeof it.text) { err = where + "text is longer than 159 characters"; return false; }
         put_cstr(it.data, sizeof it.data, data);
         put_cstr(it.text, sizeof it.text, text);
         bool hasPw = false;
         for(;;)
         {
            while(*p == ' ' || *p == '\t') p++;
            if(!*p) break;
            std::string k;
            while(*p && *p != '=' && *p != ' ') k += *p++;
            if(*p != '=') { err = where + "settings are name=value (" + k + ")"; return false; }
            p++;
            std::string v;
            if(*p == '"') { if(!unquote(p, v)) { err = where + "missing closing quote"; return false; } }
            else getword(p, v);
            if(ieq(k, "attr"))           it.attr = uint32_t(strtoul(v.c_str(), NULL, 10));
            else if(ieq(k, "password"))  { put_cstr(it.password, sizeof it.password, v); hasPw = !v.empty(); }
            else if(ieq(k, "extra"))     { uint8_t keep = it.extra[0];
                                           if(!unhex(v, it.extra, sizeof it.extra)) { err = where + "extra must be 100 hex digits"; return false; }
                                           if(keep == 1 || keep == 2) it.extra[0] = keep; }
            else if(ieq(k, "ok"))        { if(ieq(v, "yes")) it.extra[0] = 1; else if(ieq(v, "no")) it.extra[0] = 2;
                                           else { err = where + "ok must be yes or no"; return false; } }
            else if(ieq(k, "timer"))     timerSecs = atoi(v.c_str());
            else if(ieq(k, "cols"))      { itemCols = atoi(v.c_str());
                                           if(itemCols != 0 && itemCols != 40 && itemCols != 80) { err = where + "cols must be 40 or 80"; return false; } }
            else if(ieq(k, "timertype")) { if(ieq(v, "interval")) timerType = PBX_TIMER_INTERVAL;
                                           else if(ieq(v, "once")) timerType = PBX_TIMER_ONCE;
                                           else if(ieq(v, "redraw")) timerType = PBX_TIMER_REDRAW;
                                           else { err = where + "timertype must be interval, once or redraw"; return false; } }
            else if(!set_access(it.access, k, v)) { err = where + "bad setting " + k + "=" + v; return false; }
         }
         if(hasPw) it.attr |= MENU_PASSWORD;       /* 12-24: a password written in the .MNU without its attr bit was never asked */
         if(!longKey.empty()) pbx_item_set_key(it, longKey.c_str());
         if(timerSecs >= 0) pbx_item_set_timer(it, unsigned(timerSecs > 65535 ? 65535 : timerSecs));
         if(itemCols >= 0) it.extra[PBX_ITEM_COLS] = uint8_t(itemCols);
         if(timerType >= 0) it.extra[PBX_ITEM_TIMERTYPE] = uint8_t(timerType);
         items.append((const char *)&it, sizeof it);
      }
   }
   std::string o((const char *)&h, sizeof h);
   o += items;
   if(mp.any()) { mp.mark(); o.append((const char *)&mp, sizeof mp); }
   return writeall(pbm, o, err);
}

/* ------------------------------------------------------------------ */
/* keeping the pairs in step                                           */
/* ------------------------------------------------------------------ */

static bool mtime(const char *p, time_t& t)
{
   struct stat st;
   if(stat(p, &st)) return false;
   t = st.st_mtime;
   return true;
}

static void set_mtime(const char *p, time_t t)
{
   /* what counts is that stat() gives the same time for both: Windows' own
      summer time conversion can be an hour off, the second round puts that right */
   time_t put = t, got = 0;
   for(int i = 0; i < 2; i++)
   {
#ifdef _WIN32
      struct _utimbuf u = { put, put };
      _utime(p, &u);
#else
      struct utimbuf u = { put, put };
      utime(p, &u);
#endif
      if(!mtime(p, got) || got == t) return;
      put += t - got;
   }
}

typedef bool (*Conv)(const char *, const char *, std::string&);

/* from -> to, and give "to" the time of "from": equal times = in step.  With
   the time of writing, the copy would be the newer one and the next sync would
   convert it back, every pair, every time.  The time is read before the
   conversion, so a change made during it still counts as newer. */
static bool convert(const char *from, const char *to, Conv conv, std::string& err)
{
   time_t t = 0;
   bool have = mtime(from, t);
   if(!conv(from, to, err)) return false;
   if(have) set_mtime(to, t);
   return true;
}

static bool sync(const char *bin, const char *txt, Conv toText, Conv toBin, std::string& err)
{
   time_t tb = 0, tt = 0;
   bool hb = mtime(bin, tb), ht = mtime(txt, tt);
   if(!hb && !ht) { err = std::string("neither ") + bin + " nor " + txt + " exists"; return false; }
   if(ht && (!hb || tt > tb)) return convert(txt, bin, toBin, err);
   if(hb && (!ht || tb > tt)) return convert(bin, txt, toText, err);
   return true;
}

bool pbx_lang_sync(const char *pbl, const char *txt, std::string& err) { return sync(pbl, txt, pbx_lang_to_text, pbx_text_to_lang, err); }
bool pbx_menu_sync(const char *pbm, const char *txt, std::string& err) { return sync(pbm, txt, pbx_menu_to_text, pbx_text_to_menu, err); }
bool pbx_lang_saved(const char *pbl, const char *txt, std::string& err) { return convert(pbl, txt, pbx_lang_to_text, err); }
bool pbx_menu_saved(const char *pbm, const char *txt, std::string& err) { return convert(pbm, txt, pbx_menu_to_text, err); }

std::string
pbx_lang_text_path(const char *sysHostDir, const char *langName)
{
   /* PB-X: <Themes>\NAME\NAME.TXT (PBX.INI [Themes] Folder, default LANG) */
   std::string name = langName;
   for(char& c : name) c = char(toupper((unsigned char)c));
   std::string td = pbx_themes_dir(sysHostDir);
   char h[1024];
   pbx_host_path(td.c_str(), h, sizeof h);
   std::string lang = h;
   while(lang.size() > 1 && (lang.back() == '/' || lang.back() == '\\')) lang.pop_back();
#ifdef _WIN32
   std::string sep = "\\";
#else
   std::string sep = "/";
#endif
   pbx_mkdir(lang.c_str());
   std::string dir = lang + sep + name;
   pbx_mkdir(dir.c_str());
   return dir + sep + name + ".TXT";
}

std::string
pbx_menu_text_path(const char *pbm)
{
   std::string p = pbm;
   size_t dot = p.find_last_of('.');
   size_t sep = p.find_last_of("/\\");
   if(dot != std::string::npos && (sep == std::string::npos || dot > sep)) p = p.substr(0, dot);
   bool lower = !p.empty() && islower((unsigned char)p.back());
   return p + (lower ? ".mnu" : ".MNU");
}

int
pbx_text_sync_menus(const char *hostDir, std::vector<std::string>& errs)
{
   std::string dir = hostDir;
   if(!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
   int n = 0;
   DIR *d = opendir(dir.c_str());
   if(!d) return 0;
   std::vector<std::string> names;
   while(struct dirent *e = readdir(d))
   {
      std::string nm = e->d_name;
      if(nm.size() > 4)
      {
         std::string ext = nm.substr(nm.size() - 4);
         for(char& c : ext) c = char(toupper((unsigned char)c));
         if(ext == ".PBM" || ext == ".MNU") names.push_back(nm);
      }
   }
   closedir(d);
   std::vector<std::string> done;
   for(std::string nm : names)
   {
      std::string stem = nm.substr(0, nm.size() - 4), u = stem;
      for(char& c : u) c = char(toupper((unsigned char)c));
      bool seen = false; for(auto& x : done) if(x == u) seen = true;
      if(seen) continue;
      done.push_back(u);
      std::string pbm = dir + stem + ".PBM", txt;
      for(auto& x : names) { std::string s = x.substr(0, x.size() - 4); for(char& c : s) c = char(toupper((unsigned char)c));
                             std::string ext = x.substr(x.size() - 4); for(char& c : ext) c = char(toupper((unsigned char)c));
                             if(s == u && ext == ".PBM") pbm = dir + x; }
      txt = pbx_menu_text_path(pbm.c_str());
      for(auto& x : names) { std::string s = x.substr(0, x.size() - 4); for(char& c : s) c = char(toupper((unsigned char)c));
                             std::string ext = x.substr(x.size() - 4); for(char& c : ext) c = char(toupper((unsigned char)c));
                             if(s == u && ext == ".MNU") txt = dir + x; }
      std::string err;
      if(!pbx_menu_sync(pbm.c_str(), txt.c_str(), err)) errs.push_back(txt + ": " + err);
      n++;
   }
   return n;
}


void
pbx_text_sync_all(const char *sysHostDir, int& langs, int& menus, std::vector<std::string>& errs)
{
   std::string dir = sysHostDir;
   if(!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
   std::vector<std::string> menuDirs;
   for(const std::string& stem : pbx_lang_names(dir.c_str()))      /* PB-X: themes folder too */
   {
      std::string err;
      char ph[1024];
      pbx_host_path(pbx_lang_pbl(dir.c_str(), stem.c_str()).c_str(), ph, sizeof ph);
      std::string pbl = ph;
      std::string txt = pbx_lang_text_path(dir.c_str(), stem.c_str());
      if(!pbx_lang_sync(pbl.c_str(), txt.c_str(), err)) errs.push_back(txt + ": " + err);
      langs++;
      FILE *f = fopen(pbl.c_str(), "rb");
      LanguageFile h;
      std::string mp;
      if(f && fread(&h, sizeof h, 1, f) == 1) mp = pbx_theme_path(dir.c_str(), stem.c_str(), h.menuPath, "MENUS");
      if(!mp.empty())
      {
         char host[1024];
         pbx_host_path(mp.c_str(), host, sizeof host);
         std::string m = host;
         if(m.back() != '/' && m.back() != '\\') m += '/';
         bool seen = false; for(auto& x : menuDirs) if(x == m) seen = true;
         if(!seen) menuDirs.push_back(m);
      }
      if(f) fclose(f);
   }
   for(auto& m : menuDirs) menus += pbx_text_sync_menus(m.c_str(), errs);
}
