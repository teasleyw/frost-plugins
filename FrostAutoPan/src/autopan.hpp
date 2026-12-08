#pragma once
// FROST: AUTO PAN -- moves a sound between the ears, made for hi-hats. His ask, 2026-12-07: "make a plugin that does
// some kind of automated panning so i can make the hi hats go back in forth in ears".
//
// The pedal shape (FrostSuite/kit/pedal.hpp): kParams, kInfo, Engine with prepare/reset/set/process/latency/tail, plus
// ONE thing the suite's pedal adapter has no way to give it, the song's clock: transport(has, bpm, beat, beatsPerBar,
// downbeat) before each block. So its AU is its own class (au/AutoPanAU.cpp) that reads FL's tempo and beat position.
//
// How it moves:
//   SYNCED (Sync on and the host gives a tempo): the place in the trip is a pure function of the song's beat, so the
//     pan at beat N is the same on every playback and every export, whatever bar playback starts from. Rate is ONE
//     WHOLE TRIP, left to right and back: at 1/8 a 16th-note hat lands left, right, left, right.
//   FREE (Sync off, or no tempo from the host): Free Rate in Hz, counted from the last reset (transport stop).
//   Shapes: Sine, Triangle, Square (edges rounded, no clicks), Random steps (one place per Rate step, from a fixed
//     seed: the same steps on every export), Hit ping-pong (a hit detector moves the sound one step on each NEW HIT;
//     Steps 2 is left, right, left, right; Steps 8 walks a roll across the head and back. Synced, the walk starts
//     again from the first step at every bar line, so every bar of every export lands the same way).
//   Pan law: equal power (left gain cos, right gain sin): the loudness never jumps as it moves, and no gain is above
//     1, so the output peak is never above the input peak. In the middle each side is -3 dB.
//   A fixed 3 ms look-ahead (reported as latency, FL lines it up): the detector hears a hit 3 ms before it comes out,
//     so the sound is already in its new ear when the hit plays.
#include "../../FrostSuite/kit/pedal.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <vector>

