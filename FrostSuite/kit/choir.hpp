// THE FROST SUITE'S ONE CHOIR VOICE (SUITE.md rule 1: one owner, included by path). Header-only, no SDK, no allocation
// after prepare(), no locks: safe in any audio path.
// His ask, 2026-12-02: the choir-like sound in Left 4 Dead's finale song "Skin on Our Teeth", playable on its own (Frost
// Strings' row "skin-choir") and behind a banjo or guitar lead (the choir pedal, PedalCircuits). BOTH sing through this
// file's Section: the vowel, the singers and their numbers live here once, so a change here changes both together.
//
// The pieces:
//   Vowel      a mouth shape: five formants (RBJ peaks on the suite's one biquad, in a row), a low cut and a top cut.
//   Formants   one channel of a vowel: run(x). set(vowel) or morph(a, b, t). Its loudest point is 0 dB.
//   Shape      how a section of singers sings: spread, vibrato, drift, swell, let-go, glide, breath, width.
//   Section    up to kMaxSingers singers on ONE pitch, through the vowel, dry stereo out (no room: a pedal's shimmer or
//              an instrument's own reverb goes after it). Pitch and gate come in a sample at a time, so a pedal can
//              drive it from its pitch tracker. Glides smoothly when the pitch jumps. Frost Strings runs one per key.
//
// THE RECORD (FrostStrings/README.md "The choir" has every reading, its tool and its stretch):
//   THE CHOIR is the held note: L4D2 version, sung 27.1-28.6 s and 70.95-72.3 s, gone by 30.1 and 74.5 s, one note, G#4 (416.7 Hz), swelling up in the
//   breaks, then dissolving. Its SECOND harmonic (G#5) is its loudest: a sung "aah" with its first formant near 800 Hz.
//   Where it is measured: the vocals stem of a 6-stem Demucs split at 71 s (the 4-stem split leaves 27-30 s nearly
//   empty, so 27 s is read off the library's vocals stem). h1..h10 against h2, medians of six windows: -13.5 0 -11.5
//   -19 -28 -23 -27.5 -22 -44.5 -31.5 dB. Spread 8-10 cents; fall to -40 dB 1.82 s; swell 0.56-0.67 s at 27 s (0.71-1.06
//   by the pedal session's reading); L/R correlation +0.06 at 27 s, +0.54 at 71 s (side 0.7 and 3.9-4.9 dB under mid).
//   Unison, not chords: a held note reads 0.98-1.00 of its band's peak energy on one note's harmonics (a three-note
//   chord control reads 0.78).
//   NOT THE CHOIR: the sliding line A3 C4 C#4 D4 D#4 E4 (L4D1 11.5-27.6 s, L4D2 33.3-46 s). He said the L4D2 version
//   "has a slide guitar" and L4D1 does it "with violin". The 6-stem split agrees where it was read: L4D2 33-46 s vocals
//   -42.7 dB against guitar -19.9; L4D1 11.5-15 s vocals -52.9 against other -13.9. After 15.5 s the L4D1 violin spills
//   into the vocals stem (15.5-20 s vocals -30.8, guitar -28.9; 20-27.2 s vocals -22.9, guitar -26.2), so the split
//   alone does not settle L4D1's later line; his words do. "Skin" and kMelody were
//   measured on it (through the 4-stem vocals stem, which took the guitar in); they stay for whoever wants that line
//   sung, and are not the choir.
#pragma once
#include "biquad.hpp"
#include "saw.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace frost {
namespace choir {

constexpr int kFormants = 7;   // five formants, then two broad lifts a measured vowel may need (0 dB: none)
constexpr int kMaxSingers = 8;

struct Vowel {
    const char *name;
    float hz[kFormants];   // each formant's centre
    float q[kFormants];    // ... its sharpness (RBJ peak Q)
    float db[kFormants];   // ... and its lift, dB (a negative one is a dip)
    float lowHz;           // a 2nd-order low cut (the chest the record does not have)
    float topHz, topQ;     // a 6th-order top cut: three 2nd-order low-passes at topQ
};

// "Skin held" is THE CHOIR'S vowel, MEASURED: FrostStrings/tools/choir/fitheld.py fits this model (a sawtooth on G#4
// through it) to the held note's h1..h10 and its top bands, less what an ENSEMBLE's spread takes off each harmonic on
// the same instrument (ensbias.py: six singers read 2.7 dB low at h4, 6 dB at h9-h10, against one sawtooth): rms 3.13 dB
// over 13 points, h1..h5 within 0.9 dB. Its peaks are kept broad (Q <= 3), so a sawtooth through it changes level by at
// most 2.6 dB from one key to the next, C3-C6. choir_test reads a Section singing it as harms.py read the record.
// "Skin" was fitted to the sliding lead line (the guitar and violin, see above): close to a sung "aw" with a cliff above
// 1.6 kHz. The others are TEXTBOOK (Peterson & Barney 1952, women's averages for F1-F3), for a vowel knob to morph to.
inline constexpr Vowel kVowels[] = {
    {"Skin",      {538, 918, 1306, 2029, 4247, 450, 1800}, {2.58f, 2.12f, 4.94f, 0.57f, 0.50f, 1.0f, 2.0f}, {11.6f, 23.3f, 30.0f, -38.8f, 30.0f, 0, 0}, 500, 4000, 0.5f},
    {"Skin held", {785, 1668, 1945, 3234, 3695, 1000, 1000}, {1.19f, 0.50f, 3.0f, 3.0f, 3.0f, 1.0f, 1.0f}, {24.0f, 22.5f, -12.0f, 11.3f, -12.0f, 0, 0}, 101, 4703, 1.5f},
    {"Ah",   {850, 1220, 2810, 2029, 4247, 450, 1800}, {3.0f, 3.0f, 5.0f, 0.57f, 0.50f, 1.0f, 2.0f}, {20.0f, 18.0f, 12.0f, 0.0f, 10.0f, 0, 0}, 300, 6000, 0.5f},
    {"Aw",   {590,  920, 2710, 2029, 4247, 450, 1800}, {3.0f, 3.0f, 5.0f, 0.57f, 0.50f, 1.0f, 2.0f}, {20.0f, 18.0f, 10.0f, 0.0f, 10.0f, 0, 0}, 300, 6000, 0.5f},
    {"Oo",   {370,  950, 2670, 2029, 4247, 450, 1800}, {3.0f, 3.0f, 5.0f, 0.57f, 0.50f, 1.0f, 2.0f}, {22.0f, 12.0f, 6.0f, 0.0f, 6.0f, 0, 0}, 200, 5000, 0.5f},
    {"Ee",   {310, 2790, 3310, 2029, 4247, 450, 1800}, {3.0f, 4.0f, 5.0f, 0.57f, 0.50f, 1.0f, 2.0f}, {20.0f, 16.0f, 14.0f, 0.0f, 10.0f, 0, 0}, 200, 7000, 0.5f},
};
constexpr int kSkin = 0, kSkinHeld = 1;
inline constexpr int kNumVowels = (int)(sizeof kVowels / sizeof *kVowels);

// a vowel part of the way from a to b (log-frequency, linear dB and Q)
inline Vowel between(const Vowel &a, const Vowel &b, float t) {
    t = std::min(1.0f, std::max(0.0f, t));
    auto lg = [t](float x, float y) { return std::exp(std::log(x) + t * (std::log(y) - std::log(x))); };
    auto ln = [t](float x, float y) { return x + t * (y - x); };
    Vowel v = a; v.name = t < 0.5f ? a.name : b.name;
    for (int i = 0; i < kFormants; i++) { v.hz[i] = lg(a.hz[i], b.hz[i]); v.q[i] = ln(a.q[i], b.q[i]); v.db[i] = ln(a.db[i], b.db[i]); }
    v.lowHz = lg(a.lowHz, b.lowHz); v.topHz = lg(a.topHz, b.topHz); v.topQ = ln(a.topQ, b.topQ);
    return v;
}

// ONE CHANNEL OF A VOWEL. Coefficients may change between blocks without a click (the kit biquad is transposed form II).
class Formants {
public:
    void prepare(double sampleRate) { sr = sampleRate; reset(); set(kVowels[0]); }
    void reset() { for (auto &b : f) b.reset(); }
    void set(const Vowel &v) {
        for (int i = 0; i < kFormants; i++) f[i].peak(v.hz[i], v.q[i], v.db[i], sr);
        f[kFormants].highpass(v.lowHz, 0.7071, sr);
        for (int k = 0; k < 3; k++) f[kFormants + 1 + k].lowpass(v.topHz, v.topQ, sr);
        // its loudest point is 0 dB, so a vowel change does not jump the level by the formants' lift
        double most = 1e-9;
        for (double hz = 80; hz < 12000; hz *= 1.02) most = std::max(most, raw(hz));
        norm = 1.0 / most;
    }
    void morph(const Vowel &a, const Vowel &b, float t) { set(between(a, b, t)); }
    // another Formants' numbers, designed earlier (set() measures its loudest point, too slow for every block); this
    // one keeps what it remembers, so a change between blocks does not click
    void takeNumbers(const Formants &o) {
        for (int i = 0; i < kStages; i++) static_cast<BiquadDesign<double> &>(f[i]) = static_cast<const BiquadDesign<double> &>(o.f[i]);
        norm = o.norm;
    }
    inline float run(float x) {
        double y = x * norm;
        for (auto &b : f) y = b.run(y);
        return (float)y;
    }
    // the whole vowel's gain at hz (tests, drawing)
    double response(double hz) const { return norm * raw(hz); }
private:
    double raw(double hz) const { double g = 1; for (auto &b : f) g *= b.magnitude(hz, sr); return g; }
    static constexpr int kStages = kFormants + 1 + 3;
    Biquad f[kStages];
    double sr = 48000, norm = 1;
};

// HOW A SECTION SINGS. Times in ms, pitch in cents.
struct Shape {
    float spreadCents;   // the widest singer this far from the note (they sit evenly between -spread and +spread)
    float vibHz, vibCents, vibDelayMs;   // each singer's own vibrato: speed, swing either way, comes in after this long
    float driftCents, driftHz;           // each singer's slow wander
    float onMs;          // the swell: a rising gate is followed at this speed (the level's 10-90% is about this)
    float offMs;         // ... and a falling one (to -40 dB in about 0.7 x this... see README)
    float glideMs;       // a pitch jump is slid over this long
    float breath;        // air under the voice, against it (0 none)
    float width;         // the width with a ROOM after the voice (Frost Strings' choir row: its booth reverb pulls the
                         // sides together); 0 one spot ... 1 wall to wall; over 1 the sides are lifted (mid/side)
    float underDb;       // every other singer an octave UNDER the note, this loud against it (-60 or less: none)
    int vowel;           // which of kVowels this section sings by default
    float dryWidth;      // the width Section's own DRY output has (the pedal); the same scale as width
};
// M = measured from the song (see the top of this file), G = a guess checked by reading a render back the same way.
// kHeld, THE CHOIR: spread 9 (M, 8-10 cents), vibrato 5 Hz +-9 (M: the record sways 5.6 Hz +-8 at 27 s, 3.5 Hz +-7 at
//   71 s; the plugin's ensemble sway is not graded, README), swell 700 (M, its 10-90%: reads 0.64 s against the record's
//   0.67 at 27 s), let-go 650 (M: falls to -40 dB in about 1.8 s with the room, the record 1.82), no octave under (the
//   vowel gives G#5, the second harmonic, its lead: M). width (with Frost Strings' room) and dryWidth (dry): M, the L/R
//   correlation aimed between the record's +0.06 (27 s) and +0.54 (71 s): width 1.45 with the room reads +0.34 over
//   three seatings of six singers, dryWidth 1.55 dry +0.30 (README has the sweeps).
// kMelody: the sliding LEAD line (guitar and violin, not the choir; see the top), kept for whoever sings that line.
inline constexpr Shape kHeld   = {9.0f, 5.0f, 9.0f, 250.0f, 3.0f, 0.5f, 700.0f, 650.0f, 120.0f, 0.04f, 1.45f, -60.0f, kSkinHeld, 1.55f};
inline constexpr Shape kMelody = {28.0f, 5.0f, 7.0f, 250.0f, 5.0f, 0.7f, 550.0f, 650.0f, 180.0f, 0.08f, 3.2f, -60.0f, kSkin, 1.75f};

// UP TO kMaxSingers ON ONE PITCH, through the vowel, DRY stereo. The choir pedal runs one per tracked note.
//   prepare(sr, singers, seed)   (off the audio thread is fine but not needed: nothing is allocated)
//   process(hz, gate, L, R, n)   hz[i] the note now (Hz, <= 0 holds the last), gate[i] 0..1 how loud it should be
//                                (followed at shape.onMs rising, shape.offMs falling); L/R are ADDED to
//   quiet()                      the level falls to -40 dB in about 30 ms (a stolen or released note, no click), and
//                                stays down while the gate is held; it ends when the gate closes (under 0.01) and opens
//   reset()                      everything cleared: it then renders exactly as a fresh one with the same seed
class Section {
public:
    Shape shape = kHeld;
    void prepare(double sampleRate, int singers = 6, uint64_t seed = 1) {
        sr = sampleRate; n = std::max(1, std::min(kMaxSingers, singers)); seed0 = seed ? seed : 1;
        for (auto &m : mouth) m.prepare(sr);
        setVowel(shape.vowel);
        reset();
    }
    // a new note on a section already prepared: the singer count and seed, everything cleared, the vowel kept (cheap:
    // for an instrument starting a key on the audio thread)
    void restart(int singers, uint64_t seed) { n = std::max(1, std::min(kMaxSingers, singers)); seed0 = seed ? seed : 1; reset(); }
    int singers() const { return n; }
    void setVowel(const Vowel &v) { mouth[0].set(v); mouth[1].set(v); }
    void setVowel(int which) { setVowel(kVowels[std::max(0, std::min(kNumVowels - 1, which))]); }
    void setVowel(const Formants &designed) { mouth[0].takeNumbers(designed); mouth[1].takeNumbers(designed); }   // cheap
    void morph(const Vowel &a, const Vowel &b, float t) { const Vowel v = between(a, b, t); setVowel(v); }
    void reset() {
        rng = seed0; level = 0; lastWant = 0; fast = false; logHz = -1; noiseLp[0] = noiseLp[1] = 0;
        for (auto &m : mouth) m.reset();
        for (int i = 0; i < kMaxSingers; i++) {
            Singer &s = sing[i];
            const float place = n > 1 ? 2.0f * i / (n - 1) - 1 : 0;
            s.detune = place; s.pan = place; s.phase = rnd(); s.vib = (float)(6.283185307179586 * rnd());
            s.vibRate = 1 + 0.14f * (rnd() * 2 - 1); s.drift = rnd() * 2 - 1; s.driftTo = rnd() * 2 - 1; s.driftLeft = rnd();
        }
        // a turned order, so the lowest-tuned singer is not always the one on the left
        for (int i = n - 1; i > 0; i--) { const int j = (int)(rnd() * (i + 1)) % (i + 1); std::swap(sing[i].pan, sing[j].pan); }
        noteT = 0; tickLeft = 0;
    }
    void quiet() { fast = true; }
    void process(const float *hz, const float *gate, float *L, float *R, int count) {
        const double dt = 1.0 / sr;
        const float onK = 1 - (float)std::exp(-dt / (std::max(1.0f, shape.onMs) * 0.001 / 2.2));    // 10-90% in onMs
        const float offK = 1 - (float)std::exp(-dt / (std::max(1.0f, shape.offMs) * 0.001 / 2.2));
        const float quietK = 1 - (float)std::exp(-dt / 0.006);
        const float glideK = 1 - (float)std::exp(-dt / (std::max(1.0f, shape.glideMs) * 0.001 / 2.2));
        const float driftK = 1 - (float)std::exp(-dt * kTick * 6.283185307179586 * std::max(0.05f, shape.driftHz));
        const float wide = std::min(1.0f, std::max(0.0f, shape.dryWidth)), lift = std::max(1.0f, shape.dryWidth);
        const float each = 1.0f / std::sqrt((float)n);
        const bool under = shape.underDb > -50 && n > 1;   // every other singer an octave under
        const float underGain = std::pow(10.0f, shape.underDb / 20);
        for (int i = 0; i < count; i++) {
            const float want = std::min(1.0f, std::max(0.0f, gate[i]));
            if (lastWant < 0.01f && want >= 0.01f) { fast = false; noteT = 0; }   // a new note (the gate closed, then open):
                                                                             // quiet() ends, the vibrato waits again
            lastWant = want;
            level += ((fast ? 0.0f : want) - level) * (fast ? quietK : (want > level ? onK : offK));
            if (hz[i] > 0) {
                const double target = std::log((double)hz[i]);
                logHz = logHz < 0 ? target : logHz + (target - logHz) * glideK;
            }
            noteT += dt;
            if (logHz < 0 || level < 1e-6f) { tickLeft = 0; continue; }
            if (tickLeft <= 0) {   // each singer's pitch and place, every kTick samples (vibrato, wander and glide are slow)
                tickLeft = kTick;
                const double dtT = dt * kTick;
                const float vibIn = std::min(1.0f, std::max(0.0f, (float)((noteT * 1000 - shape.vibDelayMs) / 250)));   // per note
                for (int k = 0; k < n; k++) {
                    Singer &s = sing[k];
                    s.vib += (float)(6.283185307179586 * shape.vibHz * s.vibRate * dtT); if (s.vib > 6.283185307179586f) s.vib -= 6.283185307179586f;
                    s.driftLeft -= (float)(dtT * shape.driftHz * 2);
                    if (s.driftLeft <= 0) { s.driftTo = rnd() * 2 - 1; s.driftLeft += 0.5f + rnd(); }
                    s.drift += (s.driftTo - s.drift) * driftK;
                    const float cents = s.detune * shape.spreadCents + s.drift * shape.driftCents + std::sin(s.vib) * shape.vibCents * vibIn;
                    const bool low = under && (k & 1);
                    s.step = (float)(std::exp(logHz + cents * (0.6931471805599453 / 1200)) / sr * (low ? 0.5 : 1.0));
                    const float pan = s.pan * wide, g = each * (low ? underGain : 1.0f);
                    s.gl = g * std::sqrt(0.5f * (1 - pan)); s.gr = g * std::sqrt(0.5f * (1 + pan));
                }
            }
            tickLeft--;
            float l = 0, r = 0;
            for (int k = 0; k < n; k++) {
                Singer &s = sing[k];
                s.phase += s.step; if (s.phase >= 1) s.phase -= 1;
                const float x = saw(s.phase, s.step);
                l += x * s.gl; r += x * s.gr;
            }
            if (shape.breath > 0) {   // air: a different run each side, its low end taken away
                const float a = rnd() * 2 - 1, b = rnd() * 2 - 1;
                noiseLp[0] += (a - noiseLp[0]) * 0.2f; noiseLp[1] += (b - noiseLp[1]) * 0.2f;
                l += (a - noiseLp[0]) * shape.breath; r += (b - noiseLp[1]) * shape.breath;
            }
            const float ol = mouth[0].run(l), orr = mouth[1].run(r);
            const float mid = 0.5f * (ol + orr), side = 0.5f * (ol - orr) * lift;   // past 1, the width lifts the sides
            L[i] += (mid + side) * level;
            R[i] += (mid - side) * level;
        }
    }
    bool sounding() const { return level > 1e-6f; }
    float levelNow() const { return level; }
private:
    struct Singer { float detune = 0, pan = 0, phase = 0, vib = 0, vibRate = 1, drift = 0, driftTo = 0, driftLeft = 0, step = 0, gl = 0, gr = 0; };
    static constexpr int kTick = 16;   // samples between pitch updates
    float rnd() { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (float)((rng >> 40) * (1.0 / 16777216.0)); }
    Formants mouth[2];
    Singer sing[kMaxSingers];
    double sr = 48000, noteT = 0, logHz = -1;   // noteT: time since this note's gate opened
    int n = 6, tickLeft = 0; uint64_t seed0 = 1, rng = 1;
    float level = 0, lastWant = 0, noiseLp[2] = {0, 0}; bool fast = false;
};

}  // namespace choir
}  // namespace frost
