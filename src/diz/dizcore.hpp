/*
 * dizcore.hpp - PB-X: which file of an archive describes it, and that file's
 * text as the lines of a file list.  For pbx, pbxweb, pbxftp, pbxtoss (ZIP
 * files) and pbxdiz (every other kind).  docs/UPLOADS.md
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#pragma once
#include <string>
#include <vector>

enum PbxArcKind { ARC_NONE, ARC_ZIP, ARC_LHA, ARC_OTHER /* tar, tar.gz, tar.bz2, tar.xz, 7z */ };
PbxArcKind pbx_arc_kind(const std::string& hostFile);      /* by what is in it, not by its name */

/* Sees the files of an archive go by, in the archive's own order.  The nearest
   to the top wins, then FILE_ID.DIZ, DESC.SDI, another *.DIZ or DESC.TXT,
   *.NFO, README.MD, README.TXT, any other README; DESCRIPT.ION only when there
   is none of these, and last a .DOC or .TXT with the archive's name. */
class PbxDizPick
{
public:
   static const size_t MOST = 65536;                       /* more of a file is never read */
   PbxDizPick(const std::string& archive, size_t maxLines, size_t width = 60);
   bool wants(const std::string& path);                    /* would this file be better than what there is? */
   void take(const std::string& text);                     /* the text of the file last asked about */
   bool done() const;                                      /* nothing better can follow */
   std::vector<std::string> lines;                         /* the best so far */
   std::string from;                                       /* and the file it is from */
private:
   std::string arc, curName;
   size_t max, width;
   int best = 1 << 30, cur = 0, curRank = 0;
};

std::vector<std::string> pbx_diz_zip(const std::string& hostFile, const std::string& archive, size_t maxLines, std::string *from = nullptr);
/* sure: nothing when the text has no line that looks like a title */
std::vector<std::string> pbx_diz_readme(const std::string& text, bool markdown, size_t maxLines, size_t width, bool sure = false);
std::vector<std::string> pbx_diz_ion(const std::string& text, const std::string& archive, size_t maxLines, size_t width);

/* pbxdiz, from the folder of this program or else the board's: what it says in
   out, and its exit code (pbxdiz.cpp); -1 = it can't be started.  It ends by
   itself after its -t seconds */
int pbx_run_diz(const std::string& hostFile, size_t maxLines, const std::string& boardDir, std::string& out);
