


typedef byte AskType;




































const int MAX_FILE_AREAS = 10000;
const int MAX_MSG_AREAS  = 10000;

class AccessFlags
{
dword v;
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
byte bits[125];
public:
CombinedType();
bool connected(int brdnr);
void connect(int brdnr);
void disconnect(int brdnr);
void toggle(int brdnr);
};

struct TimeFrame
{
byte periods[7][6];                 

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


word         minLevel;              
word         maxLevel;              
AccessFlags  flags;                 
AccessFlags  flagsNot;              
byte         minAge;                
byte         maxAge;                
byte         sex;                   
word         minTimeLeft;           
word         minTimeOnline;         
TimeFrame    timeFrame;             
byte         terminals;             
dword        minSpeed;              
dword        maxSpeed;              

byte         nodes[32];             

byte         extra[18];             
};


struct RA1_UsersXiBBS
{
char Handle[36];
char Comment[81];
char FirstDate[9];
byte CombinedInfo[25];
char BirthDate[9];
char SubDate[9];
byte ScreenWidth;
byte MsgArea;
byte FileArea;
byte Language;
byte DateFormat;
char ForwardFor[36];
byte extra[43];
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
byte Attribute;
long Flags;
int  Credit;
int  Pending;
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
byte LastPwdChange;
byte Attribute2;

byte Group;
unsigned XIrecord;
char extra[3];
};





















struct RA1_UsersPbBBS
{
char            username[36];
int             loglevel;
char            country[26];
int             tb_timebalance;
int             tb_kbytebalance;
int             tb_timewithdrawn;
int             tb_kbytewithdrawn;
word            expirlevel;
word            uflags;
Date            tb_lastused;
long            totaltimeused;
CombinedType mailcheckboards;
CombinedType boards;
word            tb_timedeposited;
word            tb_kbytedeposited;
word            tb_timelended;
word            tb_kbytelended;
Date            tb_timepayback;
Date            tb_kbytepayback;
byte            hibyte_filearea;
byte            hibyte_msgarea;
byte            rip_font;
byte            packer;
byte            protocol;
dword           passwordCrc;
char            language[9];
byte            extra[368];
};

struct RA1_UsersIdxBBS
{
dword NameCRC;
dword HandleCRC;
};



struct RA2_UsersIdxBBS
{
dword NameCRC;
dword HandleCRC;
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
dword PasswordCRC;            
char  DataPhone[16];          
char  VoicePhone[16];         
char  LastTime[6];            
char  LastDate[9];            
byte  Attribute;              
byte  Attribute2;             
dword Flags;                  
long  Credit;                 
long  Pending;                
word  MsgsPosted;             
word  Security;               
long  LastRead;               
long  NoCalls;                
long  Uploads;                
long  Downloads;              
long  UploadsK;               
long  DownloadsK;             
long  TodayK;                 
sword Elapsed;                
word  ScreenLength;           
byte  LastPwdChange;          
word  Group;                  
byte  CombinedInfo[400];      
char  FirstDate[9];           
char  BirthDate[9];           
char  SubDate[9];             
byte  ScreenWidth;            
byte  Language;               
byte  DateFormat;             
char  ForwardTo[36];          
word  MsgArea;                
word  FileArea;               
byte  DefaultProtocol;        
word  FileGroup;              
byte  LastDOBCheck;           
byte  Sex;                    
long  XIrecord;               
word  MsgGroup;               
byte  FreeSpace[48];          
};

struct RA2_UsersXiBBS
{
byte extra[200];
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
int          logLevel;
sword        tbTimeBalance;
sword        tbKbBalance;
sword        tbTimeWithdrawn;
sword        tbKbWithdrawn;
word         tbTimeDeposited;
word         tbKbDeposited;
word         tbTimeLoaned;
word         tbKbLoaned;
Date         tbTimePayback;
Date         tbKbPayback;
Date         tbLastUsed;

word         expLevel;
AccessFlags  expFlagsOn;
AccessFlags  expFlagsOff;
dword        uFlags;
CombinedType mailCheckBoards;
dword        totalTimeUsed;
word         qwkMaxMsgsPerArea;
word         qwkMaxMsgs;
byte         qwkArchiver;
byte         ripFont;
AskType      checkMail;
AskType      checkNewFiles;

byte         extra[398];
};






























