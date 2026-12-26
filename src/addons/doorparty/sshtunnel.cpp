/* sshtunnel.cpp - DOORPARTY add-on: an SSH login + a tunnelled TCP connection
   (DoorParty), kept apart from ProBoard's headers (windows.h's MSG). */
#include "sshtunnel.hpp"
#include <libssh/libssh.h>

struct PbxSshTunnel { ssh_session s = nullptr; ssh_channel ch = nullptr; };

PbxSshTunnel *
pbx_ssh_tunnel_open(const std::string& host, int sshPort, const std::string& user, const std::string& pass,
                    const std::string& toHost, int toPort, std::string& err)
{
   PbxSshTunnel *t = new PbxSshTunnel;
   t->s = ssh_new();
   if(!t->s) { delete t; err = "ssh_new failed"; return nullptr; }
   ssh_options_set(t->s, SSH_OPTIONS_HOST, host.c_str());
   ssh_options_set(t->s, SSH_OPTIONS_PORT, &sshPort);
   ssh_options_set(t->s, SSH_OPTIONS_USER, user.c_str());
   long tmo = 20;
   ssh_options_set(t->s, SSH_OPTIONS_TIMEOUT, &tmo);
   if(ssh_connect(t->s) != SSH_OK) { err = std::string("can't connect: ") + ssh_get_error(t->s); pbx_ssh_tunnel_close(t); return nullptr; }
   if(ssh_userauth_password(t->s, nullptr, pass.c_str()) != SSH_AUTH_SUCCESS) { err = std::string("login refused: ") + ssh_get_error(t->s); pbx_ssh_tunnel_close(t); return nullptr; }
   t->ch = ssh_channel_new(t->s);
   if(!t->ch || ssh_channel_open_forward(t->ch, toHost.c_str(), toPort, "127.0.0.1", 0) != SSH_OK)
   { err = std::string("tunnel refused: ") + ssh_get_error(t->s); pbx_ssh_tunnel_close(t); return nullptr; }
   return t;
}

bool pbx_ssh_tunnel_write(PbxSshTunnel *t, const char *p, size_t n)
{
   return t && t->ch && ssh_channel_write(t->ch, p, uint32_t(n)) != SSH_ERROR;
}

int pbx_ssh_tunnel_read(PbxSshTunnel *t, char *buf, int size, int waitMs)
{
   if(!t || !t->ch) return -1;
   int n = ssh_channel_read_timeout(t->ch, buf, uint32_t(size), 0, waitMs);
   if(n == SSH_ERROR) return -1;
   if(n == SSH_AGAIN) return 0;                            /* nothing came in waitMs: not the end */
   if(n == 0 && (ssh_channel_is_eof(t->ch) || ssh_channel_is_closed(t->ch))) return -1;
   return n;
}

void pbx_ssh_tunnel_close(PbxSshTunnel *t)
{
   if(!t) return;
   if(t->ch) { ssh_channel_close(t->ch); ssh_channel_free(t->ch); }
   if(t->s) { ssh_disconnect(t->s); ssh_free(t->s); }
   delete t;
}
