/* pbx_rlogin.hpp - PB-X: rlogin callers straight to a game (PBX.INI [RLogin Doors]) */
#pragma once
bool        pbx_rlogin_session();      /* this caller came in by rlogin */
bool        pbx_rlogin_run_door();     /* ran the door its terminal field named ("xtrn=CODE"); false: none */
const char *pbx_rlogin_start_menu();   /* the first menu: [RLogin] Menu for rlogin callers, else TOP */
