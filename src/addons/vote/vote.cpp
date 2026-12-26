/*
 * vote.cpp - PB-X add-on: the voting booth
 *
 *   VOTE                 the questions; vote, or change a vote (Mystic's VV)
 *   VOTE 3               question 3
 *   VOTE NEW             all questions the caller hasn't voted on (VN)
 *   VOTE CHECK           says how many those are, nothing when there are none
 *   VOTE RESULTS [3]     the results (VR)
 *   VOTE ADD             a new question (VA)
 *   VOTE DELETE          delete a question (VD)
 *
 * DATA\VOTE.DAT has the questions, as text a sysop can edit; DATA\VOTES.DAT the
 * votes, a line each (question|answer|name|date), the last line of a caller
 * counts.  Settings: ADDONS\VOTE\VOTE.INI; words: its .LNG files.
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#include "../common/addontext.hpp"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <thread>
#ifdef _WIN32
#  include <fcntl.h>
#  include <io.h>
#  include <sys/stat.h>
#else
#  include <fcntl.h>
#  include <sys/stat.h>
#  include <unistd.h>
#endif

static S today()
{
   char b[20]; time_t t = time(nullptr);
   strftime(b, sizeof b, "%Y-%m-%d", localtime(&t));
   return b;
}

/* one node at a time changes the files */
struct Lock
{
   S file; bool have = false;
   Lock() : file(S(H->data_dir) + "VOTE.LCK")
   {
      for(int i = 0; i < 100 && !have; i++)
      {
#ifdef _WIN32
         int f = _open(file.c_str(), _O_CREAT | _O_EXCL | _O_WRONLY, _S_IREAD | _S_IWRITE);
         if(f >= 0) { _close(f); have = true; break; }
#else
         int f = open(file.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0644);
         if(f >= 0) { close(f); have = true; break; }
#endif
         struct stat st;
         if(!stat(file.c_str(), &st) && time(nullptr) - st.st_mtime > 30) remove(file.c_str());    /* left by a crash */
         std::this_thread::sleep_for(std::chrono::milliseconds(50));
      }
      if(!have) addon_log("VOTE: can't lock " + file);
   }
   ~Lock() { if(have) remove(file.c_str()); }
};

struct Question
{
   int n = 0;
   S text, by, added, until;
   long level = 0;
   bool forced = false, own = false;
   std::map<int, S> answers;
   std::map<S, int> votes;                                 /* name (small letters) -> answer */
   bool open() const { return (until.empty() || until >= today()) && answers.size() > 1; }
};

struct Booth
{
   AddonIni ini { "VOTE" };
   AddonWords w { "VOTE" };
   S qfile { S(H->data_dir) + "VOTE.DAT" }, vfile { S(H->data_dir) + "VOTES.DAT" }, me;
   std::map<int, Question> q;
   int cols = 80, rows = 24, line = 0;
   bool gone = false;

   Booth()
   {
      char b[80] = "";
      H->user_text("name", b, sizeof b);
      me = b;
      std::replace(me.begin(), me.end(), '|', ' ');
      H->user_screen(&cols, &rows);
      if(cols < 30) cols = 80;
      if(rows < 10) rows = 24;
      load();
   }
   void load()
   {
      q.clear();
      std::map<S, S> m;
      addon_read(qfile, m);
      for(auto& x : m)
      {
         if(x.first.compare(0, 9, "question ")) continue;
         int n = atoi(x.first.c_str() + 9);
         S k = x.first.substr(x.first.find('/') + 1);
         if(n < 1) continue;
         Question& a = q[n];
         a.n = n;
         if(k == "text") a.text = x.second;
         else if(k == "by") a.by = x.second;
         else if(k == "added") a.added = x.second;
         else if(k == "until") a.until = x.second;
         else if(k == "level") a.level = atol(x.second.c_str());
         else if(k == "forced") a.forced = !x.second.empty() && strchr("YyTt1", x.second[0]);
         else if(k == "ownanswers") a.own = !x.second.empty() && strchr("YyTt1", x.second[0]);
         else if(k.compare(0, 7, "answer ") == 0 && atoi(k.c_str() + 7) > 0) a.answers[atoi(k.c_str() + 7)] = x.second;
      }
      if(FILE *f = fopen(vfile.c_str(), "rb"))
      {
         char b[300];
         while(fgets(b, sizeof b, f))
         {
            int n = 0, a = 0, at = 0;
            if(sscanf(b, "%d|%d|%n", &n, &a, &at) < 2 || !at || !q.count(n)) continue;
            S name = b + at;
            name = lower(trim(name.substr(0, name.find('|'))));
            if(q[n].answers.count(a)) q[n].votes[name] = a;
         }
         fclose(f);
      }
   }
   bool mine(const Question& a) const { return a.votes.count(lower(me)) != 0; }
   bool sees(const Question& a) const { return H->user_level() >= a.level && !a.text.empty(); }

