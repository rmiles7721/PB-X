/*
 * pbxdiz.cpp - PB-X: the description that is inside an archive, on standard output
 *
 *    pbxdiz [-l<lines>] [-t<seconds>] [-n<name>] [-f] <file>
 *
 *    -l<lines>    at most so many lines (12)
 *    -t<seconds>  at most so long (10); then what was found until then
 *    -n<name>     the archive's own name, when <file> is a temporary one
 *    -f           first a line with the name of the file in it that the text is from
 *
 * ZIP, 7Z, TAR (also in GZIP, BZIP2 or XZ) and LHA/LZH.  Lines have PB-X's |
 * colour codes.  Exit: 0 found, 1 no description in it, 2 can't be read,
 * 3 not an archive this program knows, 4 stopped by a limit.
 *
 * Archives are uploads of strangers.  Nothing is ever unpacked to the disk, and
 * a file made to hurt an unpacker only ends this little program: it has a
 * limit on memory and on time, and runs at a low priority.  docs/UPLOADS.md
 *
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <archive.h>
#include <archive_entry.h>
#include "dizcore.hpp"
#include "lha_input_stream.h"
#include "lha_reader.h"

typedef std::string S;
static const size_t MEMORY = size_t(384) << 20;            /* 7-Zip's largest setting needs 256 MB */

static std::mutex lock;                                    /* found, and who may print it */
static std::vector<S> found;
static S from;
static bool sayFrom = false;

[[noreturn]] static void
finish(int rc)
{
   lock.lock();                                            /* never given back: only one gets here */
   if(sayFrom && !found.empty())
   {
      for(char& c : from) if((unsigned char)c < 32) c = '?';
      fprintf(stdout, "%s\n", from.c_str());
   }
   for(const S& l : found) { fwrite(l.data(), 1, l.size(), stdout); fputc('\n', stdout); }
   fflush(stdout);
   _exit(rc);
}

static void
limits(int seconds)
{
#ifdef _WIN32
   SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);       /* no window on the BBS computer */
   SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
   JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
   memset(&li, 0, sizeof li);
   li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY;
   li.ProcessMemoryLimit = MEMORY;
   HANDLE job = CreateJobObjectA(NULL, NULL);
   if(!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li) || !AssignProcessToJobObject(job, GetCurrentProcess()))
      fprintf(stderr, "pbxdiz: no memory limit (error %lu)\n", (unsigned long)GetLastError());
#else
   rlimit r = { MEMORY, MEMORY };
   if(setrlimit(RLIMIT_AS, &r)) fprintf(stderr, "pbxdiz: no memory limit\n");
   if(nice(10) == -1) {}
#endif
   std::thread([seconds] {
      std::this_thread::sleep_for(std::chrono::seconds(seconds));
      fprintf(stderr, "pbxdiz: stopped after %d seconds\n", seconds);
      finish(4);
   }).detach();
}

static void
keep(PbxDizPick& p, const S& text)
{
   p.take(text);
   std::lock_guard<std::mutex> g(lock);
   found = p.best(&from);
}

static bool
fromLha(const S& file, PbxDizPick& p)
{
   LHAInputStream *in = lha_input_stream_from((char *)file.c_str());
   LHAReader *r = in ? lha_reader_new(in) : NULL;
   if(!r) return false;
   bool any = false;
   while(LHAFileHeader *h = p.done() ? NULL : lha_reader_next_file(r))
   {
      any = true;
      if(!h->filename || !p.wants(S(h->path ? h->path : "") + h->filename)) continue;
      S t(PbxDizPick::MOST, '\0');
      size_t n = 0, k;
      while(n < t.size() && (k = lha_reader_read(r, &t[n], t.size() - n)) > 0) n += k;
      t.resize(n);
      keep(p, t);
   }
   return any;
}

static bool
fromOther(const S& file, PbxDizPick& p)
{
   struct archive *a = archive_read_new();
   if(!a) return false;
   bool plain = false;
   archive_read_support_filter_gzip(a);
   archive_read_support_filter_bzip2(a);
   archive_read_support_filter_xz(a);
   archive_read_support_format_tar(a);
   archive_read_support_format_7zip(a);
   bool any = false;
   int r = archive_read_open_filename(a, file.c_str(), 65536);
   struct archive_entry *e;
   while(r >= ARCHIVE_WARN && !p.done() && ((r = archive_read_next_header(a, &e)) >= ARCHIVE_WARN) && r != ARCHIVE_EOF)
   {
      any = true;
      if(archive_entry_filetype(e) != AE_IFREG) continue;
      S name;
      if(const char *n = archive_entry_pathname(e)) name = n;
      else if(const wchar_t *w = archive_entry_pathname_w(e)) for(; *w; w++) name += *w < 128 ? char(*w) : '_';
      if(!p.wants(name)) continue;
      S t(PbxDizPick::MOST, '\0');
      size_t n = 0;
      la_ssize_t k;
      while(n < t.size() && (k = archive_read_data(a, &t[n], t.size() - n)) > 0) n += size_t(k);
      t.resize(n);
      keep(p, t);
   }
   if(r < ARCHIVE_WARN && !any && archive_error_string(a) && strstr(archive_error_string(a), "Unrecognized archive format")) plain = true;    /* one packed file without a name, no tar */
   if(r < ARCHIVE_WARN) fprintf(stderr, "pbxdiz: %s\n", archive_error_string(a) ? archive_error_string(a) : "damaged");
   return any || plain;                                    /* a damaged one can still have shown its description */
}

int
main(int argc, char **argv)
{
   int most = 12, seconds = 10;
   S file, name;
   for(int i = 1; i < argc; i++)
   {
      if(!strncmp(argv[i], "-l", 2)) most = atoi(argv[i] + 2);
      else if(!strncmp(argv[i], "-t", 2)) seconds = atoi(argv[i] + 2);
      else if(!strncmp(argv[i], "-n", 2)) name = argv[i] + 2;
      else if(!strcmp(argv[i], "-f")) sayFrom = true;
      else file = argv[i];
   }
   if(file.empty() || most < 1 || seconds < 1)
   {
      fprintf(stderr, "pbxdiz [-l<lines>] [-t<seconds>] [-n<name>] [-f] <archive>\n");
      return 2;
   }
   if(name.empty()) name = file;
#ifdef _WIN32
   _setmode(_fileno(stdout), _O_BINARY);
#endif
   FILE *f = fopen(file.c_str(), "rb");
   if(!f) { fprintf(stderr, "pbxdiz: can't open %s\n", file.c_str()); return 2; }
   fclose(f);
   limits(seconds);
   bool ok = false;
   try
   {
      PbxDizPick p(name, size_t(most));
      switch(pbx_arc_kind(file))
      {
         case ARC_NONE: finish(3);
         case ARC_ZIP: { S n; std::vector<S> v = pbx_diz_zip(file, name, size_t(most), &n); std::lock_guard<std::mutex> g(lock); found = v; from = n; ok = true; break; }
         case ARC_LHA: ok = fromLha(file, p); break;
         case ARC_OTHER: ok = fromOther(file, p); break;
      }
   }
   catch(const std::bad_alloc&) { fprintf(stderr, "pbxdiz: it needs more memory than allowed\n"); finish(4); }
   finish(!found.empty() ? 0 : ok ? 1 : 2);
}
