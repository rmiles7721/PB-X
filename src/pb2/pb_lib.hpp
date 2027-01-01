/*
 * pb_lib.hpp - ProBoard 2.x data structures (PB-X compatibility layer)
 *
 * The original ProBoard 2.x header, recovered from the 2.22 source (tag
 * proboard-2.22-original or commit 12b5af4: docs/recovered).  The records
 * are data files that PEX files and other tools read by position: never
 * take a field out or move one.
 *
 * The original was compiled by Borland C++ 3.1 for 16-bit DOS with byte
 * alignment (int = 16 bits, long = 32 bits, bool = 1 byte).  Every data
 * member here has an explicit size, so the records match ProBoard 2.x's
 * data files on Win32, Win64 and Linux.  Names, member functions and
 * constants are unchanged so ProBoard 2.x code compiles against it.
 * Record sizes are checked at the end of this file.
 */
#ifndef PB2_PB_LIB_HPP
#define PB2_PB_LIB_HPP

#include <stdint.h>
#include <vector>
#include <string.h>
#include "tslib.hpp"        /* 2.x String, Date, Time, File ... (src/pb2) */

/* 2.x "bool" was an unsigned char.  Records use pbbool so they keep the
   1-byte layout and accept any stored value; code can still use bool. */
typedef uint8_t pbbool;

/* Message area types and kinds (#defines lost in recovery; values from
   the 2.x SDK and ProBoard 3.0) */
#define MSG_LOCAL   0
#define MSG_NET     1
#define MSG_ECHO    2
#define MSG_PVTECHO 3
#define MSG_QWK     4   /* PB-X: QWK network area */
#define PBX_NO_AKA  0xFFFF   /* PB-X: _MsgArea.aka of an area without a network address: nothing goes out */
#define MSG_NEWS    5   /* PB-X: Usenet newsgroup area (pbxnews) */

#define MSG_BOTH  0
#define MSG_PVT   1
#define MSG_PUB   2
#define MSG_TOALL 3

#pragma pack(push,1)

