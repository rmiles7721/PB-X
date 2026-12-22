/*
 * nntp.hpp - an NNTP client (RFC 3977 / 4643) for pbxnews
 */
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "netconn.hpp"

class Nntp
{
public:
   bool debug = false;
   std::function<void(const std::string&)> log;      /* debug lines */

   bool connect(const std::string& host, int port, bool tls, int timeoutSec,
                bool verify, const std::string& caFile);
   bool login(const std::string& user, const std::string& pass);
   bool modeReader();
   void quit();

   /* GROUP: count, first, last */
   bool group(const std::string& name, long& count, long& first, long& last);
   /* XOVER / OVER first-last: the article numbers that exist */
   bool overview(long first, long last, std::vector<long>& nums);
   /* ARTICLE n: the lines, dot-unstuffed */
   bool article(long num, std::vector<std::string>& lines);
   /* POST an article (header lines, empty line, body lines) */
   bool post(const std::vector<std::string>& lines);
   /* LIST ACTIVE [wildmat]: "name last first flag" lines */
   bool listActive(const std::string& wildmat, std::vector<std::string>& lines);
   /* LIST NEWSGROUPS [wildmat]: "name<TAB>description" lines */
   bool listNewsgroups(const std::string& wildmat, std::vector<std::string>& lines);

   const std::string& lastReply() const { return reply; }
   const std::string& error() const { return err; }
   bool connected() const { return conn.isOpen(); }

private:
   NetConn     conn;
   std::string reply, err;
   std::string user, pass;
   bool command(const std::string& cmd, int& code, bool secret = false);
   bool readMulti(std::vector<std::string>& lines);
   /* a command that may answer 480 (authentication required): logs in and tries again */
   bool commandAuth(const std::string& cmd, int& code);
};
