// FROST CHIP's FACTORY ONE-SHOTS: the sampler's two slots play these. Every one is ONE note of one of his own Frost
// instruments (its engine included by path, SUITE.md rule 1) or of his own recorded Hagstrom guitar (through Frost
// Acoustic's engine). No third-party sample is in any of them: Frost Piano's rows that play the FreePats Kawai upright
// (Ghost Town, Living Room Upright, Boomer) are left out on purpose. Nothing is played aloud.
//
//   make_oneshots                 render every one-shot into au/oneshots/, write src/oneshots.h, then run the check
//   make_oneshots --library       ... and copy them into his FL sample library (sample-library skill):
//                                 ~/Music/FL Samples/4 Bass, Synth & Drones/Frost Chip One-Shots/<n Family>/NN Name (C4).wav
//   make_oneshots --check [DIR]   read every WAV back (au/oneshots/, or DIR) and check it (below); exit 1 on any failure
//   make_oneshots --control DIR   plant bad copies in DIR (a scratch folder) and prove the check goes red on each,
//                                 and stays green on an untouched copy
//
// Build (from FrostChip/):  clang++ -std=c++17 -O2 -arch arm64 tools/make_oneshots.cpp -framework Accelerate -o build/make_oneshots
//
// Each file: 48000 Hz, mono, 16-bit, one note held then let go, at most 4.0 s, the tail cut where it falls 60 dB under
// the peak with a 10 ms fade (a sound still ringing at 4.0 s is faded over its last 0.5 s), DC removed, peak -1 dBFS,
// the front trimmed to 1 ms before the note with a 1 ms fade-in (no click).
//
// THE CHECK (--check): every file 48 kHz, mono, 0.2..4.0 s, peak within 0.5 dB of -1 dBFS, no NaN, |first sample| < 0.01,
// the last 5 ms under -50 dBFS, no DC (mean under -60 dBFS), and, for a pitched one, the pitch read by YIN over 200 ms
// from the attack within 50 cents of the root it was given; src/oneshots.h must be exactly what this table writes.
// It prints each one's loudness (the loudest 400 ms, RMS dBFS) and how far it sits from the middle one.
//
// ORDER IS FOREVER: a saved project keeps the index into kChipOneShots. Only ever ADD rows to the END of kSpecs. The tool
// refuses to write a header whose list does not start with the one already in src/oneshots.h.
#include "../src/chip.hpp"
#include "../../FrostPiano/src/piano.hpp"
#include "../../FrostStrings/src/strings.hpp"
#include "../../FrostStrings/au/fs_params.h"
#include "../../FrostSynthBass/src/synth.hpp"
#include "../../FrostBass/src/bass.hpp"
#include "../../FrostAcousticBass/src/abass.hpp"
#include "../../FrostWaterHarp/src/frost_waterharp.hpp"
#include "../../FrostAcoustic/src/acoustic.hpp"
#include "../../FrostSuite/kit/wav.hpp"   // frost::wav: the suite's one WAV reader and writer (SUITE.md rule 6)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static const double kRate = 48000;
static const double kMaxSec = 4.0;
enum Family { kKeys = 0, kPlucks, kBass, kPads, kChip, kNumFamilies };
static const char *kFamilies[kNumFamilies] = {"KEYS", "PLUCKS", "BASS", "PADS", "CHIP"};
static const char *kFamilySlug[kNumFamilies] = {"keys", "plucks", "bass", "pads", "chip"};
static const char *kFamilyFolder[kNumFamilies] = {"1 Keys", "2 Plucks", "3 Bass", "4 Pads", "5 Chip"};

// where a one-shot comes from
enum Source { sPiano, sStrings, sSynthBass, sFunkBass, sAcousticBass, sWaterHarp, sGuitar, sChip };
// named by the engine file each is played through (the plugins' own names live in their Info.plists: never retyped here)
static const char *kSourceName[] = {"FrostPiano/src/piano.hpp", "FrostStrings/src/strings.hpp", "FrostSynthBass/src/synth.hpp",
                                    "FrostBass/src/bass.hpp", "FrostAcousticBass/src/abass.hpp", "FrostWaterHarp/src/frost_waterharp.hpp",
                                    "FrostAcoustic/src/acoustic.hpp playing his Hagstrom recordings (FL Samples/My Acoustic Guitar)", "FrostChip/src/chip.hpp"};

// One row. `row`: the engine's own row id / preset / starting point by name. `key`: the key pressed. `root`: the MIDI
// note it SOUNDS at (the sampler plays it as recorded on this key). `vel`: velocity 1..127. `hold`: seconds the key is down.
// `pitched`: false for an arp (several notes), which the pitch check skips. `below`: semitones the waveform's period sits
// UNDER the root by the instrument's own design (12: a 16' drawbar, a synth bass's oscillator an octave under): the note is
// still played and named as the key, the pitch check reads the period an octave down.
struct Spec { const char *name; Family family; Source src; const char *row; int key, root, vel; double hold; bool pitched; int below = 0; };

