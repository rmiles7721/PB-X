/*
 * dropfile.hpp - PB-X: door drop files (see dropfile.cpp)
 */
#ifndef PBX_DROPFILE_HPP
#define PBX_DROPFILE_HPP

#include <string>

#define PBX_DROP_VERSION "0.1"

std::string pbx_node_dir();                       /* <syspath>NODE<n>\\ (DOS path) */
std::string pbx_node_dir_native();                /* the same, as this system names it */
void pbx_write_dropfiles(const std::string& dir, int mode);
void pbx_remove_dropfiles(const std::string& dir);

#endif
