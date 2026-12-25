/* nodelists.hpp - new nodelists into the nodelist folder (nodelists.cpp) */
#ifndef PBX_NODELISTS_HPP
#define PBX_NODELISTS_HPP
#include <functional>
#include <string>
#include "ftncfg.hpp"
/* how many were installed; -1: no nodelist folder.  Needs readconfig(). */
int ftn_nodelists(FtnConfig& c, const std::function<void(const std::string&)>& log);
#endif
