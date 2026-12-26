// SPDX-License-Identifier: GPL-3.0-or-later
// Taking any part off a vehicle and putting any part on.
//
// The method and the reading of the game's code are ViceHook's (src/vehparts.cpp, docs/research/vehicle-parts.md),
// used under its MIT licence; the full notice is in LICENSES.md:
//   the add-a-part and remove-a-part natives only take records marked "alone" (the byte at +0x19). The parts a finished
//   build is made of are not marked, so the natives leave them where they are. Here the records concerned are marked for
//   the length of one call, under the natives' own lock, and put back straight after.
// Every address is read out of the two natives' code and checked on the way, so an unexpected game build switches this off.
#include "common.h"

namespace {
constexpr u32 kAddHandler = 0x4A7E390;  // build 1794606036; game.cpp checks the build number first
constexpr u32 kAddBody = 0x4ABE000, kRemoveBody = 0x4AA5360, kRemove = 0x3D1E200, kCatalogue = 0xAB83EB8;

struct Code {
    u8 *lock, *lockFn, *unlockFn, *lookup, *comp, *catalogue, *recordBase, *apply, *remove;
    u32 objId, count, list, waitOn, waitOff;
} D;
volatile bool ok_ = false;

u8* rel(u8* at, int len) { return at + len + *reinterpret_cast<int32_t*>(at + len - 4); }
u8* find(u8* from, size_t n, const char* what, size_t len) {
    for (size_t i = 0; i + len <= n; i++) if (!memcmp(from + i, what, len)) return from + i;
    return nullptr;
}
#define FIND(from, n, text) find(from, n, text, sizeof(text) - 1)

bool decode(u8* g, const char** why) {
    __try {
        u8* h = g + kAddHandler;
        // Another mod may have put its own jump at the start of any of these functions: the call then goes through that mod and
        // on to the game. So their first bytes are never looked at, only what comes after.
        *why = "the add-a-part call is not as expected (another game version)";
        u8* p = FIND(h, 0x30, "\x48\x8D\x3D");
        if (!p || p[7] != 0x48 || p[10] != 0xE8) return false;
        D.lock = rel(p, 7); D.lockFn = rel(p + 10, 5);
        p = FIND(h, 0x50, "\xC5\xF8\x29\x01\xE8");
        u8* tail = FIND(h, 0x60, "\x5F\x5E\xE9");
        if (!p || !tail) return false;
        u8* add = rel(p + 4, 5); D.unlockFn = rel(tail + 2, 5);
        if (add != g + kAddBody) return false;
        *why = "the add-a-part function has changed";
        p = FIND(add, 0x30, "\x89\xD6\xE8"); if (!p) return false;
        D.lookup = rel(p + 2, 5);
        p = FIND(add, 0x40, "\x8B\x88"); if (!p || p[6] != 0xE8) return false;
        D.objId = *reinterpret_cast<u32*>(p + 2); D.comp = rel(p + 6, 5);
        p = FIND(add, 0x50, "\x89\xF2\x48\x83\xC4"); if (!p || p[6] != 0x5E || p[7] != 0xE9) return false;
        u8* part = rel(p + 7, 5);
        *why = "the part list lookup has changed";
        D.catalogue = g + kCatalogue;
        if (!memcmp(part + 2, "\x48\x8B\x05", 3) && rel(part + 2, 7) != D.catalogue) return false;
        p = FIND(part, 0x50, "\x4C\x8B\x15"); if (!p) return false;
        D.recordBase = rel(p, 7);
        if (!FIND(part, 0x40, "\x44\x8B\x40\x14") || !FIND(part, 0x40, "\x4C\x8B\x48\x18") || !FIND(part, 0x60, "\x39\x56\x20") || !FIND(part, 0xD0, "\x80\x78\x19\x01")) return false;
        p = FIND(part, 0xD0, "\x41\xB1\x01\x5F\x5E\xE9"); if (!p) return false;
        D.apply = rel(p + 5, 5);
        *why = "a vehicle's own part list has changed";
        p = FIND(D.apply, 0x40, "\x8B\x89");
        u8* q = FIND(D.apply, 0x40, "\x48\x8B\x96");
        u8* r = FIND(D.apply, 0x50, "\x48\x8B\x86");
        u8* s = r ? FIND(r + 7, 0x50, "\x48\x8B\x86") : nullptr;
        if (!p || !q || !r || !s) return false;
        D.count = *reinterpret_cast<u32*>(p + 2); D.list = *reinterpret_cast<u32*>(q + 3);
        D.waitOff = *reinterpret_cast<u32*>(r + 3); D.waitOn = *reinterpret_cast<u32*>(s + 3);
        if (D.list != D.count + 4 || D.waitOff != D.waitOn + 8) return false;
        *why = "the remove-a-part function has changed";
        u8* rm = g + kRemoveBody;
        p = FIND(rm, 0x50, "\x89\xF2\x45\x31\xC0\x48\x83\xC4"); if (!p || p[9] != 0x5E || p[10] != 0xE9) return false;
        D.remove = rel(p + 10, 5);
        if (D.remove != g + kRemove) return false;
        *why = "";
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { *why = "reading the game's part functions failed"; return false; }
}

u32 idOf(const u8* rec) { return *reinterpret_cast<const u32*>(rec + 0x20); }
constexpr u32 kMax = 4096;
u8* markedRec[kMax]; u8 markedWas[kMax]; u32 markedN = 0;  // only used under the natives' lock
void mark(u8* rec) {
    if (!rec || rec[0x19] == 1 || markedN >= kMax) return;
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery(rec + 0x19, &m, sizeof m) || !(m.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE))) return;
    markedRec[markedN] = rec; markedWas[markedN++] = rec[0x19]; rec[0x19] = 1;
}
void unmark() { while (markedN) { markedN--; markedRec[markedN][0x19] = markedWas[markedN]; } }

