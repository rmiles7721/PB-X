/* pbx_areaorder.hpp - area and group numbers in the order of their names (pbx_areaorder.cpp) */
#ifndef PBX_AREAORDER_HPP
#define PBX_AREAORDER_HPP
#include <vector>
std::vector<int> pbx_msgareas_by_name();
std::vector<int> pbx_fileareas_by_name();
std::vector<int> pbx_groups_by_name(bool files);
#endif
