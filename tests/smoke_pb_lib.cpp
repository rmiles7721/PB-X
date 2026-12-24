// Smoke test for the ProBoard 2.x data files (src/pb2/pb_lib.hpp):
// users in the four RemoteAccess-format files, language strings,
// access flags and menus.
// Usage: smoke_pb_lib <empty-scratch-directory>

#include <stdio.h>
#include <string.h>
#include "pb_lib.hpp"
#include "pb2_users.h"
#include "pbx_textfiles.hpp"
#include <string>

static int failures = 0;

#define CHECK(cond) do { if(!(cond)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); failures++; } \
                         else printf("ok   %s\n", #cond); } while(0)

int main(int argc, char **argv)
{
    if(argc < 2) { printf("usage: %s <scratch dir>\n", argv[0]); return 2; }

    String dir = argv[1];
    dir << "\\";                        // ProBoard paths end in a backslash

    // --- Users: create two, read back, search ---
    _User::setDir(dir);
    {
        _User u;
        u.newUser();
        strcpy(u.name,  "Sysop One");
        strcpy(u.alias, "Shadow");
        strcpy(u.city,  "Villa Rica");
        u.level = 100;
        u.uFlags |= UFLAG_ANSI | UFLAG_HOTKEYS | UFLAG_ATTEN;   // ATTEN has no RA bit
        u.birthDate.set(4, 7, 1976);
        u.lastDate.set(21, 12, 2026);
        u.lastTime.set(9, 41, 0);
        u.aFlags.setflag(1);                                     // flag A
        CHECK(u.write(true));

        _User v;
        v.newUser();
        strcpy(v.name, "Second Caller");
        v.level = 10;
        CHECK(v.write(true));
    }
    CHECK(_User::numUsers() == 2);
    {
        _User u;
        CHECK(u.read(0));
        CHECK(strcmp(u.name, "Sysop One") == 0 && strcmp(u.city, "Villa Rica") == 0 && u.level == 100);
        CHECK((u.uFlags & UFLAG_ANSI) && (u.uFlags & UFLAG_HOTKEYS) && (u.uFlags & UFLAG_ATTEN));
        CHECK(u.birthDate.year() == 1976 && u.lastDate.year() == 2026 && u.lastTime.minute() == 41);
        CHECK(u.aFlags.getflag(1) && !u.aFlags.getflag(2));
        CHECK(strcmp(u.firstName(), "Sysop") == 0);

        _User s;
        CHECK(s.search((char *)"second caller") && strcmp(s.name, "Second Caller") == 0);
        CHECK(strcmp(_User::findAlias((char *)"SHADOW"), "Sysop One") == 0);
        CHECK(s.search((char *)"Sysop Onee", false, true) && strcmp(s.name, "Sysop One") == 0);
    }
    {
        // On disk: RemoteAccess layout, Pascal strings, text dates, RA flag bits
        File f;
        PB2_RA2_USERS ra;
        PB2_RA2_USERSPB pb;
        CHECK(f.open(FileName(dir, "USERS.BBS")) && f.read(&ra, sizeof ra) == sizeof ra);
        f.close();
        CHECK(ra.Name[0] == 9 && memcmp(ra.Name + 1, "Sysop One", 9) == 0);
        CHECK(memcmp(ra.LastDate, "\x08" "12-21-26", 9) == 0);
        CHECK((ra.Attribute & 0x08) && (ra.Attribute2 & 0x01));      // ANSI, hotkeys
        CHECK(f.open(FileName(dir, "USERSPB.BBS")) && f.read(&pb, sizeof pb) == sizeof pb);
        f.close();
        CHECK(pb.uFlags == UFLAG_ATTEN);                               // only the non-RA flag
        CHECK((ra.Attribute & 0x80) == 0);                             // quiet has no RA bit in ProBoard
        PB2_RA2_USERSIDX idx;
        CHECK(f.open(FileName(dir, "USERSIDX.BBS")) && f.read(&idx, sizeof idx) == sizeof idx);
        CHECK(idx.NameCRC == pb2_ra_namecrc("SYSOP ONE") && idx.HandleCRC == pb2_ra_namecrc("shadow"));
    }

    // --- Language file: header, 16-bit count, strings ---
    {
        String fn = dir; fn << "TEST.PBL";
        LanguageFile lf;
        memset(&lf, 0, sizeof lf);
        strcpy(lf.name, "Test Language");
        _LanguageString a((char *)"Enter your name: ", (char *)"", 9, 10);
        _LanguageString b((char *)"Continue (Y/n)? ", (char *)"YN", 14, 15, LANG_PROMPT);

        File f;
        CHECK(f.open(fn, fmode_create));
        f.write(&lf, sizeof lf);
        f << int(2);
        CHECK(a.write(f) && b.write(f));
        CHECK(f.len() == 813 + 2 + 8 + 17 + 8 + 16 + 2);
        f.close();

        LanguageFile lf2;
        int n = 0;
        _LanguageString x, y;
        CHECK(f.open(fn) && f.read(&lf2, sizeof lf2) == sizeof lf2);
        f >> n;
        CHECK(n == 2 && strcmp(lf2.name, "Test Language") == 0);
        CHECK(x.read(f) && y.read(f));
        CHECK(strcmp(x.s, "Enter your name: ") == 0 && x.color == 9);
        CHECK(strcmp(y.hotkeys, "YN") == 0 && (y.flags & LANG_PROMPT));
    }

    // --- Menus and the small helper classes ---
    {
        _MenuItem item;
        memset(&item, 0, sizeof item);
        strcpy(item.text, "Read messages");
        item.hotKey = 'R';
        item.access.minLevel = 10;
        CHECK(sizeof(_MenuFile) + 3 * sizeof(_MenuItem) == 1857);   // a 3-item .PBM

        /* a .MNU with prompts per width -> .PBM -> .MNU -> .PBM */
        std::string mnu = std::string(argv[1]) + "/W.MNU", pbm = std::string(argv[1]) + "/W.PBM",
                    mnu2 = std::string(argv[1]) + "/W2.MNU", err;
        for(int withc40 = 0; withc40 < 2; withc40++)
        {
            FILE *o = fopen(mnu.c_str(), "wb");
            fprintf(o, "[Menu]\r\nPrompt = \"std\"\r\n%s\r\n[Items]\r\nA 1 7 \"MAIN\" \"\"\r\nB 2 7 \"X\" \"\"\r\n",
                    withc40 ? "Prompt.C40 = \"small|ANspin|\"\r\n" : "");
            fclose(o);
            CHECK(pbx_text_to_menu(mnu.c_str(), pbm.c_str(), err));
            CHECK(pbx_menu_to_text(pbm.c_str(), mnu2.c_str(), err));
            CHECK(pbx_text_to_menu(mnu2.c_str(), pbm.c_str(), err));
            FILE *i = fopen(pbm.c_str(), "rb");
            static char b[4096];
            size_t n = fread(b, 1, sizeof b, i), want = sizeof(_MenuFile) + 2 * sizeof(_MenuItem);
            fclose(i);
            CHECK(n == want + (withc40 ? sizeof(PbxMenuPrompts) : 0));
            CHECK((n - sizeof(_MenuFile)) / sizeof(_MenuItem) == 2);
            PbxMenuPrompts mp;
            mp.load(b + want, n - want);
            CHECK(!strcmp(mp.pick("std", 40), withc40 ? "small|ANspin|" : "std"));
            CHECK(!strcmp(mp.pick("std", 80), "std") && !strcmp(mp.pick("std", 132), "std"));
        }

        CombinedType c;
        c.disconnect(5);
        CHECK(c.connected(4) && !c.connected(5));
        c.toggle(5);
        CHECK(c.connected(5));

        TimeFrame t;
        t.enable(0, 18);                // Monday 9:00-9:30
        CHECK(t.enabled(0, 18) && !t.enabled(0, 19));

        AccessFlags af;
        af.setflag(1); af.setflag(27);
        char s[40];
        af.flagstostr(s);
        CHECK(strncmp(s, "A-------------------------1-----", 32) == 0);
    }

    printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
