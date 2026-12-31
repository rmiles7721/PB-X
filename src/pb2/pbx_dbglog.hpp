// PB-X: the log of every program (pbx, pbxd, pbxcfg, pbxmail, pbxtoss,
// pbxbink, pbxfreq, pbxnews, pbxdos ...).  docs/LOGGING.md.
//
// PBX.INI [Logging]
//   Level     = Off / Error / Warning / Normal / Verbose / Debug  (Normal)
//   PBXMAIL   = Debug          one program's own level (empty = Level)
//   Folder    = LOGS           in the system folder, or a full path
//   Format    = JSON / Text    JSON: one object a line
//   MaxSizeKB = 5120, Keep = 5 a full file becomes <name>.1, .2 ...
// Every program also takes  --log=<level>  for one run.
//
// PBX.INI [Debug] Log = <file> (the older debug log) still works: plain
// text, everything, in <file>.<PROGRAM>.
//
// Never give any of it a password ("pass=..." is cut out anyway).
#pragma once
#include <string>
enum { PBXL_OFF = 0, PBXL_ERROR, PBXL_WARNING, PBXL_NORMAL, PBXL_VERBOSE, PBXL_DEBUG };

void pbx_log_args(int& argc, char **argv);                    // takes --log=<level> out of the command line
void pbx_dbg_init(const char *sysDir, const char *program, const char *oldSuffix = nullptr);
void pbx_log_reload(const char *sysDir);                      // the settings changed: level, format, folder as they are now
void pbx_log_from_env(const char *program);                   // a program that knows no system folder (pbxdos): what pbx told it
void pbx_log_env();                                           // tells the programs started from here
void pbx_log_field(const char *key, const char *value);       // goes in every line from now on (node, user, address)
bool pbx_log_on(int level);
int  pbx_log_level(const char *name, int def);                // "debug" -> PBXL_DEBUG
std::string pbx_log_folder(const std::string& base, const std::string& path);   /* a log set right in the system folder: LOGS\ */
bool pbx_log_is_text();                                        // LOGS\<program>.log is open, plain text, level normal or more
int  pbx_log_guess(const char *text, int level = PBXL_NORMAL);// "ERROR ..." / "WARNING ..." lines
bool pbx_dbg_on();                                            // debug lines go somewhere
#ifdef __GNUC__
#define PBX_FMT(a,b) __attribute__((format(printf, a, b)))
#else
#define PBX_FMT(a,b)
#endif
void pbx_logf(int level, const char *fmt, ...) PBX_FMT(2, 3);
void pbx_dbg(const char *fmt, ...) PBX_FMT(1, 2);             // = PBXL_DEBUG
