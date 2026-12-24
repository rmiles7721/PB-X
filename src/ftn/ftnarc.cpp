/*
 * ftnarc.cpp - bundles and BSO (see ftnarc.hpp)
 */
#include "ftnarc.hpp"
#include "pbx_platform.h"
#include "miniz.h"
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <dirent.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#endif
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef _WIN32
static const char SEP = '\\';
#else
static const char SEP = '/';
#endif

static std::string
lower(std::string s)
{
   for(char& c : s) c = char(tolower((unsigned char)c));
   return s;
}

bool
ftn_exists(const std::string& p)
{
   struct stat st;
   return stat(p.c_str(), &st) == 0;
}

long
ftn_file_size(const std::string& p)
{
   struct stat st;
   return stat(p.c_str(), &st) == 0 ? long(st.st_size) : -1;
}

bool
ftn_mkdirs(const std::string& d)
{
   if(d.empty() || ftn_exists(d)) return true;
   size_t sl = d.find_last_of("/\\");
   if(sl != std::string::npos && sl > 0 && !(sl == 2 && d[1] == ':')) ftn_mkdirs(d.substr(0, sl));
#ifdef _WIN32
   return _mkdir(d.c_str()) == 0 || errno == EEXIST;
#else
   return mkdir(d.c_str(), 0777) == 0 || errno == EEXIST;
#endif
}

std::vector<std::string>
ftn_list_dir(const std::string& dir)
{
   std::vector<std::string> v;
   DIR *d = opendir(dir.c_str());
   if(!d) return v;
   while(struct dirent *e = readdir(d))
   {
      std::string n = e->d_name;
      if(n == "." || n == "..") continue;
      struct stat st;
      if(stat((dir + SEP + n).c_str(), &st) == 0 && S_ISREG(st.st_mode)) v.push_back(n);
   }
   closedir(d);
   std::sort(v.begin(), v.end());
   return v;
}

static const char *DAYS[] = { "su", "mo", "tu", "we", "th", "fr", "sa" };

bool
ftn_is_bundle(const std::string& n0)
{
   std::string n = lower(n0);
   size_t dot = n.rfind('.');
   if(dot == std::string::npos || n.size() - dot != 4) return false;
   std::string e = n.substr(dot + 1, 2);
   bool day = false;
   for(const char *d : DAYS) if(e == d) day = true;
   return day && isalnum((unsigned char)n[dot + 3]);
}

bool
ftn_is_pkt(const std::string& n)
{
   return n.size() > 4 && lower(n.substr(n.size() - 4)) == ".pkt";
}

bool
ftn_is_zip(const std::string& p)
{
   FILE *f = fopen(p.c_str(), "rb");
   if(!f) return false;
   unsigned char b[4];
   bool z = fread(b, 1, 4, f) == 4 && b[0] == 'P' && b[1] == 'K' && b[2] == 3 && b[3] == 4;
   fclose(f);
   return z;
}

std::string
ftn_bundle_name(const std::string& dir, const FtnAddr& ours, const FtnAddr& theirs, long maxKB)
{
   char base[16];
   /* FTS-5005 / ARCmail 0.60: our net/node minus theirs, 16-bit; points use their point */
   unsigned nd = (unsigned(ours.net) - unsigned(theirs.net)) & 0xFFFF;
   unsigned fd = (unsigned(ours.node) - unsigned(theirs.node)) & 0xFFFF;
   if(theirs.point) fd = (unsigned(ours.node) - unsigned(theirs.point)) & 0xFFFF;
   snprintf(base, sizeof base, "%04x%04x", nd, fd);
   time_t t = time(NULL);
   std::string day = DAYS[localtime(&t)->tm_wday];
   const char *seq = "0123456789abcdefghijklmnopqrstuvwxyz";
   std::vector<std::string> have = ftn_list_dir(dir);
   std::string last;
   for(const char *c = seq; *c; c++)
   {
      std::string n = std::string(base) + "." + day + *c;
      bool used = false;
      for(const std::string& h : have) if(lower(h) == n) used = true;
      if(!used)
      {
         if(!last.empty() && ftn_file_size(dir + SEP + last) < maxKB * 1024) return last;
         return n;
      }
      last = n;
   }
   return last;                                // all 36 used: keep adding to the last
}

bool
ftn_zip_add(const std::string& zip, const std::string& file, const std::string& name, std::string& err)
{
   mz_zip_archive za;
   memset(&za, 0, sizeof za);
   bool exists = ftn_exists(zip) && ftn_file_size(zip) > 0;
   if(exists)
   {
      if(!mz_zip_reader_init_file(&za, zip.c_str(), 0)) { err = "can't read " + zip; return false; }
      if(!mz_zip_writer_init_from_reader(&za, zip.c_str())) { mz_zip_reader_end(&za); err = "can't append to " + zip; return false; }
   }
   else if(!mz_zip_writer_init_file(&za, zip.c_str(), 0)) { err = "can't create " + zip; return false; }
   bool ok = mz_zip_writer_add_file(&za, name.c_str(), file.c_str(), nullptr, 0, MZ_DEFAULT_COMPRESSION);
   if(!ok) err = "can't add " + file + " to " + zip;
   ok = mz_zip_writer_finalize_archive(&za) && ok;
   mz_zip_writer_end(&za);
   return ok;
}

