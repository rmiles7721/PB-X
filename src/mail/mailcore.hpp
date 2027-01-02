/*
 * mailcore.hpp - PB-X email: settings, BBS users as mailboxes, the email
 * message area, Internet message <-> BBS message, the SMTP client (relay)
 *
 * RFC 5321 (SMTP), RFC 5322 (message format), RFC 2045-2047 (MIME),
 * RFC 4954 (SMTP AUTH), RFC 3207 (STARTTLS), RFC 1939 (POP3), RFC 2595 (STLS).
 */
#pragma once
#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "pbx_settings.hpp"

struct MailCfg
{
   std::string domain;                  // handle@<domain>
   int         mailArea = 0;            // PB-X message area that holds email
   int         minLevel = 0;            // users below this level have no address
   bool        verifiedOnly = true;     // Internet mail, in and out, only for users with a verified email address
   int         heldDays = 90;           // mail from the Internet for the others is kept this long (0 = until they verify)
   int         smtpPort = 0, pop3Port = 0;
   int         submissionPort = 0;      // 587: mail programs send here (STARTTLS, log in first) - RFC 6409
   int         smtpsPort = 0;           // 465: the same with TLS from the start - RFC 8314
   int         pop3sPort = 0;           // 995: POP3 with TLS from the start
   int         imapPortS = 0;           // 143: IMAP server (STARTTLS)
   int         imapsPort = 0;           // 993: IMAP server with TLS from the start
   int         jmapPort = 0;            // JMAP over plain HTTP (behind a TLS proxy / tunnel)
   int         jmapsPort = 0;           // JMAP over HTTPS
   std::string jmapUrl;                 // the address clients use (default: from the Host header)
   bool        authNeedsTls = true;     // logins (SASL PLAIN/LOGIN, POP3 USER/PASS) only on encrypted connections
   std::string listen;                  // address to listen on (empty = all)
   std::string certFile, keyFile;       // STARTTLS / STLS when both are set
   long        maxSizeKB = 10240;
   bool        pop3Delete = true;       // DELE really deletes (else: marked received)
   /* the relay (smarthost) for mail to the Internet */
   std::string relayHost;
   int         relayPort = 587;
   std::string relayTls = "StartTLS";   // StartTLS / TLS / No
   std::string relayUser, relayPass;
   int         retryMinutes = 15, giveUpHours = 72;
   /* direct delivery (direct.cpp): Delivery = Relay / Direct */
   bool        direct = false;
   std::string dnsServers;              // empty = the system's own
   std::string heloName;                // EHLO name for direct delivery (default: domain)
   bool        dane = true, mtaSts = true;
   std::string caFile;                  // PEM list of trusted CAs (host path), for MTA-STS
   std::string dkim = "Direct";         // sign: No / Direct (only direct delivery) / Always (the relay too)
   std::string dkimSelector = "pbx", dkimKey;   // the key file (host path)
   int         caWarnDays = 45;         // warn the sysop when the CA list is older than this
   /* fetching from a mailbox at the web host (IMAP) - Email 2 */
   std::string imapHost, imapUser, imapPass, imapFolder = "INBOX", imapDone = "BBS-Delivered", imapRejected = "BBS-Rejected";
   int         imapPort = 993, imapPoll = 120;
   bool        imapTls = true;
   std::string attachDir;               // received attachments (host path)
   std::string attachDos, attachHost;   // the same as ProBoard sees it (PVTFILES.PB holds DOS paths)
   int         attachKeepDays = 30;
   std::vector<std::string> netmailFrom;  // who may send netmail by email (netmailgate.cpp): "address; name"
   std::string forwardFile;
   int         forwardNetmailArea = 0;   // netmail area whose new mail is forwarded too             // FORWARD.TXT: <user name> = <address>
   /* email to callers about echomail for them (echonotice.cpp) */
   bool        echoNotices = false;
   int         echoNoticeTime = 8 * 60;  // "once a day" goes out then: minutes after midnight
   int         echoNoticeMax = 10;       // most such emails to one caller in 24 hours (0 = any number)
   bool        webSite = false;          // the board has a web site with an account page
   /* filters (filter.cpp) */
   std::string spamFilter = "None";     // None / SpamAssassin / Rspamd
   std::string spamHost;                // host:port (spamd 783, rspamd 11333)
   double      spamRejectScore = 0;     // >0: refuse mail scoring this much or more
   std::string spamSubject = "[SPAM]";
   std::string virusFilter = "None";    // None / ClamAV
   std::string virusHost;               // clamd host:port (3310)
   std::string workDir;                 // DATA\MAIL (host)
   std::string logFile;
   bool        load(const PbxSettings& st, const std::string& dataDir, std::string& err);
   bool        portsOk(std::string& err) const;     /* each 0 (off) to 65535 */
};

/* the ones in use.  pbxmail replaces them when pbxcfg has saved others: a new
   object, the old one stays, sessions may still be reading it */
extern std::atomic<const MailCfg *> g_mailCfg;
inline const MailCfg& g_mail() { return *g_mailCfg; }
void direct_new_settings();              // direct.cpp: the DNS servers again
extern std::mutex g_pbLock;              // the PB-X message base code is not thread safe
void mail_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* ---- direct delivery (direct.cpp) ----------------------------------- */
bool direct_send(const std::string& from, const std::string& to, const std::string& data,
                 std::string& err, bool& permanent, bool *unsure = nullptr);
