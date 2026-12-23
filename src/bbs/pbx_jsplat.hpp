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
bool     jsplat_tls_start(intptr_t s, const char *host);                  /* Socket.connectTLS */
intptr_t jsplat_listen(const char *addr, int port, int backlog, int *boundPort);
intptr_t jsplat_accept(intptr_t ls, int timeoutMs, std::string *peer, int *peerPort);
int      jsplat_peek(intptr_t s, char *buf, size_t n);
bool     jsplat_peer(intptr_t s, bool local, std::string& host, int& port);
std::string jsplat_resolve(const std::string& host, int *error);
std::string jsplat_reverse(const std::string& ip);

#ifdef _WIN32
/* PB-X: Win32 helpers for pbx_js_sys.cpp (windows.h can't go there) */
double jsplat_disk_free(const char *dir);      /* bytes, -1 on error */
bool   jsplat_pid_alive(long pid);
bool   jsplat_pid_kill(long pid);
#endif
