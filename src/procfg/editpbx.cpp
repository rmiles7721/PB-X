/*
 * editpbx.cpp - PB-X: pbxcfg's "PB-X Settings" (PBX.INI): servers, nodes
 * and the login theme picker
 */
#include <string.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include <stdio.h>
#include <tswin.hpp>
#include "procfg.hpp"
#include "pbx_settings.hpp"

void
edit_pbx_settings()
{
   PbxSettings s;
   s.load(syspath);

   bool    telnet  = s.telnetEnabled;
   int16_t tport   = int16_t(s.telnetPort);
   byte    cset    = byte(s.charset == 0 ? 1 : s.charset == 1 ? 2 : 0);
   static const char *csets[] = { "Auto", "CP437", "UTF-8", NULL };
   bool    rlogin  = s.rloginEnabled;
   int16_t rport   = int16_t(s.rloginPort);
   int16_t first   = int16_t(s.firstNode);
   int16_t count   = int16_t(s.numNodes);
   bool    ask     = s.themeAsk;
   char    themes[80];
   char    header[9];
   char    prompt[80];
   bool    cblock;
   char    only[60];
   char    bmsg[80];
   int16_t fcalls, fsecs;

   themes[0] = 0;
   for(size_t i = 0; i < s.themes.size(); i++)
   {
      if(i) strncat(themes, " ", sizeof themes - strlen(themes) - 1);
      strncat(themes, s.themes[i].c_str(), sizeof themes - strlen(themes) - 1);
   }
   snprintf(header, sizeof header, "%s", s.themeHeader.c_str());
   snprintf(prompt, sizeof prompt, "%s", s.themePrompt.c_str());
   {
      std::string cb = s.get("Access", "CountryBlock");
      cblock = cb.empty() || strchr("YyTt1", cb[0]);
   }
   snprintf(only, sizeof only, "%s", s.get("Access", "AllowCountries").c_str());
   snprintf(bmsg, sizeof bmsg, "%s", s.get("Access", "BlockedMessage").c_str());
   fcalls = int16_t(atoi(s.get("Access", "FloodCalls", "0").c_str()));
   fsecs  = int16_t(atoi(s.get("Access", "FloodSeconds", "60").c_str()));

   Field frm[]=
   {
      { FRM_YESNO  , &telnet , 0,0 , 0 , 3  , 3  , 24,2  },
      { FRM_INT    , &tport  , 0,0 , 0 , 5  , 5  , 24,3  },
      { FRM_CHOICE , &cset   , (void *)csets,0 , 0 , 5 , 5 , 47,3 },
      { FRM_YESNO  , &rlogin , 0,0 , 0 , 3  , 3  , 24,5  },
      { FRM_INT    , &rport  , 0,0 , 0 , 5  , 5  , 24,6  },
      { FRM_INT    , &first  , 0,0 , 0 , 3  , 3  , 24,8  },
      { FRM_INT    , &count  , 0,0 , 0 , 3  , 3  , 24,9  },
      { FRM_YESNO  , &ask    , 0,0 , 0 , 3  , 3  , 26,11 },
      { FRM_STRING , themes  , 0,0 , 0 , 79 , 40 , 26,12 },
      { FRM_STRING , header  , 0,0 , 0 , 8  , 8  , 26,13 },
      { FRM_STRING , prompt  , 0,0 , 0 , 79 , 40 , 26,14 },
      { FRM_YESNO  , &cblock , 0,0 , 0 , 3  , 3  , 26,16 },
      { FRM_STRING , only    , 0,0 , 0 , 59 , 40 , 26,17 },
      { FRM_STRING , bmsg    , 0,0 , 0 , 79 , 40 , 26,18 },
      { FRM_INT    , &fcalls , 0,0 , 0 , 3  , 3  , 26,19 },
      { FRM_INT    , &fsecs  , 0,0 , 0 , 5  , 5  , 40,19 },
   };

   FormWindow w( 5, 2, 72, 22, 0x3F, SHADOW | BRACKETS | CENTERED_X, CHISEL_BORDER, 0x3B, NULL, 0x31 );
   w.define( frm, 16, 0x3E, 0x4E );
   w.open();
   w.attrib( 0x3F );
   w.title( "PB-X Settings (PBX.INI)", 0x3E );
   w << "\n"
        "   Telnet server   :\n"
        "            Port   :              Charset :\n"
        "\n"
        "   RLogin server   :\n"
        "            Port   :\n"
        "\n"
        "   First node      :\n"
        "   Number of nodes :\n"
        "\n"
        "   Pick theme at login:\n"
        "   Themes (in order)  :\n"
        "   Header screen      :\n"
        "   Prompt             :\n"
        "\n"
        "   Country blocking   :\n"
        "   Only countries     :\n"
        "   Blocked message    :\n"
        "   Ban after (0 = off):      calls in       seconds";

   tsw_showfooter("Themes: NAME.PBL names (empty = all).  Countries: 2-letter codes, empty = all", BAR_NORM, BAR_HIGH);
   tsw_cursoron();
   w.process();
   tsw_cursoroff();

   s.telnetEnabled = telnet;  s.telnetPort = tport;
   s.charset       = cset == 1 ? 0 : cset == 2 ? 1 : 2;
   s.rloginEnabled = rlogin;  s.rloginPort = rport;
   s.firstNode     = first;   s.numNodes   = count;
   s.themeAsk      = ask;
   s.themeHeader   = header;
   s.themePrompt   = prompt;
   s.themes.clear();
   for(char *t = strtok(themes, " ,"); t; t = strtok(NULL, " ,")) s.themes.push_back(t);
   s.set("Access", "CountryBlock", cblock ? "Yes" : "No");
   s.set("Access", "AllowCountries", only);
   s.set("Access", "BlockedMessage", bmsg);
   s.set("Access", "FloodCalls", std::to_string(fcalls < 0 ? 0 : fcalls));
   s.set("Access", "FloodSeconds", std::to_string(fsecs < 1 ? 60 : fsecs));
   if(!s.save())
   {
      // nothing else to do: the window shows the old values next time
   }
}