typedef byte AskType;
const int16_t MAX_FILE_AREAS = 10000;
const int16_t MAX_MSG_AREAS  = 10000;
class AccessFlags
{
   uint32_t v;
   public:
   AccessFlags() { clearall(); }
   void clearall() { v=0L; }
   bool getflag(int flagnr);
   void setflag(int flagnr);
   void clearflag(int flagnr);
   void flagstostr(char *str);
   operator dword (              )  {  return(v);  }
   void operator =     (  dword flags )  {  v = flags;  }
};
class CombinedType
{
   uint8_t bits[125];
   public:
   CombinedType();
   bool connected(int brdnr);
   void connect(int brdnr);
   void disconnect(int brdnr);
   void toggle(int brdnr);
};
struct TimeFrame
{
   uint8_t periods[7][6];
   TimeFrame();
   void clear();
   void setAll();
   bool enabled()                   const;
   bool enabled(Time&)              const;
   bool enabled(Date&,Time&)        const;
   bool enabled(int dow,Time&)      const;
   bool enabled(int dow,int period) const;
   void enable(int dow,Time&);
   void enable(int dow,int period);
   void disable(int dow,Time&);
   void disable(int dow,int period);
};
struct AccessRecord
{
   uint16_t     minLevel;
   uint16_t     maxLevel;
   AccessFlags  flags;
   AccessFlags  flagsNot;
   uint8_t      minAge;
   uint8_t      maxAge;
   uint8_t      sex;
   uint16_t     minTimeLeft;
   uint16_t     minTimeOnline;
   TimeFrame    timeFrame;
   uint8_t      terminals;
   uint32_t     minSpeed;
   uint32_t     maxSpeed;
   uint8_t      nodes[32];
   uint8_t      extra[18];
};
struct RA1_UsersXiBBS
{
   char Handle[36];
   char Comment[81];
   char FirstDate[9];
   uint8_t CombinedInfo[25];
   char BirthDate[9];
   char SubDate[9];
   uint8_t ScreenWidth;
   uint8_t MsgArea;
   uint8_t FileArea;
   uint8_t Language;
   uint8_t DateFormat;
   char ForwardFor[36];
   uint8_t extra[43];
};
struct RA1_UsersBBS
{
   char Name[36];
   char Location[26];
   char Password[16];
   char DataPhone[13];
   char VoicePhone[13];
   char LastTime[6];
   char LastDate[9];
   uint8_t Attribute;
   int32_t Flags;
   int16_t Credit;
   int16_t Pending;
   unsigned
   MsgsPosted,
   LastRead,
   Security,
   NoCalls,
   Uploads,
   Downloads,
   UploadsK,
   DownloadsK,
   TodayK,
   Elapsed,
   ScreenLength;
   uint8_t LastPwdChange;
   uint8_t Attribute2;
   uint8_t Group;
   uint16_t XIrecord;
   char extra[3];
};
struct RA1_UsersPbBBS
{
   char            username[36];
   int16_t         loglevel;
   char            country[26];
   int16_t         tb_timebalance;
   int16_t         tb_kbytebalance;
   int16_t         tb_timewithdrawn;
   int16_t         tb_kbytewithdrawn;
   uint16_t        expirlevel;
   uint16_t        uflags;
   Date            tb_lastused;
   int32_t         totaltimeused;
   CombinedType mailcheckboards;
   CombinedType boards;
   uint16_t        tb_timedeposited;
   uint16_t        tb_kbytedeposited;
   uint16_t        tb_timelended;
   uint16_t        tb_kbytelended;
   Date            tb_timepayback;
   Date            tb_kbytepayback;
   uint8_t         hibyte_filearea;
   uint8_t         hibyte_msgarea;
   uint8_t         rip_font;
   uint8_t         packer;
   uint8_t         protocol;
   uint32_t        passwordCrc;
   char            language[9];
   uint8_t         extra[368];
};
struct RA1_UsersIdxBBS
{
   uint32_t NameCRC;
   uint32_t HandleCRC;
};
struct RA2_UsersIdxBBS
{
   uint32_t NameCRC;
   uint32_t HandleCRC;
};
struct RA2_UsersBBS
{
   char  Name[36];
   char  Location[26];
   char  Organisation[51];
   char  Address1[51];
   char  Address2[51];
   char  Address3[51];
   char  Handle[36];
   char  Comment[81];
   uint32_t PasswordCRC;
   char  DataPhone[16];
   char  VoicePhone[16];
   char  LastTime[6];
   char  LastDate[9];
   uint8_t Attribute;
   uint8_t Attribute2;
   uint32_t Flags;
   int32_t Credit;
   int32_t Pending;
   uint16_t MsgsPosted;
   uint16_t Security;
   int32_t LastRead;
   int32_t NoCalls;
   int32_t Uploads;
   int32_t Downloads;
   int32_t UploadsK;
   int32_t DownloadsK;
   int32_t TodayK;
   int16_t Elapsed;
   uint16_t ScreenLength;
   uint8_t LastPwdChange;
   uint16_t Group;
   uint8_t CombinedInfo[400];
   char  FirstDate[9];
   char  BirthDate[9];
   char  SubDate[9];
   uint8_t ScreenWidth;
   uint8_t Language;
   uint8_t DateFormat;
   char  ForwardTo[36];
   uint16_t MsgArea;
   uint16_t FileArea;
   uint8_t DefaultProtocol;
   uint16_t FileGroup;
   uint8_t LastDOBCheck;
   uint8_t Sex;
   int32_t XIrecord;
   uint16_t MsgGroup;
   uint8_t FreeSpace[48];
};
struct RA2_UsersXiBBS
{
   uint8_t extra[200];
};
struct RA2_UsersPbBBS
{
   char         name[36];
   char         country[26];
   char         state[26];
   char         faxPhone[16];
   char         passWord[16];
   char         language[9];
   Date         lastPwdChange;
   Date         lastNewFilesCheck;
   int16_t      logLevel;
   int16_t      tbTimeBalance;
   int16_t      tbKbBalance;
   int16_t      tbTimeWithdrawn;
   int16_t      tbKbWithdrawn;
   uint16_t     tbTimeDeposited;
   uint16_t     tbKbDeposited;
   uint16_t     tbTimeLoaned;
   uint16_t     tbKbLoaned;
   Date         tbTimePayback;
   Date         tbKbPayback;
   Date         tbLastUsed;
   uint16_t     expLevel;
   AccessFlags  expFlagsOn;
   AccessFlags  expFlagsOff;
   uint32_t     uFlags;
   CombinedType mailCheckBoards;
   uint32_t     totalTimeUsed;
   uint16_t     qwkMaxMsgsPerArea;
   uint16_t     qwkMaxMsgs;
   uint8_t      qwkArchiver;
   uint8_t      ripFont;
   AskType      checkMail;
   AskType      checkNewFiles;
   uint8_t      extra[398];
};
const uint32_t UFLAG_DELETED   = 0x00000001L;
const uint32_t UFLAG_ANSI      = 0x00000002L;
const uint32_t UFLAG_PAUSE     = 0x00000004L;
const uint32_t UFLAG_CLEAR     = 0x00000008L;
const uint32_t UFLAG_HOTKEYS   = 0x00000010L;
const uint32_t UFLAG_NOIBM     = 0x00000020L;
const uint32_t UFLAG_FSED      = 0x00000040L;
const uint32_t UFLAG_NOKILL    = 0x00000080L;
const uint32_t UFLAG_IGNORE    = 0x00000100L;
const uint32_t UFLAG_ATTEN     = 0x00000200L;
const uint32_t UFLAG_NOTOPS    = 0x00000400L;
const uint32_t UFLAG_HIDDEN    = 0x00000800L;
const uint32_t UFLAG_QUIET     = 0x00001000L;
const uint32_t UFLAG_AVATAR    = 0x00002000L;
const uint32_t UFLAG_AVTPLUS   = 0x00004000L;
const uint32_t UFLAG_GUEST     = 0x00008000L;
const uint32_t UFLAG_PAGEPRI   = 0x00010000L;
const uint32_t UFLAG_LOCALONLY = 0x00020000L;
const uint32_t UFLAG_MULTILOGIN= 0x00040000L;
const uint32_t UFLAG_FREECHAT  = 0x00080000L;
const uint32_t UFLAG_NORIP     = 0x00100000L;
const uint8_t SEX_UNKNOWN     = 0;
const uint8_t SEX_MALE        = 1;
const uint8_t SEX_FEMALE      = 2;
/* PB-X: removed users (pbxmaint): their record is free, and the next new user gets it */
extern bool pbx_reuse_users;
bool pbx_user_free(long rec);
bool pbx_user_reserve(long rec);        // a record without a user that new users never get (its number was somebody's in Mystic)
std::vector<bool> pbx_users_reserved();   /* true for every record like that */
long pbx_users_trim();
extern void (*pbx_user_write_hook)(const char *name, const char *oldname, long record, bool append);   // PB-X debug

