// warm_load.hpp (26 Dec 2026) -- a head start for assets a plugin then loads the blocking way.
// LoadAsset_Blocking right after a teleport can hang for good (soft_load.hpp has the evidence). warm() asks for the files without
// waiting and says true once they are in memory, so the blocking load is only a lookup. Optional paks may be missing, and a
// caller may ask only now and then, so 10 s after the first ask it says true regardless and the old load decides.
#pragma once
#include "soft_load.hpp"
struct Warm { bool done = false; DWORD first = 0; };
static bool warm(Warm& w, uintptr_t actor, const std::vector<std::wstring>& paths) {
    if (w.done) return true;
    DWORD now = GetTickCount();
    if (!w.first) w.first = now | 1;
    return w.done = softload::ready(actor, paths) || now - w.first > 10000;
}
static std::wstring dotted(const std::wstring& package) { return package + L"." + package.substr(package.rfind(L'/') + 1); }
