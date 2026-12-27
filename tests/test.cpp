// SPDX-License-Identifier: GPL-3.0-or-later
// Tests without the game: a small pretend world answers the game calls the spawner makes. Also draws the menu's pages.
//   test.exe [game_scarlett_master.exe] [folder for pictures]
#include "../src/game.cpp"
#include <map>
#include <set>
bool DrawInit(); bool TestParts(); bool TestPartsAt(u8*); void TestKey(int); void TestOpen(); std::string TestPage(); std::string TestRow(); int TestRows(); void TestPick(); bool TestPickDone(); bool TestDraw(HDC, int*, int*);

static int fails = 0, passes = 0;
#define CHECK(x) do { if (x) passes++; else { fails++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

// ---- the pretend world ----
struct Ent { u64 model = 0; float x = 0, y = 0, z = 0, h = 0, speed = 0; bool live = true, frozen = false, siren = false, engine = false, god = false, own = false; std::map<u32, u32> parts; u32 build = 0; float dirt = 5; int fuel = 0; int doomed = 0; bool disowned = false; };
static u32 rearMade = 0, paintMade = 0, bodyRgb = 0xD7D7D7; static int painted = 0; static std::map<u64, Ent> W; static u64 nextId = 100, inVeh = 0; static bool dead = false, road = true, sea = false, wall = false, refuseSeat = false, refuseParts = false, ownerOk = true, taskFails = false;
static const u64 PED = 7; static std::map<u32, u32> partSlot; static u64 hashNow; static std::vector<u64> args; static u64 out_[16]; static std::set<std::string> asked; static std::map<u64, std::string> nameOfHash;
static bool scriptOwnsIt = false, neverGoes = false; static int removeLock = 0, removeCalls = 0; static u64 leftId = 0, leftFor = 0, soonest = 99999;
static int direct = 0, tooSoon = 0, goingOut = 0, goingIn = 0, twice = 0; static u64 goingTo = 0; static bool refuseWarp = false; static u64 onFootFor = 99999; static bool warpWorks = true, leaveWorks = true;  // direct: put from one vehicle straight into another, which closed the real game
static int deletes = 0, calls = 0; static bool deletedUnderMe = false, badArgs = false;
static u32 bodyMade = 0; static int lateMounts = 0;  // the body version the game picks; how often a light program has to go on before it works
static const char* kNames[] = {"VI_VEHICLE_GET_PAINT","VI_VEHICLE_SET_PAINT","PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_COORDS","GET_ENTITY_HEADING","GET_ENTITY_MODEL","REQUEST_MODEL","HAS_MODEL_LOADED","GET_VEHICLE_PED_IS_USING","TASK_WARP_PED_INTO_VEHICLE","TASK_ENTER_VEHICLE","_APPLY_VEHICLE_PRESET_BY_HASH","GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD","GET_MODEL_DIMENSIONS","FREEZE_ENTITY_POSITION","DELETE_VEHICLE","DELETE_ENTITY","IS_ENTITY_DEAD","GET_WATER_HEIGHT","_0x079672557DDCDDD8","GET_VEHICLE_NODE_POSITION","SET_ENTITY_AS_MISSION_ENTITY","SET_MODEL_AS_NO_LONGER_NEEDED","SET_VEHICLE_ON_GROUND_PROPERLY","SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER","SET_VEHICLE_IS_STOLEN","SET_VEHICLE_INFLUENCES_WANTED_LEVEL","SET_VEHICLE_ALARM","SET_VEHICLE_DOORS_LOCKED","_0xE0EF4FFB6A7C23C7","_0xEF7185CF3B34C7C6","SET_ENTITY_INVINCIBLE","SET_VEHICLE_STRONG","SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED","SET_VEHICLE_HAS_MUTED_SIRENS","_0x1B9107B9A2DDFF65","_0xFC9D0AD97D30A03C","IS_VEHICLE_SIREN_ON","IS_VEHICLE_SIREN_AUDIO_ON","SET_VEHICLE_ENGINE_ON","VI_VEHICLE_ITEMS_READ","_0xBAF45734DD937C4E","_0xF8D9720AB9633C40","GET_ENTITY_SPEED","VI_PIN_OBJECT","SET_VEHICLE_DIRT_LEVEL","_0x27AF2B2CB362AC7B","SET_VEHICLE_FORWARD_SPEED","SET_ENTITY_COORDS_NO_OFFSET","SET_ENTITY_HEADING","SET_ENTITY_ROTATION","SET_VEHICLE_FIXED","SET_VEHICLE_TYRES_CAN_BURST","TASK_LEAVE_VEHICLE","_WARP_PED_OUT_OF_VEHICLE","IS_VEHICLE_SEAT_FREE","VI_VEHICLE_REMOVE_TRACKERS","VI_CHEAT_SPAWN_VEHICLE"};
static float fl(u64 v) { float f; u32 u = u32(v); memcpy(&f, &u, 4); return f; }
static void fOut(u64 p, float a, float b = 0, float c = 0) { float* o = (float*)p; o[0] = a; o[1] = b; o[2] = c; }
static u64 fIn(float f) { u32 u; memcpy(&u, &f, 4); return u; }
static bool cheatWorks = false, taskEmpty = false, unreadable = false; static u64 taskObj[7], loaded = 0; static u64 taskAt = 0; static u64 clock_ = 0;
static Ent* ent(size_t i = 0) { if (args.size() < i + 2 || args[i + 1] != 9) return nullptr; auto f = W.find(args[i]); return f == W.end() ? nullptr : &f->second; }
static void init_(u64 h) { hashNow = h; args.clear(); }
static void push_(u64 v) { args.push_back(v); }
static u64* call_() {
    memset(out_, 0, sizeof out_); calls++;
    auto it = nameOfHash.find(hashNow); if (it == nameOfHash.end()) { badArgs = true; return out_; }
    const std::string& n = it->second; asked.insert(n); Ent* e = ent();
    auto is = [&](const char* s) { return n == s; };
    if (is("PLAYER_PED_ID")) { out_[0] = PED; out_[1] = 9; }
    else if (is("DOES_ENTITY_EXIST")) out_[0] = e ? 1 : 0;
    else if (is("GET_ENTITY_COORDS")) { if (e) { const Ent& q = args[0] == PED && inVeh ? W[inVeh] : *e; const float v[4] = {q.x, q.y, q.z, 0}; memcpy(out_, v, sizeof v); /* two cells, as in ScriptHook VI's own natives_full.hpp */ } else badArgs = true; }
    else if (is("GET_ENTITY_HEADING")) out_[0] = fIn(e ? e->h : 0);
    else if (is("GET_ENTITY_MODEL")) out_[0] = e ? e->model : 0;
    else if (is("REQUEST_MODEL")) loaded = args[0]; else if (is("HAS_MODEL_LOADED")) out_[0] = loaded == args[0];
    else if (is("GET_VEHICLE_PED_IS_USING")) { if (inVeh && W.count(inVeh)) { out_[0] = inVeh; out_[1] = 9; } }
    else if (is("TASK_WARP_PED_INTO_VEHICLE") || is("TASK_ENTER_VEHICLE")) { const bool walk = is("TASK_ENTER_VEHICLE"); if (args.size() != (walk ? 8u : 5u) || int(args[walk ? 5 : 4]) != -1) badArgs = true; if (!ent(2)) badArgs = true; else { if (inVeh) direct++; if (onFootFor < 350) tooSoon++; if (goingIn) twice++; if (!refuseSeat && (walk || !refuseWarp)) { goingTo = args[2]; goingIn = walk ? 60 : 3; } } }
    else if (is("_APPLY_VEHICLE_PRESET_BY_HASH")) { if (e) e->build = u32(args[2]); }
    else if (is("_0xFC9D0AD97D30A03C")) out_[0] = e && e->parts.count(PROGRAM) && lateMounts <= 0;
    else if (is("GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD")) { const float x = fl(args[0]), z = wall && fabsf(x) > 0 && fl(args[0] >> 32) > 3 ? 12.f : sea ? 1.f : 10.f; if (fl(args[1]) < z) out_[0] = 0; else { fOut(args[2], z); out_[0] = 1; } }
    else if (is("GET_WATER_HEIGHT")) { const float x = fl(args[0]), y = fl(args[0] >> 32); if (sea || hypotf(x, y) > 60) { fOut(args[2], 12.f); out_[0] = 1; } }
    else if (is("GET_MODEL_DIMENSIONS")) { fOut(args[1], -1, -2.5f, -.7f); fOut(args[2], 1, 2.5f, .9f); }
    else if (is("FREEZE_ENTITY_POSITION")) { if (e) e->frozen = args[2] != 0; }
    else if (is("DELETE_VEHICLE") || is("DELETE_ENTITY")) {  // as in the game: nothing happens unless the running script owns it, and never at once
        u64* r = (u64*)args[0]; if (!ownerOk) badArgs = true; auto f = W.find(r[0]); if (f != W.end() && scriptOwnsIt) f->second.doomed = 1; r[0] = r[1] = 0; }
    else if (is("IS_ENTITY_DEAD")) out_[0] = dead;
    else if (is("_0x079672557DDCDDD8")) out_[0] = road ? (fl(((u64*)args[0])[0] >> 32) > 50 ? 2 : 1) : 0xFFFFFFFF;
    else if (is("GET_VEHICLE_NODE_POSITION")) fOut(args[1], 30, args[0] == 2 ? 70.f : 30.f, 10);
    else if (is("IS_VEHICLE_SIREN_ON")) out_[0] = e && e->siren; else if (is("_0x1B9107B9A2DDFF65")) { if (e) e->siren = args[2] != 0; }
    else if (is("SET_VEHICLE_ENGINE_ON")) { if (e) e->engine = args[2] != 0; }
    else if (is("SET_ENTITY_INVINCIBLE")) { if (e) e->god = args[2] != 0; }
    else if (is("SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER")) { if (e) e->own = args[2] != 0; }
    else if (is("SET_VEHICLE_DIRT_LEVEL")) { if (e) e->dirt = fl(args[2]); } else if (is("_0x27AF2B2CB362AC7B")) { if (e) e->fuel = 1; }
    else if (is("GET_ENTITY_SPEED")) out_[0] = fIn(e ? e->speed : 0); else if (is("SET_VEHICLE_FORWARD_SPEED")) { if (e) e->speed = fl(args[2]); }
    else if (is("VI_VEHICLE_ITEMS_READ")) { u32* o = (u32*)args[2]; int k = 0; if (e) for (auto& p : e->parts) { o[2 * k] = p.first; o[2 * k++ + 1] = p.second; } out_[0] = e ? k : u64(-1); }
    else if (is("VI_VEHICLE_GET_PAINT")) { if (args.size() != 3) badArgs = true; out_[0] = e ? bodyRgb : u64(-1); }
    else if (is("VI_VEHICLE_SET_PAINT")) { if (args.size() != 4 || args[2]) badArgs = true; painted++; bodyRgb = u32(args[3]); out_[0] = 1; }
    else if (is("_0xBAF45734DD937C4E")) { if (e) for (auto i = e->parts.begin(); i != e->parts.end();) i->second == u32(args[2]) ? i = e->parts.erase(i) : ++i; }
    else if (is("_0xF8D9720AB9633C40")) { if (e && !refuseParts) { auto s = partSlot.find(u32(args[2])); if (s != partSlot.end()) { e->parts[s->second] = s->first; if (s->second == PROGRAM) lateMounts--; if (s->second == BODY) badArgs = true; } else badArgs = true; } }
    else if (is("VI_PIN_OBJECT")) out_[0] = u64(taskObj);
    else if (is("SET_ENTITY_COORDS_NO_OFFSET")) { if (e) { e->x = fl(args[2]); e->y = fl(args[2] >> 32); e->z = fl(args[3]); } } else if (is("SET_ENTITY_HEADING")) { if (e) e->h = fl(args[2]); }
    else if (is("VI_CHEAT_SPAWN_VEHICLE")) { if (cheatWorks) { Ent q; q.model = args[0]; q.x = -9; q.y = 9; q.z = 11; if (args[1] != 1) badArgs = true; W[nextId++] = q; } }
    else if (is("_WARP_PED_OUT_OF_VEHICLE")) { if (warpWorks) goingOut = 3; } else if (is("TASK_LEAVE_VEHICLE")) { if (leaveWorks) goingOut = 20; } else if (is("IS_VEHICLE_SEAT_FREE")) out_[0] = 1;
    return out_;
}
static u32 build_() { return 1794606036u; }
static int exists_(u64 h) { return nameOfHash.count(h) != 0; }
static int tickReg(void*, shvi_tick_fn, void*) { return 0; }
static int worldAll(uint32_t, shvi_entity_ref* o, int max) { int n = 0; for (auto& w : W) if (w.first != PED && n < max) o[n++] = {w.first, 9}; return n; }
static int task_(u64, u64, const u64* c, u32 n, u64* t) {
    if (n != 13) { badArgs = true; return -1; }
    if (taskFails) return -5;
    { const Ent& m = W[inVeh ? inVeh : PED]; if (hypotf(fl(c[4]) - m.x, fl(c[4] >> 32) - m.y) > 250 || fabsf(fl(c[5]) - m.z) > 700 || taskEmpty) { memset(taskObj, 0, sizeof taskObj); taskObj[2] = 5 << 16; *t = 0x1234; return 0; } }  // far from you the real game makes nothing
    Ent e; e.model = c[0]; e.x = fl(c[4]); e.y = fl(c[4] >> 32); e.z = fl(c[5]); e.h = fl(c[6]); { u32 junk = 1; for (auto& f : wanted(Looks[job.look], job.paint)) if (!f.part) e.parts[f.slot] = junk++; } if (bodyMade) e.parts[BODY] = bodyMade; if (rearMade) e.parts[0x8D48FD33u] = rearMade; if (paintMade) e.parts[0xFDB508CBu] = paintMade; const u64 id = nextId++; W[id] = e;
    memset(taskObj, 0, sizeof taskObj); taskObj[2] = 5 << 16; if (!unreadable) { taskObj[5] = id; taskObj[6] = 9; } *t = 0x1234; return 0;
}
static int pin_(u64, u64* p) { *p = 55; return 0; } static int unpin_(u64) { return 0; } static int done_(u64, int32_t* d) { *d = 1; return 0; } static int owner_() { return ownerOk ? 0 : -3; }