// ORDER IS FOREVER: append only.
static const Spec kSpecs[] = {
    // ---- KEYS: Frost Piano's modelled piano, its organs and its Clavinet; Frost Chip's GENESIS FM e-piano and bell
    {"SALOON PIANO",  kKeys,   sPiano,        "ghost-town",           60, 60, 100, 1.6, true},
    {"SALOON HIGH",   kKeys,   sPiano,        "ghost-town",           72, 72, 100, 1.6, true},
    {"SALOON LOW",    kKeys,   sPiano,        "ghost-town",           48, 48, 100, 1.6, true},
    {"ONIONS ORGAN",  kKeys,   sPiano,        "green-onions-organ",   60, 60, 100, 1.6, true, 12},
    {"LESLIE ORGAN",  kKeys,   sPiano,        "soul-organ",           60, 60, 100, 1.6, true, 12},
    {"CLAVINET",      kKeys,   sPiano,        "maybe-your-baby-clav", 60, 60, 100, 0.8, true},
    {"FM E PIANO",    kKeys,   sChip,         "E PIANO",              64, 64, 100, 1.4, true},
    {"FM BELL",       kKeys,   sChip,         "FM BELL",              76, 76, 100, 1.0, true},
    // ---- PLUCKS: his own Hagstrom guitar (recorded notes, a harmonic) and Frost Water Harp's rods, tapped
    {"GUITAR LOW",    kPlucks, sGuitar,       "note",                 52, 52,  80, 1.8, true},
    {"GUITAR",        kPlucks, sGuitar,       "note",                 64, 64,  80, 1.8, true},
    {"GUITAR HIGH",   kPlucks, sGuitar,       "note",                 67, 67,  80, 1.8, true},
    {"HARMONIC",      kPlucks, sGuitar,       "harmonic B5",         101, 83,  80, 2.5, true},
    {"GUITAR SOFT",   kPlucks, sGuitar,       "note, soft",           55, 55,  40, 1.8, true},
    {"ICE ROD",       kPlucks, sWaterHarp,    "STILL ICE",            67, 67,  90, 0.15, true},
    {"GLASS ROD",     kPlucks, sWaterHarp,    "GLASS NIGHT",          60, 60,  90, 0.15, true},
    // ---- BASS: Frost Synth Bass's rows, Frost Funk Bass's, Frost Acoustic Bass's, at C2 / C3
    {"HOLY GHOST",    kBass,   sSynthBass,    "holyghost",            36, 36, 100, 1.2, true, 12},
    {"MOOG SLIDE",    kBass,   sSynthBass,    "maybeyourbaby",        36, 36, 100, 1.2, true, 12},
    {"PANIC BUZZ",    kBass,   sSynthBass,    "panic",                48, 48, 100, 1.2, true, 12},
    {"HOLY GHOST HI", kBass,   sSynthBass,    "holyghost",            48, 48, 100, 1.2, true, 12},
    {"FUNK QUACK",    kBass,   sFunkBass,     "changes",              36, 36, 100, 1.2, true},
    {"FUNK RECORD",   kBass,   sFunkBass,     "record",               36, 36, 100, 1.2, true},
    {"FUNK SOFT",     kBass,   sFunkBass,     "soft",                 48, 48, 100, 1.2, true},
    {"UPRIGHT",       kBass,   sAcousticBass, "femmes",               36, 36, 100, 1.2, true},
    {"UPRIGHT THUMB", kBass,   sAcousticBass, "thumb",                36, 36, 100, 1.2, true},
    {"UPRIGHT PICK",  kBass,   sAcousticBass, "pick",                 48, 48, 100, 1.2, true},
    // ---- PADS: Frost Strings' starting points held 3 s, Frost Water Harp bowed
    {"STRINGS",       kPads,   sStrings,      "As the record",        60, 60, 100, 3.0, true},
    {"LOW STRINGS",   kPads,   sStrings,      "String machine",       48, 48, 100, 3.0, true},
    {"SLOW STRINGS",  kPads,   sStrings,      "Slow and wide",        60, 60, 100, 3.0, true},
    {"STRING MACHINE",kPads,   sStrings,      "String machine",       60, 60, 100, 3.0, true},
    {"ONE VIOLIN",    kPads,   sStrings,      "One violin",           67, 67, 100, 3.0, true},
    {"WATERPHONE",    kPads,   sWaterHarp,    "THE WAIL",             60, 60,  90, 3.0, true},
    {"ICE BOWED",     kPads,   sWaterHarp,    "STILL ICE",            61, 61,  90, 3.0, true},
    // ---- CHIP: Frost Chip's own factory sounds that work as one note (GENESIS, GAME BOY, JUNGLE pages; SHIMMER/SPREAD)
    {"MUSIC BOX",     kChip,   sChip,         "MUSIC BOX",            84, 84, 100, 0.25, false},
    {"WAVE MUSIC BOX",kChip,   sChip,         "WAVE MUSIC BOX",       84, 84, 100, 0.3, false},
    {"STAR BELLS",    kChip,   sChip,         "STAR BELLS",           79, 79, 100, 0.5, true},
    {"CHIME LEAD",    kChip,   sChip,         "CHIME LEAD",           79, 79, 100, 0.6, true},
    {"KALIMBA",       kChip,   sChip,         "KALIMBA",              76, 76, 100, 0.4, true},
    {"STEEL DRUM",    kChip,   sChip,         "STEEL DRUM",           72, 72, 100, 0.4, true},
    {"WOOD MARIMBA",  kChip,   sChip,         "WOOD MARIMBA",         72, 72, 100, 0.3, true},
    {"FM HARP",       kChip,   sChip,         "FM HARP",              72, 72, 100, 0.5, true},
    {"CRYSTAL CAVE",  kChip,   sChip,         "CRYSTAL CAVE",         67, 67, 100, 1.6, true},
    {"GLOW PAD",      kChip,   sChip,         "GLOW PAD",             60, 60, 100, 2.0, true},
    {"ISLAND PAD",    kChip,   sChip,         "WARM ISLAND PAD",      60, 60, 100, 2.0, true},
    {"JUNGLE MIST",   kChip,   sChip,         "JUNGLE MIST",          60, 60, 100, 2.0, true},
    {"MOON CHOIR",    kChip,   sChip,         "MOONLIGHT CHOIR",      64, 64, 100, 2.0, true},
    {"HALF SINE LEAD",kChip,   sChip,         "HALF SINE LEAD",       76, 76, 100, 0.8, true},
    {"SQUARE LEAD",   kChip,   sChip,         "SQUARE LEAD",          72, 72, 100, 0.8, true},
    {"FM FLUTE",      kChip,   sChip,         "FM FLUTE",             79, 79, 100, 0.9, true},
};
static const int kNumSpecs = (int)(sizeof kSpecs / sizeof *kSpecs);
static double gLimitedDb[kNumSpecs] = {};   // dB each one's spike was limited by on this run (README.txt)

