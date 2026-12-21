

























typedef unsigned char  byte;
typedef unsigned short word;
typedef          short sword;
typedef unsigned long  dword;
typedef          long  sdword;
typedef unsigned char  bool;





















































class String;

const bool TRUE  = 1;
const bool FALSE = 0;





















inline bool
TESTBIT(word val,int bit)
{
return (bool)!!(val & (1<<bit));
}

inline bool
TESTBIT(int val,int bit)
{
return (bool)!!(val & (1<<bit));
}

inline bool
TESTBIT(dword val,int bit)
{
return (bool)!!(val & (1L<<bit));
}

inline bool
TESTBIT(long val,int bit)
{
return (bool)!!(val & (1L<<bit));
}

inline void
SETBIT(word& val,int bit)
{
val |= word(1<<bit);
}

inline void
SETBIT(int& val,int bit)
{
val |= int(1<<bit);
}

inline void
SETBIT(dword& val,int bit)
{
val |= dword(1L<<bit);
}

inline void
SETBIT(long& val,int bit)
{
val |= long(1L<<bit);
}

inline void
CLEARBIT(word& val,int bit)
{
val &= word(~(1<<bit));
}

inline void
CLEARBIT(int& val,int bit)
{
val &= ~(1<<bit);
}

inline void
CLEARBIT(dword& val,int bit)
{
val &= ~(1L<<bit);
}

inline void
CLEARBIT(long& val,int bit)
{
val &= ~(1L<<bit);
}















word crc(const char *);
word crc(const void *,unsigned);
word upcrc(const char *);



dword crc32   (const char *);
dword upcrc32 (const char *);
dword crc32   (const void *,unsigned);

void  sound(word freq);
void  stopsound();
void  soundclick();

extern "C"
{


const seek_set           = 0;
const seek_cur           = 1;
const seek_end           = 2;
}


bool get_ini_var(const char *fname,const char *varname,char *var,int max );
bool set_ini_var(const char *fname,const char *varname,const char *var);


bool   ts_MakeFullDir(char *dir);                      
bool   ts_DirExists(char *dir);                        
long   ts_CopyFile(char *from,char *to,int bufsize);   
String ts_ResolveDir(char *dir);                       
bool   ts_IsFullPath(char *s);                         
void   ts_MakeInputPath(String& s);                    
void   ts_MakeInputPath(char *s);                      
bool   ts_SyncFileDate(char *fnSource,char *fn);       






int NormalizeYear( int iYearVal );





void append_backspace(char *);
void strip_linefeed(char *);
void strip_trailing(char *);
void strip_leading(char *);
void strip_all(char *);

void c2pas(char *);
void pas2c(char *);




void sleep_clock();








inline long
dos_getdiskfreespace(int drive)
{
struct dfree fr;

getdfree(drive, &fr);

if(fr.df_sclus == (unsigned)-1)
return 0L;

return  long(fr.df_avail)
* long(fr.df_bsec)
* long(fr.df_sclus);
}



inline dword
clockticks()
{
return *((dword __far *)0x46C);
}

inline dword
clockdiff(dword prev)
{
return clockticks() - prev;
}


class String
{
public:
enum justification { left , right , centered };

private:
void adjustSize();
void adjustSize(int l);

int size;

protected:
char *s;

public:
String();
String(const String&);
String(const char *);
String(const char,int len=1);
~String();
void  clear();
char& operator[](int i)
{
return s[i];
}
operator char*() const
{
return s;
}

void operator=(const char*);
void operator=(const String&);
void operator=(char);
void operator=(int);
void operator=(long);
void operator+=(const String&);
void operator+=(const char *);
void operator+=(char);

int operator==(const char *str) const;
int operator==(const String& str) const;
int operator!=(const char *str) const;
int operator!=(const String& str) const;

String& operator<<(const String&);
String& operator<<(const char *);
String& operator<<(char);
String& operator<<(int);
String& operator<<(long);

int replace(const char *s,const char *r,bool = FALSE,int max_count = 0);
int find(const char *s,bool = FALSE) const;   

int fuzzySearch(const char *pattern , int degree = 75); 

String sub(int pos,int l) const;

void del(int pos,int len);              
void insert(int pos,const char *str);   

char lastChar() const;
char firstChar() const { return *s; }

void delFirst(char = '\0');
void delLast(char = '\0');

int len() const;
word crc() const;
word upcrc() const;

void upperCase();
void lowerCase();
void mixedCase();

void ltrim();
void rtrim();
void  trim();

friend String operator+(const String&,const String&);
friend String operator+(const String&,const char * );
friend String operator+(const char * ,const String&);

void justify(justification , int len = 0);
};


















