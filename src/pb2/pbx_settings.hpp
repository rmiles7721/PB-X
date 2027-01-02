/*
 * pbx_settings.hpp - PB-X's own settings (PBX.INI)
 *
 * Settings ProBoard 2.x has no room for in CONFIG.PRO live in PBX.INI, a
 * text file in the system directory (or its DATA directory).  pbxcfg
 * edits it, pbxd and pbx read it.  Unknown sections and keys are kept
 * when the file is saved, so hand-made additions survive.
 *
 *   [Telnet]  Enabled, Port, Charset (Auto / UTF-8 / CP437)
 *   [Services] Run = <command>   (programs pbxd starts and stops, e.g. PPESERVER)
 *   [RLogin]  Enabled, Port
 *   [Nodes]   First, Count
 *   [Themes]  Theme = NAME (one line per language the login picker shows,
 *             in order); Ask = Yes/No; Prompt, Header (screen name)
 *   [Access]  see pbx_access (allow/deny lists)
 *   [Addons]  Load = NAME (ADDONS\NAME.DLL; see docs/ADDONS.md)
 *   [Telegram] TGRELAY add-on settings
 *   [NodeMsg] ChatKey, TelegramDoor, TelegramLevel: C under a node message (pbx_chatkey.hpp)
 *   [News]    pbxnews (Usenet gateway): general settings
 *   [News Server N] one news server each: Name, Server, Port, TLS, User,
 *             Password, ..., Area = n group flags
 */
#pragma once
#include <string>
#include <vector>

struct PbxSettings
{
   bool        telnetEnabled = true;
   int         telnetPort    = 23;
   int         charset       = 2;         // 0 CP437, 1 UTF-8, 2 Auto (find out)
   bool        rloginEnabled = false;
   int         rloginPort    = 513;
   std::string rloginTrusted;             // TrustedHosts: addresses that log in without a password
   int         firstNode     = 1;
   int         numNodes      = 4;

   std::vector<std::string> themes;       // language names (NAME.PBL), picker order
   bool        themeAsk      = true;      // show the picker at login
   std::string themeHeader;               // screen shown above the list
   std::string themePrompt;               // prompt (Mystic |xx colours)
   std::string themesFolder;              // PB-X: [Themes] Folder - every theme's folder is in here (pbx_themes.hpp)
   /* PB-X: the built-in theme picker before login (lightbar list + preview) */
   bool        themePicker   = false;     // [Themes] Picker = Built-in (else _LOGIN.PEX's list, if any)
   std::string themePreview  = "THEMEPRV";// preview screen in each theme's TXTFILES
   int         themeBar      = 0x07;      // list colour
   int         themeBarHigh  = 0x1F;      // the highlighted line
   int         themeListRow  = 5, themeListCol = 3, themeListWidth = 34;

   std::string path;                      // where it was read from / goes

   bool load(const char *sysPath);        // false: no file (defaults kept)
   bool save() const;

   /* raw access for sections PB-X doesn't model (e.g. [Access]) */
   std::string get(const char *section, const char *key, const char *def = "") const;
   /* a number; def when it is blank, no number or out of range.  For levels: with atoi a slip becomes 0, and that lets everybody in */
   int number(const char *section, const char *key, int def, int from, int to) const;
   std::vector<std::string> getAll(const char *section, const char *key) const;
   void set(const char *section, const char *key, const std::string& value);   /* kept on save */
   /* replace every "key = ..." line of a section with these values (one line each) */
   void setAll(const char *section, const char *key, const std::vector<std::string>& values);
   /* the section names in file order; take a section (header and lines) out */
   std::vector<std::string> sections() const;
   void removeSection(const char *section);
   /* the sections with other keys or values than in b, new and gone ones too */
   std::vector<std::string> differs(const PbxSettings& b) const;
   /* take one key out of a section (every line of it) */
   void remove(const char *section, const char *key);

private:
   struct Line { std::string section, key, value, raw; };
   std::vector<Line> lines;
};
