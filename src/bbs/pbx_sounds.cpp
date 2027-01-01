/*
 * pbx_sounds.cpp - PB-X: a library of sound files (menu function 104)
 *
 *   104 <folder> [;title [;seconds]]
 *
 * The folders are categories.  Every sound has a description, a source and a
 * license from SOUNDS.TXT (in the library's folder or any folder below it):
 *
 *   path <TAB> description <TAB> source <TAB> license
 *
 * A path that ends in / is a folder: its description is the category's name,
 * its source and license hold for everything in it.  Paths are compared by
 * their letters and digits only and without the ending, so a list fits the
 * WAV and the MP3 of a sound and what download programs make of odd names.
 *
 * Enter plays a sound in the caller's terminal (SyncTERM's audio commands:
 * SyncTERM, Carrier, IcyTerm, the web terminal), D sends the file as it is,
 * B the tagged ones in one ZIP.  Tags are kept in DATA\SOUNDTAG, one file for
 * each caller, until they are downloaded or cleared; logoff() asks.
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#define Use_TagList
#define Use_LinkedList
#include <string>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
#include <tswin.hpp>
#include "proboard.hpp"
#include "pbx_browse.hpp"
#include "pbx_codes.hpp"
#include "pbx_fit.hpp"
#include "pbx_msgc.hpp"
#include "pbx_platform.h"
#include "pbx_prompt.hpp"
#include "pbx_soundconv.hpp"
#include "pbx_sounds.hpp"
#include "session.hpp"
#include "miniz.h"

namespace fs = std::filesystem;
typedef std::string S;
#ifdef _WIN32
static const char SEP = '\\';
#else
static const char SEP = '/';
#endif
static const size_t MAX_TAGS = 100;                         /* download() takes no more either */
static const long long MAX_BATCH = 300LL << 20;             /* bytes packed for one caller */
static const size_t FLAT = 300;                             /* a category with at most this many sounds is one list */
static const char *const ZIPNAME = "SOUNDS.ZIP";

static S lower(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }
static S trim(const S& s)
{
   size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
   return a == S::npos ? "" : s.substr(a, b - a + 1);
}
static S host(const S& dos) { char h[1024]; pbx_host_path(dos.c_str(), h, sizeof h); return h; }
static S pad(S s, int w) { s.resize(size_t(std::max(0, w)), ' '); return s; }
static S left(S s, int w)                                   /* padded on the left */
{
   if(int(s.size()) < w) s.insert(0, size_t(w) - s.size(), ' ');
   return s;
}

/* a prompt as a part of another: without its own color, which goes in front as two characters */
static S
text(const char *prompt, std::initializer_list<S> v = {})
{
   S t = pbx_fill(prompt, v);
   return t.size() > 1 && t[0] == '\x1a' ? t.substr(2) : t;
}

/* ------------------------------------------------------------ the library */
namespace {
struct Note { S desc, source, license; };
struct Sound
{
   S rel;                                     /* from the library's folder, with / */
   S desc;
   bool looked = false;
   long long size = 0;
   PbxSoundInfo info;
   S name() const { size_t p = rel.find_last_of('/'); return p == S::npos ? rel : rel.substr(p + 1); }
};
struct Library
{
   S root;                                    /* with the separator at the end */
   std::vector<Sound> all;                    /* in order of path */
   std::map<S, Note> notes;
   std::map<S, S> byName;                     /* a long name alone -> its key in notes; "" = there are two.  For folders that were moved */
   bool scan();
   S path(const Sound& s) const { S r = s.rel; for(char& c : r) if(c == '/') c = SEP; return root + r; }
   Note note(const S& rel) const;             /* source and license from the folders above when it has none */
   void look(Sound& s) const;
   int find(const S& rel) const;
   const Note *entry(const S& k) const;       /* what the list says of a key */
   bool edit(const Sound& s, const Note& n);
private:
   void folder(const S& dir, const S& rel, int depth);
   void load(const S& file, const S& rel);
};
}

static bool sound_ending(const S& n) { return pbx_sound_file(n); }

/* what two spellings of a path have in common */
static S
key(const S& p)
{
   S k, n = p;
   if(!n.empty() && n.back() != '/' && n.back() != '\\' && sound_ending(n)) n.resize(n.find_last_of('.'));
   for(char c : n)
      if(c == '/' || c == '\\') { if(!k.empty() && k.back() != '/') k += '/'; }
      else if(isalnum((unsigned char)c) || (unsigned char)c >= 128) k += char(tolower((unsigned char)c));
   return k;
}

/* the last part of a key, with its / when it is a folder */
static S
last(const S& k)
{
   size_t p = k.size() > 1 ? k.find_last_of('/', k.size() - 2) : S::npos;
   return p == S::npos ? k : k.substr(p + 1);
}

static std::vector<S>
fields(const S& l)
{
   std::vector<S> f(1);
   for(char c : l) if(c == '\t') f.push_back(""); else if(c != '\r' && c != '\n') f.back() += c;
   for(S& x : f) x = trim(x);
   f.resize(4);
   return f;
}

