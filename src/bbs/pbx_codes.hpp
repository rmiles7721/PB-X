/* pbx_codes.hpp - PB-X: Mystic / Renegade display codes and program codes (pbx_codes.cpp) */
#pragma once

/* s points at '|', '%' or '^'.  Does what the code says (shows its value,
   runs the program ...) and returns how many characters it took, or 0 when
   it isn't a code PB-X knows (then it is shown as it is).  file: in a
   display file (Renegade ^0-^9 colours only there). */
int pbx_mci(const char *s, bool file);

/* codes that run or open something work only in text the sysop wrote:
   whoever reads such text (prompts, menus, .INI files) registers it */
void pbx_trust_text(const char *s);
bool pbx_code_allowed(const char *s);
extern bool pbx_caller_text;    /* message text going out: only colour and cursor codes */

extern int pbx_ask_default;     /* |-Y / |-N for the next Yes/No question (-1: none) */
extern int pbx_read_max;        /* |IS## for the next text input (0: none) */
extern int pbx_read_width;      /* |IW##: its box is ## wide (0: as wide as the answer) */

/* the JavaScript engine (task 17) puts itself here: run "name args"; -1 = can't */
extern int (*pbx_run_js)(const char *args);
extern bool pbx_js_background;     /* pbx_js.cpp: this is pbxjs, a script without a caller */
int pbx_js_run(const char *args);   /* pbx_js.cpp: run "script.js args"; the exit code, -1 = not found */

/* TERMinator TAP+ (OSC 800): one command, sent raw and flushed (ANSI callers) */
#include <string>
#include <vector>
void pbx_tapplus(const std::string& cmd);
enum { PBX_TAP_LOGIN, PBX_TAP_DOOR, PBX_TAP_MENU, PBX_TAP_LOGOFF };
std::string pbx_base64(const std::string& in);
extern int pbx_term_cterm, pbx_term_tapplus;   /* login probe: -1 unknown, 0 no, 1 yes */
std::string pbx_tap_detect_mode();
void pbx_tapplus_event(int what);    /* login: [TAP+] Cache lines; others: stopall if set */

/* PB-X: Mystic template codes (pbx_codes.cpp).  |&n shows pbx_prompt_info[n]
   (0-9, A-E = 10-14); |!n stores the place and colour in pbx_screen_info[n] */
#include <string>
struct PbxScreenInfo { int x = 0, y = 0, attr = 7; bool set = false; };
extern std::string   pbx_prompt_info[15];
extern PbxScreenInfo pbx_screen_info[10];
void pbx_clear_screen_info();
extern int pbx_yn_answer;       /* |#Y: the next Yes/No question's answer (-1: none) */
extern bool pbx_paused;         /* set when a |PA pause ran */

/* a pop-up box in the theme's style (prompts BOX1-BOX3, Mystic's theme.ini [Box]) */
struct PbxBox
{
   int frame = 1, edge[4] = { 31, 31, 31, 31 }, shadow = 0, header = 31, text = 23, low = 23, lowKey = 31, high = 112, highKey = 112;
   explicit PbxBox(int style);
   void open(int x1, int y1, int x2, int y2, const std::string& head);   /* keeps what is behind it */
   void close();                                                         /* puts that back */
   void draw(int x1, int y1, int x2, int y2, const std::string& head, const PbxBox *behind = nullptr);
   int sx1 = 0, sy1 = 0, sx2 = 0, sy2 = 0;
   unsigned char keep = 7;
   std::vector<std::vector<unsigned short>> saved;
};

/* the area that |MB |MN |MT |HM and @<Y> show: the one being read, not the
   caller's current area (the mailbox, "read new", an area from the list) */
extern int pbx_shown_area;
int pbx_msg_area();
struct PbxShownArea
{
   int was;
   explicit PbxShownArea(int area = 0) : was(pbx_shown_area) { if(area > 0) pbx_shown_area = area; }
   ~PbxShownArea() { pbx_shown_area = was; }
   PbxShownArea(const PbxShownArea&) = delete;
   PbxShownArea& operator=(const PbxShownArea&) = delete;
};
