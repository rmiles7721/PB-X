#include <string.h>
#include <string>
#include <vector>
#include <tswin.hpp>
#include "procfg.hpp"
#include "area.hpp"
#include "ftncfg.hpp"
#include "ftnarc.hpp"

void akas_load();                                             // procfg.cpp
bool akas_changed();
std::string akas_save(const int *was);

/* some lines of text; waits for a key */
static void
showText(const char *title, const std::string& text)
{
   std::vector<std::string> l;
   for(size_t p = 0; p < text.size(); )
   {
      size_t e = text.find('\n', p);
      if(e == std::string::npos) e = text.size();
      l.push_back(text.substr(p, e - p).substr(0, 68));
      p = e + 1;
   }
   int h = int(l.size()) + 3;
   Window w(4, (25 - h) / 2, 76, (25 - h) / 2 + h - 1, 0x3F, SHADOW | BRACKETS, CHISEL_BORDER, 0x3B, NULL, 0x31);
   w.open();
   w.title(title, 0x3E);
   w << "\n";
   for(auto& x : l) { w << " "; w << x.c_str(); w << "\n"; }
   tsw_showfooter("Press a key", BAR_NORM, BAR_HIGH);
   KB.get();
}

/* PB-X: where each address was in AKA.PRO, -1 = new.  Message areas have the
   number of their address; akas_save() gives them the new one. */
static int was[MAX_AKA];

static std::string
aka_text(const aka& a)
{
   char b[48];
   snprintf(b, sizeof b, a.point ? "%d:%d/%d.%d" : "%d:%d/%d", uint16_t(a.zone), uint16_t(a.net), uint16_t(a.node), uint16_t(a.point));
   return b;
}

/* what goes with address n: asked before it is deleted */
static bool
aka_may_go(int n)
{
   const aka& a = akas[n];
   const std::string name = aka_text(a);
   for(int i = 0; i < num_aka; i++)
      if(i != n && !memcmp(&akas[i], &a, sizeof(aka))) return true;       /* it is there twice */

   std::vector<std::string> used;
   if(was[n] >= 0)
   {
      MsgArea ma;
      for(int i = 1; i <= ma.numAreas(); i++)
         if(ma.read(i) && ma.name[0] && ma.aka == was[n] && (ma.msgKind == MSG_ECHO || ma.msgKind == MSG_PVTECHO))
            used.push_back(std::to_string(i) + "  " + ma.name);
   }

   std::string t, links;
   if(!used.empty())
   {
      t = std::to_string(used.size()) + (used.size() == 1 ? " echo area uses " : " echo areas use ") + name + ":\n\n";
      const size_t most = used.size() > 6 ? 5 : used.size();
      for(size_t i = 0; i < most; i++) t += "  " + used[i] + "\n";
      if(most < used.size()) t += "  and " + std::to_string(used.size() - most) + " more\n";
      t += "\nWithout it they have no network address: what is written there stays\n"
           "on this board until you pick another one (Message Areas, Use AKA).\n";
   }
   FtnConfig c;
   if(c.load(syspath))
   {
      FtnAddr me;
      me.zone = uint16_t(a.zone);
      bool more = false;                                                 /* another address of ours on that network */
      for(int i = 0; i < num_aka; i++)
      {
         FtnAddr x;
         x.zone = uint16_t(akas[i].zone);
         if(i != n && c.network(x) == c.network(me)) more = true;
      }
      if(!more) for(const FtnLink& l : c.links) if(c.network(l.addr) == c.network(me)) links += (links.empty() ? "" : ", ") + l.addr.str();
   }
   if(!links.empty())
   {
      if(!t.empty()) t += "\n";
      t += "Still in your links: " + links + "\nDelete them too if you left that network (FidoNet, Links).\n";
   }
   if(!t.empty()) showText(("Delete " + name).c_str(), t);
   return ask_confirm((char *)("Delete address " + name + "?").c_str()) > 0;
}

