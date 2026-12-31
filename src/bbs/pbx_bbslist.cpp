/*
 * pbx_bbslist.cpp - PB-X: the BBS list (menu function 89), Mystic's BA / BS /
 * BL and bbslist.mps
 *
 *   89 add [name]       BA  add a BBS
 *   89 short [name]     BS  one line each
 *   89 long [name]      BL  every BBS in full (its caller or the sysop can
 *                           delete it; anybody can verify it)
 *   89 search [name]    BL name;search
 *   89 download [name]  bbslist.mps: the list as a text file
 *
 * DATA\<NAME>.BBI (default BBSLIST): Mystic's own file, so a copy of its
 * bbslist.bbi works as it is.  Prompts 495-515.
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <ctime>
#include "proboard.hpp"
#include "pbx_fit.hpp"
#include "pbx_platform.h"
#include "pbx_settings.hpp"
#include "pbx_msgc.hpp"
#include "pbx_codes.hpp"
#include "pbx_browse.hpp"

#pragma pack(push, 1)
struct BbiRec                                /* RECORDS.112 BBSListRec; strings: length byte + text */
{
   uint8_t type;                             /* 0 dial-up, 1 telnet, 2 both */
   char    phone[16], telnet[41], name[31], location[26], sysop[31], baud[7], software[11];
   uint8_t deleted;
   char    addedBy[31];
   int32_t verified;                         /* DOS packed date and time */
   uint8_t res[6];
};
#pragma pack(pop)
static_assert(sizeof(BbiRec) == 206, "BBSListRec");

