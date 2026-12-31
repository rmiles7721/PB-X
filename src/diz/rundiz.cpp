/*
 * rundiz.cpp - PB-X: runs pbxdiz (see dizcore.hpp).
 * Copyright (C) 2026 PB-X contributors.  GPL 3.
 */
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#include <cstring>
#include "dizcore.hpp"

typedef std::string S;

static S
beside()                                           /* the folder of this program, with its last \ or / */
{
   char b[1024];
#ifdef _WIN32
   DWORD n = GetModuleFileNameA(NULL, b, sizeof b);
#else
   ssize_t n = readlink("/proc/self/exe", b, sizeof b);
#endif
   S p(b, n > 0 && size_t(n) < sizeof b ? size_t(n) : 0);
   return p.substr(0, p.find_last_of("/\\") + 1);
}

int
pbx_run_diz(const S& file, size_t max, const S& boardDir, S& out)
{
   S arg = "-l" + std::to_string(max), board = boardDir;
   if(!board.empty() && !strchr("/\\", board.back())) board += '/';
   char b[4096];
#ifdef _WIN32
   S exe = beside() + "pbxdiz.exe";
   if(GetFileAttributesA(exe.c_str()) == INVALID_FILE_ATTRIBUTES) exe = board + "pbxdiz.exe";
   if(GetFileAttributesA(exe.c_str()) == INVALID_FILE_ATTRIBUTES) return -1;
   SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
   HANDLE rd, wr, nul = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
   if(!CreatePipe(&rd, &wr, &sa, 0)) { CloseHandle(nul); return -1; }
   SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
   /* only these handles: pbxweb and pbxftp have callers' connections open */
   HANDLE give[2] = { nul, wr };
   SIZE_T size = 0;
   InitializeProcThreadAttributeList(NULL, 1, 0, &size);
   std::vector<char> mem(size);
   STARTUPINFOEXA si;
   PROCESS_INFORMATION pi;
   memset(&si, 0, sizeof si);
   si.StartupInfo.cb = sizeof si;
   si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
   si.StartupInfo.hStdInput = si.StartupInfo.hStdError = nul;
   si.StartupInfo.hStdOutput = wr;
   si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)mem.data();
   S line = "\"" + exe + "\" " + arg + " \"" + file + "\"";
   BOOL ok = InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size);
   if(ok)
   {
      ok = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, give, sizeof give, NULL, NULL)
        && CreateProcessA(NULL, &line[0], NULL, NULL, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, NULL, NULL, &si.StartupInfo, &pi);
      DeleteProcThreadAttributeList(si.lpAttributeList);
   }
   CloseHandle(wr);
   CloseHandle(nul);
   if(!ok) { CloseHandle(rd); return -1; }
   DWORD n, rc = 2;
   while(ReadFile(rd, b, sizeof b, &n, NULL) && n) if(out.size() < 200000) out.append(b, n);
   CloseHandle(rd);
   WaitForSingleObject(pi.hProcess, 5000);
   GetExitCodeProcess(pi.hProcess, &rc);
   CloseHandle(pi.hThread);
   CloseHandle(pi.hProcess);
   return rc > 4 ? 2 : int(rc);
#else
   S exe = beside() + "pbxdiz";
   if(access(exe.c_str(), X_OK)) exe = board + "pbxdiz";
   if(access(exe.c_str(), X_OK)) return -1;
   int p[2];
   if(pipe(p)) return -1;
   const char *a[] = { exe.c_str(), arg.c_str(), file.c_str(), nullptr };
   pid_t k = fork();
   if(k == 0)
   {
      int nul = open("/dev/null", O_RDWR);
      dup2(nul, 0); dup2(p[1], 1); dup2(nul, 2);
      for(int i = 3; i < 1024; i++) close(i);
      execv(a[0], (char **)a);
      _exit(2);
   }
   close(p[1]);
   ssize_t n;
   while(k > 0 && ((n = read(p[0], b, sizeof b)) > 0 || (n < 0 && errno == EINTR))) if(n > 0 && out.size() < 200000) out.append(b, size_t(n));
   close(p[0]);
   if(k < 0) return -1;
   int st = 0;
   while(waitpid(k, &st, 0) < 0 && errno == EINTR) {}
   return WIFEXITED(st) ? WEXITSTATUS(st) : 2;
#endif
}
