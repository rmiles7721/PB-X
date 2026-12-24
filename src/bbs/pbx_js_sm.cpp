/*
 * pbx_js_sm.cpp - PB-X: old JavaScript for Synchronet's doors
 *
 * Synchronet runs its scripts with SpiderMonkey 1.8.5.  The doors written
 * for it use things QuickJS does not have, or does in another way:
 *
 *  - "for each (var x in y)": becomes "for (var x of __pbxEach(y))".
 *  - const and top-level let: in SpiderMonkey 1.8.5 they are variables of
 *    the function or the global object.  A file can be loaded twice, and
 *    require() finds the names.  They become "var".
 *  - eval("function() {...}") gives the function.
 *  - XML literals (E4X) are read over, so the file loads; they are undefined.
 *  - error.fileName and error.lineNumber, toSource(), Date.toLocaleFormat(),
 *    the Array/String generics (Array.map(list, f)).
 *
 * The text is only changed in memory; line numbers stay the same.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "pbx_js_int.hpp"
#include <cctype>
#include <cstring>

static bool idc(char c) { return isalnum((unsigned char)c) || c == '_' || c == '$'; }

std::string pbx_js_modern(const std::string& s)
{
   std::string o;
   o.reserve(s.size() + 256);
   struct Each { int depth; bool in; };
   std::vector<Each> each;
   std::vector<int> tmpl;                 /* brace depth of open ${ } */
   int paren = 0, brace = 0;
   std::string last;                      /* last token: a / after it is a division or a regex */
   size_t i = 0, n = s.size();
   auto skipWs = [&](size_t p) { while(p < n && isspace((unsigned char)s[p])) p++; return p; };
   auto templ = [&]()                     /* after ` or after the } of ${ } */
   {
      while(i < n)
      {
         if(s[i] == '\\' && i + 1 < n) { o += s[i++]; o += s[i++]; continue; }
         if(s[i] == '`') { o += s[i++]; last = "x"; return; }
         if(s[i] == '$' && i + 1 < n && s[i + 1] == '{') { o += "${"; i += 2; tmpl.push_back(brace); last = "{"; return; }
         o += s[i++];
      }
   };
   while(i < n)
   {
      char c = s[i];
      if(isspace((unsigned char)c)) { o += c; i++; continue; }
      if(c == '/' && i + 1 < n && s[i + 1] == '/') { while(i < n && s[i] != '\n') o += s[i++]; continue; }
      if(c == '/' && i + 1 < n && s[i + 1] == '*')
      {
         size_t e = s.find("*/", i + 2);
         e = e == std::string::npos ? n : e + 2;
         o.append(s, i, e - i); i = e; continue;
      }
      if(c == '"' || c == '\'')
      {
         o += c; i++;
         while(i < n && s[i] != c && s[i] != '\n') { if(s[i] == '\\' && i + 1 < n) { if(s[i + 1] == '\r' && i + 2 < n) o += s[i++]; o += s[i++]; } o += s[i++]; }
         if(i < n) o += s[i++];
         last = "x"; continue;
      }
      if(c == '`') { o += c; i++; templ(); continue; }
      if(c == '/')
      {
         static const char *const kw[] = { "return", "typeof", "case", "in", "of", "delete", "void", "throw", "new", "else", "do", "instanceof", nullptr };
         bool regex = last.empty() || (last.size() == 1 && strchr("(,=:[!&|?{};+-*%~^<>", last[0]));
         for(int k = 0; kw[k]; k++) if(last == kw[k]) regex = true;
         if(!regex) { o += c; i++; last = "/"; continue; }
         bool cls = false;
         o += c; i++;
         while(i < n && s[i] != '\n' && (cls || s[i] != '/'))
         {
            if(s[i] == '\\' && i + 1 < n) o += s[i++];
            else if(s[i] == '[') cls = true;
            else if(s[i] == ']') cls = false;
            o += s[i++];
         }
         if(i < n && s[i] == '/') o += s[i++];
         while(i < n && idc(s[i])) o += s[i++];
         last = "x"; continue;
      }
      if(idc(c))
      {
         size_t b = i;
         while(i < n && idc(s[i])) i++;
         std::string w = s.substr(b, i - b);
         bool prop = last == ".";
         size_t nx = skipWs(i);
         char nc = nx < n ? s[nx] : 0;
         if(!prop && w == "for" && nc == 'e' && s.compare(nx, 4, "each") == 0 && !(nx + 4 < n && idc(s[nx + 4])))
         {
            size_t p = skipWs(nx + 4);
            if(p < n && s[p] == '(')
            {
               o += "for"; o.append(s, i, nx - i); o.append(s, nx + 4, p - nx - 4); o += '(';
               i = p + 1; paren++;
               each.push_back({ paren, false });
               last = "("; continue;
            }
         }
         if(!prop && w == "eval" && nc == '(')            /* eval("function() {...}") is a value there */
         {
            o += "eval"; o.append(s, i, nx - i); o += "(__pbxEval(";
            i = nx + 1; paren++;
            each.push_back({ paren, true });
            last = "("; continue;
         }
         if(!prop && w == "in" && !each.empty() && !each.back().in && each.back().depth == paren)
         {
            each.back().in = true;
            o += "of __pbxEach("; last = "("; continue;
         }
         if(!prop && nc != ':' && nc != '=' && nc != ')' && nc != ',' && nc != ';' &&
            (w == "const" || (w == "let" && brace == 0 && paren == 0 && (idc(nc) || nc == '[' || nc == '{')))) w = "var";
         o += w; last = w; continue;
      }
      if(c == '<' && i + 1 < n && (isalpha((unsigned char)s[i + 1]) || s[i + 1] == '{' || s[i + 1] == '>') &&
         (last == "return" || (last.size() == 1 && strchr("(,=:[!&|?", last[0]))))
      {
         /* an XML literal (E4X): PB-X has no XML objects; the value is undefined */
         int depth = 0, br = 0;
         o += "undefined";
         while(i < n)
         {
            if(s[i] == '\n') o += '\n';
            if(s[i] == '{') br++;
            else if(s[i] == '}') br--;
            else if(!br && s[i] == '<') depth += (i + 1 < n && s[i + 1] == '/') ? -1 : 1;
            else if(!br && s[i] == '>') { if(s[i - 1] == '/') depth--; if(depth <= 0) { i++; break; } }
            i++;
         }
         last = "x"; continue;
      }
      if(c == '(') paren++;
      if(c == ')')
      {
         if(!each.empty() && each.back().depth == paren) { if(each.back().in) o += ')'; each.pop_back(); }
         paren--;
      }
      if(c == '{') brace++;
      if(c == '}')
      {
         if(!tmpl.empty() && tmpl.back() == brace) { tmpl.pop_back(); o += c; i++; templ(); continue; }
         brace--;
      }
      o += c; i++;
      if((c == '+' || c == '-') && last == std::string(1, c)) last = "x";       /* x++ / 2 */
      else last = (c == ')' || c == ']') ? "x" : std::string(1, c);
   }
   return o;
}

