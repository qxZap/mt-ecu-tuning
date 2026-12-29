// The exhaust in ECU Tuning -- the exhaust's parts shape its sound and the flames. Included by ecu_tuning.cpp inside namespace
// xpart; its own mod until 12-29 (the user: "fully immersed within ECU tuning").
//
// ECU Tuning > Exhaust, per vehicle: headers, resonator, pipe, drone pipe, muffler, tips. The engine in front of it is read off
// the car (cylinders, turbo, supercharger), the cat and the boost off the tune (ecuTuneFor). exhaust_model.hpp turns the parts into
// the settings of five of Unreal's own source effects; this puts them on the sounds the game already plays: the exhaust layers
// (MTEngineSoundComponent.ExhaustAudioComponents), or for the many engines that are one cue, engine and exhaust together, that
// cue (MTEngineComponent.AudioComponent). A car nobody tuned is not touched.
//
// The setup travels on the car like a Custom Plates design: two Customization colours with slot names no material has (QXX0,
// QXX1), so it saves with the car and other players with this plugin hear it. exhaust_tuning.ini [Vehicle<id>] keeps a copy for the
// player's own cars, because every plugin sends the whole list and an older copy can land on top (see check()).
// Needs the pak's W_QX_Exhaust for the panel; without it the setups on the cars still sound.
static const wchar_t* INI = L"exhaust_tuning.ini";

struct Ref { int index; uintptr_t ptr; };
static Ref refOf(uintptr_t o) { return {o ? get<int>(o + L().obj_index) : 0, o}; }
static bool alive(const Ref& r) { return r.ptr && api->object(r.index) == r.ptr && !(get<uint32_t>(r.ptr + L().obj_flags) & 0x18000); }
static bool dyingObj(uintptr_t o) { return !alive(refOf(o)); }
struct FStr { const wchar_t* data; int num, max; };
static FStr str(const wchar_t* s) { int n = (int)wcslen(s) + 1; return {s, n, n}; }

static uintptr_t cVeh, cPC, cChain, cFx[5], fxSet[5];
static uintptr_t gameplayCDO, stringCDO, systemCDO;
static uintptr_t fActors, fSpawn, fGetPawn, fGetPC, fSendCustom, fToName, fConcat, fPlay, fPlaying, fPath, fRef, fLoad;
static int oEngine, oSoundComp, oCue, oCueSound, oCueVol, oData, oProp, oTorque, oFuel, oHot, oRpm, oExhaust, oSoundData, oMaster, oExhVol, oVolume, oChain, oEntries, oId, oCustom, cColors, cSlot, cColor, cSize,
    customSize, pSendVehicle, pSendCustom;
static std::mutex lock;
static Ref player;                   // the player controller: the world to ask in
static volatile LONG queued;
static uintptr_t pnCar;              // the car on the Exhaust tab, 0 = the tab is not open

static uintptr_t loadAsset(const wchar_t* path) {
    unsigned char a[0x80] = {0}, b[0x80] = {0}, c[0x80] = {0};
    FStr s = str(path);
    int in = off(fRef, "SoftObjectPath"), load = off(fLoad, "Asset"), got = off(fLoad, "ReturnValue");
    memcpy(a + off(fPath, "PathString"), &s, sizeof s);
    api->process_event(systemCDO, fPath, a);
    memcpy(b + in, a + off(fPath, "ReturnValue"), off(fRef, "ReturnValue") - in);
    api->process_event(systemCDO, fRef, b);
    memcpy(c + load, b + off(fRef, "ReturnValue"), got - load);
    api->process_event(systemCDO, fLoad, c);
    uintptr_t out = 0;
    memcpy(&out, c + got, 8);
    return rooted(out);
}

// ---- the car ----
static int64_t idOf(uintptr_t car) { return get<long long>(car + oId); }
static uintptr_t soundOf(uintptr_t car) { uintptr_t e = get<uintptr_t>(car + oEngine); return e ? get<uintptr_t>(e + oSoundComp) : 0; }
// Petrol or diesel, and not a boat (the user: no tuning on boats). Not by its sounds: the game makes the engine's sound
// component when the engine starts, so in the garage there is none (12-26: no button on any car).
static bool canTune(uintptr_t car) {
    uintptr_t e = car ? get<uintptr_t>(car + oEngine) : 0, d = e ? get<uintptr_t>(e + oData) : 0;
    if (!d) return false;
    uint8_t fuel = get<uint8_t>(d + oProp + oFuel);  // EMTFuelType: 1 gasoline, 2 diesel, 3 electric
    return (fuel == 1 || fuel == 2) && !isBoatVehicle(car);
}