struct _User
{
   private:
   static      String     sysDir;
   static      String     lastSearchSpec;
   static      bool       lastSearchAlias;
   static      bool       lastSearchExact;
   static      bool       lastSearchFuzzy;
   static      long       lastSearchRecord;
   bool        search     ();
   public:
   _User      ();
   static const char *dir ( ) { return (const char *)(char *)sysDir; }   /* PB-X */
   static void setDir     ( char *dir )
   {
      sysDir = dir;
}
   static long   numUsers();
   static String findAlias(char *name);
   void fromRa( RA2_UsersBBS & , RA2_UsersXiBBS & , RA2_UsersPbBBS &);
   void   toRa( RA2_UsersBBS & , RA2_UsersXiBBS & , RA2_UsersPbBBS &);
   bool         read       ( long recno );
   bool         write      ( bool append );
   bool         search     ( char *name , bool exact = TRUE , bool fuzzy = FALSE , bool alias = FALSE);
   bool         searchNext ();
   void         newUser    ();
   String       firstName  ();
   int32_t      record;
   char         name[36];
   char         alias[36];
   char         passWord[16];
   uint32_t     passWordCRC;
   uint16_t     level;
   char         country[26];
   char         state[26];
   char         city[26];
   char         company[51];
   char         address1[51];
   char         address2[51];
   char         address3[51];
   char         comment[81];
   char         forwardTo[36];
   Date         birthDate;
   char         voicePhone[16];
   char         dataPhone [16];
   char         faxPhone  [16];
   uint8_t      sex;
   uint8_t      dateFormat;
   uint8_t      defaultProtocol;
   char         language[9];
   uint16_t     screenWidth;
   uint16_t     screenLength;
   int32_t      timeUsed;
   uint32_t     timesCalled;
   uint32_t     numDownloads;
   uint32_t     kbDownloaded;
   uint32_t     numUploads;
   uint32_t     kbUploaded;
   uint32_t     msgsPosted;
   Date         lastDate;
   Time         lastTime;
   Date         lastPwdChange;
   Date         lastNewFilesCheck;
   AccessFlags  aFlags;
   uint32_t     uFlags;
   uint16_t     logLevel;
   CombinedType mailCheckBoards;
   CombinedType combinedBoards;
   uint32_t     totalTimeUsed;
   Date         expDate;
   uint16_t     expLevel;
   AccessFlags  expFlagsOn;
   AccessFlags  expFlagsOff;
   Date         firstDate;
   int32_t      kbToday;
   int32_t      credit;
   int32_t      pending;
   uint16_t     fileArea;
   uint16_t     msgArea;
   int16_t      tbTimeBalance;
   int16_t      tbKbBalance;
   int16_t      tbTimeWithdrawn;
   int16_t      tbKbWithdrawn;
   uint16_t     tbTimeDeposited;
   uint16_t     tbKbDeposited;
   uint16_t     tbTimeLoaned;
   uint16_t     tbKbLoaned;
   Date         tbLastUsed;
   AskType      checkMail;
   AskType      checkNewFiles;
   uint32_t     highMsgRead;
   uint16_t     qwkMaxMsgsPerArea;
   uint16_t     qwkMaxMsgs;
   uint8_t      qwkArchiver;
   uint8_t      ripFont;
   Date         tbTimePayback;
   Date         tbKbPayback;
   uint16_t     fileGroup;
   uint16_t     msgGroup;
   /* PB-X: kept in the free space at the end of the USERSPB.BBS record (so it
      moves with the user when the file is packed or sorted).  Change these
      with the functions below: write() only saves what they marked */
   uint8_t      pwSalt[16];
   uint8_t      pwHash[32];
   uint32_t     pwRounds;          // 0: the password isn't encrypted (yet)
   char         email[61];
   uint8_t      pbxFlags;          // PBXU_xxx
   uint8_t      failedLogins;      // wrong passwords since the last good login
   uint8_t      pbxDirty;          // 1 password, 2 email, 4 flags, 8 failedLogins, 16 Mystic's password
   bool         hasPassword    () const { return pwRounds || myRounds || passWord[0] || passWordCRC; }
   bool         checkPassword  ( const char *typed ) const;
   void         setPassword    ( const char *newpw , bool alwaysEncrypt = false );
   void         setMysticPassword( uint32_t rounds , const uint8_t *salt32 , const uint8_t *hash64 );   // pbximport
   void         setEmail       ( const char *addr );
   void         setPbxFlag     ( uint8_t flag , bool on );
   void         setFailedLogins( int n );
   /* the password as Mystic BBS stored it (docs/IMPORT.md), until the caller's
      first login here; also in the free space of the USERSPB.BBS record */
   uint8_t      mySalt[32];
   uint8_t      myHash[64];
   uint32_t     myRounds;          // 0: none
   uint8_t      extra[174];
};
const uint8_t PBXU_LOCKED   = 0x01;     // locked after too many wrong passwords, or by the sysop
const uint8_t PBXU_VERIFIED = 0x02;     // the e-mail address was confirmed with a code
const uint8_t PBXU_SOCIALASKED = 0x04;  // answered the question about social media (pbx_socialflag.hpp)
long pbx_encrypt_all_passwords(const char *usersDir);   // readable passwords in the user files -> encrypted; how many
extern bool pbx_encrypt_passwords;      // [Login] EncryptPasswords: write() never leaves a readable password
struct _Config
{
   char        shellmsg[81];
   char        sysopname[36];
   char        txtpath[61];
   char        mnupath[61];
   char        msgpath[61];
   char        uploadpath[61];
   char        editorname[61];
   uint16_t    newuserlevel;
   int16_t     newuserloglevel;
   AccessFlags newuserflags;
   int16_t     max_passinput;
   int16_t     min_passlength;
   int16_t     inactivity_time;
   int16_t     max_sysop_pages;
   int16_t     pagebell_length;
   int16_t     mailcheck;
   int16_t     europe;
   int16_t     numnodes;
   pbbool      allowansi;
   pbbool      allowavatar;
   int16_t     discrete;
   int16_t     askvoicephone;
   int16_t     allowoneword;
   uint16_t    crashlevel;
   AccessFlags crashflags;
   uint16_t    attachlevel;
   AccessFlags attachflags;
   int16_t     allowmsgupload;
   int16_t     allowstacking;
   Time        page_start;
   Time        page_end;
   int16_t     handshaking;
   int16_t     allowalias;
   int16_t     loglocal;
   int16_t     doswap;
   char        originline[61];
   char        nodelistdir[61];
   char        sysopkeys[10][60];
   Time        dl_start;
   Time        dl_end;
   int16_t     uploadspace;
   char        pvtuploadpath[61];
   char        quotestring[6];
   int16_t     fastmode;
   pbbool      killsent;
   pbbool      multiline;
   pbbool      egamode;
   pbbool      showuserinfo;
   char        pexpath[61];
   pbbool      allowquicklogin;
   pbbool      suspendmsgtime;
   int16_t     securityboard;
   int16_t     pwdmessages;
   char        bbsname[36];
   char        pwdchar;
   int16_t     tb_maxtimedeposit;
   int16_t     tb_maxkbdeposit;
   int16_t     tb_maxtimewithdrawal;
   int16_t     tb_maxkbwithdrawal;
   int16_t     usage_days;
   char        systempwd[16];
   pbbool      usesystempwd;
   pbbool      askBirthDay;
   int16_t     binlogdays;
   pbbool      binloglocal;
   int16_t     pageArea;
   pbbool      indexfiles;
   pbbool      checkdupes;
   pbbool      killdupes;
   pbbool      ignore_ext;
   char        RIPpath[61];
   char        iconspath[61];
   char        location[36];
   char        phone[26];
   char        QWKid[9];
   uint16_t    IObuffersize;
   TimeFrame   pagingHours;
   char        defaultLanguage[9];
   pbbool      addUploaderName;
   TimeFrame   downloadHours;
   pbbool      askdataphone;
   pbbool      askfaxphone;
   pbbool      askaddress;
   pbbool      asksex;
   pbbool      askdateformat;
   pbbool      askstate;
   pbbool      askcountry;
   int16_t     fuzzyRate;
   pbbool      hidePassword;
   pbbool      valConfirm;
   char        dateStampSignature[10];
   Date        dateStamp;
   uint32_t    dateStampCrc;
   char        extChat[81];
   char        virScanCommand[61];
   uint8_t     virScanType;
   char        virScanSemaphore[13];
   uint8_t     listColorTag;
   uint8_t     listColorFileName;
   uint8_t     listColorSize;
   uint8_t     listColorDate;
   uint8_t     listColorCounter;
   uint8_t     listColorDesc;
   uint8_t     listColorSeperator;
   uint8_t     listColorMissing;
   pbbool      hideFileCounter;
   pbbool      disableRIP;
   char        extMultiChat[81];
   uint8_t     virScanFailedAction;
   uint16_t    virScanFailedArea;
   uint8_t     promptColor;
   pbbool      internalfsed;
   char        extra[3];
};
const uint8_t VIRSCAN_ACTION_NONE   = 0;
const uint8_t VIRSCAN_ACTION_MOVE   = 1;
const uint8_t VIRSCAN_ACTION_DELETE = 2;
struct FilesIdx
{
   char name[13];
   uint16_t area;
};
#pragma pack(pop)
/* PB-X: a tagged file in memory - long file names (FilesIdx stays the
   15-byte record of FILESIDX.PB / TAGLIST.PB) */
