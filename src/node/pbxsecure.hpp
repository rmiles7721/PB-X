/*
 * pbxsecure.hpp - PB-X: SSH, telnet over TLS and WebSocket callers
 *
 * pbxd answers these itself: a thread per caller does the encryption /
 * framing and passes the plain terminal bytes to an ordinary node
 * through a local socket pair.  The node is started with -PEER<address>
 * (and -RAWssh for SSH, which carries no telnet commands).
 */
#pragma once
#include <string>
#include <vector>
#include <cstdint>

enum SecKind { SEC_TLS = 1, SEC_WS = 2, SEC_WSS = 3, SEC_SSH = 4 };

/* the certificate and key (PEM files) for TLS, WSS; false + why on failure */
bool sec_tls_load(const std::string& certFile, const std::string& keyFile, std::string& why);
bool sec_tls_ready();

/* the SSH host key (made the first time if the file doesn't exist) */
bool sec_ssh_load(const std::string& hostKeyFile, std::string& why);
bool sec_ssh_ready();

/* two connected local sockets: one for the node, one for the relay */
bool sec_make_pair(intptr_t& relayEnd, intptr_t& nodeEnd);

/* start the relay thread for one caller (it closes both sockets at the end) */
void sec_start_relay(SecKind kind, intptr_t caller, intptr_t relayEnd, const std::string& peer);

/* lines the relay threads want in the log (taken by pbxd's main loop) */
std::vector<std::string> sec_take_log();

/* days until the certificate runs out (-1 = none loaded) */
int sec_cert_days_left();

/* sockets that must not be inherited by the nodes started later */
void sec_no_inherit(intptr_t s);

/* port 80: answer Let's Encrypt's http-01 check from challengeDir */
void sec_start_http(intptr_t caller, const std::string& challengeDir, const std::string& peer);