/* leaving the screen: ask, then AKA.PRO and the areas together */
static void
aka_leave()
{
   if(!akas_changed()) return;
   int a;
   while((a = ask_save()) < 0) ;
   if(a) { akas_load(); return; }

   FtnConfig c;
   const bool ftn = c.load(syspath);
   std::string err;
   for(;;)
   {
      if(!ftn) { err = akas_save(was); break; }
      /* not while the tosser works with the old numbers */
      FtnLock lock(c.workDir + "/PBXTOSS");
      if(lock.ok) { err = akas_save(was); break; }
      showText("Our addresses", "pbxtoss is working on the mail right now.\nPress a key to try again in a moment.");
      if(ask_confirm((char *)"Forget the changes instead?")) { akas_load(); return; }
   }
   if(!err.empty()) { showText("Our addresses", err); akas_load(); }
}

void
edit_akas()
{
   akas_load();
   for(int i = 0; i < MAX_AKA; i++) was[i] = i < num_aka ? i : -1;

   KEY hotkeys[]={ KEY_INS, KEY_DEL, 0 };
   Field frm[]=
      {
         { FRM_INT     , 0, 0,0, 0, 5  , 6  , 10,2 },
         { FRM_INT     , 0, 0,0, 0, 5  , 6  , 10,3 },
         { FRM_INT     , 0, 0,0, 0, 5  , 6  , 10,4 },
         { FRM_INT     , 0, 0,0, 0, 5  , 6  , 10,5 }
      };

   SelectWindow sw( num_aka,
                    0x70,
                    aka_select_func,
                    0,
                    NULL,
                    hotkeys );

   sw.open( 37,
            8,
            62,
            20,
            0x5F,
            SHADOW | BRACKETS,
            CHISEL_BORDER,
            0x5D,
            NULL,
            0x51 );

   sw.title( "AKAs", 0x5E );

   for(;;)
   {
      tsw_showfooter("\x1<Del>\x1 - Delete Aka      \x1<Ins>\x1 - Add Aka      \x1<Enter>\x1 - Edit", BAR_NORM, BAR_HIGH );

      sw.redefine(num_aka);

      int choice = sw.process();

      if(choice==SL_ESC) break;

      bool fresh = false;

      if(choice==SL_HOTKEY)
         switch(sw.hotkey)
         {
            case KEY_INS:
               {
                  if(num_aka >= MAX_AKA) { showText("Our addresses", "The list is full."); continue; }
                  fresh = true;
                  was[num_aka] = -1;
                  memset(&akas[num_aka],0,sizeof(aka));
                  choice=num_aka++;
                  sw.current=choice;
               }
               break;

            case KEY_DEL:
               {
                  if(sw.current < 0 || sw.current >= num_aka || !aka_may_go(sw.current)) continue;

                  for(int i=sw.current;i<num_aka-1;i++)
                  {
                     akas[i] = akas[i+1];
                     was[i] = was[i+1];
                  }

                  num_aka--;

                  continue;
               }
         }

      if(choice < 0 || choice >= num_aka) continue;

      const aka before = akas[choice];

      FormWindow w( 31,
                    8,
                    51,
                    15,
                    0x3F,
                    SHADOW | EXPLODE | BRACKETS,
                    CHISEL_BORDER,
                    0x3B,
                    NULL,
                    0x38 );

      w.define( frm,
                4,
                0x31,
                0x4E );

      w.open();
      w.title( "Edit AKA", 0x3F );

      w.attrib( 0x3F );

      w << "\n   Zone:\n    Net:\n   Node:\n  Point:";

      frm[0].value=&akas[choice].zone;
      frm[1].value=&akas[choice].net;
      frm[2].value=&akas[choice].node;
      frm[3].value=&akas[choice].point;

      CursorState _cursor(TRUE);

      w.process();

      if(!akas[choice].zone)                 /* no zone, no address: an empty one would stop the mailer */
      {
         if(fresh) num_aka--;
         else akas[choice] = before;
      }
   }

   aka_leave();
}

