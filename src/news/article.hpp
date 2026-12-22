/*
 * article.hpp - Usenet article handling for pbxnews: header fields, MIME
 * (encoded words, quoted-printable, base64, multipart), character sets
 * (UTF-8 / ISO-8859-1 / Windows-1252 <-> CP437), dates, uuencode / yEnc.
 * The rules follow Synchronet's newsutil.js / newslink.js.
 */
#pragma once
#include <ctime>
#include <functional>
#include <string>
#include <vector>

struct Article
{
   std::vector<std::pair<std::string, std::string>> fields;   /* name, value (unfolded) */
   std::vector<std::string> body;                             /* raw body lines */

   std::string get(const char *name) const;                   /* first, case-insensitive */
   bool        has(const char *name) const;

   /* parse the lines ARTICLE returned (dot-unstuffing already done) */
   void parse(const std::vector<std::string>& lines);
};

/* ---- text ---------------------------------------------------------- */

int         strcasecmp_pbx(const char *a, const char *b);
std::string lower(std::string s);
std::string trim(const std::string& s);

/* "Name <a@b>" / "a@b (Name)" / "a@b" -> name (or the address) and address */
void mail_name_addr(const std::string& field, std::string& name, std::string& addr);

/* RFC 2047 encoded words ("=?UTF-8?Q?...?=") -> UTF-8 */
std::string decode_words(const std::string& s);
/* UTF-8 -> an encoded word when it isn't plain ASCII */
std::string encode_words(const std::string& utf8);

/* body text of an article as UTF-8 lines: picks the first text/plain part of
   a multipart article, undoes quoted-printable / base64, converts the
   charset.  hadNonText: there were other parts (attachments) */
std::vector<std::string> article_text(const Article& a, bool& hadNonText);

/* character sets */
std::string to_utf8(const std::string& s, const std::string& charset);   /* any known -> UTF-8 */
std::string utf8_to_cp437(const std::string& s);                         /* with approximations */
std::string cp437_to_utf8(const std::string& s);
bool        is_ascii(const std::string& s);
std::string to_ascii(const std::string& cp437);                          /* flag 'a' */

/* RFC 5322 date -> time_t (UTC), or -1 */
time_t parse_date(const std::string& s);
/* time_t -> RFC 5322 date in local time with its zone */
std::string format_date(time_t t);

/* ---- binaries (flag 'b') -------------------------------------------- */

struct Attachment
{
   std::string name;
   std::string data;
   bool        complete = false;
};
/* single-part uuencode or yEnc in the (raw) body lines */
std::vector<Attachment> decode_attachments(const std::vector<std::string>& lines);

unsigned long crc32_of(const std::string& s);

/* ---- MIME parts (PB-X mail) ------------------------------------------ */
struct MimePart
{
   std::string type;            /* "text/plain", lower case */
   std::string charset, filename;
   bool        attachment = false;
   std::string data;            /* decoded bytes */
};
/* every leaf part of a message, in order (multipart/* opened) */
void mime_walk(const Article& a, const std::function<void(const MimePart&)>& fn, int depth = 0);