// ------------------------------------------------------------------------------------------------ names
static std::string noteName(int m) {
    static const char *n[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(n[((m % 12) + 12) % 12]) + std::to_string(m / 12 - 1);   // C4 = 60, as Frost Acoustic names them
}
static std::string slugOf(const char *s) {
    std::string o; for (const char *p = s; *p; p++) { char c = *p; if (c >= 'A' && c <= 'Z') o += (char)(c - 'A' + 'a'); else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o += c; else if (!o.empty() && o.back() != '-') o += '-'; }
    while (!o.empty() && o.back() == '-') o.pop_back(); return o;
}
static std::string titleOf(const char *s) {
    std::string o; bool start = true;
    for (const char *p = s; *p; p++) { char c = *p; if (c >= 'A' && c <= 'Z' && !start) c = (char)(c - 'A' + 'a'); o += c; start = c == ' '; }
    return o;
}
static std::string fileOf(int i) { char nn[8]; snprintf(nn, sizeof nn, "%02d", i + 1); return std::string(nn) + "-" + kFamilySlug[kSpecs[i].family] + "-" + slugOf(kSpecs[i].name) + ".wav"; }
static std::string libraryFileOf(int i) { char nn[8]; snprintf(nn, sizeof nn, "%02d", i + 1); return std::string(nn) + " " + titleOf(kSpecs[i].name) + " (" + noteName(kSpecs[i].root) + ").wav"; }
static std::string sourceOf(const Spec &s) {
    std::string o = std::string(kSourceName[s.src]) + ", ";
    switch (s.src) {
        case sPiano: o += "row " + std::string(s.row); break;
        case sStrings: o += "sound canned-heat, starting point \"" + std::string(s.row) + "\""; break;
        case sSynthBass: case sFunkBass: case sAcousticBass: o += "sound " + std::string(s.row); break;
        case sWaterHarp: o += "starting point " + std::string(s.row) + (s.hold < 0.5 ? ", bow tapped" : ", bowed"); break;
        case sGuitar: o += std::string(s.row); break;
        case sChip: o += "preset " + std::string(s.row); break;
    }
    char t[160]; snprintf(t, sizeof t, ", key %s (%d) vel %d held %.2f s", noteName(s.key).c_str(), s.key, s.vel, s.hold); o += t;
    if (s.root != s.key) o += ", sounds " + noteName(s.root);
    if (s.below) o += ", its wave repeats " + std::to_string(s.below) + " semitones under the key by design (16' drawbar / the octave-under oscillator): root = the key";
    return o;
}

// ------------------------------------------------------------------------------------------------ rendering
// Plays one note into a stereo buffer: `on` presses the key, `off` lets it go, `run` makes n samples.
struct Player { std::function<void()> on, off; std::function<void(float *, float *, int)> run; };

static void play(Player &p, double hold, double tail, std::vector<float> &mono) {
    const long holdN = std::lround(hold * kRate), total = std::lround((hold + tail) * kRate);
    std::vector<float> L(total), R(total);
    p.on();
    for (long pos = 0; pos < total;) {
        long until = std::min(total, pos + 256);
        if (pos < holdN && until > holdN) until = holdN;
        p.run(L.data() + pos, R.data() + pos, (int)(until - pos));
        pos = until;
        if (pos == holdN) p.off();
    }
    mono.resize(total);
    for (long i = 0; i < total; i++) mono[i] = 0.5f * (L[i] + R[i]);
}

static bool render(const Spec &s, std::vector<float> &mono, std::string &why) {
    const double tail = 6.0;
    switch (s.src) {
        case sPiano: {
            int idx = -1; for (int r = 0; r < piano::kNumPianos; r++) if (!strcmp(piano::kPianos[r].id, s.row)) idx = r;
            if (idx < 0) { why = "no Frost Piano row " + std::string(s.row); return false; }
            if (piano::kPianos[idx].recorded) { why = "row " + std::string(s.row) + " plays a third-party recording"; return false; }
            auto e = std::make_unique<piano::Engine>(); e->prepare(kRate, idx);
            Player p{[&] { e->noteOn(s.key, s.vel); }, [&] { e->noteOff(s.key); }, [&](float *l, float *r, int n) { e->process(l, r, n); }};
            play(p, s.hold, tail, mono); delete e->oldRoom(); return true;
        }
        case sStrings: {
            int st = -1; for (int k = 0; k < kFsNumStarts; k++) if (!strcmp(kFsStarts[k].name, s.row)) st = k;
            if (st < 0) { why = "no Frost Strings starting point " + std::string(s.row); return false; }
            auto e = std::make_unique<fstr::Engine>(); e->prepare(kRate, 0);
            fstr::Knobs k; for (int q = 0; q < kFsNumParams; q++) k.*(kFsParams[q].lands) = fsStartValue(kFsStarts[st], q);
            e->knobs = k;
            Player p{[&] { e->noteOn(s.key, s.vel); }, [&] { e->noteOff(s.key); }, [&](float *l, float *r, int n) { e->process(l, r, n); }};
            play(p, s.hold, tail, mono); return true;
        }
        case sSynthBass: {
            int idx = -1; for (int r = 0; r < fsyn::kNumSounds; r++) if (!strcmp(fsyn::kSounds[r].id, s.row)) idx = r;
            if (idx < 0) { why = "no Frost Synth Bass sound " + std::string(s.row); return false; }
            auto e = std::make_unique<fsyn::Engine>(); e->prepare(kRate, idx);
            Player p{[&] { e->noteOn(s.key, s.vel); }, [&] { e->noteOff(s.key); }, [&](float *l, float *r, int n) { e->process(l, r, n); }};
            play(p, s.hold, tail, mono); return true;
        }
        case sFunkBass: {
            int idx = -1; for (int r = 0; r < fbass::kNumSounds; r++) if (!strcmp(fbass::kSounds[r].id, s.row)) idx = r;
            if (idx < 0) { why = "no Frost Funk Bass sound " + std::string(s.row); return false; }
            auto e = std::make_unique<fbass::Engine>(); e->prepare(kRate, idx);
            Player p{[&] { e->noteOn(s.key, s.vel); }, [&] { e->noteOff(s.key); }, [&](float *l, float *r, int n) { e->process(l, r, n); }};
            play(p, s.hold, tail, mono); return true;
        }
        case sAcousticBass: {
            int idx = -1; for (int r = 0; r < abass::kNumSounds; r++) if (!strcmp(abass::kSounds[r].id, s.row)) idx = r;
            if (idx < 0) { why = "no Frost Acoustic Bass sound " + std::string(s.row); return false; }
            auto e = std::make_unique<abass::Engine>(); e->prepare(kRate, idx);
            Player p{[&] { e->noteOn(s.key, s.vel); }, [&] { e->noteOff(s.key); }, [&](float *l, float *r, int n) { e->process(l, r, n); }};
            play(p, s.hold, tail, mono); return true;
        }
        case sWaterHarp: {
            int pr = -1; for (int k = 0; k < fwh::kNumPresets; k++) if (!strcmp(fwh::presetName(k), s.row)) pr = k;
            if (pr < 0) { why = "no Frost Water Harp starting point " + std::string(s.row); return false; }
            auto e = std::make_unique<fwh::Instrument>(); e->prepare(kRate, 256);
            fwh::defaults(e->p); fwh::applyPreset(pr, e->p); e->knobs();
            Player p{[&] { e->noteOn(s.key, s.vel / 127.0f); }, [&] { e->noteOff(s.key); }, [&](float *l, float *r, int n) { e->process(l, r, n); }};
            play(p, s.hold, tail, mono); return true;
        }
        case sGuitar: {
            static std::shared_ptr<const acoustic::Library> lib;
            if (!lib) lib = acoustic::shared(acoustic::kBodies[0]);
            if (!lib || !lib->why.empty()) { why = "his guitar recordings did not load: " + (lib ? lib->why : std::string("no library")); return false; }
            auto e = std::make_unique<acoustic::Engine>(); e->prepare(kRate); e->setLibrary(lib.get());
            Player p{[&] { e->noteOn(s.key, s.vel); }, [&] { e->noteOff(s.key); }, [&](float *l, float *r, int n) { e->process(l, r, n); }};
            play(p, s.hold, tail, mono); return true;
        }
        case sChip: {
            const int n = chipPresetNamed(s.row);
            if (n < 0) { why = "no Frost Chip preset " + std::string(s.row); return false; }
            auto e = std::make_unique<chip::Engine>(); e->prepare(kRate); chipPresetValues(n, e->p.v); e->clear();
            Player p{[&] { e->noteOn(s.key, s.vel); }, [&] { e->noteOff(s.key); },
                     [&](float *l, float *r, int k) { for (int i = 0; i < k; i++) { l[i] = (float)e->process(); r[i] = (float)e->lastR; } }};
            play(p, s.hold, tail, mono); return true;
        }
    }
    return false;
}

// DC out, front trimmed, tail cut at -60 dB under the peak (or at 4.0 s), fades, peak to -1 dBFS. `capped`: still ringing at 4 s.
static double loudness(const std::vector<float> &x);
static size_t attackAt(const std::vector<float> &x, double rate);
static const double kQuietDb = -13.0, kMostLimitDb = 7.0;
static void finish(std::vector<float> &x, bool &capped, double &limited) {
    {   // one-pole high-pass at 5 Hz: no DC, nothing heard
        const double a = std::exp(-2 * M_PI * 5.0 / kRate); double px = 0, py = 0;
        for (float &v : x) { double y = a * (py + v - px); px = v; py = y; v = (float)y; }
    }
    float peak = 0; for (float v : x) peak = std::max(peak, std::fabs(v));
    if (peak <= 0) return;
    const float front = peak * (float)std::pow(10.0, -50 / 20.0), back = peak * (float)std::pow(10.0, -60 / 20.0);
    size_t first = 0; while (first < x.size() && std::fabs(x[first]) < front) first++;
    size_t last = x.size() - 1; while (last > first && std::fabs(x[last]) < back) last--;
    const size_t pre = (size_t)(0.001 * kRate), fade = (size_t)(0.010 * kRate), maxN = (size_t)(kMaxSec * kRate);
    size_t start = first > pre ? first - pre : 0, end = std::min(x.size(), last + fade);
    capped = end - start > maxN;
    if (capped) end = start + maxN;
    std::vector<float> y(x.begin() + (long)start, x.begin() + (long)end);
    const size_t in = std::min(pre, y.size()), out = std::min(y.size(), capped ? (size_t)(0.5 * kRate) : fade);
    for (size_t i = 0; i < in; i++) y[i] *= (float)(0.5 - 0.5 * std::cos(M_PI * i / (double)in));
    for (size_t i = 0; i < out; i++) y[y.size() - 1 - i] *= (float)(0.5 - 0.5 * std::cos(M_PI * i / (double)out));
    auto normalise = [](std::vector<float> &v) {
        float pk = 0; for (float q : v) pk = std::max(pk, std::fabs(q));
        const float g = (float)std::pow(10.0, -1 / 20.0) / pk; for (float &q : v) q *= g;
    };
    normalise(y);
    // LOUDNESS: a one-shot whose loudest 400 ms sits under kQuietDb at a -1 dBFS peak is all spike (a plucked string's
    // first milliseconds). That spike -- only the ATTACK, the first 80 ms after the note arrives -- is pulled down by a
    // look-ahead peak limiter (2 ms look-ahead, 60 ms let-go), at most kMostLimitDb in all, and it is normalised again:
    // the same peak, the body louder. A sustained sound whose peaks run all through it is NOT squashed: a pass that does
    // not buy at least half its dB back is undone and the sound is left as it is. Nothing louder is touched.
    limited = 0;
    const size_t attackEnd = std::min(y.size(), attackAt(y, kRate) + (size_t)(0.080 * kRate));
    for (int pass = 0; pass < 6; pass++) {
        const double before = loudness(y), need = kQuietDb - before;
        if (need <= 0.2 || limited >= kMostLimitDb - 0.05) break;
        const double cut = std::min(need + 0.3, kMostLimitDb - limited);
        const float ceiling = (float)(std::pow(10.0, -1 / 20.0) * std::pow(10.0, -cut / 20.0));
        const size_t n = y.size(), look = (size_t)(0.002 * kRate);
        std::vector<float> g(n, 1.0f), keep = y;
        for (size_t i = 0; i < attackEnd; i++) { const float a = std::fabs(y[i]); if (a > ceiling) g[i] = ceiling / a; }
        // backwards: the gain is down by the peak and ramps down to it over the look-ahead
        const float step = 1.0f / (float)look;
        for (size_t i = n - 1; i-- > 0;) g[i] = std::min(g[i], g[i + 1] + step);
        // forwards: it comes back up slowly
        const float rel = 1.0f - (float)std::exp(-1.0 / (0.060 * kRate));
        for (size_t i = 1; i < n; i++) g[i] = std::min(g[i], g[i - 1] + (1.0f - g[i - 1]) * rel);
        for (size_t i = 0; i < n; i++) y[i] *= g[i];
        normalise(y);
        if (loudness(y) - before < 0.5 * cut) { y.swap(keep); break; }   // its loud part is not the attack: leave it
        limited += cut;
    }
    x.swap(y);
}

// ------------------------------------------------------------------------------------------------ measuring
// the loudest 400 ms, RMS, dBFS
static double loudness(const std::vector<float> &x) {
    const size_t w = (size_t)(0.4 * kRate), hop = (size_t)(0.01 * kRate); double best = 0;
    if (x.size() <= w) { double s = 0; for (float v : x) s += (double)v * v; return 10 * std::log10(s / std::max<size_t>(1, x.size()) + 1e-20); }
    for (size_t a = 0; a + w <= x.size(); a += hop) { double s = 0; for (size_t i = a; i < a + w; i++) s += (double)x[i] * x[i]; best = std::max(best, s / w); }
    return 10 * std::log10(best + 1e-20);
}
// where the note has arrived: the first 10 ms stretch within 6 dB of the loudest
static size_t attackAt(const std::vector<float> &x, double rate) {
    const size_t w = (size_t)(0.01 * rate); std::vector<double> e;
    for (size_t a = 0; a + w <= x.size(); a += w / 2) { double s = 0; for (size_t i = a; i < a + w; i++) s += (double)x[i] * x[i]; e.push_back(s / w); }
    double m = 0; for (double v : e) m = std::max(m, v);
    for (size_t k = 0; k < e.size(); k++) if (e[k] >= m * 0.25) return k * (w / 2);
    return 0;
}
// YIN (de Cheveigne & Kawahara 2002) over `dur` seconds from `a`, 25..4000 Hz. 0 = no reading.
static double yinPitch(const std::vector<float> &x, size_t a, double rate, double dur = 0.2) {
    const int tauMin = (int)(rate / 4000), tauMax = (int)(rate / 25);
    size_t W = (size_t)(dur * rate);
    if (a + W + tauMax > x.size()) { if (x.size() < a + tauMax + rate * 0.05) return 0; W = x.size() - a - tauMax; }
    std::vector<double> d(tauMax + 2, 0), c(tauMax + 2, 1);
    for (int t = 1; t <= tauMax + 1; t++) { double s = 0; for (size_t i = 0; i < W; i++) { double q = (double)x[a + i] - x[a + i + t]; s += q * q; } d[t] = s; }
    double run = 0; for (int t = 1; t <= tauMax + 1; t++) { run += d[t]; c[t] = run > 0 ? d[t] * t / run : 1; }
    int best = -1;
    for (int t = tauMin; t <= tauMax; t++) if (c[t] < 0.15) { while (t + 1 <= tauMax && c[t + 1] < c[t]) t++; best = t; break; }
    if (best < 0) { best = tauMin; for (int t = tauMin; t <= tauMax; t++) if (c[t] < c[best]) best = t; }
    double y0 = c[best - 1], y1 = c[best], y2 = c[best + 1], den = y0 - 2 * y1 + y2;
    double tau = best + (std::fabs(den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0);
    return rate / tau;
}
static double hzOf(int midi) { return 440.0 * std::pow(2.0, (midi - 69) / 12.0); }

// Every failure of one file, in words (empty = good). `pitched`/`root` from its row. `loud`/`hz` are what it read.
static std::vector<std::string> checkOne(const std::string &path, bool pitched, int root, int below, double &loud, double &hz) {
    std::vector<std::string> bad; loud = -999; hz = 0;
    std::vector<std::vector<float>> ch; double rate = 0;
    if (!frost::wav::readChannels(path, ch, rate) || ch.empty()) { bad.push_back("cannot read"); return bad; }
    char t[200];
    if (rate != 48000) { snprintf(t, sizeof t, "rate %.0f, not 48000", rate); bad.push_back(t); }
    if (ch.size() != 1) { snprintf(t, sizeof t, "%zu channels, not mono", ch.size()); bad.push_back(t); }
    std::vector<float> x; if (!frost::wav::readMono(path, x, rate)) { bad.push_back("readMono failed"); return bad; }
    const double sec = x.size() / rate;
    if (sec < 0.2 || sec > kMaxSec + 1e-9) { snprintf(t, sizeof t, "length %.3f s, not 0.2..4.0", sec); bad.push_back(t); }
    bool nan = false; float pk = 0; double sum = 0;
    for (float v : x) { if (!std::isfinite(v)) nan = true; else { pk = std::max(pk, std::fabs(v)); sum += v; } }
    if (nan) bad.push_back("NaN in it");
    const double pkDb = 20 * std::log10(pk + 1e-12);
    if (std::fabs(pkDb + 1.0) > 0.5) { snprintf(t, sizeof t, "peak %.2f dBFS, not -1 +-0.5", pkDb); bad.push_back(t); }
    if (!x.empty() && std::fabs(x[0]) >= 0.01f) { snprintf(t, sizeof t, "first sample %.4f (a click)", x[0]); bad.push_back(t); }
    {   const size_t n5 = (size_t)(0.005 * rate); float tl = 0;
        for (size_t i = x.size() > n5 ? x.size() - n5 : 0; i < x.size(); i++) tl = std::max(tl, std::fabs(x[i]));
        if (20 * std::log10(tl + 1e-12) > -50) { snprintf(t, sizeof t, "last 5 ms reach %.1f dBFS, not under -50", 20 * std::log10(tl + 1e-12)); bad.push_back(t); } }
    {   const double mean = x.empty() ? 0 : sum / x.size();
        if (std::fabs(mean) > 0.001) { snprintf(t, sizeof t, "DC %.4f", mean); bad.push_back(t); } }
    loud = loudness(x);
    if (pitched && rate > 0) {
        const size_t a = attackAt(x, rate) + (size_t)(0.02 * rate);
        hz = yinPitch(x, a, rate);
        const int want = root - below;   // the period the instrument makes on this key
        const double cents = hz > 0 ? 1200 * std::log2(hz / hzOf(want)) : 1e9;
        if (std::fabs(cents) > 50) { snprintf(t, sizeof t, "pitch %.1f Hz is %+.0f cents from %s (%.1f Hz)%s", hz, cents, noteName(want).c_str(), hzOf(want), below ? ", its designed period under the root" : ""); bad.push_back(t); }
    }
    return bad;
}

// ------------------------------------------------------------------------------------------------ the header
static std::string headerText() {
    std::ostringstream o;
    o << "// FROST CHIP's factory one-shots, the sampler's choices. GENERATED by tools/make_oneshots.cpp: do not edit by hand.\n"
         "// ORDER IS FOREVER: a saved project keeps the index into kChipOneShots, so rows are only ever added to the END\n"
         "// (the tool refuses a list that does not start with this one). `file` is in au/oneshots/; `root` is the MIDI note\n"
         "// each one sounds at as recorded (C4 = 60); `family` indexes kChipOneShotFamilies. au/oneshots/README.txt says\n"
         "// where each came from.\n"
         "#pragma once\n\n"
         "struct ChipOneShot { const char *file; const char *name; int family; int root; };\n\n"
         "static const char *kChipOneShotFamilies[] = {";
    for (int f = 0; f < kNumFamilies; f++) o << (f ? ", " : "") << "\"" << kFamilies[f] << "\"";
    o << "};\n\nstatic const ChipOneShot kChipOneShots[] = {\n";
    for (int i = 0; i < kNumSpecs; i++) {
        std::string f = "\"" + fileOf(i) + "\",", n = "\"" + std::string(kSpecs[i].name) + "\",";
        char line[256]; snprintf(line, sizeof line, "    {%-34s %-17s %d, %3d},   // %02d %s\n", f.c_str(), n.c_str(), kSpecs[i].family, kSpecs[i].root, i, noteName(kSpecs[i].root).c_str());
        o << line;
    }
    o << "};\nenum { kNumOneShots = " << kNumSpecs << " };\n";
    return o.str();
}
// the file names in an existing header, in order
static std::vector<std::string> filesInHeader(const std::string &text) {
    std::vector<std::string> out; size_t p = text.find("kChipOneShots[]");
    while (p != std::string::npos) { p = text.find("{\"", p); if (p == std::string::npos) break; size_t q = text.find('"', p + 2); out.push_back(text.substr(p + 2, q - p - 2)); p = q; }
    return out;
}
static std::string readText(const fs::path &p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }
// why a header's list is not the start of the table (empty: it is)
static std::string orderBroken(const std::string &text) {
    auto had = filesInHeader(text);
    for (size_t i = 0; i < had.size(); i++)
        if ((int)i >= kNumSpecs || had[i] != fileOf((int)i))
            return "src/oneshots.h has " + had[i] + " at index " + std::to_string(i) + ", the table has " + ((int)i < kNumSpecs ? fileOf((int)i) : std::string("nothing")) +
                   ". Saved projects keep the index: only add rows to the END.";
    return "";
}

static std::string readme() {
    std::ostringstream o;
    o << "FROST CHIP FACTORY ONE-SHOTS (the sampler's two slots)\n"
         "=======================================================\n\n"
         "Every file is ONE note of one of William's own Frost instruments, rendered offline by its own engine (included by\n"
         "path from its plugin folder), or one of his own Hagstrom guitar recordings played through Frost Acoustic's engine.\n"
         "No third-party samples: Frost Piano's rows that play the FreePats Kawai upright (Ghost Town, Living Room Upright,\n"
         "Boomer) are left out. Banjo and resonator are not here: they are not recorded yet (Frost Acoustic has one body, the\n"
         "Hagstrom; its README says banjo and resonator come from his own recordings once he makes them).\n\n"
         "Format: 48000 Hz, mono, 16-bit WAV, at most 4.0 s; DC removed; front trimmed to 1 ms before the note with a 1 ms\n"
         "fade-in; tail cut where it falls 60 dB under the peak with a 10 ms fade (one still ringing at 4.0 s is faded over\n"
         "its last 0.5 s); peak -1 dBFS. ROOT = the MIDI note it sounds at as recorded (C4 = 60).\n\n"
         "ORDER IS FOREVER: a saved project keeps the index. New one-shots are added at the END of kSpecs in the tool.\n\n"
         "REBUILD (from ~/RiderProjects/FrostChip):\n"
         "  clang++ -std=c++17 -O2 -arch arm64 tools/make_oneshots.cpp -framework Accelerate -o build/make_oneshots\n"
         "  build/make_oneshots              # renders au/oneshots/*.wav, writes src/oneshots.h and this file, runs the check\n"
         "  build/make_oneshots --library    # the same, then copies them into FL: Packs > Samples > 4 Bass, Synth & Drones >\n"
         "                                   # Frost Chip One-Shots > <n Family>/NN Name (note).wav\n"
         "  build/make_oneshots --check [D]  # checks the WAVs (au/oneshots, or folder D), the header, and that no stray WAV is in the folder\n"
         "  build/make_oneshots --control D  # plants bad copies in scratch folder D and proves the check catches each\n\n"
         "IDX FILE                               NAME            FAMILY ROOT  SOURCE\n";
    for (int i = 0; i < kNumSpecs; i++) {
        char line[640]; snprintf(line, sizeof line, "%3d %-34s %-15s %-6s %-4s  %s%s\n", i, fileOf(i).c_str(), kSpecs[i].name, kFamilies[kSpecs[i].family], noteName(kSpecs[i].root).c_str(), sourceOf(kSpecs[i]).c_str(), gLimitedDb[i] > 0 ? (", spike limited " + std::to_string((int)std::lround(gLimitedDb[i])) + " dB").c_str() : "");
        o << line;
    }
    return o.str();
}

// ------------------------------------------------------------------------------------------------ main
static fs::path toolRoot() { return fs::path(__FILE__).parent_path().parent_path(); }   // FrostChip/

static int runCheck(const fs::path &dir) {
    int fails = 0; std::vector<double> louds;
    printf("CHECK %s\n", dir.c_str());
    printf("IDX NAME            FAMILY ROOT  LEN s  LOUD dB  PITCH Hz (cents)  RESULT\n");
    for (int i = 0; i < kNumSpecs; i++) {
        double loud, hz; const Spec &s = kSpecs[i];
        auto bad = checkOne((dir / fileOf(i)).string(), s.pitched, s.root, s.below, loud, hz);
        std::vector<float> x; double rate = 0; frost::wav::readMono((dir / fileOf(i)).string(), x, rate);
        char pitch[48] = "  (arp: skipped)";
        if (s.pitched) snprintf(pitch, sizeof pitch, "%8.2f (%+5.1f)%s ", hz, hz > 0 ? 1200 * std::log2(hz / hzOf(s.root - s.below)) : 0.0, s.below ? "*" : " ");
        printf("%3d %-15s %-6s %-4s %5.2f  %7.1f  %-18s %s\n", i, s.name, kFamilies[s.family], noteName(s.root).c_str(), rate > 0 ? x.size() / rate : 0.0, loud, pitch,
               bad.empty() ? "ok" : "FAIL");
        for (auto &b : bad) printf("      FAIL: %s\n", b.c_str());
        if (!bad.empty()) fails++;
        louds.push_back(loud);
    }
    std::vector<double> sorted = louds; std::sort(sorted.begin(), sorted.end());
    const double mid = sorted[sorted.size() / 2];
    printf("LOUDNESS (loudest 400 ms RMS): middle %.1f dBFS, quietest %.1f, loudest %.1f, spread %.1f dB\n", mid, sorted.front(), sorted.back(), sorted.back() - sorted.front());
    // Every peak is pinned at -1 dBFS, so a sound's loudness is set by its own crest (a held square wave is as loud as its
    // peak, a plucked string 15 dB under it). The rule: every one within 6 dB of the CENTRE OF THE RANGE (a spread of
    // at most 12 dB). The distance from the middle one (the median) is printed too.
    const double centre = 0.5 * (sorted.front() + sorted.back());
    printf("  centre of the range %.1f dBFS; each one from the middle (median):", centre);
    for (int i = 0; i < kNumSpecs; i++) printf("%s%02d %+.1f", i % 12 ? "  " : "\n    ", i, louds[i] - mid);
    printf("\n");
    int far = 0;
    for (int i = 0; i < kNumSpecs; i++) if (std::fabs(louds[i] - centre) > 6.0) { printf("  more than 6 dB from the centre: %02d %s %+.1f dB\n", i, kSpecs[i].name, louds[i] - centre); far++; }
    if (far) { printf("FAIL: %d one-shots sit more than 6 dB from the centre of the range\n", far); fails += far; }
    else printf("every one within 6 dB of the centre of the range\n");
    // a WAV in the folder that is not in the table (an old name) would ship in the plugin unseen
    for (auto &e : fs::directory_iterator(dir)) {
        const std::string n = e.path().filename().string(); if (n.size() < 4 || n.compare(n.size() - 4, 4, ".wav")) continue;
        bool known = false; for (int i = 0; i < kNumSpecs; i++) if (n == fileOf(i)) known = true;
        if (!known) { printf("FAIL: %s is in the folder but not in the table (remove it, or add its row at the END)\n", n.c_str()); fails++; }
    }
    const fs::path hdr = toolRoot() / "src" / "oneshots.h";
    if (readText(hdr) != headerText()) { printf("FAIL: src/oneshots.h is not what the table writes (stale or hand-edited)\n"); fails++; }
    else printf("src/oneshots.h matches the table (%d one-shots)\n", kNumSpecs);
    printf(fails ? "CHECK RED: %d failures\n" : "CHECK GREEN: %d failures\n", fails);
    return fails ? 1 : 0;
}

// plant bad copies of one good one-shot and prove each goes red; an untouched copy must stay green
static int runControl(const fs::path &dir) {
    fs::create_directories(dir);
    const fs::path oneshots = toolRoot() / "au" / "oneshots";
    int pick = -1; for (int i = 0; i < kNumSpecs; i++) if (kSpecs[i].pitched && kSpecs[i].family == kKeys) { pick = i; break; }
    std::vector<float> x; double rate = 0;
    if (!frost::wav::readMono((oneshots / fileOf(pick)).string(), x, rate)) { printf("CONTROL: cannot read %s\n", fileOf(pick).c_str()); return 1; }
    const Spec &s = kSpecs[pick];
    struct Plant { const char *what; std::function<void(std::vector<float> &, double &, int &)> make; bool expectRed; };
    auto repitch = [](std::vector<float> &v, double ratio) {   // play it `ratio` times faster (cubic), then the same tidy-up
        std::vector<float> o; for (double p = 0; p + 3 < v.size(); p += ratio) { size_t i = (size_t)p; double f = p - i;
            float a = i ? v[i - 1] : v[i], b = v[i], c = v[i + 1], d = v[i + 2];
            o.push_back((float)(b + 0.5 * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a))))); }
        float pk = 0; for (float q : o) pk = std::max(pk, std::fabs(q)); for (float &q : o) q *= (float)std::pow(10.0, -1 / 20.0) / pk; v.swap(o); };
    std::vector<Plant> plants = {
        {"untouched copy (must stay GREEN)", [](std::vector<float> &, double &, int &) {}, false},
        {"root off by 7 semitones (played a fifth up)", [&](std::vector<float> &v, double &, int &) { repitch(v, std::pow(2.0, 7 / 12.0)); }, true},
        {"root off by 1 semitone", [&](std::vector<float> &v, double &, int &) { repitch(v, std::pow(2.0, 1 / 12.0)); }, true},
        {"a click: first sample 0.5", [](std::vector<float> &v, double &, int &) { v[0] = 0.5f; }, true},
        {"tail cut off loud (no fade)", [](std::vector<float> &v, double &, int &) { v.resize(v.size() / 3); }, true},
        {"peak at -6 dBFS", [](std::vector<float> &v, double &, int &) { for (float &q : v) q *= 0.5f; }, true},
        {"stereo", [](std::vector<float> &, double &, int &ch) { ch = 2; }, true},
        {"44.1 kHz", [](std::vector<float> &, double &r, int &) { r = 44100; }, true},
        {"4.5 s long", [](std::vector<float> &v, double &, int &) { v.resize((size_t)(4.5 * 48000), 0.0f); }, true},
        {"DC offset 0.01", [](std::vector<float> &v, double &, int &) { for (size_t i = 0; i < v.size(); i++) v[i] = v[i] * 0.98f + (i > 48 && i + 480 < v.size() ? 0.01f : 0.0f); }, true},
    };
    int wrong = 0;
    printf("CONTROL on %s (%s, root %s), planted in %s\n", fileOf(pick).c_str(), s.name, noteName(s.root).c_str(), dir.c_str());
    for (size_t k = 0; k < plants.size(); k++) {
        std::vector<float> v = x; double r = rate; int ch = 1; plants[k].make(v, r, ch);
        std::vector<std::vector<float>> chans(ch, v);
        const fs::path p = dir / ("planted-" + std::to_string(k) + ".wav");
        frost::wav::writeChannels(p.string(), chans, r, frost::wav::Format::pcm16);
        double loud, hz; auto bad = checkOne(p.string(), true, s.root, s.below, loud, hz);
        const bool red = !bad.empty(); const bool right = red == plants[k].expectRed;
        printf("  %-46s -> %-5s %s%s\n", plants[k].what, red ? "RED" : "GREEN", right ? "as it should" : "WRONG", "");
        for (auto &b : bad) printf("        %s\n", b.c_str());
        if (!right) wrong++;
    }
    // the order guard: the header as it is passes; with two rows swapped, or one taken out of the middle, it is refused
    {   const std::string now = headerText(); std::string swapped = now, dropped = now;
        const std::string a = fileOf(0), b = fileOf(1);
        swapped.replace(swapped.find(a), a.size(), "@@SWAP@@"); swapped.replace(swapped.find(b), b.size(), a); swapped.replace(swapped.find("@@SWAP@@"), 8, b);
        const size_t l0 = dropped.find("{\"" + fileOf(2)); dropped.erase(l0, dropped.find("\n", l0) + 1 - l0);
        const bool ok0 = orderBroken(now).empty(), ok1 = !orderBroken(swapped).empty(), ok2 = !orderBroken(dropped).empty();
        printf("  %-46s -> %-5s %s\n", "order guard: the header as written", ok0 ? "GREEN" : "RED", ok0 ? "as it should" : "WRONG");
        printf("  %-46s -> %-5s %s\n", "order guard: rows 0 and 1 swapped", ok1 ? "RED" : "GREEN", ok1 ? "as it should" : "WRONG");
        printf("  %-46s -> %-5s %s\n", "order guard: row 2 taken out", ok2 ? "RED" : "GREEN", ok2 ? "as it should" : "WRONG");
        if (!ok1) printf("        %s\n", "(swap not refused)"); else printf("        %s\n", orderBroken(swapped).c_str());
        wrong += !ok0 + !ok1 + !ok2; }
    printf(wrong ? "CONTROL FAILED: %d plants not judged right\n" : "CONTROL PASSED: every planted defect went red, the untouched copy stayed green\n", wrong);
    return wrong ? 1 : 0;
}

