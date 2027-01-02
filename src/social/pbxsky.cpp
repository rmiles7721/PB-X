/*
 * pbxsky.cpp - PB-X: the board's own Bluesky account
 *
 * From the schedule, every few minutes: makes the announcements that are
 * switched on (new files, badges, new doors, texts at set times) and sends the
 * posts that may go out.  What callers write waits for the sysop (menu function
 * 103, src/bbs/pbx_social.cpp).  docs/BLUESKY.md
 *
 * A post has its name over there before it is sent, and sending means "put it
 * there under this name": again after a lost answer doesn't make a second one.
 * The app password is never in a log.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include "proboard.hpp"
#include "session.hpp"
#include "pbx_dbglog.hpp"
#include "pbx_version.h"
#include "article.hpp"
#include "ftnarc.hpp"
#include "http.hpp"
#include "minijson.hpp"
#include "announce.hpp"
using namespace social;

static const int PER_RUN = 5;

/* ------------------------------------------------------------------ */
/* Bluesky (the AT Protocol)                                           */
/* ------------------------------------------------------------------ */

static S g_did, g_token, g_handle;

static S server()
{
   S s = get("Server", "https://bsky.social");
   if(s.empty()) s = "https://bsky.social";
   while(!s.empty() && s.back() == '/') s.pop_back();
   return s;
}

/* 0 = no answer */
static int call(const S& what, const S& body, mj::Value& v, S& why)
{
   std::vector<S> h = { "Accept: application/json", "User-Agent: PB-X/" PBX_VERSION };
   if(!body.empty()) h.push_back("Content-Type: application/json");
   if(!g_token.empty()) h.push_back("Authorization: Bearer " + g_token);
   int st = 0;
   S t;
   v = mj::Value();
   if(!http_post(server() + "/xrpc/" + what, body, 30, st, t, why, nullptr, &h)) return 0;
   if(t.size() > 2000000 || !mj::Parser(t).parse(v)) v = mj::Value();
   if(st >= 200 && st < 300) return st;
   why = "the server answered " + std::to_string(st);
   if(!v["error"].str().empty()) why += ", " + v["error"].str().substr(0, 60);
   return st;
}

static S dump(const mj::Value& v)
{
   switch(v.type)
   {
      case mj::Value::Bool: return v.b ? "true" : "false";
      case mj::Value::Number: { char b[40]; if(v.n == double((long long)v.n)) snprintf(b, sizeof b, "%lld", (long long)v.n); else snprintf(b, sizeof b, "%.17g", v.n); return b; }
      case mj::Value::String: return mj::quote(v.s);
      case mj::Value::Array: { S o; for(const mj::Value& x : v.a) o += (o.empty() ? "" : ",") + dump(x); return "[" + o + "]"; }
      case mj::Value::Object: { S o; for(const auto& x : v.o) o += (o.empty() ? "" : ",") + mj::quote(x.first) + ":" + dump(x.second); return "{" + o + "}"; }
      default: return "null";
   }
}

/* 1 in, 0 not now, -1 refused */
static int logIn(S& why)
{
   S who = low(get("Handle")), pw = get("AppPassword");
   if(!who.empty() && who[0] == '@') who.erase(0, 1);
   if(who.empty() || pw.empty()) { why = "the account's name or its app password is missing (pbxcfg, Networks, Bluesky)"; return -1; }
   if(server().compare(0, 8, "https://") != 0 && !getenv("PBXSKY_TEST")) { why = "the server's address must start with https://"; return -1; }
   mj::Value v;
   g_token.clear();
   const int st = call("com.atproto.server.createSession", "{\"identifier\":" + mj::quote(who) + ",\"password\":" + mj::quote(pw) + "}", v, why);
   if(st >= 200 && st < 300 && v["did"].str().compare(0, 4, "did:") == 0 && !v["accessJwt"].str().empty())
   {
      g_did = v["did"].str(); g_token = v["accessJwt"].str(); g_handle = v["handle"].str();
      return 1;
   }
   if(st >= 200 && st < 300) why = "that isn't an answer of a Bluesky server";
   return st == 400 || st == 401 || st == 403 ? -1 : 0;
}