void
Library::load(const S& file, const S& rel)
{
   FILE *f = fopen(file.c_str(), "rb");
   if(!f) return;
   char b[2048];
   while(fgets(b, sizeof b, f))
   {
      if(b[0] == '#' || !strchr(b, '\t')) continue;
      std::vector<S> v = fields(b);
      notes[key(rel + v[0])] = { v[1], v[2], v[3] };
   }
   fclose(f);
}

void
Library::folder(const S& dir, const S& rel, int depth)
{
   if(depth > 8) return;
   std::error_code ec;
   fs::directory_iterator it(fs::path(dir), ec), end;
   if(ec) return;
   S list;
   for(; !ec && it != end; it.increment(ec))
   {
      S n;
      try { n = it->path().filename().string(); } catch(...) { continue; }   /* a name this code page can't write */
      if(n.empty() || n[0] == '.') continue;
      std::error_code e2;
      if(sound_ending(n)) { Sound s; s.rel = rel + n; all.push_back(s); }    /* by the name first: asking what it is takes longer */
      else if(lower(n) == "sounds.txt") list = dir + n;
      else if(it->is_directory(e2) && !it->is_symlink(e2)) folder(dir + n + SEP, rel + n + "/", depth + 1);
   }
   if(!list.empty()) load(list, rel);         /* after the folders below: the list nearest to the top wins, where the sysop's changes go */
}

bool
Library::scan()
{
   std::error_code ec;
   if(!fs::is_directory(fs::path(root), ec)) return false;
   folder(root, "", 0);
   for(auto& n : notes)
   {
      S b = last(n.first);
      if(b.size() < 8) continue;              /* "1.wav" says nothing */
      auto at = byName.emplace(b, n.first);
      if(!at.second) at.first->second.clear();
   }
   std::sort(all.begin(), all.end(), [](const Sound& a, const Sound& b) { return lower(a.rel) < lower(b.rel); });
   for(Sound& s : all) if(const Note *n = entry(key(s.rel))) s.desc = n->desc;
   return true;
}

const Note *
Library::entry(const S& k) const
{
   auto i = notes.find(k);
   if(i != notes.end()) return &i->second;
   auto b = byName.find(last(k));
   return b == byName.end() || b->second.empty() ? nullptr : &notes.at(b->second);
}

Note
Library::note(const S& rel) const
{
   Note n;
   auto take = [&](const S& k) {
      const Note *i = entry(k);
      if(!i) return;
      if(n.source.empty()) n.source = i->source;
      if(n.license.empty()) n.license = i->license; };
   S k = key(rel);
   if(const Note *own = entry(k)) n.desc = own->desc;
   take(k);
   while(!k.empty()) { if(k.back() == '/') k.pop_back(); k.resize(k.find_last_of('/') == S::npos ? 0 : k.find_last_of('/') + 1); take(k); }
   take("/");
   return n;
}

/* a name made readable: "door_open-2.wav" -> "door open 2" */
static S
plain_name(S n)
{
   if(sound_ending(n)) n.resize(n.find_last_of('.'));
   for(char& c : n) if(c == '_') c = ' ';
   return trim(n);
}

void
Library::look(Sound& s) const
{
   if(s.looked) return;
   s.looked = true;
   S p = path(s);
   std::error_code ec;
   auto n = fs::file_size(fs::path(p), ec);
   s.size = ec ? 0 : (long long)n;
   if(lower(s.rel).find(".mp3") == S::npos) pbx_sound_info(p, s.info);
   if(s.desc.empty()) s.desc = s.info.comment.empty() ? plain_name(s.name()) : s.info.comment;
}

int
Library::find(const S& rel) const
{
   for(size_t i = 0; i < all.size(); i++) if(all[i].rel == rel) return int(i);
   return -1;
}

/* the sysop's change, in SOUNDS.TXT at the top */
bool
Library::edit(const Sound& s, const Note& n)
{
   S file = root + "SOUNDS.TXT", tmp = root + "SOUNDS.NEW";
#ifndef _WIN32
   char h[1024];
   snprintf(h, sizeof h, "%s", file.c_str());
   pbx_resolve_case(h, sizeof h);
   file = h;
#endif
   S k = key(s.rel), line = s.rel + "\t" + n.desc + "\t" + n.source + "\t" + n.license + "\r\n";
   FILE *to = fopen(tmp.c_str(), "wb");
   if(!to) return false;
   bool done = false, ok = true;
   if(FILE *f = fopen(file.c_str(), "rb"))
   {
      char b[2048];
      while(fgets(b, sizeof b, f))
      {
         if(b[0] != '#' && strchr(b, '\t') && key(fields(b)[0]) == k) { if(!done) ok = fputs(line.c_str(), to) >= 0 && ok; done = true; }
         else ok = fputs(b, to) >= 0 && ok;
      }
      fclose(f);
   }
   if(!done) ok = fputs(line.c_str(), to) >= 0 && ok;
   ok = fclose(to) == 0 && ok;
   std::error_code ec;
   if(ok) fs::rename(fs::path(tmp), fs::path(file), ec);                     /* over the old one */
   if(!ok || ec) { fs::remove(fs::path(tmp), ec); return false; }
   notes[k] = n;
   return true;
}