namespace autopan {

enum Id { kSync, kRate, kFreeRate, kShape, kSteps, kWidth, kCenter, kPhase, kSmooth, kMix, kSense, kNumParams };
enum Shape { kSine, kTriangle, kSquare, kRandom, kPingPong, kNumShapes };
enum Rate { k2Bars, k1Bar, kHalf, kQuarter, kQuarterDot, kQuarterTrip, kEighth, kEighthDot, kEighthTrip,
            kSixteenth, kSixteenthDot, kSixteenthTrip, kThirtySecond, kNumRates };

inline constexpr const char *kRateNames[kNumRates] = {"2 bars", "1 bar", "1/2", "1/4", "1/4 dotted", "1/4 triplet", "1/8",
    "1/8 dotted", "1/8 triplet", "1/16", "1/16 dotted", "1/16 triplet", "1/32"};
inline constexpr const char *kShapeNames[kNumShapes] = {"Sine", "Triangle", "Square", "Random steps", "Hit ping-pong"};
// one whole trip in quarter-note beats (the two bar lengths are the host's bar: beatsPerBar x 2 or x 1)
inline constexpr double kRateBeats[kNumRates] = {8, 4, 2, 1, 1.5, 2.0 / 3, 0.5, 0.75, 1.0 / 3, 0.25, 0.375, 1.0 / 6, 0.125};

// Saved projects keep values by INDEX: only ever append.
inline constexpr frost::Param kParams[] = {
    {"Sync", 0, 1, 1, frost::Unit::Switch},
    {"Rate", 0, kNumRates - 1, kEighth, frost::Unit::Indexed, kRateNames},
    {"Free Rate", 0.05f, 20, 2, frost::Unit::Hertz},
    {"Shape", 0, kNumShapes - 1, kSine, frost::Unit::Indexed, kShapeNames},
    {"Steps", 2, 16, 2, frost::Unit::Generic},
    {"Width", 0, 100, 70, frost::Unit::Percent},
    {"Center", -100, 100, 0, frost::Unit::Generic},        // -100 all left, +100 all right
    {"Phase", 0, 360, 0, frost::Unit::Generic},            // degrees along the trip (ping-pong: 180 starts right)
    {"Smooth", 0, 200, 5, frost::Unit::Milliseconds},      // glide from one place to the next
    {"Mix", 0, 100, 100, frost::Unit::Percent},
    {"Hit Sense", 0, 100, 50, frost::Unit::Percent},       // ping-pong: how small a hit still counts
};
static_assert(std::size(kParams) == kNumParams, "kParams and Id disagree");

inline constexpr frost::PedalInfo kInfo = {"Auto Pan", "FAPn", "AutoPan", kParams, std::size(kParams), frost::Io::Stereo};

// the factory presets: every knob, in kParams order
struct Preset { const char *name; float v[kNumParams]; };
inline constexpr Preset kPresets[] = {
    //                         Sync Rate          Hz   Shape      Steps Width Center Phase Smooth Mix Sense
    {"Hat Sway 1/8",          {1, kEighth,       2,   kSine,     2,    70,   0,     0,    5,     100, 50}},
    {"Hat Ping-Pong",         {1, kSixteenth,    2,   kPingPong, 2,    100,  0,     0,    1,     100, 50}},
    {"Roll Sweep 1/32",       {1, kThirtySecond, 2,   kPingPong, 8,    100,  0,     0,    1,     100, 60}},
    {"Slow Wide 1 Bar",       {1, k1Bar,         0.5, kSine,     2,    100,  0,     0,    20,    100, 50}},
    {"Triplet Bounce 1/8T",   {1, kEighthTrip,   2,   kSquare,   2,    80,   0,     0,    3,     100, 50}},
};
inline constexpr int kNumPresets = (int)std::size(kPresets);

// -1 (left) .. +1 (right) for a place 0..1 along one trip; every shape is left at 0 and right at 0.5
inline double shapeAt(int shape, double pos) {
    const double c = -std::cos(2 * M_PI * pos);
    switch (shape) {
        case kTriangle: return 1 - 4 * std::fabs(pos - 0.5);
        case kSquare: return std::tanh(6 * c) / std::tanh(6.0);          // flat tops, edges rounded over ~1/20 of a trip
        default: return c;
    }
}
// Random steps: the place for step k, from a fixed seed (splitmix64), -1..+1
inline double randomAt(int64_t k) {
    uint64_t z = (uint64_t)k * 0x9E3779B97F4A7C15ull + 0xF0057A11ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; z ^= z >> 31;
    return (double)(z >> 11) / 9007199254740992.0 * 2 - 1;
}
// ping-pong: the place of walk step w with `steps` places across the head (bounces: 0,1,..,n-1,n-2,..,1,0,...)
inline double stepAt(int64_t w, int steps, double phaseDeg) {
    const int n = std::max(2, steps), period = 2 * n - 2;
    int64_t i = (w + (int64_t)std::lround(phaseDeg / 360.0 * period)) % period; if (i < 0) i += period;
    const int64_t at = i < n ? i : period - i;
    return -1 + 2.0 * (double)at / (n - 1);
}
// equal power: left gain cos, right gain sin, for a place -1..+1
inline void gains(double p, double &gl, double &gr) { const double t = (p + 1) * M_PI / 4; gl = std::cos(t); gr = std::sin(t); }

class Engine {
public:
    void prepare(double sampleRate, int /*maxBlock*/) {
        sr = sampleRate;
        look = std::max(1, (int)std::lround(0.003 * sr));
        ringL.assign(look + 1, 0.f); ringR.assign(look + 1, 0.f);
        reset();
    }
    void reset() {
        std::fill(ringL.begin(), ringL.end(), 0.f); std::fill(ringR.begin(), ringR.end(), 0.f);
        w = 0; freeTrips = 0; fast = slow = 0; since = 1 << 30; walk = -1; lastBar = INT64_MIN;
        p = 0; fresh = true; has = false; bpm = 0; beat = 0; barBeats = 4; downbeat = 0;
        panNow = 0; hits = 0; stepNow = 0;
    }
    void set(int id, float v) { if (id >= 0 && id < kNumParams) k[id] = v; }
    // the song's clock at the first sample of the next block (has = the host gave a tempo)
    void transport(bool hostHas, double tempo, double beatAt, double beatsPerBar = 4, double barDownbeat = 0) {
        has = hostHas && tempo > 1 && std::isfinite(beatAt);
        bpm = tempo; beat = beatAt; barBeats = beatsPerBar > 0 ? beatsPerBar : 4;
        downbeat = std::isfinite(barDownbeat) ? std::fmod(barDownbeat, barBeats) : 0;   // only where bars fall, not which bar
    }
    bool synced() const { return k[kSync] >= 0.5f && has; }
    double tripBeats() const {
        const int r = std::clamp((int)std::lround(k[kRate]), 0, kNumRates - 1);
        return r == k2Bars ? 2 * barBeats : r == k1Bar ? barBeats : kRateBeats[r];
    }