int main(int argc, char **argv) {
    bool checkOnly = false, library = false; std::string control, checkDir;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--check") { checkOnly = true; if (i + 1 < argc && argv[i + 1][0] != '-') checkDir = argv[++i]; }   // --check [folder]
        else if (a == "--library") library = true;
        else if (a == "--control" && i + 1 < argc) control = argv[++i];
        else if (a == "--probe" && i + 3 < argc) {   // --probe <row index> <first key> <last key>: the pitch each key of a row reads (choosing a row's key)
            Spec s = kSpecs[atoi(argv[i + 1])]; const int k0 = atoi(argv[i + 2]), k1 = atoi(argv[i + 3]);
            for (int k = k0; k <= k1; k++) { s.key = s.root = k; std::vector<float> x; std::string why; if (!render(s, x, why)) return 1; bool c; double l; finish(x, c, l);
                const double hz = yinPitch(x, attackAt(x, kRate) + (size_t)(0.02 * kRate), kRate); printf("%s key %d: %.2f Hz, %+.1f cents\n", s.name, k, hz, 1200 * std::log2(hz / hzOf(k - s.below))); }
            return 0;
        }
        else { fprintf(stderr, "make_oneshots [--check] [--library] [--control <scratch dir>]\n"); return 2; }
    }
    const fs::path root = toolRoot(), out = root / "au" / "oneshots", hdr = root / "src" / "oneshots.h";
    if (!control.empty()) return runControl(control);
    if (checkOnly) return runCheck(checkDir.empty() ? out : fs::path(checkDir));

    // ORDER IS FOREVER: an existing header's list must be the start of this one
    if (fs::exists(hdr)) { const std::string why = orderBroken(readText(hdr)); if (!why.empty()) { fprintf(stderr, "REFUSED: %s\n", why.c_str()); return 1; } }
    for (int i = 0; i < kNumSpecs; i++) for (int j = 0; j < i; j++) if (fileOf(i) == fileOf(j)) { fprintf(stderr, "two rows make %s\n", fileOf(i).c_str()); return 1; }
    for (int i = 0; i < kNumSpecs; i++) if (strlen(kSpecs[i].name) > 14) { fprintf(stderr, "name over 14 letters: %s\n", kSpecs[i].name); return 1; }

    fs::create_directories(out);
    int failed = 0;
    for (int i = 0; i < kNumSpecs; i++) {
        const Spec &s = kSpecs[i];
        std::vector<float> x; std::string why;
        if (!render(s, x, why)) { fprintf(stderr, "%02d %s: NOT RENDERED: %s\n", i, s.name, why.c_str()); failed++; continue; }
        bool capped = false; double limited = 0; finish(x, capped, limited); gLimitedDb[i] = limited;
        const fs::path p = out / fileOf(i);
        if (!frost::wav::writeChannels(p.string(), {x}, kRate, frost::wav::Format::pcm16)) { fprintf(stderr, "cannot write %s\n", p.c_str()); return 1; }
        printf("%02d %-15s %.2f s%s%s  <- %s\n", i, s.name, x.size() / kRate, capped ? " (still ringing at 4 s: faded over 0.5 s)" : "", limited > 0 ? (" (spike limited " + std::to_string((int)std::lround(limited)) + " dB)").c_str() : "", sourceOf(s).c_str());
    }
    if (failed) { fprintf(stderr, "%d one-shots were not rendered: no header written\n", failed); return 1; }
    { std::ofstream f(hdr); f << headerText(); }
    { std::ofstream f(out / "README.txt"); f << readme(); }
    printf("wrote %s and %s\n", hdr.c_str(), (out / "README.txt").c_str());
    if (library) {
        const char *home = getenv("HOME");
        const fs::path lib = fs::path(home ? home : "") / "Music" / "FL Samples" / "4 Bass, Synth & Drones" / "Frost Chip One-Shots";
        for (int i = 0; i < kNumSpecs; i++) {
            const fs::path to = lib / kFamilyFolder[kSpecs[i].family]; fs::create_directories(to);
            fs::copy_file(out / fileOf(i), to / libraryFileOf(i), fs::copy_options::overwrite_existing);
        }
        printf("copied %d one-shots to %s\n", kNumSpecs, lib.c_str());
    }
    return runCheck(out);
}