struct TagFile
{
   char     name[256];
   uint16_t area;
   TagFile() { name[0] = 0; area = 0; }
   TagFile(const FilesIdx& f) { strncpy(name, f.name, 12); name[12] = 0; area = f.area; }
};
#pragma pack(push, 1)
struct _AreaGroup
{
   char        name[80];
   uint16_t    level;
   AccessFlags flags;
   AccessFlags flagsNot;
   uint8_t     extra[10];
};
struct _FileArea
{
   char name[80];
   char listpath[80];
   char filepath[80];
   uint16_t level;
   AccessFlags flags;
   pbbool cdrom;
   int16_t maxfiles;
   int16_t maxkb;
   pbbool notops;
   pbbool free;
   uint8_t groups[4];
   pbbool allGroups;
   uint8_t minAge;
   AccessFlags flagsNot;
   uint8_t dateFormat;
   pbbool noScan;                  // PB-X: no virus scan (was a spare byte, 0)
   uint8_t extra[1];               // PB-X: bit 0 = "New files" is No; the rest is free, and 0
   bool newFiles() const       { return !(extra[0] & 1); }
   void newFiles(bool on)      { extra[0] = uint8_t(on ? extra[0] & ~1 : extra[0] | 1); }
};
const uint8_t MSGBASE_HUDSON = 0;
const uint8_t MSGBASE_SQUISH = 1;
const uint8_t MSGBASE_SDM    = 2;
const uint8_t MSGBASE_JAM    = 3;
struct _MsgArea
{
   uint16_t areaNum;
   uint16_t hudsonBase;
   char name[81];
   uint8_t msgType;
   uint8_t msgKind;
   uint8_t msgBaseType;
   char path[81];
   uint8_t flags;
   uint16_t readLevel;
   AccessFlags readFlags;
   AccessFlags readFlagsNot;
   uint16_t writeLevel;
   AccessFlags writeFlags;
   AccessFlags writeFlagsNot;
   uint16_t sysopLevel;
   AccessFlags sysopFlags;
   AccessFlags sysopFlagsNot;
   char origin[62];
   uint16_t aka;
   uint16_t rcvKillDays;
   uint16_t msgKillDays;
   uint16_t maxMsgs;
   char sysop[36];
   uint16_t replyBoard;
   char tag[61];
   char qwkname[13];
   uint8_t groups[4];
   pbbool allGroups;
   uint8_t minAge;
   uint8_t extra[112] ;
};
struct _OldModemConfig
{
   uint16_t baud;
   int16_t port;
   int16_t quiet;
   int16_t blanktime;
   char initstring[70];
   char busystring[70];
   char initok[40];
   char busyok[40];
   char connect300[40];
   char connect1200[40];
   char connect2400[40];
   char connect4800[40];
   char connect9600[40];
   char connect19200[40];
   char connect38400[40];
   char ring[40];
   char answer[40];
   char connect7200[40];
   char connect12000[40];
   int16_t forceanswer;
   char extra2[4];
   int16_t delay;
   char connect14400[40];
   char initstring2[70];
   char connect16800[40];
   char connect28800[40];
   char connect24000[40];
   char connect64000[40];
   int16_t ext_errlevel1;
   int16_t ext_errlevel2;
   uint8_t extra[36];
};
const uint32_t MODEM_LOCKED        = 0x00000001;
const uint32_t MODEM_MANUAL_ANSWER = 0x00000002;
struct _ModemConfig
{
   int32_t maxBps;
   int32_t lockedBps;
   uint32_t flags;
   int16_t port;
   int16_t commandDelay;
   int16_t answerDelay;
   int16_t blankTime;
   char  msgCon300       [80];
   char  msgCon1200      [80];
   char  msgCon1275      [80];
   char  msgCon2400      [80];
   char  msgCon4800      [80];
   char  msgCon7200      [80];
   char  msgCon9600      [80];
   char  msgCon12000     [80];
   char  msgCon14400     [80];
   char  msgCon16800     [80];
   char  msgCon19200     [80];
   char  msgCon21600     [80];
   char  msgCon24000     [80];
   char  msgCon26400     [80];
   char  msgCon28800     [80];
   char  msgCon38400     [80];
   char  msgCon57600     [80];
   char  msgCon64000     [80];
   char  msgCon115200    [80];
   char  msgConExternal  [80];
   char  msgRing         [80];
   char  msgOk           [80];
   char  cmdInit1        [80];
   char  cmdInit2        [80];
   char  cmdInit3        [80];
   char  cmdAnswer       [80];
   char  cmdOffHook      [80];
   char  cmdDown         [80];
   char  cmdAttention    [80];
   int16_t externalErrorLevel;
   char  msgCon31200     [80];
   char  msgCon33600     [80];
   char  msgCon36000     [80];
   char  msgConUser1     [80];
   int32_t userConBps1;
   char  msgConUser2     [80];
   int32_t userConBps2;
   char  msgConUser3     [80];
   int32_t userConBps3;
   char  msgConUser4     [80];
   int32_t userConBps4;
   char  msgConUser5     [80];
   int32_t userConBps5;
   char  msgConUser6     [80];
   int32_t userConBps6;
   uint8_t extra[920];
};
struct _TimeLog
{
   int16_t numdays;
   Date lastdate;
   int32_t hours[24];
   int32_t days[7];
   int32_t weeks[53];
   int32_t totalcalls;
   int16_t daysactive;
   uint8_t extra[100];
};
struct _AccessEvent
{
   pbbool      hoursActive[48];
   pbbool      daysActive[7];
   uint16_t    minLevel;
   AccessFlags flagsNeeded;
   int16_t     downloadPercent;
   uint16_t    downloadPercent_ol;
   AccessFlags downloadPercent_of;
   int16_t     downloadLimit;
   uint16_t    downloadLimit_ol;
   AccessFlags downloadLimit_of;
   int16_t     timePercent;
   uint16_t    timePercent_ol;
   AccessFlags timePercent_of;
   int16_t     timeLimit;
   uint16_t    timeLimit_ol;
   AccessFlags timeLimit_of;
   pbbool      allowYell;
   uint16_t    allowYell_ol;
   AccessFlags allowYell_of;
   uint8_t     extra[106];
};
struct _QbbsMsgHdr
{
   int16_t msgnum;
   int16_t prevmsg;
   int16_t nextmsg;
   int16_t tread;
   uint16_t startrec;
   int16_t numrecs;
   int16_t destnet,destnode,orgnet,orgnode;
   char destzone,orgzone;
   int16_t cost;
   uint8_t msgattr,netattr,area;
   char posttime[6];
   char postdate[9];
   char to[36];
   char from[36];
   char subj[67];
   Date recvdate;
   Time recvtime;
   bool fix();
};
struct LanguageFile
{
   char name[41];
   pbbool avail;
   uint16_t level;
   AccessFlags flags;
   char menuPath[61];
   char txtPath[61];
   char questPath[61];
   char copyright[81];
   uint8_t attrib;
   uint8_t extra[500];
};
/* PB-X: the language to fall back to when a menu or screen isn't in this
   one ("Falls back to" in pbxcfg), kept in the unused extra[] bytes:
   'P','X', then the language name (8 + 0) */