/* --------------------------------------------------- the caller's tags */
struct Tag { S root, rel; bool operator==(const Tag& t) const { return root == t.root && rel == t.rel; } };

static S
tag_file()
{
   S dir, n;
   if(const char *dd = pbx_data_dir()) dir = dd; else dir = host(syspath);
   for(const char *p = user.name; *p; p++) n += isalnum((unsigned char)*p) ? char(toupper((unsigned char)*p)) : '_';
   return dir + "SOUNDTAG" + SEP + n + ".LST";
}

static std::vector<Tag>
load_tags()
{
   std::vector<Tag> t;
   FILE *f = fopen(tag_file().c_str(), "rb");
   if(!f) return t;
   char b[2048];
   bool mine = fgets(b, sizeof b, f) && !stricmp(trim(b).c_str(), user.name);
   while(mine && fgets(b, sizeof b, f))
   {
      std::vector<S> v = fields(b);
      struct stat st;
      S p = v[1];
      for(char& c : p) if(c == '/') c = SEP;
      if(!v[1].empty() && !stat((v[0] + p).c_str(), &st)) t.push_back({ v[0], v[1] });      /* the file is still there */
   }
   fclose(f);
   return t;
}

static void
save_tags(const std::vector<Tag>& t)
{
   S p = tag_file();
   std::error_code ec;
   if(t.empty()) { fs::remove(fs::path(p), ec); return; }
   fs::create_directories(fs::path(p).parent_path(), ec);
   FILE *f = fopen(p.c_str(), "wb");
   if(!f) { LOG("Sound library: can't write %.150s", p.c_str()); return; }
   fprintf(f, "%s\r\n", user.name);
   for(const Tag& x : t) fprintf(f, "%s\t%s\r\n", x.root.c_str(), x.rel.c_str());
   fclose(f);
}

/* one ZIP of them in this node's folder, with a list of what they are and whose.  "" = it couldn't be made */
static S
pack(const std::vector<Tag>& tags, const Library *have)
{
   S zip = host(S(mypath) + ZIPNAME);
   unlink(zip.c_str());
   mz_zip_archive za;
   memset(&za, 0, sizeof za);
   if(!mz_zip_writer_init_file(&za, zip.c_str(), 0)) { LOG("Sound library: can't make %.150s", zip.c_str()); return ""; }
   std::map<S, Library> libs;                 /* for the descriptions; the whole library is in memory already in the door */
   S about = "Sounds from " + S(cfg.bbsname) + "\r\n\r\n";
   bool ok = true;
   for(size_t i = 0; i < tags.size() && ok; i++)
   {
      io << '\r';
      pbx_say((char *)S_SL_PACKING, { std::to_string(i + 1), std::to_string(tags.size()) });
      io.flush();
      const Library *lib = have && have->root == tags[i].root ? have : nullptr;
      if(!lib)
      {
         Library& l = libs[tags[i].root];
         if(l.root.empty()) { l.root = tags[i].root; l.scan(); }
         lib = &l;
      }
      Sound s;
      s.rel = tags[i].rel;
      Note n = lib->note(s.rel);
      s.desc = n.desc;
      lib->look(s);
      about += s.rel + "\r\n   " + s.desc + "\r\n";
      if(!n.source.empty()) about += "   From: " + n.source + "\r\n";
      if(!n.license.empty()) about += "   License: " + n.license + "\r\n";
      about += "\r\n";
      bool raw = lower(s.rel).find(".wav") != S::npos;      /* the others are packed already */
      ok = mz_zip_writer_add_file(&za, s.rel.c_str(), lib->path(s).c_str(), nullptr, 0, raw ? 1 : 0) != 0;
      if(!ok) LOG("Sound library: can't pack %.150s: %s", s.rel.c_str(), mz_zip_get_error_string(mz_zip_get_last_error(&za)));
   }
   ok = ok && mz_zip_writer_add_mem(&za, "ABOUT.TXT", about.data(), about.size(), 6);
   ok = mz_zip_writer_finalize_archive(&za) && ok;
   mz_zip_writer_end(&za);
   if(!ok) { unlink(zip.c_str()); return ""; }
   return zip;
}

/* what is being sent: a download can end the call itself (G: log off afterwards), then cleanup takes the tags off */
static std::vector<Tag> sending;

