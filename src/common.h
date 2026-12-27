// SPDX-License-Identifier: GPL-3.0-or-later
// zVipeer's Emergency Menu: what the game side (game.cpp), the part fitter (parts.cpp) and the menu (menu.cpp) share.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;

// ---- the vehicle list (data.inc) ----
struct DeptDef { const char* group; const char* name; };
enum VehKind { K_CAR, K_BIKE, K_BOAT, K_HELI, K_TRAILER };
struct VehDef { u64 model; const char* key; const char* name; int kind; };
struct Fit { u32 slot, part; int single; };          // part 0: the slot is emptied; single 1: can be read back, 2: and can be seen, 3: only when there is none (rear bumpers)
struct Base { int first, count; u32 body, other; };  // body, other: the two versions of the body, for a finished build whose vehicle has two
struct PaintDef { u32 part, rgb; };
struct LayerDef { u32 paint, slot, part; };
struct GearDef { const char* name; u32 slot; struct { const char* name; u32 part; } o[3]; };  // equipment to choose in "My vehicle"
struct GearFit { u32 body; int gear, choice; };       // a body that has a place for that choice
constexpr int GEARS = 5;
extern const GearDef* const Gear;
struct Look { int dept, veh; const char* label; u32 build; int base, first, count, paint, paints; u32 livery; };
extern const DeptDef* const Depts; extern const int DeptCount;
extern const VehDef* const Vehs; extern const int VehCount;
extern const Fit* const Fits; extern const Base* const Bases; extern const PaintDef* const Paints;
extern const Look* const Looks; extern const int LookCount;
u32 LookId(int look);                                // stays the same between versions (favourites are saved with it)

// ---- settings (EmergencyMenu.ini) ----
enum Before { B_KEEP, B_REPLACE_LAST, B_REMOVE_ALL };
enum Seated { S_LEAVE, S_REPLACE };
enum Place { P_FRONT, P_BESIDE, P_BEHIND, P_ROAD };
enum Facing { F_SAME, F_ACROSS, F_TOWARDS };
struct Options {
    int before = B_REPLACE_LAST, seated = S_REPLACE, getIn = 1, limit = 10;
    int place = P_FRONT, distance = 0, facing = F_SAME, onGround = 1, water = 1, air = 0, height = 150;
    int engine = 1, speed = 1, lights = 0, sound = 1, clean = 1, mine = 1, unlocked = 1, god = 0, tyres = 0, fuel = 1;
    int closeAfter = 0, key = VK_PAUSE;
    // the menu itself
    int x = 24, y = 24, w = 800, h = 640, size = 100, solid = 94, colour = 2, anim = 1, mouse = 0;
};
extern Options Opt;
extern std::vector<u32> Favourites, Recent;
extern std::wstring Folder;                           // where the DLL is
void LoadSettings(); bool SaveSettings();
void Log(const char* f, ...);

// ---- what the menu asks the game side to do ----
enum Ask { A_SPAWN, A_DELETE_MINE, A_DELETE_LAST, A_DELETE_ALL, A_REPAIR, A_WASH, A_FLIP, A_FUEL, A_ENGINE, A_LIGHTS, A_SOUND,
           A_GOD, A_OWN, A_UNLOCK, A_TRACKER, A_IN_LAST, A_BRING_LAST, A_IN_NEAREST, A_GEAR };
void Request(Ask what, int look = 0, int paint = -1);
struct Status { bool ready = false, dead = false, seated = false, busy = false, lights = false, sound = false, god = false; int spawned = 0; std::string vehicle;
                int gear[GEARS] = {}, gearCan[GEARS] = {}; };  // what is on it (0: nothing, 1 to 3: that choice); the choices it has a place for, as bits
Status GetStatus();
void Say(const std::string& text);                    // one line at the foot of the menu, and in the log

// ---- the menu ----
void KeyMessage(int vk, bool down);                    // from the game window, for keys that are down for an instant only (Pause)
void UiThread(); void HideKeys(); bool UiOpen();

// ---- parts.cpp ----
struct Ref16 { u64 lo, hi; };
bool PartsDecode(u8* image, const char** why);        // reads the game's part functions; false when they are not as expected
bool PartsFind(const char** why);                     // looks for the running game in memory; true once its part list is loaded
bool PartsOk();
bool PartsHas(Ref16 vehicle, u32 part);               // in the vehicle's own list of parts
bool RemoveDecode(u8* image, const char** why); bool RemoveOk(); const char* RemoveWhy();        // the same for the game's own way of removing a vehicle
int VehicleRemove(Ref16 vehicle);                     // whoever owns it; 1: it goes at the end of the frame
int PartsApply(Ref16 vehicle, const u32* takeOff, int nOff, const u32* putOn, int nOn, int* unknown); // parts put on, < 0: fault
