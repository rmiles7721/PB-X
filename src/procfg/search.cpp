/*
 * search.cpp - PB-X: "Search for a setting" on pbxcfg's main menu
 *
 * The index is made the first time by walking through the menus and forms
 * themselves (tsw_walk, src/lib/tswin/widgets.cpp): nobody has to keep a list,
 * a new setting is found by itself.  Only the settings of one entry of a list
 * (one area, one link ...) are named here, because the walk doesn't open one.
 */
#include <cctype>
#include <cstring>
#include <deque>
#include <string>
#include <vector>
#include <tswin.hpp>
#include "procfg.hpp"
#include "netmail.hpp"

typedef std::string S;
void main_choice(int choice);                    /* procfg.cpp */
const char *main_label(int choice);              /* "Message Areas"; NULL past the last */

struct Hit { S label, where; std::vector<int> path; int field; };
static std::vector<Hit> g_index;
static std::vector<const Hit *> g_hits;

/* items that do something instead of opening a screen */
static bool
acts(const S& l)
{
   if(l.size() > 2 && l.compare(l.size() - 2, 2, " -") == 0) return true;      /* an empty slot */
   for(const char *w : { " now", "(not used)", "Run the", "Netmail", "Send ", "Test ", "Check " }) if(l.find(w) != S::npos) return true;
   return false;
}

static void
more(int item, const S& what, const char *const *names)
{
   for(; *names; names++) g_index.push_back({ *names, what, { item }, -1 });
}

static void
build()
{
   SaveBuffer under;
   under.copy(1, 1, tsw_hsize, tsw_vsize);
   tsw_showfooter("Looking through the menus ...", BAR_COLOR);
   if(tsw_refresh) tsw_refresh();
   void (*refresh)() = tsw_refresh;
   tsw_refresh = NULL;
   bool quiet = tsw_shutup;
   tsw_shutup = TRUE;

   struct Todo { std::vector<int> path; S where; };
   std::deque<Todo> todo;
   for(int i = 1; const char *l = main_label(i); i++)
   {
      g_index.push_back({ l, "", { i }, -1 });
      if(strstr(l, "Add-ons") || strstr(l, "About")) continue;      /* the first one asks the internet */
      todo.push_back({ { i }, l });
   }
   while(!todo.empty())
   {
      Todo t = todo.front();
      todo.pop_front();
      tsw_walk = TswWalk();
      tsw_walk.mode = 1;
      tsw_walk.path = t.path;
      tsw_walk.at = 1;
      try { main_choice(t.path[0]); } catch(const TswWalkStop&) {}
      TswWalk w = tsw_walk;
      tsw_walk = TswWalk();
      /* "Port" twice in one form: say of what */
      if(w.isForm)
      {
         std::vector<TswFound> old = w.found;
         for(size_t i = 1; i < old.size(); i++)
            for(size_t k = 0; k < old.size(); k++)
               if(k != i && old[k].label == old[i].label && !old[i - 1].label.empty() && old[i - 1].label != old[i].label)
               { w.found[i].label = old[i - 1].label + ": " + old[i].label; break; }
      }
      for(const TswFound& f : w.found)
      {
         if(f.label.empty()) continue;
         if(w.isForm) { g_index.push_back({ f.label, t.where, t.path, f.item }); continue; }
         std::vector<int> p = t.path;
         p.push_back(f.item);
         g_index.push_back({ f.label, t.where, p, -1 });
         if(p.size() < 6 && !acts(f.label)) todo.push_back({ p, t.where + " > " + f.label });
      }
   }
   static const char *const area[] = { "Name", "Path", "Message kind (Local, Netmail, Echomail, Newsgroup)", "Message type (Private / Public)", "Name options (alias, real name)",
      "Message base (JAM, Squish, Hudson)", "Read level", "Write level", "Sysop level", "Read / write / sysop flags", "Origin line", "Use AKA", "Data name (echo tag, newsgroup)",
      "QWK area name", "Reply area", "Groups", "Mandatory read", "Color codes", "Kill after days", "Max messages", "Unsubscribe from an echo", NULL };
   static const char *const farea[] = { "Area name", "File location", "Listing file", "Access level", "Access flags", "Copy local (CD-ROM)", "In TOPFILES", "Free area", "Max files a day", "Max Kb a day", "Groups", NULL };
   static const char *const limit[] = { "Time per day for a level", "Download limit in Kb for a level", "Upload / download ratio", NULL };
   static const char *const link[] = { "Link: host, port", "Link: session, packet, AreaFix, TIC passwords", "Link: Hide AKAs", "Link: our address (Aka)", "Link: packer", "Link: file box", "Link: uplink",
      "Link: netmail routes", "Link: FTP, directory", "Link: area manager's name", NULL };
   static const char *const echo[] = { "Echo: pass-through (not in the BBS)", "Echo: message area", "Echo: links", NULL };
   static const char *const ev[] = { "Event: command, time, days", NULL };
   more(3, "Message Areas > one area", area);
   more(5, "File Areas > one area", farea);
   more(7, "Time/Download Limits > one level", limit);
   more(11, "Events > one event", ev);
   for(size_t i = 0; i < g_index.size(); i++)
      if(g_index[i].label == "Links" && g_index[i].path.size() > 1)
      {
         std::vector<int> p = g_index[i].path;
         S w = g_index[i].where + " > Links";
         for(const char *const *n = link; *n; n++) g_index.push_back({ *n, w, p, -1 });
         break;
      }

   for(size_t i = 0; i < g_index.size(); i++)
      if(g_index[i].label.compare(0, 7, "Echoes:") == 0 && g_index[i].path.size() > 1)
      {
         std::vector<int> p = g_index[i].path;
         S w = g_index[i].where + " > Echoes";
         for(const char *const *n = echo; *n; n++) g_index.push_back({ *n, w, p, -1 });
         break;
      }

   if(const char *p = getenv("PBXCFG_INDEX"))                  /* the whole index, to look it over */
      if(FILE *f = fopen(p, "w")) { for(const Hit& h : g_index) fprintf(f, "%s | %s | %d\n", h.label.c_str(), h.where.c_str(), h.field); fclose(f); }
   tsw_shutup = quiet;
   tsw_refresh = refresh;
   under.paste(1, 1);
}

