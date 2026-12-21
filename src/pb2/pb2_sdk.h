/*
 * pb2_sdk.h - ProBoard 2.x data structures, exactly as PEX files see them
 *
 * PB-X compatibility layer.  These are the records from the ProBoard
 * 2.15 SDK (PB_SDK.H), the interface every PEX was compiled against.
 * The original was compiled for 16-bit DOS (Borland C++, large model,
 * byte alignment), where int = 16 bits and long = 32 bits.  Here every
 * field has an explicit size so the layout is identical on Win32, Win64
 * and Linux, and identical to what a PEX expects in its own memory.
 *
 * Field names are unchanged from the SDK.  Type names have a PB2_ prefix
 * so they don't clash with the ProBoard 3.0 (PBLIB) or Windows names.
 *
 * Sizes are checked at compile time (see the end of this file).  They
 * were verified by compiling the original PB_SDK.H with Open Watcom's
 * 16-bit DOS compiler (large model, byte alignment, as Borland built
 * ProBoard): all nine records match.  They were also checked against
 * real ProBoard 2.30 data files (CONFIG.PRO, MESSAGES.PB, FILECFG.PRO,
 * LIMITS.PRO, BINLOG.PB), which read back correctly field by field.
 *
 * The 2.20 SDK has the same record sizes; it marks CONFIG's page_start/
 * page_end and dl_start/dl_end (replaced by pagingHours/downloadHours)
 * and the fields after spare3 as unused.  The 2.15 names are kept here
 * because the ProBoard 2.22 source still uses them.
 */
#ifndef PB2_SDK_H
#define PB2_SDK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Dates: day, month, year (00-99, years since 1900).
   Times: hour, minute, second. */
typedef uint8_t  pb2_date[3];
typedef uint8_t  pb2_time[3];
typedef uint8_t  pb2_timeframe[7][6];   /* 7 days x 48 half hours, 1 bit each */
typedef uint32_t pb2_accessflags;       /* flags A-Z,1-6: flag n = bit (32-n) */
typedef uint8_t  pb2_combinedboards[125];

/* A 16-bit DOS far pointer (segment:offset) inside a PEX's memory */
typedef uint32_t pb2_farptr;

#pragma pack(push,1)

typedef struct
   {
    int32_t      record;                /* Record number in USERS.BBS           */

    char         name[36];              /* User name                            */
    char         alias[36];             /* Alias/Handle                         */
    char         passWord[16];          /* Password                             */
    uint32_t     passWordCRC;
    uint16_t     level;                 /* Security level                       */
    char         country[26];           /* Country                              */
    char         state[26];             /* State                                */
    char         city[26];              /* City                                 */
    char         company[51];           /* Company                              */

    char         address1[51];          /* Address line 1                       */
    char         address2[51];          /* Address line 2                       */
    char         address3[51];          /* Address line 3                       */

    char         comment[81];           /* Comment                              */
    char         forwardTo[36];         /* Forward mail to                      */

    pb2_date     birthDate;             /* Birthday                             */

    char         voicePhone[16];        /* Voice phone #                        */
    char         dataPhone [16];        /* Data phone #                         */
    char         faxPhone  [16];        /* Fax phone #                          */

    uint8_t      sex;                   /* 0 = Unknown, 1 = Male, 2 = Female    */
    uint8_t      dateFormat;            /* Date Format                          */
    uint8_t      defaultProtocol;       /* Default protocol hotkey              */
    char         language[9];           /* Language                             */
    uint16_t     screenWidth;           /* Screen Width                         */
    uint16_t     screenLength;          /* # of lines                           */

    int32_t      timeUsed;              /* time used today                      */

    uint32_t     timesCalled;           /* # times called                       */
    uint32_t     numDownloads;          /* # downloads                          */
    uint32_t     kbDownloaded;          /* K downloaded                         */
    uint32_t     numUploads;            /* # downloads                          */
    uint32_t     kbUploaded;            /* K downloaded                         */
    uint32_t     msgsPosted;            /* # messages posted                    */

    pb2_date     lastDate;              /* Date last called                     */
    pb2_date     lastTime;              /* Time last called                     */
    pb2_date     lastPwdChange;         /* Date of last password change         */
    pb2_date     lastNewFilesCheck;     /* Date of last check for new files     */

    pb2_accessflags aFlags;                /* Access flags       (A-Z,1-6)         */
    uint32_t     uFlags;                /* Flags (DELETED/ANSI/PAUSE/...)       */
    uint16_t     logLevel;              /* Log level of user                    */

    uint8_t      mailCheckBoards[125];  /* Msg areas to check for mail          */
    uint8_t      combinedBoards[125];   /* Areas to be used in combined mode    */

    uint32_t     totalTimeUsed;         /* Total time used (minutes)            */

    pb2_date     expDate;               /* Expiration date                      */
    uint16_t     expLevel;              /* Fallback level after expiration      */
    pb2_accessflags expFlagsOn;            /* Flags to be enabled after expiration */
    pb2_accessflags expFlagsOff;           /* Flags to be disabled after expiration*/

    pb2_date     firstDate;             /* Date of first login                  */
    int32_t      kbToday;               /* K downloaded today                   */
    int32_t      credit;                /* Netmail credit                       */
    int32_t      pending;               /* Netmail credit pending               */
    uint16_t     fileArea;              /* Last file area accessed              */
    uint16_t     msgArea;               /* Last msg area accessed               */

    int16_t      tbTimeBalance;         /* Time balance           (Time Bank)   */
    int16_t      tbKbBalance;           /* Kbyte balance          (Time Bank)   */
    int16_t      tbTimeWithdrawn;       /* Time withdrawn today   (Time Bank)   */
    int16_t      tbKbWithdrawn;         /* Kbytes withdrawn today (Time Bank)   */
    uint16_t     tbTimeDeposited;
    uint16_t     tbKbDeposited;
    uint16_t     tbTimeLoaned;
    uint16_t     tbKbLoaned;
    pb2_date     tbLastUsed;            /* Date last used         (Time Bank)   */

    uint8_t      checkMail;             /* Check for mail at logon              */
    uint8_t      checkNewFiles;         /* Check for new files at logon         */

    uint32_t     highMsgRead;

    uint16_t     qwkMaxMsgsPerArea;
    uint16_t     qwkMaxMsgs;
    uint8_t      qwkArchiver;
    uint8_t      ripFont;

    pb2_date     tbTimePayback;
    pb2_date     tbKbPayback;

    uint16_t     fileGroup;
    uint16_t     msgGroup;

    uint8_t      extra[390];
  } PB2_USER_REC;



