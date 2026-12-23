/*
 * dropfile.hpp - PB-X: door drop files (see dropfile.cpp)
 */
#ifndef PBX_DROPFILE_HPP
#define PBX_DROPFILE_HPP

#include <string>

#include "pbx_version.h"
#define PBX_DROP_VERSION PBX_VERSION

extern std::string pbx_drop_template;              /* pbx -T: DOS path, '#' = node number */
std::string pbx_node_dir();                       /* <syspath>NODE<n>\\ or -T (DOS path) */
std::string pbx_node_dir_native();                /* the same, as this system names it */
void pbx_write_dropfiles(const std::string& dir, int mode);
void pbx_remove_dropfiles(const std::string& dir);

#endif