static S
lower(S s) { for(char& c : s) c = char(tolower((unsigned char)c)); return s; }

static void
hitLine(int i, int x, int y)
{
   const Hit& h = *g_hits[size_t(i)];
   char b[100];
   S w = h.where.empty() ? S("Main menu") : h.where;
   if(w.size() > 39) w = "..." + w.substr(w.size() - 36);
   snprintf(b, sizeof b, "%-32.32s  %-39.39s", h.label.c_str(), w.c_str());
   tsw_maputs(x + 1, y, 0x5F, b);
}

/* every word must be in the name of the setting or of its menus; names that
   have them all come first */
static void
find(const S& what)
{
   std::vector<S> words;
   S w;
   for(char c : lower(what) + " ") if(c == ' ') { if(!w.empty()) words.push_back(w); w.clear(); } else w += c;
   g_hits.clear();
   for(int pass = 0; pass < 2; pass++)
      for(const Hit& h : g_index)
      {
         S l = lower(h.label), all = l + " " + lower(h.where);
         bool inName = true, any = !words.empty(), name1 = false;
         for(const S& x : words)
         {
            if(l.find(x) == S::npos) inName = false; else name1 = true;
            if(all.find(x) == S::npos) any = false;
         }
         if(pass == 0 ? inName && any : any && name1 && !inName) g_hits.push_back(&h);
      }
}

static S
ask(const S& def)
{
   char v[41];
   snprintf(v, sizeof v, "%s", def.c_str());
   Field f[1];
   memset((void *)f, 0, sizeof f);
   f[0].type = FRM_STRING; f[0].value = v; f[0].len = 40; f[0].width = 41; f[0].x = 13; f[0].y = 2;
   KEY keys[] = { KEY_ENT, 0 };
   FormWindow w(12, 10, 69, 13, 0x3F, SHADOW | BRACKETS, CHISEL_BORDER, 0x3B, NULL, 0x31);
   w.define(f, 1, 0x3E, 0x4E, keys);
   w.open();
   w.attrib(0x3F);
   w.title("Search for a setting", 0x3E);
   w << "\n  Search :";
   tsw_showfooter("One or more words, e.g.  port  or  ssh port", BAR_COLOR);
   tsw_cursoron();
   int r = w.process();
   tsw_cursoroff();
   return r == ED_HOT ? S(v) : S();
}

void
search_settings()
{
   static S last;
   S what = ask(last);
   if(what.find_first_not_of(' ') == S::npos) return;
   last = what;
   if(g_index.empty()) build();
   find(what);
   if(g_hits.empty()) { note("Search for a setting", "Nothing found for \"" + what + "\"."); return; }
   const Hit *h = g_hits[0];
   if(g_hits.size() > 1)
   {
      SelectWindow sw(int(g_hits.size()), 0x70, hitLine, 0, NULL, NULL);
      sw.open(2, 4, 79, 21, 0x5F, SHADOW | BRACKETS, CHISEL_BORDER, 0x5D, NULL, 0x51);
      sw.title((std::to_string(g_hits.size()) + " found for \"" + what + "\"").c_str(), 0x5E);
      tsw_showfooter("\x1<Enter>\x1 Go to that menu     \x1<Esc>\x1 Back", BAR_NORM, BAR_HIGH);
      int c = sw.process();
      if(c < 0) return;
      h = g_hits[size_t(c)];
   }
   tsw_walk = TswWalk();
   tsw_walk.path = h->path;
   tsw_walk.at = 1;
   tsw_walk.field = h->field;
   tsw_walk.mode = h->path.size() > 1 || h->field >= 0 ? 2 : 0;
   main_choice(h->path[0]);
   tsw_walk = TswWalk();
}