/* ---- DKIM (dkim.cpp) ------------------------------------------------- */
std::string dkim_sign(const std::string& msg, const std::string& domain, const std::string& selector, const std::string& keyFile, std::string& err);
std::string dkim_outgoing(const std::string& msg, bool direct);
int  dkim_make_key();
int  dkim_check();
/* "pbxmail checkmx <domain>": what direct delivery would do, printed */
int  direct_check(const std::string& domain);
/* the CA list's age and the updater's last result; warns the sysop (once a day) */
void direct_check_ca();

/* ---- users ---------------------------------------------------------- */
std::string mail_local_part(const std::string& name);         // "Captain Obvious" -> "captain.obvious"
/* the BBS user an address or name stands for (exact name, alias or local part); "" if none */
std::string mail_find_user(const std::string& who);
bool        mail_check_password(const std::string& user, const std::string& pw);
/* how a user (name or handle) appears in Internet mail: the handle (CP437) and its address, never the
   real name.  The board itself, and a sysop without a handle: the BBS name, postmaster@domain.
   false + err (for the user to read): no handle, or its address isn't theirs alone */
struct MailIdentity { std::string name, addr; };
bool        mail_identity(const std::string& who, MailIdentity& id, std::string& err);
/* may this user (name or handle) send and receive Internet mail ([Email] VerifiedOnly)?  The board itself and
   the sysop always may (the verification codes go out that way).  false + why, for the user to read */
bool        mail_internet_ok(const std::string& who, std::string& why);
/* who as the writer of mail to the Internet: allowed to, and the identity it goes out under */
bool        mail_sender(const std::string& who, MailIdentity& id, std::string& err);
/* the same address for the user's own eyes; without a handle the one of the real name */
std::string mail_address_of(const std::string& userName);
std::string mail_mailbox(const std::string& cp437Name, const std::string& addr);     // "Name <address>" for a header line
/* a message from user's mail program: From becomes the handle, our users in To, Cc, ... too (nothing without a handle) */
void        mail_use_handles(std::vector<std::string>& lines, const std::string& user);

/* ---- the message area ----------------------------------------------- */
struct BbsMail
{
   long num = 0;
   std::string from, to, subj;          // CP437, as the BBS keeps them
   time_t when = 0;
   uint32_t attr = 0;
   long prev = 0;
   std::vector<std::string> kludges;    // "REPLYADDR: x" ...
   std::vector<std::string> text;       // CP437 lines
   std::string kludge(const char *name) const;
};

/* who wrote m, for somebody outside; local: a message without REPLYADDR was written on this BBS */
std::string mail_from_name(const BbsMail& m, bool local);
/* "Not delivered" from the mail system to user */
void mail_not_delivered(const std::string& user, const std::string& to, const std::string& subj, const std::string& why, const std::vector<std::string>& text);

/* a received Internet message into the mail area for user (lines as received) */
bool mail_deliver(const std::vector<std::string>& rfc, const std::string& user, std::string& err);
/* the same for mail that comes from the Internet: a user without a verified address doesn't get it, it is kept in
   MAIL\HELD and the user is told; mail_release_held delivers it once the address is verified */
bool mail_receive(const std::vector<std::string>& rfc, const std::string& user, std::string& err);
int  mail_release_held(bool list = false);              /* list: print what is still kept */
/* a message written by user (authenticated SMTP) to an Internet address: queued in the area */
bool mail_queue_outgoing(const std::vector<std::string>& rfc, const std::string& user, const std::string& to, std::string& err);
/* the messages in the mail area for user (POP3) */
std::vector<BbsMail> mail_list(const std::string& user);
bool mail_read(long num, BbsMail& m);
bool mail_delete(long num);
/* RFC 5322 form of a BBS message, CRLF lines, no final dot */
std::string mail_to_rfc(const BbsMail& m, const std::string& toAddr);

std::string mail_html_text(const std::string& html);
/* the files (personal files) attached to mail area message num: name, bytes */
std::vector<std::pair<std::string, std::string>> mail_attachments_of(long num);
/* a MIME message: head lines (CRLF ended), UTF-8 text, files */
std::string mail_mime(const std::string& head, const std::vector<std::string>& textUtf8, const std::vector<std::pair<std::string, std::string>>& files);
std::string mail_b64_lines(const std::string& s);

/* ---- filters (filter.cpp) ------------------------------------------- */
struct FilterResult
{
   bool checked = false, spam = false, virus = false, reject = false, tempfail = false;
   double score = 0, required = 0;
   std::string virusName;
};
FilterResult mail_filter(const std::vector<std::string>& lines, const std::string& ip, const std::string& from,
                         const std::vector<std::string>& rcpts, const std::string& helo, bool spamCheck);
void mail_tag_spam(std::vector<std::string>& lines, const FilterResult& r);

/* ---- sending -------------------------------------------------------- */
/* send through the relay; false + err (permanent: a 5xx answer).  unsure: the whole mail went out, but no answer
   came, so it may have arrived; a caller that asks for this gets no second try at another server either */
bool smtp_send(const std::string& from, const std::vector<std::string>& to, const std::string& data,
               std::string& err, bool& permanent, bool *unsure = nullptr);
/* every unsent message written on the BBS to an Internet address: send it */
int  mail_send_queue();
