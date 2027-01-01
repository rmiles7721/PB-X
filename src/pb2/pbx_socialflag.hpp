/*
 * pbx_socialflag.hpp - PB-X: who may use the board's social media (docs/EMAILVAL.md)
 *
 * PBX.INI [Login]
 *   AskSocial    = No    Yes: callers with a verified address are asked once, and
 *                        only who said yes may use it.  No: nobody needs the flag
 *   SocialFlag   = S     the access flag a yes sets, for menus and areas
 *   VerifiedFlag = V     the access flag of a verified email address
 *
 * That the question was answered is PBXU_SOCIALASKED in the user's record.
 */
#pragma once
#include <string>
#include "pb_lib.hpp"
#include "pbx_settings.hpp"

/* flag 1..26; a blank or anything but one letter is the default, never "no flag" */
inline int
pbx_letter_flag(const PbxSettings& st, const char *key, char def)
{
   std::string v = st.get("Login", key, "");
   while(!v.empty() && v.back() == ' ') v.pop_back();
   const char c = v.size() == 1 ? char(v[0] & ~0x20) : def;
   return (c >= 'A' && c <= 'Z' ? c : def) - 'A' + 1;
}
inline int pbx_verified_flag(const PbxSettings& st) { return pbx_letter_flag(st, "VerifiedFlag", 'V'); }

/* 0: the same letter as the verified flag, which would say yes for everybody: then nobody has it */
inline int
pbx_social_flag(const PbxSettings& st)
{
   const int f = pbx_letter_flag(st, "SocialFlag", 'S');
   return f == pbx_verified_flag(st) ? 0 : f;
}

inline bool
pbx_social_asks(const PbxSettings& st)
{
   const std::string v = st.get("Login", "AskSocial", "No");
   return !v.empty() && std::string("YyTt1").find(v[0]) != std::string::npos;
}

inline bool pbx_has_social(const PbxSettings& st, AccessFlags flags) { const int f = pbx_social_flag(st); return f && flags.getflag(f); }
/* may use it, and may be named in a post */
inline bool pbx_social_allowed(const PbxSettings& st, AccessFlags flags) { return !pbx_social_asks(st) || pbx_has_social(st, flags); }

/* the address is verified, or not any more: then the yes goes too, and is asked for again after the next time */
template<class U> inline void
pbx_mark_verified(const PbxSettings& st, U& u, bool on)
{
   u.setPbxFlag(PBXU_VERIFIED, on);
   if(on) { u.aFlags.setflag(pbx_verified_flag(st)); return; }
   u.aFlags.clearflag(pbx_verified_flag(st));
   if(const int f = pbx_social_flag(st)) u.aFlags.clearflag(f);
   u.setPbxFlag(PBXU_SOCIALASKED, false);
}
template<class U> inline void
pbx_set_social(const PbxSettings& st, U& u, bool on)
{
   u.setPbxFlag(PBXU_SOCIALASKED, true);
   if(const int f = pbx_social_flag(st)) { if(on) u.aFlags.setflag(f); else u.aFlags.clearflag(f); }
}
