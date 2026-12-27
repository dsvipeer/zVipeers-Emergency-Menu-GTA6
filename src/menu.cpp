// SPDX-License-Identifier: GPL-3.0-or-later
// zVipeer's Emergency Menu: the menu. A see-through window over the game that never takes the focus, in the style of
// zVipeer's Dynamic Lighting. Keyboard first; Tab hands the mouse to the menu. No controller buttons.
// Part 1: what each page holds. Part 2: keys and mouse. Part 3: drawing. Part 4: the window.
#include "draw.h"
#include <windowsx.h>
#include <mutex>

// ======== part 1: pages ========
enum Page { CARS, FAVS, RECENT, NOW, OPTS, MENU, DEPT, BYVEH, VEH, EQUIP };  // the first six are on the left
enum Kind { HEAD, TEXT, SWITCH, SLIDER, CYCLE, OPEN, ACT, LOOK };
struct Nav { Page p; int a; int sel; float scroll; };
struct Item {
    std::string l, v, help, tag; int kind = TEXT; bool on = false, fav = false; float x = 0; int look = -1, paint = -1; u32 colour = 0;
    std::function<void(int)> ch; std::function<void()> en; std::function<void(float)> set;
};
static std::vector<Nav> nav = {{CARS, 0, 0, 0}};
static const int RAILS = 6;
static const char* const kRail[RAILS] = {"Vehicles", "Favourites", "Recent", "My vehicle", "Spawning", "Menu"};
static volatile bool open_ = false, shown = false;
static bool railFocus = false, mouseOn = false, optDirty = false, picking = false;  // picking: the next key becomes the menu key
static HWND wnd; static float Z = 1; static int gameW = 1920, gameH = 1080;
static u64 openT = 0, pageT = 0, optT = 0; static int pageDir = 1;
static std::mutex noteLock; static std::string noteText; static u64 noteT = 0;
static std::unordered_map<int, int> paintOf;  // colour picked for each unmarked setup
bool UiOpen() { return open_ && shown; }
void Say(const std::string& t) { { std::lock_guard<std::mutex> l(noteLock); noteText = t; noteT = GetTickCount64(); } Log("menu: %s", t.c_str()); }
static std::string noteNow() { std::lock_guard<std::mutex> l(noteLock); return GetTickCount64() - noteT < 5000 ? noteText : ""; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static void dirty() { optDirty = true; optT = GetTickCount64(); }

static int byId(u32 id) { for (int i = 0; i < LookCount; i++) if (LookId(i) == id) return i; return -1; }
static bool isFav(int look) { const u32 id = LookId(look); return std::find(Favourites.begin(), Favourites.end(), id) != Favourites.end(); }
static void toggleFav(int look) {
    const u32 id = LookId(look); auto i = std::find(Favourites.begin(), Favourites.end(), id);
    if (i == Favourites.end()) { Favourites.push_back(id); Say("Added to your favourites."); } else { Favourites.erase(i); Say("Taken off your favourites."); }
    dirty();
}
static void spawn(int look) {
    auto i = paintOf.find(look);
    Request(A_SPAWN, look, i == paintOf.end() ? -1 : i->second);
    const u32 id = LookId(look);
    Recent.erase(std::remove(Recent.begin(), Recent.end(), id), Recent.end()); Recent.insert(Recent.begin(), id); if (Recent.size() > 20) Recent.resize(20);
    dirty();
    if (Opt.closeAfter) open_ = false;
}
static const char* colourName(u32 c) {
    const int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255, m = (r + g + b) / 3;
    if (r > b + 6 && m < 60) return "Brown"; if (m < 5) return "Black"; if (m < 14) return "Off black"; if (m < 60) return "Dark grey"; if (m < 135) return "Grey"; if (m < 165) return "Silver"; return "Light silver";
}
static std::string keyName() {
    if (Opt.key == VK_PAUSE) return "Pause";
    char n[64]; UINT sc = MapVirtualKeyA(Opt.key, MAPVK_VK_TO_VSC); if (Opt.key >= VK_PRIOR && Opt.key <= VK_DELETE) sc |= 0x100;
    if (!GetKeyNameTextA(sc << 16, n, 63)) sprintf_s(n, "Key %d", Opt.key);
    return n;
}
static const char* kindName(int k) { static const char* const n[] = {"Cars and trucks", "Motorcycles and bicycles", "Boats", "Helicopters", "Trailers"}; return n[k]; }

static std::vector<Item> R;
static Item& add(const std::string& l, int kind, const std::string& help = "") { R.emplace_back(); R.back().l = l; R.back().kind = kind; R.back().help = help; return R.back(); }
static void lookRow(int i, const std::string& name) {
    auto& r = add(name, LOOK); const Look& l = Looks[i]; r.look = i; r.fav = isFav(i); r.en = [i] { spawn(i); };
    r.help = std::string(Vehs[l.veh].name) + " of " + Depts[l.dept].name + ".";
    if (strstr(l.label, "unused by the game")) r.help += " Its lettering is in the game files, but the game never shows it.";
    if (l.paints) {
        auto p = paintOf.find(i); r.paint = p == paintOf.end() ? 0 : p->second; r.colour = Paints[l.paint + r.paint].rgb; r.v = colourName(r.colour);
        int n = 0, k = 0; for (int j = 0; j < l.paints; j++) if (!strcmp(colourName(Paints[l.paint + j].rgb), r.v.c_str())) { n++; if (j <= r.paint) k++; }
        if (n > 1) r.v += " " + std::to_string(k);
        r.ch = [i, c = l.paints, at = r.paint](int d) { paintOf[i] = (at + d + c) % c; };
        r.help += " Left and Right pick the colour.";
    }
}
static void sw(const char* l, int Options::* v, const char* help) { auto& r = add(l, SWITCH, help); r.on = Opt.*v != 0; r.ch = [v](int) { Opt.*v = !(Opt.*v); dirty(); }; r.en = [v] { Opt.*v = !(Opt.*v); dirty(); }; }
static void pick(const char* l, int Options::* v, std::vector<const char*> o, const char* help) {
    auto& r = add(l, CYCLE, help); const int n = int(o.size()); r.v = o[std::min(n - 1, std::max(0, Opt.*v))];
    r.ch = [v, n](int d) { Opt.*v = (Opt.*v + d + n) % n; dirty(); }; r.en = [v, n] { Opt.*v = (Opt.*v + 1) % n; dirty(); };
}
static void slide(const char* l, int Options::* v, int lo, int hi, int step, const char* unit, const char* help) {
    auto& r = add(l, SLIDER, help); r.v = std::to_string(Opt.*v) + unit; r.x = float(Opt.*v - lo) / (hi - lo);
    r.ch = [=](int d) { Opt.*v = std::min(hi, std::max(lo, Opt.*v + d * step)); dirty(); };
    r.set = [=](float x) { Opt.*v = std::min(hi, std::max(lo, lo + int(roundf(x * (hi - lo) / step)) * step)); dirty(); };
}
static void act(const char* l, Ask a, const char* help, const char* v = "") { auto& r = add(l, ACT, help); r.v = v; r.en = [a] { Request(a); }; }
static void go(Page p, int a);
static std::string title, crumb;

static void build() {
    R.clear(); crumb.clear();
    const Nav n = nav.back();
    auto count = [](auto f) { int c = 0; for (int i = 0; i < LookCount; i++) c += f(Looks[i]); return c; };
    auto setups = [](int c) { return std::to_string(c) + (c == 1 ? " setup" : " setups"); };
    switch (n.p) {
    case CARS: {
        title = "Vehicles"; crumb = std::to_string(LookCount) + " setups, by department";
        { auto& r = add("Browse by vehicle", OPEN, "The same list the other way round: pick a vehicle, then who drives it."); r.v = std::to_string(VehCount) + " vehicles"; r.en = [] { go(BYVEH, 0); }; }
        const char* g = "";
        for (int d = 0; d < DeptCount; d++) {
            if (strcmp(g, Depts[d].group)) { g = Depts[d].group; add(g, HEAD); }
            auto& r = add(Depts[d].name, OPEN, "Every vehicle of this service, with each of its setups."); r.v = setups(count([&](const Look& l) { return l.dept == d; })); r.en = [d] { go(DEPT, d); };
        }
        break; }
    case DEPT: {
        title = Depts[n.a].name; crumb = std::string("Vehicles  /  ") + Depts[n.a].group;
        std::vector<int> l; for (int i = 0; i < LookCount; i++) if (Looks[i].dept == n.a) l.push_back(i);
        if (l.size() > 2) { auto& r = add("Random vehicle from this department", ACT, "One of the setups below, by chance."); r.en = [l] { spawn(l[GetTickCount64() / 7 % l.size()]); }; }
        int last = -1;
        for (int i : l) { if (Looks[i].veh != last) { last = Looks[i].veh; add(Vehs[last].name, HEAD); } lookRow(i, Looks[i].label); }
        break; }
    case BYVEH: {
        title = "By vehicle"; crumb = "Vehicles";
        for (int k = 0; k < 5; k++) {
            bool head = false;
            std::vector<int> l; for (int v = 0; v < VehCount; v++) if (Vehs[v].kind == k) l.push_back(v);
            std::sort(l.begin(), l.end(), [](int a, int b) { return strcmp(Vehs[a].name, Vehs[b].name) < 0; });
            for (int v : l) { if (!head) { head = true; add(kindName(k), HEAD); } auto& r = add(Vehs[v].name, OPEN, "Every service that drives it."); r.v = setups(count([&](const Look& x) { return x.veh == v; })); r.en = [v] { go(VEH, v); }; }
        }
        break; }
    case VEH: {
        title = Vehs[n.a].name; crumb = "Vehicles  /  By vehicle"; int last = -1;
        for (int i = 0; i < LookCount; i++) if (Looks[i].veh == n.a) { if (Looks[i].dept != last) { last = Looks[i].dept; add(Depts[last].name, HEAD); } lookRow(i, Looks[i].label); }
        break; }
    case FAVS: case RECENT: {
        title = n.p == FAVS ? "Favourites" : "Recent"; crumb = n.p == FAVS ? "Space on any vehicle adds it here or takes it off" : "The last 20 you spawned";
        for (u32 id : n.p == FAVS ? Favourites : Recent) { const int i = byId(id); if (i < 0) continue; lookRow(i, std::string(Depts[Looks[i].dept].name) + ": " + Vehs[Looks[i].veh].name); R.back().tag = strcmp(Looks[i].label, "Standard") ? Looks[i].label : ""; }
        if (R.empty()) add(n.p == FAVS ? "Nothing here yet. Press Space on a vehicle to add it." : "Nothing here yet.", TEXT);
        break; }
    case NOW: {
        const Status s = GetStatus(); title = "My vehicle"; crumb = s.seated ? s.vehicle : "You are not in a vehicle";
        add("The one you are in", HEAD);
        act("Repair", A_REPAIR, "Fixes all damage."); act("Wash", A_WASH, "Takes all the dirt off."); act("Put back on its wheels", A_FLIP, "Turns it upright where it is."); act("Fill the tank", A_FUEL, "Fuel to the top.");
        { act("Emergency lights", A_LIGHTS, "Lights on or off. Only on vehicles that have them.", s.lights ? "On" : "Off"); act("Siren sound", A_SOUND, "With the emergency lights on: sound, or lights only.", s.sound ? "On" : "Off"); }
        { int n = 0; for (int c : s.gearCan) n += c != 0; auto& r = add("Equipment", OPEN, "Plate readers, antennas, searchlight, dash camera and gun rack, where the vehicle has a place for them."); r.v = !s.seated ? "" : n ? std::to_string(n) + (n == 1 ? " kind" : " kinds") : "None for this one"; r.en = [] { go(EQUIP, 0); }; }
        act("Engine", A_ENGINE, "Turns the engine off, and on again.", "On or off"); act("Invincible", A_GOD, "No damage, no dents, tyres that cannot burst.", s.god ? "On" : "Off");
        act("Mark it as yours", A_OWN, "Not stolen any more: the police do not look for it."); act("Unlock it", A_UNLOCK, "Doors open and no key needed."); act("Remove its tracker", A_TRACKER, "Takes the tracker off, when it has one.");
        act("Delete it", A_DELETE_MINE, "You get out and it goes.");
        add("Spawned with this menu", HEAD);
        act("Get in the last one", A_IN_LAST, "Puts you in its driver seat."); act("Bring the last one here", A_BRING_LAST, "Moves it to a clear spot next to you.");
        act("Delete the last one", A_DELETE_LAST, "Removes the one spawned last."); { const std::string c = std::to_string(s.spawned) + " around"; act("Delete them all", A_DELETE_ALL, "Removes every vehicle this menu made, except the one you are in.", c.c_str()); }
        add("Close to you", HEAD); act("Get in the nearest vehicle", A_IN_NEAREST, "Any vehicle within 30 m with a free driver seat.");
        break; }
    case EQUIP: {
        const Status s = GetStatus(); title = "Equipment"; crumb = "My vehicle  /  " + (s.seated ? s.vehicle : std::string("you are not in a vehicle"));
        for (int g = 0; g < GEARS; g++) {
            if (!s.seated || !s.gearCan[g]) continue;
            std::vector<int> can = {0}; for (int k = 0; k < 3; k++) if (s.gearCan[g] >> k & 1) can.push_back(k + 1);
            int at = 0; for (int i = 0; i < int(can.size()); i++) if (can[i] == s.gear[g]) at = i;
            auto& r = add(Gear[g].name, CYCLE, "Left and Right change it. It takes a second or two to appear."); r.v = can[at] ? Gear[g].o[can[at] - 1].name : "None";
            r.ch = [g, can, at](int d) { Request(A_GEAR, g, can[(at + d + int(can.size())) % can.size()]); }; r.en = [c = r.ch] { c(1); };
        }
        if (R.empty()) add(s.seated ? "This vehicle has no places for police equipment." : "Get in a vehicle first.", TEXT);
        break; }
    case OPTS:
        title = "Spawning"; crumb = "How new vehicles come in";
        add("Earlier vehicles", HEAD);
        pick("Vehicles spawned before", &Options::before, {"Keep them", "Replace the last one", "Remove them all"}, "What happens to the ones this menu made earlier.");
        pick("The vehicle you sit in", &Options::seated, {"Leave it there", "Replace it"}, "Replace: the new one takes its place with you in it, and the old one goes, also when it came from the street.");
        slide("Most at the same time", &Options::limit, 2, 50, 1, "", "Beyond this the oldest one goes. Never the one you are in.");
        add("Where", HEAD);
        pick("Place", &Options::place, {"In front of you", "Beside you", "Behind you", "On the nearest road"}, "Always a clear spot. On a road it stands in the direction of the road.");
        slide("Extra distance", &Options::distance, 0, 50, 1, " m", "Further away from you than the closest clear spot.");
        pick("Facing", &Options::facing, {"The same way as you", "Across your view", "Towards you"}, "Not used on a road.");
        sw("Set on the ground", &Options::onGround, "All wheels on the ground, also on a slope.");
        sw("Boats on the nearest water", &Options::water, "Looks for water up to about 200 m away. Off: the boat stands on land next to you.");
        sw("Helicopters in the air", &Options::air, "You start flying with the engine running. Needs \"Get in\" on.");
        slide("Height in the air", &Options::height, 30, 600, 10, " m", "For the option above.");
        add("You and the vehicle", HEAD);
        sw("Get in", &Options::getIn, "Puts you in the driver seat. Trailers never do.");
        sw("Keep your speed", &Options::speed, "Coming from a moving vehicle, the new one goes on at the same speed.");
        sw("Engine on", &Options::engine, "The engine already runs."); sw("Emergency lights on", &Options::lights, "The lights are on when it comes in."); sw("Siren sound", &Options::sound, "Off: emergency lights without sound.");
        add("Its state", HEAD);
        sw("Yours, not stolen", &Options::mine, "The police do not treat it as stolen."); sw("No key needed", &Options::unlocked, "Doors unlocked, the engine starts at once."); sw("Clean", &Options::clean, "No dirt."); sw("Full tank", &Options::fuel, "Fuel to the top.");
        sw("Invincible", &Options::god, "No damage, no dents."); sw("Tyres cannot burst", &Options::tyres, "Also on when Invincible is on.");
        break;
    case MENU:
        title = "Menu"; crumb = "How this menu looks";
        { auto& r = add("Key that opens this menu", ACT, picking ? "Press the new key now. Backspace keeps the old one." : "Enter, then press the new key. Keep away from keys the game or your other mods use."); r.v = picking ? "Press a key" : keyName(); r.en = [] { picking = true; }; }
        sw("Close after spawning", &Options::closeAfter, "The menu goes away when you pick a vehicle.");
        pick("Colour", &Options::colour, {"Amber", "Teal", "Blue", "Violet"}, "The colour of what is selected."); slide("Size", &Options::size, 80, 140, 5, "%", "Everything larger or smaller."); slide("Background", &Options::solid, 40, 100, 2, "%", "How solid the menu is.");
        slide("Width", &Options::w, 640, 1200, 20, "", "In menu units."); slide("Height", &Options::h, 420, 1000, 20, "", "In menu units.");
        slide("From the left", &Options::x, 0, std::max(1, gameW - int(Opt.w * Z)), 20, "", "Where the menu stands."); slide("From the top", &Options::y, 0, std::max(1, gameH - int(Opt.h * Z)), 20, "", "Where the menu stands.");
        sw("Animations", &Options::anim, "Small movements in the menu."); sw("Mouse in the menu", &Options::mouse, "The same as Tab.");
        { auto& r = add("Look and place as new", ACT, "Colour, size and position back to how they came."); r.en = [] { const Options d; Opt.x = d.x; Opt.y = d.y; Opt.w = d.w; Opt.h = d.h; Opt.size = d.size; Opt.solid = d.solid; Opt.colour = d.colour; Opt.anim = d.anim; dirty(); }; }
        break;
    default: break;
    }
}
static bool canSel(const Item& i) { return i.kind > TEXT; }
static void settle() {
    auto& n = nav.back(); const int c = int(R.size());
    if (n.sel >= c) n.sel = c - 1; if (n.sel < 0) n.sel = 0;
    if (c && !canSel(R[n.sel])) { for (int i = n.sel; i < c; i++) if (canSel(R[i])) { n.sel = i; return; } for (int i = n.sel; i >= 0; i--) if (canSel(R[i])) { n.sel = i; return; } }
}

// ======== part 2: keys and mouse ========
static void go(Page p, int a) { nav.push_back({p, a, 0, 0}); pageDir = 1; pageT = GetTickCount64(); }
static void goRoot(int i) { nav.assign(1, {Page(i), 0, 0, 0}); pageDir = 1; pageT = GetTickCount64(); }
static void back() { if (nav.size() > 1) { nav.pop_back(); pageDir = -1; pageT = GetTickCount64(); } }
static void toHead(int d) {  // Left and Right on a vehicle without colours jump to the next or previous heading
    auto& n = nav.back(); const int c = int(R.size());
    if (d > 0) { for (int i = n.sel; i < c; i++) if (R[i].kind == HEAD) { for (int j = i; j < c; j++) if (canSel(R[j])) { n.sel = j; return; } } n.sel = c - 1; }
    else { int i = n.sel; while (i > 0 && R[i].kind != HEAD) i--; while (i > 0 && R[--i].kind != HEAD) {} for (int j = i; j < c; j++) if (canSel(R[j])) { n.sel = j; return; } }
}
static void key(int k) {
    if (k == Opt.key) { open_ = !open_; if (open_) { openT = GetTickCount64(); railFocus = false; } return; }
    if (!open_) return;
    if (k == VK_TAB) { Opt.mouse = !Opt.mouse; dirty(); return; }
    build(); settle();
    if (railFocus) {
        int r = int(nav[0].p);
        if (k == VK_UP || k == VK_DOWN) goRoot((r + (k == VK_DOWN ? 1 : RAILS - 1)) % RAILS);
        else if (k == VK_RETURN || k == VK_RIGHT) railFocus = false;
        else if (k == VK_BACK) open_ = false;
        return;
    }
    auto& n = nav.back(); const int c = int(R.size());
    if (k == VK_UP || k == VK_DOWN) { const int d = k == VK_DOWN ? 1 : -1; for (int i = 1; i <= c; i++) { const int j = ((n.sel + d * i) % c + c) % c; if (canSel(R[j])) { n.sel = j; break; } } }
    else if (k == VK_BACK) { if (nav.size() > 1) back(); else railFocus = true; }
    else if (n.sel < c) {
        Item it = R[n.sel];
        if (k == VK_SPACE) { if (it.look >= 0) toggleFav(it.look); }
        else if (k == VK_RETURN) { if (it.en) it.en(); }
        else if (k == VK_LEFT || k == VK_RIGHT) { const int d = k == VK_RIGHT ? 1 : -1; if (it.ch) it.ch(d); else if (it.kind == LOOK || n.p == CARS || n.p == BYVEH) toHead(d); }
    }
    build(); settle();
}
enum HitKind { H_ROW, H_TRACK, H_PREV, H_NEXT, H_FAV, H_RAIL, H_BACK, H_MOVE };
struct Hit { float x, y, w, h; int t, i; };
static std::vector<Hit> hits; static int hover = -1, drag = -1, dragRow = 0; static float dragX = 0, dragW = 1; static POINT dragAt; static int dragMx = 0, dragMy = 0;
static const Hit* hitAt(float x, float y) { for (size_t i = hits.size(); i--;) { auto& h = hits[i]; if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) return &h; } return nullptr; }
static void slideTo(float x) { build(); if (dragRow < int(R.size()) && R[dragRow].set) R[dragRow].set(clampf((x - dragX) / dragW, 0, 1)); build(); settle(); }
static void mouseDown(float x, float y) {
    const Hit* p = hitAt(x, y); if (!p) return;
    const Hit h = *p; build(); settle();
    if (h.t == H_MOVE) { drag = H_MOVE; GetCursorPos(&dragAt); dragMx = Opt.x; dragMy = Opt.y; return; }
    if (h.t == H_RAIL) { goRoot(h.i); railFocus = false; }
    else if (h.t == H_BACK) back();
    else if (h.i < int(R.size()) && canSel(R[h.i])) {
        nav.back().sel = h.i; railFocus = false; Item it = R[h.i];
        if (h.t == H_TRACK) { drag = H_TRACK; dragRow = h.i; dragX = h.x + 8; dragW = h.w - 16; slideTo(x); return; }
        if (h.t == H_FAV) toggleFav(it.look);
        else if (h.t == H_PREV) { if (it.ch) it.ch(-1); } else if (h.t == H_NEXT) { if (it.ch) it.ch(1); }
        else if (it.en) it.en();
    }
    build(); settle();
}
static void mouseMove(float x, float y) {
    if (drag == H_TRACK) { slideTo(x); return; }
    if (drag == H_MOVE) { POINT p; GetCursorPos(&p); Opt.x = std::max(0, dragMx + int(p.x - dragAt.x)); Opt.y = std::max(0, dragMy + int(p.y - dragAt.y)); dirty(); return; }
    const Hit* h = hitAt(x, y); hover = h && h->t <= H_FAV ? h->i : -1;
}

