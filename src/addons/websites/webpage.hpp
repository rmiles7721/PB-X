/*
 * webpage.hpp - saved web sites for the WEBSITES add-on: finding the files of a
 * mirrored site (never outside its folder), and turning HTML into lines of text
 * with links.  Nothing here talks to the caller.
 * Copyright (C) 2026-2027 PB-X contributors.  GPL 3.
 */
#pragma once
#include <map>
#include <string>
#include <vector>

/* ---- a saved site's files.  Names are UTF-8, with '/' between folders and seen
   from the site's folder; "" is that folder itself */
struct WebEntry { std::string name; bool dir; };

struct WebSite
{
   std::string root;                                       /* as the sysop wrote it, without a slash at the end */

   enum { NONE, FILE_, DIR_ };
   int  kind(std::string& rel) const;                      /* NONE also for links and junctions.  Linux: rel gets the real case */
   std::vector<WebEntry> list(const std::string& rel, size_t most = 5000) const;
   bool read(const std::string& rel, std::string& data, size_t most, bool& cut) const;
   std::string start() const;                              /* the first page, or a folder to list */

   struct Target { bool found = false; std::string file, anchor; };
   Target find(const std::string& from, const std::string& base, const std::string& href) const;     /* href as written in page `from`; base: its <base href> */
   static bool clean(const std::string& path, std::string& rel);   /* . and .. worked out; false: a name that can't be */
   static bool isPage(const std::string& name);            /* by its extension: no picture, program, archive ... */
   static bool isHidden(const std::string& name);          /* what HTTrack and the like leave beside the pages */
private:
   bool pageAt(std::string rel, Target& t) const;
   bool lookup(const std::string& path, const std::string& query, Target& t) const;
   std::string index(const std::string& dir) const;
};
std::vector<WebEntry> web_folders(const std::string& folder);      /* the sites: folders, a link to a folder too */

/* ---- a page */
enum WebStyle { WS_TEXT, WS_LINK, WS_HEAD, WS_NUMBER, WS_DIM, WS_COUNT };
struct WebWord  { std::string text; int style, link; bool space; };                     /* CP437; link: 1.., 0 = none */
struct WebBlock { enum Kind { WORDS, PRE, RULE } kind; int indent; bool gap; std::string mark; std::vector<WebWord> words; };
struct WebLink  { std::string file, anchor; };
struct WebSeg   { int col, len, style, link; };
struct WebLine  { std::string text; std::vector<WebSeg> segs; };

struct WebPage
{
   std::string title;                                      /* CP437 */
   std::vector<WebBlock> blocks;
   std::vector<WebLink> links;                             /* link n is links[n - 1] */
   std::map<std::string, size_t> anchors;                  /* name -> block */
   std::string refresh;                                    /* <meta http-equiv=refresh>: where to, when at once */

   std::vector<WebLine> lines;                             /* made by layout() */
   std::vector<size_t> blockLine;
   void html(const WebSite& s, const std::string& file, const std::string& utf8);
   void plain(const std::string& utf8);
   void folder(const WebSite& s, const std::string& rel);
   void layout(int width, bool numbers);
   int  lineOf(const std::string& anchor) const;           /* -1: not there */
};

bool web_load(const WebSite& s, const std::string& rel, WebPage& p, bool& cut);          /* false: can't be read, or isn't text */
std::string web_cp437(const std::string& utf8);            /* no control codes come out of it */
