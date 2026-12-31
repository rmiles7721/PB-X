/*
 * pbx_hooks.hpp - PB-X: what happens on the board, for the web hooks (Discord,
 * Slack ...; docs/WEBHOOKS.md).  A program that sees something happen puts it in
 * a file in DATA\HOOKS; pbxd sends it (src/node/pbxhooks.cpp).  Nothing is
 * written unless a web hook that wants it is on.
 */
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "pbx_public.hpp"
#include "pbx_settings.hpp"

static const int PBX_WEBHOOKS = 5;                         /* [Webhook 1] ... [Webhook 5] */
struct PbxHookKind { const char *name; bool on; const char *text; };   /* the key in PBX.INI, its default, the words */
extern const PbxHookKind pbx_hook_kinds[];                 /* ends with a NULL name */

std::string pbx_hook_folder();                             /* host path, ended with a separator */
bool pbx_hook_wants(const PbxSettings& st, int hook, const PbxHookKind& k);

/* the texts are code page 437 and only what everybody may see: handles, no real names */
typedef std::vector<std::pair<std::string, std::string>> PbxHookFields;
void pbx_hook(const char *kind, const PbxHookFields& f);
/* a new message; private ones and mail of every kind are left out */
struct _MsgArea;
void pbx_hook_post(const _MsgArea& ma, const char *realName, const char *subject, bool isPrivate);
/* a file that is in its file area now (dir: DOS path); left out when no area has that folder */
void pbx_hook_file(const std::string& name, const std::string& dir, const std::string& realName, const std::string& description);