// ---- the engine in front of the exhaust ----
struct EngineSpec { const char* key; int cyl; double litres; char layout; };
static const EngineSpec SPECS[] = {
#include "engine_specs.inc"
};
static int oParts = -1, oPartKey = -1, oPartSlot = -1, partSize = 0, oTurbo = -1, oMax;
static std::string part(uintptr_t car, int slot) {
    uintptr_t d = get<uintptr_t>(car + oParts); int n = get<int>(car + oParts + 8);
    for (int i = 0; d && i < n && i < 256; i++) {
        uintptr_t p = d + (uintptr_t)i * partSize;
        if (get<uint8_t>(p + oPartSlot) != slot) continue;
        std::string s = name(get<uint32_t>(p + oPartKey)); int num = get<int>(p + oPartKey + 4);
        return num > 0 ? s + "_" + std::to_string(num - 1) : s;
    }
    return "";
}
static int stageOf(std::string s) {
    for (char& c : s) c = (char)tolower((unsigned char)c);
    size_t at = s.find("stage");
    return at != std::string::npos && at + 5 < s.size() && isdigit((unsigned char)s[at + 5]) ? s[at + 5] - '0' : 0;
}
static bool noCat(uintptr_t car) { double cat = 1, boost = 0.5; return ecuTuneFor(car, &cat, &boost) && cat == 0; }
static const exh::Engine& engineOf(uintptr_t car) {  // read again every 2 s: a swap in the garage shows
    struct Known { DWORD at; int index; exh::Engine e; };
    static std::map<uintptr_t, Known> known;
    if (known.size() > 256) known.clear();
    Known& k = known[car]; DWORD now = GetTickCount(); int index = get<int>(car + L().obj_index);
    if (k.at && k.index == index && now - k.at < (car == pnCar ? 300u : 2000u)) return k.e;
    k.at = now | 1; k.index = index; k.e = exh::Engine{};
    exh::Engine& e = k.e;
    uintptr_t c = get<uintptr_t>(car + oEngine), d = c ? get<uintptr_t>(c + oData) : 0;
    if (!d) return e;
    e.torque = get<float>(d + oProp + oTorque) / 10000.0;  // MaxTorque is Nm x 10000
    e.diesel = get<uint8_t>(d + oProp + oFuel) == 2;
    e.turbo = oTurbo >= 0 && get<uint8_t>(c + oTurbo);
    int blower = 0, stage = 0; bool known1 = false;
    if (partSize > 0) {  // EMTVehiclePartSlot: 2 engine, 5 intake, 7 turbocharger
        std::string key = part(car, 2), intake = part(car, 5);
        for (auto& s : SPECS) if (key == s.key) { e.cyl = s.cyl; e.litres = s.litres; e.layout = s.layout; known1 = true; break; }
        if (intake.find("upercharger") != std::string::npos) { e.blower = true; blower = (std::max)(1, stageOf(intake)); }
        if (e.turbo) stage = stageOf(part(car, 7));
    }
    if (!known1) {  // shortcut: another mod's engine, guessed from its power as ECU Tuning does; list the row in EngineSpecs/specs.py instead
        double hp = e.torque * get<float>(d + oProp + oMax) * 0.8 / 7121, l = exh::clip(hp / (e.diesel ? 32 : 80), 0.1, 20);
        e.litres = l; e.cyl = l < 0.3 ? 1 : l < 0.8 ? 2 : l < 2.6 ? 4 : l < 3.8 ? 6 : l < 7.5 ? 8 : 12; e.layout = e.cyl >= 8 ? 'V' : 'I';
    }
    double cat = 1, boost = 0.5;
    if (!ecuTuneFor(car, &cat, &boost)) { cat = 1; boost = 0.5; }
    e.cat = cat != 0; e.gas = exh::gasOf(e.turbo, stage, blower, boost);
    return e;
}
static bool sameEngine(const exh::Engine& a, const exh::Engine& b) { return a.torque == b.torque && a.gas == b.gas && a.cyl == b.cyl && a.diesel == b.diesel && a.turbo == b.turbo && a.cat == b.cat; }

static uint64_t carrier[2];  // QXX0, QXX1
static int carried(uint64_t n) { return n == carrier[0] ? 0 : n == carrier[1] ? 1 : -1; }
static bool readCar(uintptr_t car, exh::Setup& out) {
    uintptr_t d = get<uintptr_t>(car + oCustom + cColors);
    int n = get<int>(car + oCustom + cColors + 8), got = 0;
    uint32_t w[2] = {0, 0};
    for (int i = 0; d && i < n && i < 200; i++) {
        uintptr_t e = d + (uintptr_t)i * cSize;
        int at = carried(get<uint64_t>(e + cSlot));
        if (at < 0) continue;
        w[at] = get<uint32_t>(e + cColor) & 0xFFFFFF;
        got |= 1 << at;
    }
    return got == 3 && exh::unpack(w, out);
}
// The list goes back whole: the car's own colours and every other plugin's, then ours.
static void sendCar(uintptr_t car, const exh::Setup& s) {
    uint32_t want[2];
    exh::pack(s, want);
    uintptr_t d = get<uintptr_t>(car + oCustom + cColors);
    int n = get<int>(car + oCustom + cColors + 8), have = 0;
    static unsigned char list[0x40 * 210];
    if (n < 0 || n > 200 || cSize > 0x40 || customSize > 0x38) return;
    for (int i = 0; d && i < n; i++) {
        uintptr_t e = d + (uintptr_t)i * cSize;
        if (carried(get<uint64_t>(e + cSlot)) >= 0) continue;
        if (!rd(e, list + (size_t)have * cSize, cSize)) return;  // never send a list with a hole in it
        have++;
    }
    for (int i = 0; i < 2; i++) {
        unsigned char* e = list + (size_t)(have + i) * cSize;
        memset(e, 0, cSize);
        uint32_t color = want[i] | 0xFF000000u;
        memcpy(e + cSlot, &carrier[i], 8);
        memcpy(e + cColor, &color, 4);
    }
    struct { uintptr_t context; int index; uintptr_t ret; } pc = {car, 0, 0};
    api->process_event(gameplayCDO, fGetPC, &pc);
    if (!pc.ret) return;
    unsigned char q[0x40] = {0};
    memcpy(q + pSendVehicle, &car, 8);
    rd(car + oCustom, q + pSendCustom, customSize);  // BodyMaterialIndex stays as it is
    struct { void* data; int num, max; } colors = {list, have + 2, have + 2};
    memcpy(q + pSendCustom + cColors, &colors, sizeof colors);
    api->process_event(pc.ret, fSendCustom, q);
    static int said;
    if (said++ < 30) MT_LOG("sent the exhaust of %s #%lld: %06x %06x (%d other entries)", objName(classOf(car)).c_str(), idOf(car), want[0], want[1], have);
}

