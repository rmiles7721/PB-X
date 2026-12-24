/* pbx_scr.hpp - PB-X: local screen texts and date names from the language file (pbx_scr.cpp) */
#pragma once
#include <initializer_list>
#include <string>
enum { PBX_DATE_FIRST = 706, SCR_LOGIN = 711, SCR_USER, SCR_TIME, SCR_HANDLE, SCR_FLAGS, SCR_CITY, SCR_PHONES, SCR_TOTALS, SCR_COMMENT,
       SCR_SYSTEM, SCR_CHAT, SCR_LASTCALLER, SCR_LASTTIME, SCR_TODAY, SCR_KEYS };
std::string pbx_scr(int prompt, std::initializer_list<std::string> v = {});
void pbx_date_names();