class Date
{
char _d ,
_m ,
_y ;

int compare(const Date&) const;
void  parse_key(String&) const;

static char *weekdays[7];
static char *s_weekdays[7];
static char *l_weekdays[7];
static char *months[12];
static char *l_months[12];

public:
Date();                   
Date(long);               
Date(int,int,int);        
Date(const Date&);

void operator=( const Date& );

void operator()(int day,int month,int year) 
{
set(day,month,year);
}

char& operator[](int i);  

int day() const           
{
return _d;
}
int month() const         
{
return _m;
}
int year() const          
{
return _y;
}

bool ok() const;           

int dayNum() const;       
int weekDay() const;      
int weekNum() const;      
int daysInMonth(int = 0) const; 
int daysInYear(int = 0) const;  
int weeksInYear(int = 0) const; 

int age(const Date& birthdate);

operator long() const;    
Date& operator=(long);    

void operator++()
{
(*this) = long(*this) + 1;
}
void operator++(int)
{
operator++();
}
void operator--()
{
(*this) = long(*this) - 1;
}
void operator--(int)
{
operator--();
}
void operator+=(int n)
{
(*this) = long(*this) + n;
}
void operator-=(int n)
{
(*this) = long(*this) - n;
}

void set(int,int,int);    
void today();             

int operator<(const Date&) const;     
int operator>(const Date&) const;     
int operator==(const Date&) const;    
int operator!=(const Date&) const;    
int operator<=(const Date&) const;    
int operator>=(const Date&) const;    

int operator-(const Date&) const;     

bool leap()               const;

String format(const char *fmt) const;

void fileDate(word);  
};




class Time
{
char _h ,
_m ,
_s ;

void Time::parse_key(String& key) const;
public:

Time();
Time(int)
{
now();
}
Time(int h,int m,int s)
{
set(h,m,s);
}

Time(const Time&);

void operator=(const Time&);

void operator()(int h,int m,int s)
{
set(h,m,s);
}

char& operator[](int i);

int hour() const
{
return _h;
}
int minute() const
{
return _m;
}
int seconds() const
{
return _s;
}

operator long() const;

long operator-(const Time& t) const;

void operator-=(const Time&);
void operator+=(const Time&);
void operator=(long);

void set(int h,int m,int s);     
void now();                      

String format(const char *) const;

void fileTime(word);

int operator<(const Time&)  const;   
int operator>(const Time&)  const;   
int operator==(const Time&) const;   
int operator!=(const Time&) const;   
int operator<=(const Time&) const;   
int operator>=(const Time&) const;   
};




class FileName : public String
{
public:
FileName() : String() {}
FileName(const char *p,const char *f=0,const char *e=0);
void operator()(const char *p);
void operator()(const char *p,const char *f);
void operator()(const char *p,const char *f,const char *e);
void appendBS();
void stripPath();
void stripExt();
void stripName();
void changeExt(const char *ext);
void changePath(const char *path);
void operator=(const char*);
void operator=(const FileName&);
void operator=(char);
void operator=(int);
void operator=(long);
void fit(int size);
};

const DIR_NORMAL = 0x00;
const DIR_RDONLY = 0x01;
const DIR_HIDDEN = 0x02;
const DIR_SYSTEM = 0x04;
const DIR_LABEL  = 0x08;
const DIR_DIREC  = 0x10;
const DIR_ARCH   = 0x20;