// ======== part 3: drawing ========
static const u32 WHITE = 0xF3F4F6, DIM = 0xA6ABB6, FAINT = 0x757B87, LINE = 0x2B2F37, CARD = 0x1D2027;
static u32 acc() { static const u32 c[] = {0xFFC454, 0x43D9B8, 0x5AA9FF, 0xB49BFF}; return c[Opt.colour & 3]; }
static const float RAIL = 150, HEADH = 74, FOOTH = 76, ROWH = 44, HEADROW = 34;
static float rowH(const Item& i) { return i.kind == HEAD ? HEADROW : ROWH; }
static std::unordered_map<std::string, float> A_; static bool moving = false; static float dt = .016f;
static float ease(const std::string& k, float to) {
    if (!Opt.anim) return to;
    auto i = A_.find(k); if (i == A_.end()) { A_[k] = to; return to; }
    const float d = to - i->second;
    if (fabsf(d) < .002f * std::max(1.f, fabsf(to))) i->second = to; else { i->second += d * (1 - expf(-dt * 20)); moving = true; }
    return i->second;
}
static void arrow(float x, float y, int d, Col c) { Line(x - d * 2.5f, y - 4.5f, x + d * 2.f, y, c, 1.8f); Line(x + d * 2.f, y, x - d * 2.5f, y + 4.5f, c, 1.8f); }
static void star(float x, float y, float r, Col c, float t) { float a = -1.5708f; for (int i = 0; i < 10; i++) { const float b = a + .62832f, p = i & 1 ? r * .45f : r, q = i & 1 ? r : r * .45f; Line(x + cosf(a) * p, y + sinf(a) * p, x + cosf(b) * q, y + sinf(b) * q, c, t); a = b; } }
static void icon(int i, float x, float y, Col c) {
    if (i == 0) { Round(x - 8, y - 1, 16, 6, 2, c); Line(x - 5, y - 1, x - 3, y - 6, c, 1.7f); Line(x - 3, y - 6, x + 3, y - 6, c, 1.7f); Line(x + 3, y - 6, x + 5, y - 1, c, 1.7f); Disc(x - 4.5f, y + 5.5f, 2.2f, c); Disc(x + 4.5f, y + 5.5f, 2.2f, c); }
    else if (i == 1) star(x, y + .5f, 8, c, 1.6f);
    else if (i == 2) { for (int k = 0; k < 20; k++) { const float a = k * .31416f, b = a + .31416f; Line(x + cosf(a) * 7.5f, y + sinf(a) * 7.5f, x + cosf(b) * 7.5f, y + sinf(b) * 7.5f, c, 1.6f); } Line(x, y - 4.5f, x, y, c, 1.6f); Line(x, y, x + 3.5f, y + 2, c, 1.6f); }
    else if (i == 3) { Line(x - 6, y + 6, x + 2, y - 2, c, 3); Line(x + 1, y - 6, x + 1, y - 2, c, 2); Line(x + 1, y - 1, x + 6, y - 1, c, 2); Disc(x + 3, y - 3, 1.4f, c); }
    else if (i == 4) { Line(x - 7.5f, y, x + 7.5f, y, c, 1.8f); Line(x, y - 7.5f, x, y + 7.5f, c, 1.8f); }
    else { for (int k = 0; k < 3; k++) { const float q = y - 6 + k * 6.f; Line(x - 8, q, x + 8, q, c, 1.6f); Disc(x + (k == 1 ? -3.f : 3.f), q, 2.6f, c); } }
}
static float keycap(float x, float y, const char* k, const char* what) {
    const float w = Measure(F_TINY, k) + 13; Round(x, y, w, 19, 5, C(0x2A2E37)); Outline(x, y, w, 19, 5, C(0x3B404B)); Text(F_TINY, C(0xD5D8DE), x, y, w, 18, k, 1);
    const float m = Measure(F_SMALL, what); Text(F_SMALL, C(FAINT), x + w + 6, y, m + 4, 18, what); return x + w + m + 20;
}
static std::string pageKey() { return std::to_string(int(nav.back().p)) + "." + std::to_string(nav.back().a); }
static void rowDraw(int i, float x, float y, float w) {
    const Item& o = R[i];
    if (o.kind == HEAD) { Text(F_TINY, C(FAINT), x + 14, y + 10, w, 18, o.l); const float m = Measure(F_TINY, o.l); Line(x + m + 26, y + 20, x + w - 8, y + 20, C(LINE), 1); return; }
    const float h = ROWH - 4, cy = y + h / 2; float e = x + w - 14;
    if (o.kind == TEXT) { Text(F_BODY, C(DIM), x + 14, y, w - 28, h, o.l); return; }
    const bool s = i == nav.back().sel && !railFocus;
    if (!s && mouseOn && hover == i) Round(x, y, w, h, 10, C(CARD, .6f));
    hits.push_back({x, y, w, h, H_ROW, i}); const std::string k = pageKey() + "/" + std::to_string(i);
    if (o.kind == SWITCH) {
        const float t = ease(k + "s", o.on ? 1.f : 0.f); const Col a = C(0x3A3F4A), b = C(acc());
        Round(e - 42, cy - 11, 42, 22, 11, {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1}); Disc(e - 31 + 20 * t, cy, 8, C(t > .5f ? 0x15171C : 0xDDE0E6));
        Text(F_SMALL, C(DIM), e - 110, y, 58, h, o.on ? "On" : "Off", 2); e -= 116;
    } else if (o.kind == SLIDER) {
        const float vw = 62, tx = x + w * .44f, tw = e - vw - 8 - tx, p = ease(k + "p", o.x);
        Text(s ? F_BOLD : F_SMALLB, s ? C(acc()) : C(DIM), e - vw, y, vw, h, o.v, 2); Round(tx, cy - 3, tw, 6, 3, C(0x343944)); Round(tx, cy - 3, std::max(4.f, 8 + (tw - 16) * p), 6, 3, C(acc(), s ? 1.f : .5f));
        Disc(tx + 8 + (tw - 16) * p, cy, s ? 8.f : 6.f, C(s ? 0xFFFFFF : 0xC9CDD6)); if (s) Disc(tx + 8 + (tw - 16) * p, cy, 3.5f, C(acc())); hits.push_back({tx, y, tw, h, H_TRACK, i}); e = tx - 10;
    } else {
        if (o.kind == OPEN) { arrow(e - 4, cy, 1, s ? C(acc()) : C(FAINT)); e -= 18; }
        if (o.kind == LOOK) { if (o.fav || s) star(e - 8, cy, 7.5f, o.fav ? C(acc()) : C(0x565C69), o.fav ? 2.2f : 1.4f); hits.push_back({e - 22, y, 30, h, H_FAV, i}); e -= 28; }
        const bool ch = o.ch != nullptr; const float m = Measure(s && ch ? F_BOLD : F_BODY, o.v);
        if (ch) { if (s) { arrow(e - 6, cy, 1, C(acc())); arrow(e - 24 - m - 12 - (o.paint >= 0 ? 24 : 0), cy, -1, C(acc())); } hits.push_back({e - 22, y, 26, h, H_NEXT, i}); hits.push_back({e - 24 - m - 28 - (o.paint >= 0 ? 24 : 0), y, 30, h, H_PREV, i}); e -= 22; }
        if (!o.v.empty()) { Text(s && ch ? F_BOLD : F_BODY, s && ch ? C(acc()) : C(DIM), e - m - 4, y, m + 4, h, o.v, 2); e -= m + 12; }
        if (o.paint >= 0) { Disc(e - 6, cy, 7, C(0x6A707D)); Disc(e - 6, cy, 6, C(o.colour)); e -= 22; }
        if (ch) e -= 18;
    }
    const float lw = e - x - 20, lm = Measure(s ? F_BOLD : F_BODY, o.l);
    if (!o.tag.empty() && lm + 60 < lw) { const float t = std::min(Measure(F_TINY, o.tag) + 14, lw - lm - 14); Round(x + 24 + lm, cy - 9, t, 18, 6, C(acc(), .16f)); Text(F_TINY, C(acc()), x + 24 + lm, cy - 9, t, 17, o.tag, 1); }
    Text(s ? F_BOLD : F_BODY, C(s ? 0xFFFFFF : 0xDCDFE5), x + 14, y, lw, h, o.l);
}
static void paint() {
    static u64 last = 0; const u64 t = GetTickCount64(); dt = clampf((t - last) * .001f, .001f, .05f); last = t; moving = false; hits.clear();
    static std::string page; if (page != pageKey()) { page = pageKey(); A_.clear(); }
    build(); settle(); auto& n = nav.back(); const Status st = GetStatus();
    const float W = float(Opt.w), H = float(Opt.h), op = Opt.solid / 100.f;
    Round(0, 0, W, H, 16, C(0x14161B, op)); Round(0, 0, RAIL, H, 16, C(0x0E1014, op * .8f)); Outline(0, 0, W, H, 16, C(0x343944), 1);
    hits.push_back({0, 0, W, HEADH, H_MOVE, 0});
    Text(F_TINY, C(acc()), 18, 18, RAIL - 20, 16, "zVipeer's"); Text(F_SMALLB, C(WHITE), 18, 33, RAIL - 20, 18, "Emergency Menu");
    const int root = int(nav[0].p); const float sy = ease("rail", 74 + root * 46.f);
    Round(10, sy, RAIL - 20, 40, 10, C(acc(), railFocus ? .24f : .13f)); if (railFocus) Outline(10, sy, RAIL - 20, 40, 10, C(acc()), 1.5f); Round(10, sy + 11, 3, 18, 1.5f, C(acc()));
    for (int i = 0; i < RAILS; i++) { const float y = 74 + i * 46.f; const bool on = i == root; icon(i, 33, y + 20, on ? C(acc()) : C(DIM)); Text(on ? F_SMALLB : F_SMALL, on ? C(WHITE) : C(DIM), 54, y, RAIL - 62, 39, kRail[i]); hits.push_back({10, y, RAIL - 20, 40, H_RAIL, i}); }
    const float x = RAIL + 18, w = W - RAIL - 36, view = H - HEADH - FOOTH; float f = 1, all = 0;
    if (Opt.anim) { f = clampf((t - pageT) / 150.f, 0, 1); f = 1 - (1 - f) * (1 - f); if (f < 1) moving = true; }
    for (auto& i : R) all += rowH(i);
    const float ox = (1 - f) * 14 * pageDir; float tx = x + 4; g_alpha = f;
    if (nav.size() > 1) { arrow(x + 8 + ox, 46, -1, C(acc())); tx += 20; hits.push_back({x - 4, 14, 90, 50, H_BACK, 0}); }
    Text(F_SMALL, C(DIM), x + 4 + ox, 15, w - 130, 18, crumb); Text(F_TITLE, C(WHITE), tx + ox, 30, w - (tx - x) - 120, 32, title); g_alpha = 1;
    { const char* q = !st.ready ? "Game loading" : st.busy ? "Working" : "Ready"; const float sw = Measure(F_SMALLB, q) + 30; const bool a = st.busy || !st.ready; Round(W - 18 - sw, 24, sw, 26, 13, a ? C(acc(), .16f) : C(0x23262E)); Disc(W - 5 - sw, 37, 3.5f, a ? C(acc()) : C(0x5CCB8B)); Text(F_SMALLB, a ? C(acc()) : C(DIM), W + 4 - sw, 24, sw - 24, 25, q); }
    float yy = 0; for (int i = 0; i < n.sel && i < int(R.size()); i++) yy += rowH(R[i]);
    const float top = n.sel <= 1 ? 0 : R[n.sel - 1].kind == HEAD ? yy - HEADROW : yy;
    n.scroll = clampf(std::max(std::min(n.scroll, top), yy + ROWH * 1.6f - view), 0, std::max(0.f, all - view));
    ClipOn(x - 4, HEADH, w + 8, view); g_alpha = f; const float sc = ease("scroll", n.scroll);
    if (n.sel < int(R.size()) && canSel(R[n.sel]) && !railFocus) { const float q = HEADH + ease("sel", yy) - sc; Round(x + ox, q, w, ROWH - 4, 10, C(0x262A33)); Outline(x + ox, q, w, ROWH - 4, 10, C(acc(), .35f)); }
    float y = HEADH - sc; const size_t first = hits.size();
    for (int i = 0; i < int(R.size()); i++) { const float h = rowH(R[i]); if (y + h > HEADH && y < HEADH + view) rowDraw(i, x + ox, y, w); y += h; }
    ClipOff(); g_alpha = 1;
    for (size_t i = first; i < hits.size(); i++) { auto& h = hits[i]; const float b = std::min(h.y + h.h, HEADH + view); h.y = std::max(h.y, HEADH); h.h = b - h.y; }
    if (all > view + 1) { const float b = view / all; Round(W - 11, HEADH + (view - view * b) * sc / (all - view), 4, view * b, 2, C(0x4A505D)); }
    Line(x, H - FOOTH + 3, W - 18, H - FOOTH + 3, C(LINE), 1);
    const std::string note = noteNow(); const Item* o = n.sel < int(R.size()) ? &R[n.sel] : nullptr;
    Text(F_SMALL, note.empty() ? C(0xBFC4CE) : C(acc()), x + 4, H - FOOTH + 10, w - 8, 36, !note.empty() ? note : railFocus ? "Up and Down choose a page. Enter opens it." : o ? o->help : "", 0, true);
    const char* e = railFocus ? "open" : !o ? "" : o->kind == LOOK ? "spawn" : o->kind == SWITCH ? "switch" : o->kind == CYCLE ? "next" : o->kind == ACT ? "do it" : o->kind == OPEN ? "open" : "";
    float kx = x + 4; const float ky = H - 27; const std::string kn = keyName();
    kx = keycap(kx, ky, "Arrows", "move"); if (*e) kx = keycap(kx, ky, "Enter", e); if (o && o->kind == LOOK && !railFocus) kx = keycap(kx, ky, "Space", "favourite"); kx = keycap(kx, ky, "Backspace", railFocus ? "close" : "back"); kx = keycap(kx, ky, "Tab", mouseOn ? "mouse off" : "mouse"); if (kx + 90 < W) keycap(kx, ky, kn.c_str(), "close");
}