/* what SpiderMonkey 1.8.5 has besides */
const char *const pbx_js_prelude = R"JS((function (g) {
function hide(o, n, v) { if (!(n in o)) Object.defineProperty(o, n, { value: v, writable: true, configurable: true, enumerable: false }); }
hide(g, '__pbxEach', function* (o) { if (o !== undefined && o !== null) for (var k in o) yield o[k]; });
hide(g, '__pbxEval', function (s) { return typeof s === 'string' && /^\s*function\s*\(/.test(s) ? '(' + s.replace(/;\s*$/, '') + ')' : s; });
function frame(e) { return /\(?([^\s()][^()\n]*):(\d+):\d+\)?/.exec(String(e.stack || '').replace(/^\s*at\s+/mg, '')); }
Object.defineProperty(Error.prototype, 'fileName', { configurable: true, get: function () { var m = frame(this); return m ? m[1].replace(/^.*\(/, '') : ''; }, set: function (v) { Object.defineProperty(this, 'fileName', { value: v, writable: true, configurable: true }); } });
Object.defineProperty(Error.prototype, 'lineNumber', { configurable: true, get: function () { var m = frame(this); return m ? Number(m[2]) : 0; }, set: function (v) { Object.defineProperty(this, 'lineNumber', { value: v, writable: true, configurable: true }); } });
function src(v, seen) {
 if (v === undefined) return '(void 0)';
 if (v === null) return 'null';
 switch (typeof v) {
  case 'string': return JSON.stringify(v);
  case 'function': return v.toString();
  case 'object': break;
  default: return String(v);
 }
 if (seen.indexOf(v) >= 0) return '{}';
 seen = seen.concat([v]);
 if (v instanceof Date) return '(new Date(' + v.getTime() + '))';
 if (v instanceof RegExp) return v.toString();
 if (v instanceof Error) return '(new ' + v.name + '(' + JSON.stringify(v.message) + '))';
 if (Array.isArray(v)) return '[' + v.map(function (x) { return src(x, seen); }).join(', ') + ']';
 var a = [];
 Object.keys(v).forEach(function (k) { a.push((/^[A-Za-z_$][\w$]*$/.test(k) ? k : JSON.stringify(k)) + ':' + src(v[k], seen)); });
 return '{' + a.join(', ') + '}';
}
hide(Object.prototype, 'toSource', function () { var v = this.valueOf(); var t = src(v, []); return typeof v === 'object' && !Array.isArray(v) && t[0] === '{' ? '(' + t + ')' : t; });
hide(g, 'uneval', function (v) { return src(v, []); });
hide(Date.prototype, 'toLocaleFormat', function (f) { return g.strftime(f || '%c', Math.floor(this.getTime() / 1000)); });
['forEach', 'map', 'filter', 'some', 'every', 'indexOf', 'lastIndexOf', 'join', 'slice', 'push', 'concat', 'sort', 'reverse'].forEach(function (n) { hide(Array, n, function (a) { return Array.prototype[n].apply(a, Array.prototype.slice.call(arguments, 1)); }); });
['replace', 'split', 'substr', 'substring', 'toLowerCase', 'toUpperCase', 'trim', 'indexOf', 'match', 'charAt', 'slice'].forEach(function (n) { hide(String, n, function (s) { return String.prototype[n].apply(String(s), Array.prototype.slice.call(arguments, 1)); }); });
})(this);)JS";
