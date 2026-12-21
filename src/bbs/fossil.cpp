/*
 * fossil.cpp - PB-X: the FOSSIL driver calls 2.22's io.cpp makes
 *
 * ProBoard talked to the modem through a FOSSIL driver (FOSSIL.ASM,
 * INT 14h).  PB-X has no serial port: the "port" is the caller's
 * connection, pbx_session_console (a telnet socket, a console window,
 * the PEX test runner ...).  Baud rates, flow control and DTR mean
 * nothing there; DTR off (hang-up) drops the carrier.
 */
#include <string>

#include "proboard.hpp"
#include "fossil.hpp"
#include "session.hpp"

static bool dtrDropped = false;

extern "C" {

FOS_STATUS
fos_status(int)
{
   FOS_STATUS s = FSTAT_BUFEMPTY | FSTAT_NOTFULL;
   if(pbx_session_console && !dtrDropped)
   {
      if(pbx_session_console->carrier())  s |= FSTAT_CARRIER;
      if(pbx_session_console->keyReady()) s |= FSTAT_AVAIL;
   }
   return s;
}

FOS_STATUS fos_setbps(int port, byte)          { return fos_status(port); }
void       fos_init(int)                       { dtrDropped = false; }
void       fos_deinit(int)                     { if(pbx_session_console) pbx_session_console->flush(); }
void       fos_setdtr(int, char dtr)           { dtrDropped = !dtr; }
void       fos_purgeoutput(int)                {}
void       fos_purgeinput(int)                 {}
void       fos_flowctl(int, byte)              {}
byte       fos_break(int, bool)                { return 0; }

FOS_STATUS
fos_send(int port, byte ch)
{
   if(pbx_session_console) pbx_session_console->out(std::string(1, char(ch)));
   return fos_status(port);
}

bool
fos_sendnw(int port, byte ch)
{
   fos_send(port, ch);
   return TRUE;
}

word
fos_sendblock(int, byte *buf, word size)
{
   if(pbx_session_console && size)
   {
      pbx_session_console->out(std::string((char *)buf, size));
      pbx_session_console->flush();
   }
   return size;
}

int
fos_getchnw(int)
{
   if(!pbx_session_console || !pbx_session_console->keyReady()) return -1;
   return pbx_session_console->readKey();
}

byte
fos_getch(int)
{
   int c = pbx_session_console ? pbx_session_console->readKey() : -1;
   return c < 0 ? 0 : byte(c);
}

word
fos_readblock(int port, byte *buf, word size)
{
   word n = 0;
   while(n < size)
   {
      int c = fos_getchnw(port);
      if(c < 0) break;
      buf[n++] = byte(c);
   }
   return n;
}

} // extern "C"