class DirScan
{
void *data;
int ok;
public:

DirScan();
DirScan(const char *wildcard,int attr);
DirScan(const char *wildcard);
~DirScan();

int first(const char *fname,int attr);           
int first(const char *fname);                    
int next();                                
int operator++()    { return next(); }     
int operator++(int) { return next(); }     

operator int() const
{
return ok;
}

char *name() const;
Date date()  const;
Time time()  const;
long size()  const;
int flags()  const;

operator char*() const  { return name(); }
operator Date()  const  { return date(); }
operator Time()  const  { return time(); }
};




const word fmode_read     = 0x000;  
const word fmode_write    = 0x001;  
const word fmode_rw       = 0x002;  

const word fmode_create   = 0x004;  

const word fmode_excl     = 0x010;  
const word fmode_denywr   = 0x020;  
const word fmode_denyrd   = 0x030;  
const word fmode_shared   = 0x040;  

const word fmode_text     = 0x100;  
const word fmode_copen    = 0x200;  
const word fmode_buffered = 0x400;  
const word fmode_append   = 0x800;  

const word file_error_ok       = 0;    
const word file_error_nofile   = 2;    
const word file_error_nopath   = 3;    
const word file_error_numfiles = 4;    
const word file_error_noaccess = 5;    
const word file_error_badfh    = 6;    

class File
{



int   fh;             
byte *buffer;         
byte *bufPtr;         
word  bufSize;        
word  bytesInBuf;     
long  bufPos;         
word  mode;           
byte  lastAction;     
bool  atEof;          
word  errorCode;      

void clearError()
{
atEof     = FALSE;
errorCode = FALSE;
}
void init();
bool buffered() const
{
return (bool)!!(mode & fmode_buffered);
}
bool textMode() const
{
return (bool)!!(mode & fmode_text);
}
bool fillBuffer();

public:
File(const char *fname,word mode = fmode_read,word bufsize = 0);
File()
{
init();
}
~File()
{
close();
}
bool open(const char *fname,word mode = fmode_read,word bufsize = 0);
void close();
bool eof() const
{
return atEof;
}
word error() const
{
return errorCode;
}
void enableBuffer();
void disableBuffer();
word read(void *p,word size);
word write(const void *p,word size);
long seek(long pos,int mode = seek_set);
int  readByte();
bool writeByte(byte c);
bool readLine(char *s,int max );
String readLine();

File& operator<<(const char *);
File& operator<<(int);
File& operator<<(word);
File& operator<<(long);
File& operator<<(dword);
File& operator<<(char);
File& operator<<(const String& s) { return operator<<((char *)s); }

File& operator>>(char&);
File& operator>>(int&);
File& operator>>(word&);
File& operator>>(long&);
File& operator>>(dword&);
File& operator>>(String& s) { s = readLine(); return *this; }

bool printf(const char *fmt,...);
long pos();
long len();
void cut();
void rewind()
{
seek(0);
}
bool opened() const
{
return bool(fh>0);
}

bool lock(long pos,long len);
bool unlock(long pos,long len);
void flush();



int   dosHandle() { return fh;    }

};













class TextFile : public File
{
public:
TextFile()
{
}
TextFile(const char *fname , word mode = fmode_read , word bufsize=512)
: File(fname , mode | fmode_text , bufsize)
{
}
bool open(const char *fname , word mode = fmode_read , word bufsize=512)
{
return File::open(fname , mode | fmode_text , bufsize);
}
};

class BitArray
{
long start;
word *array;
public:
BitArray(long size,long s = 0);
~BitArray();
bool operator[](long i) const;
void set(long i);
void clear(long i);
};

const byte LOGSTYLE_NORMAL = 0;

class LogFile
{
FileName name;
byte     logStyle;
public:
LogFile();
~LogFile();

bool open(const char *fn , byte style = LOGSTYLE_NORMAL);
bool write(const char *str,...);
};

char *form(const char * ...);







inline void __far *
normalize_ptr(void __far *p)
{
word seg = ( (unsigned )( void __seg * )( void __far * )( p ));
word off = ( (unsigned )( p ));

return (void __far *) ( (void __seg * )( seg + (off>>4) ) +( void __near * )( off & 0xF ));
}
