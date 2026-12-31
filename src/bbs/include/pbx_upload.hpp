/* pbx_upload.hpp - PB-X: uploaded files and file search (pbx_upload.cpp) */
#pragma once
#include <string>
#include <vector>
std::string pbx_safe_name(const std::string& n);
std::string pbx_safe_upload(const char *dosDir, const char *name);
int  pbx_virus_scan(const char *dosFile, std::string& virus);
bool pbx_no_scan(const std::string& dosDir);              /* the folder of a file area with "Virus Scan" = No */
std::vector<std::string> pbx_file_description(const char *dosFile);
std::string pbx_tags(const std::string& in);
struct PbxQuery
{
   struct Term { std::string s; bool no = false, tag = false; };
   std::vector<Term> terms;
   void parse(const std::string& q);
   bool match(const std::string& text) const;
};