/* the tagged sounds: one as it is, more in a ZIP.  true = the caller has them, and the tags are gone */
static bool
send_tags(std::vector<Tag>& tags, const Library *have)
{
   if(tags.empty()) return false;
   bool ok;
   pbx_mc_cls();
   sending = tags;
   if(tags.size() == 1)
   {
      S p = tags[0].rel;
      for(char& c : p) if(c == '/') c = SEP;
      ok = pbx_send_file(tags[0].root + p);
   }
   else
   {
      S zip = pack(tags, have);
      if(zip.empty()) { sending.clear(); io << S_SL_CANT_PACK; return false; }
      ok = pbx_send_file(zip);
      unlink(zip.c_str());
   }
   sending.clear();
   if(ok) { LOG(1, "Sound library: %d sounds downloaded", int(tags.size())); tags.clear(); save_tags(tags); }
   return ok;
}

/* --------------------------------------------------- the caller's terminal */
static const char *const ST = "\x1b\\";
static const char *const STORED = "pbxsound.wav";           /* always the same name: the terminal keeps one file, not hundreds */

static void
raw(const S& s)
{
   io.flush();
   if(pbx_session_console) { pbx_session_console->outRaw(s); pbx_session_console->flush(); }
}

/* does it play sound files?  Asked once in a call.  1 yes, 0 no.  Each question ends with one that every terminal answers
   (where is the cursor), so nobody waits for an answer that won't come */
static int
terminal_plays()
{
   static int known = -1;
   if(known >= 0) return known;
   known = 0;
   if(!ansi_mode || pbx_petscii || !pbx_session_console) return known;
   auto ask = [](const S& q)
   {
      raw(q + "\x1b[6n");
      S a;
      for(dword t = clockticks(); clockdiff(t) < 36 && io.baud;)            /* two seconds */
      {
         char k = io.readkey();
         if(!k) { msleep(5); continue; }
         a += k;
         size_t e = a.find_last_of('[');
         if(k == 'R' && e != S::npos && a.find_first_not_of("0123456789;R", e + 1) == S::npos) break;
      }
      return a;
   };
   bool audio = pbx_term_cterm == 1;
   if(!audio) audio = ask("\x1b[c").find("\x1b[=73;99;121;84;101;114;109") != S::npos;      /* IcyTerm has the same commands */
   if(audio)
   {
      S a = ask(S("\x1b_SyncTERM:Q;libsndfile") + ST);
      known = a.find("\x1b[=7;100;0n") == S::npos;          /* no: a SyncTERM without its sound library.  No answer: an older one, it may */
   }
   LOG(2, "Sound library: this terminal %s", known ? "plays sounds" : "can't play sounds");
   return known;
}

/* ------------------------------------------------------------ the screen */
namespace {
struct Row { bool dir = false; S dirName; int count = 0; int sound = -1; };     /* dirName: with / at the end */
struct View { S dir, title; std::vector<Row> rows; int sel = 0, top = 0; };
class Door
{
public:
   Door(Library& l, const S& t, int s) : lib(l), seconds(s)
   {
      sysop = user.level >= 255 || !stricmp(user.name, cfg.sysopname);
      cols = pbx_mc_cols(); rowsScr = pbx_mc_rows();
      tags = load_tags();
      views.push_back(open("", t));
   }
   void run();
private:
   Library& lib;
   int seconds, cols, rowsScr;
   bool sysop, tmpl = false;
   int x1 = 1, y1 = 3, x2 = 79, y2 = 18, dx = 1, dy = 20, dw = 79, sx = 1, sy = 23;
   int inTerminal = -1;                       /* the sound its terminal has */
   std::vector<View> views;
   std::vector<Tag> tags;
   S say;
   View& v() { return views.back(); }
   int rows() const { return std::max(1, y2 - y1 + 1); }
   int width() const { return std::max(20, x2 - x1 + 1); }
   bool tagged(int i) const { return std::find(tags.begin(), tags.end(), Tag{ lib.root, lib.all[size_t(i)].rel }) != tags.end(); }
   View open(const S& dir, const S& title);
   View list(const S& title, const std::vector<int>& which);
   S folder_name(const S& dir) const;
   void row(int r);
   void detail();
   void status(const S& s = "");
   void all() { for(int r = 0; r < rows(); r++) row(r); detail(); status(say); }
   void full();
   void place();
   void play(int i);
   void stop() { if(inTerminal >= 0) raw(S("\x1b_SyncTERM:A;Flush;C=2") + ST); }
   bool tag(int i, bool on);
   void download_one(int i);
   void batch();
   void search();
   void edit(int i);
   void plain();
};
}

S
Door::folder_name(const S& dir) const
{
   const Note *n = lib.entry(key(dir));
   if(n && !n->desc.empty()) return n->desc;
   S s = dir.substr(0, dir.size() - 1);
   return plain_name(s.substr(s.find_last_of('/') == S::npos ? 0 : s.find_last_of('/') + 1));
}