inline const char *pbx_lang_parent(const LanguageFile& l)
{
   return (l.extra[0] == 'P' && l.extra[1] == 'X') ? (const char *)&l.extra[2] : "";
}
inline void pbx_set_lang_parent(LanguageFile& l, const char *name)
{
   memset(l.extra, 0, 11);
   if(name && *name) { l.extra[0] = 'P'; l.extra[1] = 'X'; strncpy((char *)&l.extra[2], name, 8); }
}
const uint8_t LANG_PROMPT  = 0x01;
const uint8_t LANG_NOCOLOR = 0x02;
struct _LanguageString
{
   uint16_t len;
   uint16_t numHotkeys;
   uint8_t color;
   uint8_t highlight;
   uint8_t promptcolor;
   uint8_t flags;
   char *s;
   char *hotkeys;
   _LanguageString();
   _LanguageString( const _LanguageString& );
   _LanguageString( char *s , char *hotkeys , byte color , byte highlight , byte flags = 0x00, byte promptcolor = 0x00);
   ~_LanguageString();
   bool read( File& );
   bool write( File& );
   void operator=( const _LanguageString& );
   void clear();
};
/* PB-X: a prompt number missing from a language's .TXT file is stored as an
   empty prompt with all four colour/flag bytes 0xFF; the BBS fills it from
   the language it falls back to, then from the default language */
