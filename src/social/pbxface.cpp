/*
 * pbxface.cpp - PB-X: the board's Facebook Page
 *
 * From the schedule, every few minutes: makes the announcements that are
 * switched on and sends the posts, answers and "hide this" that may go out;
 * fetches the newest posts, comments and private messages.  What callers write
 * waits for the sysop (menu function 105, src/bbs/pbx_social.cpp).
 * docs/FACEBOOK.md
 *
 * Facebook has no name for a post before it is there, so sending again after a
 * lost answer could make a second one.  Before something is sent its file says
 * so (Tried=).  Found again like that, it is looked for on the Page first, and
 * only sent when it isn't there; when the Page can't be read, it waits.
 *
 * The token and the app secret are never in a log.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <set>
#include <string>
#include <utility>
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
static const int READ_EVERY = 15 * 60;              /* Facebook counts the calls of an app */
static const int SETTLE = 120;                      /* seconds until a post whose answer was lost is surely on the Page */
static const int IN_DAYS = 7;                       /* older comments and messages aren't fetched */
static const size_t IN_MOST = 2000;
static S g_page, g_name, g_token;
static S g_trouble;                                 /* what the sysop should know, for 105 "check" */

/* ------------------------------------------------------------------ */
/* the Graph API                                                       */
/* ------------------------------------------------------------------ */

typedef std::vector<std::pair<S, S>> Params;
enum What { OKAY, LOST, LATER, BLOCKED, TOKEN, RIGHTS, TWICE, LINK, REFUSED };
/* LOST: it may have arrived or not.  Everything after it: it surely hasn't */

static S server()
{
   S s = get("Server", "https://graph.facebook.com");
   if(s.empty()) s = "https://graph.facebook.com";
   while(!s.empty() && s.back() == '/') s.pop_back();
   return s;
}

static What call(bool post, const S& path, Params a, mj::Value& v, S& why, const S& token = g_token)
{
   v = mj::Value(); why.clear();
   if(server().compare(0, 8, "https://") != 0 && !getenv("PBXFACE_TEST")) { why = "the server's address must start with https://"; return REFUSED; }
   S ver = get("Version", "v26.0"), q, t;
   if(ver.empty()) ver = "v26.0";
   if(!token.empty()) a.push_back({ "access_token", token });
   for(const auto& x : a) q += (q.empty() ? "" : "&") + x.first + "=" + url_encode(x.second);
   static const std::vector<S> h = { "Accept: application/json", "User-Agent: PB-X/" PBX_VERSION, "Content-Type: application/x-www-form-urlencoded" };
   int st = 0;
   if(!http_post(server() + "/" + ver + "/" + path + (post ? "" : "?" + q), post ? q : S(), 30, st, t, why, nullptr, &h)) return LOST;
   if(t.size() > 4000000 || !mj::Parser(t).parse(v)) v = mj::Value();
   const mj::Value& e = v["error"];
   if(st >= 200 && st < 300 && v.type == mj::Value::Object && e.type != mj::Value::Object) return OKAY;
   const long long c = e["code"].num(), sub = e["error_subcode"].num();
   why = e["message"].str();
   if(why.empty()) why = "the server answered " + std::to_string(st);
   why = plain(why);
   for(char& x : why) if(x == '\n' || x == '|') x = ' ';
   for(const S& secret : { token, g_token, get("AppSecret") })                    /* Facebook can quote what it got */
      for(size_t i; secret.size() > 7 && (i = why.find(secret)) != S::npos;) why.replace(i, secret.size(), "...");
   why = why.substr(0, 200) + (c ? " (" + std::to_string(c) + (sub ? "/" + std::to_string(sub) : "") + ")" : "");
   if(e.type != mj::Value::Object) return LOST;
   if(c == 1 && sub == 2853006) return RIGHTS;
   if(c == 1 || c == 2 || (!c && st >= 500)) return LOST;
   if(c == 4 || c == 17 || c == 32 || c == 341 || c == 613 || (c >= 80000 && c < 80100)) return LATER;
   if(c == 368) return BLOCKED;
   if(c == 190 || c == 102 || c == 104) return TOKEN;
   if(c == 3 || c == 10 || (c >= 200 && c <= 299)) return RIGHTS;
   if(c == 506) return TWICE;
   if(c == 1609005 || sub == 1609005) return LINK;
   return REFUSED;
}