   /* ---- the screen: a page at a time */
   void more(int n = 1)
   {
      line += n;
      if(line < rows - 2 || gone) return;
      line = 0;
      w.say("More");
      if(H->get_key(-1) == -2) gone = true;
      H->write(("\r" + S(size_t(cols - 1), ' ') + "\r").c_str());
   }
   void out(const S& key, std::initializer_list<S> v = {})
   {
      S t = w.get(key, v);
      if(gone) return;
      H->write(t.c_str());
      more(int(std::count(t.begin(), t.end(), '\n')));
   }
   /* the caller's text in lines of his width */
   std::vector<S> wrap(S t, size_t width) const
   {
      std::vector<S> v;
      t = addon_plain(t);
      while(t.size() > width)
      {
         size_t k = t.rfind(' ', width);
         if(k == S::npos || k < width / 3) k = width;
         v.push_back(trim(t.substr(0, k)));
         t = trim(t.substr(k));
      }
      v.push_back(t);
      return v;
   }
   static S pad(S s, size_t n) { s.resize(n, ' '); return s; }
   static S right(long v, size_t n) { S s = std::to_string(v); return s.size() < n ? S(n - s.size(), ' ') + s : s; }
   S ask(const S& key, int max, std::initializer_list<S> v = {})
   {
      std::vector<char> b(size_t(max + 2));
      line = 0;
      H->write(w.get(key, v).c_str());
      if(gone || H->get_line(b.data(), max + 1) == -2) { gone = true; return ""; }
      return trim(b.data());
   }
   void question(const Question& a)
   {
      out("Question", { std::to_string(a.n), addon_plain(a.by), a.added, a.until });
      for(auto& l : wrap(a.text, size_t(cols - 4))) out("QuestionText", { l });
   }

   /* 0 = none */
   int choose(const S& prompt, bool all)
   {
      out("Header");
      int shown = 0;
      for(auto& x : q)
      {
         if(!sees(x.second) || (!all && !x.second.open())) continue;
         auto t = wrap(x.second.text, size_t(cols - 11));
         out(mine(x.second) ? "RowVoted" : "Row", { right(x.first, 3), t[0] });
         for(size_t i = 1; i < t.size(); i++) out("RowMore", { t[i] });
         shown++;
         if(gone) return 0;
      }
      if(!shown) { out("NoQuestions"); return 0; }
      for(;;)
      {
         S s = ask(prompt, 3);
         if(gone || s.empty()) return 0;
         auto i = q.find(atoi(s.c_str()));
         if(i != q.end() && sees(i->second) && (all || i->second.open())) return i->first;
         w.say("NotThere");
      }
   }

   void results(int n)
   {
      const Question& a = q[n];
      question(a);
      long total = long(a.votes.size());
      std::map<int, long> c;
      for(auto& v : a.votes) c[v.second]++;
      /* number, text, votes, %, bar: the bar gets what is left of the line */
      size_t text = cols < 60 ? size_t(cols - 16) : 34, bar = cols < 60 ? 0 : size_t(cols - 1 - 34 - 18);
      auto i = a.votes.find(lower(me));
      for(auto& x : a.answers)
      {
         long k = c[x.first], pc = total ? (k * 100 + total / 2) / total : 0;
         size_t len = total ? size_t((long(bar) * k + total / 2) / total) : 0;
         auto t = wrap(x.second, text);
         out(i != a.votes.end() && i->second == x.first ? "ResultMine" : "Result", { pad(t[0], text), right(k, 4), right(pc, 3), S(len, '\xDB') });
         for(size_t j = 1; j < t.size(); j++) out("ResultMore", { t[j] });
      }
      out("Total", { std::to_string(total) });
   }