// ======== part 4: the window ========
static void fitScale() { Z = std::min(3.f, std::max(.7f, gameH / 1080.f)) * Opt.size / 100.f; Z = std::min(Z, std::min(gameW / float(Opt.w), gameH / float(Opt.h))); }
static int pw() { return int(lroundf(Opt.w * Z)); } static int ph() { return int(lroundf(Opt.h * Z)); }
static int shownMore = 0;  // how often the pointer was asked for, to give back the same number
static void keepPointer() { ClipCursor(nullptr); CURSORINFO c = {sizeof c}; if (shownMore < 64 && GetCursorInfo(&c) && !(c.flags & CURSOR_SHOWING)) { shownMore++; ShowCursor(TRUE); } }
static void setMouse(bool on) {
    if (mouseOn == on) return;
    mouseOn = on; const LONG_PTR x = GetWindowLongPtrW(wnd, GWL_EXSTYLE); SetWindowLongPtrW(wnd, GWL_EXSTYLE, on ? x & ~LONG_PTR(WS_EX_TRANSPARENT) : x | WS_EX_TRANSPARENT);
    if (on) ClipCursor(nullptr); else { hover = -1; if (drag >= 0) { drag = -1; ReleaseCapture(); } while (shownMore > 0) { shownMore--; ShowCursor(FALSE); } }
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, LPCWSTR(IDC_ARROW))); return TRUE;
    case WM_LBUTTONDOWN: if (mouseOn) { mouseDown(GET_X_LPARAM(b) / Z, GET_Y_LPARAM(b) / Z); if (drag >= 0) SetCapture(w); } return 0;
    case WM_MOUSEMOVE: if (mouseOn) mouseMove(GET_X_LPARAM(b) / Z, GET_Y_LPARAM(b) / Z); return 0;
    case WM_LBUTTONUP: if (drag >= 0) { drag = -1; ReleaseCapture(); } return 0;
    case WM_RBUTTONDOWN: if (mouseOn && !railFocus) back(); return 0;
    case WM_MOUSEWHEEL: if (mouseOn && !railFocus) key(GET_WHEEL_DELTA_WPARAM(a) > 0 ? VK_UP : VK_DOWN); return 0;
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(w, m, a, b);
}
// The menu key comes two ways: read directly, and as a message from the game window. Whichever is first counts.
static volatile LONG msgHit = 0; static volatile int lastMsgKey = 0; static bool msgHeld[256];
void KeyMessage(int vk, bool down) {
    if (vk <= 0 || vk > 255) return;
    if (down && !msgHeld[vk]) { if (picking) lastMsgKey = vk; else if (vk == Opt.key) InterlockedExchange(&msgHit, 1); }
    msgHeld[vk] = down;
}
static bool mayBeKey(int k) {  // not the menu's own keys, the mouse, Escape, Shift, Ctrl, Alt or the Windows keys
    return k > VK_BACK && k < 0xFF && k != VK_TAB && k != VK_RETURN && k != VK_ESCAPE && k != VK_SPACE && !(k >= VK_LEFT && k <= VK_DOWN) && !(k >= VK_SHIFT && k <= VK_MENU) && !(k >= VK_LSHIFT && k <= VK_RMENU) && k != VK_LWIN && k != VK_RWIN;
}
static bool pickKey() {  // true when the picking is over
    static bool held[256]; static bool fresh = true;
    int got = mayBeKey(lastMsgKey) ? lastMsgKey : 0;
    for (int k = VK_BACK; k < 0xFF; k++) { const bool d = (GetAsyncKeyState(k) & 0x8000) != 0; if (d && !held[k] && !fresh) { if (k == VK_BACK) got = -1; else if (!got && mayBeKey(k)) got = k; } held[k] = d; }
    fresh = false;
    if (!got) return false;
    if (got > 0) { Opt.key = got; dirty(); Say("The menu key is now " + keyName() + "."); }
    picking = false; lastMsgKey = 0; fresh = true;
    return true;
}
struct Find { HWND best; long long area; };
static BOOL CALLBACK each(HWND h, LPARAM l) { auto f = (Find*)l; DWORD p = 0; GetWindowThreadProcessId(h, &p); if (p == GetCurrentProcessId() && h != wnd && IsWindowVisible(h) && !(GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_LAYERED)) { RECT r; GetClientRect(h, &r); const long long a = (long long)r.right * r.bottom; if (a > f->area) { f->area = a; f->best = h; } } return TRUE; }
static bool front() { HWND h = GetForegroundWindow(); DWORD p = 0; if (h) GetWindowThreadProcessId(h, &p); return p == GetCurrentProcessId(); }
void UiThread() {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (!DrawInit()) { Log("the menu could not start Direct2D"); return; }
    WNDCLASSW c = {}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"zVipeerEmergencyMenu"; RegisterClassW(&c);
    wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, c.lpszClassName, L"zVipeer's Emergency Menu", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, c.hInstance, nullptr);
    if (!wnd) { Log("the menu window could not be made (error %lu)", GetLastError()); return; }
    Log("menu ready; key number %d opens it", Opt.key);
    int ks[] = {Opt.key, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_SPACE, VK_BACK, VK_TAB}; const int K = 9;
    bool was[K] = {}, drawn = true; u64 keyAt = 0, since[K] = {}, rep[K] = {}, lastPaint = 0, topAt = 0, findAt = 0; HWND game = nullptr;
    for (;;) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        const bool f = front(); const u64 t = GetTickCount64(); bool hit = false;
        if (picking && !(open_ && f)) picking = false;
        if (picking) { if (pickKey()) { ks[0] = Opt.key; keyAt = t; for (bool& b : was) b = true; } hit = true; }
        if (InterlockedExchange(&msgHit, 0) && f && !picking && t - keyAt > 250) { keyAt = t; key(ks[0]); hit = true; }
        for (int i = 0; i < K && !picking; i++) {
            const bool dn = (GetAsyncKeyState(ks[i]) & 0x8000) != 0;
            if (f && dn) { if (!was[i]) { since[i] = t; if (i || t - keyAt > 250) { if (!i) keyAt = t; key(ks[i]); } hit = true; } else if (i > 0 && i < 5 && since[i] && t - since[i] > 320 && t - rep[i] > 55) { rep[i] = t; key(ks[i]); hit = true; } }
            if (!dn) since[i] = 0;
            was[i] = dn;
        }
        if (optDirty && t - optT > 1200 && drag < 0) { optDirty = false; if (!SaveSettings()) Log("the settings file could not be written"); }
        const bool want = open_ && f; setMouse(want && Opt.mouse);
        if (want) {
            if (!game || t - findAt > 500 || !IsWindow(game)) { Find g = {}; EnumWindows(each, LPARAM(&g)); game = g.best; findAt = t; }
            POINT p = {0, 0}; if (game) { RECT r; ClientToScreen(game, &p); if (GetClientRect(game, &r) && r.right > 0 && r.bottom > 0) { gameW = r.right; gameH = r.bottom; } }
            fitScale(); const int x = std::min(Opt.x, std::max(0, gameW - pw())), y = std::min(Opt.y, std::max(0, gameH - ph())); const bool fade = t - openT < 170;
            if (hit || !shown || moving || fade || drag >= 0 || t - lastPaint > 120) {
                lastPaint = t;
                if (DrawBegin(pw(), ph(), Z)) { paint(); const bool k = DrawPresent(wnd, p.x + x, p.y + y, Opt.anim && fade ? .15f + .85f * (t - openT) / 170.f : 1); if (k != drawn) { drawn = k; if (!k) Log("the menu could not be drawn (error %lu)", GetLastError()); } }
                if (!shown || t - topAt > 1000) { topAt = t; SetWindowPos(wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE); }
            }
            if (mouseOn) keepPointer();
        } else if (shown) ShowWindow(wnd, SW_HIDE);
        shown = want; MsgWaitForMultipleObjects(0, nullptr, FALSE, want ? (moving ? 8 : 16) : 25, QS_ALLINPUT);
    }
}