const dword UFLAG_DELETED   = 0x00000001L; 
const dword UFLAG_ANSI      = 0x00000002L; 
const dword UFLAG_PAUSE     = 0x00000004L; 
const dword UFLAG_CLEAR     = 0x00000008L; 
const dword UFLAG_HOTKEYS   = 0x00000010L; 
const dword UFLAG_NOIBM     = 0x00000020L; 
const dword UFLAG_FSED      = 0x00000040L; 
const dword UFLAG_NOKILL    = 0x00000080L; 
const dword UFLAG_IGNORE    = 0x00000100L; 
const dword UFLAG_ATTEN     = 0x00000200L; 
const dword UFLAG_NOTOPS    = 0x00000400L; 
const dword UFLAG_HIDDEN    = 0x00000800L; 
const dword UFLAG_QUIET     = 0x00001000L; 
const dword UFLAG_AVATAR    = 0x00002000L; 
const dword UFLAG_AVTPLUS   = 0x00004000L; 
const dword UFLAG_GUEST     = 0x00008000L; 
const dword UFLAG_PAGEPRI   = 0x00010000L; 
const dword UFLAG_LOCALONLY = 0x00020000L; 
const dword UFLAG_MULTILOGIN= 0x00040000L; 
const dword UFLAG_FREECHAT  = 0x00080000L; 
const dword UFLAG_NORIP     = 0x00100000L; 

const byte  SEX_UNKNOWN     = 0;
const byte  SEX_MALE        = 1;
const byte  SEX_FEMALE      = 2;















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



long         record;                

char         name[36];              
char         alias[36];             
char         passWord[16];          
dword        passWordCRC;
word         level;                 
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

byte         sex;                   
byte         dateFormat;            
byte         defaultProtocol;       
char         language[9];           
word         screenWidth;           
word         screenLength;          

sdword       timeUsed;              

dword        timesCalled;           
dword        numDownloads;          
dword        kbDownloaded;          
dword        numUploads;            
dword        kbUploaded;            
dword        msgsPosted;            

Date         lastDate;              
Time         lastTime;              
Date         lastPwdChange;         
Date         lastNewFilesCheck;     

AccessFlags  aFlags;                
dword        uFlags;                
word         logLevel;              

CombinedType mailCheckBoards;       
CombinedType combinedBoards;        

dword        totalTimeUsed;         

Date         expDate;               
word         expLevel;              
AccessFlags  expFlagsOn;            
AccessFlags  expFlagsOff;           

Date         firstDate;             
long         kbToday;               
long         credit;                
long         pending;               
word         fileArea;              
word         msgArea;               

sword        tbTimeBalance;         
sword        tbKbBalance;           
sword        tbTimeWithdrawn;       
sword        tbKbWithdrawn;         
word         tbTimeDeposited;
word         tbKbDeposited;
word         tbTimeLoaned;
word         tbKbLoaned;
Date         tbLastUsed;            

AskType      checkMail;             
AskType      checkNewFiles;         

dword        highMsgRead;

word         qwkMaxMsgsPerArea;
word         qwkMaxMsgs;
byte         qwkArchiver;
byte         ripFont;

Date         tbTimePayback;
Date         tbKbPayback;

word         fileGroup;              
word         msgGroup;               

byte         extra[390];
};

