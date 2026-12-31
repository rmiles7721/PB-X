/*
 * article.cpp - see article.hpp
 */
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include "article.hpp"

std::string
lower(std::string s)
{
   for(char& c : s) c = (char)tolower((unsigned char)c);
   return s;
}

std::string
trim(const std::string& s)
{
   size_t a = 0, b = s.size();
   while(a < b && isspace((unsigned char)s[a])) a++;
   while(b > a && isspace((unsigned char)s[b - 1])) b--;
   return s.substr(a, b - a);
}

/* ------------------------------------------------------------------ */

std::string
Article::get(const char *name) const
{
   for(auto& f : fields) if(!strcasecmp_pbx(f.first.c_str(), name)) return f.second;
   return "";
}

bool
Article::has(const char *name) const
{
   for(auto& f : fields) if(!strcasecmp_pbx(f.first.c_str(), name)) return true;
   return false;
}

void
Article::parse(const std::vector<std::string>& lines)
{
   fields.clear();
   body.clear();
   size_t i = 0;
   for(; i < lines.size(); i++)
   {
      const std::string& l = lines[i];
      if(l.empty()) { i++; break; }
      if((l[0] == ' ' || l[0] == '\t') && !fields.empty())
      {
         fields.back().second += " " + trim(l);
         continue;
      }
      size_t c = l.find(':');
      if(c == std::string::npos) continue;
      fields.push_back({ trim(l.substr(0, c)), trim(l.substr(c + 1)) });
   }
   for(; i < lines.size(); i++) body.push_back(lines[i]);
}

/* ------------------------------------------------------------------ */

