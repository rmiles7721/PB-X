/* PB-X: |ANname| - a prompt that moves while PB-X waits for a key (pbx_anim.cpp) */
#pragma once
#include <functional>
#include <string>
void pbx_anim_start(const std::string& name);
void pbx_anim_output();
void pbx_anim_key();
void pbx_anim_tick();
void pbx_anim_hold(bool on);
void pbx_anim_finish();
void pbx_anim_under(const std::function<bool(int x, int y)>& covered);
