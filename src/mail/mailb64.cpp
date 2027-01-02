/*
 * mailb64.cpp - base64 in lines of 76, for the text and the attachments of outgoing email
 *
 * On its own, so that tests/smoke_b64.cpp can try every length.
 */
#include <string>

std::string mail_b64_lines(const std::string& s);    /* mailcore.hpp */

std::string
mail_b64_lines(const std::string& s)
{
   static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   std::string o, line;
   unsigned val = 0;
   int bits = -6;
   auto put = [&](char c) { line += c; if(line.size() == 76) { o += line + "\r\n"; line.clear(); } };
   for(unsigned char c : s) { val = (val << 8) + c; bits += 8; while(bits >= 0) { put(T[(val >> bits) & 63]); bits -= 6; } }
   if(bits > -6) put(T[((val << 8) >> (bits + 8)) & 63]);
   while(line.size() % 4) put('=');                  /* not o: the line ends in it would count too */
   if(!line.empty()) o += line + "\r\n";
   return o;
}