inline bool pbx_lang_unset(const _LanguageString& l)
{
   return l.len == 0 && l.numHotkeys == 0 && l.color == 0xFF && l.highlight == 0xFF
          && l.promptcolor == 0xFF && l.flags == 0xFF;
}
const uint32_t MENU_RIP = 1;
const uint32_t MENU_RIP_SHOWREMOTE = 1;
const uint32_t MENU_RIP_HIDELOCAL  = 2;
const uint32_t MENU_RIP_NO_RESET   = 4;
const uint32_t MENU_PASSWORD       = 8;
struct _MenuFile
{
   uint32_t attr;
   char prompt[200];
   uint8_t color;
   uint8_t highlight;
   char RIPname[9];
   uint8_t extra[100];
};
struct _MenuItem
{
   uint32_t attr;
   char text[160];
   char data[160];
   uint8_t color;
   uint8_t hotKey;
   uint16_t function;
   char password[16];
   AccessRecord access;
   uint8_t extra[50];
};
/* PB-X: menu keys longer than one character and Mystic's TIMER item.
   Item extra[1..8] = the key (up to 8 characters, empty = hotKey alone;
   hotKey then holds its first character), extra[9..10] = TIMER seconds,
   extra[11] = TIMER type.  Menu extra[0] = how keys are typed, extra[1] =
   the length for PBX_MKEYS_FIXED.  (Item extra[0] is the ok=yes/no flag.) */
