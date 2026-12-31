/*
 * pbxhooks.cpp - see pbxhooks.hpp
 *
 * The other programs put what happened in DATA\HOOKS (src/bbs/pbx_hooks.cpp),
 * one file each.  A thread takes them out and sends them, so a slow or dead
 * service never holds up a caller or pbxd.
 *
 * The address of a web hook is a secret: who has it can post there.  It is
 * never in the log.
 */
#include <algorithm>
#include <chrono>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <dirent.h>
#include "pbxhooks.hpp"
#include "../bbs/pbx_hooks.hpp"
#include "../addons/tgrelay/http.hpp"
#include "../addons/tgrelay/minijson.hpp"

typedef std::string S;
typedef std::map<S, S> Event;

static const int  OLDEST = 3600;                  /* seconds: what waited longer (pbxd was off) isn't news any more */
static const size_t MOST = 100;                   /* waiting for one web hook */

struct Target
{
   std::deque<Event> wait;
   time_t again = 0;                              /* not before this */
   int    tries = 0;
   S      url;                                    /* another one: start afresh */
   bool   worked = false;
};
/* never freed: the thread may still be sending when pbxd ends */
struct Hooks { std::mutex mx; std::vector<S> log; S sysDir; Target t[PBX_WEBHOOKS + 1]; };
static Hooks& H() { static Hooks *h = new Hooks; return *h; }

static void say(const S& t) { std::lock_guard<std::mutex> l(H().mx); H().log.push_back(t); }
std::vector<S> hooks_take_log() { std::lock_guard<std::mutex> l(H().mx); std::vector<S> v; v.swap(H().log); return v; }

static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static S host(const S& url)
{
   size_t a = url.find("://");
   if(a == S::npos) return "";
   S h = url.substr(a + 3);
   h = h.substr(0, h.find_first_of("/?#"));
   size_t at = h.rfind('@');
   if(at != S::npos) h.erase(0, at + 1);
   return low(h.substr(0, h.find(':')));
}

static S
form(const PbxSettings& st, const S& sec, const S& url)
{
   S f = low(st.get(sec.c_str(), "Format", "Auto")), h = host(url);
   if(f == "discord" || f == "slack" || f == "json") return f;
   auto ends = [&](const char *e) { size_t n = strlen(e); return h == e || (h.size() > n && h.compare(h.size() - n - 1, n + 1, S(".") + e) == 0); };
   return ends("discord.com") || ends("discordapp.com") ? "discord" : ends("slack.com") ? "slack" : "json";
}

/* what a caller typed can't make bold text, links or call people */
static S
safe(const S& t, const S& f)
{
   S o;
   for(char c : t)
   {
      if(f == "discord" && strchr("\\*_~`|[]()<>#@", c)) { o += '\\'; o += c; }
      else if(f == "slack" && c == '&') o += "&amp;";
      else if(f == "slack" && c == '<') o += "&lt;";
      else if(f == "slack" && c == '>') o += "&gt;";
      else if(f == "slack" && strchr("*_~`", c)) { o += c; o += "\xE2\x81\xA0"; }       /* word joiner: no formatting starts here */
      else o += c;
   }
   return o;
}

static S
words(const PbxSettings& st, const Event& e, const S& f)
{
   auto kind = e.find("kind");
   S t;
   for(const PbxHookKind *k = pbx_hook_kinds; k->name; k++) if(kind != e.end() && kind->second == k->name) t = st.get("Webhook Texts", k->name, k->text);
   S o;
   for(size_t i = 0; i < t.size(); i++)
   {
      size_t z = t[i] == '{' ? t.find('}', i) : S::npos;
      auto x = z == S::npos ? e.end() : e.find(t.substr(i + 1, z - i - 1));
      if(x == e.end()) { o += t[i]; continue; }
      S v = x->second;
      if(v.size() > 300) { v.resize(297); while(!v.empty() && (v.back() & 0xC0) == 0x80) v.pop_back(); if(!v.empty() && (v.back() & 0x80)) v.pop_back(); v += "..."; }
      o += safe(v, f);
      i = z;
   }
   while(!o.empty() && strchr(" :", o.back())) o.pop_back();          /* a file without a description */
   return o;
}

static bool
read(const S& file, Event& e)
{
   FILE *f = fopen(file.c_str(), "rb");
   if(!f) return false;
   char b[2048];
   while(fgets(b, sizeof b, f))
   {
      S l = b;
      while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
      size_t q = l.find('=');
      if(q != S::npos) e[l.substr(0, q)] = l.substr(q + 1);
   }
   fclose(f);
   return e.count("kind") != 0;
}

/* may everybody who sees the channel know about it? */
static bool
open_area(const PbxSettings& st, const S& sec, Event& e)
{
   if(!e.count("level")) return true;
   S most = st.get(sec.c_str(), "AreaLevel");
   if(e["level"] == "flags") return false;
   return atoi(e["level"].c_str()) <= atoi((most.empty() ? e["newlevel"] : most).c_str());
}

