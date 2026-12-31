/*
 * wiki.hpp - PB-X: the wiki of the web site: its pages on disk, Markdown to
 * HTML, and the difference between two texts.  Knows nothing of callers or
 * levels: pbxweb.cpp decides who may do what.  Text is UTF-8.
 *
 * A page is one file, DATA\WIKI\<address>.WIK, which only grows:
 *
 *   @rev <number> <time> <bytes> <checksum>     then so many bytes: "title: ",
 *                                               "by: ", "name: ", "note: ",
 *                                               an empty line, the text
 *   @set <time> <what> <value>                  lock 0/1, delete 0/1, hide n,
 *                                               show n, was <old address>
 *
 * The newest text and all the headings are kept in memory, older texts are
 * read when somebody asks for them.
 */
#pragma once
#include <ctime>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

struct WikiRev
{
   int num = 0;
   time_t when = 0;
   std::string title, by, name, note;       /* by: the handle, for everybody; name: the account */
   bool hidden = false;
   long at = 0;                             /* where the text is in the file, its size */
   size_t bytes = 0;
};

struct WikiPage
{
   std::string slug, body;
   bool locked = false, deleted = false;
   std::vector<WikiRev> revs;               /* oldest first, never empty */
   std::set<std::string> links;             /* addresses of the pages it links to */
   long size = 0;                           /* the good part of the file */
   const WikiRev& last() const { return revs.back(); }
   const WikiRev *rev(int n) const { for(const WikiRev& r : revs) if(r.num == n) return &r; return nullptr; }
};

class Wiki
{
public:
   std::mutex mx;                           /* the caller holds it around everything */
   std::map<std::string, WikiPage> pages;

   void open(const std::string& hostDir, const std::function<void(const std::string&)>& log);
   WikiPage *find(const std::string& slug);              /* by its address, or one it had before */
   bool text(const WikiPage& p, int num, std::string& body) const;
   bool save(const std::string& slug, WikiRev r, const std::string& body);
   bool set(WikiPage& p, const std::string& what, const std::string& value);
   bool rename(const std::string& from, const std::string& to);
   bool erase(const std::string& slug);
   std::string html(const std::string& body, std::set<std::string> *links = nullptr);
private:
   std::string dir;
   std::map<std::string, std::string> moved;             /* old address -> page */
   std::string fileName(const std::string& slug) const;
   bool append(WikiPage& p, const std::string& s);
   bool load(const std::string& slug, const std::function<void(const std::string&)>& log);
};

std::string wiki_slug(const std::string& title);         /* "Door games" -> "door-games" */
/* good UTF-8 without control characters, at most so many bytes; many: line ends and tabs stay */
std::string wiki_clean(const std::string& s, size_t most, bool many = false);
std::string wiki_fold(const std::string& s);             /* for searching: small letters, the same length */

struct WikiDiff { char kind; std::string text; };        /* '@' where, ' ' the same, '-' gone, '+' new */
std::vector<WikiDiff> wiki_diff(const std::string& a, const std::string& b, int around = 3);
