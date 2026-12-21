/* PBXTEST.PEX - exercises PB-X's PEX host: message screens */
#define F __far
typedef struct { long num, id; char from[36], to[36], subj[66]; unsigned long attr;
                 unsigned char pd[3], pt[3], rd[3], rt[3]; long next, prev;
                 short oz,on,onn,op,dz,dn,dnn,dp,cost,area,res; } MSG;
extern int  F __cdecl PB_printf(const char F *fmt, ...);
extern char F __cdecl PB_FirstMessage(MSG F *m, int area, int order, long first);
extern void F __cdecl PB_ShowMessage(MSG F *m);
extern void F __cdecl PB_MarkMessage(int area, long num);
extern void F __cdecl PB_ListMarkedMessages(void);
extern void F __cdecl PB_ReadMarkedMessages(void);
extern void F __cdecl PB_MsgEd(void);
extern int  F __cdecl PB_PostMessage(const char F *from, const char F *to, const char F *subj, int area, char pvt);
extern long F __cdecl PB_HighMsg(int area);
extern char F __cdecl PB_WaitKey(void);

int F __cdecl pbxmain(int argc, char F * F *argv)
{
   MSG m;
   char F *t = argc > 1 ? argv[1] : "show";
   if(t[0] == 's') { if(PB_FirstMessage(&m, 1, 1, 1L)) PB_ShowMessage(&m); else PB_printf("no message\n"); }
   else if(t[0] == 'l') { PB_MarkMessage(1, 1L); PB_MarkMessage(1, 2L); PB_ListMarkedMessages(); }
   else if(t[0] == 'r') { PB_MarkMessage(1, 1L); PB_ReadMarkedMessages(); }
   else if(t[0] == 'e')
   {
      long before = PB_HighMsg(1);
      PB_MsgEd();
      PB_printf("\nposted #%d\n", PB_PostMessage("Captain Obvious", "All", "Written in MsgEd", 1, 0));
      PB_printf("high message %ld -> %ld\n", before, PB_HighMsg(1));
   }
   return 0;
}
