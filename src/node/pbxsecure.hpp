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

/* two connected local sockets: one for the node, one for the relay */
bool sec_make_pair(intptr_t& relayEnd, intptr_t& nodeEnd);

/* start the thread for one caller (it closes the socket at the end); 0 = too
   many are being set up already */
int sec_start_relay(SecKind kind, intptr_t caller, const std::string& peer);
/* callers whose encryption is set up and who wait for a node (id, address);
   hangs up on those that take longer than 30 seconds */
std::vector<std::pair<int, std::string>> sec_take_ready();
/* the relay's end of the node's socket pair, -1 = all nodes busy */
void sec_give_node(int id, intptr_t relayEnd, const std::string& sizeFile = std::string());
/* the window size an SSH caller said (0 x 0: none).  Later changes go to
   sizeFile, "cols rows" on one line: the node looks there.  Not over the
   caller's connection, where a door would take it for typing. */
void sec_size(int id, int& cols, int& rows);
int sec_pending();

/* lines the relay threads want in the log (taken by pbxd's main loop) */
std::vector<std::string> sec_take_log();

/* days until the certificate runs out (-1 = none loaded) */
int sec_cert_days_left();

/* sockets that must not be inherited by the nodes started later */
void sec_no_inherit(intptr_t s);

/* port 80: answer Let's Encrypt's http-01 check from challengeDir */
void sec_start_http(intptr_t caller, const std::string& challengeDir, const std::string& peer);

/* ---- the web server ([Web] in PBX.INI, docs/WEB.md) ------------------ */
struct WebCfg
{
   std::string host;                       /* the name people type; others are sent there */
   std::vector<std::string> extraOrigins;  /* other sites whose pages may open the terminal; other names of this one */
   std::vector<std::string> frameSites;    /* https://name: sites that may show /terminal and /watch in a frame */
   int  tlsPort = 0;                       /* 0 = no https */
   bool redirect = true, hsts = true;      /* http -> https; tell browsers to stay on https */
   int  backPort = 0;                      /* pbxweb on 127.0.0.1 */
   std::string backKey, challengeDir;
   int  maxSessions = 20, perAddress = 3, perMinute = 10, idleMinutes = 30, requestsPerMinute = 600;
   long long maxUpload = 0;                /* bytes; 0 = no uploads */
   int  tlsFailMinutes = 10;
   bool capture = false;
   std::string captureDir;
   int  failedLogins = 5, windowMinutes = 30, banMinutes = 60;
   bool floodBan = true, toDenyList = false;
   std::string bansFile, denyFile;
};
void web_config(const WebCfg& c);
/* what the sysop typed under FrameSites -> https://name; the words that are no site -> bad */
std::vector<std::string> web_frame_sites(const std::string& typed, std::vector<std::string>& bad);
/* a connection on the http / https port; trusted = in ALLOWLIST.TXT (never banned) */
void web_start(intptr_t caller, bool tls, const std::string& peer, bool trusted);
/* one of sec_take_ready's callers: is it a web terminal?  Its size, address */
bool web_caller(int id, int& cols, int& rows);
void web_logged_in(int id);                /* the name is known: keys may be captured, no failed login */
void web_failed(const std::string& peer, bool trusted, const char *what);   /* a session that never logged in */