   bool addVote(int n, int answer)
   {
      Lock l;
      FILE *f = fopen(vfile.c_str(), "ab");
      if(!f) { addon_log("VOTE: can't write " + vfile); return false; }
      S s = std::to_string(n) + "|" + std::to_string(answer) + "|" + me + "|" + today() + "\r\n";
      bool ok = fwrite(s.data(), 1, s.size(), f) == s.size();
      return fclose(f) == 0 && ok;
   }
   /* the lines of VOTE.DAT, changed by fn and written back */
   template<class F> bool edit(F fn)
   {
      Lock l;
      if(!l.have) return false;
      S all;
      if(FILE *f = fopen(qfile.c_str(), "rb")) { char b[4096]; size_t n; while((n = fread(b, 1, sizeof b, f)) > 0) all.append(b, n); fclose(f); }
      std::vector<S> v;
      for(size_t a = 0; a < all.size(); ) { size_t e = all.find('\n', a); S x = all.substr(a, e == S::npos ? S::npos : e - a); if(!x.empty() && x.back() == '\r') x.pop_back(); v.push_back(x); a = e == S::npos ? all.size() : e + 1; }
      if(!fn(v)) return false;
      S t = qfile + ".new", o;
      for(auto& x : v) o += x + "\r\n";
      FILE *f = fopen(t.c_str(), "wb");
      if(!f) { addon_log("VOTE: can't write " + t); return false; }
      bool ok = fwrite(o.data(), 1, o.size(), f) == o.size();
      if(fclose(f) || !ok) { remove(t.c_str()); return false; }
#ifdef _WIN32
      remove(qfile.c_str());
#endif
      return rename(t.c_str(), qfile.c_str()) == 0;
   }
   static bool section(const std::vector<S>& v, int n, size_t& a, size_t& e)
   {
      for(a = 0; a < v.size(); a++)
      {
         S t = lower(trim(v[a]));
         if(t.compare(0, 10, "[question ") || atoi(t.c_str() + 10) != n) continue;
         for(e = a + 1; e < v.size() && (trim(v[e]).empty() || trim(v[e])[0] != '['); e++) {}
         return true;
      }
      return false;
   }

   /* false: the caller quit (or has gone) */
   bool vote(int n, bool must)
   {
      Question& a = q[n];
      bool had = mine(a);
      if(had && !ini.yes("vote/changevote", true)) { results(n); return !gone; }
      question(a);
      size_t max = size_t(std::max(2L, ini.num("vote/maxanswers", 15)));
      bool own = a.own && a.answers.size() < max;
      for(auto& x : a.answers)
      {
         auto t = wrap(x.second, size_t(cols - 8));
         out(had && a.votes[lower(me)] == x.first ? "AnswerMine" : "Answer", { right(x.first, 3), t[0] });
         for(size_t i = 1; i < t.size(); i++) out("AnswerMore", { t[i] });
      }
      int answer = 0;
      while(!answer)
      {
         S s = ask(own ? must ? "VoteOwnMust" : "VoteOwn" : must ? "VoteMust" : "Vote", 3);
         if(gone) return false;
         if(s.empty()) { if(must) continue; return false; }
         if(own && lower(s) == lower(w.get("OwnKey")))
         {
            S t = ask("OwnAnswer", std::min(70, cols - 4));
            if(gone) return false;
            if(t.empty()) continue;
            bool ok = edit([&](std::vector<S>& v) {
               size_t b, e;
               if(!section(v, n, b, e)) return false;
               int hi = 0;
               for(size_t i = b; i < e; i++) { S l = lower(trim(v[i])); if(l.compare(0, 7, "answer ") == 0) hi = std::max(hi, atoi(l.c_str() + 7)); }
               while(e > b + 1 && trim(v[e - 1]).empty()) e--;
               answer = hi + 1;
               v.insert(v.begin() + long(e), "Answer " + std::to_string(answer) + " = " + addon_plain(t));
               return true; });
            if(!ok) { w.say("CantSave"); return true; }
         }
         else if(a.answers.count(atoi(s.c_str()))) answer = atoi(s.c_str());
         else w.say("NotThere");
      }
      if(!addVote(n, answer)) { w.say("CantSave"); return true; }
      addon_log("voting booth: question " + std::to_string(n) + ", answer " + std::to_string(answer));
      load();
      out("Thanks");
      if(ini.yes("vote/showresults", true) && q.count(n)) results(n);
      return !gone;
   }

   std::vector<int> fresh()
   {
      std::vector<int> v;
      for(auto& x : q) if(sees(x.second) && x.second.open() && !mine(x.second)) v.push_back(x.first);
      return v;
   }

