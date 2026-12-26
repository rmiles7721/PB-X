#pragma once
#include <string>
#include <cstddef>
struct PbxSshTunnel;
/* log in to host:sshPort and open a channel to toHost:toPort through it */
PbxSshTunnel *pbx_ssh_tunnel_open(const std::string& host, int sshPort, const std::string& user, const std::string& pass,
                                  const std::string& toHost, int toPort, std::string& err);
bool pbx_ssh_tunnel_write(PbxSshTunnel *t, const char *p, size_t n);
int  pbx_ssh_tunnel_read(PbxSshTunnel *t, char *buf, int size, int waitMs);   /* -1 closed, 0 nothing yet */
void pbx_ssh_tunnel_close(PbxSshTunnel *t);