struct _Config
{
char        shellmsg[81];         
char        sysopname[36];        
char        txtpath[61];          
char        mnupath[61];          
char        msgpath[61];          
char        uploadpath[61];       
char        editorname[61];       
word        newuserlevel;         
int         newuserloglevel;       
AccessFlags newuserflags;  
int         max_passinput;         
int         min_passlength;        
int         inactivity_time;       
int         max_sysop_pages;       
int         pagebell_length;       
int         mailcheck;             
int         europe;                
int         numnodes;              
bool        allowansi;             
bool        allowavatar;           
int         discrete;              
int         askvoicephone;         
int         allowoneword;          
unsigned    crashlevel;            
AccessFlags crashflags;            
unsigned    attachlevel;           
AccessFlags attachflags;           
int         allowmsgupload;        
int         allowstacking;         
Time        page_start;            
Time        page_end;              
int         handshaking;           
int         allowalias;            
int         loglocal;              
int         doswap;                
char        originline[61];        
char        nodelistdir[61];       
char        sysopkeys[10][60];     
Time        dl_start;              
Time        dl_end;                
int         uploadspace;           
char        pvtuploadpath[61];     
char        quotestring[6];        
int         fastmode;              
bool        killsent;              
bool        multiline;             
bool        egamode;               
bool        showuserinfo;          
char        pexpath[61];           
bool        allowquicklogin;       
bool        suspendmsgtime;        
int         securityboard;         
int         pwdmessages;           
char        bbsname[36];           
char        pwdchar;               
int         tb_maxtimedeposit;
int         tb_maxkbdeposit;
int         tb_maxtimewithdrawal;
int         tb_maxkbwithdrawal;
int         usage_days;            
char        systempwd[16];
bool        usesystempwd;
bool        askBirthDay;
int         binlogdays;
bool        binloglocal;
int         pageArea;
bool        indexfiles;
bool        checkdupes;
bool        killdupes;
bool        ignore_ext;
char        RIPpath[61];          
char        iconspath[61];
char        location[36];
char        phone[26];
char        QWKid[9];
word        IObuffersize;
TimeFrame   pagingHours;
char        defaultLanguage[9];
bool        addUploaderName;
TimeFrame   downloadHours;
bool        askdataphone;
bool        askfaxphone;
bool        askaddress;
bool        asksex;
bool        askdateformat;
bool        askstate;
bool        askcountry;
short       fuzzyRate;
bool        hidePassword;
bool        valConfirm;

char        dateStampSignature[10];
Date        dateStamp;
dword       dateStampCrc;

char        extChat[81];
char        virScanCommand[61];
byte        virScanType;
char        virScanSemaphore[13];

byte        listColorTag;
byte        listColorFileName;
byte        listColorSize;
byte        listColorDate;
byte        listColorCounter;
byte        listColorDesc;
byte        listColorSeperator;
byte        listColorMissing;
bool        hideFileCounter;

bool        disableRIP;

char        extMultiChat[81];

byte        virScanFailedAction;
word        virScanFailedArea;

byte        promptColor;

bool        internalfsed;

char        extra[3];
};

const byte VIRSCAN_ACTION_NONE   = 0;
const byte VIRSCAN_ACTION_MOVE   = 1;
const byte VIRSCAN_ACTION_DELETE = 2;

struct FilesIdx
{
char name[13];
word area;
};

struct _AreaGroup
{
char        name[80];
word        level;
AccessFlags flags;
AccessFlags flagsNot;
byte        extra[10];
};

struct _FileArea
{
char name[80];        
char listpath[80];    
char filepath[80];    
word level;           
AccessFlags flags;    
bool cdrom;           
int maxfiles;         
int maxkb;            
bool notops;          
bool free;            
byte groups[4];       
bool allGroups;       
byte minAge;          
AccessFlags flagsNot; 
byte dateFormat;
byte extra[2];
};











const byte MSGBASE_HUDSON = 0;
const byte MSGBASE_SQUISH = 1;
const byte MSGBASE_SDM    = 2;
const byte MSGBASE_JAM    = 3;






























































struct _MsgArea
{
word areaNum;              
word hudsonBase;           
char name[81];             
byte msgType;              
byte msgKind;              
byte msgBaseType;          
char path[81];             
byte flags;                
word readLevel;            
AccessFlags readFlags;     
AccessFlags readFlagsNot;  
word writeLevel;           
AccessFlags writeFlags;    
AccessFlags writeFlagsNot; 
word sysopLevel;           
AccessFlags sysopFlags;    
AccessFlags sysopFlagsNot; 

char origin[62];           
word aka;                  

word rcvKillDays;          
word msgKillDays;          
word maxMsgs;              

char sysop[36];            
word replyBoard;           

char tag[61];              
char qwkname[13];          

byte groups[4];            
bool allGroups;            
byte minAge;               

byte extra[112] ;          
};