/* ------------------------------------------------------------------ */
/* PB-X: "News (Usenet)" - PBX.INI [News], read by pbxnews (the Usenet  */
/* gateway; see docs/NEWS.md)                                           */

void
edit_news_settings()
{
   PbxSettings s;
   s.load(syspath);

   char    server[61], user[61], pass[61], host[61], org[61], tag[80], flags[21], cafile[61];
   bool    tls    = false, reader = true, disabled = false, verify = false;
   int16_t timeout = int16_t(atoi(s.get("News", "Timeout", "60").c_str()));
   int16_t maxgrp  = int16_t(atoi(s.get("News", "MaxNewsgroups", "5").c_str()));
   int16_t port   = int16_t(atoi(s.get("News", "Port", "0").c_str()));
   int16_t first  = int16_t(atoi(s.get("News", "FirstImport", "100").c_str()));
   enum { NLINKS = 10 };
   char    links[NLINKS][61];

   snprintf(server, sizeof server, "%s", s.get("News", "Server").c_str());
   snprintf(user,   sizeof user,   "%s", s.get("News", "User").c_str());
   snprintf(pass,   sizeof pass,   "%s", s.get("News", "Password").c_str());
   snprintf(host,   sizeof host,   "%s", s.get("News", "Hostname").c_str());
   snprintf(org,    sizeof org,    "%s", s.get("News", "Organization").c_str());
   snprintf(tag,    sizeof tag,    "%s", s.get("News", "Tagline").c_str());
   snprintf(flags,  sizeof flags,  "%s", s.get("News", "Flags").c_str());
   snprintf(cafile, sizeof cafile, "%s", s.get("News", "CAFile").c_str());
   {
      std::string v;
      v = s.get("News", "TLS");        tls      = !v.empty() && strchr("YyTt1", v[0]);
      v = s.get("News", "ReaderMode"); reader   = v.empty() || strchr("YyTt1", v[0]);
      v = s.get("News", "Disabled");   disabled = !v.empty() && strchr("YyTt1", v[0]);
      v = s.get("News", "VerifyCert"); verify   = !v.empty() && strchr("YyTt1", v[0]);
   }
   std::vector<std::string> cur = s.getAll("News", "Area");
   for(int i = 0; i < NLINKS; i++)
      snprintf(links[i], sizeof links[i], "%s", i < (int)cur.size() ? cur[i].c_str() : "");

   Field frm[14 + NLINKS + 3];
   int n = 0;
   auto add = [&](int type, void *v, int len, int width, int x, int y) {
      Field f;
      memset((void *)&f, 0, sizeof f);
      f.type = type; f.value = v; f.len = len; f.width = width; f.x = x; f.y = y;
      frm[n++] = f;
   };
   add(FRM_STRING, server, 60, 40, 21, 2);
   add(FRM_INT,    &port,  5,  5,  21, 3);
   add(FRM_YESNO,  &tls,   3,  3,  58, 3);
   add(FRM_STRING, user,   60, 40, 21, 4);
   add(FRM_STRING, pass,   60, 40, 21, 5);
   add(FRM_YESNO,  &reader,3,  3,  21, 6);
   add(FRM_YESNO,  &disabled,3,3,  58, 6);
   add(FRM_INT,    &timeout,4, 4,  21, 7);
   add(FRM_INT,    &maxgrp, 3, 3,  58, 7);
   add(FRM_STRING, host,   60, 40, 21, 8);
   add(FRM_STRING, org,    60, 40, 21, 9);
   add(FRM_STRING, tag,    79, 40, 21, 10);
   add(FRM_STRING, flags,  20, 10, 21, 11);
   add(FRM_INT,    &first, 5,  5,  58, 11);
   add(FRM_YESNO,  &verify, 3, 3,  21, 12);
   add(FRM_STRING, cafile, 60, 33, 37, 12);
   for(int i = 0; i < NLINKS; i++) add(FRM_STRING, links[i], 60, 48, 18, 13 + i);

   FormWindow w( 3, 1, 76, 24, 0x3F, SHADOW | BRACKETS | CENTERED_X, CHISEL_BORDER, 0x3B, NULL, 0x31 );
   w.define( frm, n, 0x3E, 0x4E );
   w.open();
   w.attrib( 0x3F );
   w.title( "News (Usenet) - PBX.INI [News], used by PBXNEWS", 0x3E );
   w << "\n"
        "  News server    :\n"
        "  Port (0=auto)  :                  TLS (secure)       :\n"
        "  User name      :\n"
        "  Password       :\n"
        "  Reader mode    :                  Gateway turned off :\n"
        "  Timeout (secs) :                  Max groups/post    :\n"
        "  Hostname       :\n"
        "  Organization   :\n"
        "  Tagline        :\n"
        "  Flags (all)    :                  First import (#)   :\n"
        "  Verify cert    :        CA file :\n"
        "  Area links\n"
        "   (area group\n"
        "    flags)\n";

   tsw_showfooter("Link: <area #> <newsgroup> [flags x n t a r o b i s g].  'pbxnews list' gets the group list", BAR_NORM, BAR_HIGH);
   tsw_cursoron();
   w.process();
   tsw_cursoroff();

   s.set("News", "Server", server);
   s.set("News", "Port", port > 0 ? std::to_string(port) : std::string());
   s.set("News", "TLS", tls ? "Yes" : "No");
   s.set("News", "User", user);
   s.set("News", "Password", pass);
   s.set("News", "ReaderMode", reader ? "Yes" : "No");
   s.set("News", "Disabled", disabled ? "Yes" : "No");
   s.set("News", "Hostname", host);
   s.set("News", "Organization", org);
   s.set("News", "Tagline", tag);
   s.set("News", "Flags", flags);
   s.set("News", "FirstImport", std::to_string(first < 0 ? 0 : first));
   s.set("News", "Timeout", std::to_string(timeout < 5 ? 5 : timeout));
   s.set("News", "MaxNewsgroups", std::to_string(maxgrp < 0 ? 0 : maxgrp));
   s.set("News", "VerifyCert", verify ? "Yes" : "No");
   s.set("News", "CAFile", cafile);
   std::vector<std::string> nl;
   for(int i = 0; i < NLINKS; i++)
   {
      std::string l = links[i];
      while(!l.empty() && l.back() == ' ') l.pop_back();
      if(!l.empty()) nl.push_back(l);
   }
   s.setAll("News", "Area", nl);
   s.save();
}
