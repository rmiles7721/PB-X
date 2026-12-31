/*
 * pbx_reload.hpp - PB-X: CONFIG.PRO and LIMITS.PRO read again while a
 * program runs (docs/SETTINGS.md)
 */
#pragma once

bool pbx_reload_config();      /* false: CONFIG.PRO isn't whole just now, what was read before stays */
void pbx_read_limits();        /* LIMITS.PRO into limit[] / num_limits; as they were when it can't be read */

/* a caller's node: start before CONFIG.PRO is read the first time, then a
   look now and then from the menus */
void pbx_reload_start();
void pbx_reload_tick(bool loggedIn);
