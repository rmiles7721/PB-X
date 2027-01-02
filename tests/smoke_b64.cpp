/* base64 of outgoing email (mail_b64_lines): every length up to 1000, so every padding after every number of lines, and a big attachment */
#include <cstdio>
#include <string>

std::string mail_b64_lines(const std::string& s);

static std::string
plain64(const std::string& s)
{
   static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   std::string o;
   for(size_t i = 0; i < s.size(); i += 3)
   {
      auto at = [&](size_t n) { return n < s.size() ? unsigned((unsigned char)s[n]) : 0u; };
      const unsigned v = at(i) << 16 | at(i + 1) << 8 | at(i + 2);
      o += T[v >> 18]; o += T[v >> 12 & 63];
      o += i + 1 < s.size() ? T[v >> 6 & 63] : '=';
      o += i + 2 < s.size() ? T[v & 63] : '=';
   }
   return o;
}

static bool
good(size_t length)
{
   std::string s;
   unsigned r = unsigned(length) + 1;
   for(size_t i = 0; i < length; i++) { r = r * 1103515245u + 12345u; s += char(r >> 16); }
   std::string want;
   const std::string all = plain64(s);
   for(size_t i = 0; i < all.size(); i += 76) want += all.substr(i, 76) + "\r\n";
   return mail_b64_lines(s) == want;
}

int
main()
{
   if(mail_b64_lines("PB-X") != "UEItWA==\r\n") { puts("FAIL PB-X"); return 1; }
   int bad = 0;
   for(size_t n = 0; n <= 1000; n++) if(!good(n)) { if(bad++ < 10) printf("FAIL %d bytes\n", int(n)); }
   for(size_t n = 3000000; n < 3000003; n++) if(!good(n)) { bad++; printf("FAIL %d bytes\n", int(n)); }
   printf("%d of 1004 lengths wrong\n", bad);
   return bad != 0;
}
