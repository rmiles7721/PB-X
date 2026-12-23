// PB-X: debug log for the stand-alone programs (pbxd, pbxtoss, pbxbink,
// pbxfreq, pbxmail, pbxnews).  PBX.INI [Debug] Log = <file>; each program
// writes <file>.<PROGRAM> (e.g. C:\PB\PBXDEBUG.PBXTOSS).  Off when the key
// is missing.  Never give it passwords.
#pragma once
void pbx_dbg_init(const char *sysDir, const char *program);   // sysDir: host path
bool pbx_dbg_on();
void pbx_dbg(const char *fmt, ...)
#ifdef __GNUC__
   __attribute__((format(printf, 1, 2)))
#endif
   ;
