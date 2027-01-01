/*
 * pbx_ai.cpp - PB-X: talk to an AI (menu function 100, docs/AI.md)
 *
 *   100              the first chat that is on and open to this caller
 *   100 <name> ...   the chat with this name; the rest goes to its program (%s)
 *
 * PBX.INI [AI 1] ... [AI 9], pbxcfg: PB-X Settings, AI chats.  Kinds:
 *   Program  a chat door (Command, as in menu function 7)
 *   Model    PB-X talks to the provider itself (Gemini, OpenAI style, Anthropic)
 *   Claude   Claude Code on a computer of yours, through the bridge
 *            (tools/claudebridge): messages go through a folder
 * Every chat has its own lowest security level.  25 unless set, 255 for Claude.
 *
 * What is said isn't logged, except by the bridge.  Keys never go to a log.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <filesystem>
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_prompt.hpp"
#include "pbx_settings.hpp"
#include "pbx_msgc.hpp"
#include "fossil.hpp"
#include "../addons/tgrelay/http.hpp"
#include "../addons/tgrelay/minijson.hpp"

typedef std::string S;
namespace fs = std::filesystem;
S pbx_utf8_to_cp437(const S& s);                         /* pbx_rss.cpp */
S pbx_cp437_to_utf8(const S& s);

struct AiChat
{
   S name, kind, command, provider, model, fallback, url, key, persona, folder;
   int level = 25, turns = 50, timeout = 60;
   bool on = false;
};
struct Turn { bool caller; S text; };                    /* UTF-8 */