static u64 simNow = 0;  // the spawner reads GetTickCount64, so the waits are shortened by moving its marks back
void TestRemove(u8* (*)(Ref16*), void (*)(u8*), u8 (*)(u8*, u32), void (*)(void*), void (*)(void*)); bool TestRemoveAt(u8*);
static u8* rLookup(Ref16* r) { if (removeLock != 1) badArgs = true; auto f = W.find(r->lo); return f == W.end() || r->hi != 9 ? nullptr : (u8*)&f->second; }
static void rDisown(u8* c) { ((Ent*)c)->disowned = true; }
static u8 rRemove(u8* c, u32) { Ent* e = (Ent*)c; removeCalls++; if (removeLock != 1 || !e->disowned) badArgs = true; if (e->doomed) return 0; if (!neverGoes) e->doomed = 1; return 1; }
static void frameEnd() {  // what is on the list goes now, whoever sits in it
    for (auto it = W.begin(); it != W.end();) if (it->second.doomed) { if (it->first == inVeh) deletedUnderMe = true; if (it->first == leftId) soonest = std::min(soonest, leftFor); deletes++; it = W.erase(it); } else ++it;
}
static void pump(int ms) {
    const u64 step = 50;
    for (int i = 0; i < ms / int(step); i++) {
        auto older = [&](u64& t) { if (t > step) t -= step; };
        older(job.since); older(job.at); older(job.asked); older(job.seatAt); older(job.placeAt); older(lastMade); older(leaveAt); older(dark.at); older(tint.at); older(gearJob.at); older(gearAt); older(leftAt); older(job.seatedAt); for (Exit* x : {&job.exit, &hop.exit, &leaveExit}) { older(x->asked); older(x->out); } for (Enter* x : {&job.enter, &hop.enter}) { older(x->first); older(x->next); } for (auto& d : dropping) { older(d.since); older(d.next); } for (auto& k : nokey) older(k.at);
        const u64 was = inVeh; tick(nullptr); if (was && was != inVeh) { leftId = was; leftFor = 0; } else leftFor += step;
        if (goingOut && !--goingOut) { leftId = inVeh; leftFor = 0; inVeh = 0; }
        if (goingIn && !--goingIn && W.count(goingTo)) inVeh = goingTo;  // the game does it some frames later
        onFootFor = inVeh ? 0 : onFootFor + step;
        frameEnd();
    }
}
static void reset() { gearJob = GearJob{}; for (int& w : gearWant) w = -1; gearSeen = gearFor = Ref{}; gearAt = 0; dark = Dark{}; tint = Tint{}; bodyMade = 0; rearMade = paintMade = 0; lateMounts = 0; W.clear(); inVeh = 0; goingOut = goingIn = 0; refuseWarp = false; onFootFor = 99999; warpWorks = leaveWorks = true; hop = Hop{}; dead = false; road = true; sea = wall = refuseSeat = refuseParts = taskFails = false; ownerOk = true; Ent p; p.z = 11; W[PED] = p; made.clear(); dropping.clear(); sitting = left = Ref{}; leftAt = 0; scriptOwnsIt = neverGoes = false; TestRemove(rLookup, rDisown, rRemove, [](void*) { removeLock++; }, [](void*) { removeLock--; }); gods.clear(); nokey.clear(); queue.clear(); job = Job{}; lastMade = 0; leaveAt = 0; Opt = Options{}; deletes = 0; deletedUnderMe = false; }
static u64 street(float x, float y) { Ent e; e.model = 0x999; e.x = x; e.y = y; e.z = 10.7f; const u64 id = nextId++; W[id] = e; return id; }
static int cars() { return int(W.size()) - 1; }
static int firstOf(int kind) { for (int i = 0; i < LookCount; i++) if (Vehs[Looks[i].veh].kind == kind) return i; return -1; }
static std::string logText() { std::string s; FILE* f = nullptr; if (!_wfopen_s(&f, (Folder + L"EmergencyMenu.log").c_str(), L"r") && f) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); } return s; }
static void picture(const std::wstring& file) {
    HDC d = CreateCompatibleDC(nullptr); BITMAPINFO bi = {}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), 1400, -1100, 1, 32, BI_RGB}; void* bits = nullptr; HBITMAP b = CreateDIBSection(d, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); SelectObject(d, b);
    RECT r = {0, 0, 1400, 1100}; HBRUSH q = CreateSolidBrush(RGB(86, 96, 88)); FillRect(d, &r, q); DeleteObject(q); int w = 0, h = 0; CHECK(TestDraw(d, &w, &h)); GdiFlush();
    FILE* f = nullptr; if (!_wfopen_s(&f, file.c_str(), L"wb") && f) { BITMAPFILEHEADER fh = {0x4D42, DWORD(54 + 1400 * h * 4), 0, 0, 54}; BITMAPINFOHEADER ih = bi.bmiHeader; ih.biHeight = -h; fwrite(&fh, 14, 1, f); fwrite(&ih, 40, 1, f); fwrite(bits, 1400 * 4, h, f); fclose(f); } DeleteDC(d); DeleteObject(b);
}