constexpr int kCap = 512;
u8* offRec[kCap]; u8* onRec[kCap];
void records(const u32* off, int nOff, const u32* on, int nOn) {  // one walk through the game's part list for all of them
    u8* cat = *reinterpret_cast<u8**>(D.catalogue); u8* base = *reinterpret_cast<u8**>(D.recordBase);
    if (!cat || !base) return;
    const u32 n = *reinterpret_cast<u32*>(cat + 0x14); const u32* at = *reinterpret_cast<u32**>(cat + 0x18);
    for (u32 i = 0; i < n; i++) {
        u8* rec = at[i] ? base + at[i] : nullptr;
        if (!rec) continue;
        const u32 id = idOf(rec);
        for (int k = 0; k < nOff; k++) if (off[k] == id && !offRec[k]) offRec[k] = rec;
        for (int k = 0; k < nOn; k++) if (on[k] == id && !onRec[k]) onRec[k] = rec;
    }
}
u8* component(const Ref16& v) {
    u8* obj = reinterpret_cast<u8* (*)(const Ref16*)>(D.lookup)(&v);
    return obj ? reinterpret_cast<u8* (*)(u32)>(D.comp)(*reinterpret_cast<u32*>(obj + D.objId)) : nullptr;
}
int body(const Ref16& v, const u32* off, int nOff, const u32* on, int nOn, int* unknown) {
    u8* c = component(v);
    if (!c) return -2;
    records(off, nOff, on, nOn);
    for (int i = 0; i < nOff; i++) {
        if (!offRec[i]) continue;
        mark(offRec[i]);
        __try { reinterpret_cast<void (*)(u8*, u32, u32)>(D.remove)(c, off[i], 0); } __finally { unmark(); }
    }
    int done = 0;
    for (int i = 0; i < nOn; i++) {
        if (!onRec[i]) { ++*unknown; continue; }
        const u8 expand = onRec[i][0x19] == 1;  // a part that stands for several others is put on as those
        const u32 n = *reinterpret_cast<u32*>(c + D.count);
        u8** list = *reinterpret_cast<u8***>(c + D.list);
        for (u32 k = 0; k < n && n <= kMax; k++) mark(list[k]);  // so the one in its place comes off
        __try { reinterpret_cast<void (*)(u8*, u8*, u32, u8)>(D.apply)(c, onRec[i], 0, expand); } __finally { unmark(); }
        done++;
    }
    return done;
}
}  // namespace

