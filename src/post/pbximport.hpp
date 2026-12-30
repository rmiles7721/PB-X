/* pbximport.hpp - what the parts of pbximport share (docs/IMPORT.md) */
#pragma once
#include <string>
#include <vector>

void say(const char *fmt, ...);                       /* on the screen and in the log */
std::string low(std::string s);
bool there(const std::string& hostPath);

struct MysticName { int id; std::string handle, real; };
/* everybody in Mystic's users.dat who isn't marked deleted; false: said why */
bool mystic_names(const std::string& usersDat, std::vector<MysticName>& v);

/* pbximport messages (import_messages.cpp) */
int import_messages(const std::vector<std::string>& args);
