// SPDX-License-Identifier: GPL-3.0-or-later
// zVipeer's Emergency Menu: the game side. It attaches to ScriptHook VI (shvi_core.dll) and runs once a frame on the
// game's script thread. The menu runs on its own thread and only leaves requests here.
//
// How a vehicle is made (the order and the waits are the ones that proved safe in Kerosene, MIT, and in ScriptHook VI's
// trainer, GPL-3.0): load the model, pick a clear spot, start the game's own "create vehicle" task and keep it pinned
// until it is done, fit the finished build, wait, fit the department's own parts, read them back.
#include "common.h"
#include <atomic>
#include <mutex>
#include <shvi/shvi.hpp>

#include "data.inc"
#include "gear.inc"
const DeptDef* const Depts = kDepts; const int DeptCount = int(sizeof kDepts / sizeof *kDepts);
const VehDef* const Vehs = kVehs; const int VehCount = int(sizeof kVehs / sizeof *kVehs);
const GearDef* const Gear = kGear; const Fit* const Fits = kFits; const Base* const Bases = kBases; const PaintDef* const Paints = kPaints;
const Look* const Looks = kLooks; const int LookCount = int(sizeof kLooks / sizeof *kLooks);

u32 LookId(int i) {
    u32 h = 2166136261u;
    auto add = [&](const char* s) { for (; *s; s++) h = (h ^ u8(*s)) * 16777619u; h = (h ^ 1) * 16777619u; };
    add(Depts[Looks[i].dept].name); add(Vehs[Looks[i].veh].key); add(Looks[i].label);
    return h;
}

// ======== log and settings ========
std::wstring Folder;
Options Opt;
std::vector<u32> Favourites, Recent;
static std::mutex logLock;
void Log(const char* f, ...) {
    char b[600]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    std::lock_guard<std::mutex> l(logLock);
    static bool first = true;
    FILE* o = nullptr;
    if (_wfopen_s(&o, (Folder + L"EmergencyMenu.log").c_str(), first ? L"w" : L"a") || !o) return;
    first = false;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(o, "%02d:%02d:%02d.%03d %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, b);
    fclose(o);
}
static const struct { const char* name; int Options::*v; int lo, hi; } kOpt[] = {
    {"menu_key", &Options::key, 1, 254},
    {"earlier_vehicles", &Options::before, 0, 2}, {"vehicle_you_sit_in", &Options::seated, 0, 1}, {"get_in", &Options::getIn, 0, 1}, {"spawn_limit", &Options::limit, 2, 50},
    {"place", &Options::place, 0, 3}, {"extra_distance", &Options::distance, 0, 50}, {"facing", &Options::facing, 0, 2}, {"set_on_ground", &Options::onGround, 0, 1},
    {"boats_on_water", &Options::water, 0, 1}, {"helicopters_in_air", &Options::air, 0, 1}, {"air_height", &Options::height, 30, 600},
    {"engine_on", &Options::engine, 0, 1}, {"keep_speed", &Options::speed, 0, 1}, {"emergency_lights", &Options::lights, 0, 1}, {"siren_sound", &Options::sound, 0, 1},
    {"clean", &Options::clean, 0, 1}, {"mark_as_mine", &Options::mine, 0, 1}, {"no_key_needed", &Options::unlocked, 0, 1}, {"invincible", &Options::god, 0, 1},
    {"tyres_cannot_burst", &Options::tyres, 0, 1}, {"full_tank", &Options::fuel, 0, 1}, {"close_menu_after_spawn", &Options::closeAfter, 0, 1},
    {"menu_x", &Options::x, 0, 8000}, {"menu_y", &Options::y, 0, 8000}, {"menu_width", &Options::w, 640, 1200}, {"menu_height", &Options::h, 420, 1000},
    {"menu_size", &Options::size, 80, 140}, {"menu_background", &Options::solid, 40, 100}, {"menu_colour", &Options::colour, 0, 3}, {"menu_animations", &Options::anim, 0, 1}, {"menu_mouse", &Options::mouse, 0, 1}};
static std::wstring iniFile() { return Folder + L"EmergencyMenu.ini"; }
void LoadSettings() {
    FILE* f = nullptr;
    if (_wfopen_s(&f, iniFile().c_str(), L"r") || !f) return;
    char b[2000];
    while (fgets(b, sizeof b, f)) {
        char* e = strchr(b, '=');
        if (b[0] == ';' || !e) continue;
        char* k = e; while (k > b && (k[-1] == ' ' || k[-1] == '\t')) k--;
        *k = 0; e++;
        for (auto& o : kOpt) if (!strcmp(b, o.name)) Opt.*o.v = std::min(o.hi, std::max(o.lo, atoi(e)));
        std::vector<u32>* l = !strcmp(b, "favourites") ? &Favourites : !strcmp(b, "recent") ? &Recent : nullptr;
        if (l) for (char* c = strtok(e, " ,\r\n"); c; c = strtok(nullptr, " ,\r\n")) l->push_back(u32(strtoul(c, nullptr, 16)));
    }
    fclose(f);
}
bool SaveSettings() {
    std::string t = "; zVipeer's Emergency Menu. The menu writes this file; menu_key is a Windows key number (19 = Pause/Break).\n";
    for (auto& o : kOpt) t += std::string(o.name) + " = " + std::to_string(Opt.*o.v) + "\n";
    for (auto* l : {&Favourites, &Recent}) {
        t += l == &Favourites ? "favourites =" : "recent =";
        for (u32 x : *l) { char b[12]; sprintf_s(b, " %08X", x); t += b; }
        t += "\n";
    }
    const std::wstring tmp = iniFile() + L".tmp";  // written aside first, so a full disk cannot leave half a file
    FILE* f = nullptr;
    if (_wfopen_s(&f, tmp.c_str(), L"w") || !f) return false;
    const bool good = fwrite(t.data(), 1, t.size(), f) == t.size();
    return (fclose(f) == 0) && good && MoveFileExW(tmp.c_str(), iniFile().c_str(), MOVEFILE_REPLACE_EXISTING);
}

// ======== game calls ========
namespace {
using Ref = shvi_entity_ref;
const shvi_api* A = nullptr;
bool halted = false;  // a call failed inside the game: nothing more is called until the next start
bool valid(Ref r) { return r.lo || r.hi; }
bool same(Ref a, Ref b) { return a.lo == b.lo && a.hi == b.hi; }

struct Out { u64 s[4]; bool ok; bool yes() const { return ok && (s[0] & 0xFF); } int i() const { return int(u32(s[0])); } float f() const { return shvi_u2f(s[0]); } Ref ref() const { return ok ? Ref{s[0], s[1]} : Ref{}; } };
int guardedCall(u64 hash, const u64* a, int n, u64* out) {
    __try {
        A->native_init(hash);
        for (int i = 0; i < n; i++) A->native_push64(a[i]);
        const u64* r = A->native_call();
        if (r) memcpy(out, r, 32);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return int(GetExceptionCode()); }
}
u64 hashOf(const char* name) {
    static std::unordered_map<std::string, u64> known;
    auto i = known.find(name);
    if (i != known.end()) return i->second;
    u64 h = shvi::sdk::EngineHash(name);
    if (!A->native_exists(h)) { Log("not available in this ScriptHook VI: %s", name); h = 0; }
    return known[name] = h;
}
bool has(const char* name) { return hashOf(name) != 0; }
Out N(const char* name, std::initializer_list<u64> a) {
    Out o = {};
    const u64 h = halted ? 0 : hashOf(name);
    if (!h) return o;
    if (const int e = guardedCall(h, a.begin(), int(a.size()), o.s)) {
        halted = true;
        Log("STOPPED: %s failed inside the game (0x%08X). Restart the game to use the spawner again.", name, unsigned(e));
        Say("Something failed inside the game. The spawner is off until you restart it.");
        return Out{};
    }
    o.ok = true;
    return o;
}
u64 F(float f) { return shvi_f2u(f); }
u64 P(const void* p) { return shvi_p2u(p); }
u64 XY(float x, float y) { return u64(shvi_f2u(x) & 0xFFFFFFFF) | (u64(shvi_f2u(y)) << 32); }
struct V3 { float x = 0, y = 0, z = 0; };
#define E2(r) (r).lo, (r).hi

bool exists(Ref v) { return valid(v) && N("DOES_ENTITY_EXIST", {E2(v)}).yes(); }
// A position comes back as two cells, x and y together in the first and z in the second (not one cell per number).
V3 where(Ref e) { const Out o = N("GET_ENTITY_COORDS", {E2(e), 1}); float v[4]; memcpy(v, o.s, sizeof v); return {v[0], v[1], v[2]}; }
float heading(Ref e) { return N("GET_ENTITY_HEADING", {E2(e)}).f(); }
u64 modelOf(Ref e) { return N("GET_ENTITY_MODEL", {E2(e)}).s[0]; }
bool ground(float x, float y, float from, float* z) {
    alignas(16) float a[8] = {}, n[8] = {};
    if (!N("GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD", {XY(x, y), F(from), P(a), P(n)}).yes() || !std::isfinite(a[0]) || a[0] == 0) return false;
    *z = a[0];
    return true;
}
bool waterAt(float x, float y, float from, float* z) {
    alignas(16) float a[8] = {};
    if (!N("GET_WATER_HEIGHT", {XY(x, y), F(from), P(a)}).yes() || !std::isfinite(a[0])) return false;
    *z = a[0];
    return true;
}
struct Size { float len = 2.6f, wid = 1.15f, bottom = 1.0f; };  // half length, half width, centre to ground
Size sizeOf(u64 model) {
    static std::unordered_map<u64, Size> known;
    auto i = known.find(model);
    if (i != known.end()) return i->second;
    alignas(16) float a[8] = {}, b[8] = {};
    Size s;
    N("GET_MODEL_DIMENSIONS", {model, P(a), P(b)});
    const float w = b[0] - a[0], l = b[1] - a[1], h = b[2] - a[2];
    if (w > .3f && w < 40 && l > .5f && l < 60 && h > .3f && h < 25 && a[2] < 0 && a[2] > -8) s = {std::max(-a[1], b[1]), std::max(-a[0], b[0]), -a[2]};
    return known[model] = s;
}

// ======== places ========
struct Box { V3 p; float h, len, wid; };
bool touch(const Box& a, const Box& b, float gap) {  // two boxes seen from above
    if (fabsf(a.p.z - b.p.z) > 3.5f) return false;
    const float dx = b.p.x - a.p.x, dy = b.p.y - a.p.y;
    auto reach = [](const Box& o, float ux, float uy) { const float s = sinf(o.h), c = cosf(o.h); return o.len * fabsf(-s * ux + c * uy) + o.wid * fabsf(c * ux + s * uy); };
    for (const Box* o : {&a, &b}) for (int k = 0; k < 2; k++) {
        const float ux = k ? cosf(o->h) : -sinf(o->h), uy = k ? sinf(o->h) : cosf(o->h);
        if (fabsf(dx * ux + dy * uy) > reach(a, ux, uy) + reach(b, ux, uy) + gap) return false;
    }
    return true;
}
std::vector<Ref> around(V3 at, float radius) {
    static Ref buf[512];
    const int n = std::min(512, A->world_get_all(SHVI_ENTITY_VEHICLE, buf, 512));
    std::vector<std::pair<float, Ref>> l;
    for (int i = 0; i < n; i++) {
        if (!valid(buf[i])) continue;
        const V3 p = where(buf[i]);
        const float d = hypotf(p.x - at.x, p.y - at.y);
        if (d < radius && fabsf(p.z - at.z) < 25) l.push_back({d, buf[i]});
    }
    std::sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.first < b.first; });
    std::vector<Ref> r;
    for (auto& x : l) r.push_back(x.second);
    return r;
}
constexpr float kPi = 3.14159265f, kGap = 1.2f;