// ---- the player's own setups, in the ini: "words|class", and Past: the setups before the last changes, newest first ----
struct Mine { bool have = false; exh::Setup s = exh::STOCK; std::string cls, past; };
static std::map<int64_t, Mine> mine;
static std::wstring section(int64_t id) { return L"Vehicle" + std::to_wstring(id); }
static std::string mark(const exh::Setup& s) { uint32_t w[2]; exh::pack(s, w); char b[16]; sprintf_s(b, "%06x%06x,", w[0], w[1]); return b; }  // 13 characters
static std::string pastWith(const std::string& past, const std::string& before, const std::string& now) {
    std::string out; int n = 0;
    auto add = [&](const std::string& m) { if (m != now && n < 12 && out.find(m) == std::string::npos) { out += m; n++; } };
    add(before);
    for (size_t i = 0; i + 13 <= past.size(); i += 13) add(past.substr(i, 13));
    return out;
}
static std::string narrow(const std::wstring& w) { std::string s; for (wchar_t c : w) s += (char)c; return s; }
static std::wstring wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }
static std::string clsName(uintptr_t car) { return objName(classOf(car)); }
static Mine& mineOf(uintptr_t car) {
    int64_t id = idOf(car);
    auto k = mine.find(id);
    if (k == mine.end()) {
        Mine m; std::string v = narrow(iniGet(INI, section(id).c_str(), L"Exhaust"));
        uint32_t w[2];
        if (sscanf_s(v.c_str(), "%6x%6x", &w[0], &w[1]) == 2 && exh::unpack(w, m.s)) m.have = true; else m.s = exh::STOCK;
        m.cls = narrow(iniGet(INI, section(id).c_str(), L"Car")); m.past = narrow(iniGet(INI, section(id).c_str(), L"Past"));
        k = mine.emplace(id, m).first;
    }
    if (k->second.have && k->second.cls != clsName(car)) k->second = Mine{};  // ids repeat between worlds: another car's
    return k->second;
}
static void keep(uintptr_t car, const exh::Setup& s, const std::string& past) {
    Mine& m = mine[idOf(car)];
    m.have = true; m.s = s; m.cls = clsName(car); m.past = past;
    std::string v = mark(s); v.pop_back();
    std::wstring sec = section(idOf(car));
    iniSet(INI, sec.c_str(), L"Exhaust", wide(v).c_str(), true);
    iniSet(INI, sec.c_str(), L"Car", wide(m.cls).c_str(), true);
    iniSet(INI, sec.c_str(), L"Past", wide(past).c_str(), true);
}
// The car the player drives or has on the screen. It carries nothing, or a setup from before the last change: the file's goes back
// on. Anything else it carries is believed.
static void check(uintptr_t car) {
    if (idOf(car) <= 0 || !canTune(car)) return;
    Mine& m = mineOf(car);
    exh::Setup c;
    bool has = readCar(car, c);
    if (!m.have || (has && exh::same(c, m.s))) return;
    if (!has || m.past.find(mark(c)) != std::string::npos) { sendCar(car, m.s); return; }
    keep(car, c, m.past);
}

// ---- the sound ----
enum { RING, DELAY, ECHO, EQ, SHAPER };  // the order of the chain
struct Rig { bool cue; Ref car, comp, chain; uintptr_t fx[5]; exh::Setup s; exh::Engine e; double level, valve; float ring; int send; std::vector<Ref> on; };
static std::map<uintptr_t, Rig> rigs;  // by sound component, or the cue's player