static S low(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static S trim(const S& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == S::npos ? S() : s.substr(a, b - a + 1); }
static S host(const S& dos) { char h[1024]; pbx_host_path(dos.c_str(), h, sizeof h); return h; }
static S slurp(const S& f) { std::ifstream i(f, std::ios::binary); return S(std::istreambuf_iterator<char>(i), std::istreambuf_iterator<char>()); }

static S json(const S& s)
{
   S o = "\"";
   for(unsigned char c : s)
      if(c == '"' || c == '\\') { o += '\\'; o += char(c); }
      else if(c < 32) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
      else o += char(c);
   return o + "\"";
}

/* "api_key = ..." of another program's settings file, so a key needs to be in one place only */
static S keyFrom(const S& file)
{
   std::ifstream f(host(file)); S l;
   while(std::getline(f, l))
   {
      size_t q = l.find('=');
      if(q != S::npos && low(trim(l.substr(0, q))) == "api_key") return trim(l.substr(q + 1));
   }
   return "";
}

static std::vector<AiChat> chats()
{
   PbxSettings st; st.load(syspath);
   std::vector<AiChat> v;
   for(int n = 1; n <= 9; n++)
   {
      S sec = "AI " + std::to_string(n);
      auto g = [&](const char *k, const char *d = "") { return trim(st.get(sec.c_str(), k, d)); };
      AiChat a;
      a.name = g("Name");
      if(a.name.empty()) continue;
      S on = g("Enabled", "No"); a.on = !on.empty() && strchr("YyTt1", on[0]);
      a.kind = low(g("Kind", "Program")); a.command = g("Command");
      a.provider = low(g("Provider", "Gemini")); a.model = g("Model"); a.fallback = g("Fallback"); a.url = g("BaseUrl");
      a.key = g("ApiKey"); if(a.key.empty() && !g("KeyFile").empty()) a.key = keyFrom(g("KeyFile"));
      a.persona = g("Persona"); a.folder = g("Folder");
      S lv = g("MinLevel");
      a.level = lv.empty() || lv.find_first_not_of("0123456789") != S::npos ? (a.kind == "claude" ? 255 : 25) : atoi(lv.c_str());
      a.turns = std::max(1, atoi(g("MaxMessages", "50").c_str()));
      a.timeout = std::max(5, std::min(1800, atoi(g("Timeout", a.kind == "claude" ? "660" : "60").c_str())));
      v.push_back(a);
   }
   return v;
}

/* ---------------------------------------------------------- the provider */

struct Answer { std::atomic<bool> done{false}; bool ok = false; S text, why; };

/* one question to one model.  why = for the log and the caller: no key in it */
static bool askModel(const AiChat& a, const S& model, const S& persona, const std::vector<Turn>& talk, S& text, S& why, HttpCancel *cancel)
{
   S url, body; std::vector<S> h = { "Content-Type: application/json" };
   if(a.provider == "gemini")
   {
      url = (a.url.empty() ? S("https://generativelanguage.googleapis.com/v1beta") : a.url) + "/models/" + model + ":generateContent";
      h.push_back("x-goog-api-key: " + a.key);
      body = "{\"system_instruction\":{\"parts\":[{\"text\":" + json(persona) + "}]},\"contents\":[";
      for(size_t i = 0; i < talk.size(); i++) body += S(i ? "," : "") + "{\"role\":\"" + (talk[i].caller ? "user" : "model") + "\",\"parts\":[{\"text\":" + json(talk[i].text) + "}]}";
      body += "]}";
   }
   else
   {
      bool claude = a.provider == "anthropic";
      S msgs;
      for(const Turn& t : talk) msgs += S(msgs.empty() ? "" : ",") + "{\"role\":\"" + (t.caller ? "user" : "assistant") + "\",\"content\":" + json(t.text) + "}";
      if(claude)
      {
         url = (a.url.empty() ? S("https://api.anthropic.com/v1") : a.url) + "/messages";
         h.push_back("x-api-key: " + a.key); h.push_back("anthropic-version: 2023-06-01");
         body = "{\"model\":" + json(model) + ",\"max_tokens\":1024,\"system\":" + json(persona) + ",\"messages\":[" + msgs + "]}";
      }
      else
      {
         url = (a.url.empty() ? S("https://api.openai.com/v1") : a.url) + "/chat/completions";
         if(!a.key.empty()) h.push_back("Authorization: Bearer " + a.key);          /* a model at home needs none */
         body = "{\"model\":" + json(model) + ",\"messages\":[{\"role\":\"system\",\"content\":" + json(persona) + "}," + msgs + "]}";
      }
   }
   int status = 0; S reply, err;
   if(!http_post(url, body, a.timeout, status, reply, err, cancel, &h)) { why = err; return false; }
   mj::Value v;
   bool good = mj::Parser(reply).parse(v);
   if(status != 200)
   {
      why = "HTTP " + std::to_string(status);
      if(good && v["error"]["message"].type == mj::Value::String) why += ": " + v["error"]["message"].s.substr(0, 200);
      if(!a.key.empty()) for(size_t p; (p = why.find(a.key)) != S::npos; ) why.replace(p, a.key.size(), "***");
      return false;
   }
   auto parts = [&](const mj::Value& l) { for(const mj::Value& p : l.a) if(p["text"].type == mj::Value::String && !p["thought"].truthy()) text += p["text"].s; };
   if(a.provider == "gemini") { if(!v["candidates"].a.empty()) parts(v["candidates"].a[0]["content"]["parts"]); }
   else if(a.provider == "anthropic") parts(v["content"]);
   else if(!v["choices"].a.empty()) text = v["choices"].a[0]["message"]["content"].str();
   text = trim(text);
   if(text.empty()) { why = "an empty answer"; return false; }
   return true;
}

/* ------------------------------------------------------------- the screen */

std::vector<S> pbx_wrapped(const S& t, int w)
{
   std::vector<S> v;
   size_t i = 0;
   while(i <= t.size())
   {
      size_t e = t.find('\n', i); if(e == S::npos) e = t.size();
      S l = t.substr(i, e - i);
      size_t in = l.find_first_not_of(' '); if(in == S::npos) in = 0;
      if(l.compare(in, 2, "- ") == 0 || l.compare(in, 2, "* ") == 0) in += 2;
      if(in > size_t(w) / 2) in = 0;
      while(int(l.size()) > w)
      {
         size_t c = l.rfind(' ', size_t(w));
         if(c == S::npos || c <= in) { v.push_back(l.substr(0, size_t(w))); l.erase(0, size_t(w)); }
         else { v.push_back(l.substr(0, c)); l.erase(0, c + 1); }
         l.insert(0, in, ' ');
      }
      v.push_back(l);
      i = e + 1;
   }
   while(!v.empty() && v.back().empty()) v.pop_back();
   return v;
}

/* The heading stays: with ANSI the lines under it scroll by themselves (ESC[top;bottomr).
   A terminal that doesn't know this scrolls the heading away, no harm done */
static int g_pinned = 0;                                 /* lines of the heading that stay */

void pbx_ai_unpin()                                      /* also from exit_proboard: time up in a chat */
{
   if(!g_pinned) return;
   g_pinned = 0;
   if(io.port && !fos_carrier(io.port)) return;          /* hung up: nobody to tell */
   io << "\x1b[r";                                       /* puts the cursor at the top */
   pbx_mc_goto(1, pbx_mc_rows());
}

/* an empty screen with the theme's AI_<NAME> (AI_CLAUDE), which says the keys too; without one, the prompts */
static void heading(const AiChat& a)
{
   S f = "AI_";
   for(char c : a.name) if(isalnum((unsigned char)c)) f += char(toupper((unsigned char)c));
   if(!pbx_mc_screen(f.c_str())) { pbx_say((char *)S_AI_HEAD, { a.name }); pbx_say((char *)S_AI_HELP, {}); }
   const int top = SCREEN.getY() - 1, rows = pbx_mc_rows();
   if(!ansi_mode || pbx_petscii || top < 1 || rows - top < 10) return;
   io << (char *)form("\x1b[%d;%dr", top + 1, rows);
   pbx_mc_goto(1, top + 1);
   g_pinned = top;
}

static void show(const S& utf8)
{
   linecounter(2 + g_pinned);
   for(const S& l : pbx_wrapped(pbx_utf8_to_cp437(utf8), pbx_mc_cols() - 2)) { pbx_mc_raw(l); io << "\r\n"; if(linecounter()) break; }
   io << "\r\n";
}

/* a message of the caller, up to 1000 characters over several lines */
static S askLine(int startCol)
{
   const int cols = pbx_mc_cols(), most = ansi_mode ? 1000 : cols - 1 - startCol;
   S b;
   int col = startCol;                                   /* where the next character goes, 0-based */
   auto back = [&] {
      if(b.empty()) return;
      b.pop_back();
      if(col > 0) { io << "\b \b"; col--; }
      else { col = cols - 2; io << ("\x1b[A\x1b[" + std::to_string(col + 1) + "G \b").c_str(); }
   };
   for(;;)
   {
      int k = pbx_mc_key();
      if(k == 13) break;
      if(k == 8 || k == 127 || k == MK_LEFT || k == MK_DEL) back();
      else if(k == 25 || k == 21 || k == MK_ESC) while(!b.empty()) back();
      else if(k >= 32 && k < 256 && int(b.size()) < most)
      {
         b += char(k); pbx_mc_raw(S(1, char(k)));
         if(++col >= cols - 1) { io << "\r\n"; col = 0; }  /* never in the last column: terminals differ there */
      }
   }
   io << "\r\n";
   return trim(b);
}

/* shows that it is working until ready() or Esc.  false = Esc or too late */
template<class F> static bool waiting(int seconds, F ready)
{
   time_t t0 = time(nullptr); int n = 0; S shown;
   auto wipe = [&] { io << ("\r" + S(size_t(std::min(pbx_mc_cols() - 1, 40)), ' ') + "\r").c_str(); };
   for(;;)
   {
      if(ready()) { wipe(); return true; }
      int s = int(time(nullptr) - t0);
      if(s > seconds) { wipe(); return false; }
      io << "\r"; pbx_say((char *)S_AI_WAIT, { S(1, "|/-\\"[n++ % 4]), std::to_string(s) });
      if(pbx_mc_key_within(400) && pbx_mc_key() == MK_ESC) { wipe(); pbx_say((char *)S_AI_STOPPED, {}); return false; }
   }
}

static S callerName() { return user.alias[0] ? S((char *)user.alias) : S((char *)user.name); }

/* ------------------------------------------------------- Claude, by folder */

struct Bridge
{
   S dir;
   explicit Bridge(const S& d) : dir(d)
   {
      if(!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
      std::error_code e; fs::create_directories(dir + "req", e); fs::create_directories(dir + "resp", e);
   }
   bool alive() const
   {
      std::error_code e; auto t = fs::last_write_time(dir + "bridge-heartbeat.txt", e);
      return !e && fs::file_time_type::clock::now() - t < std::chrono::seconds(60);
   }
   S send(const S& text, bool fresh) const
   {
      static int n = 0; char id[60];
      snprintf(id, sizeof id, "%ld-%d-%d", long(time(nullptr)), node_number, ++n);
      S f = dir + "req/" + id, j = "{\"id\":" + json(id) + (fresh ? S(",\"cmd\":\"new\"") : ",\"text\":" + json(text)) + ",\"user\":" + json(pbx_cp437_to_utf8(callerName())) +
            ",\"node\":" + std::to_string(node_number) + ",\"ts\":" + std::to_string(long(time(nullptr))) + "}";
      { std::ofstream o(f + ".tmp", std::ios::binary); o << j; if(!o) return ""; }
      std::error_code e; fs::rename(f + ".tmp", f + ".json", e);
      return e ? S() : S(id);
   }
   bool take(const S& file, S& text) const
   {
      std::error_code e;
      if(!fs::exists(file, e)) return false;
      mj::Value v;
      if(!mj::Parser(slurp(file)).parse(v)) return false;    /* still being written */
      text = v["text"].str(); fs::remove(file, e);
      return true;
   }
};

static void claude(const AiChat& a)
{
   if(a.folder.empty()) { pbx_say((char *)S_AI_FAILED, { "no Folder in PBX.INI" }); LOG(1, "AI chat %s: no Folder set", a.name.c_str()); return; }
   Bridge b(host(a.folder));
   if(!b.alive()) pbx_say((char *)S_AI_NO_BRIDGE, {});
   std::error_code e; S t;
   std::vector<S> old;
   for(auto& f : fs::directory_iterator(b.dir + "resp", e)) if(f.path().extension() == ".json") old.push_back(f.path().string());
   std::sort(old.begin(), old.end());
   for(const S& f : old) if(b.take(f, t)) { pbx_say((char *)S_AI_EARLIER, {}); show(t); }
   for(;;)
   {
      S me = callerName();
      pbx_say((char *)S_AI_YOU, { me });
      S l = askLine(int(me.size()) + 2), c = low(l);
      if(l.empty()) continue;
      if(c == "/q" || c == "/quit") return;
      if(c == "/help" || c == "/?") { pbx_say((char *)S_AI_HELP, {}); continue; }
      S id = b.send(pbx_cp437_to_utf8(l), c == "/new");
      if(id.empty()) { pbx_say((char *)S_AI_FAILED, { "can't write to the folder" }); LOG(1, "AI chat %s: can't write to %s", a.name.c_str(), a.folder.c_str()); return; }
      if(!waiting(a.timeout, [&] { return b.take(b.dir + "resp/" + id + ".json", t); })) continue;
      pbx_say((char *)S_AI_THEM, { a.name });
      show(t);
   }
}

/* ---------------------------------------------------------------- a model */

static void model(const AiChat& a)
{
   S persona = a.persona.empty() ? S() : slurp(host(a.persona));
   if(trim(persona).empty()) persona = "You are " + a.name + ", a friendly AI character on a bulletin board system (BBS). If asked, say that you are an AI. Never ask for passwords or personal data. "
                                       "You can't change anything on the board: send callers to the menus or the sysop. Don't invent facts about the board.";
   persona += "\n\nYour answers are shown in a " + std::to_string(pbx_mc_cols()) + " column text terminal: plain text, no Markdown, no emoji, a few short lines unless more is asked for.";
   std::vector<Turn> talk;
   int sent = 0;
   while(sent < a.turns)
   {
      S me = callerName();
      pbx_say((char *)S_AI_YOU, { me });
      S l = askLine(int(me.size()) + 2), c = low(l);
      if(l.empty()) continue;
      if(c == "/q" || c == "/quit" || c == "q") break;
      if(c == "/help" || c == "/?") { pbx_say((char *)S_AI_HELP, {}); continue; }
      if(c == "/new") { talk.clear(); pbx_say((char *)S_AI_NEW, {}); continue; }
      talk.push_back({ true, pbx_cp437_to_utf8(l) });
      while(talk.size() > 31) talk.erase(talk.begin(), talk.begin() + 2);        /* starts with the caller again */
      sent++;
      auto r = std::make_shared<Answer>();
      std::shared_ptr<HttpCancel> cancel(http_cancel_new(), http_cancel_free);
      std::thread([a, persona, talk, r, cancel] {
         r->ok = askModel(a, a.model, persona, talk, r->text, r->why, cancel.get());
         if(!r->ok && !a.fallback.empty() && r->why != "cancelled") { r->text.clear(); r->ok = askModel(a, a.fallback, persona, talk, r->text, r->why, cancel.get()); }
         r->done = true;
      }).detach();
      bool there = waiting(a.timeout * (a.fallback.empty() ? 1 : 2) + 5, [&] { return r->done.load(); });
      if(!there || !r->ok)
      {
         if(!there) http_cancel(cancel.get());
         else { LOG(1, "AI chat %s: %s", a.name.c_str(), r->why.c_str()); pbx_say((char *)S_AI_FAILED, { pbx_utf8_to_cp437(r->why).substr(0, size_t(pbx_mc_cols() - 14)) }); }
         talk.pop_back();
         continue;
      }
      talk.push_back({ false, r->text });
      pbx_say((char *)S_AI_THEM, { a.name });
      show(r->text);
   }
   if(sent >= a.turns) pbx_say((char *)S_AI_LIMIT, {});
   LOG(2, "AI chat %s: %d messages", a.name.c_str(), sent);
}

void pbx_ai(char *data)
{
   S d = trim(data ? data : ""), rest;
   const AiChat *a = nullptr;
   std::vector<AiChat> v = chats();
   for(const AiChat& c : v)
   {
      if(d.empty()) { if(c.on && user.level >= c.level) { a = &c; break; } continue; }
      size_t n = c.name.size();
      if(low(d.substr(0, n)) == low(c.name) && (d.size() == n || d[n] == ' ') && (!a || n > a->name.size())) { a = &c; rest = trim(d.substr(n)); }
   }
   if(!a || !a->on) { if(!d.empty() && !a) LOG(1, "Menu function 100: no AI chat \"%s\" in PBX.INI", d.c_str()); pbx_say((char *)S_AI_OFF, {}); return; }
   if(user.level < a->level) { LOG(1, "AI chat %s: refused, level %d is needed", a->name.c_str(), a->level); pbx_say((char *)S_AI_LEVEL, { a->name, std::to_string(a->level) }); return; }
   LOG(1, "AI chat: %s", a->name.c_str());
   if(a->kind == "program")
   {
      S c = a->command; size_t p = c.find("%s");
      if(p != S::npos) c.replace(p, 2, rest);
      if(c.empty()) { pbx_say((char *)S_AI_FAILED, { "no Command in PBX.INI" }); return; }
      std::vector<char> buf(c.begin(), c.end()); buf.resize(std::max(buf.size() + 1, size_t(512)));
      shell(buf.data());
      return;
   }
   heading(*a);
   if(a->kind == "claude") claude(*a); else model(*a);
   pbx_ai_unpin();
}