    void process(float *L, float *R, int n) {
        const int shape = std::clamp((int)std::lround(k[kShape]), 0, kNumShapes - 1);
        const int steps = std::clamp((int)std::lround(k[kSteps]), 2, 16);
        const double width = k[kWidth] / 100.0, center = k[kCenter] / 100.0, phase = k[kPhase] / 360.0;
        const double mix = std::clamp(k[kMix] / 100.0, 0.0, 1.0);
        const double glide = 1 - std::exp(-1.0 / (std::max(0.2, (double)k[kSmooth]) * 1e-3 * sr));
        const double sense = std::clamp(k[kSense] / 100.0, 0.0, 1.0);
        const double ratio = 4 - 2.5 * sense, floor = std::pow(10.0, -(30 + 30 * sense) / 20);   // 4x/-30 dB .. 1.5x/-60 dB
        const int gap = (int)(0.02 * sr);                                                      // two hits at least 20 ms apart
        const double fastFall = std::exp(-1 / (0.002 * sr)), slowRise = 1 - std::exp(-1 / (0.004 * sr)), slowFall = 1 - std::exp(-1 / (0.06 * sr));
        const bool sync = synced();
        const double perSample = sync ? bpm / (60 * sr) : 0, trip = tripBeats(), hz = std::max(0.01f, k[kFreeRate]);
        for (int i = 0; i < n; i++) {
            const float inL = L[i], inR = R[i];
            ringL[w] = inL; ringR[w] = inR;
            const int r = w + 1 == (int)ringL.size() ? 0 : w + 1;          // the oldest: `look` samples ago
            const float dL = ringL[r], dR = ringR[r];
            w = r;
            // the hit detector hears the input now, 3 ms before it comes out
            const double m = std::max(std::fabs(inL), std::fabs(inR));
            fast = m > fast ? m : fast * fastFall;
            slow += (m - slow) * (m > slow ? slowRise : slowFall);
            const double inBeat = beat + i * perSample;                      // the song's beat of the sample going in
            if (shape == kPingPong && sync) {                                // synced: every bar starts the walk again
                const int64_t bar = (int64_t)std::floor((inBeat - downbeat) / barBeats + 0.01);
                if (bar != lastBar) { lastBar = bar; walk = -1; }
            }
            if (++since > gap && fast > floor && fast > ratio * slow + 1e-9) { since = 0; walk++; hits++; }
            // where it should be now (for the sample coming OUT, `look` samples behind the one going in)
            double v;
            if (shape == kPingPong) {
                v = stepAt(std::max<int64_t>(walk, 0), steps, k[kPhase]); stepNow = (int)std::max<int64_t>(walk, 0);
            } else {
                const double t = sync ? (inBeat - look * perSample) / trip + phase : freeTrips + phase;
                const double pos = t - std::floor(t);
                v = shape == kRandom ? randomAt((int64_t)std::floor(t)) : shapeAt(shape, pos);
                if (!sync) freeTrips += hz / sr;
            }
            const double target = std::clamp(center + width * v, -1.0, 1.0);
            if (fresh) { p = target; fresh = false; } else p += (target - p) * glide;
            double gl, gr; gains(p, gl, gr);
            L[i] = (float)(dL * (1 - mix) + dL * gl * mix);
            R[i] = (float)(dR * (1 - mix) + dR * gr * mix);
        }
        if (sync) beat += n * perSample;
        panNow = (float)p;
    }
    int latency() const { return look; }
    double tail() const { return look / sr; }

    // read by the window (through the AU) and the tests
    float panNow = 0; long hits = 0; int stepNow = 0;

private:
    double sr = 48000; int look = 144;
    float k[kNumParams] = {1, kEighth, 2, kSine, 2, 70, 0, 0, 5, 100, 50};
    std::vector<float> ringL, ringR; int w = 0;
    double freeTrips = 0, fast = 0, slow = 0, p = 0; bool fresh = true;
    long since = 1 << 30; int64_t walk = -1, lastBar = INT64_MIN;
    bool has = false; double bpm = 0, beat = 0, barBeats = 4, downbeat = 0;
};

}  // namespace autopan
