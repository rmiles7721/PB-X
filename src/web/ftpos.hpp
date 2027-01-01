/* ftpos.hpp - PB-X: sockets and folders for pbxftp, away from ProBoard's headers */
#pragma once
#include <cstdio>
#include <string>
#include <vector>
std::vector<long long> ftpos_listen_all(int port, int *inUse = nullptr);                                /* IPv4 and IPv6 */
long long ftpos_accept_any(const std::vector<long long>& ls, int ms, std::string& ip);
long long ftpos_accept(long long ls, int ms, std::string& ip);
long long ftpos_listen_range(const std::string& ip, int from, int to, int& port); /* a free port on that address */
long long ftpos_connect(const std::string& ip, int port, int seconds);
std::string ftpos_local(long long s);                                             /* our address of a connection */
std::string ftpos_resolve4(const std::string& name);
void ftpos_close(long long s);
int  ftpos_seek(FILE *f, long long at);
std::vector<std::string> ftpos_files(const std::string& hostDir);