typedef struct
  {
   uint16_t level;            /* User Level                            */
   int16_t  timelimit;        /* Time Limit                            */
   int16_t  daily_klimit;     /* Daily download limit                  */
   int16_t  pre_download;     /* Pre-download time limit               */
   char     id[6];            /* Usergroup ID                          */
   uint16_t free;             /* Free upload in Kb.                    */
   uint8_t  factor;           /* Percentage upload required            */
   uint16_t max_download;     /* Max download for this level           */
   uint16_t fallto;           /* Fall to level x when max. reached     */
   int16_t  msgfactor;        /* # Kbytes granted per message written  */
   char extra[5];
 } PB2_LIMIT;

typedef struct
   {
      uint16_t    areaNum;
      uint16_t    hudsonBase;    /* Number of Hudson message base           */
      char        name[81];      /* Name of message areas                   */
      uint8_t     msgType;       /* Kind of message area (Net/Echo/Local)   */
      uint8_t     msgKind;       /* Type of message (Pvt only/Pub only/...) */
      uint8_t     msgBaseType;   /* Type of message base                    */
      char        path[81];      /* Path to Squish or *.MSG                 */
      uint8_t     flags;         /* Alias allowed/forced/prohibited         */
      uint16_t    readLevel;     /* Minimum level needed to read msgs       */
      pb2_accessflags readFlags;     /* flags needed to read msgs               */
      pb2_accessflags readFlagsNot;  /* flags non-grata to read msgs            */
      uint16_t    writeLevel;    /* Minimum level needed to write msgs      */
      pb2_accessflags writeFlags;    /* flags needed to write msgs              */
      pb2_accessflags writeFlagsNot; /* flags non-grata to read msgs            */
      uint16_t    sysopLevel;    /* Minimum level needed to change msgs     */
      pb2_accessflags sysopFlags;    /* flags needed to change msgs             */
      pb2_accessflags sysopFlagsNot; /* flags non-grata to read msgs            */

      char        origin[62];    /* Origin line                             */
      int16_t     aka;           /* AKA                                     */

      uint16_t    rcvKillDays;
      uint16_t    msgKillDays;
      uint16_t    maxMsgs;

      char        sysop[36];     /* Area Sysop                              */
      int16_t     replyBoard;    /* Area number where replies should go     */

      char        echoTag[61];   /* Echomail Tag Name                       */
      char        qwkTag[13];    /* QWK Area Name                           */

      uint8_t     groups[4];     /* Groups belonging to                     */
      uint8_t     allGroups;     /* Belongs to all groups                   */
      uint8_t     minAge;        /* Minimum age for this area               */

      uint8_t     extra[112];
   } PB2_MSGAREA;

