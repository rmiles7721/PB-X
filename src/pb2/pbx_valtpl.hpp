/*
 * pbx_valtpl.hpp - PB-X: a validation template (TEMPLATE.PB, pbxcfg "Validate
 * Template Editor") applied to a user: Alt-V in the user editor, and the
 * template with "Email confirmed" when a caller confirms the email address.
 */
#ifndef PBX_VALTPL_HPP
#define PBX_VALTPL_HPP
#include <cstdint>
#include <cstring>

struct pbx_valtpl          /* as template_data (procfg/include/template.hpp) */
{
   char     desc[61], comment[81], valMsg[9];
   uint16_t secLevel, subscribe, expLevel, tbTime, tbKbyte, netCredit;
   int16_t  logLevel;
   uint8_t  hidden, noTops, atten, noKill, ignDld;     /* 0 no, 1 yes, 2 leave as it is */
   uint8_t  deleted;
   uint8_t  onEmail;       /* PB-X: for callers who confirm their email address */
   char     reserved[98];
   uint32_t valFlagsOn, valFlagsOff, expFlagsOn, expFlagsOff;
};

/* everything but the dates and the comment */
template<class U> void
pbx_valtpl_apply(U& u, const pbx_valtpl& t)
{
   if(t.secLevel) u.level = t.secLevel;
   if(t.expLevel) u.expLevel = t.expLevel;
   if(t.tbTime)   u.tbTimeBalance += t.tbTime;
   if(t.tbKbyte)  u.tbKbBalance   += t.tbKbyte;
   if(t.logLevel >= 0 && t.logLevel <= 3) u.logLevel = t.logLevel;
   struct { uint8_t how; uint32_t bit; } f[] = {
      { t.hidden, UFLAG_HIDDEN }, { t.noTops, UFLAG_NOTOPS }, { t.atten, UFLAG_ATTEN }, { t.noKill, UFLAG_NOKILL }, { t.ignDld, UFLAG_IGNORE } };
   for(auto& x : f)
   {
      if(x.how == 0) u.uFlags &= ~x.bit;
      if(x.how == 1) u.uFlags |= x.bit;
   }
   u.aFlags = (dword(u.aFlags) | t.valFlagsOn) & ~t.valFlagsOff;
   u.expFlagsOn  = t.expFlagsOn;
   u.expFlagsOff = t.expFlagsOff;
}
#endif