static uintptr_t spawn(uintptr_t cls, uintptr_t outer) {
    struct { uintptr_t cls, outer, ret; } p = {cls, outer, 0};
    api->process_event(gameplayCDO, fSpawn, &p);
    return p.ret;
}
// The chain's list has to be memory the engine can free: a string it made itself, 5 entries of 16 bytes fit.
static bool fillChain(uintptr_t chain, const uintptr_t fx[5]) {
    FStr a = str(L"0123456789012345678901234567890123456789"), b = a;
    unsigned char p[0x40] = {0};
    memcpy(p + off(fConcat, "A"), &a, sizeof a); memcpy(p + off(fConcat, "B"), &b, sizeof b);
    api->process_event(stringCDO, fConcat, p);
    struct { uintptr_t data; int num, max; } got;
    memcpy(&got, p + off(fConcat, "ReturnValue"), sizeof got);
    if (!got.data || got.num != 81) return false;
    struct { uintptr_t preset; uint64_t bypass; } e[5];
    for (int i = 0; i < 5; i++) e[i] = {fx[i], 0};
    got.num = got.max = 5;
    return wr(got.data, e, sizeof e) && wr(chain + oEntries, &got, sizeof got);
}
static void set(const Rig& r, int fx, const void* settings, size_t n) {
    alignas(16) unsigned char p[0x40] = {0};
    memcpy(p, settings, n);
    api->process_event(r.fx[fx], fxSet[fx], p);
}
static void setRing(Rig& r, float depth, float hz) {
    struct { uint8_t type; float hz, depth, dry, wet; uint32_t pad; uint64_t bus; } q = {0, hz, depth, 1, depth > 0 ? 1.f : 0.f, 0, 0};
    set(r, RING, &q, sizeof q);
    r.ring = hz;
}
static float ringHz(uintptr_t car) {
    uintptr_t e = get<uintptr_t>(car + oEngine);
    return (std::max)(10.f, e ? get<float>(e + oHot + oRpm) / 120 : 0.f);
}
static void apply(Rig& r) {
    exh::Sound o = exh::sound(r.s, r.e, r.level, r.valve);
    setRing(r, o.ringDepth, ringHz(r.car.ptr));
    struct { float speed, seconds, dry, wet, feedback; uint32_t byDistance; } d = {343, o.delayMs / 1000, o.dry, o.wet, 0, 0};
    set(r, DELAY, &d, sizeof d);
    struct { uint8_t mode; float ms, feedback, ratio, wet, dry; uint8_t filter, type; float hz, q; } e = {0, o.echoMs, o.echo, 0, o.echo, 1, 1, 0, o.echoCut, 0.707f};
    static_assert(sizeof e == 36, "SourceEffectStereoDelaySettings");
    set(r, ECHO, &e, sizeof e);
    struct { float hz, octaves, db; uint32_t on; } b[exh::NBAND];
    for (int i = 0; i < exh::NBAND; i++) b[i] = {o.band[i].hz, o.band[i].octaves, o.band[i].db, 1};
    struct { void* data; int num, max; } q = {b, exh::NBAND, exh::NBAND};
    set(r, EQ, &q, sizeof q);
    float w[2] = {1, o.shaperDb};
    set(r, SHAPER, w, sizeof w);
}
// The valve: shut at low revs, open above. 1 when there is none.
static double valveAt(uintptr_t car, int kind) {
    if (!kind) return 1;
    uintptr_t e = get<uintptr_t>(car + oEngine), d = e ? get<uintptr_t>(e + oData) : 0;
    float max = d ? get<float>(d + oProp + oMax) : 0;
    double x = max > 0 ? exh::clip((get<float>(e + oHot + oRpm) / max - (kind == 1 ? 0.35 : 0.6)) / 0.1, 0, 1) : 1;
    return x * x * (3 - 2 * x);
}
static void dropRigs() { for (auto it = rigs.begin(); it != rigs.end();) it = alive(it->second.comp) && alive(it->second.car) && alive(it->second.chain) ? std::next(it) : rigs.erase(it); }
// Every 100 ms for a car with a setup: the effects are on every exhaust sound, and follow the revs and the setup.
static void sound(uintptr_t car, const exh::Setup& s) {
    uintptr_t comp = soundOf(car);
    bool cue = !comp || get<int>(comp + oExhaust + 8) <= 0;
    if (cue) { uintptr_t e = get<uintptr_t>(car + oEngine); comp = e ? get<uintptr_t>(e + oCue) : 0; }
    if (!comp || dyingObj(comp)) return;
    auto it = rigs.find(comp);
    if (it != rigs.end() && !(alive(it->second.comp) && alive(it->second.chain))) { rigs.erase(it); it = rigs.end(); }
    const exh::Engine& e = engineOf(car);
    if (it == rigs.end()) {
        if (exh::same(s, exh::STOCK) && e.cat) return;  // stock from the start: the game's own sound, untouched
        Rig r{}; r.cue = cue; r.car = refOf(car); r.comp = refOf(comp); r.s = s; r.e = e; r.valve = valveAt(car, s.v[exh::VALVE]);
        uintptr_t chain = spawn(cChain, comp);
        for (int i = 0; i < 5; i++) if (!chain || !(r.fx[i] = spawn(cFx[i], comp))) { MT_LOG("the sound effects could not be made"); return; }
        if (!fillChain(chain, r.fx)) { MT_LOG("the effect chain could not be filled"); return; }
        r.chain = refOf(chain);
        uintptr_t d = get<uintptr_t>(comp + (cue ? oCueSound : oSoundData));  // how loud the game plays it; then the loudest it was seen at
        r.level = exh::clip(!d ? 1 : cue ? get<float>(d + oCueVol) : get<float>(d + oMaster) * get<float>(d + oExhVol), .1, 4);
        r.send = 5;
        it = rigs.emplace(comp, r).first;
        MT_LOG("%s #%lld: exhaust sound on %d %s, stock pipe %.0f mm, level %.2f, %d cyl %.1f l%s%s%s, gas x%.2f", clsName(car).c_str(), idOf(car), cue ? 1 : get<int>(comp + oExhaust + 8), cue ? "engine cue" : "layers", exh::stockBore(e.torque), r.level, e.cyl, e.litres, e.turbo ? " turbo" : "", e.blower ? " blower" : "", e.cat ? "" : " no cat", e.gas);
    }
    Rig& r = it->second;
    r.car = refOf(car);
    if (!exh::same(r.s, s) || !sameEngine(r.e, e)) { r.s = s; r.e = e; r.send = (std::max)(r.send, 1); }
    double valve = r.valve + exh::clip(valveAt(car, s.v[exh::VALVE]) - r.valve, -0.3, 0.3);  // it swings, a third of a second from shut to open
    if (std::fabs(valve - r.valve) > 0.02) { r.valve = valve; r.send = (std::max)(r.send, 1); }
    uintptr_t list = cue ? 0 : get<uintptr_t>(comp + oExhaust);
    int n = cue ? 1 : get<int>(comp + oExhaust + 8);
    double loud = 0, cueVol = 1;
    if (cue) { uintptr_t d = get<uintptr_t>(comp + oCueSound); if (d) cueVol = get<float>(d + oCueVol); }
    for (int i = 0; (cue || list) && i < n && i < 32; i++) {
        uintptr_t a = cue ? comp : get<uintptr_t>(list + 8ull * i);
        if (!a) continue;
        loud = (std::max)(loud, get<float>(a + oVolume) * cueVol);
        if (get<uintptr_t>(a + oChain) == r.chain.ptr) continue;
        // read when a sound starts, so one that plays is started again
        wr(a + oChain, &r.chain.ptr, 8);
        unsigned char p[8] = {0};
        api->process_event(a, fPlaying, p);
        r.send = 5;  // the first instance made from a preset resets it to its defaults: set again for a few ticks
        if (!p[0]) continue;
        float from = 0;  // Play stops it itself, and keeps a sound that destroys itself when stopped
        api->process_event(a, fPlay, &from);
    }
    if (loud > r.level * 1.05 && loud < 40) { r.level = loud; r.send = (std::max)(r.send, 1); }
    if (r.send > 0) { r.send--; apply(r); }
    else if (r.s.v[exh::UNEVEN]) {
        float hz = ringHz(car);
        if (std::fabs(hz - r.ring) > 0.2f) setRing(r, exh::sound(r.s, r.e, r.level, r.valve).ringDepth, hz);
    }
}