typedef struct
   {
      char        name[80];             /* Name of file area                           */
      char        listpath[80];         /* Path for file-list                          */
      char        filepath[80];         /* Path for files                              */
      uint16_t    level;                /* Level needed to access file area            */
      pb2_accessflags flags;                /* Flags needed to access file area            */
      uint8_t     copyLocal;            /* TRUE = CDROM File listing type              */
      int16_t     maxfiles;             /* Max files per day in this area downloadable */
      int16_t     maxkb;                /* Max Kbytes per day in this area             */
      uint8_t     notops;               /* Set to TRUE if not to appear in TOPFILES.A* */
      uint8_t     free;                 /* If TRUE, this area is free                  */
      uint8_t     groups[4];            /* Groups belonging to                         */
      uint8_t     allGroups;            /* Belongs to all groups                       */
      uint8_t     minAge;               /* Minimum age                                 */
      int32_t     flagsNot;             /* Access flags                                */

      char        extra[3];
   } PB2_FILEAREA;

typedef struct
   {
      int32_t     num;
      int32_t     id;

      char        from[36];
      char        to  [36];
      char        subj[66];

      uint32_t    attr;

      pb2_date    postDate;
      pb2_time    postTime;
      pb2_date    recvDate;
      pb2_time    recvTime;

      int32_t     next;
      int32_t     prev;

      int16_t     origZone,
                  origNet,
                  origNode,
                  origPoint;

      int16_t     destZone,
                  destNet,
                  destNode,
                  destPoint;

      int16_t cost;

      int16_t area;

      int16_t reserved2;
   } PB2_MESSAGE;

typedef struct
   {
      int16_t zone;
      int16_t net;
      int16_t node;
      int16_t point;
   } PB2_FIDO_NODE;

