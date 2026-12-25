// SPDX-License-Identifier: GPL-3.0-or-later
// Loads the finished DLL next to a stand-in ScriptHook and checks that it attaches, makes its window and opens on its key.
#include <windows.h>
#include <cstdio>
int main() {
    WNDCLASSA c = {}; c.lpfnWndProc = DefWindowProcA; c.lpszClassName = "SmokeGame"; RegisterClassA(&c);
    HWND g = CreateWindowA("SmokeGame", "Emergency Menu test", WS_OVERLAPPEDWINDOW, 100, 100, 1000, 760, 0, 0, 0, 0); ShowWindow(g, SW_SHOW); SetForegroundWindow(g);
    (void)GetAsyncKeyState(VK_F24); (void)GetKeyState(VK_F24); UINT z = 0; GetRawInputData(nullptr, RID_INPUT, nullptr, &z, sizeof(RAWINPUTHEADER));
    HMODULE core = LoadLibraryA("shvi_core.dll"), mod = LoadLibraryA("EmergencyMenu.dll"); if (!core || !mod) { printf("FAIL: not loaded\n"); return 1; }
    auto tick = (void (*)())GetProcAddress(core, "SmokeTick"); auto key = (void (*)(int))GetProcAddress(core, "SmokeKey");
    auto run = [&](int ms) { const ULONGLONG t = GetTickCount64(); while (GetTickCount64() - t < ms) { MSG m; while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m); tick(); Sleep(10); } };
    run(1500); HWND w = FindWindowW(L"zVipeerEmergencyMenu", nullptr); DWORD p = 0; GetWindowThreadProcessId(w, &p); DWORD fp = 0; GetWindowThreadProcessId(GetForegroundWindow(), &fp);
    const bool mine = w && p == GetCurrentProcessId(), fg = fp == p, before = mine && IsWindowVisible(w); key(VK_PAUSE); run(700); DWORD fp2 = 0; GetWindowThreadProcessId(GetForegroundWindow(), &fp2); const bool still = fp2 == p; const bool open = mine && IsWindowVisible(w); RECT r = {}; if (mine) GetWindowRect(w, &r); key(VK_PAUSE); run(500); const bool closed = mine && !IsWindowVisible(w);
    printf("window %d, in front %d, hidden at first %d, opens on Pause %d (%ld x %ld), closes again %d, still in front %d\n", mine, fg, !before, open, r.right - r.left, r.bottom - r.top, closed, still); fflush(stdout);
    TerminateProcess(GetCurrentProcess(), mine && !before && (!fg || !still || (open && closed)) ? 0 : 1);
}
