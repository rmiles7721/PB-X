/* webos.hpp - what pbxweb needs of the system (windows.h and ProBoard's headers don't mix) */
#pragma once
#include <string>
#include <vector>
long long webos_listen(int port);               /* on 127.0.0.1; -1 = can't */
long long webos_accept(long long ls, int ms);   /* -1 = nobody yet */
void webos_close(long long s);
std::vector<std::string> webos_files(const std::string& dir, const std::string& ext);   /* names, sorted; ext ".png" */
