/*
 * pbx_mrctext.hpp - PB-X: text for the Multi Relay Chat network.
 *
 * MRC takes printable ASCII only, and '~' ends a field.  A CP437 letter can
 * stop other boards' clients, which read UTF-8: accented letters lose the accent.
 */
#pragma once
#include <string>
inline std::string mrc_ascii(const std::string& s)
{
   static const char plain[] = "CueaaaaceeeiiiAAEaAooouuyOUcLYPfaiounN";     /* CP437 128-165 */
   std::string o;
   for(unsigned char c : s)
      if(c >= 128) o += c < 128 + sizeof plain - 1 ? plain[c - 128] : c == 225 ? 's' : '?';
      else if(c >= 32 && c < 126) o += char(c);
   return o;
}
