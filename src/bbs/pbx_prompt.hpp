/* pbx_prompt.hpp - PB-X: language prompts with fields (pbx_prompt.cpp) */
#pragma once
#include <string>
#include <initializer_list>
void pbx_say(const char *prompt, std::initializer_list<std::string> v);
std::string pbx_fill(const char *prompt, std::initializer_list<std::string> v);