bool
ftn_unzip(const std::string& zip, const std::string& dir, std::vector<std::string>& out, std::string& err)
{
   mz_zip_archive za;
   memset(&za, 0, sizeof za);
   if(!mz_zip_reader_init_file(&za, zip.c_str(), 0)) { err = "not a readable ZIP: " + zip; return false; }
   bool ok = true;
   unsigned n = mz_zip_reader_get_num_files(&za);
   for(unsigned i = 0; i < n; i++)
   {
      mz_zip_archive_file_stat st;
      if(!mz_zip_reader_file_stat(&za, i, &st) || st.m_is_directory) continue;
      std::string name = st.m_filename;
      size_t sl = name.find_last_of("/\\:");
      if(sl != std::string::npos) name = name.substr(sl + 1);
      if(name.empty() || name == "." || name == "..") continue;
      std::string dst = dir + SEP + name;
      for(int k = 0; ftn_exists(dst) && k < 1000; k++)
         dst = dir + SEP + std::to_string(k) + "_" + name;
      if(!mz_zip_reader_extract_to_file(&za, i, dst.c_str(), 0)) { err = "can't unpack " + name; ok = false; continue; }
      out.push_back(dst.substr(dir.size() + 1));
   }
   mz_zip_reader_end(&za);
   return ok;
}

int
ftn_flavour(const std::string& s)
{
   if(s.empty()) return FL_NORMAL;
   switch(toupper((unsigned char)s[0]))
   {
      case 'C': return FL_CRASH;
      case 'H': return FL_HOLD;
      case 'D': return FL_DIRECT;
      case 'I': return FL_IMMEDIATE;
   }
   return FL_NORMAL;
}

char
ftn_flavour_char(int fl)
{
   return "fchdi"[fl < 0 || fl > 4 ? 0 : fl];
}

std::string
ftn_bso_base(const std::string& outbound, const FtnAddr& a, int defZone)
{
   std::string d = outbound + SEP + (a.domain.empty() ? std::string("outbound") : a.domain);
   if(a.zone != defZone)
   {
      char z[8];
      snprintf(z, sizeof z, ".%03x", a.zone & 0xFFF);
      d += z;
   }
   char n[32];
   snprintf(n, sizeof n, "%04x%04x", a.net & 0xFFFF, a.node & 0xFFFF);
   d += SEP;
   d += n;
   if(a.point)
   {
      snprintf(n, sizeof n, ".pnt%c0000%04x", SEP, a.point & 0xFFFF);
      d += n;
   }
   return d;
}

std::string
ftn_bso_pkt(const std::string& base, int fl)
{
   static const char *ext[] = { ".out", ".cut", ".hut", ".dut", ".iut" };
   return base + ext[fl < 0 || fl > 4 ? 0 : fl];
}

bool
ftn_bso_attach(const std::string& base, int fl, const std::string& file, char how)
{
   size_t sl = base.find_last_of("/\\");
   if(sl != std::string::npos) ftn_mkdirs(base.substr(0, sl));
   std::string flo = base + "." + ftn_flavour_char(fl) + "lo";
   /* already listed? */
   if(FILE *r = fopen(flo.c_str(), "rt"))
   {
      char b[1024];
      while(fgets(b, sizeof b, r))
      {
         std::string l = b;
         while(!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
         if(!l.empty() && strchr("^#~-!@", l[0])) l = l.substr(1);
         if(l == file) { fclose(r); return true; }
      }
      fclose(r);
   }
   FILE *f = fopen(flo.c_str(), "at");
   if(!f) return false;
   if(how) fputc(how, f);
   fprintf(f, "%s\n", file.c_str());
   return fclose(f) == 0;
}

bool
ftn_bso_lock(const std::string& base)
{
   size_t sl = base.find_last_of("/\\");
   if(sl != std::string::npos) ftn_mkdirs(base.substr(0, sl));
   std::string b = base + ".bsy";
#ifdef _WIN32
   int fd = _open(b.c_str(), _O_CREAT | _O_EXCL | _O_WRONLY, 0666);
#else
   int fd = ::open(b.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0666);
#endif
   if(fd < 0)
   {
      /* stale (older than 3 hours, as binkd's default)? */
      struct stat st;
      if(stat(b.c_str(), &st) == 0 && time(NULL) - st.st_mtime > 3 * 3600)
      {
         if(remove(b.c_str())) return false;              /* in use: not again and again */
         return ftn_bso_lock(base);
      }
      return false;
   }
   char pid[32];
   snprintf(pid, sizeof pid, "%d\n", int(getpid()));
   if(write(fd, pid, strlen(pid)) < 0) {}
   close(fd);
   return true;
}

void
ftn_bso_unlock(const std::string& base)
{
   remove((base + ".bsy").c_str());
}
