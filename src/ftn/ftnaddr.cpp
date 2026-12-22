/*
 * ftnaddr.cpp - FidoNet addresses (see ftnaddr.hpp)
 */
#include "ftnaddr.hpp"
#include <cctype>
#include <cstdio>
#include <cstdlib>

std::string
ftn_lower(std::string s)
{
   for(char& c : s) c = char(tolower((unsigned char)c));
   return s;
}

static bool
num(const std::string& s, size_t& i, int& out)
{
   size_t b = i;
   long v = 0;
   while(i < s.size() && isdigit((unsigned char)s[i]))
   {
      v = v * 10 + (s[i] - '0');
      if(v > 65535) return false;
      i++;
   }
   if(i == b) return false;
   out = int(v);
   return true;
}

bool
FtnAddr::parse(const std::string& in, const FtnAddr *def)
{
   std::string s;
   for(char c : in) if(!isspace((unsigned char)c)) s += c;
   FtnAddr r;
   if(def) { r.zone = def->zone; r.net = def->net; r.node = def->node; r.domain = def->domain; }
   r.point = 0;

   size_t at = s.find('@');
   if(at != std::string::npos)
   {
      r.domain = ftn_lower(s.substr(at + 1));
      if(r.domain.size() > 8) r.domain.resize(8);
      s.resize(at);
   }
   if(s.empty()) return false;

   size_t i = 0;
   int a = 0;
   bool haveZone = s.find(':') != std::string::npos;
   bool haveNet = s.find('/') != std::string::npos;
   if(haveZone)
   {
      if(!num(s, i, a) || i >= s.size() || s[i] != ':') return false;
      if(a != r.zone && at == std::string::npos) r.domain.clear();   // another zone: def's domain doesn't apply
      r.zone = a; i++;
      if(!haveNet) return false;
   }
   if(haveNet)
   {
      if(s[i] == '/') { if(!def) return false; }        // "/24" keeps the net
      else { if(!num(s, i, a)) return false; r.net = a; }
      if(i >= s.size() || s[i] != '/') return false;
      i++;
   }
   if(i < s.size() && s[i] != '.')
   {
      if(!num(s, i, a)) return false;
      r.node = a;
   }
   else if(!haveNet && !def) return false;
   if(i < s.size() && s[i] == '.')
   {
      i++;
      if(!num(s, i, a)) return false;
      r.point = a;
   }
   if(i != s.size()) return false;
   if(r.zone <= 0) return false;
   *this = r;
   return true;
}

std::string
FtnAddr::str(bool withPoint0, bool withDomain) const
{
   char b[64];
   if(point || withPoint0) snprintf(b, sizeof b, "%d:%d/%d.%d", zone, net, node, point);
   else snprintf(b, sizeof b, "%d:%d/%d", zone, net, node);
   std::string r = b;
   if(withDomain && !domain.empty()) r += "@" + domain;
   return r;
}

/* compare one component: "*" matches all */
static bool
part(const std::string& p, int v)
{
   if(p == "*") return true;
   if(p.empty()) return false;
   for(char c : p) if(!isdigit((unsigned char)c)) return false;
   return atoi(p.c_str()) == v;
}

bool
ftn_match(const std::string& pat0, const FtnAddr& a)
{
   std::string pat;
   for(char c : pat0) if(!isspace((unsigned char)c)) pat += c;
   size_t at = pat.find('@');
   if(at != std::string::npos)
   {
      std::string d = ftn_lower(pat.substr(at + 1));
      if(d != "*" && !a.domain.empty() && d != a.domain) return false;
      pat.resize(at);
   }
   if(pat == "*" || pat == "*:*/*.*" || pat == "*:*/*") return true;
   /* split zone:net/node.point; a trailing "*" component covers what follows */
   std::string z, n, f, p;
   size_t c = pat.find(':');
   if(c == std::string::npos) return false;
   z = pat.substr(0, c);
   std::string rest = pat.substr(c + 1);
   if(!part(z, a.zone)) return false;
   if(rest == "*") return true;
   size_t sl = rest.find('/');
   if(sl == std::string::npos) return false;
   n = rest.substr(0, sl);
   rest = rest.substr(sl + 1);
   if(!part(n, a.net)) return false;
   if(rest == "*") return true;
   size_t dot = rest.find('.');
   f = rest.substr(0, dot);
   p = dot == std::string::npos ? "0" : rest.substr(dot + 1);
   return part(f, a.node) && part(p, a.point);
}
