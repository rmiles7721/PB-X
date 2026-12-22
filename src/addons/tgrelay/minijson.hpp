/*
 * minijson.hpp - just enough JSON for the Telegram add-on: parse a reply
 * into values, and write a string the way Python's json.dumps(...,
 * ensure_ascii=False) does.
 */
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace mj {

struct Value
{
   enum Type { Null, Bool, Number, String, Array, Object } type = Null;
   bool        b = false;
   double      n = 0;
   std::string s;                                  /* UTF-8 */
   std::vector<Value>             a;
   std::map<std::string, Value>   o;

   const Value& operator[](const char *k) const
   {
      static Value none;
      if(type != Object) return none;
      auto it = o.find(k);
      return it == o.end() ? none : it->second;
   }
   bool has(const char *k) const { return type == Object && o.count(k); }
   std::string str() const
   {
      if(type == String) return s;
      if(type == Number)
      {
         char buf[64];
         if(n == (double)(long long)n) snprintf(buf, sizeof buf, "%lld", (long long)n);
         else snprintf(buf, sizeof buf, "%.17g", n);
         return buf;
      }
      if(type == Bool) return b ? "true" : "false";
      return "";
   }
   long long num() const { return type == Number ? (long long)n : (type == String ? atoll(s.c_str()) : 0); }
   bool truthy() const { return type == Bool ? b : type == Number ? n != 0 : type == String ? !s.empty() : type != Null; }
};

class Parser
{
public:
   explicit Parser(const std::string& t) : p(t.c_str()), e(t.c_str() + t.size()) {}
   bool parse(Value& v) { ws(); if(!value(v)) return false; ws(); return p == e; }

private:
   const char *p, *e;
   void ws() { while(p < e && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++; }

   static void utf8(std::string& out, unsigned c)
   {
      if(c < 0x80) out += char(c);
      else if(c < 0x800) { out += char(0xC0 | (c >> 6)); out += char(0x80 | (c & 0x3F)); }
      else if(c < 0x10000) { out += char(0xE0 | (c >> 12)); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
      else { out += char(0xF0 | (c >> 18)); out += char(0x80 | ((c >> 12) & 0x3F)); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
   }
   bool hex4(unsigned& c)
   {
      if(e - p < 4) return false;
      c = 0;
      for(int i = 0; i < 4; i++)
      {
         char h = *p++;
         c <<= 4;
         if(h >= '0' && h <= '9') c |= h - '0';
         else if(h >= 'a' && h <= 'f') c |= h - 'a' + 10;
         else if(h >= 'A' && h <= 'F') c |= h - 'A' + 10;
         else return false;
      }
      return true;
   }
   bool string(std::string& out)
   {
      if(p >= e || *p != '"') return false;
      p++;
      while(p < e && *p != '"')
      {
         if(*p != '\\') { out += *p++; continue; }
         p++;
         if(p >= e) return false;
         char c = *p++;
         switch(c)
         {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u':
            {
               unsigned u;
               if(!hex4(u)) return false;
               if(u >= 0xD800 && u < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u')
               {
                  const char *save = p;
                  p += 2;
                  unsigned lo;
                  if(hex4(lo) && lo >= 0xDC00 && lo < 0xE000) u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
                  else p = save;
               }
               utf8(out, u);
               break;
            }
            default: return false;
         }
      }
      if(p >= e) return false;
      p++;
      return true;
   }
   bool value(Value& v)
   {
      ws();
      if(p >= e) return false;
      if(*p == '{')
      {
         v.type = Value::Object; p++; ws();
         if(p < e && *p == '}') { p++; return true; }
         for(;;)
         {
            ws();
            std::string k;
            if(!string(k)) return false;
            ws();
            if(p >= e || *p != ':') return false;
            p++;
            Value x;
            if(!value(x)) return false;
            v.o[k] = std::move(x);
            ws();
            if(p < e && *p == ',') { p++; continue; }
            if(p < e && *p == '}') { p++; return true; }
            return false;
         }
      }
      if(*p == '[')
      {
         v.type = Value::Array; p++; ws();
         if(p < e && *p == ']') { p++; return true; }
         for(;;)
         {
            Value x;
            if(!value(x)) return false;
            v.a.push_back(std::move(x));
            ws();
            if(p < e && *p == ',') { p++; continue; }
            if(p < e && *p == ']') { p++; return true; }
            return false;
         }
      }
      if(*p == '"') { v.type = Value::String; return string(v.s); }
      if(e - p >= 4 && !strncmp(p, "true", 4))  { v.type = Value::Bool; v.b = true; p += 4; return true; }
      if(e - p >= 5 && !strncmp(p, "false", 5)) { v.type = Value::Bool; v.b = false; p += 5; return true; }
      if(e - p >= 4 && !strncmp(p, "null", 4))  { v.type = Value::Null; p += 4; return true; }
      char *end = nullptr;
      std::string num(p, std::min<size_t>(64, size_t(e - p)));
      double d = strtod(num.c_str(), &end);
      if(end == num.c_str()) return false;
      v.type = Value::Number; v.n = d;
      p += end - num.c_str();
      return true;
   }
};

inline bool parse(const std::string& text, Value& v) { return Parser(text).parse(v); }

/* a JSON string literal like Python's json.dumps(s, ensure_ascii=False) */
inline std::string quote(const std::string& s)
{
   std::string o = "\"";
   for(unsigned char c : s)
   {
      switch(c)
      {
         case '"':  o += "\\\""; break;
         case '\\': o += "\\\\"; break;
         case '\n': o += "\\n"; break;
         case '\r': o += "\\r"; break;
         case '\t': o += "\\t"; break;
         case '\b': o += "\\b"; break;
         case '\f': o += "\\f"; break;
         default:
            if(c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
            else o += char(c);
      }
   }
   return o + "\"";
}

}  // namespace mj