static S isoTime(time_t t) { struct tm g = *gmtime(&t); char b[40]; strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S.000Z", &g); return b; }

static S record(const PbxSocial& p)
{
   const S t = cp437_to_utf8(p.text);
   S facets;
   for(size_t a = 0; (a = t.find("http", a)) != S::npos;)          /* addresses in the text can be clicked */
   {
      size_t e = t.find_first_of(" \n\"<>", a);
      if(e == S::npos) e = t.size();
      while(e > a && strchr(".,;:!?)'", t[e - 1])) e--;
      const S u = t.substr(a, e - a);
      if(u.compare(0, 8, "https://") == 0 ? u.size() > 11 : u.compare(0, 7, "http://") == 0 && u.size() > 10)
         facets += (facets.empty() ? "" : ",") + S("{\"index\":{\"byteStart\":") + std::to_string(a) + ",\"byteEnd\":" + std::to_string(e) +
                   "},\"features\":[{\"$type\":\"app.bsky.richtext.facet#link\",\"uri\":" + mj::quote(u) + "}]}";
      a = std::max(e, a + 4);
   }
   S o = "{\"$type\":\"app.bsky.feed.post\",\"text\":" + mj::quote(t) + ",\"createdAt\":" + mj::quote(isoTime(made(p.id)));
   const S lang = get("Language", "en"), link = get("Link");
   if(!lang.empty()) o += ",\"langs\":[" + mj::quote(lang) + "]";
   if(!facets.empty()) o += ",\"facets\":[" + facets + "]";
   if(link.compare(0, 8, "https://") == 0 || link.compare(0, 7, "http://") == 0)        /* a card under the text */
      o += ",\"embed\":{\"$type\":\"app.bsky.embed.external\",\"external\":{\"uri\":" + mj::quote(link) + ",\"title\":" + mj::quote(cp437_to_utf8(g_board)) +
           ",\"description\":" + mj::quote(cp437_to_utf8(get("LinkText"))) + "}}";
   return o + "}";
}

/* Bluesky asks programs that post to say so in the profile.  Once; the rest of the profile stays */
static void label()
{
   S t, why;
   if(readAll(g_dir + "BOT.TXT", t) && strip(t) == g_did) return;
   mj::Value v;
   const int st = call("com.atproto.repo.getRecord?repo=" + g_did + "&collection=app.bsky.actor.profile&rkey=self", "", v, why);
   mj::Value p = v["value"];
   const bool none = st == 400 && v["error"].str() == "RecordNotFound";
   if(!none && (st < 200 || st > 299 || p.type != mj::Value::Object)) { say("!can't read the profile: %s; again next time", why.c_str()); return; }
   bool there = false;
   for(const mj::Value& x : p["labels"]["values"].a) if(x["val"].str() == "bot") there = true;
   if(!there)
   {
      mj::Value n = p["labels"];
      S vals;
      for(const mj::Value& x : n["values"].a) vals += dump(x) + ",";
      S o = "{\"$type\":\"app.bsky.actor.profile\",\"labels\":{\"$type\":\"com.atproto.label.defs#selfLabels\",\"values\":[" + vals + "{\"val\":\"bot\"}]}";
      for(const auto& x : p.o) if(x.first != "$type" && x.first != "labels") o += "," + mj::quote(x.first) + ":" + dump(x.second);
      if(none) o += ",\"displayName\":" + mj::quote(cp437_to_utf8(g_board.substr(0, 60)));
      o += "}";
      const S cid = v["cid"].str();
      mj::Value r;
      const int s2 = call("com.atproto.repo.putRecord", "{\"repo\":" + mj::quote(g_did) + ",\"collection\":\"app.bsky.actor.profile\",\"rkey\":\"self\",\"swapRecord\":" + (cid.empty() ? S("null") : mj::quote(cid)) + ",\"record\":" + o + "}", r, why);
      if(s2 < 200 || s2 > 299) { say("!can't put the bot label on the profile: %s; again next time", why.c_str()); return; }
      say("The profile says now that a program posts here");
   }
   writeAll(g_dir + "BOT.TXT", g_did + "\n");
}

static S settingsKey() { return key(low(get("Handle")) + "\n" + get("AppPassword") + "\n" + server()); }

static bool sendAll()
{
   std::vector<PbxSocial> v = pbx_social_all();
   v.erase(std::remove_if(v.begin(), v.end(), [](const PbxSocial& p) { return !p.ok; }), v.end());
   if(v.empty()) return true;
   const long long now = time(nullptr);
   /* refused: not again and again with a wrong password */
   S t, why;
   const S stop = g_dir + "REFUSED.TXT";
   if(readAll(stop, t) && t.compare(0, 16, settingsKey()) == 0 && now - atoll(t.c_str() + 17) < 6 * 3600) { say("%d posts wait: Bluesky refused the account's name or app password", int(v.size())); return false; }
   const int in = logIn(why);
   if(in < 1)
   {
      say("!Can't log in at Bluesky: %s", why.c_str());
      if(in < 0) writeAll(stop, settingsKey() + " " + std::to_string(now) + "\n");
      return false;
   }
   remove(stop.c_str());
   writeAll(g_dir + "DID.TXT", g_did + "\n");       /* pbxweb shows it: for a name of our own */
   label();
   int n = 0;
   for(const PbxSocial& p : v)
   {
      if(n >= PER_RUN) { say("More than %d posts: the rest goes with the next run", PER_RUN); break; }
      mj::Value r;
      const int st = call("com.atproto.repo.putRecord", "{\"repo\":" + mj::quote(g_did) + ",\"collection\":\"app.bsky.feed.post\",\"rkey\":" + mj::quote(p.id) + ",\"record\":" + record(p) + "}", r, why);
      if(st >= 200 && st < 300)
      {
         n++;
         if(FILE *f = fopen((g_dir + "SENT.TXT").c_str(), "ab")) { fprintf(f, "%s\t%s\t%s\thttps://bsky.app/profile/%s/post/%s\r\n", p.date.c_str(), p.kind.c_str(), p.who.c_str(), g_did.c_str(), p.id.c_str()); fclose(f); }
         say("Posted: %s, %s", p.kind.c_str(), p.text.substr(0, p.text.find('\n')).substr(0, 60).c_str());
         pbx_social_remove(p);
         continue;
      }
      if(st == 400 || st == 413) { say("!Bluesky doesn't take the post \"%s\": %s.  Thrown away", p.text.substr(0, 40).c_str(), why.c_str()); pbx_social_remove(p); continue; }
      say("!Not sent: %s; again with the next run", why.c_str());
      return false;
   }
   return true;
}

/* ------------------------------------------------------------------ */
/* what is on the account, for menu function 103 "read"                */
/* ------------------------------------------------------------------ */


static bool webAddress(const S& u)
{
   if(u.size() > 500 || (u.compare(0, 8, "https://") != 0 && u.compare(0, 7, "http://") != 0)) return false;
   for(unsigned char c : u) if(c <= 32 || c > 126) return false;
   return true;
}

static S media(const mj::Value& e)
{
   const S t = e["$type"].str();
   S o;
   if(t == "app.bsky.embed.images")
      for(const mj::Value& x : e["images"].a)
      {
         S alt = plain(x["alt"].str());
         std::replace(alt.begin(), alt.end(), '\n', ' ');
         o += alt.empty() ? "\n[Picture]" : "\n[Picture: " + (alt.size() > 200 ? alt.substr(0, 197) + "..." : alt) + "]";
      }
   else if(t == "app.bsky.embed.video") o = "\n[Video]";
   else if(t == "app.bsky.embed.record") o = "\n[About another post]";
   else if(t == "app.bsky.embed.recordWithMedia") o = media(e["media"]) + "\n[About another post]";
   else if(t == "app.bsky.embed.external" && webAddress(e["external"]["uri"].str()) && e["external"]["uri"].str() != get("Link")) o = "\n" + e["external"]["uri"].str();
   return o;
}

static S feedText(const mj::Value& r)
{
   S t = r["text"].str();
   /* bsky.app shortens addresses: the whole one is beside the text.  From the end, so the places before stay right */
   std::vector<std::pair<std::pair<size_t, size_t>, S>> links;
   for(const mj::Value& f : r["facets"].a)
   {
      const double a = f["index"]["byteStart"].n, e = f["index"]["byteEnd"].n;
      for(const mj::Value& x : f["features"].a)
         if(x["$type"].str() == "app.bsky.richtext.facet#link" && webAddress(x["uri"].str()) && a >= 0 && e > a && e <= double(t.size())) links.push_back({ { size_t(a), size_t(e) }, x["uri"].str() });
   }
   std::sort(links.begin(), links.end());
   size_t end = t.size();
   for(size_t i = links.size(); i--;)
   {
      const size_t a = links[i].first.first, e = links[i].first.second;
      if(e > end) continue;
      end = a;
      const S seen = t.substr(a, e - a), uri = links[i].second;
      if(seen == uri) continue;
      S start = seen;
      if(start.size() > 3 && (start.compare(start.size() - 3, 3, "...") == 0 || start.compare(start.size() - 3, 3, "\xE2\x80\xA6") == 0)) start.erase(start.size() - 3);
      const S bare = uri.substr(uri.find("://") + 3);
      if(bare.compare(0, start.size(), start) == 0 || uri.compare(0, start.size(), start) == 0 || bare.compare(0, start.size() + 4, "www." + start) == 0) t.replace(a, e - a, uri);
      else t.insert(e, " (" + uri + ")");
   }
   S m = media(r["embed"]), o = plain(t);
   if(m.size() > 1 && o.find(m.substr(1)) != S::npos) m.clear();
   o = strip(o + m);
   return o.empty() ? "[No text]" : o;
}

/* The account's own posts, newest first, straight from its server: that needs no login.  Without its answers to others.
   -1 = not now: what was there stays.  keep = false: only count */
static int fetchFeed(bool keep)
{
   S who = low(get("Handle")), why;
   if(!who.empty() && who[0] == '@') who.erase(0, 1);
   if(who.empty() || who.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-:") != S::npos || (server().compare(0, 8, "https://") != 0 && !getenv("PBXSKY_TEST"))) return -1;
   mj::Value v;
   const int st = call("com.atproto.repo.listRecords?repo=" + who + "&collection=app.bsky.feed.post&limit=100", "", v, why);
   const bool good = st >= 200 && st < 300;
   if(!good || v["records"].type != mj::Value::Array) { say("!Can't read the account's posts: %s; callers see the ones from before", good ? "that isn't an answer of a Bluesky server" : why.c_str()); return -1; }
   std::vector<std::pair<S, S>> posts;
   for(const mj::Value& x : v["records"].a)
   {
      const S uri = x["uri"].str(), id = uri.substr(uri.rfind('/') + 1), up = x["value"]["reply"]["parent"]["uri"].str();
      if(uri.compare(0, 5, "at://") != 0 || id.size() != 13 || id.find_first_not_of("234567abcdefghijklmnopqrstuvwxyz") != S::npos) continue;
      const size_t mine = uri.find('/', 5) + 1;
      if(!up.empty() && up.compare(0, mine, uri, 0, mine) != 0) continue;
      posts.push_back({ id, feedText(x["value"]) });
   }
   std::sort(posts.rbegin(), posts.rend());
   if(posts.size() > FEED_POSTS) posts.resize(FEED_POSTS);
   S o = "Time=" + std::to_string((long long)time(nullptr)) + "\nHandle=" + who + "\n";
   for(const auto& p : posts)
   {
      o += "Post=" + std::to_string((long long)made(p.first)) + "\n";
      for(const S& l : lines(p.second)) o += "Text=" + l + "\n";
   }
   if(keep && !writeAll(g_dir + PBX_SOCIAL_FEED, o + "End=\n")) say("!can't write %s; again with the next run", PBX_SOCIAL_FEED);
   return int(posts.size());
}


static int run(int argc, char **argv)
{
   S what;
   pbx_social_net = &PBX_BLUESKY;
   const int r = setUp(argc, argv, "pbxsky", { "check", "status", "preview" },
      "PB-X on Bluesky\nusage: pbxsky [-D<dir>] [check | preview | status]\n"
      "  check:   log in, post nothing\n"
      "  preview: what today's announcements would be now; posts and keeps nothing\n"
      "  status:  what waits\nsettings: pbxcfg, Networks, Bluesky; docs/BLUESKY.md\n", what);
   if(r >= 0) return r;
   if(what == "check")
   {
      S why;
      if(logIn(why) < 1) { say("!Can't log in at Bluesky: %s", why.c_str()); return 1; }
      printf("Logged in as %s (%s).  Posts are %s.\n", g_handle.c_str(), g_did.c_str(), yes("Enabled") ? "switched on" : "switched off");
      const int n = fetchFeed(false);
      if(n < 0) return 1;
      printf("Callers can see %d posts of the account (menu function 103, read).\n", n);
      return 0;
   }
   if(what == "status")
   {
      int ok = 0, wait = 0;
      for(const PbxSocial& p : pbx_social_all()) (p.ok ? ok : wait)++;
      printf("Bluesky is %s: %d to send, %d waiting for the sysop\n", yes("Enabled") ? "on" : "off", ok, wait);
      return 0;
   }
   if(!yes("Enabled") && what.empty()) { say("Bluesky is switched off (pbxcfg, Networks, Bluesky)"); return 0; }
   g_dry = what == "preview";
   if(!g_dry) openLog("PBXSKY");
   pbx_session_start(syspath);
   struct End { ~End() { pbx_session_end(); if(g_log) fclose(g_log); g_log = nullptr; } } end;
   if(g_dry) return announce() ? 0 : 1;
   FtnLock locked(g_dir + "PBXSKY.RUN");
   if(!locked.ok) { say("!another pbxsky is running"); return 3; }
   dropHeld();
   for(const PbxSocial& p : pbx_social_all())         /* also one that waited for the sysop too long */
      if(p.kind == "calls" && time(nullptr) - made(p.id) > 2 * CALL_OLD) { say("Thrown away: a post about logons that is an hour old"); pbx_social_remove(p); }
   for(const PbxSocial& p : pbx_social_all())
      if(p.ok && time(nullptr) - made(p.id) > KEEP_DAYS * 86400LL && p.kind != "caller") { say("!Thrown away, it couldn't be sent for %d days: %s", KEEP_DAYS, p.kind.c_str()); pbx_social_remove(p); }
   bool ok = announce();
   ok = sendAll() && ok;
   fetchFeed(true);                                  /* after sending: the new ones are in it */
   return ok ? 0 : 1;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxsky", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