struct Me { Ref ped{}, veh{}; bool in = false; V3 p; float h = 0; };
Me me;
struct Spot { V3 p; float h = 0; bool found = false, water = false, air = false; };

bool roadNode(V3 p, float radius, V3* out) {
    alignas(16) u8 q[0x50] = {};
    memcpy(q, &p.x, 4); memcpy(q + 4, &p.y, 4); memcpy(q + 8, &p.z, 4); memcpy(q + 0x10, &radius, 4);
    const u32 flags = 0xFFFFDFFF; const float a = 3, b = 2;
    memcpy(q + 0x38, &flags, 4); memcpy(q + 0x40, &a, 4); memcpy(q + 0x44, &b, 4);
    const Out o = N("_0x079672557DDCDDD8", {P(q)});
    if (!o.ok || u32(o.s[0]) == 0xFFFFFFFF) return false;
    alignas(16) float n[8] = {};
    if (!N("GET_VEHICLE_NODE_POSITION", {u64(u32(o.s[0])), P(n)}).ok || (!n[0] && !n[1]) || !std::isfinite(n[0]) || !std::isfinite(n[1]) || !std::isfinite(n[2])) return false;
    *out = {n[0], n[1], n[2]};
    return true;
}
Spot findSpot(const Size& s, int kind, Ref skip) {
    Spot r;
    const float rh = me.h * kPi / 180, fx = -sinf(rh), fy = cosf(rh), rx = cosf(rh), ry = sinf(rh);
    const Size mine = me.in ? sizeOf(modelOf(me.veh)) : Size{.5f, .5f, 1};
    std::vector<Box> taken;
    for (Ref v : around(me.p, 90)) {
        if (same(v, skip)) continue;
        const Size z = sizeOf(modelOf(v));
        taken.push_back({where(v), heading(v) * kPi / 180, z.len, z.wid});
    }
    if (!me.in) taken.push_back({me.p, 0, .6f, .6f});
    auto clear = [&](const Box& b) { for (auto& o : taken) if (touch(b, o, kGap)) return false; return true; };
    float baseZ = me.p.z - mine.bottom, g;
    if (ground(me.p.x, me.p.y, me.p.z + 1, &g) && g > me.p.z - 6) baseZ = g;

    if (kind == K_BOAT && Opt.water) {  // rings around you until there is water at least a metre deep
        for (int ring = me.in ? 1 : 0; ring < 26; ring++) {
            const float d = ring * 8.f + (ring ? mine.len + s.len : 0);
            for (int k = 0; k < (ring ? 16 : 1); k++) {
                const float a = rh + (k + 1) / 2 * (k & 1 ? 1 : -1) * kPi / 8, x = me.p.x - sinf(a) * d, y = me.p.y + cosf(a) * d;
                float w, b;
                if (!waterAt(x, y, me.p.z + 40, &w) || fabsf(w - me.p.z) > 40) continue;
                if (ground(x, y, w + 3, &b) && b > w - 1) continue;
                if (!clear({{x, y, w}, a, s.len, s.wid})) continue;
                r.p = {x, y, w + .4f}; r.h = a * 180 / kPi; r.found = r.water = true;
                return r;
            }
        }
    }
    if (Opt.place == P_ROAD && kind != K_BOAT) {
        V3 a, b;
        if (roadNode({me.p.x + fx * 20, me.p.y + fy * 20, me.p.z}, 200, &a)) {
            float dx = fx, dy = fy;
            if (roadNode({a.x + fx * 40, a.y + fy * 40, a.z}, 80, &b)) {  // the way the road goes, turned your way
                const float l = hypotf(b.x - a.x, b.y - a.y);
                if (l > 4) { dx = (b.x - a.x) / l; dy = (b.y - a.y) / l; if (dx * fx + dy * fy < 0) { dx = -dx; dy = -dy; } }
            }
            const float h = atan2f(-dx, dy);
            for (int i = 0; i < 9; i++) {
                const float step = (Opt.distance + i * 9.f), x = a.x + dx * step, y = a.y + dy * step;
                float z = a.z, gz; if (ground(x, y, a.z + 4, &gz) && fabsf(gz - a.z) < 5) z = gz;
                if (!clear({{x, y, z + s.bottom}, h, s.len, s.wid})) continue;
                r.p = {x, y, z + s.bottom + .35f}; r.h = h * 180 / kPi; r.found = true;
                return r;
            }
        }
        Say("No clear road close by, so it goes next to you.");
    }
    const float turn = Opt.facing == F_ACROSS ? kPi / 2 : Opt.facing == F_TOWARDS ? kPi : 0;
    const float h = rh + turn, along = Opt.facing == F_ACROSS ? s.wid : s.len, across = Opt.facing == F_ACROSS ? s.len : s.wid;
    const float ahead = mine.len + kGap + .8f + along + Opt.distance, beside = mine.wid + kGap + .6f + across + Opt.distance;
    std::vector<std::pair<float, float>> tryAt;  // to the right, forward
    auto front = [&](float sign) { for (int row = 0; row < 4; row++) for (int k = 0; k < 7; k++) tryAt.push_back({(k + 1) / 2 * (k & 1 ? 1.f : -1.f) * (across * 2 + kGap + .6f), sign * (ahead + row * (along * 2 + kGap + .8f))}); };
    auto sides = [&] { for (int k = 0; k < 4; k++) for (int q = 1; q >= -1; q -= 2) tryAt.push_back({q * (beside + k * (across * 2 + kGap)), 0}); };
    if (Opt.place == P_BESIDE) { sides(); front(1); front(-1); } else if (Opt.place == P_BEHIND) { front(-1); sides(); front(1); } else { front(1); sides(); front(-1); }
    int best = 3;
    for (auto& t : tryAt) {
        const float x = me.p.x + rx * t.first + fx * t.second, y = me.p.y + ry * t.first + fy * t.second;
        float gz = 0; const bool known = ground(x, y, me.p.z + 3, &gz) || ground(x, y, me.p.z + 50, &gz);
        if (known && gz > baseZ + 2.5f) continue;                    // a wall or a slope: it would stand inside it
        const int rank = !known ? 1 : gz > baseZ - 2.5f ? 0 : 2;     // level ground first, then unknown, then a drop
        if (rank >= best) continue;
        const float z = rank ? baseZ : gz;
        if (!clear({{x, y, z + s.bottom}, h, s.len, s.wid})) continue;
        r.p = {x, y, z + s.bottom + .35f}; r.h = h * 180 / kPi; r.found = true; best = rank;
        if (!rank) break;
    }
    return r;
}

