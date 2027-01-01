/***********************************************************************/
/* FSCAN.PEX 1.1 - new file scan settings for PB-X / ProBoard          */
/*                                                                     */
/*   FSCAN DATE    the caller sets the new file scan date (Mystic FP)  */
/*   FSCAN AREAS   the caller picks the areas to scan      (Mystic FZ) */
/*   FSCAN SCAN    new files in the picked areas (menu function 37)    */
/*                                                                     */
/* Areas with "New files" = No in pbxcfg are off until the caller       */
/* switches them on.  DATA\FSCAN2.DAT: a record for each user, the     */
/* name and two bits for each area: 0 = as pbxcfg says, 1 = the caller */
/* switched it off, 2 = switched it on.  FSCAN.DAT of 1.0 is read once.*/
/* German and Spanish in themes named DEUTSCH and SPANISH.             */
/* 2027-01-01, Claude (Anthropic) for Shadowscope BBS.  GPL v3.        */
/***********************************************************************/
#include "pb_sdk.h"

#define MAXA 10000                   /* as many as PB-X has */
#define BITS (MAXA / 4)
static struct { char name[36]; byte a[BITS]; } set;
static int  nar;                     /* a screen of fewer than 80 columns */
static byte on[MAXA / 8];            /* what that comes to: a bit = scanned */
static int  lang, hi, lo;            /* colours: bright, dark */

static char *L(char *e, char *d, char *s) { return lang == 1 ? d : lang == 2 ? s : e; }
static int  isoff(int a) { return !(on[(a - 1) >> 3] >> ((a - 1) & 7) & 1); }
static void put(int a, int how)      /* how: 0 as pbxcfg says, 1 off, 2 on */
{
   int s = ((a - 1) & 3) * 2; byte *p = &set.a[(a - 1) >> 2];
   *p = (byte)((*p & ~(3 << s)) | (how << s));
}
static int  get(int a)   { return set.a[(a - 1) >> 2] >> (((a - 1) & 3) * 2) & 3; }
static int  quiet(FILEAREA *fa) { return fa->extra[2] & 1; }        /* "New files" = No */
static int  top(void)    { int n = NumFileAreas(); return n > MAXA ? MAXA : n; }

