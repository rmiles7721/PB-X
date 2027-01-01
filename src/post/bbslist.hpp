/* bbslist.hpp - the board's entry for the Synchronet BBS List (docs/POST.md).  GPL 3. */
#pragma once
#include <string>
#include <vector>
struct PbxSettings;

struct BbsListEntry
{
   int area = 0;                          /* the SYNCDATA echo here */
   std::string from, subject, text;
   std::vector<std::string> problems;     /* not empty: it can't be posted */
};

/* the entry with today's numbers, from PBX.INI [BBSList] */
BbsListEntry bbslist_entry(const PbxSettings& st);

/* may it go today?  One a month, not before day `day`, and never within a week of the last.
   last and today: YYYY-MM-DD, last is empty before the first.  why: what it waits for */
bool bbslist_due(const std::string& last, const std::string& today, int day, std::string& why);

/* DATA\BBSLIST.DAT, the day of the last one.  It is written BEFORE the entry is posted:
   when something goes wrong in between a month is left out, and no entry ever goes out twice */
class BbsListLog
{
   int fd = -1;
public:
   std::string last;
   bool open(const std::string& path, std::string& why);      /* false: in use, or not readable */
   bool write(const std::string& today);
   ~BbsListLog();
};