static void
collect(const PbxSettings& st, const S& dir, const std::vector<S>& files)
{
   for(const S& n : files)
   {
      Event e;
      bool ok = read(dir + n, e);
      if(remove((dir + n).c_str())) continue;              /* can't be taken out: not again and again */
      long long when = atoll(n.c_str());
      if(!ok || time(nullptr) - when > OLDEST) continue;
      e["time"] = std::to_string(when);
      for(int i = 1; i <= PBX_WEBHOOKS; i++)
      {
         S sec = "Webhook " + std::to_string(i);
         for(const PbxHookKind *k = pbx_hook_kinds; k->name; k++)
            if(e["kind"] == k->name && pbx_hook_wants(st, i, *k) && open_area(st, sec, e)) H().t[i].wait.push_back(e);
         if(H().t[i].wait.size() > MOST) { H().t[i].wait.pop_front(); }
      }
   }
}

static void
send(const PbxSettings& st, int i)
{
   Target& t = H().t[i];
   S sec = "Webhook " + std::to_string(i), url = st.get(sec.c_str(), "Url"), on = st.get(sec.c_str(), "Enabled"), name = st.get(sec.c_str(), "Name");
   S who = "Web hook " + std::to_string(i) + (name.empty() ? "" : " (" + name + ")");
   if(url != t.url) { t.url = url; t.tries = 0; t.again = 0; t.worked = false; }
   if(on.empty() || !strchr("YyTt1", on[0]) || url.empty()) { t.wait.clear(); return; }
   if(t.wait.empty() || time(nullptr) < t.again) return;
   if(url.compare(0, 8, "https://") && url.compare(0, 7, "http://")) { say(who + ": the address must start with https://"); t.wait.clear(); return; }
   S f = form(st, sec, url), text, body;
   size_t n = 0;
   if(f == "json")
   {
      Event& e = t.wait.front();
      body = "{\"text\":" + mj::quote(words(st, e, f));
      for(const auto& x : e) if(x.first != "level" && x.first != "newlevel") body += "," + mj::quote(x.first) + ":" + mj::quote(x.second);
      body += "}";
      n = 1;
   }
   else
   {
      while(n < t.wait.size())                              /* what waits goes in one message */
      {
         S l = words(st, t.wait[n], f);
         if(n && text.size() + l.size() > 1900) break;
         if(!l.empty()) text += (text.empty() ? "" : "\n") + l;
         n++;
      }
      if(text.size() > 1950) { text.resize(1950); while(!text.empty() && (text.back() & 0xC0) == 0x80) text.pop_back(); if(!text.empty() && (text.back() & 0x80)) text.pop_back(); }
      if(text.empty()) { t.wait.erase(t.wait.begin(), t.wait.begin() + long(n)); return; }
      body = f == "discord" ? "{\"content\":" + mj::quote(text) + ",\"flags\":4,\"allowed_mentions\":{\"parse\":[]}}"       /* 4: no previews of links */
                            : "{\"text\":" + mj::quote(text) + ",\"unfurl_links\":false,\"unfurl_media\":false}";
   }
   static const std::vector<S> head = { "Content-Type: application/json" };
   int status = 0;
   S reply, err;
   bool answered = http_post(url, body, 20, status, reply, err, nullptr, &head);
   if(answered && status >= 200 && status < 300)
   {
      t.wait.erase(t.wait.begin(), t.wait.begin() + long(n));
      t.tries = 0;
      t.again = time(nullptr) + 2;
      if(!t.worked) say(who + ": works");
      t.worked = true;
      return;
   }
   t.tries++;
   S why = answered ? "answer " + std::to_string(status) : "no answer from " + host(url);
   if(answered && status == 429)                            /* too fast: they say how long to wait */
   {
      mj::Value v;
      double s = 0;
      if(mj::Parser(reply).parse(v) && v["retry_after"].type == mj::Value::Number) s = v["retry_after"].n;
      t.again = time(nullptr) + long(std::min(3600.0, std::max(30.0, s + 1)));
      return;
   }
   if(answered && status >= 400 && status < 500 && status != 408)
   {
      say(who + ": refused (" + why + ").  Look at its address in pbxcfg");
      t.wait.erase(t.wait.begin(), t.wait.begin() + long(n));
      t.tries = 0;
      t.again = time(nullptr) + 60;
      return;
   }
   if(t.tries == 1) say(who + ": " + why + ".  Trying again");
   if(t.tries >= 6) { say(who + ": " + why + ".  Given up, " + std::to_string(t.wait.size()) + " lost"); t.wait.clear(); t.tries = 0; t.again = time(nullptr) + 60; return; }
   t.again = time(nullptr) + (15L << t.tries);
}

static void
loop()
{
   for(;;)
   {
      std::this_thread::sleep_for(std::chrono::seconds(1));
      S dir = pbx_hook_folder();
      std::vector<S> files;
      if(DIR *d = opendir(dir.c_str()))
      {
         while(struct dirent *e = readdir(d)) { S n = e->d_name; if(n.size() > 4 && low(n.substr(n.size() - 4)) == ".evt") files.push_back(n); }
         closedir(d);
      }
      bool any = !files.empty();
      for(int i = 1; i <= PBX_WEBHOOKS; i++) any = any || !H().t[i].wait.empty();
      if(!any) continue;
      std::sort(files.begin(), files.end());
      PbxSettings st;
      st.load(H().sysDir.c_str());
      collect(st, dir, files);
      for(int i = 1; i <= PBX_WEBHOOKS; i++) send(st, i);
   }
}

void
hooks_start(const S& sysDir)
{
   H().sysDir = sysDir;
   std::thread([] { for(;;) try { loop(); } catch(const std::exception& e) { say(S("Web hooks: ") + e.what()); std::this_thread::sleep_for(std::chrono::seconds(60)); } }).detach();
}