static void datname(char *p, char *file)
{
   FILE *f;
   sprintf(p, "%sDATA\\PBX.INI", SysPath);
   if((f = fopen(p, "rb")) != NULL) { fclose(f); sprintf(p, "%sDATA\\%s", SysPath, file); }
   else sprintf(p, "%s%s", SysPath, file);
}
static long pos(long size) { long p = 0; int i; for(i = 0; i < UserRecNr; i++) p += size; return p; }
static void count(void)              /* on[] from set.a[] and the areas */
{
   FILEAREA fa; int a, n = top(), g;
   memset(on, 0, sizeof on);
   for(a = 1; a <= n; a++)
      if((g = get(a)) == 2 || (g == 0 && ReadFileArea(a, &fa) == 0 && fa.name[0] && !quiet(&fa))) on[(a - 1) >> 3] |= (byte)(1 << ((a - 1) & 7));
}
static void load(void)
{
   char p[120]; FILE *f; int a; static byte old[125];
   memset(&set, 0, sizeof set);
   datname(p, "FSCAN2.DAT");
   if((f = fopen(p, "rb")) != NULL)
   {
      if(fseek(f, pos(sizeof set), 0) != 0 || fread(&set, 1, sizeof set, f) != sizeof set) memset(&set, 0, sizeof set);
      fclose(f);
   }
   set.name[35] = 0;
   if(set.name[0] && stricmp(set.name, CurUser->name)) memset(&set, 0, sizeof set);      /* another user had this record */
   else if(!set.name[0])                                                                 /* nothing yet: what 1.0 kept */
   {
      datname(p, "FSCAN.DAT");
      if((f = fopen(p, "rb")) != NULL)
      {
         if(fseek(f, pos(125L), 0) == 0 && fread(old, 1, 125, f) == 125)
            for(a = 1; a <= 1000; a++) if(old[(a - 1) >> 3] >> ((a - 1) & 7) & 1) put(a, 1);
         fclose(f);
      }
   }
}
static void save(void)
{
   char p[120]; FILE *f; long n, to = pos(sizeof set); static byte z[256];
   strncpy(set.name, CurUser->name, 35);
   datname(p, "FSCAN2.DAT");
   if((f = fopen(p, "r+b")) == NULL && (f = fopen(p, "w+b")) == NULL) return;
   fseek(f, 0L, 2);
   for(n = ftell(f); n < to; n += 256) fwrite(z, 1, to - n < 256 ? (int)(to - n) : 256, f);
   fseek(f, to, 0);
   fwrite(&set, 1, sizeof set, f);
   fclose(f);
}
static int area(int a, FILEAREA *fa)
{
   if(ReadFileArea(a, fa) != 0 || !fa->name[0]) return 0;
   return CheckAccess(fa->level, fa->flags);
}
static int mdays(int m, int y) { static int d[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; return m == 2 && y % 4 == 0 ? 29 : d[m - 1]; }

static int kind(void) { int k = CurUser->dateFormat % 3; return k == 0 ? 1 : k == 1 ? 2 : 0; }
static void setdate(void)
{
   char b[12]; int d, m, y, i, n[3], k; char *fmt; byte *c = CurUser->lastNewFilesCheck;
   /* PB-X's order: 0 = MM/DD/YY  1 = YY/MM/DD  2 = DD/MM/YY; below k: 0 = DMY 1 = MDY 2 = YMD */
   k = kind();
   fmt = k == 0 ? L("DD/MM/YY", "TT/MM/JJ", "DD/MM/AA") : k == 1 ? L("MM/DD/YY", "MM/TT/JJ", "MM/DD/AA") : L("YY/MM/DD", "JJ/MM/TT", "AA/MM/DD");
   y = c[2] % 100;
   SetFullColor(hi); printf("\n%s", nar ? L("New files since ", "Neue Dateien seit ", "Archivos desde ") : L("New files are listed since ", "Neue Dateien werden gezeigt seit ", "Archivos nuevos desde "));
   SetFullColor(15); printf("%02d/%02d/%02d\n", k == 0 ? c[0] : k == 1 ? c[1] : y, k == 0 ? c[1] : k == 1 ? c[0] : c[1], k == 2 ? c[0] : y);
   for(;;)
   {
      SetFullColor(7); printf("%s (%s): ", L("New date", "Neues Datum", "Fecha nueva"), fmt);
      SetFullColor(15); b[0] = 0; Input(b, 8, 0); printf("\n");
      if(!b[0]) return;
      n[0] = n[1] = n[2] = -1;
      for(i = 0, k = 0; b[i] && k < 3; i++)
         if(b[i] >= '0' && b[i] <= '9') { if(n[k] < 0) n[k] = 0; n[k] = n[k] * 10 + b[i] - '0'; }
         else k++;
      k = kind();
      d = k == 0 ? n[0] : k == 1 ? n[1] : n[2]; m = k == 1 ? n[0] : n[1]; y = k == 2 ? n[0] : n[2];
      if(y >= 0 && y < 70) y += 100;
      if(m >= 1 && m <= 12 && y >= 70 && y < 200 && d >= 1 && d <= mdays(m, y)) break;
      SetFullColor(12); printf("%s\n", L("That isn't a date.", "Das ist kein Datum.", "Eso no es una fecha."));
   }
   c[0] = (byte)d; c[1] = (byte)m; c[2] = (byte)y;
   SetFullColor(hi); printf("%s", L("New scan date set.", "Neues Scan-Datum gesetzt.", "Fecha cambiada.")); SetFullColor(7); printf("\n"); sleep(1);
}

static void areas(void)
{
   static int num[MAXA]; FILEAREA fa; int n = 0, a, first = 0, i, max = top(), rows = CurUser->screenLength - (nar ? 9 : 7); char b[12];
   count();
   if(rows < 5) rows = 5; if(rows > 18) rows = 18;
   for(a = 1; a <= max; a++) if(area(a, &fa)) num[n++] = a;
   if(!n) { SetFullColor(12); printf("\n%s\n", L("No file areas.", "Keine Dateibereiche.", "No hay \xA0reas.")); sleep(1); return; }
   for(;;)
   {
      printf("\f"); SetFullColor(15); printf(" %s\n", L("Areas to scan for new files", "Bereiche f\x81r neue Dateien", "\xB5reas para buscar archivos nuevos"));
      SetFullColor(8); for(i = 0; i < (nar ? 19 : 38); i++) printf("\xC4\xC4"); printf("\n");
      for(i = first; i < first + rows && i < n; i++)
      {
         area(num[i], &fa); fa.name[nar ? 28 : 60] = 0;
         SetFullColor(hi); printf(" %4d ", num[i]); SetFullColor(isoff(num[i]) ? 8 : 15); printf("[%c] ", isoff(num[i]) ? ' ' : 'X'); SetFullColor(isoff(num[i]) ? 8 : 7); printf("%s\n", fa.name);
      }
      SetFullColor(8); for(i = 0; i < (nar ? 19 : 38); i++) printf("\xC4\xC4"); printf("\n");
      SetFullColor(7); printf(" %s: ", nar ? L("Number = on/off  + - = page\n A = all  N = none  D = default\n Enter = done", "Nummer = an/aus  + - = Seite\n A = alle  K = keine  S = Standard\n Enter = Ende", "N\xA3mero = s\xA1/no  + - = p\xA0gina\n T = todas  N = ninguna  D = normal\n Enter = fin") : L("Number = on/off  A = all  N = none  D = default  + - page  Enter = done", "Nr. = an/aus  A = alle  K = keine  S = Standard  + - Seite  Enter = Ende", "N\xA3m. = s\xA1/no  T = todas  N = ninguna  D = normal  + - p\xA0g.  Enter = fin"));
      SetFullColor(15); b[0] = 0; Input(b, 5, INPUT_UPALL);
      if(!b[0] || b[0] == 'Q') break;
      if(b[0] == '+') { if(first + rows < n) first += rows; }
      else if(b[0] == '-') { first -= rows; if(first < 0) first = 0; }
      else if(b[0] == L("A", "A", "T")[0]) { memset(set.a, 0xAA, BITS); count(); }
      else if(b[0] == L("N", "K", "N")[0]) { memset(set.a, 0x55, BITS); count(); }
      else if(b[0] == L("D", "S", "D")[0]) { memset(set.a, 0, BITS); count(); }
      else { a = atoi(b); for(i = 0; i < n; i++) if(num[i] == a) { area(a, &fa); put(a, isoff(a) == quiet(&fa) ? isoff(a) ? 2 : 1 : 0); on[(a - 1) >> 3] ^= (byte)(1 << ((a - 1) & 7)); break; } }
   }
   save(); SetFullColor(7); printf("\n");
}

/* PB-X takes the areas from a file, FSCAN.<node>, so there can be any number
   of them.  A PB-X before 0.4.0 doesn't know /LIST= and goes by the rest of
   the line: at most 40 words and 255 characters, "* -3 -7-9" (all but), or
   the picked areas alone when that is shorter */
static int make(char *o, int without)
{
   char t[24]; int a = 1, b, w = 0, max = top();
   strcpy(o, without ? "*" : "");
   while(a <= max)
   {
      if(isoff(a) != without) { a++; continue; }
      for(b = a; b < max && isoff(b + 1) == without; b++) ;
      if(b > a) sprintf(t, "%s%s%d-%d", o[0] ? " " : "", without ? "-" : "", a, b); else sprintf(t, "%s%s%d", o[0] ? " " : "", without ? "-" : "", a);
      if(++w > 36 || strlen(o) + strlen(t) > 150) return 0;
      strcat(o, t); a = b + 1;
   }
   return w || without;
}
static void scan(void)
{
   char s[300], p[120], n[16], w[200]; int a, any = 0, max = top(); FILE *f;
   count();
   for(a = 1; a <= max; a++) if(!isoff(a)) any = 1;
   if(!any && max) { SetFullColor(12); printf("\n%s\n", L("You switched all areas off.", "Alle Bereiche sind aus.", "Todas las \xA0reas est\xA0n apagadas.")); SetFullColor(7); sleep(2); return; }
   if(!make(w, 1) && !make(w, 0)) strcpy(w, "*");
   sprintf(n, "FSCAN.%d", NodeNumber);
   datname(p, n);
   s[0] = 0;
   if((f = fopen(p, "wb")) != NULL) { if(fwrite(on, 1, sizeof on, f) == sizeof on) sprintf(s, "/LIST=%s ", p); fclose(f); }
   if(!s[0]) Log(LOG_NORMAL, "FSCAN: can't write %s", p);
   strcat(s, w);
   MenuFunction(MENU_NEW_FILES, s);
   remove(p);
}

void main(int argc, char *argv[])
{
   lang = !stricmp(CurUser->language, "DEUTSCH") ? 1 : !stricmp(CurUser->language, "SPANISH") ? 2 : 0;
   hi = !stricmp(CurUser->language, "MOON") || lang == 1 ? 10 : !stricmp(CurUser->language, "PSYCHO") ? 11 : 12;
   nar = CurUser->screenWidth >= 20 && CurUser->screenWidth < 80;
   if(argc < 2) return;
   load();
   if(!stricmp(argv[1], "DATE")) setdate();
   else if(!stricmp(argv[1], "AREAS")) areas();
   else if(!stricmp(argv[1], "SCAN")) scan();
}
