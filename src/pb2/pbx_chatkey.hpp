/* pbx_chatkey.hpp - what C does under a node message (PBX.INI [NodeMsg]; docs/NODEMSG.md):
   ChatKey = Nothing (default), Page or Telegram.  Telegram only while the add-on
   TGRELAY is on a [Addons] Load line; without it C does nothing. */
#pragma once
#include <ctype.h>
#include <string>
#include "pbx_settings.hpp"

static inline bool pbx_telegram_addon(const PbxSettings& st)
{
   for(std::string l : st.getAll("Addons", "Load"))
   {
      for(char& c : l) c = c == ',' || c == ';' || c == '\t' ? ' ' : char(toupper((unsigned char)c));
      if((" " + l + " ").find(" TGRELAY ") != std::string::npos) return true;
   }
   return false;
}

enum PbxChatKey { PBX_CHAT_NOTHING, PBX_CHAT_PAGE, PBX_CHAT_TELEGRAM };

static inline PbxChatKey pbx_chat_key(const PbxSettings& st)
{
   std::string v = st.get("NodeMsg", "ChatKey", "Nothing");
   for(char& c : v) c = char(toupper((unsigned char)c));
   return v == "PAGE" ? PBX_CHAT_PAGE : v == "TELEGRAM" && pbx_telegram_addon(st) ? PBX_CHAT_TELEGRAM : PBX_CHAT_NOTHING;
}