int
strcasecmp_pbx(const char *a, const char *b)
{
   for(; *a && *b; a++, b++)
   {
      int d = tolower((unsigned char)*a) - tolower((unsigned char)*b);
      if(d) return d;
   }
   return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

void
mail_name_addr(const std::string& fieldIn, std::string& name, std::string& addr)
{
   std::string f = trim(decode_words(fieldIn));
   name.clear(); addr.clear();
   size_t lt = f.find('<'), gt = f.rfind('>');
   if(lt != std::string::npos && gt != std::string::npos && gt > lt)
   {
      addr = trim(f.substr(lt + 1, gt - lt - 1));
      name = trim(f.substr(0, lt));
   }
   else
   {
      size_t lp = f.find('('), rp = f.rfind(')');
      if(lp != std::string::npos && rp != std::string::npos && rp > lp)
      {
         name = trim(f.substr(lp + 1, rp - lp - 1));
         addr = trim(f.substr(0, lp));
      }
      else
         addr = f;
   }
   if(name.size() >= 2 && name.front() == '"' && name.back() == '"') name = name.substr(1, name.size() - 2);
   std::string n;
   for(size_t i = 0; i < name.size(); i++)
   {
      if(name[i] == '\\' && i + 1 < name.size()) { n += name[++i]; continue; }
      n += name[i];
   }
   name = trim(n);
   if(name.empty())
   {
      name = addr;
      size_t at = name.find('@');
      if(at != std::string::npos && at > 0) name = name.substr(0, at);
   }
}

/* ---- character sets ------------------------------------------------ */

static const unsigned short CP437_HI[128] = {
   0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
   0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, 0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
   0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA, 0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
   0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
   0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
   0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
   0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4, 0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
   0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248, 0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0 };

/* Windows-1252 0x80-0x9F */
static const unsigned short W1252[32] = {
   0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
   0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178 };

static void
put_utf8(std::string& o, unsigned u)
{
   if(u < 0x80) o += char(u);
   else if(u < 0x800) { o += char(0xC0 | (u >> 6)); o += char(0x80 | (u & 0x3F)); }
   else if(u < 0x10000) { o += char(0xE0 | (u >> 12)); o += char(0x80 | ((u >> 6) & 0x3F)); o += char(0x80 | (u & 0x3F)); }
   else { o += char(0xF0 | (u >> 18)); o += char(0x80 | ((u >> 12) & 0x3F)); o += char(0x80 | ((u >> 6) & 0x3F)); o += char(0x80 | (u & 0x3F)); }
}

/* next code point of UTF-8 (bytes that aren't UTF-8 are taken as Windows-1252) */
static unsigned
next_utf8(const std::string& s, size_t& i)
{
   unsigned char c = s[i];
   int n = (c >= 0xC2 && c < 0xE0) ? 1 : (c >= 0xE0 && c < 0xF0) ? 2 : (c >= 0xF0 && c < 0xF5) ? 3 : 0;
   if(n)
   {
      unsigned u = c & (0x3F >> n);
      bool ok = true;
      for(int k = 1; k <= n; k++)
      {
         if(i + k >= s.size() || (s[i + k] & 0xC0) != 0x80) { ok = false; break; }
         u = (u << 6) | (s[i + k] & 0x3F);
      }
      if(ok) { i += n + 1; return u; }
   }
   i++;
   if(c >= 0x80 && c < 0xA0 && W1252[c - 0x80]) return W1252[c - 0x80];
   return c;
}

bool
is_ascii(const std::string& s)
{
   for(unsigned char c : s) if(c >= 0x80) return false;
   return true;
}

static bool
valid_utf8(const std::string& s)
{
   for(size_t i = 0; i < s.size();)
   {
      unsigned char c = s[i];
      if(c < 0x80) { i++; continue; }
      int n = (c >= 0xC2 && c < 0xE0) ? 1 : (c >= 0xE0 && c < 0xF0) ? 2 : (c >= 0xF0 && c < 0xF5) ? 3 : -1;
      if(n < 0) return false;
      for(int k = 1; k <= n; k++) if(i + k >= s.size() || (s[i + k] & 0xC0) != 0x80) return false;
      i += n + 1;
   }
   return true;
}

std::string
to_utf8(const std::string& s, const std::string& charsetIn)
{
   std::string cs = lower(trim(charsetIn));
   if(!cs.empty() && cs.front() == '"') cs = cs.substr(1, cs.size() - 2);
   if(is_ascii(s)) return s;
   if(cs == "utf-8" || cs == "utf8" || (cs.empty() && valid_utf8(s))) return s;
   std::string o;
   if(cs == "ibm437" || cs == "cp437" || cs == "437")
   {
      for(unsigned char c : s) put_utf8(o, c < 0x80 ? c : CP437_HI[c - 0x80]);
      return o;
   }
   /* ISO-8859-1 / -15 / Windows-1252 / unknown: Latin-1 with 1252's extras */
   for(unsigned char c : s)
      put_utf8(o, c >= 0x80 && c < 0xA0 && W1252[c - 0x80] ? W1252[c - 0x80] : c);
   return o;
}

std::string
cp437_to_utf8(const std::string& s)
{
   std::string o;
   for(unsigned char c : s) put_utf8(o, c < 0x80 ? c : CP437_HI[c - 0x80]);
   return o;
}

std::string
utf8_to_cp437(const std::string& s)
{
   static const std::map<unsigned, unsigned char> rev = [] {      /* made once, also when threads ask together (pbxweb) */
      std::map<unsigned, unsigned char> m;
      for(int i = 0; i < 128; i++) m[CP437_HI[i]] = (unsigned char)(0x80 + i);
      return m; }();
   std::string o;
   for(size_t i = 0; i < s.size();)
   {
      unsigned u = next_utf8(s, i);
      if(u < 0x80) { o += char(u); continue; }
      auto it = rev.find(u);
      if(it != rev.end()) { o += char(it->second); continue; }
      switch(u)
      {
         case 0x2018: case 0x2019: case 0x201A: case 0x2032: o += '\''; break;
         case 0x201C: case 0x201D: case 0x201E: case 0x2033: o += '"'; break;
         case 0x2013: case 0x2014: case 0x2015: case 0x2212: o += '-'; break;
         case 0x2026: o += "..."; break;
         case 0x2022: o += char(0xF9); break;
         case 0x20AC: o += "EUR"; break;
         case 0x2122: o += "(TM)"; break;
         case 0x00A9: o += "(C)"; break;
         case 0x00AE: o += "(R)"; break;
         case 0x2039: o += '<'; break;
         case 0x203A: o += '>'; break;
         case 0x02C6: o += '^'; break;
         case 0x02DC: o += '~'; break;
         case 0x00A0: case 0x2002: case 0x2003: case 0x2009: case 0x200A: o += ' '; break;
         case 0x200B: case 0x200C: case 0x200D: case 0xFEFF: case 0xFE0F: break;
         case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3: o += 'A'; break;
         case 0x00C8: case 0x00CA: case 0x00CB: o += 'E'; break;
         case 0x00CC: case 0x00CD: case 0x00CE: case 0x00CF: o += 'I'; break;
         case 0x00D2: case 0x00D3: case 0x00D4: case 0x00D5: case 0x00D8: o += 'O'; break;
         case 0x00D9: case 0x00DA: case 0x00DB: o += 'U'; break;
         case 0x00E3: o += 'a'; break;
         case 0x00F5: case 0x00F8: o += 'o'; break;
         case 0x00FD: o += 'y'; break;
         case 0x0160: o += 'S'; break; case 0x0161: o += 's'; break;
         case 0x017D: o += 'Z'; break; case 0x017E: o += 'z'; break;
         case 0x0152: o += "OE"; break; case 0x0153: o += "oe"; break;
         case 0x0178: o += 'Y'; break;
         default: o += '?'; break;
      }
   }
   return o;
}

std::string
to_ascii(const std::string& s)
{
   std::string o;
   for(unsigned char c : s)
   {
      if(c < 0x80) { o += char(c); continue; }
      std::string u;
      put_utf8(u, CP437_HI[c - 0x80]);
      unsigned v = CP437_HI[c - 0x80];
      if(v >= 0x2500 && v < 0x2580) o += (v == 0x2502 || v == 0x2551) ? '|' : (v == 0x2500 || v == 0x2550) ? '-' : '+';
      else if(v >= 0x2580 && v < 0x25A1) o += '#';
      else
      {
         std::string a = utf8_to_cp437(u);
         /* accented letters: drop the accent */
         static const char *acc = "CueaaaaceeeiiiAAEaAooouuyOU";
         o += (c - 0x80) < 27 ? acc[c - 0x80] : (a.size() == 1 && (unsigned char)a[0] < 0x80 ? a[0] : '?');
      }
   }
   return o;
}

/* ---- MIME ------------------------------------------------------------ */

static int
hexval(int c)
{
   if(c >= '0' && c <= '9') return c - '0';
   if(c >= 'a' && c <= 'f') return c - 'a' + 10;
   if(c >= 'A' && c <= 'F') return c - 'A' + 10;
   return -1;
}

static std::string
base64_decode(const std::string& in)
{
   static int T[256];
   static bool init = false;
   if(!init)
   {
      for(int i = 0; i < 256; i++) T[i] = -1;
      const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
      for(int i = 0; i < 64; i++) T[(unsigned char)a[i]] = i;
      init = true;
   }
   std::string o;
   int val = 0, bits = -8;
   for(unsigned char c : in)
   {
      if(T[c] < 0) continue;
      val = (val << 6) + T[c];
      bits += 6;
      if(bits >= 0) { o += char((val >> bits) & 0xFF); bits -= 8; }
   }
   return o;
}

static std::string
qp_decode(const std::string& in, bool header)
{
   std::string o;
   for(size_t i = 0; i < in.size(); i++)
   {
      char c = in[i];
      if(header && c == '_') { o += ' '; continue; }
      if(c == '=' && i + 2 < in.size() && hexval(in[i + 1]) >= 0 && hexval(in[i + 2]) >= 0)
      {
         o += char(hexval(in[i + 1]) * 16 + hexval(in[i + 2]));
         i += 2;
         continue;
      }
      o += c;
   }
   return o;
}

std::string
decode_words(const std::string& s)
{
   std::string o;
   size_t i = 0;
   bool lastWasWord = false;
   while(i < s.size())
   {
      size_t st = s.find("=?", i);
      if(st == std::string::npos) { o += s.substr(i); break; }
      size_t q1 = s.find('?', st + 2);
      size_t q2 = q1 == std::string::npos ? q1 : s.find('?', q1 + 1);
      size_t en = q2 == std::string::npos ? q2 : s.find("?=", q2 + 1);
      if(en == std::string::npos) { o += s.substr(i); break; }
      std::string between = s.substr(i, st - i);
      if(!(lastWasWord && trim(between).empty())) o += between;   /* space between words goes */
      std::string cs = s.substr(st + 2, q1 - st - 2);
      size_t star = cs.find('*'); if(star != std::string::npos) cs.erase(star);
      char enc = (char)toupper((unsigned char)s[q1 + 1]);
      std::string data = s.substr(q2 + 1, en - q2 - 1);
      std::string raw = enc == 'B' ? base64_decode(data) : qp_decode(data, true);
      o += to_utf8(raw, cs);
      i = en + 2;
      lastWasWord = true;
   }
   return o;
}

std::string
encode_words(const std::string& utf8)
{
   if(is_ascii(utf8)) return utf8;
   static const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   std::string o = "=?UTF-8?B?";
   size_t i = 0;
   for(; i + 2 < utf8.size(); i += 3)
   {
      unsigned v = ((unsigned char)utf8[i] << 16) | ((unsigned char)utf8[i + 1] << 8) | (unsigned char)utf8[i + 2];
      o += a[(v >> 18) & 63]; o += a[(v >> 12) & 63]; o += a[(v >> 6) & 63]; o += a[v & 63];
   }
   if(i < utf8.size())
   {
      unsigned v = (unsigned char)utf8[i] << 16;
      if(i + 1 < utf8.size()) v |= (unsigned char)utf8[i + 1] << 8;
      o += a[(v >> 18) & 63]; o += a[(v >> 12) & 63];
      o += i + 1 < utf8.size() ? a[(v >> 6) & 63] : '=';
      o += '=';
   }
   return o + "?=";
}

/* a header parameter: Content-Type: text/plain; charset="x"; boundary=y */
static std::string
param(const std::string& field, const char *name)
{
   std::string lf = lower(field);
   std::string key = std::string(name) + "=";
   size_t p = 0;
   while((p = lf.find(key, p)) != std::string::npos)
   {
      if(p == 0 || lf[p - 1] == ';' || lf[p - 1] == ' ' || lf[p - 1] == '\t')
      {
         std::string v = field.substr(p + key.size());
         if(!v.empty() && v[0] == '"')
         {
            size_t e = v.find('"', 1);
            return v.substr(1, e == std::string::npos ? std::string::npos : e - 1);
         }
         size_t e = v.find_first_of("; \t");
         return v.substr(0, e);
      }
      p += key.size();
   }
   return "";
}

static std::vector<std::string>
split_lines(const std::string& s)
{
   std::vector<std::string> v;
   size_t a = 0;
   while(a <= s.size())
   {
      size_t e = s.find('\n', a);
      std::string l = s.substr(a, e == std::string::npos ? std::string::npos : e - a);
      if(!l.empty() && l.back() == '\r') l.pop_back();
      v.push_back(l);
      if(e == std::string::npos) break;
      a = e + 1;
   }
   if(!v.empty() && v.back().empty()) v.pop_back();
   return v;
}

static std::vector<std::string>
decode_part(const std::string& cte, const std::string& charset, const std::vector<std::string>& lines)
{
   std::string e = lower(trim(cte));
   std::string raw;
   if(e == "base64")
   {
      std::string all;
      for(auto& l : lines) all += l;
      raw = base64_decode(all);
   }
   else if(e == "quoted-printable")
   {
      for(auto& l : lines)
      {
         std::string t = l;
         while(!t.empty() && (t.back() == ' ' || t.back() == '\t')) t.pop_back();
         if(!t.empty() && t.back() == '=') { t.pop_back(); raw += qp_decode(t, false); }
         else raw += qp_decode(t, false) + "\n";
      }
   }
   else
   {
      for(auto& l : lines) raw += l + "\n";
   }
   return split_lines(to_utf8(raw, charset));
}

std::vector<std::string>
article_text(const Article& a, bool& hadNonText)
{
   hadNonText = false;
   std::string ct = a.get("Content-Type");
   std::string lct = lower(ct);
   if(lct.compare(0, 10, "multipart/") == 0)
   {
      std::string b = param(ct, "boundary");
      if(!b.empty())
      {
         std::string start = "--" + b, end = "--" + b + "--";
         std::vector<std::vector<std::string>> parts;
         bool in = false;
         for(auto& l : a.body)
         {
            if(l == end) break;
            if(l == start) { parts.emplace_back(); in = true; continue; }
            if(in) parts.back().push_back(l);
         }
         std::vector<std::string> best;
         bool found = false;
         for(auto& p : parts)
         {
            Article sub;
            sub.parse(p);
            std::string sct = lower(sub.get("Content-Type"));
            if(!found && (sct.empty() || sct.compare(0, 10, "text/plain") == 0))
            {
               best = decode_part(sub.get("Content-Transfer-Encoding"), param(sub.get("Content-Type"), "charset"), sub.body);
               found = true;
            }
            else if(!found && sct.compare(0, 10, "multipart/") == 0)
            {
               bool dummy;
               best = article_text(sub, dummy);
               found = !best.empty();
            }
            else hadNonText = true;
         }
         return best;
      }
   }
   return decode_part(a.get("Content-Transfer-Encoding"), param(ct, "charset"), a.body);
}

/* ---- dates --------------------------------------------------------- */

static time_t
utc_mktime(struct tm *t)
{
#ifdef _WIN32
   return _mkgmtime(t);
#else
   return timegm(t);
#endif
}

time_t
parse_date(const std::string& sIn)
{
   static const char *mon[] = { "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec" };
   std::string s = sIn;
   size_t comma = s.find(',');
   if(comma != std::string::npos) s = s.substr(comma + 1);
   char ms[8] = "", zone[16] = "";
   int d = 0, y = 0, H = 0, M = 0, S = 0;
   int n = sscanf(s.c_str(), " %d %3s %d %d:%d:%d %15s", &d, ms, &y, &H, &M, &S, zone);
   if(n < 5)
   {
      n = sscanf(s.c_str(), " %d %3s %d %d:%d %15s", &d, ms, &y, &H, &M, zone);
      S = 0;
      if(n < 5) return -1;
   }
   int m = -1;
   for(int i = 0; i < 12; i++) if(lower(ms) == mon[i]) m = i;
   if(m < 0) return -1;
   if(y < 50) y += 2000; else if(y < 100) y += 1900;
   struct tm t;
   memset(&t, 0, sizeof t);
   t.tm_year = y - 1900; t.tm_mon = m; t.tm_mday = d; t.tm_hour = H; t.tm_min = M; t.tm_sec = S;
   time_t r = utc_mktime(&t);
   int off = 0;
   if(zone[0] == '+' || zone[0] == '-')
   {
      int z = atoi(zone + 1);
      off = (z / 100) * 3600 + (z % 100) * 60;
      if(zone[0] == '-') off = -off;
   }
   else
   {
      std::string zz = lower(zone);
      if(zz == "est") off = -5 * 3600; else if(zz == "edt") off = -4 * 3600;
      else if(zz == "cst") off = -6 * 3600; else if(zz == "cdt") off = -5 * 3600;
      else if(zz == "mst") off = -7 * 3600; else if(zz == "mdt") off = -6 * 3600;
      else if(zz == "pst") off = -8 * 3600; else if(zz == "pdt") off = -7 * 3600;
   }
   return r - off;
}

std::string
format_date(time_t t)
{
   struct tm lt = *localtime(&t);
   struct tm gt = *gmtime(&t);
   long off = (long)(utc_mktime(&lt) - utc_mktime(&gt)) / 60;
   char z[8];
   snprintf(z, sizeof z, "%c%02ld%02ld", off < 0 ? '-' : '+', labs(off) / 60, labs(off) % 60);
   static const char *dn[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
   static const char *mn[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
   char b[64];
   snprintf(b, sizeof b, "%s, %d %s %d %02d:%02d:%02d %s", dn[lt.tm_wday], lt.tm_mday, mn[lt.tm_mon],
            lt.tm_year + 1900, lt.tm_hour, lt.tm_min, lt.tm_sec, z);
   return b;
}

/* ---- binaries ------------------------------------------------------ */

unsigned long
crc32_of(const std::string& s)
{
   static unsigned long T[256];
   static bool init = false;
   if(!init)
   {
      for(unsigned long i = 0; i < 256; i++)
      {
         unsigned long c = i;
         for(int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320UL ^ (c >> 1) : c >> 1;
         T[i] = c;
      }
      init = true;
   }
   unsigned long c = 0xFFFFFFFFUL;
   for(unsigned char b : s) c = T[(c ^ b) & 0xFF] ^ (c >> 8);
   return (c ^ 0xFFFFFFFFUL) & 0xFFFFFFFFUL;
}

static std::string
yparam(const std::string& l, const char *key)
{
   std::string k = std::string(" ") + key + "=";
   size_t p = l.find(k);
   if(p == std::string::npos) return "";
   if(std::string(key) == "name") return trim(l.substr(p + k.size()));
   size_t e = l.find(' ', p + k.size());
   return l.substr(p + k.size(), e == std::string::npos ? std::string::npos : e - p - k.size());
}

std::vector<Attachment>
decode_attachments(const std::vector<std::string>& lines)
{
   std::vector<Attachment> out;
   for(size_t i = 0; i < lines.size(); i++)
   {
      const std::string& l = lines[i];
      if(l.compare(0, 8, "=ybegin ") == 0)
      {
         std::string total = yparam(l, "total");
         std::string part = yparam(l, "part");
         if((!total.empty() && atoi(total.c_str()) > 1) || (!part.empty() && atoi(part.c_str()) > 1)) continue;   /* multipart: skip */
         Attachment a;
         a.name = yparam(l, "name");
         long size = atol(yparam(l, "size").c_str());
         size_t j = i + 1;
         if(!part.empty() && j < lines.size() && lines[j].compare(0, 7, "=ypart ") == 0)
         {
            if(atol(yparam(lines[j], "begin").c_str()) != 1 || atol(yparam(lines[j], "end").c_str()) != size) continue;
            j++;
         }
         for(; j < lines.size(); j++)
         {
            const std::string& d = lines[j];
            if(d.compare(0, 6, "=yend ") == 0)
            {
               std::string crc = yparam(d, "pcrc32");
               if(crc.empty()) crc = yparam(d, "crc32");
               a.complete = (long)a.data.size() == size &&
                            (crc.empty() || strtoul(crc.c_str(), nullptr, 16) == crc32_of(a.data));
               break;
            }
            for(size_t k = 0; k < d.size(); k++)
            {
               unsigned char c = d[k];
               if(c == '=' && k + 1 < d.size()) { c = (unsigned char)(d[++k] - 64); }
               a.data += char((unsigned char)(c - 42));
            }
         }
         i = j;
         out.push_back(a);
      }
      else if(l.compare(0, 6, "begin ") == 0 && l.size() > 10 && isdigit((unsigned char)l[6]))
      {
         Attachment a;
         size_t sp = l.find(' ', 6);
         a.name = sp == std::string::npos ? "file" : trim(l.substr(sp + 1));
         size_t j = i + 1;
         for(; j < lines.size(); j++)
         {
            const std::string& d = lines[j];
            if(d == "end") { a.complete = true; break; }
            if(d.empty()) continue;
            int n = (d[0] - 32) & 63;
            std::string bytes;
            for(size_t k = 1; k < d.size() && (int)bytes.size() < n; k += 4)
            {
               auto v = [&](size_t x) { return x < d.size() ? ((d[x] - 32) & 63) : 0; };
               unsigned q = (v(k) << 18) | (v(k + 1) << 12) | (v(k + 2) << 6) | v(k + 3);
               bytes += char((q >> 16) & 0xFF); bytes += char((q >> 8) & 0xFF); bytes += char(q & 0xFF);
            }
            bytes.resize(std::min<size_t>(bytes.size(), (size_t)n));
            a.data += bytes;
         }
         i = j;
         out.push_back(a);
      }
   }
   return out;
}

/* ---- MIME parts (PB-X mail) ------------------------------------------ */

static std::string
decode_bytes(const std::string& cte, const std::vector<std::string>& lines)
{
   std::string e = lower(trim(cte)), raw;
   if(e == "base64")
   {
      std::string all;
      for(auto& l : lines) all += l;
      return base64_decode(all);
   }
   if(e == "quoted-printable")
   {
      for(auto& l : lines)
      {
         std::string t = l;
         while(!t.empty() && (t.back() == ' ' || t.back() == '\t')) t.pop_back();
         if(!t.empty() && t.back() == '=') { t.pop_back(); raw += qp_decode(t, false); }
         else raw += qp_decode(t, false) + "\r\n";
      }
      return raw;
   }
   for(auto& l : lines) raw += l + "\r\n";
   return raw;
}

void
mime_walk(const Article& a, const std::function<void(const MimePart&)>& fn, int depth)
{
   std::string ct = a.get("Content-Type");
   if(lower(ct).compare(0, 10, "multipart/") == 0 && depth < 10)
   {
      std::string b = param(ct, "boundary");
      if(!b.empty())
      {
         std::string start = "--" + b, end = "--" + b + "--";
         std::vector<std::vector<std::string>> parts;
         bool in = false;
         for(auto& l : a.body)
         {
            if(l == end) break;
            if(l == start) { parts.emplace_back(); in = true; continue; }
            if(in) parts.back().push_back(l);
         }
         for(auto& p : parts)
         {
            Article sub;
            sub.parse(p);
            mime_walk(sub, fn, depth + 1);
         }
         return;
      }
   }
   MimePart m;
   m.type = lower(trim(ct.substr(0, ct.find(';'))));
   if(m.type.empty()) m.type = "text/plain";
   m.charset = param(ct, "charset");
   std::string cd = a.get("Content-Disposition");
   m.filename = decode_words(param(cd, "filename"));
   if(m.filename.empty()) m.filename = decode_words(param(ct, "name"));
   m.attachment = lower(cd).compare(0, 10, "attachment") == 0 || !m.filename.empty();
   m.data = decode_bytes(a.get("Content-Transfer-Encoding"), a.body);
   fn(m);
}
