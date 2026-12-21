/*
 * tslib.hpp - ProBoard 2.x TSLIB interface (PB-X compatibility layer)
 *
 * ProBoard 2.x was written against an older TSLIB whose classes were
 * called String, Date, Time, File ...  ProBoard 3.0's TSLIB renamed them
 * QString, QDate, QTime, QFile ... and changed the size of dates.
 *
 * This header gives 2.x code its original names on top of the ported
 * 3.0 library.  Most classes are the same and are simply aliases; Date
 * and Time are separate classes because 2.x stores them in 3 bytes
 * (day, month, years-since-1900 / hour, minute, second), and that is
 * the format in ProBoard 2.x data files and in PEX memory.
 */
#ifndef PB2_TSLIB_HPP
#define PB2_TSLIB_HPP

#include "../lib/tslib/tslib.hpp"   /* ProBoard 3.0 TSLIB (Q* classes) */

/* 2.x basic types (16-bit DOS sizes made explicit) */
typedef uint8_t   byte;
typedef uint16_t  word;
typedef int16_t   sword;
typedef uint32_t  dword;
typedef int32_t   sdword;

typedef QString    String;
typedef QFileName  FileName;
typedef QFile      File;
typedef QTextFile  TextFile;
typedef QDirScan   DirScan;
typedef QBitArray  BitArray;
typedef QKeyStack  KeyStack;

template <class T> using LinkedList       = QLinkedList<T>;
template <class T> using LinkedListObject = QLinkedListObject<T>;

#ifndef min
template <class A, class B> inline A min(A a, B b) { return (a < A(b)) ? a : A(b); }
template <class A, class B> inline A max(A a, B b) { return (a > A(b)) ? a : A(b); }
#endif

/* ---- 2.x TSLIB functions and macros lost in recovery ---------------- */

/* Indices into a Date's bytes (d[DATE_DAY] ...) */
#define DATE_DAY   0
#define DATE_MONTH 1
#define DATE_YEAR  2

/* Turn a typed year (2 or 4 digits) into a 2.x year byte (years since
   1900).  2-digit years up to this year mean 20YY, later ones 19YY. */
int  NormalizeYear(int iYearVal);

/* PC speaker: no speaker in modern systems; kept as no-ops */
void sound(unsigned freq);
void nosound();
void stopsound();
void soundclick();

/* BIOS timer ticks (18.2 per second), as 2.x read them from 0040:006C */
dword clockticks();
inline dword clockdiff(dword prev) { return clockticks() - prev; }

/* Free bytes on a drive (1 = A:, 3 = C: ...; on Linux: current directory) */
long dos_getdiskfreespace(int drive);

/* DOS real-mode pointer helpers: pointers are already flat */
inline void *normalize_ptr(void *p) { return p; }

class Time;

#pragma pack(push,1)

/* ------------------------------------------------------------------ */
/* Date: 3 bytes - day (1-31), month (1-12), year - 1900 (0-255)       */
/* ------------------------------------------------------------------ */