typedef struct
   {
      char      shellmsg[81];         /* Message to show when shelling               */
      char      sysopname[36];        /* Name of sysop                               */
      char      txtpath[61];          /* Path for textfiles                          */
      char      mnupath[61];          /* Path for menu-files                         */
      char      msgpath[61];          /* Path for message base                       */
      char      uploadpath[61];       /* Uploadpath                                  */
      char      editorname[61];       /* Name of external editor                     */
      uint16_t  newuserlevel;         /* Level for new user                          */
      uint16_t  newuserloglevel;      /* Loglevel for new user                       */
      int32_t   newuserflags;         /* New user flags                              */
      int16_t   max_passinput;        /* Maximum attempts for password entry         */
      int16_t   min_passlength;       /* Minimum password length                     */
      int16_t   inactivity_time;      /* Inactivity time-out limit                   */
      int16_t   max_sysop_pages;      /* Maximum times sysop can be paged            */
      int16_t   pagebell_length;      /* Length of page-bell (secs)                  */
      int16_t   mailcheck;            /* Check for mail at logon?                    */
      int16_t   europe;               /* European date format?                       */
      int16_t   numnodes;             /* # nodes                                     */
      int16_t   allowansi;            /* Allow ANSI?                                 */
      int16_t   discrete;             /* Hide sysop activity?                        */
      int16_t   askphone;             /* Ask for phone number?                       */
      int16_t   allowoneword;         /* Allow one-word names                        */
      uint16_t  crashlevel;           /* Level needed for crashmail                  */
      int32_t   crashflags;           /* Flags needed for crashmail                  */
      uint16_t  attachlevel;          /* Level needed for file attach                */
      int32_t   attachflags;          /* Flags needed for file attach                */
      int16_t   allowmsgupload;       /* Allow message uploads                       */
      int16_t   allowstacking;        /* Allow command stacking                      */
      pb2_time  page_start;           /* Paging hours start                           */
      pb2_time  page_end;             /* Paging hours end                             */
      int16_t   handshaking;          /* I/O Handshaking                             */
      int16_t   allowalias;           /* Allow alias for login                       */
      int16_t   loglocal;             /* Log local calls                             */
      int16_t   doswap;               /* Allow swapping                              */
      char      originline[61];       /* Origin line                                 */
      char      nodelistdir[61];      /* Nodelist directory                          */
      char      sysopkeys[10][60];    /* Sysop hotkeys                               */
      pb2_time  dl_start;             /* Download hours start                         */
      pb2_time  dl_end;               /* Download hours end                           */
      int16_t   uploadspace;          /* Space needed for uploads                    */
      char      pvtuploadpath[61];    /* Directory for files uploads                 */
      char      quotestring[6];       /* String used for quoting                     */
      int16_t   fastmode;             /* Use fast mode (=needs more memory)          */
      int16_t   killsent;             /* Kill netmail after sent                     */
      uint8_t   egamode;              /* Use 43/50 line mode                         */
      uint8_t   showuserinfo;         /* Show user info while in EGA mode?           */
      char      pexpath[61];          /* Directory for PEX-files                     */
      int16_t   allowquicklogin;      /* Allow quick sysop login?                    */
      int16_t   securityboard;        /* MsgBoard for security messages              */
      int16_t   pwdmessages;          /* Write security-messages?                    */
      char      bbsname[36];          /* Name of the BBS                             */
      char      pwdchar;              /* Password character                          */
      int16_t   tb_maxtimedeposit;
      int16_t   tb_maxkbdeposit;
      int16_t   tb_maxtimewithdrawal;
      int16_t   tb_maxkbwithdrawal;
      int16_t   usage_days;           /* Days to keep usage graphs                   */
      char      systempwd[16];        /* System password                             */
      uint8_t   usesystempwd;         /* Use system password?                        */
      uint8_t   askbirthdate;         /* Ask Birth Date?                             */
      int16_t   binlogdays;           /* # days to log in BINLOG.PB                  */
      uint8_t   binloglocal;          /* Log local calls to BINLOG.PB yes/no         */
      int16_t   pageArea;             /* Area number for page messages               */
      uint8_t   indexfiles;           /* Indexed FILES.BBS (obsolete)                */
      uint8_t   checkdupes;           /* Check duplicate uploads                     */
      uint8_t   killdupes;            /* Kill duplicate uploads                      */
      uint8_t   ignore_ext;           /* Ignore file extension for dupe-search       */
      char      RIPpath[61];          /* Path for RIP scripts                        */
      char      iconspath[61];        /* Path for RIP icons                          */
      char      location[36];         /* BBS Location (City)                         */
      char      phone[26];            /* BBS Phone Number                            */
      char      QWKid[9];             /* Base file name for QWK packets (BBSID)      */
      uint16_t  IObuffersize;         /* I/O buffer size in bytes                    */
      pb2_timeframe pagingHours;          /* Paging Hours                                */
      char      defaultLanguage[9];   /* Default language                            */
      uint8_t   addUploaderName;      /* Add uploader's name to FILES.BBS            */
      pb2_timeframe downloadHours;        /* Download Hours                              */
      uint8_t   askdataphone;         /* Ask for data phone #                        */
      uint8_t   askfaxphone;          /* Ask for fax phone #                         */
      uint8_t   askaddress;           /* Ask for mailing address                     */
      uint8_t   asksex;               /* Ask sex                                     */
      uint8_t   askdateformat;        /* Ask date format                             */
      uint8_t   askstate;             /* Ask state                                   */
      uint8_t   askcountry;           /* Ask country                                 */
      uint16_t  fuzzyRate;            /* Fuzzy search rate for user editor (0-100)   */
      uint8_t   hidePassword;         /* Hide password in user editor                */
      uint8_t   valConfirm;           /* Confirm validation in user editor           */

      uint8_t   spare3[17];

      char        extChat[81];          /* External chat program                        */
      char        virScanCommand[61];   /* External upload scan command                 */
      uint8_t     virScanType;          /* External upload scan command (type)          */
      char        virScanSemaphore[13]; /* External upload scan command (semaphore)     */
      uint8_t     listColorTag;         /* File list color (tag char)                   */
      uint8_t     listColorFileName;    /* File list color (file name)                  */
      uint8_t     listColorSize;        /* File list color (file size)                  */
      uint8_t     listColorDate;        /* File list color (file date)                  */
      uint8_t     listColorCounter;     /* File list color (file counter)               */
      uint8_t     listColorDesc;        /* File list color (description)                */
      uint8_t     listColorSeperator;   /* File list color (description seperator)      */
      uint8_t     listColorMissing;     /* File list color (missing indicator)          */
      uint8_t     hideFileCounter;      /* File list setup - hide file counter          */
      uint8_t     disableRIP;           /* TRUE = disable RIP completely                */
      char        extra_char_2[81];
      uint8_t     virScanFailedAction;  /* External upload scan command (action)        */
      uint16_t    virScanFailedArea;    /* External upload scan command (failed area)   */
      uint8_t     promptColor;          /* Prompt color (background)                    */
      uint8_t     internalfsed;         /* Set to 1 if internal fsed enabled            */

      char        extra[3];

  } PB2_CONFIG;

