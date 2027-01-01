/* pbx_social.hpp - PB-X: posts for the board's Bluesky account that wait for
   the sysop, or for pbxsky to send them (pbx_social.cpp, docs/BLUESKY.md).
   One file each in DATA\SOCIAL\Q; its name is the post's name over there too,
   so sending it again never makes a second one. */
#pragma once
#include <string>
#include <vector>

static const size_t PBX_SOCIAL_MAX = 300;                   /* characters of a post at Bluesky */

struct PbxSocial
{
   std::string id;                                          /* 13 characters, in the order they were made */
   bool        ok = false;                                  /* may go out */
   std::string kind;                                        /* "caller", "files", ... */
   std::string who;                                         /* handle; never a real name */
   std::string owner;                                       /* the caller's name: stays here */
   std::string date;
   std::string text;                                        /* code page 437, lines end with \n, as it goes out */
};
std::string pbx_social_folder();                            /* DATA\SOCIAL, host path, ended with a separator */
bool pbx_social_add(PbxSocial& p, bool hold = false);       /* sets id and date; hold: nobody sees it before release */
bool pbx_social_release(const PbxSocial& p);
bool pbx_social_drop(const PbxSocial& p);                   /* a held one */
bool pbx_social_save(const PbxSocial& p);
bool pbx_social_load(PbxSocial& p, const std::string& id);
bool pbx_social_remove(const PbxSocial& p);
std::vector<PbxSocial> pbx_social_all();                    /* oldest first */
void pbx_social(char *data);                                /* menu function 103 */