class Date
   {
      unsigned char d[3];

   public:
      Date()                       { d[0] = d[1] = d[2] = 0; }
      Date(long julian)            { if(julian < 0) today(); else *this = julian; }  /* Date(TODAY) */
      Date(int day,int month,int year) { set(day,month,year); }
      Date(const QDate& q)         { *this = q; }

      /* Raw access, as 2.x code does: d[2] is the year - 1900 */
      unsigned char& operator[](int i)       { return d[i]; }
      unsigned char  operator[](int i) const { return d[i]; }

      operator unsigned char*()             { return d; }

      int day()   const { return d[0]; }
      int month() const { return d[1]; }
      int year()  const { return d[2] + 1900; }

      /* (year may be given as 2 digits, 1900-based, or 4 digits) */
      void set(int day,int month,int year);
      void operator()(int day,int month,int year) { set(day,month,year); }
      void today();

      bool ok() const      { return toQ().ok(); }
      bool leap() const    { return toQ().leap(); }
      int  dayNum() const  { return toQ().dayNum(); }
      int  weekDay() const { return toQ().weekDay(); }   /* 0 = Monday */
      int  weekNum() const { return toQ().weekNum(); }
      int  daysInMonth(int m = 0) const { return toQ().daysInMonth(m); }
      int  age(const Date& birth) const { QDate t = toQ(); return t.age(birth.toQ()); }

      QDate toQ() const;
      void  operator=(const QDate& q);
      Date& operator=(long julian);

      operator long() const { return long(toQ()); }    /* julian day number */

      void operator++()      { *this = long(*this) + 1; }
      void operator++(int)   { *this = long(*this) + 1; }
      void operator--()      { *this = long(*this) - 1; }
      void operator--(int)   { *this = long(*this) - 1; }
      void operator+=(int n) { *this = long(*this) + n; }
      void operator-=(int n) { *this = long(*this) - n; }
      int  operator-(const Date& o) const { return int(long(*this) - long(o)); }

      int operator==(const Date& o) const { return compare(o) == 0; }
      int operator!=(const Date& o) const { return compare(o) != 0; }
      int operator< (const Date& o) const { return compare(o) <  0; }
      int operator> (const Date& o) const { return compare(o) >  0; }
      int operator<=(const Date& o) const { return compare(o) <= 0; }
      int operator>=(const Date& o) const { return compare(o) >= 0; }

      String format(const char *fmt) const { return toQ().format(fmt); }

      void fileDate(WORD dosdate);       /* from a DOS packed date */

   private:
      int compare(const Date& o) const;
   };

/* ------------------------------------------------------------------ */
/* Time: 3 bytes - hour, minute, second                                */
/* ------------------------------------------------------------------ */

class Time
   {
      unsigned char t[3];

   public:
      Time()                    { t[0] = t[1] = t[2] = 0; }
      Time(int)                 { now(); }                  /* Time(NOW) */
      Time(int h,int m,int s)   { set(h,m,s); }
      Time(const QTime& q)      { *this = q; }

      unsigned char& operator[](int i)       { return t[i]; }
      unsigned char  operator[](int i) const { return t[i]; }

      operator unsigned char*()             { return t; }

      int hour()    const { return t[0]; }
      int minute()  const { return t[1]; }
      int seconds() const { return t[2]; }

      void set(int h,int m,int s) { t[0] = (unsigned char)h; t[1] = (unsigned char)m; t[2] = (unsigned char)s; }
      void operator()(int h,int m,int s) { set(h,m,s); }
      void now();

      QTime toQ() const { return QTime(t[0],t[1],t[2]); }
      void  operator=(const QTime& q) { set(q.hour(),q.minute(),q.seconds()); }

      operator long() const { return t[0] * 3600L + t[1] * 60L + t[2]; }  /* seconds */
      void operator=(long secs);

      long operator-(const Time& o) const { return long(*this) - long(o); }
      void operator+=(const Time& o) { *this = long(*this) + long(o); }
      void operator-=(const Time& o) { *this = long(*this) - long(o); }

      int operator==(const Time& o) const { return long(*this) == long(o); }
      int operator!=(const Time& o) const { return long(*this) != long(o); }
      int operator< (const Time& o) const { return long(*this) <  long(o); }
      int operator> (const Time& o) const { return long(*this) >  long(o); }
      int operator<=(const Time& o) const { return long(*this) <= long(o); }
      int operator>=(const Time& o) const { return long(*this) >= long(o); }

      String format(const char *fmt) const { return toQ().format(fmt); }

      void fileTime(WORD dostime);       /* from a DOS packed time */
   };

#pragma pack(pop)

static_assert(sizeof(Date) == 3, "2.x Date must be 3 bytes");
static_assert(sizeof(Time) == 3, "2.x Time must be 3 bytes");

/* TSLIB 2.x included DynamicArrayFile after the rest */
#include "dynafile.hpp"

#endif /* PB2_TSLIB_HPP */
