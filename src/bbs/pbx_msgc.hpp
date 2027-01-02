/* pbx_msgc.hpp - PB-X: the Message Center (menu function 82) and its editor */
#pragma once
#include <string>
#include <vector>
#include <initializer_list>

struct Message;
class MsgArea;

enum { MK_UP = 0x101, MK_DOWN, MK_LEFT, MK_RIGHT, MK_HOME, MK_END, MK_PGUP, MK_PGDN, MK_INS, MK_DEL, MK_ESC };

int  pbx_mc_key();                                   /* a key, arrows as MK_* */
int  pbx_mc_after_esc(int& behind);                  /* an Escape was read: which key it began */
void pbx_mc_raw(const std::string& s);               /* caller text: no codes read */
void pbx_mc_goto(int x, int y);
void pbx_mc_cls();
void pbx_mc_info(std::initializer_list<std::string> v);   /* |&1 |&2 ... (10th = |&0) */
bool pbx_mc_screen(const char *name);                /* a template; false = none that fits */
bool pbx_mc_screen_fits(const char *name);           /* false: the theme's is too tall for this caller */
int  pbx_mc_cols();
int  pbx_mc_rows();
std::string pbx_mc_ask(const char *prompt, int max, const char *def);
int  pbx_mc_popup(const char *title, const std::string& items, int style = 1, int x = 0, int y = 0);   /* "K-text,K-text" -> the key, 0 = Esc */

bool pbx_mc_can_read(MsgArea& ma);
bool pbx_mc_can_write(MsgArea& ma);
bool pbx_mc_in_group(MsgArea& ma, int group);
std::vector<long> pbx_mc_numbers(int area, long after = 0);   /* after: only the ones past this number */
std::vector<std::string> pbx_mc_text(Message& m, bool kludges, int width);
std::vector<std::string> pbx_mc_quote(Message& m, int width, bool kludges = false);     /* what a reply quotes; kludges: the header lines too, with @ in front */

std::string pbx_mc_kludge(Message& m, const char *name);      /* the value of one ("REPLYADDR"), "" = none */
/* before msg.add(): the reply to an Internet email carries the address it goes to, so pbxmail can send
   it whatever becomes of the original or how many replies it has */
void pbx_mail_reply_to(Message& reply, Message& orig);

void pbx_mc_copy(Message& m, int toArea, bool move);
void pbx_mc_areas();
bool pbx_mc_open_area(int area, bool noIndex);       /* the area index opens an area's messages; true: on to the menu */
void pbx_mc_area_index(const std::string& style);   /* "list", "index", "" = the setting */
void pbx_mc_search_areas(const std::vector<int>& areas, const std::string& text);
//                          /* pbx_msgc_areas.cpp: MSG_INDEX */

/* pbx_msged2.cpp: posting and the built-in editor */
void pbx_mc_post(int area, Message *replyTo, bool kludges = false);        /* asks To / Subject, edits, saves; kludges: they can be quoted too */
long pbx_mc_post_to(int area, const std::string& to);   /* the mailbox: To already chosen */
void pbx_edit_text(const std::string& file, int lineWidth);        /* 82 edittext / editfile */
void pbx_mc_edit(int area, Message& m);              /* edit an existing message (E) */
/* the editor: writes MSGTMP; quote = the original's lines for the quote window */
bool pbx_mystic_editor(const std::string& to, std::string& subj, const std::vector<std::string>& quote,
                       const std::string& quoteFrom, const std::string& quoteDate, bool startFromMsgtmp);

/* a post of at most that many characters for a social network (pbx_social.cpp): \n only where Enter was pressed; text = what it
   begins with.  Needs a caller with a screen */
bool pbx_edit_post(const std::string& to, const std::string& note, size_t most, std::string& text);

/* ProBoard's own message functions (27 write, the old reader's reply): a new message in the same editor.
   usable: a caller with a screen, and no external editor set by the sysop.  edit: false = aborted or kept as a draft (no MSGTMP) */
bool pbx_new_message_editor();
bool pbx_edit_new_message(int area, bool netmail, const char *to, char *subj, size_t size, bool fromMsgtmp);
extern bool pbx_not_logged_in;                       /* login.cpp: a message from someone whose password was wrong */

