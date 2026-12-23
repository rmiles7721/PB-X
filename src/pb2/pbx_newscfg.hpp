/*
 * pbx_newscfg.hpp - the Usenet gateway's settings in PBX.INI, shared by
 * pbxnews (which uses them) and pbxcfg (which edits them).
 *
 *   [News]              general settings for every server
 *     Hostname, Organization, Tagline, Flags, FirstImport, MaxNewsgroups,
 *     Timeout, Disabled, HideBinaryGroups, IgnoreBinaries
 *   [News Server 1]     one section per news server, numbered from 1
 *     Name, Server, Port, TLS, User, Password, ReaderMode, VerifyCert,
 *     CAFile, Disabled
 *     Area = <area> <newsgroup> [flags] [attachment folder]   (one per link)
 *
 * The old layout (Server, Port ... and Area lines straight in [News]) is
 * read as server 1; saving writes the new layout.
 */
#pragma once
#include <string>
#include <vector>

struct PbxSettings;

struct NewsLinkCfg
{
   int         area = 0;
   std::string group, flags, attachDir;

   bool        parse(const std::string& line);   /* "12 alt.bbs.x flags dir" */
   std::string line() const;
};

struct NewsServerCfg
{
   std::string name, server, user, pass, caFile;
   int         port = 0;                         /* 0 = 119, or 563 with TLS */
   bool        tls = false, readerMode = true, verify = false, disabled = false;
   std::vector<NewsLinkCfg> links;

   int  realPort() const { return port > 0 ? port : (tls ? 563 : 119); }
   std::string title() const { return name.empty() ? server : name; }
};

struct NewsCfgAll
{
   std::string hostname, org, tagline, flags;
   int         firstImport = 100, maxGroups = 5, timeout = 60;
   bool        disabled = false;
   bool        hideBinaryGroups = false;        /* group lists leave out *.binaries.* / *.binary.* */
   bool        ignoreBinaries = false;          /* binary posts (files, attachments) never imported */
   std::vector<NewsServerCfg> servers;

   static bool isBinaryGroup(const std::string& name);

   void load(const PbxSettings& st);
   void save(PbxSettings& st) const;            /* st.save() is the caller's */
};
