// CRAFT and CHAOS, measured: craftValues() (src/craft.hpp) makes the sound, then it is PLAYED on a scratch copy of the
// engine -- C4 at velocity 100 for a second and two seconds of what rings on after it -- and its loudness (the loudest
// 0.4 s) and peak are read off the audio. VOLUME is set from the measurement so the sound plays at kCraftDb, the FROST
// LEAD sounds' loudness, and never past kCraftPeak; a sound still more than 6 dB under that with VOLUME at full (a band
// or notch filter that misses every note, a one-shot played where it is quiet) is made again.
//
// Why measured and not ruled: craftVolume()'s rules, fitted on 3000 probed sounds (2026-11-30), still left 8 CHAOS
// sounds in 1000 under -45 dB and a few past 0.9 of full scale, and each new rule (band-pass resonance, notch) moved
// the misses elsewhere: the filters' effect depends on where the note's harmonics fall, which no rule on the controls
// sees. The audio does. The desk (au/ChipDesk.mm) and tools/lead_test.cpp both call this, so the test measures what
// the button makes.
#pragma once
#include "lead.hpp"
#include "craft.hpp"
#include <functional>
#include <memory>

namespace chip {

constexpr double kCraftDb = -21, kCraftPeak = 0.85, kCraftFloorDb = -27;   // the target, the ceiling, "too quiet even at full"
constexpr int kCraftTries = 8;

// a scratch engine: built once and kept (REVERB's rooms are built in it the first time a room is asked for)
struct CraftRig {
    Engine e; Lead l{e}; double fs; std::vector<float> L, R;
    explicit CraftRig(double sampleRate = 48000) : fs(sampleRate) { e.prepare(fs); l.prepare(fs); }
};
// the factory one-shot `i` (index into kChipOneShots), or nullptr
using CraftClips = std::function<const Clip *(int)>;

// plays `v` (C4 held a second, then two seconds of what rings on: a delay or reverb can swell after the key is let go)
// and gives its loudness in dB (the loudest 0.4 s of all of it) and its peak
inline double craftPlay(CraftRig &r, const float *v, const CraftClips &clips, double &pk) {
    std::copy(v, v + kcNumParams, r.e.p.v); r.e.tempo = 110; r.e.clear(); r.l.clear(); r.L.clear(); r.R.clear();
    for (int s = 0; s < 2; s++) { const int c = (int)std::lround(v[kcSmpA + s]); r.l.setClip(s, c >= kChipSlotFirstShot ? clips(c - kChipSlotFirstShot) : nullptr); }
    r.l.buildRooms(r.fs);
    const long n = (long)(3.0 * r.fs), off = (long)r.fs; float bl[208], br[208];
    for (long i = 0; i < n;) {
        const int m = (int)std::min<long>(208, n - i);
        for (int k = 0; k < m; k++) { if (i + k == 0) r.l.keyOn(60, 100); if (i + k == off) r.l.keyOff(60); double a, b; r.l.sample(a, b); bl[k] = (float)a; br[k] = (float)b; }
        r.l.post(bl, br, m);
        r.L.insert(r.L.end(), bl, bl + m); r.R.insert(r.R.end(), br, br + m); i += m;
    }
    pk = 0; bool ok = true;
    for (size_t i = 0; i < r.L.size(); i++) { if (!std::isfinite(r.L[i]) || !std::isfinite(r.R[i])) ok = false; else pk = std::max(pk, (double)std::max(std::fabs(r.L[i]), std::fabs(r.R[i]))); }
    const size_t win = (size_t)(0.4 * r.fs), hop = (size_t)(0.1 * r.fs); double best = 0;
    for (size_t a = 0; a + win <= r.L.size(); a += hop) { double s = 0; for (size_t i = a; i < a + win; i++) s += r.L[i] * r.L[i]; best = std::max(best, std::sqrt(s / win)); }
    return ok ? 20 * std::log10(std::max(1e-9, best)) : -999.0;
}

// a new sound into `v`; returns how many were made to get it (1 = the first one was fine)
// (a sound still more than 6 dB under the target with VOLUME at full is made again; after kCraftTries the loudest of
// them is kept)
inline int craftMeasured(std::mt19937 &rng, const float *now, bool chaos, float *v, CraftRig &r, const CraftClips &clips) {
    const ChipParamSpec &vs = kChipParams[kcVolume];
    std::vector<float> best; double bestDb = -1e9;
    for (int tries = 1; tries <= kCraftTries; tries++) {
        craftValues(rng, now, chaos, v);
        double pk = 0; const double db = craftPlay(r, v, clips, pk);
        const double vol = std::max(1.0, (double)v[kcVolume]);
        double gain = std::pow(10.0, (kCraftDb - db) / 20);                            // what VOLUME must do to it
        gain = std::min(gain, kCraftPeak / std::max(1e-9, pk));                         // ...but never past the ceiling
        const double got = std::max((double)vs.min, std::min((double)vs.max, vol * gain));
        const double dbAt = db > -900 ? db + 20 * std::log10(got / vol) : -1e9;
        v[kcVolume] = (float)got;
        if (dbAt >= kCraftFloorDb) return tries;
        if (dbAt > bestDb) { bestDb = dbAt; best.assign(v, v + kcNumParams); }
    }
    if (!best.empty()) std::copy(best.begin(), best.end(), v);
    return kCraftTries;
}

}  // namespace chip
