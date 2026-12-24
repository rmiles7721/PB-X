/* pbx_codes.hpp - PB-X: Mystic / Renegade display codes and program codes (pbx_codes.cpp) */
#pragma once

/* s points at '|', '%' or '^'.  Does what the code says (shows its value,
   runs the program ...) and returns how many characters it took, or 0 when
   it isn't a code PB-X knows (then it is shown as it is).  file: in a
   display file (Renegade ^0-^9 colours only there). */
int pbx_mci(const char *s, bool file);

extern int pbx_ask_default;     /* |-Y / |-N for the next Yes/No question (-1: none) */
extern int pbx_read_max;        /* |IS## for the next text input (0: none) */

/* the JavaScript engine (task 17) puts itself here: run "name args"; -1 = can't */
extern int (*pbx_run_js)(const char *args);
int pbx_js_run(const char *args);   /* pbx_js.cpp: run "script.js args"; the exit code, -1 = not found */

/* TERMinator TAP+ (OSC 800): one command, sent raw and flushed (ANSI callers) */
#include <string>
void pbx_tapplus(const std::string& cmd);
enum { PBX_TAP_LOGIN, PBX_TAP_DOOR, PBX_TAP_MENU, PBX_TAP_LOGOFF };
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