int  pbx_mc_read_one(int area, long num, bool& deleted);   /* 0 list, 1 next, 2 previous, 3 quit */
bool pbx_mc_to_me(Message& m);
bool pbx_mc_from_me(Message& m);
std::vector<long> pbx_mc_new_to_me(int area, long after);   /* the messages to the caller past "after" that they may read */
void pbx_mailbox(const std::string& data);           /* pbx_mailbox.cpp: mode "mailbox" */
bool pbx_mc_mandatory(MsgArea& ma);
bool pbx_mc_codes(MsgArea& ma);                     /* colour codes in its messages are colours */
void pbx_mail_notify();                              /* "You've got mail" (prompt 462), at a menu */
bool pbx_mail_waiting();                             /* new mail to tell about: looks every 15 seconds */

void pbx_msgcenter(char *data);                      /* menu function 82 */

/* pbx_taglines.cpp: Mystic taglines (DATA\TAGLINES.DAT, personal TAGLINES_<n>.DAT) */
void pbx_add_tagline(const char *msgtmp);            /* after the editor: picker / random / none */
void pbx_tagline_mode_menu();                        /* function 82 "tagmode" */
void pbx_set_tagline_mode(const std::string& mode);  /* On / Off / Global / Personal */
/* pbx_msged2.cpp: drafts (DATA\DRAFTS) */
void pbx_drafts(bool scanOnly);                      /* function 82 "drafts" ( /SCAN: only ask when there are some) */
bool pbx_mail_area(int area, MsgArea& ma);             /* personal mail: internet email, netmail, local areas for private messages only */
void pbx_mc_post_draft(int area, Message *orig, const std::string& subj, const std::string& to);
void pbx_editor_emergency_draft();                   /* exit_proboard while the editor is open */
void pbx_mc_help(const char *name);                  /* help screen + a key (none if it paused itself) */
bool pbx_mc_key_within(int ms);                       /* a key within ms? (it is kept) */
void pbx_node_message(char *data);                   /* pbx_nodemsg.cpp: function 83 (Mystic NS) */
void pbx_node_message_check();                       /* at the menu: waiting node messages */
void pbx_validate_email(char *data);                 /* pbx_emailval.cpp: function 84 (Mystic -V [level]) */
void pbx_whitelist_hint();                          /* prompt 979, before the address is asked for */
bool pbx_email_validated();
void pbx_social_first();                             /* the question about social media, once; after verifying and at the login */
void pbx_social_setting(const std::string& arg);     /* function 94 "social" */
/* Internet email is for callers with a verified address (PBX.INI [Email] VerifiedOnly); the sysop always may */
bool pbx_internet_mail_ok();
bool pbx_internet_mail_ask();                        /* the same; if not, says why and offers to verify the address now */
bool pbx_internet_address(const std::string& to);    /* an address that isn't on this BBS */
/* would this mail (to, or as a reply to orig) go to the Internet? */
bool pbx_mail_leaves(int area, const std::string& to, Message *orig);
void pbx_email_from_userx();
void pbx_set_email(const std::string& a);
bool pbx_good_address(const std::string& a);
bool pbx_account_locked();                           /* says so; the call must end */
int  pbx_wrong_password();                           /* 0 again, 1 locked, 2 new password by email */
void pbx_right_password();
std::string pbx_shown_name(const char *name);         /* pbx_nodemsg.cpp: a user's handle, or the name without one */
void pbx_logout_alert();                             /* pbx_nodemsg.cpp */
void pbx_2fa_menu(char *data);                       /* pbx_2fa.cpp: function 85 */
int  pbx_count_wrong_password();
int  pbx_2fa_state();
bool pbx_2fa_code_ok(const std::string& code);
void pbx_2fa_login();                                /* after the password */
void pbx_bbslink(char *data);                        /* pbx_doorlinks.cpp: function 86 */
void pbx_rss(char *data);                            /* pbx_rss.cpp: function 99 */
void pbx_ai(char *data);                             /* pbx_ai.cpp: function 100 */
std::vector<std::string> pbx_wrapped(const std::string& text, int width);   /* lines at most that wide */
void pbx_ai_unpin();                                 /* the whole screen scrolls again (exit_proboard) */
void pbx_approve(char *data);                        /* pbx_hold.cpp: function 101 */
void pbx_badges(char *data);                         /* pbx_badges.cpp: function 102 */
void pbx_social(char *data);                         /* pbx_social.cpp: function 103 */
void pbx_social_facebook(char *data);                /* function 105 */
void pbx_badge_check();                              /* at the menu: a new badge */
void pbx_msp(char *data);                            /* pbx_msp.cpp: function 93 */
void pbx_mrc(char *data);                            /* pbx_mrc.cpp: function 92 */
void pbx_doorparty(char *data);                      /* function 87 */
