/*
 * pbx_addon.h - PB-X add-on interface (loadable DLL / .so add-ons)
 *
 * An add-on is a shared library (NAME.DLL on Windows, NAME.so on Linux) in
 * the ADDONS folder of the ProBoard system directory.  PB-X loads the ones
 * PBX.INI names:
 *
 *     [Addons]
 *     Load = TGRELAY            (one name per line, or several on a line)
 *
 * Both programs load them:
 *   - pbxd (the server/monitor) calls start() once, so an add-on can run
 *     a background service on its own threads, and stop() when it ends.
 *   - every node (pbx) calls event() for things that happen on the node
 *     ("logon", "logoff"), and run() when a menu item asks for it:
 *     ProBoard menu function 60 (Run SDK file) with data "NAME args" runs
 *     NAME.PEX as always; when there is no NAME.PEX, add-on NAME's run()
 *     gets "args".
 *
 * An add-on that only has run() needs no Load line: PB-X loads it when a menu
 * item runs it and unloads it right after (load(), run(), unload()), so keep
 * nothing in memory between runs.  One with event() or start() must be on a
 * Load line.  [Addons] LoadOnUse = No turns this off.
 *
 * The interface is plain C so add-ons can be written in C, C++, Pascal,
 * Rust and so on, and keep working when PB-X is rebuilt.  The add-on
 * exports ONE function:
 *
 *     PBX_ADDON_EXPORT const PbxAddon *pbx_addon_entry(void);
 *
 * Rules:
 *   - Check host->api >= the version you need; new functions are only
 *     ever added at the END of PbxHost (check host->size before using
 *     a later one).  Fill PbxAddon's api and size with PBX_ADDON_API and
 *     sizeof(PbxAddon).  Leave any function you don't need NULL.
 *   - event() and run() are called on the node's main thread; don't hold
 *     it up for long (do network work on your own thread).  unload() is
 *     called last: finish or end your threads there.
 *   - Strings are 8-bit, as ProBoard's: names and text the caller sees are
 *     CP437; text in settings files is what the sysop typed.
 *   - Caller functions (write, get_key, get_line, user_*) are NULL in pbxd
 *     and outside a node.
 *
 * This file is part of PB-X (GPLv3).  As an interface it may also be used
 * by add-ons under any licence.
 */
#ifndef PBX_ADDON_H
#define PBX_ADDON_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PBX_ADDON_API 1

#ifdef _WIN32
#  define PBX_ADDON_EXPORT __declspec(dllexport)
#  define PBX_ADDON_CALL   __cdecl
#else
#  define PBX_ADDON_EXPORT __attribute__((visibility("default")))
#  define PBX_ADDON_CALL
#endif

/* a message area, for area_get() */
typedef struct PbxArea
{
   unsigned    size;             /* the add-on fills in sizeof(PbxArea) before the call */
   int         number;
   char        name[84];
   int         kind;             /* 0 local, 1 netmail, 2 echomail */
   int         can_read, can_write;   /* this caller may */
   int         selected;         /* the caller has it in the new scan, or must read it */
   int         handles;          /* 1: posts go out under the caller's handle */
   int         private_only, private_allowed;
   long        high;             /* the last message's number */
   long        last_read;        /* the caller's */
} PbxArea;

/* a message, for msg_read() and msg_post().  Text: lines end in CR LF.  From
   msg_read() it is the host's, and stays until the next msg_read(). */
typedef struct PbxMsg
{
   unsigned    size;             /* the add-on fills in sizeof(PbxMsg) before the call */
   int         area;
   long        number;
   char        from[84], to[84], subject[132];
   int         year, month, day, hour, minute;
   int         is_private;
   const char *text;
} PbxMsg;

