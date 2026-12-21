/*
 * Smoke test for the Squish MSGAPI (Husky SMAPI): create a Squish area and a *.MSG
 * area, write a message to each, close, reopen and read it back.
 * Usage: smoke_squish <empty-scratch-directory>
 */
#include <stdio.h>
#include <string.h>
#include "msgapi.h"

static int failures = 0;

#define CHECK(cond) do { if(!(cond)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); failures++; } \
                         else printf("ok   %s\n", #cond); } while(0)

static void test_area(const char *path, word type, const char *label)
{
    static char text[] = "Hello from PB-X.\r\nThis message was written by the ported MSGAPI.\r\n";
    XMSG   msg, back;
    char   buf[4096];   /* *.MSG reads need room for the kludge lines */
    MSGA *area;
    MSGH  *mh;
    dword  len = (dword)strlen(text);

    printf("-- %s area: %s\n", label, path);

    area = MsgOpenArea((byte *)path, MSGAREA_CRIFNEC, type);
    CHECK(area != NULL);
    if (!area) return;

    memset(&msg, 0, sizeof msg);
    strcpy((char *)msg.from, "Sysop One");
    strcpy((char *)msg.to,   "All");
    strcpy((char *)msg.subj, "Testing Squish on a modern compiler");
    msg.attr = MSGLOCAL;
    msg.orig.zone = 1; msg.orig.net = 123; msg.orig.node = 456;
    msg.date_written.date.da = 21; msg.date_written.date.mo = 12;
    msg.date_written.date.yr = 2026 - 1980;
    msg.date_written.time.hh = 9; msg.date_written.time.mm = 41;

    mh = MsgOpenMsg(area, MOPEN_CREATE, 0L);
    CHECK(mh != NULL);
    if (mh) {
        CHECK(MsgWriteMsg(mh, FALSE, &msg, (byte *)text, len, len, 0L, NULL) == 0);
        CHECK(MsgCloseMsg(mh) == 0);
    }
    printf("     num_msg %lu high %lu\n", (unsigned long)MsgNumMsg(area), (unsigned long)MsgHighMsg(area));
    CHECK(MsgNumMsg(area) == 1);
    CHECK(MsgCloseArea(area) == 0);

    area = MsgOpenArea((byte *)path, MSGAREA_NORMAL, type);
    CHECK(area != NULL);
    if (!area) return;
    CHECK(MsgNumMsg(area) == 1);

    mh = MsgOpenMsg(area, MOPEN_READ, 1L);
    CHECK(mh != NULL);
    if (mh) {
        dword got;
        memset(buf, 0, sizeof buf);
        got = MsgReadMsg(mh, &back, 0L, sizeof buf - 1, (byte *)buf, 0L, NULL);
        printf("     (%s: read %lu bytes, wrote %lu)\n", label, (unsigned long)got, (unsigned long)len);
        CHECK(got >= len);   /* *.MSG may count one extra byte for the stripped kludge CR */
        CHECK(strcmp((char *)back.from, "Sysop One") == 0);
        CHECK(strcmp((char *)back.subj, "Testing Squish on a modern compiler") == 0);
        CHECK(back.orig.net == 123 && back.orig.node == 456);
        CHECK(back.date_written.date.da == 21 && back.date_written.date.yr == 46);
        CHECK(strncmp(buf, text, len) == 0);
        MsgCloseMsg(mh);
    }
    MsgCloseArea(area);
}

int main(int argc, char **argv)
{
    struct _minf mi;
    char path[512];

    if (argc < 2) { printf("usage: %s <scratch dir>\n", argv[0]); return 2; }

    memset(&mi, 0, sizeof mi);
    mi.def_zone = 1;
    CHECK(MsgOpenApi(&mi) == 0);

    snprintf(path, sizeof path, "%s/TESTSQ", argv[1]);
    test_area(path, MSGTYPE_SQUISH, "Squish");

    /* Area names are case-insensitive on Windows.  SMAPI opens files
       itself, so on Linux PB-X only folds the case of the directory
       (squish.cpp); the base's own file names must match. */
#ifdef _WIN32
    {
        MSGA *area;
        snprintf(path, sizeof path, "%s/testsq", argv[1]);
        area = MsgOpenArea((byte *)path, MSGAREA_NORMAL, MSGTYPE_SQUISH);
        CHECK(area != NULL && MsgNumMsg(area) == 1);
        if (area) MsgCloseArea(area);
    }
#endif

    snprintf(path, sizeof path, "%s/netmail", argv[1]);
    test_area(path, MSGTYPE_SDM, "*.MSG");

    MsgCloseApi();

    printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