// ======== the vehicles made here ========
struct Made { Ref v{}; int look = -1; bool god = false, tyres = false, mine = false; };
std::vector<Made> made;
struct Drop { Ref v; u64 since, next; int tries; const char* how; };
std::vector<Drop> dropping;
std::vector<Ref> gods;
struct NoKey { Ref v; u64 at; int step; };
std::vector<NoKey> nokey;
u64 now = 0;

void tidy() { made.erase(std::remove_if(made.begin(), made.end(), [](const Made& m) { return !exists(m.v); }), made.end()); }
Made* madeOf(Ref v) { for (auto& m : made) if (same(m.v, v)) return &m; return nullptr; }
void drop(Ref v, u64 later = 0) {
    if (!valid(v)) return;
    for (auto& d : dropping) if (same(d.v, v)) return;
    dropping.push_back({v, now, now + later, 0, ""});
    gods.erase(std::remove_if(gods.begin(), gods.end(), [&](Ref g) { return same(g, v); }), gods.end());
    made.erase(std::remove_if(made.begin(), made.end(), [&](const Made& m) { return same(m.v, v); }), made.end());
}
// The game takes a vehicle away at the end of a frame at the earliest, so whether it is gone is looked at on later frames.
Ref sitting{}, left{}; u64 leftAt = 0;     // the vehicle you are in, the one before it, and when you left that
constexpr u64 kAfterSeat = 700;            // the game still works with the seat you left for a moment
void stepDrop() {
    for (size_t i = 0; i < dropping.size();) {
        Drop& d = dropping[i];
        if (!exists(d.v)) { Log("removed a vehicle after %llu ms (%s)", now - d.since, d.tries ? d.how : "it was gone already"); dropping.erase(dropping.begin() + i); continue; }
        if (me.in && same(me.veh, d.v)) {  // never under you
            if (now - d.since > 15000) { Log("you are still in the vehicle that should go; it stays"); dropping.erase(dropping.begin() + i); } else i++;
            continue;
        }
        if (now < d.next || (same(d.v, left) && now - leftAt < kAfterSeat)) { i++; continue; }
        if (d.tries >= 12) {  // out of your way at least; the game clears what is far below the map
            const V3 p = where(d.v);
            N("SET_ENTITY_COORDS_NO_OFFSET", {E2(d.v), XY(p.x, p.y), F(p.z - 1000), 0, 0, 0, 0});
            Log("the game kept a vehicle that should go; it was moved far below the map");
            dropping.erase(dropping.begin() + i); continue;
        }
        int r = -1;
        if (RemoveOk() && d.tries % 4 != 3) { r = VehicleRemove({d.v.lo, d.v.hi}); d.how = "the game's own removal"; }
        else {  // the plain calls: only on a tick where the running script may own things
            if (A->script_owner_tick() != SHVI_OK) { if (now - d.since < 20000) { i++; continue; } }
            else {
                d.how = "the plain call";
                N("SET_ENTITY_AS_MISSION_ENTITY", {E2(d.v), 0, 1});
                alignas(16) Ref ref[2] = {d.v, {}};
                N("DELETE_VEHICLE", {P(ref)}); r = 1;
            }
        }
        d.tries++; d.next = now + 300;
        if (d.tries > 1) Log("a vehicle that should go is still there; try %d with %s: %d", d.tries, d.how, r);
        i++;
    }
}
void own(Ref v) {
    N("SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER", {E2(v), 1}); N("SET_VEHICLE_IS_STOLEN", {E2(v), 0});
    N("SET_VEHICLE_INFLUENCES_WANTED_LEVEL", {E2(v), 0}); N("SET_VEHICLE_ALARM", {E2(v), 0});
}
void unlock(Ref v) { N("SET_VEHICLE_DOORS_LOCKED", {E2(v), 1}); N("_0xE0EF4FFB6A7C23C7", {E2(v), 0}); N("_0xEF7185CF3B34C7C6", {E2(v), 0}); }
void god(Ref v, bool on) {
    N("SET_ENTITY_INVINCIBLE", {E2(v), u64(on)}); N("SET_VEHICLE_STRONG", {E2(v), u64(on)}); N("SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED", {E2(v), u64(!on)});
    gods.erase(std::remove_if(gods.begin(), gods.end(), [&](Ref g) { return same(g, v) || !exists(g); }), gods.end());
    if (on) gods.push_back(v);
}
bool isGod(Ref v) { for (Ref g : gods) if (same(g, v)) return true; return false; }
void lights(Ref v, bool on, bool sound) { N("SET_VEHICLE_HAS_MUTED_SIRENS", {E2(v), u64(!sound)}); N("_0x1B9107B9A2DDFF65", {E2(v), u64(on)}); }
bool lightsOn(Ref v) { return N("IS_VEHICLE_SIREN_ON", {E2(v)}).yes(); }
// The emergency patterns the game finds on a vehicle. They come with its light program (slot 2964C66A); a vehicle without one
// has a siren that sounds while nothing flashes.
std::string patterns(Ref v) {
    static const u32 k[] = {0x4033CB99u, 0xD3E033B7u, 0x30A142F2u, 0x4B149EA1u};
    std::string s;
    for (int i = 0; i < 4; i++) if (N("_0xFC9D0AD97D30A03C", {E2(v), u64(k[i])}).yes()) s += char('1' + i);
    return s.empty() ? "none" : s;
}
void engine(Ref v, bool on) { N("SET_VEHICLE_ENGINE_ON", {E2(v), u64(on), 1, 0}); }

// Changing seats. Never SET_PED_INTO_VEHICLE: that call throws away everything you are doing on the spot (0x1C97B40, and
// 0x78D0C0 when you sit in another vehicle), while the game's other threads may be going through that same list. The game
// closed three times at exactly that moment, twice from another vehicle and once from on foot. _WARP_PED_OUT_OF_VEHICLE and
// TASK_WARP_PED_INTO_VEHICLE ask for the same as something for you to do, which the game carries out when it is your turn.
struct Exit { u64 asked = 0, out = 0; int step = 0; };
constexpr u64 kOnFoot = 400;
int goOut(Exit& x) {  // 1: you are on foot, 0: wait, -1: you cannot get out
    if (!me.in) {
        if (!x.asked) return 1;
        if (!x.out) { x.out = now; Log("out of the vehicle after %llu ms (%s)", now - x.asked, x.step == 1 ? "warped" : "the normal way"); }
        return now - x.out >= kOnFoot ? 1 : 0;
    }
    x.out = 0;
    if (!x.asked) { x.asked = now; x.step = 1; N("SET_VEHICLE_FORWARD_SPEED", {E2(me.veh), F(0), 0}); N("_WARP_PED_OUT_OF_VEHICLE", {E2(me.ped)}); }
    else if (x.step == 1 && now - x.asked > 1200) { x.step = 2; N("TASK_LEAVE_VEHICLE", {E2(me.ped), E2(me.veh), 0, 0, 0, 0, 0}); }
    else if (now - x.asked > 7000) return -1;
    return 0;
}
struct Enter { u64 first = 0, next = 0; int tries = 0; };
bool goIn(Enter& e, Ref v) {  // call it while you are on foot; false: it did not work
    if (now < e.next) return true;
    if (!e.first) e.first = now;
    switch (e.tries++) {
    case 0: case 1: N("TASK_WARP_PED_INTO_VEHICLE", {E2(me.ped), E2(v), u64(u32(-1))}); e.next = now + 1500; return true;
    case 2: Log("not in the seat after two tries; you walk to it"); N("TASK_ENTER_VEHICLE", {E2(me.ped), E2(v), 6000, u64(u32(-1)), F(2), 1}); e.next = now + 7000; return true;
    default: return false;
    }
}
void isIn(const Enter& e) { if (e.first) Log("in the vehicle after %llu ms (try %d)", now - e.first, e.tries); }

