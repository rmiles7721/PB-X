/*
 * pb2_users.h - ProBoard 2.x user files (PB-X compatibility layer)
 *
 * ProBoard 2.x keeps each user in four parallel files, one record per
 * user in the same order (RemoteAccess 2.x format plus ProBoard's own):
 *
 *   USERS.BBS     PB2_RA2_USERS      1016 bytes  RemoteAccess user record
 *   USERSXI.BBS   PB2_RA2_USERSXI     200 bytes  RemoteAccess extension (unused)
 *   USERSPB.BBS   PB2_RA2_USERSPB     711 bytes  ProBoard's extra fields
 *   USERSIDX.BBS  PB2_RA2_USERSIDX      8 bytes  CRC-32 of name and handle
 *
 * Taken from ProBoard 2.x's pb_lib.hpp (recovered from the preprocessed
 * procfg/*.I files in the 2.22 source; see docs/recovered/).  Fields have
 * explicit sizes so the layout is the same on every platform, and the
 * sizes were checked against a real ProBoard 2.30 user base.
 *
 * Strings in USERS.BBS are Pascal strings, as RemoteAccess wrote them:
 * the first byte is the length and the text follows (not 0-terminated).
 * Use pb2_pas2c() / pb2_c2pas() to convert.  Dates and times in
 * USERS.BBS are text: "MM-DD-YY" and "HH:MM".  Strings in USERSPB.BBS
 * are normal C strings and its dates are 3-byte 2.x dates.
 */
#ifndef PB2_USERS_H
#define PB2_USERS_H

#include <stdint.h>
#include <string.h>
#include "pb2_sdk.h"

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push,1)

typedef struct
   {
    uint32_t NameCRC;
    uint32_t HandleCRC;
   } PB2_RA2_USERSIDX;

typedef struct
   {
    char     Name[36];              /* Pascal strings: length byte first   */
    char     Location[26];
    char     Organisation[51];
    char     Address1[51];
    char     Address2[51];
    char     Address3[51];
    char     Handle[36];
    char     Comment[81];
    uint32_t PasswordCRC;
    char     DataPhone[16];
    char     VoicePhone[16];
    char     LastTime[6];           /* "HH:MM"    */
    char     LastDate[9];           /* "MM-DD-YY" */
    uint8_t  Attribute;
    uint8_t  Attribute2;
    uint32_t Flags;
    int32_t  Credit;
    int32_t  Pending;
    uint16_t MsgsPosted;
    uint16_t Security;
    int32_t  LastRead;
    int32_t  NoCalls;
    int32_t  Uploads;
    int32_t  Downloads;
    int32_t  UploadsK;
    int32_t  DownloadsK;
    int32_t  TodayK;
    int16_t  Elapsed;
    uint16_t ScreenLength;
    uint8_t  LastPwdChange;
    uint16_t Group;
    uint8_t  CombinedInfo[400];
    char     FirstDate[9];
    char     BirthDate[9];
    char     SubDate[9];
    uint8_t  ScreenWidth;
    uint8_t  Language;
    uint8_t  DateFormat;
    char     ForwardTo[36];
    uint16_t MsgArea;
    uint16_t FileArea;
    uint8_t  DefaultProtocol;
    uint16_t FileGroup;
    uint8_t  LastDOBCheck;
    uint8_t  Sex;
    int32_t  XIrecord;
    uint16_t MsgGroup;
    uint8_t  FreeSpace[48];
   } PB2_RA2_USERS;

typedef struct
   {
    uint8_t  extra[200];
   } PB2_RA2_USERSXI;

typedef struct
   {
    char            name[36];       /* C strings */
    char            country[26];
    char            state[26];
    char            faxPhone[16];
    char            passWord[16];
    char            language[9];
    pb2_date        lastPwdChange;
    pb2_date        lastNewFilesCheck;
    int16_t         logLevel;
    int16_t         tbTimeBalance;
    int16_t         tbKbBalance;
    int16_t         tbTimeWithdrawn;
    int16_t         tbKbWithdrawn;
    uint16_t        tbTimeDeposited;
    uint16_t        tbKbDeposited;
    uint16_t        tbTimeLoaned;
    uint16_t        tbKbLoaned;
    pb2_date        tbTimePayback;
    pb2_date        tbKbPayback;
    pb2_date        tbLastUsed;
    uint16_t        expLevel;
    pb2_accessflags expFlagsOn;
    pb2_accessflags expFlagsOff;
    uint32_t        uFlags;         /* PB2_UFLAG_* */
    pb2_combinedboards mailCheckBoards;
    uint32_t        totalTimeUsed;
    uint16_t        qwkMaxMsgsPerArea;
    uint16_t        qwkMaxMsgs;
    uint8_t         qwkArchiver;
    uint8_t         ripFont;
    uint8_t         checkMail;      /* AskType: 0 = no, 1 = yes, 2 = ask */
    uint8_t         checkNewFiles;
    uint8_t         extra[398];
   } PB2_RA2_USERSPB;

#pragma pack(pop)

/* Pascal string (length byte first) <-> C string.  'size' is the size
   of the field, including the length byte / terminating zero. */
static inline char *pb2_pas2c(const char *pas, char *out, size_t size)
{
    size_t n = (uint8_t)pas[0];
    if (n > size - 1) n = size - 1;
    memcpy(out, pas + 1, n);
    out[n] = '\0';
    return out;
}

static inline void pb2_c2pas(const char *in, char *pas, size_t size)
{
    size_t n = strlen(in);
    if (n > size - 1) n = size - 1;
    pas[0] = (char)n;
    memcpy(pas + 1, in, n);
    if (n + 1 < size) memset(pas + 1 + n, 0, size - 1 - n);
}

/* USERSIDX.BBS key: CRC-32 of the upper-cased name or handle, WITHOUT the
   final inversion (RemoteAccess convention).  ProBoard 3.0's upcrc32()
   inverts the result, so the two are bitwise complements of each other.
   An empty name or handle is stored as 0. */
static inline uint32_t pb2_ra_namecrc(const char *s)
{
    uint32_t crc = 0xFFFFFFFFu;
    if (!*s)
        return 0;
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        int k;
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
        crc ^= c;
        for (k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}

#ifdef __cplusplus
}
#endif

PB2_ASSERT_SIZE(PB2_RA2_USERSIDX,   8);
PB2_ASSERT_SIZE(PB2_RA2_USERS,   1016);
PB2_ASSERT_SIZE(PB2_RA2_USERSXI,  200);
PB2_ASSERT_SIZE(PB2_RA2_USERSPB,  711);

#endif /* PB2_USERS_H */