/* a folder: the folders and sounds in it, or everything below it when that is a list one can still look through */
View
Door::open(const S& dir, const S& title)
{
   View w;
   w.dir = dir; w.title = title;
   std::vector<int> in;
   for(size_t i = 0; i < lib.all.size(); i++) if(lib.all[i].rel.compare(0, dir.size(), dir) == 0) in.push_back(int(i));
   bool flat = !dir.empty() && in.size() <= FLAT;
   std::map<S, int> sub;
   for(int i : in)
   {
      const S& r = lib.all[size_t(i)].rel;
      size_t p = r.find('/', dir.size());
      if(flat || p == S::npos) { Row x; x.sound = i; w.rows.push_back(x); }
      else sub[r.substr(0, p + 1)]++;
   }
   std::vector<Row> f;
   for(auto& s : sub) { Row x; x.dir = true; x.dirName = s.first; x.count = s.second; f.push_back(x); }
   std::stable_sort(f.begin(), f.end(), [&](const Row& a, const Row& b) { return lower(folder_name(a.dirName)) < lower(folder_name(b.dirName)); });
   w.rows.insert(w.rows.begin(), f.begin(), f.end());
   return w;
}

View
Door::list(const S& title, const std::vector<int>& which)
{
   View w;
   w.title = title;
   for(int i : which) { Row x; x.sound = i; w.rows.push_back(x); }
   return w;
}

static S
size_text(long long n)
{
   char b[24];
   if(n >= 10LL << 20) snprintf(b, sizeof b, "%lldM", n >> 20);
   else if(n >= 1LL << 20) snprintf(b, sizeof b, "%.1fM", double(n) / (1 << 20));
   else snprintf(b, sizeof b, "%lldK", (n + 1023) / 1024);
   return b;
}
static S
length_text(double s)
{
   if(s <= 0) return "";
   char b[24];
   if(s < 10) snprintf(b, sizeof b, "%.1f s", s);
   else snprintf(b, sizeof b, "%d:%02d", int(s + .5) / 60, int(s + .5) % 60);
   return b;
}

void
Door::row(int r)
{
   int i = v().top + r, w = width();
   pbx_mc_goto(x1, y1 + r);
   if(i >= int(v().rows.size())) { io.fullcolor(7); pbx_mc_raw(S(size_t(w), ' ')); return; }
   const Row& x = v().rows[size_t(i)];
   bool on = i == v().sel;
   if(x.dir)
      pbx_say((char *)(on ? S_SL_FOLDER_BAR : S_SL_FOLDER), { pad(" " + folder_name(x.dirName), w - 14), left(std::to_string(x.count), 6), pad(x.count == 1 ? " sound" : " sounds", 8) });
   else
   {
      Sound& s = lib.all[size_t(x.sound)];
      lib.look(s);
      S mark = tagged(x.sound) ? S(1, '\xFB') : S(" ");
      if(w < 60)                              /* narrow: what it is; the file's name is below the list */
         pbx_say((char *)(on ? S_SL_ROW_BAR : S_SL_ROW), { mark, "", left(size_text(s.size), 5), pad(" " + s.desc, w - 6) });
      else
      {
         int nw = std::min(40, w * 36 / 100);
         pbx_say((char *)(on ? S_SL_ROW_BAR : S_SL_ROW), { mark, pad(s.name(), nw), left(size_text(s.size), 6), pad("  " + s.desc, w - nw - 7) });
      }
   }
}

/* under the list: the whole name, what it is, where it comes from */
void
Door::detail()
{
   S a, b, b2, c;
   if(!v().rows.empty())
   {
      const Row& x = v().rows[size_t(v().sel)];
      if(x.dir)
      {
         Note n = lib.note(x.dirName);
         a = folder_name(x.dirName); b = n.source; c = n.license;
         if(!c.empty()) c = S("License: ") + c;
      }
      else
      {
         Sound& s = lib.all[size_t(x.sound)];
         lib.look(s);
         Note n = lib.note(s.rel);
         a = s.name(); b = s.desc;
         if(int(b.size()) > dw)               /* in two lines */
         {
            size_t p = b.find_last_of(' ', size_t(dw));
            if(p == S::npos || p < size_t(dw) / 2) p = size_t(dw);
            b2 = trim(b.substr(p));
            b.resize(p);
         }
         S len = length_text(s.info.seconds);
         auto add = [&](const S& t) { if(!t.empty()) c += (c.empty() ? "" : "  ") + t; };
         add(len); if(!n.source.empty()) add("From: " + n.source); if(!n.license.empty()) add("(" + n.license + ")");
      }
   }
   pbx_mc_goto(dx, dy);     pbx_say((char *)S_SL_DETAIL1, { pad(a, dw) });
   pbx_mc_goto(dx, dy + 1); pbx_say((char *)S_SL_DETAIL2, { pad(b, dw) });
   pbx_mc_goto(dx, dy + 2); pbx_say((char *)S_SL_DETAIL2, { pad(b2, dw) });
   pbx_mc_goto(dx, dy + 3); pbx_say((char *)S_SL_DETAIL3, { pad(c, dw) });
}

void
Door::status(const S& s)
{
   say = s;
   int n = int(v().rows.size());
   S t = s;
   if(t.empty()) t = std::to_string(n ? v().sel + 1 : 0) + " of " + std::to_string(n) + (tags.empty() ? S() : "   " + std::to_string(tags.size()) + " tagged");
   pbx_mc_goto(sx, sy);
   pbx_say((char *)S_SL_STATUS, { pad(t, dw) });
   pbx_mc_goto(cols, rowsScr);
   io.flush();
}