// ======== parts ========
int readParts(Ref v, std::vector<std::pair<u32, u32>>* out) {
    static u32 b[1024];
    out->clear();
    const Out o = N("VI_VEHICLE_ITEMS_READ", {E2(v), P(b), 512});
    const int n = o.ok ? o.i() : -1;
    for (int i = 0; i < n && i < 512; i++) out->push_back({b[2 * i], b[2 * i + 1]});
    return n;
}
constexpr u32 BODY = 0xD418625Eu, PROGRAM = 0x2964C66Au;
// The base set with the department's own parts over it. A finished build has them already, so its list is only used when
// the build itself was not put on (whole).
std::vector<Fit> wanted(const Look& l, int paint, bool whole = false) {
    std::vector<Fit> w;
    auto put = [&](const Fit& f) { for (auto& x : w) if (x.slot == f.slot) { x = f; return; } w.push_back(f); };
    if (l.base >= 0 && (whole || !l.build)) for (int i = 0; i < Bases[l.base].count; i++) put(Fits[Bases[l.base].first + i]);
    for (int i = 0; i < l.count; i++) put(Fits[l.first + i]);
    // A paint is fitted as its layers. Fitted as one part, the game leaves every slot alone that has something in it already, so
    // a finished black car stayed black (seen in the game).
    if (paint >= 0 && paint < l.paints) for (auto& y : kLayers) if (y.paint == Paints[l.paint + paint].part) put({y.slot, y.part, 1});
    return w;
}
// The police rear bumper of five pickups and their truck bed name the same two models; fitted afterwards that bumper does not
// show. So the rear bumper the game made stays, and one that shares nothing goes on only when there is none.
constexpr u32 NO_BUMPER = 0xA695E79Fu;
bool leaveIt(const Fit& f, u32 cur) { return f.single == 3 && cur && cur != NO_BUMPER; }
// Fits what is missing; returns how many single parts are not as they should be (-1: the list cannot be read).
int fit(Ref v, const std::vector<Fit>& w, bool presets, const char* when) {
    std::vector<std::pair<u32, u32>> on;
    const int n = readParts(v, &on);
    std::vector<u32> off, put;
    for (auto& f : w) {
        u32 cur = 0;
        for (auto& o : on) if (o.first == f.slot) cur = o.second;
        if (leaveIt(f, cur)) continue;
        if (!f.part) { if (cur) off.push_back(cur); }
        else if (cur != f.part && (f.single || presets)) put.push_back(f.part);
    }
    int unknown = 0, r = 0;
    if (!off.empty() || !put.empty()) {
        if (PartsOk()) r = PartsApply({v.lo, v.hi}, off.data(), int(off.size()), put.data(), int(put.size()), &unknown);
        else {
            for (u32 p : off) N("_0xBAF45734DD937C4E", {E2(v), p});
            for (u32 p : put) N("_0xF8D9720AB9633C40", {E2(v), p});
            r = int(put.size());
        }
    }
    Log("%s%s: %d parts on the vehicle, %d to take off, %d to put on -> %d (%d not known to the game)", when, PartsOk() ? "" : " (plain calls)", n, int(off.size()), int(put.size()), r, unknown);
    if (r < 0) Say("The game refused the department's parts. See EmergencyMenu.log");
    return n < 0 ? -1 : int(off.size() + put.size());
}
u32 partIn(Ref v, u32 slot) { std::vector<std::pair<u32, u32>> on; readParts(v, &on); for (auto& o : on) if (o.first == slot) return o.second; return 0; }
int wrong(Ref v, const std::vector<Fit>& w, std::string* list, int* seen = nullptr) {
    std::vector<std::pair<u32, u32>> on;
    if (readParts(v, &on) < 0) return -1;
    int bad = 0;
    for (auto& f : w) {
        if (!f.single) continue;
        u32 cur = 0;
        for (auto& o : on) if (o.first == f.slot) cur = o.second;
        if (leaveIt(f, cur)) continue;
        if (cur != f.part && PartsHas({v.lo, v.hi}, f.part)) continue;  // on it, only not among what that call tells
        if (cur != f.part) { bad++; if (seen && f.single > 1) ++*seen; char b[48]; sprintf_s(b, " %08X=%08X(has %08X)", f.slot, f.part, cur); if (list->size() < 380) *list += b; }
    }
    return bad;
}

// Which version of its body a vehicle has. Changing one for the other on a finished vehicle takes the body off it, as both
// use the same model (seen on the Sovereign and one Riot: only wheels were left), so that part is never changed.
u32 bodyOf(Ref v, const Base& b) {
    std::vector<std::pair<u32, u32>> on; readParts(v, &on);
    for (auto& o : on) if (o.first == BODY) return o.second;
    for (u32 p : {b.body, b.other}) if (p && PartsHas({v.lo, v.hi}, p)) return p;
    return 0;
}

// ======== making one ========
enum Stage { IDLE, LOADING, START, TASK, SEARCH, BUILD, FITTING, CHECK, RECHECK };
struct Job {
    Stage st = IDLE; int look = 0, paint = -1; u64 model = 0, since = 0, at = 0, asked = 0, task = 0, pin = 0;
    Ref v{}, held{}, old{}; std::vector<Ref> before; bool whole = false, replace = false, seat = false, takePlace = false; float speed = 0; Spot spot; V3 oldPos; float oldHead = 0, reach = 8; Size size;
    u64 seatAt = 0, placeAt = 0; bool seated = false; u64 seatedAt = 0; Exit exit; Enter enter;
} job;
struct Want { int look, paint; };
std::vector<Want> queue;
u64 lastMade = 0;