// ---- the Exhaust tab of ECU Tuning's panel (pn): presets and the part picker on top, the drawing, the part's settings ----
static qx::Choice pnPreset[2], pnPick;
static qx::Card pnOwn;        // this file's rows on the second card; the tune's own (cat, twin tips) stay in pn.card, ecuTick reads those
static int pnPart;
static uintptr_t pnDrawing, pnImg[exh::NBAR], pnCurve[exh::NCURVE], pnNote[exh::NTABS];
static std::wstring pnSaid[exh::NTABS];
static int64_t pnId;
static exh::Setup pnS;
static exh::Engine pnE;
static exh::Bar pnBar[exh::NBAR], pnCurveBar[exh::NCURVE];  // as last drawn: only what moved is sent
static bool pnFresh, pnRedraw;
static DWORD pnDirty, pnDrawn;
static const wchar_t* const TITLES[exh::NTABS] = {L"Headers", L"Resonator", L"Pipe", L"Drone pipe", L"Muffler", L"Tips"};
static const wchar_t* const TABS[exh::NTABS] = {L"Headers", L"Resonator", L"Pipe", L"Drone", L"Muffler", L"Tips"};

static void bar(uintptr_t image, const exh::Bar& b, exh::Bar& was) {
    if (!pnFresh && b.on == was.on && (!b.on || (b.x0 == was.x0 && b.y0 == was.y0 && b.x1 == was.x1 && b.y1 == was.y1 && b.w == was.w && b.ink == was.ink))) return;
    was = b;
    uintptr_t slot = image ? get<uintptr_t>(image + qx::oSlot) : 0;
    if (!slot) return;
    qx::show(image, b.on);
    if (!b.on) return;
    qx::XY at{(b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2}, size{b.w, exh::longOf(b)};
    float ink[4]; memcpy(ink, b.ink, sizeof ink);
    api->process_event(slot, qx::fnPlace, &at); api->process_event(slot, qx::fnBox, &size);
    qx::turn(image, exh::tiltOf(b)); api->process_event(image, qx::fnImage, ink);
}
static void draw() {
    exh::Bar b[exh::NBAR], c[exh::NCURVE];
    exh::draw(pnS, pnPart, b);
    pnRedraw = false; pnDrawn = GetTickCount();
    exh::Sound o = exh::sound(pnS, pnE, 1);
    exh::curves(o, c);
    for (int i = 0; i < exh::NBAR; i++) bar(pnImg[i], b[i], pnBar[i]);
    for (int i = 0; i < exh::NCURVE; i++) bar(pnCurve[i], c[i], pnCurveBar[i]);
    pnFresh = false;
    wchar_t t[128];
    for (int i = 0; i < exh::NTABS; i++) { exh::noteText(pnS, pnE, i, t); if (pnSaid[i] != t) { pnSaid[i] = t; qx::text(pnNote[i], t); } }
    exh::statusText(o, t);
    static std::wstring said; static uintptr_t on;
    if (said != t || on != pnDrawing) { said = t; on = pnDrawing; qx::text(qx::part(pnDrawing, "Status"), t); }
    int p = -1;
    for (int i = 0; i < exh::NPRESETS; i++) if (exh::same(pnS, exh::PRESETS[i].s)) p = i;
    pnPreset[0].set(p < exh::NSTREET ? p : -1); pnPreset[1].set(p >= exh::NSTREET ? p - exh::NSTREET : -1);
}
static void say(qx::Row& r) {
    wchar_t t[32];
    switch (r.id) {
        case exh::UNEVEN: swprintf_s(t, L"%d %%", pnS.v[r.id] * 5); break;
        case exh::BORE: swprintf_s(t, L"%.0f mm", exh::boreOf(pnS, exh::stockBore(pnE.torque))); break;
        case exh::LENGTH: swprintf_s(t, L"%.1f m", exh::lengthOf(pnS)); break;
        case exh::DRONE: if (pnS.v[r.id]) swprintf_s(t, L"%d rpm", exh::droneRpm(pnS, pnE)); else swprintf_s(t, L"Off"); break;
        case exh::SIZE: swprintf_s(t, L"x%.2f", exh::sizeOf(pnS)); break;
        case exh::PACKING: swprintf_s(t, L"%d %%", pnS.v[r.id] * 5); break;
        default: swprintf_s(t, L"%.0f mm", exh::tipOf(pnS, exh::stockBore(pnE.torque)));
    }
    r.say(t);
}
static void showPart(int t) {
    using namespace exh;
    qx::Card& c = pnOwn;
    api->process_event(c.rows, qx::fnClear, nullptr);
    c.row.clear(); c.choice.clear(); pn.card[1].row.clear(); pn.card[1].choice.clear();
    pnPart = t; pnPick.set(t);
    qx::text(c.axis, TITLES[t]);  // a plain card has no axis: its title is kept there
    qx::text(qx::part(pnDrawing, "Hint"), HINTS[t]);
    auto row = [&](int id, const wchar_t* label) { if (pn.addRow(c, id, label, TOP[id], pnS.v[id])) say(c.row.back()); };
    auto pick = [&](int id, const wchar_t* label, const std::vector<const wchar_t*>& names) { c.choice.push_back(pn.makeChoice(c.rows, id, label, names)); c.choice.back().set(pnS.v[id]); };
    if (t == T_HEADERS) row(UNEVEN, L"Unequal length");
    if (t == T_RESO) pick(RESO, L"Resonator", {L"None", L"Short", L"Long"});
    if (t == T_PIPE) { pick(PIPES, L"Pipes", {L"Single", L"Twin"}); if (pnS.v[PIPES]) pick(CROSS, L"Crossover", {L"None", L"H-pipe", L"X-pipe"}); row(BORE, L"Diameter"); row(LENGTH, L"Length"); }
    if (t == T_DRONE) row(DRONE, L"Drone pipe");
    if (t == T_MUFFLER) {
        pick(MUFFLER, L"Type", {L"None", L"Glasspack", L"Chambered"});
        if (pnS.v[MUFFLER] != M_NONE) row(exh::SIZE, L"Size");
        if (pnS.v[MUFFLER] == M_GLASS) row(PACKING, L"Packing");
        pick(VALVE, L"Valve opens at", {L"No valve", L"Low revs", L"High revs"});
    }
    if (t == T_TIPS) row(TIP, L"Diameter");
    ecuExhaustRows(t);
    draw();
}
static void savePanel() {
    if (!pnDirty) return;
    pnDirty = 0;
    if (!pnCar || idOf(pnCar) != pnId) return;
    exh::Setup was;
    std::string past = mineOf(pnCar).past;
    if (readCar(pnCar, was)) past = pastWith(past, mark(was), mark(pnS));
    keep(pnCar, pnS, past);
    sendCar(pnCar, pnS);
}
// The tab goes (another tab, the panel closed): what was changed is kept. there = false: the game's screen went, and its car.
static void leave(bool there) {
    if (!pnCar) return;
    if (there) savePanel(); else pnDirty = 0;
    if (there && pn.w) api->process_event(qx::part(pn.w, "Top"), qx::fnClear, nullptr);
    pnDrawing = 0; pnCar = 0; pnId = 0;
}
static bool enter(uintptr_t car) {  // false, with nothing made: no drawing in the pak, or nothing to tune
    static uintptr_t cDrawing;
    uintptr_t top = qx::part(pn.w, "Top");
    if (!exhaustOn || !top || !canTune(car)) return false;
    if (!cDrawing) { cDrawing = loadAsset(L"/Game/QXPanel/W_QX_Exhaust.W_QX_Exhaust_C"); if (!cDrawing || !kept(cDrawing)) { cDrawing = 0; MT_LOG("no W_QX_Exhaust: an older qxZap_ECUTuning_P.pak?"); return false; } }
    pnDrawing = qx::make(pn.ctx, cDrawing);
    if (!pnDrawing) return false;
    pnE = engineOf(car); pnFresh = true;
    wchar_t about[96]; exh::engineText(pnE, about);
    qx::Card* a = pn.addBox((std::wstring(about) + L"  |  hold H to rev").c_str(), 828);
    if (a) qx::add(a->rows, pnDrawing);
    // the second card's title changes with the part
    uintptr_t c = a ? qx::make(pn.ctx, qx::cCard) : 0;
    pnOwn = qx::Card(); pnOwn.rows = qx::part(c, "Rows"); pnOwn.axis = qx::part(c, "Title");
    if (!pnOwn.rows) { pn.clear(); pnDrawing = 0; return false; }
    uintptr_t slot = qx::add(pn.cards, c), size = qx::part(c, "Size");
    float pad[4] = {12, 0, 0, 0}, width = 440;
    if (slot) api->process_event(slot, qx::fnPad, pad);
    if (size) api->process_event(size, qx::fnWidth, &width);
    qx::Card k; k.rows = pnOwn.rows; pn.card.push_back(k);
    std::vector<const wchar_t*> names[2]; for (int i = 0; i < exh::NPRESETS; i++) names[i >= exh::NSTREET].push_back(exh::PRESETS[i].name);
    pnPreset[0] = pn.makeChoice(top, 0, L"Presets", names[0]); pnPreset[1] = pn.makeChoice(top, 0, L"", names[1]);
    pnPick = pn.makeChoice(top, 0, L"Exhaust tuning:", std::vector<const wchar_t*>(TABS, TABS + exh::NTABS), nullptr, 28);
    for (int i = 0; i < exh::NBAR; i++) pnImg[i] = qx::part(pnDrawing, exh::BARS[i]);
    for (int i = 0; i < exh::NCURVE; i++) pnCurve[i] = qx::part(pnDrawing, ("C" + std::to_string(i)).c_str());
    for (int i = 0; i < exh::NTABS; i++) { pnNote[i] = qx::part(pnDrawing, exh::NOTES[i].name); pnSaid[i].clear(); }
    pnCar = car; pnId = idOf(car); pnDirty = 0;
    if (!readCar(car, pnS)) pnS = mineOf(car).s;
    showPart(exh::T_HEADERS);
    MT_LOG("exhaust: open on %s #%lld", clsName(car).c_str(), pnId);
    return true;
}
// Reset all, on whatever tab. On the tab it waits longer than the tune's own save: each sends the car's whole list, and on a
// server the second of two at once would undo the first.
static void reset(uintptr_t car) {
    if (pnCar) { pnS = exh::STOCK; pnDirty = (GetTickCount() + 1500) | 1; showPart(pnPart); return; }
    exh::Setup was;
    if (!exhaustOn || idOf(car) <= 0 || !readCar(car, was)) return;
    keep(car, exh::STOCK, pastWith(mineOf(car).past, mark(was), mark(exh::STOCK)));  // check() puts it on the car
}
static bool tickTab(DWORD now) {  // true: the rows were made again
    bool again = false, changed = false;
    if (exh::Engine e = engineOf(pnCar); !sameEngine(e, pnE)) { pnE = e; pnRedraw = true; }  // the cat is a switch on this same tab
    for (int k = 0; k < 2; k++) if (int h = pnPreset[k].hit(); h >= 0 && h + k * exh::NSTREET < exh::NPRESETS) { pnS = exh::PRESETS[h + k * exh::NSTREET].s; again = changed = true; }
    if (int h = pnPick.hit(); h >= 0 && h != pnPart) { showPart(h); return true; }
    for (auto& r : pnOwn.row) {
        r.buttons(now, exh::STOCK.v[r.id]);
        int v = r.pos();
        if (v == pnS.v[r.id]) continue;
        pnS.v[r.id] = v; say(r); changed = true;
    }
    for (auto& c : pnOwn.choice) if (int h = c.hit(); h >= 0 && h <= exh::TOP[c.id] && h != pnS.v[c.id]) { pnS.v[c.id] = h; again = changed = true; }
    if (changed) pnDirty = now | 1;
    pnRedraw = pnRedraw || changed;
    if (again) showPart(pnPart); else if (pnRedraw && now - pnDrawn >= 50) draw();
    if (pnDirty && (int)(now - pnDirty) > 800) savePanel();  // signed: | 1 can put it a tick ahead
    return again;
}

static uint64_t nameOf(const wchar_t* text) {
    unsigned char n[0x40] = {0};
    FStr t = str(text);
    memcpy(n + off(fToName, "InString"), &t, sizeof t);
    api->process_event(stringCDO, fToName, n);
    uint64_t out = 0;
    memcpy(&out, n + off(fToName, "ReturnValue"), 8);
    return out;
}
struct Tuned { Ref car; exh::Setup s; };
static std::vector<Tuned> tuned;   // the cars that carry a setup, looked for every 2 s
static std::vector<Ref> looked;    // the round going on: 60 cars a time, not 600 in one frame
static std::vector<Tuned> found;
static void look(uintptr_t ctx) {
    // the engine's own list of the world's vehicles; the array is handed back each time, so the engine reuses its memory
    static struct { uintptr_t data; int num, max; } arr = {0, 0, 0};
    struct { uintptr_t ctx, cls; uintptr_t data; int num, max; } p = {ctx, cVeh, arr.data, arr.num, arr.max};
    api->process_event(gameplayCDO, fActors, &p);
    arr = {p.data, p.num, p.max};
    looked.clear(); found.clear();
    for (int i = 0; p.data && i < p.num; i++) if (uintptr_t car = get<uintptr_t>(p.data + 8ull * i)) looked.push_back(refOf(car));
}
static void lookOn() {
    static size_t was, all;
    if (looked.empty()) return;
    if (found.empty()) all = (std::max)(all, looked.size());
    for (int i = 0; i < 60 && !looked.empty(); i++) {
        Ref r = looked.back(); looked.pop_back();
        exh::Setup s = exh::STOCK;
        if (alive(r) && (readCar(r.ptr, s) || (idOf(r.ptr) > 0 && noCat(r.ptr))) && canTune(r.ptr)) found.push_back({r, s});
    }
    if (!looked.empty()) return;
    tuned.swap(found); found.clear();
    if (tuned.size() != was) { was = tuned.size(); MT_LOG("%zu of %zu vehicles have a tuned exhaust or no cat", was, all); }
    all = 0;
}
static void tick(void*) {
    InterlockedExchange(&queued, 0);
    std::lock_guard<std::mutex> g(lock);
    if (!carrier[0]) { carrier[0] = nameOf(L"QXX0"); carrier[1] = nameOf(L"QXX1"); }
    DWORD now = GetTickCount();
    static DWORD soundAt, lookAt, checkAt;
    if ((int)(now - soundAt) < 0) return;
    soundAt = now + 100;
    if (!alive(player)) { tuned.clear(); looked.clear(); rigs.clear(); return; }
    lookOn();
    if ((int)(now - lookAt) >= 0 && looked.empty()) { lookAt = now + 2000; dropRigs(); look(player.ptr); }
    if (!pnCar && (int)(now - checkAt) >= 0) {
        checkAt = now + 1000;
        uintptr_t car = revCar && !dyingObj(revCar) ? revCar : 0;  // the car on the garage screen
        if (!car) {
            struct { uintptr_t context; int index; uintptr_t ret; } who = {player.ptr, 0, 0};
            api->process_event(gameplayCDO, fGetPawn, &who);
            if (who.ret && api->is_a(classOf(who.ret), cVeh)) car = who.ret;
        }
        if (car) check(car);
    }
    for (auto& t : tuned) if (alive(t.car) && t.car.ptr != pnCar) { exh::Setup s; if (readCar(t.car.ptr, s)) t.s = s; sound(t.car.ptr, t.s); }
    if (pnCar) sound(pnCar, pnS);  // heard while it is changed
}
static bool selfCheck() {
    uint32_t w[2]; exh::Setup s, t;
    for (auto& p : exh::PRESETS) { exh::pack(p.s, w); if (w[0] >> 24 || w[1] >> 24 || !exh::unpack(w, s) || !exh::same(s, p.s)) return false; }
    for (int i = 0; i < exh::NP; i++) t.v[i] = exh::TOP[i];
    exh::pack(t, w); if (w[0] >> 24 || w[1] >> 24 || !exh::unpack(w, s) || !exh::same(s, t)) return false;
    std::string a = mark(exh::STOCK), b = mark(exh::PRESETS[1].s), p = pastWith("", a, b), q = pastWith(p, b, a);
    return a.size() == 13 && p == a && q == b;  // back to stock: stock is no longer "past"
}
static DWORD WINAPI run(LPVOID) {
    if (!api->wait_engine(INFINITE)) return 0;
    if (GetModuleHandleW(L"mt_plugin_ExhaustTuning.dll")) { MT_LOG("the exhaust is part of ECU Tuning now: delete mt_plugin_ExhaustTuning.dll. Until then that one plays it, this one stays off"); return 0; }
    if (!selfCheck()) { MT_LOG("FAILED: self-check"); return 0; }
    bool ok = true;
    auto cls = [&](const char* n, const char* pkg) { uintptr_t c = api->find_object("Class", n, pkg); if (!c) { MT_LOG("missing: %s", n); ok = false; } return c; };
    auto fn = [&](const char* n, const char* c) { uintptr_t f = api->find_object("Function", n, c); if (!f) { MT_LOG("missing: %s.%s", c, n); ok = false; } return f; };
    auto cdo = [&](const char* n, const char* pkg) { uintptr_t o = api->find_object(n, (std::string("Default__") + n).c_str(), pkg); if (!o) { MT_LOG("missing: %s", n); ok = false; } return o; };
    auto at = [&](uintptr_t c, const char* n) { int o = c ? off(c, n) : -1; if (o < 0) { MT_LOG("missing: field %s", n); ok = false; } return o; };
    auto st = [&](const char* n) { uintptr_t c = api->find_object("ScriptStruct", n, "/Script/MotorTown"); if (!c) { MT_LOG("missing: %s", n); ok = false; } return c; };
    const char *GAME = "/Script/MotorTown", *ENG = "/Script/Engine", *SYN = "/Script/Synthesis";
    cVeh = cls("MTVehicle", GAME); cPC = cls("PlayerController", ENG); cChain = cls("SoundEffectSourcePresetChain", ENG);
    const char* FX[5] = {"SourceEffectRingModulationPreset", "SourceEffectSimpleDelayPreset", "SourceEffectStereoDelayPreset", "SourceEffectEQPreset", "SourceEffectWaveShaperPreset"};
    for (int i = 0; i < 5; i++) { cFx[i] = cls(FX[i], SYN); fxSet[i] = fn("SetSettings", FX[i]); }
    gameplayCDO = cdo("GameplayStatics", ENG); stringCDO = cdo("KismetStringLibrary", ENG); systemCDO = cdo("KismetSystemLibrary", ENG);
    fActors = fn("GetAllActorsOfClass", "GameplayStatics"); fSpawn = fn("SpawnObject", "GameplayStatics"); fGetPawn = fn("GetPlayerPawn", "GameplayStatics"); fGetPC = fn("GetPlayerController", "GameplayStatics");
    fSendCustom = fn("ServerSetVehicleCustomization", "MotorTownPlayerController");
    fToName = fn("Conv_StringToName", "KismetStringLibrary"); fConcat = fn("Concat_StrStr", "KismetStringLibrary");
    fPlay = fn("Play", "AudioComponent"); fPlaying = fn("IsPlaying", "AudioComponent");
    fPath = fn("MakeSoftObjectPath", "KismetSystemLibrary"); fRef = fn("Conv_SoftObjPathToSoftObjRef", "KismetSystemLibrary"); fLoad = fn("LoadAsset_Blocking", "KismetSystemLibrary");
    uintptr_t cEngine = cls("MTEngineComponent", GAME), cData = cls("MHEngineDataAsset", GAME), cSound = cls("MTEngineSoundComponent", GAME), cSoundData = cls("MTEngineSoundDataAsset", GAME),
              cAudio = cls("AudioComponent", ENG), sProp = st("MTEngineProperty"), sHot = st("MTEngineHotState"), sCustom = st("MTVehicleCustomization"), sColor = st("MTVehicleCustomizationColor");
    oEngine = at(cVeh, "EngineComponent"); oId = at(cVeh, "Net_VehicleId"); oCustom = at(cVeh, "Customization");
    oSoundComp = at(cEngine, "EngineSoundComponent"); oData = at(cEngine, "EngineData"); oHot = at(cEngine, "NetLC_EngineHotState"); oRpm = at(sHot, "CurrentRPM");
    oProp = at(cData, "EngineProperty"); oTorque = at(sProp, "MaxTorque"); oFuel = at(sProp, "FuelType"); oMax = at(sProp, "MaxRPM");
    // extras: without them every engine is an unblown V8
    uintptr_t sPart = api->find_object("ScriptStruct", "MTVehiclePart", GAME), sTurbo = api->find_object("ScriptStruct", "MTVehiclePartTurbocharger", GAME);
    if (cVeh && sPart) { oParts = off(cVeh, "Net_Parts"); oPartKey = off(sPart, "Key"); oPartSlot = off(sPart, "Slot"); if (oParts >= 0 && oPartKey >= 0 && oPartSlot >= 0) partSize = get<int>(sPart + L().struct_child_props + 8); }
    if (cEngine && sTurbo) { int a = off(cEngine, "Turbocharger"), b = off(sTurbo, "bIsValid"); if (a >= 0 && b >= 0) oTurbo = a + b; }
    oExhaust = at(cSound, "ExhaustAudioComponents"); oSoundData = at(cSound, "EngineSoundData"); oMaster = at(cSoundData, "MasterVolume"); oExhVol = at(cSoundData, "ExhaustVolumeMultiplier");
    oCue = at(cEngine, "AudioComponent"); oCueSound = at(cAudio, "Sound"); oCueVol = at(cls("SoundCue", ENG), "VolumeMultiplier");
    oVolume = at(cAudio, "VolumeMultiplier"); oChain = at(cAudio, "SourceEffectChain"); oEntries = at(cChain, "Chain");
    cColors = at(sCustom, "BodyColors"); cSlot = at(sColor, "MaterialSlotName"); cColor = at(sColor, "Color");
    pSendVehicle = at(fSendCustom, "Vehicle"); pSendCustom = at(fSendCustom, "Customization");
    if (ok) { cSize = get<int>(sColor + L().struct_child_props + 8); customSize = get<int>(sCustom + L().struct_child_props + 8); }
    if (!ok || cSize <= 0 || customSize <= 0) { MT_LOG("FAILED: the game has changed -- the exhaust stays off"); return 0; }
    exhaustOn = true;
    MT_LOG("exhaust ready");
    DWORD findAt = 0;
    for (;;) {
        if (api->stopping()) return 0;   // the game is closing: this thread ends with it
        DWORD now = GetTickCount();
        bool here; { std::lock_guard<std::mutex> g(lock); here = alive(player); }
        if (!here && api->game_thread_ready() && now - findAt >= 3000) {   // the only walk over all objects: when the world changed
            findAt = now;
            for (int i = 0, n = api->num_objects(); i < n; i++) {
                uintptr_t o = api->object(i);
                if (!o || !api->is_a(classOf(o), cPC) || isCDO(o)) continue;
                std::lock_guard<std::mutex> g(lock);
                player = {i, o};
                if (alive(player)) break;
            }
        }
        if (api->game_thread_ready() && !InterlockedCompareExchange(&queued, 1, 0) && !api->run_on_game_thread(tick, nullptr)) InterlockedExchange(&queued, 0);
        Sleep(pn.w ? 10 : 33);
    }
}
static void init() {
    wchar_t exe[MAX_PATH] = {}; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (wcsstr(exe, L"MotorTownServer") || iniDisabled(INI)) return;   // a server has nothing to play
    CloseHandle(CreateThread(nullptr, 0, run, nullptr, 0, nullptr));
}
