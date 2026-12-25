/*
 * bbsfiles.hpp - PB-X: file areas for pbxweb and pbxftp (bbsfiles.cpp).  They
 * work on `user`; the caller holds the program's lock around them, except for
 * scanUpload.
 */
#pragma once
#include <ctime>
#include <string>
#include <vector>
#include "proboard.hpp"

int  age();
bool mayLogin(User& u, int level);
std::string pwMark(User& u);
bool become(long record, const std::string& name, const std::string& mark, int level);

struct Entry { std::string name, desc; std::vector<std::string> more; };
std::vector<Entry> fileList(FileArea& fa);
bool canGet(FileArea& fa);
std::string filePath(FileArea& fa, const std::string& name, long long& size, time_t& when);
const char *downloadRefused(FileArea& fa, const std::string& name, long long size);
long outsideKb();
void bookDownload(FileArea& fa, int area, const std::string& name, long long size);

bool uploadPlace(int area, std::string& dir, std::string& list, std::string& name);
std::string uploadName(const std::string& utf8);
bool uploadDupe(const std::string& dir, const std::string& name);
int  scanUpload(const std::string& host, const std::string& dos, std::string& what);
bool moveFile(const std::string& from, const std::string& to);
void uploadRefused(const std::string& temp, const std::string& dir, const std::string& list, const std::string& name, const std::string& why);
int  uploadStore(const std::string& temp, const std::string& dir, const std::string& list, const std::string& name,
                 std::vector<std::string> desc, const std::string& tags, long long size, const char *how);