   void add()
   {
      if(H->user_level() < ini.num("vote/addlevel", 50)) { w.say("NoAccess"); return; }
      S t = ask("AddQuestion", std::min(75, cols - 3));
      if(gone || t.empty()) return;
      std::vector<S> v;
      size_t max = size_t(std::max(2L, ini.num("vote/maxanswers", 15)));
      w.say("AddAnswers", { std::to_string(max) });
      while(v.size() < max)
      {
         S x = ask("AddAnswer", std::min(70, cols - 5), { right(long(v.size() + 1), 3) });
         if(gone) return;
         if(x.empty()) break;
         v.push_back(addon_plain(x));
      }
      if(v.size() < 2) { w.say("AddTooFew"); return; }
      w.say("AddOwn");
      int own = H->ask(0), must = 0;
      if(own >= 0 && H->user_level() >= ini.num("vote/deletelevel", 255)) { w.say("AddForced"); must = H->ask(0); }
      if(own < 0 || must < 0) return;
      w.say("AddSave");
      if(H->ask(1) != 1) return;
      int n = 0;
      bool ok = edit([&](std::vector<S>& l) {
         for(auto& s : l) { S k = lower(trim(s)); if(k.compare(0, 10, "[question ") == 0) n = std::max(n, atoi(k.c_str() + 10)); }
         n++;
         if(l.empty()) l.push_back("; The voting booth's questions (VOTE add-on).  Also: Level = 50 (who sees it), Until = 2027-12-31");
         l.insert(l.end(), { "", "[Question " + std::to_string(n) + "]", "Text = " + addon_plain(t), "By = " + me, "Added = " + today(),
                             S("OwnAnswers = ") + (own ? "Yes" : "No"), S("Forced = ") + (must ? "Yes" : "No") });
         for(size_t i = 0; i < v.size(); i++) l.push_back("Answer " + std::to_string(i + 1) + " = " + v[i]);
         return true; });
      if(!ok) { w.say("CantSave"); return; }
      addon_log("voting booth: new question " + std::to_string(n) + ": " + addon_plain(t));
      w.say("Added", { std::to_string(n) });
   }
   void del()
   {
      if(H->user_level() < ini.num("vote/deletelevel", 255)) { w.say("NoAccess"); return; }
      int n = choose("ChooseDelete", true);
      if(!n) return;
      w.say("SureDelete", { std::to_string(n), addon_plain(q[n].text) });
      if(H->ask(0) != 1) return;
      bool ok = edit([&](std::vector<S>& v) { size_t a, e; if(!section(v, n, a, e)) return false; v.erase(v.begin() + long(a), v.begin() + long(e)); return true; });
      if(!ok) { w.say("CantSave"); return; }
      /* its votes too: a new question may get this number */
      {
         Lock l;
         S keep, id = std::to_string(n) + "|";
         if(FILE *f = fopen(vfile.c_str(), "rb")) { char b[300]; while(fgets(b, sizeof b, f)) if(S(b).compare(0, id.size(), id)) keep += b; fclose(f); }
         if(FILE *f = fopen(vfile.c_str(), "wb")) { fwrite(keep.data(), 1, keep.size(), f); fclose(f); }
      }
      addon_log("voting booth: question " + std::to_string(n) + " deleted");
      w.say("Deleted");
      load();
   }

   int run(const S& cmd, int n)
   {
      if(cmd == "check") { auto v = fresh(); if(!v.empty()) w.say(v.size() == 1 ? "CheckOne" : "Check", { std::to_string(v.size()) }); return 0; }
      if(cmd == "new")
      {
         auto v = fresh();
         if(v.empty()) { w.say("NothingNew"); return 0; }
         for(int x : v) if(!vote(x, q[x].forced) && (gone || !std::any_of(v.begin(), v.end(), [&](int y) { return y > x && q[y].forced; }))) break;
      }
      else if(cmd == "add") add();
      else if(cmd == "delete") del();
      else if(cmd == "results")
      {
         if(!n) while((n = choose("ChooseResults", true)) != 0) { results(n); if(!gone) addon_prompt(PROMPT_PRESS_ENTER); }
         else if(q.count(n) && sees(q[n])) results(n);
         else { w.say("NotThere"); return 1; }
         return 0;
      }
      else if(cmd.empty())
      {
         if(!n) { while((n = choose("Choose", false)) != 0) { vote(n, false); if(!gone) addon_prompt(PROMPT_PRESS_ENTER); } return 0; }
         if(!q.count(n) || !sees(q[n]) || !q[n].open()) { w.say("NotThere"); return 1; }
         vote(n, q[n].forced);
      }
      else { addon_log("VOTE: \"" + cmd.substr(0, 40) + "\" is not NEW, CHECK, RESULTS, ADD or DELETE"); return 1; }
      if(!gone) addon_prompt(PROMPT_PRESS_ENTER);
      return 0;
   }
};

static int PBX_ADDON_CALL
a_run(const char *args)
{
   if(!H->write || H->user_record() < 0) return 1;
   try
   {
      S a = lower(trim(args ? args : ""));
      int n = 0;
      size_t d = a.find_first_of("0123456789");
      if(d != S::npos) { n = atoi(a.c_str() + d); a = trim(a.substr(0, d)); }
      return Booth().run(a, n);
   }
   catch(...) { addon_log("VOTE: ended by an error"); return 1; }
}
static int PBX_ADDON_CALL a_load(const PbxHost *h) { ADDON_NEEDS_NEW("VOTE") H = h; return 0; }
static const PbxAddon g_addon = { PBX_ADDON_API, sizeof(PbxAddon), "VOTE", "1.0", "Voting booth", a_load, NULL, NULL, NULL, NULL, a_run };
extern "C" PBX_ADDON_EXPORT const PbxAddon * PBX_ADDON_CALL pbx_addon_entry(void) { return &g_addon; }