const int PBX_ITEM_KEY      = 1;     /* 8 bytes */
const int PBX_ITEM_TIMER    = 9;     /* 2 bytes, little endian */
const int PBX_ITEM_TIMERTYPE= 11;
const int PBX_ITEM_COLS     = 12;    /* the narrowest screen it works on: 0 = by its function (doors 80), 40 or 80 (PETSCII callers) */
enum { PBX_TIMER_INTERVAL = 0, PBX_TIMER_ONCE = 1, PBX_TIMER_REDRAW = 2 };
enum { PBX_MKEYS_HOT = 0, PBX_MKEYS_TYPED = 1, PBX_MKEYS_FIXED = 2 };

/* the item's key in capitals ("" for #n items such as #1) */
inline void
pbx_item_key(const _MenuItem& it, char out[9])
{
   out[0] = 0;
   if(it.extra[PBX_ITEM_KEY])
   {
      memcpy(out, &it.extra[PBX_ITEM_KEY], 8);
      out[8] = 0;
   }
   else if(it.hotKey > 13) { out[0] = char(it.hotKey); out[1] = 0; }
   for(char *p = out; *p; p++) if(*p >= 'a' && *p <= 'z') *p = char(*p - 32);
}

/* set the key: one character = hotKey alone, longer = both */
inline void
pbx_item_set_key(_MenuItem& it, const char *k)
{
   memset(&it.extra[PBX_ITEM_KEY], 0, 8);
   size_t n = strlen(k);
   if(n > 8) n = 8;
   it.hotKey = n ? uint8_t(k[0]) : 0;
   if(n > 1) memcpy(&it.extra[PBX_ITEM_KEY], k, n);
}

