/* pbx_python.hpp - PB-X: where Python is (pbx_python.cpp) */
#pragma once
#include <string>
std::string pbx_find_python(const char *sysDir, std::string *how = NULL);
void pbx_use_python(const char *sysDir);