// ---- while the menu is open the game does not get its keys, nor the mouse while the menu has it ----
static decltype(&GetAsyncKeyState) rA; static decltype(&GetRawInputData) rR; static decltype(&GetKeyState) rK;
static bool ours(int v) { return v == VK_UP || v == VK_DOWN || v == VK_LEFT || v == VK_RIGHT || v == VK_RETURN || v == VK_BACK || v == VK_SPACE || v == VK_TAB || v == Opt.key || (mouseOn && (v == VK_LBUTTON || v == VK_RBUTTON || v == VK_MBUTTON || v == VK_XBUTTON1 || v == VK_XBUTTON2)); }
static SHORT WINAPI hA(int v) { return UiOpen() && ours(v) ? 0 : rA(v); }
static SHORT WINAPI hK(int v) { return UiOpen() && ours(v) ? 0 : rK(v); }
static UINT WINAPI hR(HRAWINPUT h, UINT c, LPVOID d, PUINT s, UINT z) {
    const UINT r = rR(h, c, d, s, z);
    if (UiOpen() && c == RID_INPUT && d && r != UINT(-1) && r >= 40) {
        auto i = (RAWINPUT*)d;
        if (i->header.dwType == RIM_TYPEKEYBOARD && !(i->data.keyboard.Flags & RI_KEY_BREAK) && ours(i->data.keyboard.VKey)) { i->data.keyboard.VKey = 0xFF; i->data.keyboard.MakeCode = 0; }
        if (mouseOn && i->header.dwType == RIM_TYPEMOUSE) { auto& q = i->data.mouse; q.lLastX = q.lLastY = 0; q.usButtonFlags &= RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_UP | RI_MOUSE_MIDDLE_BUTTON_UP | RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP; q.usButtonData = 0; }
    }
    return r;
}
static void** slot(const char* fn) {
    u8* b = (u8*)GetModuleHandleW(nullptr); auto n = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); auto& dd = n->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; if (!dd.VirtualAddress) return nullptr;
    for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(b + dd.VirtualAddress); d->Name; d++) {
        if (_stricmp((char*)b + d->Name, "user32.dll") || !d->OriginalFirstThunk) continue;
        auto o = (u64*)(b + d->OriginalFirstThunk); auto t = (void**)(b + d->FirstThunk); for (; *o; o++, t++) if (!(*o >> 63) && !strcmp((char*)b + *o + 2, fn)) return t;
    }
    return nullptr;
}
void HideKeys() {
    struct { const char* n; void* o; void** r; } h[] = {{"GetAsyncKeyState", (void*)hA, (void**)&rA}, {"GetKeyState", (void*)hK, (void**)&rK}, {"GetRawInputData", (void*)hR, (void**)&rR}}; int c = 0;
    for (auto& x : h) { void** s = slot(x.n); if (!s) continue; *x.r = *s; DWORD o; if (VirtualProtect(s, 8, PAGE_READWRITE, &o)) { InterlockedExchangePointer(s, x.o); VirtualProtect(s, 8, o, &o); c++; } }
    Log("menu keys kept from the game while the menu is open: %d of 3 places", c);
}

#ifdef ES_TEST  // the test program drives the menu without a game
void TestKey(int k) { key(k); }
void TestOpen() { open_ = shown = true; }
std::string TestPage() { build(); settle(); return title; }
std::string TestRow() { build(); settle(); auto& n = nav.back(); return n.sel < int(R.size()) ? R[n.sel].l + "|" + R[n.sel].v : ""; }
void TestPick() { picking = true; }
bool TestPickDone() { return pickKey(); }
int TestRows() { build(); return int(R.size()); }
bool TestDraw(HDC d, int* w, int* h) { fitScale(); const int an = Opt.anim; Opt.anim = 0; *w = pw(); *h = ph(); const bool k = DrawBegin(pw(), ph(), Z); if (k) { paint(); DrawPrint(d); } Opt.anim = an; return k; }
#endif
