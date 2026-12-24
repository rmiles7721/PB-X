/*
 * pbx_rssfeed.hpp - PB-X: news feeds (RSS 2.0, RSS 1.0, Atom): reading them
 * and what is kept of them.  Used by pbxrss (fetches), menu function 99 and
 * the web pages.  Text is UTF-8 here.  docs/RSS.md
 */
#pragma once
#include <string>
#include <vector>
#include "pbx_settings.hpp"

struct PbxRssItem
{
   std::string id, title, link, text;      /* text: plain, lines ended with \n */
   long long   date = 0;                   /* seconds since 1970, 0 = not given */
};

struct PbxRssFeed                          /* PBX.INI [RSS Feed <n>] */
{
   int         num = 0;
   std::string name, urls;                 /* addresses, tried in order */
   int         keep = 50, level = 0;
   bool        web = true;                 /* on the web pages too */
   int         area = 0;                   /* new items are also posted there */
   std::string strip;                      /* words cut off the titles */
};

std::vector<PbxRssFeed> pbx_rss_feeds(const PbxSettings& st);          /* those that are on */
bool pbx_rss_parse(const std::string& xml, std::vector<PbxRssItem>& items, std::string& why);
std::vector<PbxRssItem> pbx_rss_load(const PbxRssFeed& f, long long *fetched = nullptr);   /* newest first */
bool pbx_rss_save(const PbxRssFeed& f, const std::vector<PbxRssItem>& items);
std::string pbx_html_text(const std::string& html);                    /* tags out, paragraphs kept */
