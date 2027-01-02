/* pbx_prompt.hpp - PB-X: language prompts with fields (pbx_prompt.cpp) */
#pragma once
#include <string>
#include <initializer_list>
void pbx_say(const char *prompt, std::initializer_list<std::string> v);
/* the words of a prompt for pbx_mc_raw: without the colour the language file puts in front */
inline std::string pbx_words(std::string s) { while(s.size() > 1 && s[0] == '\x1a') s.erase(0, 2); return s; }
std::string pbx_fill(const char *prompt, std::initializer_list<std::string> v);