int wmain(int argc, wchar_t** argv) {
    wchar_t p[2048]; GetModuleFileNameW(nullptr, p, 2047); Folder = p; Folder.resize(Folder.find_last_of(L'\\') + 1);
    DeleteFileW(iniFile().c_str());
    static shvi_api api = {}; api.size = sizeof api; api.abi_major = 1; api.abi_minor = 10; api.game_build = build_; api.native_init = init_; api.native_push64 = push_; api.native_call = call_; api.native_exists = exists_; api.tick_register = tickReg; api.world_get_all = worldAll; api.script_native_task = task_; api.script_object_pin = pin_; api.script_object_unpin = unpin_; api.script_task_is_completed = done_; api.script_owner_tick = owner_;
    for (auto n : kNames) nameOfHash[shvi::sdk::EngineHash(n)] = n;

    // 1. the list itself
    std::set<u32> ids; std::set<int> deptsSeen, vehsSeen;
    for (int i = 0; i < LookCount; i++) {
        const Look& l = Looks[i]; ids.insert(LookId(i)); deptsSeen.insert(l.dept); vehsSeen.insert(l.veh);
        CHECK(l.dept >= 0 && l.dept < DeptCount && l.veh >= 0 && l.veh < VehCount && l.label[0]); CHECK(l.build || l.base >= 0); CHECK(l.first + l.count <= int(sizeof kFits / sizeof *kFits)); CHECK(l.paint + l.paints <= int(sizeof kPaints / sizeof *kPaints));
        for (int c = -1; c < l.paints; c++) { std::set<u32> s; for (auto& f : wanted(l, c)) { CHECK(s.insert(f.slot).second); if (f.part) partSlot[f.part] = f.slot; } CHECK(s.size() < 500); }
    }
    { int none = 0; for (int i = 0; i < LookCount; i++) { bool own = Looks[i].build != 0, prog = false, emptied = false; for (auto& f : wanted(Looks[i], -1)) if (f.slot == 0x2964C66Au) (f.part ? prog : emptied) = true; CHECK(!emptied); if (!prog && !own) { none++; printf("no light program: %s\n", nameOf(i).c_str()); } } printf("setups made from a base set without a light program: %d\n", none); }
    CHECK(int(ids.size()) == LookCount); CHECK(int(deptsSeen.size()) == DeptCount); CHECK(int(vehsSeen.size()) == VehCount);
    printf("list: %d setups, %d departments, %d vehicles\n", LookCount, DeptCount, VehCount);

    CHECK(load(&api) == SHVI_OK);
    // 2. every setup, one by one
    int right = 0;
    for (int i = 0; i < LookCount; i++) {
        reset(); Request(A_SPAWN, i, Looks[i].paints ? Looks[i].paints - 1 : -1); pump(9000);
        const int kind = Vehs[Looks[i].veh].kind; bool good = made.size() == 1 && made[0].look == i && job.st == IDLE; if (good) { Ent& e = W[made[0].v.lo]; std::string s; good = e.build == Looks[i].build && wrong(made[0].v, wanted(Looks[i], Looks[i].paints ? Looks[i].paints - 1 : -1), &s) == 0 && !e.frozen && e.own && e.dirt == 0 && e.fuel; good = good && (kind == K_TRAILER ? !inVeh : inVeh == made[0].v.lo && e.engine); }
        if (good) right++; else printf("setup %d (%s) is wrong\n", i, nameOf(i).c_str());
    }
    // 2b. the vehicles whose body comes in two versions, both ways round: the body is never touched and everything else is right
    { int two = 0, ok = 0; for (int i = 0; i < LookCount; i++) { const Look& l = Looks[i]; if (l.base < 0 || !Bases[l.base].other) continue; const Base& b = Bases[l.base]; CHECK(l.build && b.body && b.body != b.other); partSlot.clear(); for (auto& f : wanted(l, -1, true)) { CHECK(f.slot != BODY); if (f.part) partSlot[f.part] = f.slot; }
        for (int way = 0; way < 2; way++) { two++; reset(); bodyMade = way ? b.other : b.body; Request(A_SPAWN, i); pump(12000); if (made.size() != 1) continue; Ent& e = W[made[0].v.lo]; std::string s; ok += e.parts[BODY] == bodyMade && e.build == (way ? 0 : l.build) && wrong(made[0].v, wanted(l, -1, way != 0), &s) == 0 && job.st == IDLE; } }
      printf("two body versions: %d of %d right\n", ok, two); CHECK(two > 60 && ok == two);
      for (int i = 0; i < LookCount; i++) for (auto& f : wanted(Looks[i], -1, true)) { if (f.part) partSlot[f.part] = f.slot; CHECK(f.slot != BODY); } }
    for (int i = 0; i < LookCount; i++) { CHECK(strcmp(Vehs[Looks[i].veh].key, "riot") || strcmp(Depts[Looks[i].dept].name, "Bravo Security")); for (auto& f : wanted(Looks[i], -1)) if (f.part == 0x870403EAu) CHECK(!strcmp(Depts[Looks[i].dept].name, "Leonida Highway Patrol"));  /* only its own cars have it, and the mod swaps it when it finds nothing */ }
    // 2b2. pickups: the rear bumper the game made stays (also the police one), and one goes on when there is none; the clashing one is never fitted
    { int n = 0; std::set<std::string> cars; for (int i = 0; i < LookCount; i++) { u32 own = 0; for (auto& f : wanted(Looks[i], -1)) { if (f.slot == 0x8D48FD33u && f.single == 3) own = f.part; CHECK(f.slot == 0x8D48FD33u || f.single != 3); for (u32 clash : {0x329A2F16u, 0x2687A934u, 0xE3620926u, 0x21E463BFu, 0xAECCD354u}) CHECK(f.part != clash); }
        if (!own) continue; n++; cars.insert(Vehs[Looks[i].veh].key);
        for (u32 was : {0u, 0xA695E79Fu, 0x329A2F16u, 0x12345678u}) { reset(); rearMade = was; Request(A_SPAWN, i); pump(9000); CHECK(made.size() == 1); if (made.size() != 1) continue; std::string t; CHECK(W[made[0].v.lo].parts[0x8D48FD33u] == (was && was != 0xA695E79Fu ? was : own)); CHECK(wrong(made[0].v, wanted(Looks[i], -1), &t) == 0); } }
      printf("pickups that keep the game's rear bumper: %d setups of %d models\n", n, int(cars.size())); CHECK(n == 11 && cars.size() == 5); }
    // 2b4. paint is fitted as its layers, over the layers the finished build brings: a black car becomes white
    { int white = 0; for (int i = 0; i < LookCount; i++) { const Look& l = Looks[i]; for (int c = -1; c < l.paints; c++) for (auto& f : wanted(l, c, true)) CHECK(f.slot != 0x45080836u && f.slot != 0x1B060A0Cu);
        for (int c = 0; c < l.paints; c++) { int n = 0; for (auto& y : kLayers) if (y.paint == Paints[l.paint + c].part) { n++; bool in = false; for (auto& f : wanted(l, c)) in |= f.slot == y.slot && f.part == y.part; CHECK(in); } CHECK(n == 6); }
        const std::string d = Depts[l.dept].name, k = Vehs[l.veh].key; if (!((d == "Kelly County Sheriff" && k == "bison1800") || (d == "Vice-Dale Police" && k == "granger"))) continue;
        reset(); paintMade = 0x8C773885u; Request(A_SPAWN, i); pump(9000); CHECK(made.size() == 1); if (made.size() == 1) { CHECK(W[made[0].v.lo].parts[0xFDB508CBu] == 0x07446F7Bu); white++; } }
      printf("black builds that end up white: %d\n", white); CHECK(white == 3); CHECK(logText().find("body colour on it: 07446F7B, wanted 07446F7B") != std::string::npos); }
    // 2b5. a white body that comes out black is painted once more; one that is right, or meant to be dark, is left alone
    { int l = -1, q = 0; for (int i = 0; i < LookCount; i++) if (!strcmp(Depts[Looks[i].dept].name, "Kelly County Sheriff") && !strcmp(Vehs[Looks[i].veh].key, "bison1800")) l = i; CHECK(l >= 0);
      reset(); paintMade = 0x8C773885u; bodyRgb = 0x0D0D0D; painted = 0; Request(A_SPAWN, l); pump(16000); CHECK(painted == 1 && bodyRgb == 0xD7D7D7);
      reset(); bodyRgb = 0xC8C8C8; painted = 0; Request(A_SPAWN, l); { int s = 0; for (; s < 30 && !tint.step; s++) pump(1000); printf("first look at the colour after %d s\n", s); } pump(5000); if (painted || valid(tint.v)) printf("painted %d, still looking %d, step %d, job %d\n", painted, valid(tint.v), tint.step, job.st); CHECK(painted == 0 && !valid(tint.v));
      for (int i = 0; i < LookCount; i++) if (!strcmp(Vehs[Looks[i].veh].key, "reclaimer") || !strcmp(Depts[Looks[i].dept].name, "Vice City Courthouse")) { reset(); q++; Request(A_SPAWN, i); pump(16000); CHECK(made.size() == 1 && !W[made[0].v.lo].parts.count(PROGRAM) && !W[made[0].v.lo].siren); }
      printf("setups without lights or siren checked: %d\n", q); CHECK(q == 5); bodyRgb = 0xD7D7D7; }
    // 2b3. the Patriots with a gun on the roof
    { int gun = 0, plain = 0; for (int i = 0; i < LookCount; i++) if (!strcmp(Vehs[Looks[i].veh].key, "patriot3")) { bool roof = false, turret = false; for (auto& f : wanted(Looks[i], -1)) { roof |= f.part == 0x35873526u; turret |= f.part == 0x2534D3DBu; } const bool named = strstr(Looks[i].label, "oof gun") != nullptr; CHECK(roof == named && turret == named); (named ? gun : plain)++; } CHECK(gun == 3 && plain == 3); }
    // 2c. a light program that finds nothing at first is put on again; one that never works is left on after a few tries
    { int l = -1; for (int i = 0; i < LookCount; i++) if (!strcmp(Vehs[Looks[i].veh].key, "buffalo6") && !strcmp(Depts[Looks[i].dept].name, "Leonida Highway Patrol")) l = i; CHECK(l >= 0);
      reset(); lateMounts = 3; Request(A_SPAWN, l); pump(20000); CHECK(made.size() == 1 && patterns(made[0].v) == "1234" && !valid(dark.v) && W[made[0].v.lo].parts[PROGRAM] == 0x870403EAu);
      reset(); lateMounts = 99; Request(A_SPAWN, l); pump(30000); CHECK(made.size() == 1 && !valid(dark.v) && W[made[0].v.lo].parts[PROGRAM] == 0x5603AC09u);
      reset(); lateMounts = 99; Request(A_SPAWN, l); pump(6500); Request(A_DELETE_ALL); Request(A_DELETE_MINE); pump(20000); CHECK(!valid(dark.v)); }
    CHECK(right == LookCount); printf("each setup in the pretend game: %d of %d right\n", right, LookCount);

    // 3. the options
    const int car = firstOf(K_CAR), boat = firstOf(K_BOAT), heli = firstOf(K_HELI);
    reset(); Opt.getIn = 0; for (int i = 0; i < 3; i++) { Request(A_SPAWN, car); pump(9000); } CHECK(cars() == 1 && made.size() == 1);                       // replace the last one
    reset(); Opt.getIn = 0; Opt.before = B_KEEP; for (int i = 0; i < 4; i++) { Request(A_SPAWN, car); pump(9000); } CHECK(cars() == 4);                    // keep them
    { for (auto& a : W) for (auto& b : W) if (a.first < b.first && a.first != PED && b.first != PED) CHECK(fabsf(a.second.x - b.second.x) > 2 || fabsf(a.second.y - b.second.y) > 5); }
    Opt.limit = 2; Request(A_SPAWN, car); pump(9000); CHECK(cars() == 2);                                                                                // the limit
    Opt.before = B_REMOVE_ALL; Request(A_SPAWN, car); pump(9000); CHECK(cars() == 1);                                                                    // remove them all
    reset(); inVeh = street(0, 0); W[inVeh].speed = 20; { const u64 old = inVeh; Request(A_SPAWN, car); pump(9000); CHECK(!W.count(old) && cars() == 1 && inVeh == made[0].v.lo && !deletedUnderMe); CHECK(fabsf(W[inVeh].x) < .1f && fabsf(W[inVeh].y) < .1f && W[inVeh].speed == 20); }  // replace the one you sit in
    reset(); inVeh = street(0, 0); Opt.seated = S_LEAVE; { const u64 old = inVeh; Request(A_SPAWN, car); pump(9000); CHECK(W.count(old) && !W[old].frozen && cars() == 2 && inVeh != old); }
    reset(); inVeh = street(0, 0); Opt.seated = S_LEAVE; Opt.getIn = 0; { const u64 old = inVeh; Request(A_SPAWN, car); pump(9000); CHECK(W.count(old) && !W[old].frozen && inVeh == old); }
    reset(); inVeh = street(0, 0); refuseSeat = true; { const u64 old = inVeh; Request(A_SPAWN, car); pump(30000); CHECK(W.count(old) && !W[old].frozen && !inVeh && cars() == 2 && job.st == IDLE); }  // the game will not seat you: the old one stays
    for (int seat = 0; seat < 2; seat++) { reset(); refuseWarp = true; if (seat) inVeh = street(0, 0); Request(A_SPAWN, car); pump(20000); CHECK(cars() == 1 && made.size() == 1 && inVeh == made[0].v.lo && job.st == IDLE); }  // then you walk to it
    reset(); refuseWarp = true; { const u64 s = street(5, 5); Request(A_IN_NEAREST); pump(9000); CHECK(inVeh == s && !valid(hop.to)); }
    // out of the old vehicle first, also when the game is slow at it; when you cannot get out nothing is forced
    reset(); inVeh = street(0, 0); warpWorks = false; { const u64 old = inVeh; Request(A_SPAWN, car); pump(14000); CHECK(!W.count(old) && made.size() == 1 && inVeh == made[0].v.lo && job.st == IDLE); }
    reset(); inVeh = street(0, 0); warpWorks = leaveWorks = false; { const u64 old = inVeh; Request(A_SPAWN, car); pump(16000); CHECK(W.count(old) && !W[old].frozen && inVeh == old && cars() == 2 && job.st == IDLE && dropping.empty()); Request(A_DELETE_MINE); pump(9000); CHECK(W.count(old) && inVeh == old && !leaveAt); }
    reset(); inVeh = street(0, 0); warpWorks = false; { const u64 old = inVeh; Request(A_DELETE_MINE); pump(9000); CHECK(!W.count(old) && !inVeh); }
    reset(); inVeh = street(0, 0); Request(A_SPAWN, car); pump(1000); dead = true; pump(500); CHECK(job.st == IDLE); dead = false; pump(500); CHECK(!halted);
    reset(); Opt.getIn = 0; Request(A_SPAWN, car); pump(9000); { Ent& e = W[made[0].v.lo]; CHECK(e.y > 3 && fabsf(e.x) < 1); }
    reset(); Opt.getIn = 0; Opt.place = P_BESIDE; Request(A_SPAWN, car); pump(9000); { Ent& e = W[made[0].v.lo]; CHECK(fabsf(e.x) > 2 && fabsf(e.y) < 1); }
    reset(); Opt.getIn = 0; Opt.place = P_BEHIND; Opt.distance = 10; Request(A_SPAWN, car); pump(9000); { Ent& e = W[made[0].v.lo]; CHECK(e.y < -13); }
    reset(); Opt.getIn = 0; Opt.facing = F_TOWARDS; Request(A_SPAWN, car); pump(9000); CHECK(fabsf(fabsf(W[made[0].v.lo].h) - 180) < 1);
    reset(); Opt.getIn = 0; Opt.place = P_ROAD; Request(A_SPAWN, car); pump(9000); { Ent& e = W[made[0].v.lo]; CHECK(fabsf(e.x - 30) < .5f && fabsf(e.y - 30) < .5f); }
    reset(); Opt.getIn = 0; Opt.place = P_ROAD; street(30, 30); Request(A_SPAWN, car); pump(9000); { Ent& e = W[made[0].v.lo]; CHECK(fabsf(e.x - 30) < .5f && e.y > 34); }  // the road spot is taken
    reset(); Opt.getIn = 0; Opt.place = P_ROAD; road = false; Request(A_SPAWN, car); pump(9000); CHECK(made.size() == 1 && W[made[0].v.lo].y < 20);
    reset(); Opt.getIn = 0; wall = true; Request(A_SPAWN, car); pump(9000); CHECK(made.size() == 1);
    reset(); Request(A_SPAWN, boat); pump(9000); { Ent& e = W[made[0].v.lo]; CHECK(hypotf(e.x, e.y) > 58 && e.z > 12); }
    reset(); Opt.air = 1; Request(A_SPAWN, heli); pump(9000); { Ent& e = W[made[0].v.lo]; CHECK(e.z > 155 && inVeh == made[0].v.lo && !e.frozen && e.engine); }
    reset(); Opt.lights = 1; Opt.god = 1; Request(A_SPAWN, car); pump(9000); { Ent& e = W[inVeh]; CHECK(e.siren && e.god); }
    reset(); refuseParts = true; { int l = -1; for (int i = 0; i < LookCount; i++) if (Looks[i].count > 3) l = i; Request(A_SPAWN, l); pump(12000); CHECK(made.size() == 1 && job.st == IDLE); CHECK(logText().find("parts are not as wanted") != std::string::npos); }
    reset(); taskFails = true; inVeh = street(0, 0); Request(A_SPAWN, car); pump(9000); CHECK(cars() == 1 && !W[inVeh].frozen && job.st == IDLE);
    cheatWorks = true; for (int seat = 0; seat < 2; seat++) { reset(); taskFails = true; const u64 other = street(-12, 14); W[other].model = Vehs[Looks[car].veh].model; if (seat) inVeh = street(0, 0); const u64 old = inVeh; Request(A_SPAWN, car); pump(14000); CHECK(made.size() == 1 && inVeh == made[0].v.lo && inVeh != other && W.count(other) && cars() == 2 && (!old || !W.count(old))); }
    reset(); taskEmpty = true; Request(A_SPAWN, car); pump(14000); CHECK(made.size() == 1 && inVeh == made[0].v.lo); taskEmpty = false;  // the task ends with nothing: the cheat is used
    reset(); Opt.getIn = 0; W[PED].x = -212.5f; W[PED].y = 2520; W[PED].h = 90; Request(A_SPAWN, car); pump(9000); CHECK(made.size() == 1); { Ent& e = W[made[0].v.lo]; CHECK(e.x < -215 && e.x > -222 && fabsf(e.y - 2520) < 1 && fabsf(e.h - 90) < 1); }  // a real place on the map, facing west
    cheatWorks = false; reset(); unreadable = true; { const u64 other = street(3, 9); W[other].model = Vehs[Looks[car].veh].model; Request(A_SPAWN, car); pump(12000); CHECK(made.size() == 1 && inVeh == made[0].v.lo && inVeh != other); } unreadable = false;  // the usual case in the real game
    reset(); dead = true; Request(A_SPAWN, car); pump(3000); CHECK(cars() == 0);
    // a vehicle that should go: the game's own way whoever owns it, the plain call without that, and out of sight when nothing helps
    for (int seat = 0; seat < 2; seat++) { reset(); if (seat) inVeh = street(0, 0); else Opt.getIn = 0; for (int i = 0; i < 5; i++) { Request(A_SPAWN, car); pump(9000); CHECK(cars() == 1 && made.size() == 1 && dropping.empty() && job.st == IDLE && !job.placeAt); } CHECK(!removeLock); }
    printf("an old vehicle goes %llu ms after you left it, at the earliest\n", soonest); CHECK(soonest >= 600 && soonest < 1600);  // not in the moment you leave its seat
    reset(); TestRemove(nullptr, nullptr, nullptr, nullptr, nullptr); scriptOwnsIt = true; Opt.getIn = 0; for (int i = 0; i < 3; i++) { Request(A_SPAWN, car); pump(9000); } CHECK(cars() == 1);
    reset(); neverGoes = true; Opt.getIn = 0; Request(A_SPAWN, car); pump(9000); { const u64 a = made[0].v.lo; Request(A_SPAWN, car); pump(12000); CHECK(W.count(a) && W[a].z < -900 && dropping.empty() && made.size() == 1); }
    { const std::string s = logText(); CHECK(s.find("the game's own removal)") != std::string::npos && s.find("the plain call)") != std::string::npos && s.find("far below the map") != std::string::npos); }
    // 4. the buttons
    reset(); Request(A_SPAWN, car); pump(9000); Request(A_LIGHTS); pump(100); CHECK(W[inVeh].siren); Request(A_LIGHTS); pump(100); CHECK(!W[inVeh].siren); Request(A_GOD); pump(100); CHECK(W[inVeh].god); Request(A_GOD); pump(100); CHECK(!W[inVeh].god); Request(A_ENGINE); pump(100); CHECK(!W[inVeh].engine); Request(A_ENGINE); pump(100); CHECK(W[inVeh].engine);
    for (Ask a : {A_REPAIR, A_WASH, A_FLIP, A_FUEL, A_SOUND, A_OWN, A_UNLOCK, A_TRACKER}) Request(a); pump(100);
    Request(A_DELETE_LAST); pump(500); CHECK(cars() == 1); Request(A_DELETE_MINE); pump(3000); CHECK(cars() == 0 && !inVeh && !deletedUnderMe);
    reset(); Opt.getIn = 0; Opt.before = B_KEEP; Request(A_SPAWN, car); pump(9000); Request(A_SPAWN, car); pump(9000); W[made[1].v.lo].x = 300; Request(A_BRING_LAST); pump(300); CHECK(fabsf(W[made[1].v.lo].x) < 20); Request(A_IN_LAST); pump(300); CHECK(inVeh == made[1].v.lo); { const u64 s = street(5, 5), was = inVeh; W[was].x = 0; W[was].y = 0; Request(A_IN_NEAREST); pump(1500); CHECK(inVeh && inVeh != was); W.erase(s); Request(A_IN_LAST); pump(1500); CHECK(inVeh == made[1].v.lo); } TestRemove(nullptr, nullptr, nullptr, nullptr, nullptr); scriptOwnsIt = true; ownerOk = false; Request(A_DELETE_ALL); pump(500); CHECK(cars() == 2); ownerOk = true; pump(500); CHECK(cars() == 1);
    reset(); { const u64 s = street(5, 5); Request(A_IN_NEAREST); pump(300); CHECK(inVeh == s); }
    // equipment: every choice of every body goes on, changes and comes off, one after another, and what has no place is refused
    for (int g = 0; g < GEARS; g++) for (int k = 0; k < 3; k++) if (Gear[g].o[k].part) partSlot[Gear[g].o[k].part] = Gear[g].slot;
    { std::set<u32> bodies; for (auto& f : kGearFits) { bodies.insert(f.body); CHECK(f.gear >= 0 && f.gear < GEARS && f.choice >= 0 && f.choice < 3 && Gear[f.gear].o[f.choice].part); }
      int tried = 0; CHECK(bodies.size() == 12);
      for (u32 b : bodies) {
        reset(); inVeh = street(0, 0); const u64 id = inVeh; W[id].parts[BODY] = b; W[id].parts[0x12345678u] = 5; pump(3000);
        for (auto& f : kGearFits) if (f.body == b) { Request(A_GEAR, f.gear, f.choice + 1); pump(4500); CHECK(W[id].parts[Gear[f.gear].slot] == Gear[f.gear].o[f.choice].part); CHECK(gearNow[f.gear] == f.choice + 1 && gearJob.gear < 0); tried++; }
        for (int g = 0; g < GEARS; g++) { Request(A_GEAR, g, 0); } pump(12000); for (int g = 0; g < GEARS; g++) CHECK(!W[id].parts.count(Gear[g].slot) || !W[id].parts[Gear[g].slot]);
        CHECK(W[id].parts[BODY] == b && W[id].parts[0x12345678u] == 5);
      }
      printf("equipment: %d choices on %d bodies\n", tried, int(bodies.size())); }
    reset(); inVeh = street(0, 0); { const u64 id = inVeh; W[id].parts[BODY] = 0xF04D760Eu; pump(3000); Request(A_GEAR, 0, 1); Request(A_GEAR, 2, 2); pump(5000); CHECK(!W[id].parts.count(Gear[0].slot) && !W[id].parts.count(Gear[2].slot));  // no place for these on this body
      W[id].parts[Gear[1].slot] = 0x777; Request(A_GEAR, 1, 1); pump(400); CHECK(!W[id].parts.count(Gear[1].slot)); pump(4000); CHECK(W[id].parts[Gear[1].slot] == Gear[1].o[0].part);  // a part of another kind there goes first
      Request(A_GEAR, 9, 1); Request(A_GEAR, 1, 7); pump(500); refuseParts = true; Request(A_GEAR, 2, 1); pump(4500); CHECK(gearJob.gear < 0 && gearNow[2] == 0 && logText().find("wanted Type 1, on it now None") != std::string::npos); refuseParts = false;
      Request(A_GEAR, 2, 1); pump(200); W.erase(id); inVeh = 0; pump(3000); CHECK(gearJob.gear < 0 && !halted); }  // the vehicle goes away in the middle of it
    reset(); inVeh = street(0, 0); { const u64 a = inVeh; W[a].parts[BODY] = 0x86008E67u; pump(3000); Request(A_GEAR, 0, 1); Request(A_SPAWN, car); pump(15000); CHECK(job.st == IDLE && gearJob.gear < 0 && made.size() == 1 && inVeh == made[0].v.lo && !W[inVeh].parts.count(Gear[0].slot)); }  // a new vehicle at the same time
    reset(); Request(A_GEAR, 0, 1); pump(1000); CHECK(gearWant[0] < 0);  // on foot
    CHECK(!direct); CHECK(!tooSoon); CHECK(!twice); CHECK(!badArgs); CHECK(!halted); CHECK(!deletedUnderMe); for (auto n : kNames) if (!asked.count(n)) printf("not used by any test: %s\n", n);

    // 5. settings file
    Opt = Options{}; Opt.place = P_ROAD; Opt.limit = 33; Favourites = {LookId(3), LookId(9)}; CHECK(SaveSettings()); Opt = Options{}; Favourites.clear(); LoadSettings(); CHECK(Opt.place == P_ROAD && Opt.limit == 33 && Favourites.size() == 2 && Favourites[1] == LookId(9)); Opt = Options{}; Favourites.clear(); Recent.clear();

    // 6. the game's own part functions, read from the real program file (nothing of it is run)
    if (argc > 1) { HMODULE g = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES); CHECK(g != nullptr); const char* why = ""; const bool k = g && PartsDecode((u8*)g, &why); CHECK(k); const char* rw = ""; CHECK(g && RemoveDecode((u8*)g, &rw) && TestRemoveAt((u8*)g));
        if (g) {  // the same with another mod's jump at the start of every function concerned; and a real change is still noticed
            auto poke = [&](u32 at, const char* b, size_t n) { DWORD o; if (VirtualProtect((u8*)g + at, n, PAGE_EXECUTE_WRITECOPY, &o)) { memcpy((u8*)g + at, b, n); VirtualProtect((u8*)g + at, n, o, &o); } };
            char keep[14]; memcpy(keep, (u8*)g + 0x9EA7E0, 14);
            for (u32 at : {0x4A80530u, 0x4AB70F0u, 0x1D291E0u, 0xD35050u, 0xB82DB0u, 0x9EA7E0u}) poke(at, "\xFF\x25\x00\x00\x00\x00\x11\x22\x33\x44\x55\x66\x77\x00", 14);
            CHECK(memcmp(keep, (u8*)g + 0x9EA7E0, 14)); CHECK(RemoveDecode((u8*)g, &rw) && TestRemoveAt((u8*)g));
            poke(0x1D291E0 + 0x47, "\x90", 1); CHECK(!RemoveDecode((u8*)g, &rw) && strstr(rw, "owner check"));
            for (u32 at : {0x4A7E390u, 0x4ABE000u, 0x3D1E490u, 0x3D1E560u, 0x4AA5360u, 0x3D1E200u, 0x4E68150u}) poke(at, "\xFF\x25\x00\x00\x00\x00\x11\x22\x33\x44\x55\x66\x77\x00", 14);
            CHECK(PartsDecode((u8*)g, &why)); CHECK(TestPartsAt((u8*)g)); for (u32 at : {0x4A7E390u, 0x4ABE000u, 0x3D1E490u, 0x3D1E560u, 0x4AA5360u, 0x3D1E200u}) poke(at, "\xE9\x11\x22\x33\x44", 5);
            CHECK(PartsDecode((u8*)g, &why)); CHECK(TestPartsAt((u8*)g));
            { char was[3]; memcpy(was, (u8*)g + 0x3D1E560 + 0x20, 3); poke(0x3D1E560 + 0x20, "\x90\x90\x90", 3); CHECK(!PartsDecode((u8*)g, &why) && strstr(why, "own part list")); poke(0x3D1E560 + 0x20, was, 3); CHECK(PartsDecode((u8*)g, &why)); }
        } const char* w2 = ""; const u64 t0 = GetTickCount64(); CHECK(!PartsFind(&w2) && strstr(w2, "not loaded yet")); printf("finding it in memory: \"%s\" (right for a file that is not running), %llu ms\n", w2, GetTickCount64() - t0); printf("part functions in the real game file: %s %s\n", k ? "all found" : "NOT found:", why); }

    CHECK(TestParts());  // putting on, taking off, the marks and the lock, with a pretend part list

    // 7. the menu
    reset(); CHECK(DrawInit()); TestOpen(); const std::wstring dir = argc > 2 ? std::wstring(argv[2]) + L"\\" : L"";
    auto shot = [&](const wchar_t* n) { if (!dir.empty()) picture(dir + n + L".bmp"); };
    tick(nullptr); CHECK(TestPage() == "Vehicles"); shot(L"1-vehicles"); TestKey(VK_DOWN); TestKey(VK_DOWN); TestKey(VK_RETURN); CHECK(TestPage() == Depts[1].name); TestKey(VK_DOWN); TestKey(VK_SPACE); CHECK(Favourites.size() == 1); shot(L"2-department");
    TestKey(VK_RETURN); CHECK(!asks.empty() && asks.back().what == A_SPAWN && Looks[asks.back().look].dept == 1); CHECK(Recent.size() == 1); TestKey(VK_BACK); CHECK(TestPage() == "Vehicles"); TestKey(VK_UP); TestKey(VK_UP); TestKey(VK_RETURN); CHECK(TestPage() == "By vehicle"); shot(L"3-by-vehicle"); TestKey(VK_RETURN); shot(L"4-vehicle"); TestKey(VK_BACK); TestKey(VK_BACK); TestKey(VK_BACK);
    TestKey(VK_DOWN); CHECK(TestPage() == "Favourites" && TestRows() == 1); shot(L"5-favourites"); TestKey(VK_DOWN); CHECK(TestPage() == "Recent"); TestKey(VK_DOWN); pump(9000); tick(nullptr); CHECK(TestPage() == "My vehicle"); TestKey(VK_RETURN); shot(L"6-my-vehicle"); TestKey(VK_BACK);
    TestKey(VK_DOWN); CHECK(TestPage() == "Spawning"); TestKey(VK_RETURN); const int b0 = Opt.before; TestKey(VK_RIGHT); CHECK(Opt.before != b0); shot(L"7-spawning"); for (int i = 0; i < 9; i++) TestKey(VK_DOWN); shot(L"8-spawning-2"); TestKey(VK_BACK); TestKey(VK_DOWN); TestKey(VK_RETURN); shot(L"9-menu"); CHECK(TestRow() == "Key that opens this menu|Pause"); TestPick(); CHECK(TestRow() == "Key that opens this menu|Press a key"); CHECK(!TestPickDone()); KeyMessage(VK_SPACE, true); CHECK(!TestPickDone()); KeyMessage(VK_SCROLL, true); CHECK(TestPickDone() && Opt.key == VK_SCROLL); Opt.key = VK_PAUSE;
    int walked = 0; for (int d = 0; d < DeptCount; d++) { TestKey(VK_BACK); TestKey(VK_BACK); /* closes on the left list */ break; }
    TestOpen(); TestKey(VK_DOWN); CHECK(TestPage() == "Vehicles"); TestKey(VK_RETURN); for (int d = 0; d < DeptCount; d++) { TestKey(VK_DOWN); TestKey(VK_RETURN); if (TestPage() == Depts[d].name) walked++; { static int n = 10; bool c = false; for (int i = 0; i < LookCount; i++) c |= Looks[i].dept == d && Looks[i].paints > 2; if (c && n < 14) { for (int q = 0; q < 40 && TestRow().find("|") == TestRow().size() - 1; q++) TestKey(VK_DOWN); TestKey(VK_RIGHT); shot((std::to_wstring(n++) + L"-colours").c_str()); } } TestKey(VK_BACK); } CHECK(walked == DeptCount);
    reset(); inVeh = street(0, 0); W[inVeh].parts[BODY] = 0x964A9DD9u; W[inVeh].parts[Gear[0].slot] = Gear[0].o[1].part; pump(3000); TestOpen(); for (int i = 0; i < 6; i++) TestKey(VK_BACK); TestOpen(); pump(1500); { gearAt = 0; const u64 t = GetTickCount64(); while (GetTickCount64() - t < 450) { Sleep(50); tick(nullptr); } }
    { for (int i = 0; i < 12 && TestPage() != "My vehicle"; i++) TestKey(VK_DOWN); CHECK(TestPage() == "My vehicle"); TestKey(VK_RETURN); for (int i = 0; i < 30 && TestPage() != "Equipment"; i++) { if (TestRow().rfind("Equipment|", 0) == 0) TestKey(VK_RETURN); else TestKey(VK_DOWN); }
      CHECK(TestPage() == "Equipment"); CHECK(TestRows() == 5 && TestRow() == "Plate readers|At the rear"); shot(L"9-equipment"); TestKey(VK_RIGHT); CHECK(!asks.empty() && asks.back().what == A_GEAR && asks.back().look == 0 && asks.back().paint == 3);
      pump(5000); CHECK(W[inVeh].parts[Gear[0].slot] == Gear[0].o[2].part); TestKey(VK_RIGHT); pump(5000); CHECK(!W[inVeh].parts.count(Gear[0].slot)); TestKey(VK_LEFT); pump(5000); CHECK(W[inVeh].parts[Gear[0].slot] == Gear[0].o[2].part);
      TestKey(VK_BACK); CHECK(TestPage() == "My vehicle" && TestRow().rfind("Equipment|", 0) == 0); }
    DeleteFileW(iniFile().c_str());
    printf("%d checks passed, %d failed\n", passes, fails); return fails != 0;
}
