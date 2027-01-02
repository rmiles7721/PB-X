/* pbx_social.hpp - PB-X: posts for the board's social media that wait for the
   sysop, or for pbxsky or pbxface to send them (pbx_social.cpp, docs/BLUESKY.md,
   docs/FACEBOOK.md).  One file each in the network's folder, Q.  At Bluesky its
   name is the post's name over there too, so sending it again never makes a
   second one; Facebook has no such names, see pbxface.cpp. */
#pragma once
#include <string>
#include <vector>

struct PbxSocialNet
{
   const char *section;                                     /* of PBX.INI, and the network's name */
   const char *folder;                                      /* in DATA */
   size_t      most;                                        /* characters of a post */
   int         rows;                                        /* lines a caller can type */
   bool        news;                                        /* has the setting News */
};
extern const PbxSocialNet PBX_BLUESKY, PBX_FACEBOOK;
extern const PbxSocialNet *pbx_social_net;                  /* the one all functions here are about; Bluesky at first */

class PbxSettings;
/* a number of the network's section; def when it is blank, no number or out of range (a level mustn't become 0 by a slip) */
int pbx_social_number(const PbxSettings& st, const char *key, int def, int from, int to);

struct PbxSocial
{
   std::string id;                                          /* 13 characters, in the order they were made */
   bool        ok = false;                                  /* may go out */
   std::string kind;                                        /* "caller", "files", ... */
   std::string who;                                         /* handle; never a real name */
   std::string owner;                                       /* the caller's name: stays here */
   std::string date;
   std::string to;                                          /* Facebook: the comment or person this answers */
   std::string about;                                       /* ... the post a comment is under */
   std::string why;                                         /* the network didn't take it: what it said */
   long long   tried = 0;                                   /* sent at this time, and it isn't known whether it arrived.  In an .IN: when it was written */
   std::string text;                                        /* code page 437, lines end with \n, as it goes out */
};
std::string pbx_social_folder();                            /* DATA\SOCIAL or DATA\FACEBOOK, host path, ended with a separator */
bool pbx_social_add(PbxSocial& p, bool hold = false);       /* sets id and date; hold: nobody sees it before release */
bool pbx_social_release(const PbxSocial& p);
bool pbx_social_drop(const PbxSocial& p);                   /* a held one */
bool pbx_social_save(const PbxSocial& p);
bool pbx_social_load(PbxSocial& p, const std::string& id, const char *ext = ".POST");
bool pbx_social_remove(const PbxSocial& p);
std::vector<PbxSocial> pbx_social_all(const char *ext = ".POST");   /* oldest first */
/* a logon or logoff, for pbxsky to make a post of: kind "on" or "off", who = handle.  Only of callers who want it */
void pbx_social_call(bool on);
bool pbx_social_call_done(const std::string& id);
/* Facebook: comments and messages wait in Q\*.IN until the sysop has dealt with them */
bool pbx_social_in_add(PbxSocial& p);
bool pbx_social_in_done(const PbxSocial& p);
/* DATA\FACEBOOK\TROUBLE.TXT: why nothing is sent, in words for the sysop */
static const char PBX_SOCIAL_TROUBLE[] = "TROUBLE.TXT";
/* DATA\SOCIAL\FEED.TXT, what is on the account: pbxsky writes it, function 103 "read" shows it, so no caller waits for Bluesky.
   Time= when it was read (Unix), Handle=, and for each post, newest first, Post= its time and a Text= for each line; End= */
static const char PBX_SOCIAL_FEED[] = "FEED.TXT";
void pbx_social(char *data);                                /* menu function 103 */
void pbx_social_facebook(char *data);                       /* menu function 105 */
