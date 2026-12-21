// Smoke test for TSLIB and PBLIB: exercises strings, dates, buffered
// files, directory scanning and the USERS.PB user file.
// Usage: smoke_libs <empty-scratch-directory>

#include <stdio.h>
#include "pblib.hpp"
#include "pbx_platform.h"
#include <string.h>

static int failures = 0;

#define CHECK(cond) do { if(!(cond)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); failures++; } \
                         else printf("ok   %s\n", #cond); } while(0)

int main(int argc, char **argv)
{
    if(argc < 2) { printf("usage: %s <scratch dir>\n", argv[0]); return 2; }

    QString dir = argv[1];
    dir << "\\";                       // ProBoard builds paths DOS-style

    // --- QString ---
    QString s("  Hello World  ");
    s.trim();
    /* directory maps (pbx -DC:\\PBX with -SC:\\PB\\) */
    {
        char o[256];
        pbx_map_dir("C:\\PB\\", "/srv/pbx");
        pbx_host_path("c:\\pb\\MSGBASE\\USERS.BBS", o, sizeof o);
        CHECK(strcmp(o, "/srv/pbx/MSGBASE/USERS.BBS") == 0);
        pbx_host_path("C:\\PB", o, sizeof o);
        CHECK(strcmp(o, "/srv/pbx") == 0);
        pbx_host_path("C:\\PBX\\X", o, sizeof o);      /* not under C:\PB */
        CHECK(strcmp(o, "C:/PBX/X") == 0);
        pbx_host_path("C:\\MYSTIC\\TEMP1\\", o, sizeof o);
        CHECK(strcmp(o, "C:/MYSTIC/TEMP1/") == 0);
    }
    CHECK(s == "Hello World");
    s.upperCase();
    CHECK(s == "HELLO WORLD");
    CHECK(s.find("world") == 6);       // case-insensitive by default
    CHECK(s.replace("WORLD", "BBS") == 1 && s == "HELLO BBS");

    QString n;
    n.assignFormattedNumber(1234567L, ',');
    CHECK(n == "1,234,567");

    // --- QDate / QTime ---
    QDate d(21, 12, 2026);
    CHECK(d.ok());
    CHECK(d.weekDay() == 0);           // TSLIB counts 0 = Monday
    QDate d2 = d;
    d2 += 11;
    CHECK(d2.day() == 1 && d2.month() == 1 && d2.year() == 2027);
    CHECK(d2 - d == 11);
    CHECK(d.format("DD/MM/CCYY") == "21/12/2026");
    QTime t(13, 45, 30);
    CHECK(t.hour() == 13 && t.minute() == 45 && t.seconds() == 30);

    // --- QFile (text + binary, buffered) ---
    QString fn = dir; fn << "TEST.TXT";
    {
        QTextFile f;
        CHECK(f.open(fn, fmode_create));
        f << "line one\n" << "line two\n";
    }
    {
        QTextFile f;
        CHECK(f.open(fn));
        char line[80];
        CHECK(f.readLine(line, sizeof line) && strcmp(line, "line one\n") == 0);
        CHECK(f.readLine() == "line two\n");
        CHECK(f.len() == 20);          // text files are written with CR/LF
    }

    // --- File names are case-insensitive, as on DOS/Windows ---
    {
        QString lower = dir; lower << "test.txt";
        QFile f;
        CHECK(f.open(lower));
    }

    // --- QDirScan (DOS wildcards, case-insensitive) ---
    {
        QString mask = dir; mask << "*.txt";
        QDirScan scan(mask);
        CHECK(int(scan) && strcmp(scan.name(), "TEST.TXT") == 0 && scan.size() == 20);
        CHECK(scan.date().year() >= 2024);
    }
    CHECK(ts_DirExists((char *)(const char *)QString(argv[1])));

    // --- PBLIB: write two users to USERS.PB and read them back ---
    _TpUser::SetDir(dir);
    {
        _TpUser u;
        u.NewUser();
        strcpy(u.name, "Sysop One");
        strcpy(u.alias, "Shadow");
        u.level = 100;
        u.birthDate.set(4, 7, 1976);
        CHECK(u.Write(true));

        _TpUser v;
        v.NewUser();
        strcpy(v.name, "Second Caller");
        v.level = 10;
        CHECK(v.Write(true));
    }
    CHECK(_TpUser::NumUsers() == 2);
    {
        _TpUser u;
        CHECK(u.Read(0));
        CHECK(strcmp(u.name, "Sysop One") == 0 && u.level == 100);
        CHECK(u.birthDate.day() == 4 && u.birthDate.month() == 7 && u.birthDate.year() == 1976);

        _TpUser v;
        CHECK(v.Search((char *)"Second Caller"));     // exact search uses a CRC index
        CHECK(v.record == 1 && v.level == 10);
    }

    printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