static std::string pget(const char *p, size_t size)
{
   size_t n = (unsigned char)p[0];
   if(n >= size) n = size - 1;
   return std::string(p + 1, n);
}
template<size_t N> static std::string pget(const char (&p)[N]) { return pget(p, N); }
template<size_t N> static void pset(char (&p)[N], const std::string& s)
{
   memset(p, 0, N);
   size_t n = s.size() < N ? s.size() : N - 1;
   p[0] = char(n);
   memcpy(p + 1, s.data(), n);
}
static std::string trim(const std::string& s)
{
   size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
   return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
static std::string lower(std::string s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

static int32_t dos_now()
{
   time_t t = time(NULL);
   struct tm *m = localtime(&t);
   return int32_t(uint32_t((m->tm_year - 80) << 25 | (m->tm_mon + 1) << 21 | m->tm_mday << 16 | m->tm_hour << 11 | m->tm_min << 5 | m->tm_sec / 2));
}
static std::string dos_date(int32_t v)
{
   uint32_t u = uint32_t(v);
   int mo = u >> 21 & 15, d = u >> 16 & 31;
   if(mo < 1 || mo > 12 || d < 1) return "";
   char b[24];
   snprintf(b, sizeof b, "%02d %s %d", d, months_short[mo], int(u >> 25) + 1980);
   return b;
}

static std::string list_file(std::string name)
{
   for(char& c : name) if(!isalnum((unsigned char)c) && c != '_' && c != '-') c = '_';
   for(char& c : name) c = char(toupper((unsigned char)c));
   name += ".BBI";
   const char *dd = pbx_data_dir();
   char h[1024];
   if(dd) snprintf(h, sizeof h, "%s%s", dd, name.c_str());
   else pbx_host_path(FileName(syspath, (char *)name.c_str()), h, sizeof h);
#ifndef _WIN32
   pbx_resolve_case(h, sizeof h);
#endif
   return h;
}

static std::vector<BbiRec> load(const std::string& file)
{
   std::vector<BbiRec> v;
   if(FILE *f = fopen(file.c_str(), "rb"))
   {
      BbiRec r;
      while(fread(&r, sizeof r, 1, f) == 1) v.push_back(r);
      fclose(f);
   }
   return v;
}

static bool put(const std::string& file, size_t at, const BbiRec& r)
{
   FILE *f = fopen(file.c_str(), "r+b");
   if(!f) f = fopen(file.c_str(), "w+b");
   if(!f) { LOG(1, "BBS list: can't write %.150s", file.c_str()); return false; }
   fseek(f, long(at * sizeof r), SEEK_SET);
   bool ok = fwrite(&r, sizeof r, 1, f) == 1;
   if(fclose(f)) ok = false;
   return ok;
}

static std::string type_name(int t)          /* prompt 515: "Dialup,Telnet,Both" */
{
   std::string s = (char *)S_BL_TYPES;
   for(int i = 0; i < t; i++) { size_t c = s.find(','); if(c == std::string::npos) return ""; s = s.substr(c + 1); }
   return s.substr(0, s.find(','));
}

static void info(const BbiRec& r)
{
   pbx_mc_info({ pget(r.name), type_name(r.type), pget(r.telnet), pget(r.software), pget(r.location),
                 pget(r.sysop), pget(r.baud), pget(r.addedBy), pget(r.phone), dos_date(r.verified) });
}

static void add(const std::string& file)
{
   BbiRec r;
   memset(&r, 0, sizeof r);
   io << "\r\n";
   std::string s = trim(pbx_mc_ask(S_BL_ASK_NAME, 30, ""));
   if(s.empty()) return;
   pset(r.name, s);
   for(const BbiRec& o : load(file))
      if(!o.deleted && lower(pget(o.name)) == lower(s)) { pbx_mc_info({ s }); io << S_BL_ALREADY; return; }
   io << S_BL_ASK_TYPE;
   int k = wait_language_hotkeys(K_BL_ASK_TYPE);
   if(k < 0 || k > 2) k = 1;
   r.type = uint8_t(k);
   { PbxFitFields fit; io << type_name(k).c_str(); }
   io << "\r\n";
   if(k != 1) { pset(r.phone, trim(pbx_mc_ask(S_BL_ASK_PHONE, 15, ""))); pset(r.baud, trim(pbx_mc_ask(S_BL_ASK_BAUD, 6, ""))); }
   if(k != 0) pset(r.telnet, trim(pbx_mc_ask(S_BL_ASK_TELNET, 40, "")));
   pset(r.location, trim(pbx_mc_ask(S_BL_ASK_LOCATION, 25, "")));
   pset(r.sysop, trim(pbx_mc_ask(S_BL_ASK_SYSOP, 30, "")));
   pset(r.software, trim(pbx_mc_ask(S_BL_ASK_SOFTWARE, 10, "")));
   io << S_BL_ASK_SAVE;
   if(!io.ask(1)) return;
   pset(r.addedBy, user.alias[0] ? user.alias : user.name);
   r.verified = dos_now();
   put(file, load(file).size(), r);
   LOG(1, "BBS list: added %s", pget(r.name).c_str());
}

static void brief(const std::vector<BbiRec>& v)
{
   const PbxFitTable fit(S_BL_LINE, { 1, 3 });
   { PbxFitTable::Row r(fit); io << S_BL_HEAD; }
   linecounter(4);
   for(const BbiRec& r : v)
   {
      if(r.deleted) continue;
      pbx_mc_info({ pget(r.name), type_name(r.type), r.type == 0 ? pget(r.phone) : pget(r.telnet), pget(r.software) });
      { PbxFitTable::Row w(fit); pbx_show_fields((char *)S_BL_LINE); }
      if(linecounter()) break;
   }
   io << S_BL_FOOT;
}

static void extended(const std::string& file, std::vector<BbiRec>& v, bool search)
{
   std::string q;
   if(search) q = lower(trim(pbx_mc_ask(S_BL_SEARCH, 30, "")));
   bool sysop = user.level >= 255 || !stricmp(user.name, cfg.sysopname), any = false;
   io << S_BL_EXT_HEAD;
   for(size_t i = 0; i < v.size(); i++)
   {
      BbiRec& r = v[i];
      if(r.deleted) continue;
      if(!q.empty() && lower(pget(r.name) + "\n" + pget(r.telnet) + "\n" + pget(r.phone) + "\n" + pget(r.location) + "\n" + pget(r.sysop) + "\n" + pget(r.software)).find(q) == std::string::npos) continue;
      any = true;
      info(r);
      io << S_BL_EXT_INFO;
      io << S_BL_EXT_ASK;
      int k = wait_language_hotkeys(K_BL_EXT_ASK, TRUE);
      io << "\r\n";
      if(k == 2) return;
      if(k == 0)                                             /* delete */
      {
         std::string by = lower(pget(r.addedBy));
         if(!sysop && by != lower(user.name) && by != lower(user.alias)) { io << S_BL_NOT_YOURS; continue; }
         io << S_BL_ASK_DELETE;
         if(io.ask(0)) { r.deleted = 1; put(file, i, r); LOG(1, "BBS list: deleted %s", pget(r.name).c_str()); }
      }
      if(k == 1)                                             /* verify */
      {
         io << S_BL_ASK_VERIFY;
         if(io.ask(0)) { r.verified = dos_now(); put(file, i, r); }
      }
   }
   if(!any) io << S_BL_EMPTY;
}

static void fetch(const std::vector<BbiRec>& v)
{
   io << S_BL_ASK_DOWNLOAD;
   if(!io.ask(1)) return;
   char h[1024];
   pbx_host_path((std::string(mypath) + "BBSLIST.TXT").c_str(), h, sizeof h);
   FILE *f = fopen(h, "wb");
   if(!f) return;
   int n = 0;
   fprintf(f, "\r\n%s BBS list, %s\r\n\r\n", cfg.bbsname, dos_date(dos_now()).c_str());
   for(const BbiRec& r : v)
   {
      if(r.deleted) continue;
      n++;
      fprintf(f, "      BBS Name: %s\r\n Accessible By: %s\r\n", pget(r.name).c_str(), type_name(r.type).c_str());
      if(r.type != 1) fprintf(f, "  Phone Number: %s\r\n Max Baud Rate: %s\r\n", pget(r.phone).c_str(), pget(r.baud).c_str());
      if(r.type != 0) fprintf(f, "        Telnet: %s\r\n", pget(r.telnet).c_str());
      fprintf(f, "    Sysop Name: %s\r\n      Location: %s\r\n  BBS Software: %s\r\n Last Verified: %s\r\n\r\n%s\r\n\r\n",
              pget(r.sysop).c_str(), pget(r.location).c_str(), pget(r.software).c_str(), dos_date(r.verified).c_str(), std::string(58, '-').c_str());
   }
   fprintf(f, "Total BBSes listed: %d\r\n", n);
   fclose(f);
   pbx_send_file(h);
   unlink(h);
}

void pbx_bbslist(char *data)
{
   std::string d = trim(data ? data : ""), mode = lower(d.substr(0, d.find(' '))), name;
   if(d.find(' ') != std::string::npos) name = trim(d.substr(d.find(' ')));
   if(name.empty()) name = "BBSLIST";
   std::string file = list_file(name);
   if(mode == "add") { add(file); return; }
   std::vector<BbiRec> v = load(file);
   size_t n = 0;
   for(const BbiRec& r : v) if(!r.deleted) n++;
   if(!n) { io << S_BL_EMPTY; return; }
   if(mode == "short" || mode.empty()) brief(v);
   else if(mode == "long") extended(file, v, false);
   else if(mode == "search") extended(file, v, true);
   else if(mode == "download") fetch(v);
   else LOG(1, "BBS list: unknown mode \"%.40s\"", mode.c_str());
}
