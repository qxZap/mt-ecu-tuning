// soft_load.hpp (26 Dec 2026) -- assets in memory without stopping the game.
//
// The freeze of 26 Dec 00:49:19 (#tp to the Mangalia airport): LoadAsset_Blocking on the game thread while the world was
// streaming the new place in never came back. PerformanceTown's sampler caught the stack: boats::tick > seaMove > lifeScan >
// makeSchool > loadAsset > the engine's FlushAsyncLoading, spinning in TickAsyncLoading + Sleep for good, and not one new
// object in the world afterwards. So anything that can happen just after a teleport asks here first:
//   if (!softload::ready(world, {path, ...})) return;   // asked for; try again on a later tick
//   ... loadAsset(path)                                 // resident now: the blocking load is only a lookup
// The request is the engine's own latent LoadAsset (KismetSystemLibrary): it loads over the coming frames and never waits.
// A path nobody ships counts as ready after 2 minutes ("gone"), and the callers' loadAsset returns 0 for it, as before.
// Game thread only. Every resident asset is kept (rooted) here; never give it an actor.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "../include/mt_plugin.hpp"

namespace softload {
struct Ask { ULONGLONG first = 0, last = 0, seen = 0; bool kept = false; };
inline std::map<std::wstring, Ask>& asks() { static std::map<std::wstring, Ask> m; return m; }
struct Fns {
    uintptr_t cdo, path, ref, obj, load;
    int pIn, pRet, rIn, rRet, oIn, oRet, lCtx, lAsset, lDone, lInfo;
    bool ok, canLoad;
};
inline const Fns& fns() {
    static const Fns f = [] {
        using namespace mt;
        auto fn = [](const char* n) { return api->find_object("Function", n, "KismetSystemLibrary"); };
        auto at = [](uintptr_t fn, const char* n) { return fn ? off(fn, n) : -1; };
        Fns r{};
        r.cdo = api->find_object("KismetSystemLibrary", "Default__KismetSystemLibrary", "/Script/Engine");
        r.path = fn("MakeSoftObjectPath"); r.ref = fn("Conv_SoftObjPathToSoftObjRef"); r.obj = fn("Conv_SoftObjectReferenceToObject"); r.load = fn("LoadAsset");
        r.pIn = at(r.path, "PathString"); r.pRet = at(r.path, "ReturnValue"); r.rIn = at(r.ref, "SoftObjectPath"); r.rRet = at(r.ref, "ReturnValue");
        r.oIn = at(r.obj, "SoftObject"); r.oRet = at(r.obj, "ReturnValue");
        r.lCtx = at(r.load, "WorldContextObject"); r.lAsset = at(r.load, "Asset"); r.lDone = at(r.load, "OnLoaded"); r.lInfo = at(r.load, "LatentInfo");
        r.ok = r.cdo && r.pIn >= 0 && r.pRet >= 0 && r.rIn >= 0 && r.rRet > r.rIn && r.oIn >= 0 && r.oRet > r.oIn && r.oRet <= 0x78;
        r.canLoad = r.ok && r.lCtx >= 0 && r.lAsset >= 0 && r.lDone > r.lAsset && r.lInfo > r.lDone && r.lInfo <= 0x80;
        if (!r.canLoad) MT_LOG("soft load: the engine's LoadAsset is not as expected -- assets load the old, blocking way");
        return r;
    }();
    return f;
}
// a TSoftObjectPtr for the path into `out` (0x80 bytes), its size back
inline int softPtr(const std::wstring& p, unsigned char* out) {
    const Fns& f = fns();
    alignas(16) unsigned char a[0x80] = {0}, b[0x80] = {0};
    struct { const wchar_t* d; int n, m; } fs = {p.c_str(), (int)p.size() + 1, (int)p.size() + 1};
    memcpy(a + f.pIn, &fs, sizeof fs);
    mt::api->process_event(f.cdo, f.path, a);
    const int n = f.rRet - f.rIn < 0x40 ? f.rRet - f.rIn : 0x40;
    memcpy(b + f.rIn, a + f.pRet, n);
    mt::api->process_event(f.cdo, f.ref, b);
    const int size = f.oRet - f.oIn < 0x40 ? f.oRet - f.oIn : 0x40;
    memcpy(out, b + f.rRet, size);
    return size;
}
inline uintptr_t resident(const std::wstring& p) {
    const Fns& f = fns();
    if (!f.ok) return 0;
    alignas(16) unsigned char q[0x100] = {0}, s[0x80] = {0};
    const int n = softPtr(p, s);
    memcpy(q + f.oIn, s, n);
    mt::api->process_event(f.cdo, f.obj, q);
    uintptr_t o = 0;
    memcpy(&o, q + f.oRet, 8);
    return o;
}
// starts the engine's latent load; `actor` = any living actor of the world (its latent actions are this load's owner)
inline void request(const std::wstring& p, uintptr_t actor) {
    const Fns& f = fns();
    alignas(16) unsigned char q[0x100] = {0}, s[0x80] = {0};
    const int n = softPtr(p, s);
    static int uuid = 0x50F7;
    struct { int link, id; uint64_t fn; uintptr_t target; } info = {-1, uuid++, 0, actor};   // FLatentActionInfo: no function to run after
    memcpy(q + f.lCtx, &actor, 8);
    memcpy(q + f.lAsset, s, n);
    memcpy(q + f.lInfo, &info, sizeof info);                                               // OnLoaded stays zero: unbound
    mt::api->process_event(f.cdo, f.load, q);
}
static const ULONGLONG kAgainMs = 20000, kGoneMs = 120000;
// asked for two minutes ago and still not there: not shipped (or stuck); the callers' loadAsset must not block on it
inline bool gone(const std::wstring& p) {
    auto it = asks().find(p);
    return it != asks().end() && it->second.first && GetTickCount64() - it->second.first > kGoneMs && !resident(p);
}
inline bool one(const std::wstring& p, uintptr_t actor) {
    Ask& a = asks()[p];
    if (const uintptr_t o = resident(p)) {
        if (!a.kept) { mt::api->keep(o); a.kept = true; }
        a.first = a.last = 0;
        return true;
    }
    if (!fns().canLoad) return true;                                                       // the old way: the caller blocks
    const ULONGLONG t = GetTickCount64();
    if (a.last && t - a.seen > 5000) a.first = a.last = 0;                                  // nobody asked meanwhile (another world): from the start
    a.seen = t;
    if (a.first && t - a.first > kGoneMs) {
        if (a.last) { a.last = 0; MT_LOG("soft load: %ls is not there after %llu s -- taken as not shipped", p.c_str(), kGoneMs / 1000); }
        return true;
    }
    if (!actor) return false;
    if (!a.first) a.first = t;
    if (!a.last || t - a.last > kAgainMs) { a.last = t; request(p, actor); }                // again: a world change drops the request
    return false;
}
// true once every path is in memory (or gone). Asks for all of them at once, waits for none.
inline bool ready(uintptr_t actor, const std::vector<std::wstring>& paths) {
    bool all = true;
    for (auto& p : paths) if (!p.empty() && !one(p, actor)) all = false;
    return all;
}
}
