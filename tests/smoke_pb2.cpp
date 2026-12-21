// Smoke test for the ProBoard 2.x compatibility layer (src/pb2)

#include <stdio.h>
#include <string.h>
#include "tslib.hpp"     // the 2.x TSLIB names (src/pb2)
#include "pb2_sdk.h"
#include "pb2_users.h"

static int failures = 0;

#define CHECK(cond) do { if(!(cond)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); failures++; } \
                         else printf("ok   %s\n", #cond); } while(0)

int main()
{
    // 2.x dates are 3 bytes: day, month, year - 1900
    Date d(21, 12, 2026);
    CHECK(d[0] == 21 && d[1] == 12 && d[2] == 126);
    CHECK(d.year() == 2026 && d.ok());
    CHECK(d.format("DD-MM-CCYY") == "21-12-2026");

    Date old(4, 7, 76);                    // 2-digit year means 19xx
    CHECK(old.year() == 1976);

    Date n = d;
    n += 11;
    CHECK(n.day() == 1 && n.month() == 1 && n.year() == 2027);
    CHECK(n - d == 11 && n > d && d < n && !(n == d));

    // Writing through [] works the way 2.x code does it
    Date raw;
    raw[0] = 15; raw[1] = 3; raw[2] = 95;
    CHECK(raw.year() == 1995 && raw.ok());

    Date t(TODAY);
    CHECK(t.ok() && t.year() >= 2024);

    Time tm(13, 45, 30);
    CHECK(tm[0] == 13 && long(tm) == 13*3600L + 45*60 + 30);
    Time later = tm;
    later += Time(0, 20, 0);
    CHECK(later.hour() == 14 && later.minute() == 5);
    CHECK(later - tm == 20*60);
    CHECK(tm.format("HH:MM:SS") == "13:45:30");

    // A 2.x date stored in a PEX record
    PB2_USER_REC u;
    memset(&u, 0, sizeof u);
    memcpy(u.birthDate, &old, 3);
    CHECK(u.birthDate[0] == 4 && u.birthDate[1] == 7 && u.birthDate[2] == 76);

    // Access flags: flag A is the top bit, as in the SDK's GetFlag()
    pb2_accessflags f = 0;
    pb2_setflag(&f, 1);  pb2_setflag(&f, 32);
    CHECK(f == 0x80000001UL && pb2_getflag(f, 1) && pb2_getflag(f, 32) && !pb2_getflag(f, 2));

    // User files: Pascal strings and the RemoteAccess index CRC
    PB2_RA2_USERS ra;
    memset(&ra, 0, sizeof ra);
    pb2_c2pas("Captain Obvious", ra.Name, sizeof ra.Name);
    CHECK(ra.Name[0] == 15 && memcmp(ra.Name + 1, "Captain Obvious", 15) == 0);
    char back[40];
    CHECK(strcmp(pb2_pas2c(ra.Name, back, sizeof ra.Name), "Captain Obvious") == 0);
    CHECK(pb2_ra_namecrc("Captain Obvious") == 0x6C501D96UL);   // value from a real USERSIDX.BBS
    CHECK(pb2_ra_namecrc("captain obvious") == 0x6C501D96UL);   // case-insensitive
    CHECK(pb2_ra_namecrc("") == 0);

    // The old names are the same classes as the 3.0 ones
    String s("hello");
    s.upperCase();
    CHECK(s == "HELLO");

    printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