void
Door::place()
{
   View& w = v();
   int n = int(w.rows.size());
   w.sel = std::max(0, std::min(w.sel, n - 1));
   if(w.sel < w.top) w.top = w.sel;
   if(w.sel >= w.top + rows()) w.top = w.sel - rows() + 1;
   w.top = std::max(0, w.top);
}

void
Door::full()
{
   S title = v().title;
   x1 = 1; y1 = 3; x2 = cols - 1; y2 = rowsScr - 7; dx = 1; dy = rowsScr - 5; dw = cols - 1; sx = 1; sy = rowsScr - 1;
   tmpl = pbx_mc_screen("SOUNDLIB") && pbx_screen_info[1].set && pbx_screen_info[2].set;
   if(!tmpl)
   {
      pbx_mc_cls();
      pbx_mc_goto(1, 1);
      pbx_mc_info({ title, S(size_t(cols - 1), '\xC4') });
      pbx_fit_line(S_SL_HEAD);
      pbx_mc_goto(1, rowsScr - 6);
      pbx_say((char *)S_SL_RULE, { S(size_t(cols - 1), '\xC4') });
      pbx_mc_goto(1, rowsScr);
      pbx_fit_line(cols < 80 ? S_SL_FOOT40 : S_SL_FOOT);
   }
   else
   {
      PbxScreenInfo p[10];
      for(int i = 0; i < 10; i++) p[i] = pbx_screen_info[i];
      x1 = p[1].x; y1 = p[1].y; x2 = p[2].x; y2 = p[2].y;
      if(p[5].set) { dx = p[5].x; dy = p[5].y; dw = (p[6].set ? p[6].x : cols - 1) - dx + 1; }
      if(p[7].set) { sx = p[7].x; sy = p[7].y; }
      if(p[3].set && p[4].set)
      {
         int w = std::max(0, p[4].x - p[3].x + 1);
         S s = title.substr(0, size_t(w));
         pbx_mc_goto(p[3].x + (w - int(s.size())) / 2, p[3].y);
         io.fullcolor(byte(p[3].attr));
         pbx_mc_raw(s);
      }
   }
   place();
   all();
}

void
Door::play(int i)
{
   Sound& s = lib.all[size_t(i)];
   if(!terminal_plays()) { status(text(S_SL_NO_SOUND)); return; }
   if(!pbx_sound_plays(s.rel)) { status(text(S_SL_CANT_PLAY)); return; }
   static S how;                                            /* what was said of the one in the terminal */
   stop();
   if(inTerminal != i)
   {
      status(text(S_SL_SENDING));
      S wav;
      double secs = 0;
      bool whole = true;
      if(!pbx_sound_preview(lib.path(s), seconds, wav, secs, whole)) { LOG(1, "Sound library: can't read %.150s", s.rel.c_str()); status(text(S_SL_CANT_PLAY)); return; }
      raw(S("\x1b_SyncTERM:C;S;") + STORED + ";" + pbx_base64(wav) + ST);
      inTerminal = i;
      how = whole ? length_text(secs) : text(S_SL_FIRST, { std::to_string(seconds) });
      LOG(2, "Sound library: %.150s", s.rel.c_str());
   }
   /* queueing takes the sound out of its slot: loaded again each time */
   raw(S("\x1b_SyncTERM:A;Load;S=250;") + STORED + ST + "\x1b_SyncTERM:A;Volume;C=2;V=70" + ST + "\x1b_SyncTERM:A;Queue;C=2;S=250" + ST);
   status(text(S_SL_PLAYING, { how }));
}

bool
Door::tag(int i, bool on)
{
   Tag t{ lib.root, lib.all[size_t(i)].rel };
   auto p = std::find(tags.begin(), tags.end(), t);
   if(!on) { if(p != tags.end()) tags.erase(p); return true; }
   if(p != tags.end()) return true;
   long long sum = 0;
   for(const Tag& x : tags)
   {
      std::error_code ec;
      S r = x.rel;
      for(char& c : r) if(c == '/') c = SEP;
      auto n = fs::file_size(fs::path(x.root + r), ec);
      if(!ec) sum += (long long)n;
   }
   lib.look(lib.all[size_t(i)]);
   if(tags.size() >= MAX_TAGS || sum + lib.all[size_t(i)].size > MAX_BATCH) { status(text(S_SL_TAGS_FULL)); return false; }
   tags.push_back(t);
   return true;
}

void
Door::download_one(int i)
{
   stop();
   sending = { { lib.root, lib.all[size_t(i)].rel } };
   bool sent = pbx_send_file(lib.path(lib.all[size_t(i)]));
   sending.clear();
   if(sent) { tag(i, false); save_tags(tags); }
}

void
Door::batch()
{
   stop();
   send_tags(tags, &lib);
}