std::string nameOf(int look) { const Look& l = Looks[look]; return std::string(Vehs[l.veh].name) + ", " + Depts[l.dept].name + (strcmp(l.label, "Standard") ? std::string(" (") + l.label + ")" : ""); }
void release() { if (exists(job.held)) N("FREEZE_ENTITY_POSITION", {E2(job.held), 0}); job.held = Ref{}; }
void fail(const char* why) {
    Log("%s: %s", nameOf(job.look).c_str(), why); Say(std::string(Vehs[Looks[job.look].veh].name) + ": " + why);
    release(); job = Job{}; lastMade = now;
}
bool readTask(u64 at, u64* q) { if (at < 0x10000 || at >= 0x7FFFFFFF0000ull) return false; __try { memcpy(q, reinterpret_cast<const void*>(at), 56); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }

void startJob(Want w) {
    job = Job{}; job.look = w.look; job.paint = w.paint; job.model = Vehs[Looks[w.look].veh].model;
    job.st = LOADING; job.since = job.at = now;
    Log("---- %s: vehicle %s, build %08X, livery %08X", nameOf(w.look).c_str(), Vehs[Looks[w.look].veh].key, Looks[w.look].build, Looks[w.look].livery);
    Say("Getting the " + std::string(Vehs[Looks[w.look].veh].name) + "...");
}
bool begin() {  // the model is there: make room, pick the spot, ask the game for the vehicle
    const VehDef& vd = Vehs[Looks[job.look].veh];
    const bool drive = vd.kind != K_TRAILER;
    tidy();
    job.replace = me.in && Opt.seated == S_REPLACE && drive;
    // "replace the last one" and "remove them all" also hold for one of ours that you are sitting in
    if (me.in && drive && Opt.before != B_KEEP && madeOf(me.veh) && (Opt.before == B_REMOVE_ALL || same(made.back().v, me.veh))) job.replace = true;
    job.seat = drive && (Opt.getIn || job.replace);
    if (Opt.before == B_REMOVE_ALL) { auto l = made; for (auto& m : l) if (!(me.in && same(m.v, me.veh))) drop(m.v); }
    else if (Opt.before == B_REPLACE_LAST) { if (!made.empty() && !(me.in && same(made.back().v, me.veh))) drop(made.back().v); }
    for (size_t i = 0; int(made.size()) >= Opt.limit && i < made.size();) { if (me.in && same(made[i].v, me.veh)) i++; else drop(made[i].v); }
    job.speed = me.in && Opt.speed ? N("GET_ENTITY_SPEED", {E2(me.veh)}).f() : 0;
    job.size = sizeOf(job.model);
    for (Ref v : around(me.p, 250)) if (modelOf(v) == job.model) job.before.push_back(v);  // so none of these is taken for the new one
    job.spot = findSpot(job.size, vd.kind, Ref{});
    if (!job.spot.found) { fail("no clear spot near you. Go somewhere more open."); return false; }
    if (vd.kind == K_BOAT && Opt.water && !job.spot.water) Say("No water close by, so the boat stands on land.");
    Log("you are at %.1f, %.1f, %.1f facing %.0f%s; the spot is %.1f, %.1f, %.1f", me.p.x, me.p.y, me.p.z, me.h, me.in ? " (in a vehicle)" : "", job.spot.p.x, job.spot.p.y, job.spot.p.z);
    if (vd.kind == K_HELI && Opt.air && job.seat) { job.spot.p.z += float(Opt.height); job.spot.air = true; }
    if (me.in) {
        job.old = me.veh; job.oldPos = me.p; job.oldHead = me.h;
        if (job.replace) {  // the new one ends up where the old one stood, when both belong on the ground there
            float g; job.takePlace = vd.kind != K_BOAT && !job.spot.air && Opt.place != P_ROAD && ground(me.p.x, me.p.y, me.p.z + 1, &g) && me.p.z - g < 4;
        }
        if (job.seat) { job.held = me.veh; N("FREEZE_ENTITY_POSITION", {E2(me.veh), 1}); }
    }
    return true;
}
void askCheat() {  // the older way: the game's own vehicle cheat, which puts it somewhere near you
    if (valid(job.held)) release();
    N("VI_CHEAT_SPAWN_VEHICLE", {job.model, 1});  // 1: the last vehicle stays; without it the game can close when you sit in that one
    job.st = SEARCH; job.at = now; job.reach = 25; job.spot.p = me.p; job.spot.air = job.spot.water = false;
}
int startTask() {
    u64 c[13] = {job.model, 0, 0, 0xFFFFFFFF00000000ull, XY(job.spot.p.x, job.spot.p.y), F(job.spot.p.z), F(job.spot.h), 0x10100, 0, 0, 0xBF80000000000000ull, 0, 0};
    int rc = A->script_native_task(shvi::sdk::EngineHash("VI_CREATE_VEHICLE_ASYNC"), 0xB160382E3F59FF92ull, c, 13, &job.task);
    if (rc == SHVI_OK && job.task) rc = A->script_object_pin(job.task, &job.pin);
    return rc != SHVI_OK ? rc : job.task ? 0 : -1;
}
void arrived(Ref v) {
    const Look& l = Looks[job.look]; const VehDef& vd = Vehs[l.veh];
    job.v = v; made.push_back({v, job.look}); lastMade = now;
    N("SET_MODEL_AS_NO_LONGER_NEEDED", {job.model});
    if (job.spot.air) N("FREEZE_ENTITY_POSITION", {E2(v), 1});
    else if (Opt.onGround && !job.spot.water) N("SET_VEHICLE_ON_GROUND_PROPERLY", {E2(v), 1, 0, 0});
    const Base two = l.base >= 0 ? Bases[l.base] : Base{}; const u32 have = bodyOf(v, two);
    job.whole = l.build && two.other && have == two.other;
    if (l.build && !job.whole) N("_APPLY_VEHICLE_PRESET_BY_HASH", {E2(v), u64(l.build)});
    Log("body as made: %08X%s", have, job.whole ? "; the other version, so the parts are put on one by one" : "");
    if (Opt.mine) { own(v); made.back().mine = true; }
    if (Opt.unlocked) { unlock(v); nokey.push_back({v, now + 1000, 0}); }
    if (Opt.god) god(v, true);
    if (Opt.tyres || Opt.god) N("SET_VEHICLE_TYRES_CAN_BURST", {E2(v), 0});
    if (Opt.clean) N("SET_VEHICLE_DIRT_LEVEL", {E2(v), F(0)});
    if (Opt.fuel) N("_0x27AF2B2CB362AC7B", {E2(v), F(1)});
    if (vd.kind == K_TRAILER || !job.seat) release();
    // seating you in the first moments closed the game in other trainers' tests; a vehicle whose whole body is still to be fitted waits longer
    if (job.seat) job.seatAt = now + (l.build ? 700 : 1700);
    job.st = BUILD; job.at = now;
    Log("made after %llu ms at %.1f, %.1f, %.1f%s", now - job.since, job.spot.p.x, job.spot.p.y, job.spot.p.z, job.spot.air ? " (in the air)" : job.spot.water ? " (on water)" : "");
}
void stepSeat() {
    if (!job.seat || job.seated || !job.seatAt) return;
    if (me.in && same(me.veh, job.v)) {
        job.seated = true; job.seatedAt = now; isIn(job.enter);
        if (job.replace && exists(job.old)) { release(); drop(job.old, 500); if (job.takePlace) job.placeAt = now + 150; } else release();
        if (job.spot.air) N("FREEZE_ENTITY_POSITION", {E2(job.v), 0});
        if (Opt.engine || job.spot.air) engine(job.v, true);
        if (!job.takePlace && job.speed > 3) N("SET_VEHICLE_FORWARD_SPEED", {E2(job.v), F(job.speed), 0});
        return;
    }
    if (now + (me.in ? kOnFoot + 100 : 0) < job.seatAt) return;
    const int out = goOut(job.exit);
    if (!out || (out > 0 && now < job.seatAt)) return;
    if (out < 0 || !goIn(job.enter, job.v)) {
        Log(out < 0 ? "you could not get out of the other vehicle; it stays" : "the game did not seat you");
        Say(out < 0 ? "You are still in the other vehicle. The new one stands next to you." : "The game did not seat you. Get in with the game's own button.");
        job.seated = true; job.replace = false; release(); if (job.spot.air) N("FREEZE_ENTITY_POSITION", {E2(job.v), 0}); return;
    }
}
void stepPlace() {  // to where the old one stood, once that is gone
    if (!job.placeAt || now < job.placeAt) return;
    if (!dropping.empty() && now - job.placeAt < 3000) return;
    job.placeAt = 0;
    float g;
    if (!dropping.empty() || !ground(job.oldPos.x, job.oldPos.y, job.oldPos.z + 1, &g)) { Log("the old place is not free; it stays where it is"); return; }
    N("SET_ENTITY_COORDS_NO_OFFSET", {E2(job.v), XY(job.oldPos.x, job.oldPos.y), F(g + job.size.bottom + .3f), 0, 0, 0, 0});
    N("SET_ENTITY_HEADING", {E2(job.v), F(job.oldHead)});
    if (Opt.onGround) N("SET_VEHICLE_ON_GROUND_PROPERLY", {E2(job.v), 1, 0, 0});
    if (job.speed > 3) N("SET_VEHICLE_FORWARD_SPEED", {E2(job.v), F(job.speed), 0});
}
// A light program can go on before the lamps' mounts are there, and then the game finds no pattern in it: put it on again.
struct Dark { Ref v{}; u32 prog = 0; u64 at = 0; int step = 0; } dark;
void stepDark() {
    if (!valid(dark.v) || now - dark.at < 1500) return;
    if (!exists(dark.v)) { dark = Dark{}; return; }
    for (auto& d : dropping) if (same(d.v, dark.v)) { dark = Dark{}; return; }
    int unknown = 0; dark.at = now;
    if (dark.step % 2) { if (PartsOk()) PartsApply({dark.v.lo, dark.v.hi}, nullptr, 0, &dark.prog, 1, &unknown); else N("_0xF8D9720AB9633C40", {E2(dark.v), dark.prog}); dark.step++; return; }
    const std::string p = patterns(dark.v);
    if (p == "none" && dark.step >= 6 && dark.prog == 0x870403EAu) { Log("the Highway Patrol's own light program finds nothing; the general one goes on"); dark.prog = 0x5603AC09u; dark.step = 0; }
    if (p != "none" || dark.step >= 6) {
        Log("light program looked at again: patterns %s after %d tries", p.c_str(), dark.step / 2);
        if (p != "none" && dark.step && lightsOn(dark.v)) lights(dark.v, true, Opt.sound != 0);
        dark = Dark{}; return;
    }
    if (PartsOk()) PartsApply({dark.v.lo, dark.v.hi}, &dark.prog, 1, nullptr, 0, &unknown); else N("_0xBAF45734DD937C4E", {E2(dark.v), dark.prog});
    dark.step++;
}
// ======== equipment (plate readers, antennas ...) ========
// The body carries the mounts and shows the right one when the part goes on. Two choices of one kind share models, and a part
// put on while its models are still loaded for the old one can stay invisible (seen with the rear bumpers), so the old one
// goes first and the new one follows a moment later. Only one kind at a time.
struct GearJob { Ref v{}; int gear = -1, want = 0, step = 0; u64 at = 0; } gearJob;
int gearWant[GEARS] = {-1, -1, -1, -1, -1}; Ref gearFor{};  // chosen in the menu, not begun yet
int gearNow[GEARS] = {}, gearCan[GEARS] = {}; Ref gearSeen{}; u64 gearAt = 0;
int gearOn(Ref v, int g, const std::vector<std::pair<u32, u32>>& on) {
    for (auto& o : on) if (o.first == Gear[g].slot) for (int k = 0; k < 3; k++) if (Gear[g].o[k].part && Gear[g].o[k].part == o.second) return k + 1;
    for (int k = 0; k < 3; k++) if (Gear[g].o[k].part && PartsHas({v.lo, v.hi}, Gear[g].o[k].part)) return k + 1;  // some kinds are not told by that call
    return 0;
}
void lookGear(Ref v) {
    std::vector<std::pair<u32, u32>> on; const int n = readParts(v, &on); u32 body = 0;
    for (auto& o : on) if (o.first == BODY) body = o.second;
    if (!body && n > 0) for (auto& f : kGearFits) if (PartsHas({v.lo, v.hi}, f.body)) { body = f.body; break; }
    for (int g = 0; g < GEARS; g++) { gearCan[g] = 0; for (auto& f : kGearFits) if (f.body == body && f.gear == g) gearCan[g] |= 1 << f.choice; gearNow[g] = gearCan[g] ? gearOn(v, g, on) : 0; }
    gearSeen = v; gearAt = now;
}
bool gearWaiting() { for (int w : gearWant) if (w >= 0) return true; return false; }
const char* gearName(int g, int k) { return k ? Gear[g].o[k - 1].name : "None"; }
void swapPart(Ref v, u32 off, u32 on) {
    int unknown = 0;
    if (PartsOk()) PartsApply({v.lo, v.hi}, &off, off ? 1 : 0, &on, on ? 1 : 0, &unknown);
    else { if (off) N("_0xBAF45734DD937C4E", {E2(v), off}); if (on) N("_0xF8D9720AB9633C40", {E2(v), on}); }
}
void stepGear() {
    GearJob& j = gearJob;
    if (j.gear < 0) {
        int g = 0; while (g < GEARS && gearWant[g] < 0) g++;
        if (g == GEARS || job.st != IDLE || now - lastMade < 2500 || valid(dark.v)) return;  // never while a new vehicle is still getting its parts
        const int want = gearWant[g]; gearWant[g] = -1;
        if (!exists(gearFor) || !me.in || !same(me.veh, gearFor)) { for (int& w : gearWant) w = -1; return; }
        lookGear(gearFor);
        if (gearNow[g] == want || (want && !(gearCan[g] >> (want - 1) & 1))) return;
        j = {gearFor, g, want, want ? 1 : 2, now + (want ? 900 : 1300)};
        if (gearNow[g]) swapPart(j.v, Gear[g].o[gearNow[g] - 1].part, 0);
        else {  // another part may sit there that is not one of ours
            const u32 other = partIn(j.v, Gear[g].slot); if (other) swapPart(j.v, other, 0); else j.at = now;
        }
        return;
    }
    if (now < j.at) return;
    if (!exists(j.v)) { j = GearJob{}; return; }
    for (auto& d : dropping) if (same(d.v, j.v)) { j = GearJob{}; return; }
    if (j.step == 1) { swapPart(j.v, 0, Gear[j.gear].o[j.want - 1].part); j.step = 2; j.at = now + 1300; return; }
    lookGear(j.v);
    const bool ok = gearNow[j.gear] == j.want;
    Log("equipment: %s, wanted %s, on it now %s", Gear[j.gear].name, gearName(j.gear, j.want), gearName(j.gear, gearNow[j.gear]));
    Say(ok ? std::string(Gear[j.gear].name) + ": " + gearName(j.gear, j.want) + "." : std::string("The game did not take it: ") + Gear[j.gear].name + ", " + gearName(j.gear, j.want) + ".");
    j = GearJob{};
}

// The colour a body really has, next to the one its paint stands for. A body that came out far darker is painted once more,
// this time as a plain colour (ScriptHook VI does that).
struct Tint { Ref v{}; u64 at = 0; int step = 0; } tint;
void stepTint() {
    if (!valid(tint.v) || now < tint.at) return;
    if (!exists(tint.v)) { tint = Tint{}; return; }
    for (auto& d : dropping) if (same(d.v, tint.v)) { tint = Tint{}; return; }
    const u32 part = partIn(tint.v, 0xFDB508CBu); u32 want = 0; bool known = false;
    for (auto& b : kBody) if (b.part == part) { want = b.rgb; known = true; }
    const Out o = N("VI_VEHICLE_GET_PAINT", {E2(tint.v), 0}); const long long is = o.ok ? (long long)o.s[0] : -1;
    auto bright = [](u32 c) { return int((c >> 16 & 255) + (c >> 8 & 255) + (c & 255)) / 3; };
    const bool dark_ = known && is >= 0 && bright(want) >= 128 && bright(u32(is)) * 3 < bright(want);
    Log("body colour: paint %08X stands for %06X, the vehicle has %06llX%s", part, want, is, dark_ ? "; painted again" : "");
    if (dark_) N("VI_VEHICLE_SET_PAINT", {E2(tint.v), 0, u64(want)});
    if (++tint.step >= 3 || is < 0) tint = Tint{}; else tint.at = now + 2000;
}
void finish(int bad, int seen, const std::string& list) {
    if (Opt.engine && !(job.seat && !job.seated)) engine(job.v, true);
    std::vector<std::pair<u32, u32>> on; const bool quiet = readParts(job.v, &on) > 0 && !partIn(job.v, PROGRAM);  // no emergency lights on it: no siren either
    if (Opt.lights && !quiet) lights(job.v, true, Opt.sound != 0);
    tint = {job.v, now, 0};
    const std::string n = nameOf(job.look);
    const std::string pat = patterns(job.v);
    Log("emergency light patterns on it: %s; body %08X", pat.c_str(), bodyOf(job.v, Looks[job.look].base >= 0 ? Bases[Looks[job.look].base] : Base{}));
    { u32 want = 0; for (auto& f : wanted(Looks[job.look], job.paint, job.whole)) if (f.slot == 0xFDB508CBu) want = f.part; Log("body colour on it: %08X, wanted %08X", partIn(job.v, 0xFDB508CBu), want); }
    if (pat == "none") for (auto& f : wanted(Looks[job.look], job.paint, job.whole)) if (f.slot == PROGRAM && f.part) dark = {job.v, f.part, now, 0};
    if (bad < 0) Log("done; the parts could not be read back");
    else if (bad) Log("done, %d parts are not as wanted:%s", bad, list.c_str());
    else Log("done, every part read back is right");
    if (!PartsOk()) Log("the vehicle's own parts could not be reached, so its colour, rims or windows may be wrong");
    Say((!PartsOk() ? "Ready, but colours may be wrong (see EmergencyMenu.log): " : seen > 0 ? "Ready, some parts did not fit: " : "Ready: ") + n);
}
void stepJob() {
    if (job.st == IDLE) return;
    if (job.st >= BUILD) {
        if (!exists(job.v)) { release(); Log("the vehicle is gone before it was finished"); job = Job{}; return; }
        stepSeat(); stepPlace();
    }
    const Look& l = Looks[job.look];
    const u64 t = now - job.at;
    switch (job.st) {
    case LOADING:
        if (!N("HAS_MODEL_LOADED", {job.model}).yes()) {
            if (t > 8000) { fail("its model did not load. Try again."); return; }
            if (now - job.asked > 100) { job.asked = now; N("REQUEST_MODEL", {job.model, 0}); }
            return;
        }
        if (!begin()) return;
        job.st = START; job.at = now;
        [[fallthrough]];
    case START: {
        const int rc = startTask();
        if (!rc) { job.st = TASK; job.at = now; return; }
        if (now - job.at < 1500) return;  // nothing was made: the next frame may do
        Log("the game did not start making it (%d); using its vehicle cheat", rc);
        if (!has("VI_CHEAT_SPAWN_VEHICLE")) { fail("the game did not start making it. Try again."); return; }
        askCheat();
        return; }
    case TASK: {
        int done = 0;
        if (A->script_task_is_completed(job.task, &done) != SHVI_OK || !done) { if (t > 10000) fail("the game did not finish making it."); return; }  // a running task is never let go
        u64 at = N("VI_PIN_OBJECT", {job.pin}).s[0], q[7] = {};
        if (!at) at = job.task;
        const bool read = readTask(at, q);
        if (read && ((q[2] >> 16) & 0xFF) != 5) { if (t > 10000) fail("the game did not finish making it."); return; }
        A->script_object_unpin(job.pin);
        const Ref v = {q[5], q[6]};
        if (read && !q[4] && exists(v)) arrived(v);
        else {
            Log("the game's answer: %s, state %u, error %llX, vehicle %llX:%llX; looking for it at the spot", read ? "read" : "not readable", unsigned((q[2] >> 16) & 0xFF), q[4], q[5], q[6]);
            job.st = SEARCH; job.at = now;
        }  // it is usually there all the same: look, never ask twice
        return; }
    case SEARCH:
        for (Ref v : around(job.spot.p, job.reach)) {
            bool old = madeOf(v) != nullptr; for (Ref b : job.before) old |= same(b, v);
            if (!old && modelOf(v) == job.model) { Log("found it at the spot"); arrived(v); return; }
        }
        if (t > (job.reach > 8 ? 6000u : 2500u)) {
            if (job.reach > 8 || !has("VI_CHEAT_SPAWN_VEHICLE")) fail("it did not appear. Try another spot.");
            else { Log("nothing at the spot; using the game's vehicle cheat"); askCheat(); }
        }
        return;
    case BUILD:  // parts changed again before the first ones have loaded can close the game, so there is a pause
        if (t < (l.build ? 1200u : 900u)) return;
        // one thing at a time: first you are in, the old one is gone and this one stands in its place
        if (l.build && job.seat && t < 14000 && (!job.seated || job.placeAt || !dropping.empty() || now - job.seatedAt < 400)) return;
        if (!wanted(l, job.paint, job.whole).empty()) fit(job.v, wanted(l, job.paint, job.whole), true, "department parts");
        job.st = FITTING; job.at = now;
        return;
    case FITTING: {
        if (t < 1300) return;
        std::string s; int seen = 0; const int bad = wrong(job.v, wanted(l, job.paint, job.whole), &s, &seen);
        if (bad > 0) { Log("%d parts missing after the first try:%s", bad, s.c_str()); fit(job.v, wanted(l, job.paint, job.whole), false, "second try"); job.st = CHECK; job.at = now; return; }
        finish(bad, seen, s); job.st = RECHECK; job.at = now;
        return; }
    case CHECK: {
        if (t < 1300) return;
        std::string s; int seen = 0; const int bad = wrong(job.v, wanted(l, job.paint, job.whole), &s, &seen);
        finish(bad, seen, s); job.st = RECHECK; job.at = now;
        return; }
    case RECHECK:  // waits for the seat and the move
        if ((job.seat && !job.seated && t < 14000) || job.placeAt) return;
        release(); job = Job{};
        return;
    default: return;
    }
}

// ======== requests from the menu ========
struct Req { Ask what; int look, paint; };
std::mutex lock_;
std::vector<Req> asks;
Status status;
Ref leaving{}; u64 leaveAt = 0; Exit leaveExit;
struct Hop { Ref to{}; Exit exit; Enter enter; } hop;  // you, into a vehicle that is already there
void stepHop() {
    if (!valid(hop.to)) return;
    if (me.in && same(me.veh, hop.to)) { isIn(hop.enter); Say("You are in it."); hop = Hop{}; return; }
    if (!exists(hop.to)) { hop = Hop{}; return; }
    const int out = goOut(hop.exit);
    if (!out) return;
    if (out < 0 || !goIn(hop.enter, hop.to)) { Say("The game did not seat you."); hop = Hop{}; }
}

void run(const Req& r) {
    auto need = [&] { if (!me.in) Say("Get in a vehicle first."); return me.in; };
    auto last = [&]() -> Ref { tidy(); if (made.empty()) { Say("There is no vehicle from this menu around."); return Ref{}; } return made.back().v; };
    switch (r.what) {
    case A_SPAWN: queue.clear(); queue.push_back({r.look, r.paint}); break;  // only the last one asked for waits
    case A_DELETE_MINE:
        if (!need()) break;
        if (job.st != IDLE) { Say("Wait until the new vehicle is ready."); break; }
        leaving = me.veh; leaveAt = now; leaveExit = Exit{};
        Say("Removing the vehicle you are in.");
        break;
    case A_DELETE_LAST: { const Ref v = last(); if (!valid(v)) break; if (me.in && same(v, me.veh)) { Say("You are sitting in it. Use the row for the vehicle you are in."); break; } drop(v); Say("Removed the last one."); break; }
    case A_DELETE_ALL: {
        tidy(); int n = 0; auto l = made;
        for (auto& m : l) if (!(me.in && same(m.v, me.veh)) && !same(m.v, job.v)) { drop(m.v); n++; }
        Say(n ? "Removed " + std::to_string(n) + (n == 1 ? " vehicle." : " vehicles.") : "Nothing to remove."); break; }
    case A_REPAIR: if (need()) { N("SET_VEHICLE_FIXED", {E2(me.veh)}); Say("Repaired."); } break;
    case A_WASH: if (need()) { N("SET_VEHICLE_DIRT_LEVEL", {E2(me.veh), F(0)}); Say("Washed."); } break;
    case A_FLIP: if (need()) { N("SET_ENTITY_ROTATION", {E2(me.veh), XY(0, 0), F(me.h), 2, 1}); N("SET_VEHICLE_ON_GROUND_PROPERLY", {E2(me.veh), 1, 0, 0}); Say("Back on its wheels."); } break;
    case A_FUEL: if (need()) { N("_0x27AF2B2CB362AC7B", {E2(me.veh), F(1)}); Say("Tank filled."); } break;
    case A_ENGINE: if (need()) {  // the game has no call that tells whether it runs, so what was last done here is kept
         static Ref off{}; const bool on = same(off, me.veh); off = on ? Ref{} : me.veh; engine(me.veh, on); Say(on ? "Engine on." : "Engine off."); } break;
    case A_LIGHTS: if (need()) { const bool on = !lightsOn(me.veh); lights(me.veh, on, Opt.sound != 0); Log("emergency lights %s; patterns on it: %s; the game says they are %s", on ? "on" : "off", patterns(me.veh).c_str(), lightsOn(me.veh) ? "on" : "off"); Say(on ? "Emergency lights on." : "Emergency lights off."); } break;
    case A_SOUND: if (need()) { const bool on = !N("IS_VEHICLE_SIREN_AUDIO_ON", {E2(me.veh)}).yes(); N("SET_VEHICLE_HAS_MUTED_SIRENS", {E2(me.veh), u64(!on)}); Say(on ? "Siren sound on." : "Siren sound off."); } break;
    case A_GOD: if (need()) { const bool on = !isGod(me.veh); god(me.veh, on); N("SET_VEHICLE_TYRES_CAN_BURST", {E2(me.veh), u64(!on)}); Say(on ? "It cannot be damaged now." : "It can be damaged again."); } break;
    case A_OWN: if (need()) { own(me.veh); if (Made* m = madeOf(me.veh)) m->mine = true; Say("Marked as yours."); } break;
    case A_UNLOCK: if (need()) { unlock(me.veh); Say("Unlocked, no key needed."); } break;
    case A_TRACKER: if (need()) { const Out o = N("VI_VEHICLE_REMOVE_TRACKERS", {E2(me.veh)}); Say(!o.ok || o.i() < 0 ? "The tracker could not be removed." : o.i() ? "Tracker removed." : "It has no tracker."); } break;
    case A_GEAR: if (need()) {  // look: which kind, paint: 0 nothing, 1 to 3 that choice
        if (r.look < 0 || r.look >= GEARS || r.paint < 0 || r.paint > 3) break;
        if (!same(gearFor, me.veh)) for (int& w : gearWant) w = -1;
        gearFor = me.veh; gearWant[r.look] = r.paint; } break;
    case A_IN_LAST: { const Ref v = last(); if (!valid(v) || (me.in && same(v, me.veh))) break;
        if (Vehs[Looks[made.back().look].veh].kind == K_TRAILER || !N("IS_VEHICLE_SEAT_FREE", {E2(v), u64(u32(-1))}).yes()) { Say("Its driver seat is not free."); break; }
        if (job.st != IDLE) { Say("Wait until the new vehicle is ready."); break; }
        hop = Hop{}; hop.to = v; break; }
    case A_BRING_LAST: {
        const Ref v = last(); if (!valid(v) || (me.in && same(v, me.veh)) || same(v, job.v)) break;
        const Size s = sizeOf(modelOf(v)); const Spot p = findSpot(s, Vehs[Looks[made.back().look].veh].kind, v);
        if (!p.found) { Say("No clear spot near you."); break; }
        N("SET_ENTITY_COORDS_NO_OFFSET", {E2(v), XY(p.p.x, p.p.y), F(p.p.z), 0, 0, 0, 0}); N("SET_ENTITY_HEADING", {E2(v), F(p.h)});
        if (!p.water) N("SET_VEHICLE_ON_GROUND_PROPERLY", {E2(v), 1, 0, 0});
        Say("Brought to you."); break; }
    case A_IN_NEAREST: {
        if (job.st != IDLE) { Say("Wait until the new vehicle is ready."); break; }
        bool got = false;
        for (Ref v : around(me.p, 30)) {
            if ((me.in && same(v, me.veh)) || same(v, job.v) || !N("IS_VEHICLE_SEAT_FREE", {E2(v), u64(u32(-1))}).yes()) continue;
            if (Opt.unlocked) unlock(v);
            hop = Hop{}; hop.to = v; got = true; break;
        }
        if (!got) Say("No free vehicle within 30 m.");
        break; }
    }
}

void tick(void*) {
    if (halted) return;
    now = GetTickCount64();
    static u64 lastLook = 0, lastOwn = 0;
    std::vector<Req> todo;
    { std::lock_guard<std::mutex> l(lock_); todo.swap(asks); }
    const bool work = !todo.empty() || job.st != IDLE || !dropping.empty() || !queue.empty() || leaveAt || valid(hop.to) || !nokey.empty() || valid(dark.v) || valid(tint.v) || gearJob.gear >= 0 || gearWaiting();
    if (!work && now - lastLook < (UiOpen() ? 200u : 1000u)) return;
    lastLook = now;
    me = Me{};
    me.ped = N("PLAYER_PED_ID", {}).ref();
    const bool here = exists(me.ped), dead = here && N("IS_ENTITY_DEAD", {E2(me.ped)}).yes();
    if (here) {
        me.veh = N("GET_VEHICLE_PED_IS_USING", {E2(me.ped), 0}).ref();
        me.in = valid(me.veh);
        if (valid(sitting) && !(me.in && same(me.veh, sitting))) { left = sitting; leftAt = now; }
        sitting = me.in ? me.veh : Ref{};
        const Ref r = me.in ? me.veh : me.ped;
        me.p = where(r); me.h = heading(r);
    }
    if (!here || dead) {
        if (!todo.empty()) Say(dead ? "Not while you are dead." : "Not while the game is loading.");
        queue.clear(); hop = Hop{}; leaveAt = 0;
        if (job.st == LOADING) job = Job{};
        else if (job.st != IDLE && job.st < BUILD) { if (now - job.at > 10000) { release(); job = Job{}; } }
        else if (job.st >= BUILD) { release(); job = Job{}; }
    } else {
        for (auto& r : todo) run(r);
        if (leaveAt) {
            const int out = me.in && !same(me.veh, leaving) ? 1 : goOut(leaveExit);
            if (out > 0) { drop(leaving); leaveAt = 0; }
            else if (out < 0) { Say("You could not get out, so the vehicle stays."); leaveAt = 0; }
        }
        stepHop(); stepDrop();
        if (job.st == IDLE && !queue.empty() && !leaveAt && !valid(hop.to) && now - lastMade > 1500) { const Want w = queue.front(); queue.erase(queue.begin()); startJob(w); }
        stepJob(); stepDark(); stepTint(); stepGear();
        for (size_t i = 0; i < nokey.size();) {
            NoKey& k = nokey[i];
            if (now < k.at) { i++; continue; }
            if (exists(k.v)) unlock(k.v);
            if (k.step++) nokey.erase(nokey.begin() + i); else { k.at = now + 3000; i++; }
        }
        if (me.in && now - lastOwn > 1000) { lastOwn = now; if (Made* m = madeOf(me.veh)) if (m->mine) own(me.veh); }
    }
    Status s;
    s.ready = here; s.dead = dead; s.seated = me.in; s.busy = job.st != IDLE || !queue.empty();
    if (UiOpen()) {
        tidy();
        if (me.in) {
            s.lights = lightsOn(me.veh); s.sound = N("IS_VEHICLE_SIREN_AUDIO_ON", {E2(me.veh)}).yes(); s.god = isGod(me.veh);
            if (gearJob.gear < 0 && (!same(gearSeen, me.veh) || now - gearAt > 1000)) lookGear(me.veh);
            for (int g = 0; g < GEARS; g++) {
                s.gearCan[g] = same(gearSeen, me.veh) ? gearCan[g] : 0; s.gear[g] = gearNow[g];
                if (gearJob.gear == g && same(gearJob.v, me.veh)) s.gear[g] = gearJob.want;
                if (gearWant[g] >= 0 && same(gearFor, me.veh)) s.gear[g] = gearWant[g];
            }
            const u64 m = modelOf(me.veh);
            if (Made* q = madeOf(me.veh)) s.vehicle = nameOf(q->look);
            else { s.vehicle = "A vehicle from the street"; for (int i = 0; i < VehCount; i++) if (Vehs[i].model == m) s.vehicle = Vehs[i].name; }
        }
    }
    s.spawned = int(made.size());
    std::lock_guard<std::mutex> l(lock_);
    status = s;
}

// What to do when ScriptHook VI runs but does not know the calls the mod uses.
const char* const NoTable = "The full table of game calls is missing: put 1794606036.json from the download in the game folder, in shvi\\natives (Chiev VI's own file of that name is too small)";
int load(const shvi_api* a) {
    A = a; shvi::api() = a;
    if (a->game_build() != 1794606036u) { Log("this game version (%u) is not known to the mod; it stays off", a->game_build()); return SHVI_E_UNSUPPORTED; }
    if (!SHVI_API_HAS(a, script_owner_tick) || !a->script_owner_tick || !a->script_native_task || !a->script_task_is_completed || !a->script_object_pin || !a->world_get_all) {
        Log("ScriptHook VI is too old: this mod needs version 1.10 of its interface"); return SHVI_E_ABI_MISMATCH; }
    int missing = 0;
    for (const char* n : {"PLAYER_PED_ID", "DOES_ENTITY_EXIST", "GET_ENTITY_COORDS", "GET_ENTITY_HEADING", "GET_ENTITY_MODEL", "REQUEST_MODEL", "HAS_MODEL_LOADED", "GET_VEHICLE_PED_IS_USING", "TASK_WARP_PED_INTO_VEHICLE", "_APPLY_VEHICLE_PRESET_BY_HASH", "GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD", "GET_MODEL_DIMENSIONS", "FREEZE_ENTITY_POSITION", "DELETE_VEHICLE"})
        if (!has(n)) missing++;
    if (missing) { Log("%d calls the mod cannot do without are missing; it stays off. %s", missing, NoTable); return SHVI_E_UNSUPPORTED; }
    if (a->keyboard_register) a->keyboard_register([](uint32_t vk, int down, void*) { KeyMessage(int(vk), down != 0); }, nullptr);
    return a->tick_register(SHVI_THIS_MODULE, tick, nullptr);
}
DWORD WINAPI findParts(void*) {  // on its own thread: going through the memory takes a moment
    const char *why = "", *said = "";
    for (int i = 0; i < 1200; i++, Sleep(3000)) {
        if (PartsFind(&why)) { Log("part fitting ready; removing vehicles: %s", RemoveOk() ? "the game's own way" : (std::string("plain calls only, ") + RemoveWhy()).c_str()); return 0; }
        if (strcmp(why, said)) { said = why; Log("part fitting not ready: %s", why); }
    }
    return 1;
}
DWORD WINAPI start(void*) {
    LoadSettings();
    const char *why = "", *said = "";
    using GetApi = const shvi_api* (*)(u32);
    for (int i = 0; i < 3000; i++) {  // five minutes at most
        HMODULE core = GetModuleHandleW(L"shvi_core.dll");
        auto get = core ? reinterpret_cast<GetApi>(GetProcAddress(core, "shvi_get_api")) : nullptr;
        const shvi_api* a = get ? get(1) : nullptr;
        if (a && SHVI_API_HAS(a, native_exists) && a->native_exists && a->game_build && a->game_build() && a->native_exists(shvi::sdk::EngineHash("PLAYER_PED_ID"))) {
            const int rc = load(a);
            Log("zVipeer's Emergency Menu 1.1, build of " __DATE__ " " __TIME__ ": %d setups of %d departments, %d vehicles; start code %d", LookCount, DeptCount, VehCount, rc);
            if (rc != SHVI_OK) return 1;
            if (HANDLE t = CreateThread(nullptr, 0, findParts, nullptr, 0, nullptr)) CloseHandle(t);
            HideKeys(); UiThread();
            return 0;
        }
        why = !core ? "shvi_core.dll (ScriptHook VI) is not loaded. It belongs in the same mods folder as EmergencyMenu.dll"
            : !a || !a->game_build || !a->game_build() ? "shvi_core.dll is loaded but has not started with the game. Write the game folder in shvi-game-dir.txt next to it"
            : NoTable;
        if (i >= 600 && strcmp(why, said)) { said = why; Log("still waiting: %s", why); }  // after a minute, once for each reason
        Sleep(100);
    }
    Log("the mod stays off: %s", why);
    return 1;
}
}  // namespace

void Request(Ask what, int look, int paint) { std::lock_guard<std::mutex> l(lock_); if (asks.size() < 32) asks.push_back({what, look, paint}); }
Status GetStatus() { std::lock_guard<std::mutex> l(lock_); return status; }

#ifndef ES_TEST
BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(self);
        wchar_t p[2048] = {};
        GetModuleFileNameW(self, p, 2047);
        Folder = p; Folder.resize(Folder.find_last_of(L'\\') + 1);
        if (HANDLE t = CreateThread(nullptr, 0, start, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
#endif