// ---- taking a vehicle out of the world ----
// DELETE_VEHICLE only works for the script that owns the vehicle: it compares the owner with the script running at that
// moment and returns without a word when they differ (seen in the game: 9 of 9 vehicles stayed, also after
// SET_ENTITY_AS_MISSION_ENTITY). Behind that comparison it does two things: it takes the vehicle away from its owner, and
// it puts it on the game's list of things to remove. These two are called here, under the native's own lock.
namespace {
constexpr u32 kDeleteHandler = 0x4A80530, kDeleteBody = 0x4AB70F0, kDeleteChecked = 0x1D291E0, kLookup = 0xD35050, kDisown = 0xB82DB0, kQueueRemove = 0x9EA7E0;  // build 1794606036
struct { u8 *lock, *lockFn, *unlockFn, *lookup, *disown, *remove; } R;
volatile bool removeOk_ = false; const char* removeWhy_ = "not looked at yet";
// Other mods put a jump at the start of some of these functions (a hook, seen on the last one). That is fine: the call then
// goes through that mod and on to the game. So the first bytes of a function are never looked at, only the calls inside.
bool decodeRemove(u8* g, const char** why) {
    __try {
        u8* h = g + kDeleteHandler;
        *why = "the delete call has changed";
        if (memcmp(h + 0x0F, "\x48\x8D\x3D", 3) || h[0x19] != 0xE8 || h[0x24] != 0xE8 || h[0x32] != 0xE9) return false;
        R.lock = rel(h + 0x0F, 7); R.lockFn = rel(h + 0x19, 5); R.unlockFn = rel(h + 0x32, 5);
        u8* b = rel(h + 0x24, 5);
        *why = "the function behind the delete call has changed";
        if (b != g + kDeleteBody || memcmp(b + 0x1E, "\x48\x8D\x4C\x24\x20\xE8", 6) || memcmp(b + 0x2D, "\x48\x89\xC1\x31\xD2\xE8", 6)) return false;
        R.lookup = rel(b + 0x23, 5);
        u8* c = rel(b + 0x32, 5);
        *why = "the owner check has changed";
        if (c != g + kDeleteChecked || memcmp(c + 0x3F, "\x48\x89\xF1\xE8", 4) || memcmp(c + 0x47, "\x0F\xB6\xD3\x48\x89\xF1\x48\x83\xC4\x20\x5B\x5F\x5E\xE9", 14)) return false;
        R.disown = rel(c + 0x42, 5); R.remove = rel(c + 0x54, 5);
        *why = "the removal functions are not where they should be";
        if (R.lookup != g + kLookup || R.disown != g + kDisown || R.remove != g + kQueueRemove) return false;
        *why = "";
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { *why = "reading the delete call failed"; return false; }
}
}  // namespace
bool RemoveDecode(u8* image, const char** why) { return decodeRemove(image, why); }
const char* RemoveWhy() { return removeWhy_; }
int VehicleRemove(Ref16 v) {  // 1: on the game's list, it goes at the end of the frame; 0: it was on it already; < 0: not possible
    if (!removeOk_) return -1;
    int r = -3;
    reinterpret_cast<void (*)(void*)>(R.lockFn)(R.lock);
    __try {
        u8* car = reinterpret_cast<u8* (*)(Ref16*)>(R.lookup)(&v);
        if (!car) r = -2;
        else { reinterpret_cast<void (*)(u8*)>(R.disown)(car); r = reinterpret_cast<u8 (*)(u8*, u32)>(R.remove)(car, 0) ? 1 : 0; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { r = -3; }
    reinterpret_cast<void (*)(void*)>(R.unlockFn)(R.lock);
    return r;
}

bool PartsDecode(u8* image, const char** why) { return !ok_ && decode(image, why); }
bool PartsOk() { return ok_; }
bool PartsHas(Ref16 v, u32 part) {  // is it in the vehicle's own list? The read-a-vehicle's-parts call leaves some kinds out
    if (!ok_) return false;
    bool r = false;
    reinterpret_cast<void (*)(void*)>(D.lockFn)(D.lock);
    __try {
        if (u8* c = component(v)) {
            const u32 n = *reinterpret_cast<u32*>(c + D.count); u8** list = *reinterpret_cast<u8***>(c + D.list);
            for (u32 k = 0; k < n && n <= kMax && !r; k++) r = list[k] && idOf(list[k]) == part;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { r = false; }
    reinterpret_cast<void (*)(void*)>(D.unlockFn)(D.lock);
    return r;
}

// Some launchers load the game as a library of their own, so it is not always the main program, and for a while there can
// be a second, temporary copy. The right one is the copy whose part list is filled.
bool RemoveOk() { return removeOk_; }
bool PartsFind(const char** why) {
    if (ok_) return true;
    *why = "the game was not found in memory";
    const HANDLE me = GetCurrentProcess(); MEMORY_BASIC_INFORMATION m;
    auto read = [&](const void* at, void* to, size_t n) { SIZE_T g = 0; return ReadProcessMemory(me, at, to, n, &g) && g == n; };
    for (u64 a = 0x10000; a < 0x7FFFFFFF0000ull && VirtualQuery(reinterpret_cast<void*>(a), &m, sizeof m); a = u64(m.BaseAddress) + m.RegionSize) {
        if (m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || m.BaseAddress != m.AllocationBase || m.RegionSize < 0x1000) continue;
        u8 h[0x400]; u32 pe = 0;
        if (!read(m.BaseAddress, h, sizeof h) || h[0] != 'M' || h[1] != 'Z') continue;
        memcpy(&pe, h + 0x3C, 4);
        if (pe > 0x380 || memcmp(h + pe, "PE\0\0", 4) || *reinterpret_cast<u32*>(h + pe + 24 + 56) != 0x0B06D000) continue;  // the size of this build
        if (!decode(static_cast<u8*>(m.BaseAddress), why)) continue;
        u8 *cat = nullptr, *base = nullptr; u32 n = 0;
        if (read(D.catalogue, &cat, 8) && read(D.recordBase, &base, 8) && cat && base && read(cat + 0x14, &n, 4) && n > 1000) { removeOk_ = decodeRemove(static_cast<u8*>(m.BaseAddress), &removeWhy_); return ok_ = true; }
        *why = "the game's part list is not loaded yet";
    }
    return false;
}

int PartsApply(Ref16 v, const u32* off, int nOff, const u32* on, int nOn, int* unknown) {
    if (!ok_ || nOff > kCap || nOn > kCap) return -1;
    memset(offRec, 0, sizeof offRec); memset(onRec, 0, sizeof onRec); *unknown = 0;
    int r = -3;
    reinterpret_cast<void (*)(void*)>(D.lockFn)(D.lock);
    __try { r = body(v, off, nOff, on, nOn, unknown); } __except (EXCEPTION_EXECUTE_HANDLER) { r = -3; }
    reinterpret_cast<void (*)(void*)>(D.unlockFn)(D.lock);
    return r;
}

#ifdef ES_TEST
void TestRemove(u8* (*lookup)(Ref16*), void (*disown)(u8*), u8 (*remove)(u8*, u32), void (*lock)(void*), void (*unlock)(void*)) {
    R.lookup = reinterpret_cast<u8*>(lookup); R.disown = reinterpret_cast<u8*>(disown); R.remove = reinterpret_cast<u8*>(remove); R.lockFn = reinterpret_cast<u8*>(lock); R.unlockFn = reinterpret_cast<u8*>(unlock);
    removeOk_ = lookup != nullptr;
}
bool TestRemoveAt(u8* g) { return R.lock == g + 0xAAD44E0 && R.lockFn == g + 0x4B40 && R.unlockFn == g + 0x4D9DAB0 && R.lookup == g + 0xD35050 && R.disown == g + 0xB82DB0 && R.remove == g + 0x9EA7E0; }
#endif

#ifdef ES_TEST
bool TestPartsAt(u8* g) {
    return D.lock == g + 0xAAD44E0 && D.lockFn == g + 0x4B40 && D.unlockFn == g + 0x4D9DAB0 && D.lookup == g + 0xD35050 && D.comp == g + 0x4E68150 && D.catalogue == g + 0xAB83EB8 && D.recordBase == g + 0xAB83EC0
        && D.apply == g + 0x3D1E560 && D.remove == g + 0x3D1E200 && D.objId == 0x9C && D.count == 0x304 && D.list == 0x308 && D.waitOn == 0x288 && D.waitOff == 0x290;
}
#endif

#ifdef ES_TEST  // a small stand-in for the game's part list, vehicle and functions
namespace fake {
struct alignas(8) Rec { u8 b[0x28]; };
static Rec rec[4000]; static u32 offs[4000]; static u8 cat[0x20], comp[0x400], obj[0x40]; static u8 *catP = cat, *baseP = reinterpret_cast<u8*>(rec) - 0x1000; static u8* list[64]; static int depth = 0, locks = 0, expanded = 0, wrongMarks = 0;
static void lock(void*) { depth++; locks++; } static void unlock(void*) { depth--; }
static u8* lookup(const Ref16* r) { return r->lo == 77 ? obj : nullptr; } static u8* compOf(u32 id) { return id == 5 ? comp : nullptr; }
static u32& count() { return *reinterpret_cast<u32*>(comp + 0x304); }
static void takeOff(u8* c, u32 id, u32) { for (u32 i = 0; i < count(); i++) if (idOf(list[i]) == id) { if (list[i][0x19] != 1) wrongMarks++; else { list[i] = list[--count()]; } return; } if (c != comp) wrongMarks++; }
static void apply(u8* c, u8* r, u32, u8 expand) { if (expand) { expanded++; return; } for (u32 i = 0; i < count(); i++) { if (list[i][0x19] != 1) wrongMarks++; if (idOf(list[i]) % 100 == idOf(r) % 100) takeOff(c, idOf(list[i]), 0); } if (depth != 1) wrongMarks++; list[count()++] = r; }
}
bool TestParts() {  // the slot of a pretend part is its number modulo 100
    using namespace fake;
    for (u32 i = 0; i < 4000; i++) { offs[i] = u32(reinterpret_cast<u8*>(&rec[i]) - baseP); *reinterpret_cast<u32*>(rec[i].b + 0x20) = 10000 + i; rec[i].b[0x19] = i >= 3900; }
    *reinterpret_cast<u32*>(cat + 0x14) = 4000; *reinterpret_cast<u32**>(cat + 0x18) = offs; *reinterpret_cast<u32*>(obj + 0x10) = 5; *reinterpret_cast<u8***>(comp + 0x308) = list;
    const Code keep = D; D = {}; D.lock = cat; D.lockFn = reinterpret_cast<u8*>(lock); D.unlockFn = reinterpret_cast<u8*>(unlock); D.lookup = reinterpret_cast<u8*>(lookup); D.comp = reinterpret_cast<u8*>(compOf); D.catalogue = reinterpret_cast<u8*>(&catP); D.recordBase = reinterpret_cast<u8*>(&baseP); D.apply = reinterpret_cast<u8*>(apply); D.remove = reinterpret_cast<u8*>(takeOff); D.objId = 0x10; D.count = 0x304; D.list = 0x308;
    ok_ = true; int un = 0; auto has = [&](u32 id) { for (u32 i = 0; i < count(); i++) if (idOf(list[i]) == id) return true; return false; };
    const u32 a[] = {10001, 10002, 10003, 99999}; bool good = PartsApply({77, 9}, nullptr, 0, a, 4, &un) == 3 && un == 1 && count() == 3;
    const u32 off[] = {10003}, b[] = {10101, 13950}; good = good && PartsApply({77, 9}, off, 1, b, 2, &un) == 2 && un == 0 && count() == 2 && has(10101) && has(10002) && !has(10001) && expanded == 1;
    good = good && PartsHas({77, 9}, 10101) && !PartsHas({77, 9}, 10001) && !PartsHas({78, 9}, 10101);
    good = good && PartsApply({78, 9}, off, 1, b, 2, &un) == -2;
    D.remove = nullptr; const u32 c[] = {10002}; good = good && PartsApply({77, 9}, c, 1, nullptr, 0, &un) == -3;  // a fault is caught, and the lock and the marks go back
    for (u32 i = 0; i < 3900; i++) if (rec[i].b[0x19]) good = false;
    good = good && !depth && locks == 7 && !wrongMarks; ok_ = false; D = keep; return good;
}
#endif
