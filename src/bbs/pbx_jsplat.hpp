/* pbx_jsplat.hpp - PB-X: system calls for the JavaScript engine
   (sockets, directory lists) kept apart from ProBoard's headers,
   which can't be used together with windows.h. */
#pragma once
#include <string>
#include <vector>
#include <cstdint>

intptr_t jsplat_connect(const char *host, int port, int timeoutMs, int *error);  /* -1 = failed */
bool     jsplat_send(intptr_t s, const char *data, size_t n);
int      jsplat_recv(intptr_t s, char *buf, size_t n, int timeoutMs);   /* >0 bytes, 0 timeout, -1 closed */
int      jsplat_wait(intptr_t s, int timeoutMs);                         /* 1 data, 0 none */
void     jsplat_close(intptr_t s);
std::vector<std::string> jsplat_dir(const std::string& pattern);         /* paths, dirs end in a slash */