struct _OldModemConfig
{
unsigned baud;
int port;
int quiet;
int blanktime;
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
int forceanswer;
char extra2[4];
int delay;
char connect14400[40];
char initstring2[70];
char connect16800[40];
char connect28800[40];
char connect24000[40];
char connect64000[40];
int  ext_errlevel1;
int  ext_errlevel2;
byte extra[36];
};

const dword MODEM_LOCKED        = 0x00000001;
const dword MODEM_MANUAL_ANSWER = 0x00000002;


struct _ModemConfig
{
long  maxBps;
long  lockedBps;
dword flags;
int   port;
int   commandDelay;
int   answerDelay;
int   blankTime;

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

int   externalErrorLevel;

char  msgCon31200     [80];
char  msgCon33600     [80];
char  msgCon36000     [80];

char  msgConUser1     [80];
long  userConBps1;
char  msgConUser2     [80];
long  userConBps2;
char  msgConUser3     [80];
long  userConBps3;
char  msgConUser4     [80];
long  userConBps4;
char  msgConUser5     [80];
long  userConBps5;
char  msgConUser6     [80];
long  userConBps6;

byte  extra[920];
};


struct _TimeLog
{
int numdays;
Date lastdate;
long hours[24];
long days[7];
long weeks[53];
long totalcalls;
int  daysactive;
byte extra[100];
};

struct _AccessEvent
{
bool        hoursActive[48];
bool        daysActive[7];

word        minLevel;
AccessFlags flagsNeeded;

int         downloadPercent;
word        downloadPercent_ol;
AccessFlags downloadPercent_of;

int         downloadLimit;
word        downloadLimit_ol;
AccessFlags downloadLimit_of;

int         timePercent;
word        timePercent_ol;
AccessFlags timePercent_of;

int         timeLimit;
word        timeLimit_ol;
AccessFlags timeLimit_of;

bool        allowYell;
word        allowYell_ol;
AccessFlags allowYell_of;

byte        extra[106];   
};










struct _QbbsMsgHdr
{
int  msgnum;
int  prevmsg;
int  nextmsg;
int  tread;
word startrec;
int  numrecs;
int  destnet,destnode,orgnet,orgnode;
char destzone,orgzone;
int  cost;
byte msgattr,netattr,area;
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
bool avail;
word level;
AccessFlags flags;
char menuPath[61];
char txtPath[61];
char questPath[61];
char copyright[81];
byte attrib;
byte extra[500];
};

const byte LANG_PROMPT  = 0x01;
const byte LANG_NOCOLOR = 0x02;

struct _LanguageString
{
word len;               
word numHotkeys;        
byte color;             
byte highlight;         
byte promptcolor;       
byte flags;             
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

const dword MENU_RIP = 1;

const dword MENU_RIP_SHOWREMOTE = 1;
const dword MENU_RIP_HIDELOCAL  = 2;
const dword MENU_RIP_NO_RESET   = 4;
const dword MENU_PASSWORD       = 8;

struct _MenuFile
{
dword attr;   
char prompt[200];
byte color;
byte highlight;
char RIPname[9];
byte extra[100];
};

struct _MenuItem
{
dword attr;     
char text[160];
char data[160];
byte color;
byte hotKey;
word function;
char password[16];

AccessRecord access;

byte extra[50];
};


const dword PVTFILE_KEEP = 0x00000001uL;

struct _PrivateFile
{
Date date;
char fname  [80];
char to     [36];
char from   [36];
char desc   [80];

dword attr;

byte extra  [61];
};

String parse_lang(char *fmt , ...);

void getsyspath(char *syspath,char *argv0);
dword RA_CRC(char *s);
dword RaCrc(char *s);
dword JamCrc(char *s);


