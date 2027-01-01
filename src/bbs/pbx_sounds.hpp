/* pbx_sounds.hpp - PB-X: the sound library (pbx_sounds.cpp, docs/SOUNDS.md) */
#pragma once
void pbx_sounds(char *data);        /* menu function 104 */
void pbx_tags_at_logoff();          /* logoff(): tagged files and sounds that were not downloaded yet */
void pbx_sounds_cleanup();          /* the end of a call: a packed batch that was left */
