#pragma once
#include <string>
#include <vector>
/* true: changed and "save" chosen */
bool edit_list(std::vector<std::string>& items, const char *title, const char *hint, int len = 80, int width = 76);
/* a yes/no or number in PBX.INI on one of ProBoard's own screens */
struct PbxExtra;
