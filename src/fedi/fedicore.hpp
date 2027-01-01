/*
 * fedicore.hpp - PB-X on the fediverse (ActivityPub): what pbxweb and pbxfedi share
 *
 * pbxweb answers other servers and puts what a followed area sends in DATA\FEDI\IN;
 * pbxfedi (from the schedule) follows, posts what came in, and sends.  docs/FEDIVERSE.md
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#pragma once
#include <map>
#include <string>
#include <vector>
#include "minijson.hpp"

struct PbxSettings;

struct FediFollow { int area = 0; std::string handle; bool post = false, bridge = false; };
/* name@host, lower case; post: what callers write there goes out; bridge: the area is an echo, both ways */

struct FediCfg
{
   bool        on = false;
   std::string host;                /* bbs.example.com: part of every address, for ever */
   std::string name;                /* the board's own account: name@host */
   std::string title;               /* what people see */
   int         first = 10;          /* posts fetched when a follow is accepted */
   std::vector<FediFollow> follow;
   std::string wrong;               /* a setting that can't work: nothing is done */

   std::string base() const;        /* https://bbs.example.com */
   std::string actor() const { return base() + "/fedi/board"; }
   std::string keyId() const { return actor() + "#main-key"; }
   std::string inbox() const { return base() + "/fedi/inbox"; }
};
FediCfg fedi_config(const PbxSettings& st, const std::string& boardName);

/* the address is for ever (other servers keep it): DATA\FEDI\ACTOR.TXT has the one of the
   first run.  Another one in the settings is "wrong" */
bool fedi_same_name(FediCfg& c, const std::string& dir);

/* the areas we follow: DATA\FEDI\FOLLOWS.TXT.  Only pbxfedi writes it */
struct FediState
{
   std::string handle, actor, inbox, outbox, keyId, key;         /* key: public, base64 DER */
   std::string followId;
   int         area = 0;
   std::string state;               /* "asked", "following", "refused" */
   long long   asked = 0;           /* when, the last time */
   int         again = 0;           /* how often after the first time */
   bool        first = false;       /* the first posts were fetched */
   long long   since = 0;           /* what callers write goes out from then on; 0 = nothing does */
};
bool fedi_load(const std::string& dir, std::vector<FediState>& v);         /* false: can't be read now */
bool fedi_save(const std::string& dir, const std::vector<FediState>& v);

/* files, all in DATA\FEDI (dir ends with a separator) */
bool        fedi_read(const std::string& path, std::string& s);
bool        fedi_write(const std::string& path, const std::string& s);     /* whole or not at all */

/* keys (RSA 2048) and HTTP signatures (draft-cavage-12, rsa-sha256: what everybody uses) */
bool        fedi_make_key(const std::string& dir, std::string& why);
std::string fedi_public_pem(const std::string& dir);                       /* "" = no key */
std::string fedi_pem_key(const std::string& pem);                          /* PEM -> base64 DER, "" = not an RSA key we take */
std::string fedi_sha256_hex(const std::string& s);
std::string fedi_digest(const std::string& body);                          /* SHA-256=... */
std::string fedi_http_date(long long t);
long long   fedi_date(const std::string& httpDate);                        /* 0 = not one */
/* the headers of a signed request (GET when body is empty) */
bool fedi_sign(const FediCfg& c, const std::string& dir, const std::string& url, const std::string& body,
               std::vector<std::string>& headers, std::string& why);
struct FediSig { std::string keyId, algorithm, headers, signature; long long created = 0, expires = 0; };
bool fedi_sig_parse(const std::string& header, FediSig& s);
/* h: header names in lower case */
bool fedi_verify(const FediSig& s, const std::string& key, const std::string& method, const std::string& target,
                 std::map<std::string, std::string>& h, const std::string& body, long long now, std::string& why);

/* mj::parse, but not of "[[[[[..." without end: that fills the stack */
bool fedi_parse(const std::string& text, mj::Value& v);

/* addresses */
bool        fedi_test();                                                   /* PBXFEDI_TEST=1: http and ports, for the tests */
bool        fedi_handle(std::string s, std::string& name, std::string& host);  /* !name@host, @name@host, name@host */
std::string fedi_url_host(const std::string& url);                         /* "" = not an address we go to */
bool        fedi_same_host(const std::string& url, const std::string& host);   /* the host or one below it */

/* what pbxweb answers */
std::string fedi_actor_json(const FediCfg& c, const std::string& dir);
std::string fedi_webfinger(const FediCfg& c, const std::string& resource); /* "" = not here */
/* a request to the inbox: the HTTP code.  Only what a followed area signed is kept */
int fedi_inbox(const FediCfg& c, const std::string& dir, const std::string& target,
               std::map<std::string, std::string>& h, const std::string& body, std::string& why);

/* a post, out of an Announce (or an outbox) */
struct FediPost { std::string id, from, subject, text, reply, link, actor; long long when = 0; };   /* actor: ask there for the name; "" = from has it */
std::string fedi_actor_name(const mj::Value& actor, const std::string& url);   /* name@host of a person's own page; "" = not usable */
enum { FEDI_NOTHING, FEDI_POST, FEDI_DELETE };
int fedi_announced(const mj::Value& activity, const std::string& group, FediPost& p);

/* a message from here, for the area of another board.  All UTF-8; text with line ends.
   Its address is <base>/fedi/p/<id>; the thing itself is in DATA\FEDI\P */
struct FediOut { std::string id, group, handle, board, subject, text, reply; long long when = 0; };
std::string fedi_post_url(const FediCfg& c, const std::string& id);
std::string fedi_post_id(const FediCfg& c, const std::string& url);        /* "" = not one of ours */
std::string fedi_object_json(const FediCfg& c, const FediOut& o);
std::string fedi_create_json(const FediCfg& c, const FediOut& o);
std::string fedi_delete_json(const FediCfg& c, const std::string& id, const std::string& group);
std::string fedi_tombstone_json(const FediCfg& c, const std::string& id);
std::string fedi_object_file(const std::string& dir, const std::string& id);   /* "" = not an id */
