/*
 * pbx_inifile.cpp - PB-X: write a settings file whole (pbx_inifile.hpp)
 */
#include <cstdio>
#include <cstring>
#include "pbx_inifile.hpp"
#ifdef _WIN32
#  include <windows.h>
#else
#  include <cstdlib>
#  include <fcntl.h>
#  include <sys/stat.h>
#  include <unistd.h>
#endif

static bool
put(FILE *f, const std::string& data)
{
   if(!f) return false;
   bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
   ok = fflush(f) == 0 && ok;
#ifndef _WIN32
   ok = fsync(fileno(f)) == 0 && ok;
#endif
   return fclose(f) == 0 && ok;
}

bool
pbx_write_file(const std::string& pathIn, std::string data)
{
   std::string path = pathIn;
   if(path.size() > 4)
   {
      std::string e = path.substr(path.size() - 4);
      for(char& c : e) if(c >= 'a' && c <= 'z') c = char(c - 32);
      if(e == ".INI")                                     /* one end mark, at the end */
      {
         const bool crlf = data.find("\r\n") != std::string::npos;
         const size_t n = strlen(PBX_INI_END);
         for(size_t p = 0; (p = data.find(PBX_INI_END, p)) != std::string::npos; )
         {
            const size_t e2 = data.find('\n', p);
            if(p && data[p - 1] != '\n') { p += n; continue; }
            data.erase(p, e2 == std::string::npos ? e2 : e2 + 1 - p);
         }
         if(!data.empty() && data.back() != '\n') data += crlf ? "\r\n" : "\n";
         data += std::string(PBX_INI_END) + (crlf ? "\r\n" : "\n");
      }
   }
#ifdef _WIN32
   const std::string tmp = path + ".new";
   if(FILE *f = fopen(tmp.c_str(), "wb"))
   {
      if(!put(f, data)) { remove(tmp.c_str()); return false; }              /* disk full: the old file stays as it is */
      for(int i = 0; i < 40; i++)
      {
         if(MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
         const DWORD e = GetLastError();
         if(e != ERROR_SHARING_VIOLATION && e != ERROR_ACCESS_DENIED) break;
         Sleep(50);
      }
   }
#else
   if(char *real = realpath(path.c_str(), nullptr)) { path = real; free(real); }      /* a link stays one */
   const std::string tmp = path + ".new";
   struct stat st;
   const bool there = !stat(path.c_str(), &st);
   remove(tmp.c_str());
   const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);              /* there can be passwords in it */
   if(fd >= 0)
   {
      bool ok = true;
      if(there) { ok = fchmod(fd, st.st_mode & 07777) == 0; if(fchown(fd, st.st_uid, st.st_gid)) ok = ok && st.st_uid == geteuid(); }
      else { const mode_t m = umask(0); umask(m); fchmod(fd, 0666 & ~m); }
      if(!put(fdopen(fd, "wb"), data)) { remove(tmp.c_str()); return false; }              /* disk full: the old file stays as it is */
      if(ok && rename(tmp.c_str(), path.c_str()) == 0) return true;
   }
#endif
   remove(tmp.c_str());
   return put(fopen(path.c_str(), "wb"), data);
}