void
Door::search()
{
   pbx_mc_goto(sx, sy);
   io.fullcolor(7);
   pbx_mc_raw(pad("", dw));
   pbx_mc_goto(sx, sy);
   S q = trim(pbx_mc_ask(S_SL_ASK_FIND, 30, ""));
   if(q.empty()) { full(); return; }
   std::vector<S> words;
   for(S rest = lower(q); !rest.empty();)
   {
      size_t p = rest.find(' ');
      if(p) words.push_back(rest.substr(0, p));
      rest = p == S::npos ? "" : rest.substr(p + 1);
   }
   std::vector<int> hit;
   for(size_t i = 0; i < lib.all.size(); i++)
   {
      S t = lower(lib.all[i].rel + " " + lib.all[i].desc);
      bool ok = true;
      for(const S& w : words) ok = ok && t.find(w) != S::npos;
      if(ok) hit.push_back(int(i));
   }
   if(hit.empty()) { full(); status(text(S_SL_NOT_FOUND, { q })); return; }
   View w = list(text(S_SL_FOUND, { q }), hit);
   views.push_back(w);
   say.clear();
   full();
}

void
Door::edit(int i)
{
   Sound& s = lib.all[size_t(i)];
   lib.look(s);
   const Note *own = lib.entry(key(s.rel));
   Note n = own ? *own : Note();
   pbx_mc_cls();
   pbx_say((char *)S_SL_EDIT_HEAD, { s.name() });
   n.desc = trim(pbx_mc_ask(S_SL_ASK_DESC, 70, s.desc.c_str()));
   n.source = trim(pbx_mc_ask(S_SL_ASK_SOURCE, 70, n.source.c_str()));
   n.license = trim(pbx_mc_ask(S_SL_ASK_LICENSE, 30, n.license.c_str()));
   if(!lib.edit(s, n)) { LOG("Sound library: can't write SOUNDS.TXT in %.150s", lib.root.c_str()); io << S_SL_CANT_SAVE; }
   else { s.desc = n.desc; s.looked = false; }
   full();
}

/* callers without ANSI: numbers */
void
Door::plain()
{
   for(;;)
   {
      pbx_mc_info({ v().title, "" });
      io << "\r\n" << S_SL_HEAD;
      linecounter(4);
      for(size_t i = 0; i < v().rows.size(); i++)
      {
         const Row& x = v().rows[i];
         S a, b;
         if(x.dir) { a = folder_name(x.dirName); b = std::to_string(x.count); }
         else { Sound& s = lib.all[size_t(x.sound)]; lib.look(s); a = S(tagged(x.sound) ? "* " : "") + s.name(); b = s.desc; }
         pbx_mc_info({ std::to_string(i + 1), a, b });
         io << S_SL_PLAIN_ROW;
         if(linecounter()) break;
      }
      S a = lower(trim(pbx_mc_ask(S_SL_PLAIN_ASK, 6, "")));
      bool t = !a.empty() && a[0] == 't';
      int n = atoi(a.c_str() + (t ? 1 : 0));
      if(a == "b") { if(tags.empty()) io << S_NO_FILES_TAGGED; else batch(); continue; }
      if(n < 1 || n > int(v().rows.size()))
      {
         if(!a.empty()) continue;
         if(views.size() == 1) return;
         views.pop_back();
         continue;
      }
      Row x = v().rows[size_t(n - 1)];
      if(x.dir) views.push_back(open(x.dirName, folder_name(x.dirName)));
      else if(t) { tag(x.sound, !tagged(x.sound)); save_tags(tags); }
      else download_one(x.sound);
   }
}

