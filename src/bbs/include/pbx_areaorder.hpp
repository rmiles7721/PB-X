/* pbx_areaorder.hpp - area and group numbers in the order of their names (pbx_areaorder.cpp) */
#ifndef PBX_AREAORDER_HPP
#define PBX_AREAORDER_HPP
#include <vector>
std::vector<int> pbx_msgareas_by_name();
std::vector<int> pbx_fileareas_by_name();
std::vector<int> pbx_areas_in_order(bool files);          /* the sysop's own order (pbx_orderfile.hpp) */
int pbx_area_next(bool files, int from, int step);          /* the area after (1) or before (-1) it, round and round */
std::vector<int> pbx_groups_by_name(bool files);            /* a group "All ..." first */

/* What a caller sees: the areas and groups they may use, by name, numbered 1, 2, 3 ...
   The real numbers (links, last-read marks, menus) stay inside the board. */
std::vector<int> pbx_msgareas_shown(int group = 0);         /* the real numbers; the first one is shown as 1 */
std::vector<int> pbx_fileareas_shown(int group = 0);
std::vector<int> pbx_groups_shown(bool files);              /* a group "All ..." (All Message Bases) first */
int pbx_shown_pick(const std::vector<int>& shown, int n);   /* the real number of what the caller typed; 0: not in the list */
int pbx_shown_number(const std::vector<int>& shown, int real);   /* the other way; 0: not in the list */
int pbx_area_shown(bool files, int real);                   /* an area's number in the list of all areas; 0: not in it */
int pbx_group_shown(bool files, int real);
int pbx_listed_msgarea(int n);                              /* setarea.cpp: what n is in the list set_msgarea showed last */
/* While one is alive, a digit at the More prompt ends the list and starts the
   number the caller is asked for next (misc.cpp). */
extern bool pbx_more_number;
struct MoreNumber { explicit MoreNumber(bool on = true) { pbx_more_number = on; } ~MoreNumber() { pbx_more_number = false; } };

#endif