typedef struct PbxHost
{
   unsigned    api;              /* PBX_ADDON_API of the host */
   unsigned    size;             /* sizeof(PbxHost) of the host */
   const char *sys_dir;          /* ProBoard system folder (host path, ends in \ or /) */
   const char *data_dir;         /* folder with PBX.INI (DATA\ if there is one, else sys_dir) */
   const char *addon_dir;        /* the ADDONS folder (ends in \ or /) */
   int         node;             /* node number; 0 in pbxd */
   const char *program;          /* "pbxd" or "pbx" */

   /* write a line to the program's log (PROBOARD.LOG on a node, the
      monitor's log in pbxd) */
   void (PBX_ADDON_CALL *log)(const char *text);

   /* a PBX.INI value: copies it to out (size bytes, always 0-ended) and
      returns its length, or -1 if PBX.INI doesn't have it */
   int  (PBX_ADDON_CALL *setting)(const char *section, const char *key, char *out, int size);

   /* ---- the caller (nodes only, else NULL) ---------------------------- */

   /* send text to the caller, through ProBoard: ProBoard colour codes and
      Mystic |00-|23 colours work, "\n" is a new line */
   void (PBX_ADDON_CALL *write)(const char *text);

   /* wait up to wait_ms (0 = just look, -1 = forever) for a key; returns
      the key (0-255), -1 if none came, -2 if the caller has gone */
   int  (PBX_ADDON_CALL *get_key)(int wait_ms);

   /* read a line with echo (max size-1 characters); returns its length,
      or -2 if the caller has gone */
   int  (PBX_ADDON_CALL *get_line)(char *buf, int size);

   /* the user logged in on this node (0-ended, may be "" before login) */
   int  (PBX_ADDON_CALL *user_name)(char *out, int size);
   int  (PBX_ADDON_CALL *user_level)(void);

   /* ---- since 24 Dec 2026: only when host->size >= sizeof(PbxHost), or up
      to the one you use; also nodes only -------------------------------- */

   /* the user's record in USERS.BBS / USERSPB.BBS (0 = the first), -1 before login */
   int  (PBX_ADDON_CALL *user_record)(void);

   /* the caller's theme (language file name, e.g. "OZ"); returns its length */
   int  (PBX_ADDON_CALL *user_theme)(char *out, int size);

   /* the caller's screen; returns 1 = ANSI, +2 = Avatar, +4 = RIP */
   int  (PBX_ADDON_CALL *user_screen)(int *columns, int *rows);

   /* run a menu function as a menu item does: 5 = show a screen, 32 =
      download, 77 = telnet out, 78 = rlogin out ... (docs/MENUKEYS.md).
      0 = done, -1 = no such function, -2 = the caller has gone */
   int  (PBX_ADDON_CALL *run_function)(int function, const char *data);

   /* send one file to the caller (they pick the protocol) */
   int  (PBX_ADDON_CALL *send_file)(const char *path);

   /* what the others see this caller doing in who's online (26 characters),
      e.g. "Away from keyboard!"; "" = what it was before.  Nothing is shown of
      an invisible caller.  Returns 0 */
   int  (PBX_ADDON_CALL *set_status)(const char *text);

   /* ---- since 26 Dec 2026 (PBX_HOST_HAS(host, name)); also nodes only --- */

   /* show language prompt `number` (docs/PROMPTS.md) with its fields |&1.. filled
      in; 0, or -2: the caller has gone.  prompt(6, NULL, 0) = "press Enter",
      and waits for it */
   int  (PBX_ADDON_CALL *prompt)(int number, const char *const *fields, int count);

   /* ProBoard's own Yes/No question after what was written: 1 yes, 0 no, -2 gone */
   int  (PBX_ADDON_CALL *ask)(int def);

   /* the board: "bbsname", "location", "sysop", "qwkid", "version", "nodedir"
      (this node's folder, ends in \ or /).  Returns the length, -1 = unknown */
   int  (PBX_ADDON_CALL *config)(const char *what, char *out, int size);

   /* the caller: "name", "alias", "city".  Length, or -1 */
   int  (PBX_ADDON_CALL *user_text)(const char *what, char *out, int size);

   /* a number of the caller's: "timeleft" (minutes; setting it counts for the
      rest of the day), "kbtoday", "kbleft" (get only), "banktime", "bankkb" and
      "banktimein", "banktimeout", "bankkbin", "bankkbout" (moved today),
      "bankdate" (yyyymmdd), "posts", "qwkmax", "qwkareamax", "qwke".
      0, or -1 = no such number / it can't be set */
   int  (PBX_ADDON_CALL *user_get)(const char *what, long *value);
   int  (PBX_ADDON_CALL *user_set)(const char *what, long value);

   /* bytes to and from the caller's screen as they are, for a connection to
      somewhere else.  link_read waits up to wait_ms; bytes, 0 = none, -2 = gone */
   int  (PBX_ADDON_CALL *link_write)(const char *data, int size);
   int  (PBX_ADDON_CALL *link_read)(char *data, int size, int wait_ms);

   /* message areas: numbers 1 .. area_count(); area_get: 0, -1 = no such area.
      msg_read: 0, -1 = no such message, or not for this caller.  msg_post:
      posts as this caller (from is ignored); its number, or -1 */
   int  (PBX_ADDON_CALL *area_count)(void);
   int  (PBX_ADDON_CALL *area_get)(int area, PbxArea *out);
   int  (PBX_ADDON_CALL *set_last_read)(int area, long number);
   int  (PBX_ADDON_CALL *msg_read)(int area, long number, PbxMsg *out);
   long (PBX_ADDON_CALL *msg_post)(const PbxMsg *msg);
} PbxHost;

/* does this PB-X have host function NAME?  (it may be older than the add-on) */
#define PBX_HOST_HAS(host, name) \
   ((host)->size >= offsetof(PbxHost, name) + sizeof((host)->name) && (host)->name != 0)

typedef struct PbxAddon
{
   unsigned    api;              /* PBX_ADDON_API the add-on was built for */
   unsigned    size;             /* sizeof(PbxAddon) */
   const char *name;             /* short name (normally the file name) */
   const char *version;
   const char *description;

   /* called once after loading; return 0, or not 0 to be unloaded */
   int  (PBX_ADDON_CALL *load)(const PbxHost *host);
   /* called once before unloading (end your threads here) */
   void (PBX_ADDON_CALL *unload)(void);

   /* pbxd only: start / stop a background service */
   int  (PBX_ADDON_CALL *start)(void);
   void (PBX_ADDON_CALL *stop)(void);

   /* nodes: something happened.  "logon" / "logoff": arg = the
      user's real name: for anything others see, use user_text("alias") */
   void (PBX_ADDON_CALL *event)(const char *name, const char *arg);

   /* nodes: menu function 60 "NAME args" (no NAME.PEX); returns the
      errorlevel-like result (0 = fine) */
   int  (PBX_ADDON_CALL *run)(const char *args);
} PbxAddon;

typedef const PbxAddon *(PBX_ADDON_CALL *PbxAddonEntry)(void);

#ifdef __cplusplus
}
#endif
#endif
