/* PB-X: what a caller can switch on and off (pbx_callerset.cpp, menu function 94) */
#pragma once
#include <string>
#include <vector>
enum { PBX_SET_QUOTE, PBX_SET_READER, PBX_SET_MSGLIST, PBX_SET_MAILLIST, PBX_SET_FILELIST, PBX_SET_FULLCHAT, PBX_SET_AVAILABLE, PBX_SET_AUTOSIG, PBX_SET_QWKE, PBX_SET_BLUESKY, PBX_SET_HD };
bool pbx_caller_set(int which);
const char *pbx_caller_set_name(int which);            /* as function 94 calls it; nullptr after the last */
void pbx_caller_set_to(int which, bool on);
std::vector<std::string> pbx_signature(size_t *most = nullptr);
bool pbx_set_signature(const std::vector<std::string>& lines);
std::string pbx_caller_set_text(int which);            /* "On" / "Off" */
/* email about echomail to the caller (pbxmail sends it, echonotice.cpp): 94 "echomail", USERX EchoNotice, EchoNoticeSince */
enum { PBX_ECHO_OFF, PBX_ECHO_NOW, PBX_ECHO_DAILY };
struct PbxSettings;
bool pbx_echo_notices_on(const PbxSettings& st);       /* the board does it: [Email] EchoNotices */
unsigned long pbx_arrived_now();                       /* now, as Message::arrived counts: seconds of the board's own time */
int  pbx_echo_notice_of(long record, unsigned long *since = nullptr);      /* since: when it was switched on, as Message::arrived counts */
void pbx_echo_notice_set(int how);
bool pbx_user_available(const char *name);
void pbx_add_signature(const char *msgtmp, int area);   /* not in an area that goes to the fediverse */
void pbx_caller_setting(char *data);                   /* function 94 */
void pbx_qwk_mail(char *data);                         /* function 98 (pbx_qwkmail.cpp) */
bool pbx_file_list(int area, bool view = false);                          /* the lightbar file list (pbx_filelist.cpp); false: use the plain one */
