/* smoke_scr: local screen texts and date names from the language (src/bbs/pbx_scr.cpp) */
#include <cstdio>
#include <cstring>
#include <string>
#include "proboard.hpp"
#include "pbx_newprompts.hpp"
#include "pbx_scr.hpp"
static int bad;
#define CHECK(x) do { if(!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); bad++; } } while(0)
static void set(int n, const char *t) { delete [] pb_lang[n].s; pb_lang[n].s = strcpy(new char[strlen(t) + 1], t); }
int main()
{
   pb_lang = NULL;
   CHECK(pbx_scr(SCR_LOGIN) == "Press [Enter] to login as sysop");          /* no language yet */
   CHECK(!strcmp(pbx_new_prompt(PBX_DATE_FIRST)->name, "DATE_MONTHS") && !strcmp(pbx_new_prompt(SCR_LOGIN)->name, "SCR_LOGIN") && !strcmp(pbx_new_prompt(SCR_KEYS + 4)->name, "SCR_KEYS_5"));
   pb_num_lang = PBX_LANG_PROMPTS;
   pb_lang = new LanguageString[pb_num_lang];
   for(int i = 0; i < pb_num_lang; i++) { pb_lang[i].s = NULL; const PbxNewPrompt *p = pbx_new_prompt(i); set(i, p ? p->text : ""); }
   pbx_date_names();
   CHECK(!strcmp(months_short[12], "Dec"));
   CHECK(pbx_scr(SCR_USER, { "Test User", "100" }) == "Test User <100>");
   CHECK(pbx_scr(SCR_LASTTIME, { "1-Dec-2026", "10:00", "10:05" }) == "[1-Dec-2026] [10:00-10:05]");
   CHECK(pbx_scr(SCR_KEYS + 4).find("Cycle status") != std::string::npos);
   set(PBX_DATE_FIRST, "\x1a\x07" "Jan, Feb,M\x84r,Apr,Mai,Jun,Jul,Aug,Sep,Okt,Nov,Dez");
   set(PBX_DATE_FIRST + 1, "just,three,names");
   for(int i = 0; i < 3; i++) pbx_date_names();
   CHECK(!strcmp(months_short[1], "Jan")); CHECK(!strcmp(months_short[12], "Dez") && !strcmp(months_short[2], "Feb") && !strcmp(months_short[0], "???"));
   CHECK(!strcmp(pbx_log_month(12), "Dec") && !strcmp(pbx_log_month(13), "???"));
   Date d(24, 12, 126);
   printf("%s | %s\n", (char *)d.format("D MMM CCYY"), (char *)d.format("MMMM"));
   CHECK(strstr((char *)d.format("D MMM CCYY"), "Dez")); CHECK(strstr((char *)d.format("MMMM"), "December"));
   printf(bad ? "smoke_scr: %d FAILED\n" : "smoke_scr: PASSED\n", bad);
   return bad != 0;
}
