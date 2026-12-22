#pragma once
#include <cstddef>
#include <cstdint>
/* PB-X TCP client helpers.  -1 = no socket / connection closed. */
intptr_t pbx_tcp_connect(const char *host, int port);
bool     pbx_tcp_send(intptr_t s, const char *buf, size_t n);
int      pbx_tcp_recv(intptr_t s, char *buf, int size, int waitMs);   /* 0 = nothing yet */
void     pbx_tcp_close(intptr_t s);