inline unsigned pbx_item_timer(const _MenuItem& it)
{ return unsigned(it.extra[PBX_ITEM_TIMER]) | (unsigned(it.extra[PBX_ITEM_TIMER + 1]) << 8); }

inline void pbx_item_set_timer(_MenuItem& it, unsigned secs)
{ it.extra[PBX_ITEM_TIMER] = uint8_t(secs & 0xFF); it.extra[PBX_ITEM_TIMER + 1] = uint8_t((secs >> 8) & 0xFF); }

/* PB-X: [Menu] Prompt.C40 / Prompt.C132 - the prompt for callers narrower than
   80 columns / 132 or wider, "" = Prompt.  Stored after the last item of the
   .PBM; shorter than an item, so whatever counts or reads items ignores it. */
struct PbxMenuPrompts
{
   char magic[4];          /* "PBXP" */
   char c40 [200];
   char c132[200];
   PbxMenuPrompts() { memset(this, 0, sizeof *this); }
   bool any() const { return c40[0] || c132[0]; }
   void mark() { memcpy(magic, "PBXP", 4); c40[199] = c132[199] = 0; }
   /* p = the bytes after the last whole item */
   void load(const void *p, size_t n)
   {
      memset(this, 0, sizeof *this);
      if(n < sizeof *this || memcmp(p, "PBXP", 4)) return;
      memcpy(this, p, sizeof *this);
      mark();
   }
   const char *pick(const char *std, int cols) const
   { return cols < 80 && c40[0] ? c40 : cols >= 132 && c132[0] ? c132 : std; }
};

const uint32_t PVTFILE_KEEP = 0x00000001uL;
struct _PrivateFile
{
   Date date;
   char fname  [80];
   char to     [36];
   char from   [36];
   char desc   [80];
   uint32_t attr;
   uint8_t extra  [61];
};
String parse_lang(char *fmt , ...);
bool pbx_lang_filled(const char *s);      /* PB-X: is s the text it made last? */
void getsyspath(char *syspath,char *argv0);
dword RA_CRC(char *s);
dword RaCrc(char *s);
dword JamCrc(char *s);

#pragma pack(pop)

/* ---- Record sizes (ProBoard 2.x data files) ------------------------ */
#define PB2_LIB_SIZE(T,n) static_assert(sizeof(T) == (n), #T " must be " #n " bytes")
PB2_LIB_SIZE(AccessFlags,        4);
PB2_LIB_SIZE(CombinedType,     125);
PB2_LIB_SIZE(TimeFrame,         42);
PB2_LIB_SIZE(AccessRecord,     120);
PB2_LIB_SIZE(RA1_UsersBBS,     180);
PB2_LIB_SIZE(RA1_UsersXiBBS,   253);
PB2_LIB_SIZE(RA1_UsersPbBBS,   733);
PB2_LIB_SIZE(RA2_UsersBBS,    1016);   /* USERS.BBS    */
PB2_LIB_SIZE(RA2_UsersXiBBS,   200);   /* USERSXI.BBS  */
PB2_LIB_SIZE(RA2_UsersPbBBS,   711);   /* USERSPB.BBS  */
PB2_LIB_SIZE(RA2_UsersIdxBBS,    8);   /* USERSIDX.BBS */
PB2_LIB_SIZE(_User,           1331);   /* = SDK USER_REC */
PB2_LIB_SIZE(_Config,         2000);   /* CONFIG.PRO   */
PB2_LIB_SIZE(FilesIdx,          15);
PB2_LIB_SIZE(_AreaGroup,       100);   /* FGROUPS.PB / MGROUPS.PB */
PB2_LIB_SIZE(_FileArea,        266);   /* FILECFG.PRO  */
PB2_LIB_SIZE(_MsgArea,         500);   /* MESSAGES.PB  */
PB2_LIB_SIZE(_OldModemConfig,  986);
PB2_LIB_SIZE(_ModemConfig,    4006);   /* MODEM.PB     */
PB2_LIB_SIZE(_TimeLog,         447);   /* TIMELOG.PRO  */
PB2_LIB_SIZE(_AccessEvent,     206);
PB2_LIB_SIZE(_QbbsMsgHdr,      187);   /* Hudson MSGHDR.BBS */
PB2_LIB_SIZE(LanguageFile,     813);   /* .PBL header  */
PB2_LIB_SIZE(_MenuFile,        315);   /* .PBM header  */
PB2_LIB_SIZE(_MenuItem,        514);   /* .PBM item    */
PB2_LIB_SIZE(_PrivateFile,     300);   /* PVTFILES.PB  */

#endif /* PB2_PB_LIB_HPP */
