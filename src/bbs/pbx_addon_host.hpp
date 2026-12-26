/* pbx_addon_host.hpp - the board's part of PbxHost (pbx_addon_msg.cpp) */
#pragma once
#include <exception>
#include <string>
#include "pbx_addon.h"
void pbx_addon_board_host(PbxHost& h);                     /* config, user_*, area_*, msg_* */
extern std::exception_ptr pbx_addon_exception;             /* ProBoard's exception, held while an add-on runs */
std::string pbx_qwk_id();
