// Hold H on a tuning panel to rev the engine and hear the change (from ECU Tuning, 26 Dec 2026 shared with Exhaust Tuning).
// 0.7.21 takes the throttle to 0 every frame while the garage locks the car's controls, so what a plugin sets never reaches the
// engine. The game's own setter (every write goes through it) gives the held engine full throttle instead. Each plugin has its own
// stub and they chain: whichever hooks second jumps on to the first one's. The boats' governor (boats.cpp, a far jump to its own
// setter) is there from the start and is kept the same way.
#pragma once
#include "../include/mt_plugin.hpp"
#include "../include/typing.hpp"
namespace revhold {
using namespace mt;
inline uintptr_t* held;   // the engine beside the stub, 0 = nobody. No site on another build: H works through SetThrottle alone.
inline uintptr_t fThrottle, fStarter, fIgnition;
inline int oEngine = -1, oPedal = -1, oRevs = -1;
inline bool revving;

inline void hook() {
    static bool tried;
    if (tried) return;
    tried = true;
    auto own = find_sig("F3 0F 5D 0D ?? ?? ?? ?? 0F 57 C0 F3 0F 5F C8 F3 0F 11 89 F0 02 00 00 C3");
    auto theirs = find_sig("E9 ?? ?? ?? ?? 90 90 90 ?? ?? ?? ?? 0F 5F C8 F3 0F 11 89 F0 02 00 00 C3");  // one of our stubs, whatever was there before it
    auto gov = find_sig("48 B8 ?? ?? ?? ?? ?? ?? ?? ?? FF E0 0F 5F C8 F3 0F 11 89 F0 02 00 00 C3");     // mov rax, setter; jmp rax
    if (own.size() + theirs.size() + gov.size() != 1) { MT_LOG("rev: the throttle setter was not found (%d, %d, %d) -- H may do nothing", (int)own.size(), (int)theirs.size(), (int)gov.size()); return; }
    uintptr_t at = !own.empty() ? own[0] : !theirs.empty() ? theirs[0] : gov[0];
    uint8_t* stub = nullptr;
    for (uintptr_t q = (at & ~(uintptr_t)0xFFFF) - 0x10000; at - q < 0x70000000 && !stub; q -= 0x10000)
        stub = (uint8_t*)VirtualAlloc((void*)q, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub) { MT_LOG("rev: no room for the stub -- H may do nothing"); return; }
    uint8_t c[] = {
        0x48, 0x3B, 0x0D, 0xF9, 0, 0, 0,        // cmp rcx,[stub+0x100]
        0x75, 0x08,                             // jne +8
        0xF3, 0x0F, 0x10, 0x0D, 0xF7, 0, 0, 0,  // movss xmm1,[stub+0x108]
        0xF3, 0x0F, 0x5D, 0x0D, 0xEF, 0, 0, 0,  // minss xmm1,[stub+0x108]   (the original, against the same 1.0; twice does no harm)
        0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};  // mov rax, next; jmp rax: back, or to what was there first (rax is free here)
    uintptr_t next = !own.empty() ? at + 8 : !theirs.empty() ? at + 5 + get<int>(at + 1) : get<uintptr_t>(at + 2);
    memcpy(c + sizeof c - 10, &next, 8);
    memcpy(stub, c, sizeof c);
    float one = 1; memcpy(stub + 0x108, &one, 4);
    uint8_t j[8] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    int to = (int)((uintptr_t)stub - (at + 5));
    memcpy(j + 1, &to, 4);
    if (!api->patch_bytes(at, j, sizeof j)) { MT_LOG("rev: patch refused -- H may do nothing"); return; }
    held = (uintptr_t*)(stub + 0x100);
    MT_LOG("rev: H holds the throttle at the game's setter%s", !gov.empty() ? " (after the boats' governor)" : own.empty() ? " (after another plugin)" : "");
}
// Every tick, whatever is open: vehicle 0 or open false lets go.
inline void tick(uintptr_t vehicle, bool open) {
    if (oEngine < 0) {
        uintptr_t cVeh = api->find_object("Class", "MTVehicle", "/Script/MotorTown");
        fThrottle = api->find_object("Function", "SetThrottle", "MTEngineComponent");
        fStarter = api->find_object("Function", "SetStarterOn", "MTEngineComponent");
        fIgnition = api->find_object("Function", "IsIgnitionOn", "MTEngineComponent");
        uintptr_t cEng = api->find_object("Class", "MTEngineComponent", "/Script/MotorTown"), sHot = api->find_object("ScriptStruct", "MTEngineHotState", "/Script/MotorTown");
        if (cEng && sHot) { int a = off(cEng, "NetLC_EngineHotState"), b = off(sHot, "CurrentRPM"); if (a >= 0 && b >= 0) oRevs = a + b; }
        if (cVeh) { oEngine = off(cVeh, "EngineComponent"); oPedal = off(cVeh, "Throttle"); }
        if (oEngine < 0) return;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    bool want = open && vehicle && pid == GetCurrentProcessId() && typing::down('H');
    if (want) hook();
    uintptr_t engine = vehicle ? get<uintptr_t>(vehicle + oEngine) : 0;
    if (held) *held = want ? engine : 0;
    if (!want && !revving) return;
    static float top; float rpm = engine && oRevs >= 0 ? get<float>(engine + oRevs) : 0;
    if (want) top = revving && top > rpm ? top : rpm;
    else MT_LOG("rev: H let go, it reached %.0f rpm", top);
    revving = want && engine;
    if (!engine || !fThrottle) return;
    float open1 = want ? 1.0f : 0.0f;
    unsigned char q[0x10] = {0};
    memcpy(q, &open1, 4);
    api->process_event(engine, fThrottle, q);
    if (oPedal >= 0) wr(vehicle + oPedal, &open1, 4);
    if (!want || !fIgnition || !fStarter) return;
    unsigned char on[0x10] = {0};
    api->process_event(engine, fIgnition, on);
    if (on[0]) return;
    unsigned char crank[0x10] = {1};  // off: crank it first
    api->process_event(engine, fStarter, crank);
}
}  // namespace revhold
