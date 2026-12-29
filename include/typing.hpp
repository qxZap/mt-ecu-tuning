// typing.hpp -- is the player typing (the chat box or any other text field)? (28 Dec 2026, user: "keystrokes while typing in chat
// are captured by other plugins".) Two lines in a plugin:
//   #include "../include/typing.hpp"          after mt_plugin.hpp
//   typing::down(vk)                          instead of  GetAsyncKeyState(vk) & 0x8000
// down() reads as "released" while a text field has the keyboard, so a key held when the chat opens is let go; a key that was
// down while typing (the last letter, Enter) counts again only after it has been let go once. Any thread.
// A window hook that takes keys away from the game must let them through while typing::busy(): add  && !typing::busy()  to its
// WM_KEYDOWN / WM_MOUSEWHEEL test, never to WM_KEYUP (a key-up it owes must still be handled).
#pragma once
#include <atomic>
#include <mutex>
#include <vector>
#include "mt_plugin.hpp"

namespace typing {
using namespace mt;
struct Box { uintptr_t o; int idx; bool chat; };
inline std::mutex mu;                               // boxes
inline std::vector<Box> boxes;                      // every live text field, from the scan thread
inline std::atomic<bool> on{false};
inline std::atomic<ULONGLONG> askedAt{0}, answeredAt{0};
inline std::atomic<bool> held[256];

inline bool cursorUp() { CURSORINFO ci{sizeof ci}; return GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING); }

// the rule of down(), apart from Windows and the game: what a key reads as, given what it physically is
inline bool filter(bool physical, bool typingNow, std::atomic<bool>& h) {
    if (!physical) { h = false; return false; }
    if (typingNow) h = true;
    return !h;
}

inline DWORD WINAPI scanThread(LPVOID) {            // walks the object table off the game thread: every 10 s, and when a menu opens
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    uintptr_t cls[4] = {0}, cChat = 0; bool cursorWas = false; ULONGLONG at = 0;
    while (!api->stopping()) {
        Sleep(250);
        const bool cur = cursorUp(), opened = cur && !cursorWas; cursorWas = cur;
        if (!opened && at && GetTickCount64() - at < 10000) continue;
        if (!api->game_thread_ready()) continue;
        at = GetTickCount64();
        static const char* names[4] = {"EditableTextBox", "EditableText", "MultiLineEditableTextBox", "MultiLineEditableText"};
        for (int k = 0; k < 4; k++) if (!cls[k]) cls[k] = api->find_object("Class", names[k], "/Script/UMG");
        if (!cChat) cChat = api->find_object("Class", "ChatWidget", "/Script/MotorTown");
        if (!cls[0]) continue;
        std::vector<Box> v;
        for (int i = 0, n = api->num_objects(); i < n; i++) {
            const uintptr_t o = api->object(i); if (!o) continue;
            const uintptr_t c = classOf(o); if (c != cls[0] && c != cls[1] && c != cls[2] && c != cls[3]) continue;
            const uintptr_t tree = outerOf(o), w = tree ? outerOf(tree) : 0;   // field -> its WidgetTree -> the widget it sits in
            if (isCDO(o) || !w || objName(classOf(w)) == "WidgetBlueprintGeneratedClass") continue;   // a blueprint's template
            v.push_back({o, i, cChat && api->is_a(classOf(w), cChat) != 0});
        }
        static size_t told = (size_t)-1; if (told == (size_t)-1 && !v.empty()) { told = v.size(); MT_LOG("typing: %zu text field(s) watched; our keys rest while one has the keyboard", told); }
        std::lock_guard<std::mutex> g(mu); boxes.swap(v);
    }
    return 0;
}

inline void ask(void*) {                            // game thread
    static uintptr_t fFocus = 0, cW = 0; static ULONGLONG tried = 0;
    if (!fFocus && GetTickCount64() - tried > 5000) { tried = GetTickCount64(); fFocus = api->find_object("Function", "HasKeyboardFocus", "Widget"); cW = api->find_object("Class", "Widget", "/Script/UMG"); }
    bool now = false;
    if (fFocus && cW) {
        std::vector<Box> v; { std::lock_guard<std::mutex> g(mu); v = boxes; }
        const bool cur = cursorUp();                // outside the chat, a text field sits in a menu: the cursor is up
        for (const Box& b : v) {
            if (now || (!b.chat && !cur)) continue;
            if (api->object(b.idx) != b.o || !api->is_a(classOf(b.o), cW)) continue;
            unsigned char r[0x10] = {0}; api->process_event(b.o, fFocus, r); now = r[0] != 0;
        }
    }
    static int told = 0;
    if (now != on && told < 10) { told++; MT_LOG("typing: %s", now ? "a text field has the keyboard, our keys rest" : "done"); }
    on = now; answeredAt = GetTickCount64();
}

inline bool busy() {
    static const bool started = [] { if (HANDLE h = CreateThread(nullptr, 0, scanThread, nullptr, 0, nullptr)) CloseHandle(h); return true; }(); (void)started;
    const ULONGLONG t = GetTickCount64(); ULONGLONG a = askedAt;
    if (t - a >= 50 && api->game_thread_ready() && !api->stopping() && (answeredAt >= a || t - a > 2000) && askedAt.compare_exchange_strong(a, t)) api->run_on_game_thread(ask, nullptr);
    return on && t < answeredAt + 1000;             // no answer for a second (a load): not typing
}
inline bool down(int vk) { return vk > 0 && vk < 256 && filter((GetAsyncKeyState(vk) & 0x8000) != 0, busy(), held[vk]); }

inline int selfTest() {                             // 0 = ok, else the failing line
    std::atomic<bool> h{false};
    if (!filter(true, false, h)) return __LINE__;   // plain press
    if (filter(true, true, h)) return __LINE__;     // chat opens with it held: released
    if (filter(true, false, h)) return __LINE__;    // chat closed, still held: stays released
    if (filter(false, false, h)) return __LINE__;
    if (!filter(true, false, h)) return __LINE__;   // let go once: counts again
    filter(false, false, h);
    if (filter(true, true, h) || filter(false, true, h) || !filter(true, false, h)) return __LINE__;   // typed and let go while typing
    return 0;
}
}  // namespace typing