void
Door::run()
{
   if(!ansi_mode && !avatar) { plain(); return; }
   terminal_plays();
   full();
   for(;;)
   {
      int k = pbx_mc_key();
      if(k < 0) return;
      View& w = v();
      int n = int(w.rows.size()), osel = w.sel, otop = w.top, cur = n ? w.rows[size_t(w.sel)].sound : -1;
      int up = k < 256 ? toupper(k) : k;
      if(k == MK_UP) w.sel--;
      else if(k == MK_DOWN) w.sel++;
      else if(k == MK_PGUP || k == MK_LEFT) { w.sel -= rows(); w.top -= rows(); }
      else if(k == MK_PGDN || k == MK_RIGHT) { if(w.top + rows() < n) w.top += rows(); w.sel += rows(); }
      else if(k == MK_HOME) w.sel = 0;
      else if(k == MK_END) w.sel = n - 1;
      else if(k == 13 || up == 'P')
      {
         if(!n) continue;
         if(cur >= 0) { play(cur); continue; }
         S d = w.rows[size_t(w.sel)].dirName;
         if(k == 13) { View next = open(d, folder_name(d)); views.push_back(next); say.clear(); full(); }
         continue;
      }
      else if(k == MK_ESC || up == 'Q' || up == 'X')
      {
         if(views.size() == 1) break;
         views.pop_back();
         say.clear();
         full();
         continue;
      }
      else if(k == ' ' && cur >= 0)
      {
         bool ok = tag(cur, !tagged(cur));
         save_tags(tags);
         if(ok) { say.clear(); if(w.sel + 1 < n) w.sel++; if(w.sel == osel) row(osel - w.top); }
         else continue;
      }
      else if(up == 'A')                      /* all of this list, or none when they all are */
      {
         bool every = true, any = false, ok = true;
         for(const Row& x : w.rows) if(x.sound >= 0) { any = true; every = every && tagged(x.sound); }
         if(!any) continue;
         for(const Row& x : w.rows) if(x.sound >= 0 && ok) ok = tag(x.sound, !every);
         save_tags(tags);
         if(ok) say.clear();
         all();
         continue;
      }
      else if(up == 'S') { stop(); status(); continue; }
      else if(up == 'D' && cur >= 0) { download_one(cur); full(); continue; }
      else if(up == 'B')
      {
         if(tags.empty()) { status(text(S_SL_NONE_TAGGED)); continue; }
         batch();
         say.clear();
         full();
         continue;
      }
      else if(up == 'T')                      /* the tagged ones as a list */
      {
         std::vector<int> t;
         for(const Tag& x : tags) if(x.root == lib.root) { int i = lib.find(x.rel); if(i >= 0) t.push_back(i); }
         if(t.empty()) { status(text(S_SL_NONE_TAGGED)); continue; }
         View next = list(text(S_SL_TAGGED, {}), t);
         views.push_back(next);
         say.clear();
         full();
         continue;
      }
      else if(up == 'C') { if(tags.empty()) continue; tags.clear(); save_tags(tags); say.clear(); all(); continue; }
      else if(up == 'F' || k == '/') { search(); continue; }
      else if(up == 'E' && sysop && cur >= 0) { edit(cur); continue; }
      else if(k == '?' || up == 'H' || k == 26)
      {
         if(!pbx_mc_screen("SOUNDHLP")) { pbx_mc_cls(); io << S_SL_HELP; if(sysop) io << S_SL_HELP_SYSOP; }
         io.flush();
         pbx_mc_key();
         full();
         continue;
      }
      else continue;
      place();
      if(w.sel != osel || w.top != otop) say.clear();
      if(w.top != otop) all();
      else { if(w.sel != osel) { row(osel - w.top); row(w.sel - w.top); } detail(); status(say); }
   }
   stop();
   io.fullcolor(7);
   pbx_mc_cls();
}

void
pbx_sounds(char *data)
{
   S d = data ? data : "", f[3];
   for(int i = 0; i < 3; i++)
   {
      size_t p = d.find(';');
      f[i] = trim(d.substr(0, p));
      if(p == S::npos) break;
      d = d.substr(p + 1);
   }
   if(f[0].empty()) { LOG(1, "Menu function 104: no folder in the menu item"); io << S_FB_NO_FOLDER; return; }
   Library lib;
   char h[1024];
   pbx_host_path(f[0].c_str(), h, sizeof h);
#ifndef _WIN32
   pbx_resolve_case(h, sizeof h);
#endif
   lib.root = h;
   while(lib.root.size() > 1 && (lib.root.back() == '\\' || lib.root.back() == '/')) lib.root.pop_back();
   lib.root += SEP;
   if(!lib.scan()) { LOG(1, "Folder not found: %.150s", lib.root.c_str()); io << S_FB_NO_FOLDER; return; }
   int secs = atoi(f[2].c_str());
   if(secs < 1 || secs > 60) secs = 20;
   word saved = user.uFlags;
   if(ansi_mode || avatar) user.uFlags &= ~UFLAG_PAUSE;
   Door(lib, f[1].empty() ? text(S_SL_TITLE, {}) : f[1], secs).run();
   user.uFlags = word((user.uFlags & ~UFLAG_PAUSE) | (saved & UFLAG_PAUSE));
}

void
pbx_tags_at_logoff()
{
   std::vector<Tag> t = load_tags();
   int files = taglist.count();
   if(t.empty() && !files) return;
   io << "\n\f";
   if(files) pbx_say((char *)S_LT_FILES, { std::to_string(files) });
   if(!t.empty()) pbx_say((char *)S_LT_SOUNDS, { std::to_string(t.size()) });
   io << S_LT_ASK;
   char k = wait_language_hotkeys(K_LT_ASK);
   if(k == 0)
   {
      if(files) download((char *)"");
      if(!t.empty()) send_tags(t, nullptr);
   }
   else if(k == 1)
   {
      taglist.kill();
      t.clear();
      save_tags(t);
      io << S_LT_CLEARED;
   }
}

void
pbx_sounds_cleanup()
{
   if(!sending.empty() && pbx_sent_last())
   {
      std::vector<Tag> t = load_tags();
      t.erase(std::remove_if(t.begin(), t.end(), [](const Tag& x) { return std::find(sending.begin(), sending.end(), x) != sending.end(); }), t.end());
      save_tags(t);
   }
   unlink(host(S(mypath) + ZIPNAME).c_str());
}
