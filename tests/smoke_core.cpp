// SPDX-License-Identifier: GPL-3.0-or-later
// A stand-in shvi_core.dll for tests/smoke.cpp. Never copied to a game folder.
#include <shvi/shvi.h>
static shvi_tick_fn tick_; static shvi_keyboard_fn key_; static uint64_t out_[4];
static uint32_t build() { return 1794606036u; } static int yes(uint64_t) { return 1; } static void in(uint64_t) {} static uint64_t* call() { return out_; }
static int reg(void*, shvi_tick_fn f, void*) { tick_ = f; return 0; } static int kreg(shvi_keyboard_fn f, void*) { key_ = f; return 0; }
static int all(uint32_t, shvi_entity_ref*, int) { return 0; } static int nt(uint64_t, uint64_t, const uint64_t*, uint32_t, uint64_t*) { return -1; } static int pin(uint64_t, uint64_t*) { return -1; } static int dn(uint64_t, int32_t*) { return -1; } static int own() { return 0; }
extern "C" __declspec(dllexport) const shvi_api* shvi_get_api(uint32_t) { static shvi_api a = {}; a.size = sizeof a; a.abi_major = 1; a.abi_minor = 10; a.game_build = build; a.native_exists = yes; a.native_init = in; a.native_push64 = in; a.native_call = call; a.tick_register = reg; a.keyboard_register = kreg; a.world_get_all = all; a.script_native_task = nt; a.script_object_pin = pin; a.script_task_is_completed = dn; a.script_owner_tick = own; return &a; }
extern "C" __declspec(dllexport) void SmokeTick() { if (tick_) tick_(nullptr); }
extern "C" __declspec(dllexport) void SmokeKey(int vk) { if (key_) { key_(vk, 1, nullptr); key_(vk, 0, nullptr); } }