typedef struct
   {
      pb2_date date;
      pb2_time timeIn;
      pb2_time timeOut;
      char     name[36];
      char     city[26];
      char     country[26];
      int32_t  baud;
      uint16_t node;
      int32_t  kbDown;
      int32_t  kbUp;
      uint16_t yells;
      uint16_t level;
      uint32_t uflags;
      char     alias[36];
      uint8_t  extra[45];
   } PB2_BINLOG;

typedef struct
   {
      char name[13];
      uint16_t area;
   } PB2_TAGGED_FILE;

#pragma pack(pop)

/* ---- User flags (PB2_USER_REC.uFlags) -------------------------------- */
#define PB2_UFLAG_DELETED    0x00000001UL
#define PB2_UFLAG_ANSI       0x00000002UL
#define PB2_UFLAG_PAUSE      0x00000004UL
#define PB2_UFLAG_CLEAR      0x00000008UL
#define PB2_UFLAG_HOTKEYS    0x00000010UL
#define PB2_UFLAG_NOIBM      0x00000020UL
#define PB2_UFLAG_FSED       0x00000040UL
#define PB2_UFLAG_NOKILL     0x00000080UL
#define PB2_UFLAG_IGNORE     0x00000100UL
#define PB2_UFLAG_ATTEN      0x00000200UL
#define PB2_UFLAG_NOTOPS     0x00000400UL
#define PB2_UFLAG_HIDDEN     0x00000800UL
#define PB2_UFLAG_QUIET      0x00001000UL
#define PB2_UFLAG_AVATAR     0x00002000UL
#define PB2_UFLAG_AVTPLUS    0x00004000UL
#define PB2_UFLAG_GUEST      0x00008000UL
#define PB2_UFLAG_PAGEPRI    0x00010000UL
#define PB2_UFLAG_LOCALONLY  0x00020000UL
#define PB2_UFLAG_MULTILOGIN 0x00040000UL
#define PB2_UFLAG_FREECHAT   0x00080000UL
#define PB2_UFLAG_NORIP      0x00100000UL

/* ---- Message attributes (PB2_MESSAGE.attr) --------------------------- */
#define PB2_MSGATTR_PRIVATE     0x00000001UL
#define PB2_MSGATTR_RECEIVED    0x00000002UL
#define PB2_MSGATTR_DELETED     0x00000004UL
#define PB2_MSGATTR_NETMAIL     0x00000008UL
#define PB2_MSGATTR_UNSENT_ECHO 0x00000010UL
#define PB2_MSGATTR_UNSENT_NET  0x00000020UL
#define PB2_MSGATTR_LOCAL       0x00000040UL
#define PB2_MSGATTR_KILL        0x00000080UL
#define PB2_MSGATTR_CRASH       0x00000100UL
#define PB2_MSGATTR_SENT        0x00000200UL
#define PB2_MSGATTR_FILE        0x00000400UL
#define PB2_MSGATTR_REQ         0x00000800UL
#define PB2_MSGATTR_AUDIT       0x00001000UL
#define PB2_MSGATTR_RET         0x00002000UL

/* Access flags: FLAG_A = 1 ... FLAG_Z = 26, FLAG_1 = 27 ... FLAG_6 = 32 */
static inline int  pb2_getflag(pb2_accessflags f, int flag)    { return (f >> (32 - flag)) & 1; }
static inline void pb2_setflag(pb2_accessflags *f, int flag)   { *f |=  (1UL << (32 - flag)); }
static inline void pb2_clearflag(pb2_accessflags *f, int flag) { *f &= ~(1UL << (32 - flag)); }

#ifdef __cplusplus
}
#endif

/* ---- Layout checks ---------------------------------------------------- */
#if defined(__cplusplus)
  #define PB2_ASSERT_SIZE(T,n) static_assert(sizeof(T) == (n), #T " must be " #n " bytes")
#else
  #define PB2_ASSERT_SIZE(T,n) _Static_assert(sizeof(T) == (n), #T " must be " #n " bytes")
#endif
PB2_ASSERT_SIZE(PB2_USER_REC,    1331);
PB2_ASSERT_SIZE(PB2_LIMIT,         28);
PB2_ASSERT_SIZE(PB2_MSGAREA,      500);
PB2_ASSERT_SIZE(PB2_FILEAREA,     266);
PB2_ASSERT_SIZE(PB2_MESSAGE,      192);
PB2_ASSERT_SIZE(PB2_FIDO_NODE,      8);
PB2_ASSERT_SIZE(PB2_CONFIG,      2000);
PB2_ASSERT_SIZE(PB2_BINLOG,       200);
PB2_ASSERT_SIZE(PB2_TAGGED_FILE,   15);

#endif /* PB2_SDK_H */