/* 2027-01-02T03:04:05+0000 */
static long long when(const S& s)
{
   int y, m, d, h, n, c;
   if(sscanf(s.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d", &y, &m, &d, &h, &n, &c) != 6) return 0;
   y -= m <= 2;
   const long long era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
   return (era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468) * 86400 + h * 3600 + n * 60 + c;
}

static S nice(const S& utf8, size_t most)            /* a name or the start of a text, on one line, without display codes */
{
   S o = plain(utf8);
   for(char& c : o) if(c == '\n') c = ' '; else if(c == '|') c = '!';
   return o.size() > most ? o.substr(0, most - 3) + "..." : o;
}

/* whose token it is.  Only a Page has a category */
static What logIn(S& why)
{
   g_token = get("Token");
   if(g_token.empty()) { why = "there is no token yet (pbxcfg, Networks, Facebook; then pbxface setup)"; return TOKEN; }
   mj::Value v;
   const What w = call(false, "me", { { "fields", "id,name,category" } }, v, why);
   if(w == REFUSED) { why = "this is the token of a person, not of a Page: run pbxface setup"; return TOKEN; }
   if(w != OKAY) return w;
   if(v["id"].str().empty() || v["category"].str().empty()) { why = "this isn't the token of a Page: run pbxface setup"; return TOKEN; }
   g_page = v["id"].str(); g_name = nice(v["name"].str(), 80);
   return OKAY;
}

/* ------------------------------------------------------------------ */
/* nothing is sent for a while                                         */
/* ------------------------------------------------------------------ */

static S settingsKey() { return key(get("Token") + "\n" + server()); }

static void stop(int hours, const S& why)
{
   g_trouble = why;
   if(hours) writeAll(g_dir + "STOP.TXT", settingsKey() + " " + std::to_string((long long)time(nullptr) + hours * 3600LL) + "\n");
}
static bool onHold()
{
   S t;
   const long long now = time(nullptr);
   if(!readAll(g_dir + "STOP.TXT", t) || t.compare(0, 16, settingsKey()) != 0) return false;
   const long long until = atoll(t.c_str() + 17);
   return now < until && until - now <= 24 * 3600;
}

/* ------------------------------------------------------------------ */
/* sending                                                             */
/* ------------------------------------------------------------------ */

static S same(const S& utf8)                         /* to compare: Facebook may trim */
{
   S o;
   for(S l : lines(utf8)) { l = strip(l); if(!l.empty()) o += l + "\n"; }
   return o;
}

/* Is it there already?  OKAY: yes, id says which (or empty: no).  Else it can't be told */
static What lookFor(const PbxSocial& p, const std::set<S>& mine, S& id, S& why)
{
   mj::Value v;
   What w;
   id.clear();
   if(p.kind == "answer") w = call(false, p.to + "/comments", { { "fields", "id,message,created_time,from{id}" }, { "order", "reverse_chronological" }, { "limit", "100" } }, v, why);
   else if(p.kind == "message") w = call(false, g_page + "/conversations", { { "platform", "messenger" }, { "user_id", p.to }, { "fields", "messages.limit(20){id,message,created_time,from}" } }, v, why);
   else w = call(false, g_page + "/published_posts", { { "fields", "id,message,created_time" }, { "limit", "100" } }, v, why);
   if(w != OKAY) return w;
   if(v["data"].type != mj::Value::Array) { why = "that isn't an answer of Facebook"; return LOST; }
   std::vector<mj::Value> all = v["data"].a;
   if(p.kind == "message") { all.clear(); for(const mj::Value& c : v["data"].a) for(const mj::Value& m : c["messages"]["data"].a) all.push_back(m); }
   const S text = same(cp437_to_utf8(p.text));
   const long long from = std::min(p.tried, (long long)time(nullptr)) - 900;      /* this computer's clock may be a little off */
   for(const mj::Value& x : all)
      if(when(x["created_time"].str()) >= from && !mine.count(x["id"].str()) && same(x["message"].str()) == text &&
         (p.kind == "message" || p.kind == "answer" ? x["from"]["id"].str() == g_page : true)) { id = x["id"].str(); return OKAY; }
   return OKAY;
}

static What put(const PbxSocial& p, bool link, S& id, S& why)
{
   mj::Value v;
   What w;
   const S text = cp437_to_utf8(p.text);
   if(p.kind == "hide") w = call(true, p.to, { { "is_hidden", "true" } }, v, why);
   else if(p.kind == "answer") w = call(true, p.to + "/comments", { { "message", text } }, v, why);
   else if(p.kind == "message") w = call(true, g_page + "/messages", { { "recipient", "{\"id\":" + mj::quote(p.to) + "}" }, { "messaging_type", "RESPONSE" }, { "message", "{\"text\":" + mj::quote(text) + "}" } }, v, why);
   else
   {
      Params a = { { "message", text } };
      const S l = get("Link");
      if(link && (l.compare(0, 8, "https://") == 0 || l.compare(0, 7, "http://") == 0)) a.push_back({ "link", l });
      w = call(true, g_page + "/feed", a, v, why);
   }
   id = p.kind == "message" ? v["message_id"].str() : p.kind == "hide" ? p.to : v["id"].str();
   if(w == OKAY && id.empty()) { why = "the answer has no number"; return LOST; }
   return w;
}

static bool done(const PbxSocial& p, const S& id)
{
   const bool post = p.kind != "answer" && p.kind != "message" && p.kind != "hide";
   bool kept = false;
   if(FILE *f = fopen((g_dir + "SENT.TXT").c_str(), "ab"))
   {
      fprintf(f, "%s\t%s\t%s\t%s\t%s\t%s\r\n", p.date.c_str(), p.kind.c_str(), p.who.c_str(), post ? ("https://www.facebook.com/" + id).c_str() : "-", id.c_str(), p.id.c_str());
      kept = !ferror(f);
      if(fclose(f)) kept = false;
   }
   if(!kept) say("!can't write SENT.TXT");
   if(!pbx_social_remove(p)) say("!can't delete %s.POST; it isn't sent again", p.id.c_str());
   return kept;
}

/* back to the sysop, with what Facebook said: nothing that somebody wrote gets lost */
static void back(PbxSocial p, const S& why)
{
   if(p.kind == "hide") { say("!Facebook doesn't hide the comment of %s: %s", p.who.c_str(), why.c_str()); pbx_social_remove(p); return; }
   say("!Facebook doesn't take \"%s\": %s.  It waits for the sysop now", p.text.substr(0, p.text.find('\n')).substr(0, 40).c_str(), why.c_str());
   p.ok = false; p.tried = 0; p.why = why;
   if(!pbx_social_save(p)) say("!can't write %s.POST", p.id.c_str());
}

static bool sendAll(bool& sent)
{
   std::vector<PbxSocial> v = pbx_social_all();
   v.erase(std::remove_if(v.begin(), v.end(), [](const PbxSocial& p) { return !p.ok; }), v.end());
   std::set<S> ids, mine;
   S t, why;
   if(!v.empty())
   {
      if(!readAll(g_dir + "SENT.TXT", t) && ftn_exists(g_dir + "SENT.TXT")) { say("!can't read SENT.TXT: nothing is sent"); return false; }
      for(const S& l : lines(t)) { const size_t e = l.rfind('\t'), a = e == S::npos || !e ? S::npos : l.rfind('\t', e - 1); if(a != S::npos) { ids.insert(l.substr(e + 1)); mine.insert(l.substr(a + 1, e - a - 1)); } }
   }
   int n = 0;
   for(PbxSocial& p : v)
   {
      if(ids.count(p.id)) { pbx_social_remove(p); continue; }         /* sent, but the file couldn't be deleted */
      if(n >= PER_RUN) { say("More than %d posts: the rest goes with the next run", PER_RUN); break; }
      const long long now = time(nullptr);
      S id;
      What w;
      if(p.tried && p.kind != "hide")
      {
         if(now >= p.tried && now - p.tried < SETTLE) continue;       /* it may not show yet */
         w = lookFor(p, mine, id, why);
         if(w != OKAY) { say("!It isn't known whether \"%s\" arrived, and the Page can't be read: %s; it waits", p.text.substr(0, p.text.find('\n')).substr(0, 40).c_str(), why.c_str()); g_trouble = why; if(w == TOKEN) stop(6, why); return false; }
         if(!id.empty()) { say("It had arrived: %s", p.kind.c_str()); if(!done(p, id)) return false; mine.insert(id); sent = true; continue; }
      }
      p.tried = now;
      if(!pbx_social_save(p)) { say("!can't write %s.POST; not sent", p.id.c_str()); return false; }
      w = put(p, true, id, why);
      if(w == LINK) { say("!Facebook can't use the address in Link (%s); this post goes without it", why.c_str()); w = put(p, false, id, why); }
      if(w == OKAY)
      {
         n++; sent = true; mine.insert(id);
         say(p.kind == "hide" ? "Hidden: a comment of %s" : p.kind == "answer" || p.kind == "message" ? "Answered: %s" : "Posted: %s", p.kind == "hide" || p.kind == "answer" || p.kind == "message" ? p.who.c_str() : (p.kind + ", " + p.text.substr(0, p.text.find('\n')).substr(0, 60)).c_str());
         if(!done(p, id)) return false;
         continue;
      }
      if(w == LOST) { say("!No clear answer from Facebook: %s; the next run looks whether it arrived", why.c_str()); return false; }
      p.tried = 0;                                                    /* it surely isn't there */
      const bool person = p.kind == "answer" || p.kind == "message" || p.kind == "hide";
      if(w == TWICE) { say("!Facebook says the same was posted a moment ago: %s.  Thrown away", p.text.substr(0, 40).c_str()); pbx_social_remove(p); continue; }
      if(w == REFUSED || w == LINK || (w == RIGHTS && person)) { back(p, why); continue; }
      if(!pbx_social_save(p)) say("!can't write %s.POST", p.id.c_str());
      say("!Not sent: %s", why.c_str());
      stop(w == LATER ? 1 : 6, why);
      return false;
   }
   return true;
}

/* ------------------------------------------------------------------ */
/* reading                                                             */
/* ------------------------------------------------------------------ */

static S lastRead(const char *key_)
{
   S t;
   readAll(g_dir + PBX_SOCIAL_FEED, t);
   for(const S& l : lines(t)) if(l.compare(0, strlen(key_), key_) == 0) return l.substr(strlen(key_));
   return "";
}

/* the Page's posts, for 105 "read".  -1: can't */
static int fetchFeed(bool keep)
{
   mj::Value v;
   S why;
   if(call(false, g_page + "/published_posts", { { "fields", "id,created_time,message,full_picture" }, { "limit", std::to_string(FEED_POSTS) } }, v, why) != OKAY || v["data"].type != mj::Value::Array)
   {
      say("!Can't read the Page's posts: %s; callers see the ones from before", why.c_str());
      g_trouble = "the Page's posts can't be read: " + why;
      return -1;
   }
   S o = "Time=" + std::to_string((long long)time(nullptr)) + "\nHandle=" + g_name + "\n";
   int n = 0;
   for(const mj::Value& x : v["data"].a)
   {
      const S t = plain(x["message"].str());
      if(t.empty() && x["full_picture"].str().empty()) continue;      /* "changed the cover photo" and the like */
      o += "Post=" + std::to_string(when(x["created_time"].str())) + "\n";
      for(const S& l : lines(t.empty() ? "[Picture]" : t)) o += "Text=" + l + "\n";
      n++;
   }
   if(keep && !writeAll(g_dir + PBX_SOCIAL_FEED, o + "End=\n")) say("!can't write %s; again with the next run", PBX_SOCIAL_FEED);
   return n;
}

/* SEEN.TXT: "<time> <number>" of every comment and message that was fetched */
struct Seen
{
   std::set<S> ids;
   S all;
   bool ok = true;
   Seen()
   {
      S t;
      if(!readAll(g_dir + "SEEN.TXT", t) && ftn_exists(g_dir + "SEEN.TXT")) { ok = false; return; }
      const long long now = time(nullptr);
      for(const S& l : lines(t)) { const size_t e = l.find(' '); if(e != S::npos && now - atoll(l.c_str()) < (IN_DAYS + 2) * 86400LL) { ids.insert(l.substr(e + 1)); all += l + "\n"; } }
   }
   /* noted before it is shown: rather one comment missed after a crash than the same again and again on a full disk */
   bool fresh(const S& id, long long t)
   {
      const long long now = time(nullptr);
      if(id.empty() || !t || now - t > IN_DAYS * 86400LL || ids.count(id)) return false;
      const S more = all + std::to_string(t) + " " + id + "\n";
      if(!writeAll(g_dir + "SEEN.TXT", more)) { say("!can't write SEEN.TXT"); ok = false; return false; }
      all = more; ids.insert(id);
      return true;
   }
};

static void take(Seen& seen, const char *kind, const S& about, const S& to, const mj::Value& x, int& n)
{
   const long long t = when(x["created_time"].str());
   if(!seen.ok || !seen.fresh(x["id"].str(), t)) return;
   PbxSocial p;
   p.kind = kind; p.to = to; p.about = about; p.tried = t;
   p.who = nice(x["from"]["name"].str(), 60);
   if(p.who.empty()) p.who = "somebody";
   p.text = plain(x["message"].str());
   if(p.text.size() > IN_MOST) p.text = p.text.substr(0, IN_MOST) + "...";
   if(p.text.empty()) p.text = "[Picture or sticker]";
   if(pbx_social_in_add(p)) n++; else say("!can't write in DATA\\FACEBOOK\\Q");
}

/* -1: can't.  seen = nullptr: only count */
static int fetchComments(Seen *seen)
{
   mj::Value v;
   S why;
   const What w = call(false, g_page + "/published_posts", { { "limit", "25" },
      { "fields", "id,message,comments.filter(stream).order(reverse_chronological).limit(50){id,created_time,message,from{id,name}}" } }, v, why);
   if(w != OKAY || v["data"].type != mj::Value::Array) { say("!Can't read the comments: %s", why.c_str()); g_trouble = "comments can't be read: " + why; return -1; }
   int n = 0;
   for(const mj::Value& post : v["data"].a)
   {
      const std::vector<mj::Value>& c = post["comments"]["data"].a;
      for(size_t i = c.size(); i-- > 0;)            /* oldest first */
      {
         if(c[i]["from"]["id"].str() == g_page) continue;
         if(seen) take(*seen, "comment", nice(post["message"].str(), 60), c[i]["id"].str(), c[i], n); else n++;
      }
   }
   return n;
}

static int fetchMessages(Seen *seen)
{
   mj::Value v;
   S why;
   const What w = call(false, g_page + "/conversations", { { "platform", "messenger" }, { "limit", "25" }, { "fields", "id,updated_time,messages.limit(10){id,created_time,message,from}" } }, v, why);
   if(w != OKAY || v["data"].type != mj::Value::Array) { say("!Can't read the private messages: %s", why.c_str()); g_trouble = "private messages can't be read: " + why; return -1; }
   int n = 0;
   for(const mj::Value& talk : v["data"].a)
   {
      const std::vector<mj::Value>& m = talk["messages"]["data"].a;
      size_t from = 0;                               /* newest first: what the Page has answered already is done */
      while(from < m.size() && m[from]["from"]["id"].str() != g_page) from++;
      for(size_t i = from; i-- > 0;)
      {
         const S who = m[i]["from"]["id"].str();
         if(who.empty()) continue;
         if(seen) take(*seen, "message", "", who, m[i], n); else n++;
      }
   }
   return n;
}

static bool readAllNew()
{
   bool ok = fetchFeed(true) >= 0;
   if(!yes("Comments") && !yes("Messages")) return ok;
   Seen seen;
   if(!seen.ok) { say("!can't read SEEN.TXT"); return false; }
   int c = 0, m = 0;
   if(yes("Comments") && (c = fetchComments(&seen)) < 0) { ok = false; c = 0; }
   if(yes("Messages") && (m = fetchMessages(&seen)) < 0) { ok = false; m = 0; }
   if(c || m) say("New from Facebook: %d comments, %d messages (menu function 105, answers)", c, m);
   return ok && seen.ok;
}

/* ------------------------------------------------------------------ */
/* setup and check                                                     */
/* ------------------------------------------------------------------ */

static void rights(const mj::Value& d)               /* an answer of debug_token */
{
   static const struct { const char *name, *what; } need[] = {
      { "pages_manage_posts", "post" }, { "pages_read_engagement", "see what is on the Page" },
      { "pages_read_user_content", "read comments" }, { "pages_manage_engagement", "answer and hide comments" },
      { "pages_messaging", "private messages" } };
   std::set<S> has;
   for(const mj::Value& x : d["scopes"].a) has.insert(x.str());
   if(has.empty()) return;
   for(const auto& x : need) printf("  %-26s %s  (%s)\n", x.name, has.count(x.name) ? "yes" : "NO ", x.what);
   const long long e = d["expires_at"].num();
   if(e > 0) { const time_t t = time_t(e); char b[40]; strftime(b, sizeof b, "%Y-%m-%d %H:%M", localtime(&t)); printf("  The token ends at %s: run pbxface setup with a new one before that.\n", b); }
   else printf("  The token has no end date.\n");
}

static S pageName(S s)                               /* also from its address */
{
   s = low(strip(s));
   while(!s.empty() && s.back() == '/') s.pop_back();
   const size_t a = s.find("facebook.com/");
   if(a != S::npos) s = s.substr(a + 13);
   if(!s.empty() && s[0] == '@') s.erase(0, 1);
   return s;
}

/* in PBX.INI, [Facebook]: the Page's token in, the app secret out.  The rest of the file stays as it is, byte by byte */
static bool keepToken(const S& token)
{
   S t, o;
   if(g_st.path.empty() || !readAll(g_st.path, t)) return false;
   const S nl = t.find("\r\n") != S::npos ? "\r\n" : "\n";
   bool in = false, put_ = false;
   for(size_t a = 0; a < t.size();)
   {
      size_t e = t.find('\n', a);
      e = e == S::npos ? t.size() : e + 1;
      const S l = t.substr(a, e - a), s = strip(l);
      a = e;
      if(!s.empty() && s[0] == '[') { in = low(s).compare(0, 10, "[facebook]") == 0; o += l; if(in && !put_) { if(l.back() != '\n') o += nl; o += "Token = " + token + nl; put_ = true; } continue; }
      const size_t q = s.find('=');
      const S k = q == S::npos ? S() : low(strip(s.substr(0, q)));
      if(in && (k == "token" || k == "appsecret")) continue;
      o += l;
   }
   if(!put_ || !writeAll(g_st.path, o)) return false;
   return g_st.load(syspath) && get("Token") == token;
}

/* from a token of the Graph API Explorer, which lasts an hour or two, to the Page's own, which has no end date */
static int setup()
{
   const S app = get("AppID"), secret = get("AppSecret"), first = get("Token"), want = pageName(get("Page"));
   if(app.empty() || secret.empty() || first.empty()) { printf("Fill in App ID, App secret and Token first: pbxcfg, Networks, Facebook.  docs/FACEBOOK.md\n"); return 1; }
   const S both = app + "|" + secret;
   mj::Value v, d;
   S why;
   if(call(false, "debug_token", { { "input_token", first } }, d, why, both) != OKAY) { printf("Facebook doesn't know this App ID with this App secret, or can't be reached: %s\n", why.c_str()); return 1; }
   d = mj::Value(d["data"]);
   if(!d["is_valid"].truthy()) { printf("The token isn't valid any more.  Make a new one in the Graph API Explorer, put it in and run this again soon.\n"); return 1; }
   S page = first, name;
   if(d["type"].str() == "PAGE") { if(d["expires_at"].num() > 0) { printf("This is a Page token that ends soon.  In the Graph API Explorer choose \"User Token\", and put that one in.\n"); return 1; } }
   else
   {
      if(call(false, "oauth/access_token", { { "grant_type", "fb_exchange_token" }, { "client_id", app }, { "client_secret", secret }, { "fb_exchange_token", first } }, v, why, "") != OKAY || v["access_token"].str().empty())
         { printf("Facebook doesn't give a long-lasting token: %s\n", why.c_str()); return 1; }
      const S user = v["access_token"].str();
      if(call(false, "me/accounts", { { "fields", "id,name,username,access_token" }, { "limit", "100" } }, v, why, user) != OKAY) { printf("Can't get the list of your Pages: %s\n", why.c_str()); return 1; }
      std::vector<mj::Value> pages = v["data"].a, fit;
      for(const mj::Value& x : pages) if(want.empty() || low(x["id"].str()) == want || low(x["username"].str()) == want || low(nice(x["name"].str(), 200)) == want) fit.push_back(x);
      if(fit.empty() && !want.empty() && want.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-_") == S::npos && call(false, want, { { "fields", "id,name,access_token" } }, v, why, user) == OKAY) fit.push_back(v);      /* Pages of a business aren't always in the list */
      if(fit.size() != 1)
      {
         printf(pages.empty() ? "You gave the app no Page.  Make the token again and tick your Page when Facebook asks.\n" : "Which Page?  Put its name or address in the field Page:\n");
         for(const mj::Value& x : pages) printf("  %s  (%s)\n", nice(x["name"].str(), 80).c_str(), x["username"].str().empty() ? x["id"].str().c_str() : x["username"].str().c_str());
         return 1;
      }
      page = fit[0]["access_token"].str();
      if(page.empty()) { printf("Facebook gives no token for this Page.  You need full control of it, and the permissions of docs/FACEBOOK.md.\n"); return 1; }
   }
   if(!keepToken(page)) { printf("Can't write PBX.INI.  Nothing is changed.\n"); return 1; }
   if(logIn(why) != OKAY) { printf("The Page's token is kept, but it doesn't work: %s\n", why.c_str()); return 1; }
   printf("Done.  PB-X can use the Page \"%s\" now.\n", g_name.c_str());
   if(call(false, "debug_token", { { "input_token", page } }, v, why, both) == OKAY) rights(v["data"]);
   printf("The Page's token is in PBX.INI, the App secret isn't any more.\nNow: is the app published (docs/FACEBOOK.md, step 6)?  If not, nobody but you sees the posts.\n");
   remove((g_dir + "STOP.TXT").c_str()); remove((g_dir + PBX_SOCIAL_TROUBLE).c_str());
   return 0;
}

static int check()
{
   S why;
   if(logIn(why) != OKAY) { say("!Can't use Facebook: %s", why.c_str()); return 1; }
   printf("Connected to the Page \"%s\" (%s).  Posts are switched %s.\n", g_name.c_str(), g_page.c_str(), yes("Enabled") ? "on" : "off");
   mj::Value v;
   if(call(false, "debug_token", { { "input_token", g_token } }, v, why) == OKAY) rights(v["data"]);
   bool ok = true;
   int n = fetchFeed(false);
   if(n >= 0) printf("Callers can see %d posts (menu function 105, read).\n", n); else ok = false;
   if(yes("Comments")) { if((n = fetchComments(nullptr)) >= 0) printf("Comments can be read: %d.\n", n); else ok = false; }
   if(yes("Messages")) { if((n = fetchMessages(nullptr)) >= 0) printf("Private messages can be read: %d not answered yet.\n", n); else ok = false; }
   return ok ? 0 : 1;
}

static int run(int argc, char **argv)
{
   S what;
   pbx_social_net = &PBX_FACEBOOK;
   const int r = setUp(argc, argv, "pbxface", { "setup", "check", "status", "preview" },
      "PB-X on Facebook\nusage: pbxface [-D<dir>] [setup | check | preview | status]\n"
      "  setup:   once: makes the Page's own token from App ID, App secret and your token\n"
      "  check:   does it work, and what is allowed?  Posts nothing\n"
      "  preview: what today's announcements would be now; posts and keeps nothing\n"
      "  status:  what waits\nsettings: pbxcfg, Networks, Facebook; docs/FACEBOOK.md\n", what);
   if(r >= 0) return r;
   if(what == "setup") return setup();
   if(what == "check") return check();
   if(what == "status")
   {
      int ok = 0, wait = 0;
      S t;
      for(const PbxSocial& p : pbx_social_all()) (p.ok ? ok : wait)++;
      printf("Facebook is %s: %d to send, %d waiting for the sysop, %d comments and messages to look at\n", yes("Enabled") ? "on" : "off", ok, wait, int(pbx_social_all(".IN").size()));
      if(readAll(g_dir + PBX_SOCIAL_TROUBLE, t)) printf("Trouble: %s\n", strip(t).c_str());
      return 0;
   }
   if(!yes("Enabled") && what.empty()) { say("Facebook is switched off (pbxcfg, Networks, Facebook)"); return 0; }
   g_dry = what == "preview";
   if(!g_dry) openLog("PBXFACE");
   pbx_session_start(syspath);
   struct End { ~End() { pbx_session_end(); if(g_log) fclose(g_log); g_log = nullptr; } } end;
   if(g_dry) return announce() ? 0 : 1;
   FtnLock locked(g_dir + "PBXFACE.RUN");
   if(!locked.ok) { say("!another pbxface is running"); return 3; }
   dropHeld();
   for(const PbxSocial& p : pbx_social_all())
      if(p.ok && time(nullptr) - made(p.id) > KEEP_DAYS * 86400LL && p.kind != "caller" && p.kind != "answer" && p.kind != "message") { say("!Thrown away, it couldn't be sent for %d days: %s", KEEP_DAYS, p.kind.c_str()); pbx_social_remove(p); }
   bool ok = announce();
   int n = 0;
   for(const PbxSocial& p : pbx_social_all()) if(p.ok) n++;
   if(onHold()) { if(n) say("%d posts wait: Facebook refused the last one; see pbxface status", n); return 1; }
   const long long now = time(nullptr), last = atoll(lastRead("Time=").c_str());
   bool due = now - last >= READ_EVERY || last > now, sent = false;
   if(!n && !due) return ok ? 0 : 1;
   S why;
   const What w = logIn(why);
   if(w != OKAY)
   {
      say("!Can't use Facebook: %s", why.c_str());
      if(w == LOST) return 1;                       /* no answer: again with the next run */
      stop(w == LATER ? 1 : 6, why);
      writeAll(g_dir + PBX_SOCIAL_TROUBLE, g_trouble + "\n");
      return 1;
   }
   remove((g_dir + "STOP.TXT").c_str());
   ok = sendAll(sent) && ok;
   const bool read = (due || sent) && !onHold();
   if(read) ok = readAllNew() && ok;
   if(!g_trouble.empty()) writeAll(g_dir + PBX_SOCIAL_TROUBLE, g_trouble + "\n");
   else if(read) remove((g_dir + PBX_SOCIAL_TROUBLE).c_str());
   return ok ? 0 : 1;
}

int main(int argc, char **argv) { return pbx_tool_main("pbxface", run, argc, argv, [](const std::string& s) { say("%s", s.c_str()); }); }
