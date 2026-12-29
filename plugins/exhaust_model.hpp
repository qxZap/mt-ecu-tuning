// Exhaust Tuning, the sound model and the panel's drawing. An exhaust described by its parts -> settings of Unreal's own source
// effects. MoreTuning/ExhaustTuning/model.py is the same maths for the previews (its demo compares the two) and explains it.
// The recordings already hold a stock exhaust, so everything is the difference to stock, and stock changes nothing.
#pragma once
#include <cmath>
#include <complex>
#include <cstdint>
#include <cwchar>
namespace exh {
enum { UNEVEN, BORE, LENGTH, PIPES, DRONE, MUFFLER, SIZE, PACKING, TIP, RESO, CROSS, VALVE, NP };
enum { M_NONE, M_GLASS, M_CHAMBER };
enum { X_NONE, X_H, X_X };  // CROSS, twin pipes only
struct Setup { int v[NP]; };
// The settings as steps; the car carries them as two numbers of 24 bits, so a range never changes once released.
inline const int TOP[NP] = {20, 70, 64, 1, 70, 2, 34, 20, 70, 2, 2, 2};
inline const Setup STOCK = {{0, 20, 30, 0, 0, M_CHAMBER, 14, 10, 20, 0, 0, 0}};
// The engine in front of it, read off the car. gas: how much more goes through than stock (a blower, a turbo's stage, boost).
struct Engine { double torque = 200, gas = 1, litres = 4; int cyl = 8; char layout = 'V'; bool diesel = false, turbo = false, blower = false, cat = true; };
inline bool same(const Setup& a, const Setup& b) { for (int i = 0; i < NP; i++) if (a.v[i] != b.v[i]) return false; return true; }
inline void pack(const Setup& s, uint32_t w[2]) {
    const int* v = s.v;
    // the 2: where the first test build kept a cat (it is ECU Tuning's)
    w[0] = v[UNEVEN] + 21u * (2 + 3u * (v[BORE] + 71u * (v[LENGTH] + 65u * (v[PIPES] + 2u * (v[RESO] + 3u * (v[CROSS] + 3u * v[VALVE]))))));
    w[1] = v[DRONE] + 71u * (v[MUFFLER] + 3u * (v[SIZE] + 35u * (v[PACKING] + 21u * v[TIP])));
}
inline bool unpack(const uint32_t w[2], Setup& s) {
    uint32_t a = w[0], b = w[1]; int* v = s.v;
    v[UNEVEN] = a % 21; a /= 63; v[BORE] = a % 71; a /= 71; v[LENGTH] = a % 65; a /= 65; v[PIPES] = a % 2; a /= 2; v[RESO] = a % 3; a /= 3; v[CROSS] = a % 3; v[VALVE] = a / 3;
    v[DRONE] = b % 71; b /= 71; v[MUFFLER] = b % 3; b /= 3; v[SIZE] = b % 35; b /= 35; v[PACKING] = b % 21; v[TIP] = b / 21;
    for (int i = 0; i < NP; i++) if (v[i] < 0 || v[i] > TOP[i]) return false;
    return true;
}
// The stock pipe goes with the engine: the same gas speed needs more area for more torque. 200 Nm: 57 mm.
inline double stockBore(double torqueNm) { double k = std::cbrt((torqueNm > 0 ? torqueNm : 200) / 200); return 57 * (k < 0.55 ? 0.55 : k > 2.6 ? 2.6 : k); }
inline double boreOf(const Setup& s, double b0) { return b0 * (0.6 + 0.02 * s.v[BORE]); }
inline double tipOf(const Setup& s, double b0) { return b0 * 60 / 57 * (0.6 + 0.02 * s.v[TIP]); }
inline double lengthOf(const Setup& s) { return 0.6 + 0.1 * s.v[LENGTH]; }
inline double droneOf(const Setup& s) { return s.v[DRONE] ? 58 + 2 * s.v[DRONE] : 0; }
inline double sizeOf(const Setup& s) { return 0.3 + 0.05 * s.v[SIZE]; }

const double PI = 3.14159265358979, SR = 48000;
struct Band { float hz, octaves, db; };
const int NBAND = 8;
struct Sound {  // what the effects are given, in the order of the chain
    float ringDepth;                       // RingModulation: dry 1, wet 1, sine at rpm / 120 (10 Hz at least, the engine's own limit)
    float delayMs, dry, wet;               // SimpleDelay
    float echoMs, echo, echoCut;           // StereoDelay: feedback = wet = echo, a low-pass (Q 0.707) in its loop
    Band band[NBAND];                         // EQ
    float shaperDb;                        // WaveShaper, amount 1: atan(x) / atan(1); how hard it bites is in dry and wet
    double gainDb, rings, k, g, back;           // for the panel: loudness, where the pipe rings, and the curve
};
struct Raw { double delay, ring, loss, cut, drive, c, open; };
inline double clip(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
// valve: 1 open (or none fitted), 0 shut: the gas takes the long way through the silencer
inline Raw raw(const Setup& s, const Engine& e, bool hasCat, double gas, double valve) {
    double b0 = stockBore(e.torque);
    double bore = boreOf(s, b0), cat = hasCat, len = lengthOf(s), size = sizeOf(s), packing = s.v[PACKING] / 20.0, r = bore / 2000;
    int m = s.v[MUFFLER], pipes = s.v[PIPES] + 1;
    double c = 20.05 * std::sqrt((e.diesel ? 280 : 400) - (e.turbo ? 40 : 0) + 273.15), wall = std::exp(-0.0042 * len / r);
    double open = m == M_NONE ? 1 : std::pow(m == M_GLASS ? 0.7 : 0.3, size);
    double loss = (m == M_NONE ? 0 : m == M_GLASS ? 5 : 11) * size + 3 * cat - 3 * std::log2(bore * bore * pipes / (b0 * b0));
    double cut = m == M_NONE ? 20000 : m == M_GLASS ? 20000 - 15500 * std::fmin(1, packing * size) : 7000 / std::sqrt(size);
    if (cat > 0) cut = std::fmin(cut, 9000 / cat);
    if (s.v[RESO]) cut = std::fmin(cut, s.v[RESO] == 1 ? 9000 : 6000);
    // the turbine sits in the way of the pulses: a turbo engine rings, snaps and burbles less
    double drive = (m == M_NONE ? 1 : m == M_GLASS ? 0.35 : 0) * std::sqrt(b0 / bore * gas) * std::fmin(1, len / 2.5) * (e.turbo ? 0.7 : 1) * (1 - 0.25 * s.v[RESO]);
    loss += 1.5 * s.v[RESO] - 3 * std::log2(gas) + 9 * (1 - valve);
    cut = std::exp(std::log(std::fmin(cut, 3000)) * (1 - valve) + std::log(cut) * valve);
    return {2 * (len + 0.6 * r) / c, 0.75 * wall * open * (1 - 0.2 * cat) * (e.turbo ? 0.75 : 1) * (0.4 + 0.6 * valve), loss, cut, drive * valve, c, open};
}
// How hard the exhaust pushes back, 0..1, the stock one 0.5: the muffler, and the pipe's width against the gas.
inline double backPressure(const Setup& s, const Engine& e) {
    double w = 0.6 + 0.02 * s.v[BORE], muffler = (s.v[MUFFLER] == M_NONE ? 0 : s.v[MUFFLER] == M_GLASS ? 5 : 11) * sizeOf(s) / 11;
    return clip(0.5 * muffler + 0.35 * (e.gas / (w * w * (s.v[PIPES] + 1)) - 1) + 0.03 * s.v[RESO] + 0.02 * (lengthOf(s) - 3.6), 0, 1);
}
// blower, stage: off the fitted parts' names; boost: ECU Tuning's slider, 0.5 = stock
inline double gasOf(bool turbo, int stage, int blower, double boost) { return (1 + 0.12 * stage + 0.15 * (blower > 0 ? blower : 0)) * (turbo ? 0.75 + 0.5 * clip(boost, 0, 1) : 1); }
// What reaches the flames (ECU Tuning): each against the stock exhaust, 1 = the same.
struct Flames { double back, length, bore, tip, open; };
inline Flames flames(const Setup& s, const Engine& e) {
    Raw a = raw(s, e, e.cat, e.gas, 1), q = raw(STOCK, e, e.cat, 1, 1);
    return {backPressure(s, e), lengthOf(s) / lengthOf(STOCK), 0.6 + 0.02 * s.v[BORE], (0.6 + 0.02 * s.v[TIP]), clip(std::sqrt(a.open / q.open), 0.4, 1.6)};
}
inline double peakGain(const Band& b, double f) {  // |H| of the engine's ParametricEQ, bandwidth in octaves
    if (b.db == 0) return 1;
    double A = std::pow(10, b.db / 40.0), w = 2 * PI * clip(b.hz, 20, SR * .45) / SR, al = std::sin(w) * std::sinh(std::log(2.0) / 2 * b.octaves * w / std::sin(w));
    std::complex<double> z = std::polar(1.0, -2 * PI * f / SR), z2 = z * z;
    return std::abs((1 + al * A - 2 * std::cos(w) * z + (1 - al * A) * z2) / (1 + al / A - 2 * std::cos(w) * z + (1 - al / A) * z2));
}
// The mean third-octave spectrum of 133 of our exhaust recordings (26 Dec 2026), from 20 Hz: how much louder an EQ makes an exhaust.
inline const double SPECTRUM[30] = {.0004, .0013, .0059, .0153, .0159, .0398, .0596, .0555, .0823, .0856, .0999, .1343, .1092, .0920, .0724, .0329, .0283, .0222, .0117, .0075, .0060, .0048, .0041, .0022, .0019, .0017, .0027, .0023, .0013, .0006};
// level: the volume the game plays the exhaust at with the throttle open. The shaper sits after it.
inline Sound sound(const Setup& s, const Engine& e, double level, double valve = 1) {
    double b0 = stockBore(e.torque); Raw a = raw(s, e, e.cat, e.gas, valve), q = raw(STOCK, e, true, 1, 1);
    Sound o{}; Band* b = o.band; int m = s.v[MUFFLER];
    for (int i = 0; i < NBAND; i++) b[i] = {1000, 1, 0};
    double bore = boreOf(s, b0), t0 = b0 * 60 / 57, tip = tipOf(s, b0), size = sizeOf(s);
    o.gainDb = clip(0.55 * (q.loss - a.loss), -8, 6);
    double g = o.g = std::fmax(0, a.ring - q.ring), big = std::log2(bore * std::sqrt(s.v[PIPES] + 1.0) / b0), cut = std::log2(a.cut / q.cut);
    b[0] = {90, 1.6f, (float)(7 * big)}; b[1] = {(float)(1100 * b0 / bore), 1.2f, (float)(-5 * big)};
    if (m == M_CHAMBER) b[2] = {(float)(a.c / 4 / (0.45 * size)), 1.5f, (float)(8 * (1 - size))};
    else b[2] = {(float)(a.c / 4 / 0.45), 1.5f, m == M_NONE ? 4.f : 2.f};
    if (s.v[DRONE]) b[3] = {(float)droneOf(s), 0.5f, -14};
    b[4] = {(float)(2600 * t0 / tip), 1, (float)(3 * std::log2(tip / t0))};
    b[5] = {6500, 2, (float)clip(6 * cut, -12, 5)};
    int cross = s.v[PIPES] ? s.v[CROSS] : X_NONE;
    if (s.v[RESO]) b[6] = {s.v[RESO] == 1 ? 1900.f : 950.f, 1.7f, s.v[RESO] == 1 ? -5.f : -8.f};  // the shorter, the higher the rasp it takes
    if (cross == X_H) b[7] = {130, 1.3f, 3}; else if (cross == X_X) b[7] = {1500, 1.5f, 4};       // H: a fuller bottom. X: the banks mix, a higher, cleaner scream
    double loud = 0, sum = 0;
    for (int i = 0; i < 30; i++) {
        double f = 20 * std::pow(2, i / 3.0), h = 1;
        for (int j = 0; j < NBAND; j++) h *= peakGain(b[j], f);
        loud += SPECTRUM[i] * h * h; sum += SPECTRUM[i];
    }
    o.k = std::sqrt(1 - g * g) * std::pow(loud / sum, -0.3);  // as loud as before, the rest is the muffler's; 0.6 of what the EQ added goes
    double bite = 0.05 + 3.65 * std::fmax(0, a.drive), pre = bite / (0.58 * level), sigma = pre * 0.2 * level, sum2 = 0, n = 0;
    for (double z = 0; z < 5; z += 0.02) { double w = std::exp(-z * z / 2), y = std::atan(sigma * z); sum2 += w * y * y; n += w; }
    o.dry = (float)(pre * o.k); o.wet = (float)(-0.45 * g * pre * o.k);
    o.shaperDb = (float)(20 * std::log10(sigma / std::sqrt(sum2 / n) / pre * std::atan(1.0)) + o.gainDb);
    o.ringDepth = (float)(0.55 * s.v[UNEVEN] / 20 * (e.turbo ? 0.6 : 1) * (e.cyl <= 2 ? 0.3 : 1) * (cross == X_X ? 0.5 : cross == X_H ? 0.8 : 1));
    o.delayMs = (float)(a.delay * 1000); o.echoMs = 2 * o.delayMs; o.echo = (float)(g * g); o.echoCut = (float)clip(a.c / (2 * PI * tip / 2000), 20, 20000);
    o.rings = 1 / (2 * a.delay); o.back = backPressure(s, e);
    return o;
}
inline double curve(const Sound& o, double f) {  // dB over stock at f, the shaper aside
    double w = 2 * PI * f / SR, wc = 2 * PI * o.echoCut / SR, al = std::sin(wc) / 1.414, k = std::cos(wc);
    auto z = [&](double n) { return std::polar(1.0, -w * n); };
    std::complex<double> lp = ((1 - k) / 2 + (1 - k) * z(1) + (1 - k) / 2 * z(2)) / (1 + al - 2 * k * z(1) + (1 - al) * z(2));
    double n = o.delayMs / 1000 * SR, h = o.k * std::abs((1.0 - 0.45 * o.g * z(n)) / (1.0 - (double)o.echo * lp * z(2 * n)));
    for (auto& b : o.band) h *= peakGain(b, f);
    return 20 * std::log10(h) + o.gainDb;
}

// ---- the panel's drawing: every image as a bar from one end to the other, w wide (W_QX_Exhaust, white images named by these) ----
struct Bar { double x0, y0, x1, y1, w; const float* ink; bool on; };
enum { D_PIPE, D_PIPE2, D_HEAD, D_ENGINE = D_HEAD + 10, D_CAT, D_DRONE, D_DRONE2, D_MUFFLER, D_INNER, D_WALL1, D_WALL2, D_TIP, D_TIP2, NBAR, NCURVE = 63 };
inline const char* const BARS[NBAR] = {"Pipe0", "Pipe1", "Head0", "Head1", "Head2", "Head3", "Head4", "Head5", "Head6", "Head7", "Head8", "Head9", "Engine", "Cat", "Drone0", "Drone1", "Muffler", "Inner", "Wall0", "Wall1", "Tip0", "Tip1"};
enum { T_HEADERS, T_RESO, T_PIPE, T_DRONE, T_MUFFLER, T_TIPS, NTABS };  // also the names under the drawing
struct Note { const char* name; double x, y; };
inline const Note NOTES[NTABS] = {{"NHeaders", 150, 210}, {"NCat", 271, 160}, {"NPipe", 372, 210}, {"NDrone", 392, 40}, {"NMuffler", 550, 210}, {"NTips", 732, 210}};
inline const float I_LIT[4] = {1.0f, 0.38f, 0.04f, 1}, I_PIPE[4] = {0.32f, 0.35f, 0.40f, 1}, I_BOX[4] = {0.17f, 0.18f, 0.21f, 1}, I_GONE[4] = {0.10f, 0.11f, 0.13f, 0.55f}, I_DARK[4] = {0.01f, 0.011f, 0.014f, 0.75f};
const double WIDE = 800, HIGH = 230, CURVE_HIGH = 150, HZ_LO = 30, HZ_HI = 8000;
inline void draw(const Setup& s, int tab, Bar out[NBAR]) {
    const double Y = 112; const int m = s.v[MUFFLER]; const bool two = s.v[PIPES] != 0;
    auto ink = [&](int t, const float* c) { return t == tab ? I_LIT : c; };
    double w = clip(17 * (0.6 + 0.02 * s.v[BORE]), 8, 34), apart = two ? w / 2 + 3 : 0, end = 705, x0 = 205 + (30 - s.v[LENGTH]) * 0.8;  // a longer pipe starts nearer the engine
    for (int i = 0; i < 2; i++) out[D_PIPE + i] = {x0, Y + (i ? apart : -apart), end, Y + (i ? apart : -apart), w, ink(T_PIPE, I_PIPE), !i || two};
    for (int i = 0; i < 5; i++) {  // of unequal length: every other one bends late
        double y = 60 + 26 * i, bend = 142 + (i % 2 ? 1 : -1) * s.v[UNEVEN] * 1.6;
        out[D_HEAD + 2 * i] = {90, y, bend, y, 7, ink(T_HEADERS, I_PIPE), true};
        out[D_HEAD + 2 * i + 1] = {bend, y, x0 + 4, Y, 7, ink(T_HEADERS, I_PIPE), true};
    }
    out[D_ENGINE] = {26, Y, 98, Y, 140, I_BOX, true};
    double rl = s.v[RESO] == 2 ? 36 : 22;  // the resonator, where the pak's drawing has "Cat"
    out[D_CAT] = {271 - rl, Y, 271 + rl, Y, s.v[RESO] ? 42.0 : 6.0, s.v[RESO] ? ink(T_RESO, I_BOX) : tab == T_RESO ? I_LIT : I_GONE, s.v[RESO] || tab == T_RESO};
    double side = 34 + 0.6 * (70 - s.v[DRONE]);  // lower notes need a longer side pipe
    out[D_DRONE] = {392, Y, 392, 62, 9, s.v[DRONE] || tab == T_DRONE ? ink(T_DRONE, I_PIPE) : I_GONE, s.v[DRONE] != 0 || tab == T_DRONE};
    out[D_DRONE2] = {388, 62, 392 + (s.v[DRONE] ? side : 20), 62, 9, out[D_DRONE].ink, out[D_DRONE].on};
    double size = std::sqrt(sizeOf(s)), hw = 95 * clip(size, 0.6, 1.2), hh = 80 * clip(size, 0.7, 1.35);
    out[D_MUFFLER] = {550 - hw, Y, 550 + hw, Y, m == M_NONE ? 5.0 : hh, ink(T_MUFFLER, m == M_NONE ? I_GONE : I_BOX), m != M_NONE || tab == T_MUFFLER};
    out[D_INNER] = {550 - hw, Y, 550 + hw, Y, clip(w, 8, hh * 0.5), I_DARK, m == M_GLASS};
    for (int i = 0; i < 2; i++) { double x = 550 + (i ? 1 : -1) * hw / 3, d = (i ? 1 : -1) * hh * 0.12; out[D_WALL1 + i] = {x, Y - hh * 0.38 + d, x, Y + hh * 0.38 + d, 6, I_DARK, m == M_CHAMBER}; }
    double t = clip(26 * (0.6 + 0.02 * s.v[TIP]), 14, 56), ta = two ? t / 2 + 3 : 0;
    for (int i = 0; i < 2; i++) out[D_TIP + i] = {700, Y + (i ? ta : -ta), 762, Y + (i ? ta : -ta), t, ink(T_TIPS, I_PIPE), !i || two};
}
inline double curveX(int i) { return WIDE * i / NCURVE; }
inline double curveHz(double x) { return HZ_LO * std::pow(HZ_HI / HZ_LO, x / WIDE); }
inline double curveY(double db) { return clip(CURVE_HIGH * 0.55 - db * 4.6, 4, CURVE_HIGH - 4); }
inline void curves(const Sound& o, Bar out[NCURVE]) {
    double y[NCURVE + 1];
    for (int i = 0; i <= NCURVE; i++) { double d = 0; for (int j = -3; j <= 3; j++) d += curve(o, curveHz(curveX(i) + j * WIDE / NCURVE / 7)) / 7; y[i] = curveY(d); }
    for (int i = 0; i < NCURVE; i++) out[i] = {curveX(i), y[i], curveX(i + 1), y[i + 1], 3, I_LIT, true};
}
inline double tiltOf(const Bar& s) { return std::atan2(-(s.x1 - s.x0), s.y1 - s.y0) * 180 / PI; }  // of an upright bar, clockwise
inline double longOf(const Bar& s) { double l = std::hypot(s.x1 - s.x0, s.y1 - s.y0); return l < 1 ? 1 : l; }
// Where a drone pipe's note is heard: the revs at which the engine fires at it.
inline int droneRpm(const Setup& s, const Engine& e) { return (int)(droneOf(s) * 120 / (e.cyl > 0 ? e.cyl : 4) / 10 + 0.5) * 10; }
inline void noteText(const Setup& s, const Engine& e, int t, wchar_t out[48]) {
    double b0 = stockBore(e.torque);
    static const wchar_t* const RES[] = {L"", L"Short resonator", L"Long resonator"}; static const wchar_t* const CROSSES[] = {L"", L", H-pipe", L", X-pipe"}; static const wchar_t* const VALVES[] = {L"", L", valve", L", late valve"}; static const wchar_t* const MUF[] = {L"No muffler", L"Glasspack", L"Chambered"};
    if (t == T_HEADERS) swprintf(out, 48, s.v[UNEVEN] ? L"Headers %d %% unequal" : L"Headers", s.v[UNEVEN] * 5);
    if (t == T_RESO) swprintf(out, 48, L"%ls", RES[s.v[RESO]]);
    if (t == T_PIPE) swprintf(out, 48, L"%ls%.0f mm, %.1f m%ls", s.v[PIPES] ? L"2 x " : L"", boreOf(s, b0), lengthOf(s), s.v[PIPES] ? CROSSES[s.v[CROSS]] : L"");
    if (t == T_DRONE) swprintf(out, 48, s.v[DRONE] ? L"Drone pipe, %d rpm" : L"", droneRpm(s, e));
    if (t == T_MUFFLER) swprintf(out, 48, L"%ls%ls", MUF[s.v[MUFFLER]], VALVES[s.v[VALVE]]);
    if (t == T_TIPS) swprintf(out, 48, L"%ls%.0f mm", s.v[PIPES] ? L"2 x " : L"", tipOf(s, b0));
}
inline const wchar_t* const HINTS[NTABS] = {
    L"Pipes of unequal length make an uneven burble, like a boxer engine.", L"A small box that takes the rasp out. The long one makes it smoother and deeper.",
    L"Wide is deeper and louder, narrow is thinner. A longer pipe is lower, and cools the flames.", L"A closed side pipe that cancels the boom you hear at steady revs. Set it to the revs where it booms.",
    L"No muffler is loud and raw, a glasspack growls, a chambered one is quiet. A valve stays quiet until you rev.", L"Wide tips sound brighter and spread the flames, narrow tips are softer and shoot them further."};
inline void statusText(const Sound& o, wchar_t out[128]) {
    wchar_t loud[40];
    if (std::fabs(o.gainDb) < 0.5) swprintf(loud, 40, L"As loud as stock");
    else swprintf(loud, 40, L"%.0f dB %ls than stock", std::fabs(o.gainDb), o.gainDb > 0 ? L"louder" : L"quieter");
    swprintf(out, 128, L"%ls   |   the pipe rings at %.0f Hz   |   back pressure %.0f %%", loud, o.rings, o.back * 100);
}
inline void engineText(const Engine& e, wchar_t out[96]) {  // "V8, 10.4 l, turbo, supercharger"
    static const struct { char c; const wchar_t* n; } LAY[] = {{'I', L"Inline "}, {'V', L"V"}, {'B', L"Boxer "}, {'W', L"W"}, {'R', L"Rotary, rotors: "}};
    const wchar_t* l = L"Cylinders: "; for (auto& x : LAY) if (x.c == e.layout) l = x.n;
    swprintf(out, 96, L"%ls%d, %.1f l%ls%ls%ls%ls", l, e.cyl, e.litres, e.diesel ? L", diesel" : L"", e.turbo ? L", turbo" : L"", e.blower ? L", supercharger" : L"", e.cat ? L"" : L", no cat");
}
// uneven, bore, length, pipes, drone, muffler, size, packing, tip, resonator, crossover, valve
inline const struct { const wchar_t* name; Setup s; } PRESETS[] = {
    {L"Stock", STOCK}, {L"Touring", {{0, 20, 30, 0, 21, M_CHAMBER, 28, 10, 20, 2, 0, 0}}}, {L"Sport", {{0, 25, 30, 1, 0, M_CHAMBER, 8, 10, 27, 1, X_H, 1}}},
    {L"Glasspack", {{0, 37, 30, 0, 0, M_GLASS, 6, 10, 44, 0, 0, 0}}}, {L"Muscle", {{2, 27, 28, 1, 0, M_GLASS, 9, 14, 30, 0, X_H, 0}}}, {L"Burble", {{12, 25, 30, 0, 0, M_CHAMBER, 3, 10, 26, 0, 0, 0}}},
    {L"Lean", {{0, 4, 30, 0, 0, M_GLASS, 2, 4, 55, 0, 0, 0}}}, {L"Sleeper", {{0, 30, 32, 0, 0, M_CHAMBER, 20, 10, 20, 2, 0, 2}}},
    {L"Straight pipe", {{0, 25, 28, 0, 0, M_NONE, 14, 10, 33, 0, 0, 0}}}, {L"Side pipes", {{0, 25, 3, 1, 0, M_NONE, 14, 10, 23, 0, 0, 0}}}, {L"Track", {{0, 28, 24, 1, 0, M_GLASS, 3, 6, 38, 1, X_X, 0}}},
    {L"Race", {{0, 32, 18, 1, 0, M_NONE, 14, 10, 40, 0, X_X, 0}}}, {L"Rally", {{8, 30, 22, 0, 0, M_GLASS, 2, 5, 48, 0, 0, 0}}}, {L"Drag", {{4, 48, 6, 1, 0, M_NONE, 14, 10, 62, 0, 0, 0}}}};
const int NPRESETS = sizeof PRESETS / sizeof *PRESETS, NSTREET = 8;  // the first 8 are the panel's first row of buttons
}  // namespace exh
