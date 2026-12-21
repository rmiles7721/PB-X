/*
 * date2.cpp - ProBoard 2.x 3-byte Date and Time (PB-X compatibility layer)
 */
#include "tslib.hpp"

void
Date::set(int day,int month,int year)
{
   if(year >= 1900) year -= 1900;            /* 4-digit year     */
   else if(year < 0) year = 0;               /* 2-digit: 19xx    */

   if(year > 255) year = 255;                /* fits until 2155 */

   d[0] = (unsigned char)day;
   d[1] = (unsigned char)month;
   d[2] = (unsigned char)year;
}

void
Date::today()
{
   QDate q;
   q.today();
   *this = q;
}

QDate
Date::toQ() const
{
   QDate q;
   q.set(d[0],d[1],d[2] + 1900);
   return q;
}

void
Date::operator=(const QDate& q)
{
   set(q.day(),q.month(),q.year());
}

Date&
Date::operator=(long julian)
{
   QDate q;
   q = julian;
   *this = q;
   return *this;
}

int
Date::compare(const Date& o) const
{
   if(d[2] != o.d[2]) return d[2] - o.d[2];
   if(d[1] != o.d[1]) return d[1] - o.d[1];
   return d[0] - o.d[0];
}

void
Date::fileDate(WORD dos)
{
   set(dos & 0x1F,(dos >> 5) & 0x0F,((dos >> 9) & 0x7F) + 1980);
}

void
Time::now()
{
   QTime q;
   q.now();
   *this = q;
}

void
Time::operator=(long secs)
{
   secs %= 86400L;
   if(secs < 0) secs += 86400L;
   set(int(secs / 3600),int((secs / 60) % 60),int(secs % 60));
}

void
Time::fileTime(WORD dos)
{
   set((dos >> 11) & 0x1F,(dos >> 5) & 0x3F,(dos & 0x1F) * 2);
}
