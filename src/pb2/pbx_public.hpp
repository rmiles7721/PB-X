/* pbx_public.hpp - PB-X: what people outside the board see of a user (web site,
   MQTT, MSP): the handle, never the real name (pb_lib.cpp) */
#pragma once
#include <string>
#define PBX_NO_HANDLE "A caller"
/* the handle of the user with this real name (or handle); PBX_NO_HANDLE without one,
   or when nobody has that name.  Needs _User::setDir() */
std::string pbx_public_name(const char *name);
