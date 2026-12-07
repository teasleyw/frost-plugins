#pragma once
// FROST CHOIR LEAD's ears: which notes a plucked banjo or guitar is playing, a few ms after it plays them.
// Header-only C++17 + Accelerate (vDSP's FFT, as Frost EQ and Booth FX use it). Owned by the choir pedal
// (src/choirlead.hpp); nothing else in the suite finds several notes at once (Frost Tuner's YIN finds one, on the window's
// clock), so this is the one copy. No allocation after prepare(); safe on the audio thread.
//
// HOW IT HEARS
//   The guitar is low-passed (two Butterworth sections) and kept every D-th sample, D = sampleRate / 24 kHz rounded, so
//   the analysis runs at ~24 kHz whatever FL runs at. Every 128 kept samples (5.3 ms) the newest 2048 (85 ms, Hann)
//   go through vDSP's real FFT. Then, up to kMaxNotes times:
//     every third of a semitone from C2 to A6 is scored by its harmonics (Klapuri's harmonic sum: the biggest bin within +-1.2% of
//     each h*f, h = 1.. while h*f < 5 kHz, weighted (f + 27) / (h f + 320)) on the square-rooted spectrum;
//     the best is checked an octave up (a note whose odd harmonics are missing is really the octave above);
//     its frequency is refined from its first six harmonics' peaks (a parabola through each peak's log bins, each
//     harmonic's estimate f_h / h weighed by its size), and its harmonics are cut out of the spectrum (x 0.15) so the
//     next search finds the next note, not this one's overtones.
//   A note is kept if it scores at least Tuning::keepRatio of the first one (or onSeriesRatio, on a found note's series)
//   and clearly over the window's noise floor (realK times the median score), with at least realMin real harmonics.
//
// WHAT THE PEDAL SINGS (LeadPicker)
//   The song's choir (Skin on Our Teeth, both games' vocals stems, measured 2026-12-02) sings ONE note at a time, its
//   voices in unison, never a chord. So the picker follows notes as tracks (matched frame to frame within 0.7 of a
//   semitone; a pluck of the same note again restarts it) and names one LEAD: the highest note of the newest pluck or
//   strum (notes that start within 43 ms of each other count as one strum). The lead stays until a newer pluck; when its
//   string dies the lead is let go (the choir releases on its last pitch). "Every note" mode hands over every live track.
//   Four rules keep a strum's own overtones and late-found strings from stealing the lead (each found on his takes,
//   tools/choirleadtest.cpp `notes` / `ears`, 2026-12-02):
//     a note born 12, 19 or 24 semitones over a live note is its OVERTONE, and may only take the lead by a pluck;
//     a LOWER note found within lowerAfterFrames (117 ms) of the lead's own start is the same strum, found late: no;
//     a newer note takes over only if it is louder than strongerX (2x) the lead's peak while the lead rings, 1x once it
//     has died; except a note an octave, a twelfth or two octaves UNDER the lead (the lead was its overtone);
//     the lead is let go after leadHoldFrames (6 frames, 32 ms) of silence, other tracks after holdFrames;
//     and only an attack's STRONG notes (strongFrac, half its loudest) may lead: on his banjo take a weak first guess
//     (a slide's start) took the lead from the strings that sounded.
#include <Accelerate/Accelerate.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "../../FrostSuite/kit/biquad.hpp"   // frost::Biquad: the suite's one biquad (SUITE.md rule 1)

namespace choirlead {

struct Heard { float hz = 0, level = 0; };

// Every choice the ears make, in one place, so the test can sweep them against his own notes and the chord checks
// (choirleadtest sweep). The defaults are the measured winners; the plugin uses the defaults.
struct Tuning {
    bool medianFloor = true;       // the noise floor is the spectrum's median (else its mean: a strum's top notes drown)
    int steps = 3;                 // candidates per semitone
    float tol = 0.012f;            // each harmonic's net: +- this fraction of h f
    bool smoothCancel = true;      // cancel a found note by spectral smoothness (else cut its harmonics to 15%)
    float keepRatio = 0.6f;        // a further note must score this share of the first
    float onSeriesRatio = 0.6f;    // ... or this share, if it sits on a found note's harmonic series
    int realMin = 3;               // harmonics clearly over the floor a string must show (a body thump shows one or two)
    float realK = 4.f;             // "clearly over": this many times the floor
    bool subOctave = true;         // test the octave below by its odd harmonics
    bool longAttack = true;        // attacks over 21 ms against the 64 ms before, within 20 dB of the last second's loudest
    // the picker
    int pluckFrames = 30;          // a note first heard this many frames after an attack was plucked
    int strumFrames = 8;           // notes born this close together are one strum
    int holdFrames = 6;            // a note unheard this long has died
    int lowerAfterFrames = 22;     // a LOWER new note takes a ringing lead only this long after it (an up-strum, a
                                   // string heard late, stays on the chord's top); a higher one takes it at once
    float strongFrac = 0.5f;        // a note of the newest attack may lead only at this share (-6 dB) of its loudest note
                                   // (his banjo: 31% -> 23% of sung time off his three loudest classes, with Song's range; 0, 0.35, 0.5, 0.7 swept)
    float strongerX = 2.0f;        // ... unless it is this many times the lead's pluck (the lead was a stray first guess)
    int leadHoldFrames = 6;        // ... but the lead, this long (a top note can drop out of one window under a chord)
    bool octaveContinue = false;   // a note an octave/12th above a ringing one is its harmonic; an octave below, its fundamental
    bool deadNeedsPluck = true;    // once the lead has died only a pluck starts the choir again
    float legatoPluckFrac = 0.25f; // a takeover without an attack needs this share of the old lead's pluck
};   // one note in the newest window: its pitch and its harmonics' amplitude (1 = full scale)

class NoteTracker {
public:
    static constexpr int kN = 2048, kLog2N = 11, kHop = 128, kMaxNotes = 4;
    static constexpr int kLoMidi = 36, kHiMidi = 93;          // C2 65 Hz .. A6 1760 Hz: a guitar's low E to a banjo's top frets
    static constexpr int kMaxSteps = 3, kMaxCands = (kHiMidi - kLoMidi) * kMaxSteps + 1;
    Tuning tune;                                               // set before prepare()

    ~NoteTracker() { if (fft) vDSP_destroy_fftsetup(fft); }
    void prepare(double sampleRate) {
        sr = sampleRate;
        D = std::max(1, (int)std::lround(sampleRate / 24000.0));
        rate = sampleRate / D;
        bin = rate / kN;
        const double fc = std::min(9500.0, 0.4 * rate);
        aa1.lowpass(fc, 0.5411961, sampleRate); aa2.lowpass(fc, 1.3065630, sampleRate);   // 4th-order Butterworth
        if (!fft) fft = vDSP_create_fftsetup(kLog2N, FFT_RADIX2);
        ring.assign(kN, 0.f); win.assign(kN, 0.f); frame.assign(kN, 0.f);
        re.assign(kN / 2, 0.f); im.assign(kN / 2, 0.f); mag.assign(kN / 2, 0.f); s.assign(kN / 2, 0.f); scratch.assign(kN / 2, 0.f);
        for (int i = 0; i < kN; i++) win[i] = (float)(0.5 - 0.5 * std::cos(2 * M_PI * i / kN));
        hiBin = std::min(kN / 2 - 2, (int)(5000.0 / bin));
        loudFall = std::pow(10.0, -6.0 * (kHop / rate));             // energy falls 60 dB per second
        steps = std::clamp(tune.steps, 1, kMaxSteps); cands = (kHiMidi - kLoMidi) * steps + 1;
        for (int c = 0; c < cands; c++) candHz[c] = 440.0 * std::exp2((kLoMidi + (double)c / steps - 69) / 12.0);
        reset();
    }
    void reset() {
        aa1.reset(); aa2.reset();
        std::fill(ring.begin(), ring.end(), 0.f);
        w = 0; dc = 0; sinceHop = 0; frames = 0; count = 0; hopE = 0; loudEnv = 0; attackNow = false; lastAttack = 0;
        for (double &v : hopHist) v = 0;
    }
    // audio thread: feed n samples. Returns true if a new window was analysed during them (read notes()/count then).
    // To read every window, feed one hop at a time or use hopsIn(): the engine feeds sample by sample.
    bool push(float x) {
        double y = aa2.run(aa1.run((double)x));
        if (++dc < D) return false;
        dc = 0;
        ring[w] = (float)y; w = (w + 1) & (kN - 1); hopE += y * y;
        if (++sinceHop < kHop) return false;
        // an ATTACK: the newest 21 ms (4 hops: a whole cycle of the lowest string) is 6 dB or more over the quietest
        // 21 ms of the 64 ms before it. A pluck jumps; a string waking in sympathy grows slowly; a steady low note's
        // 5 ms slices wobble with its phase, which is why one slice is not enough.
        for (int i = kHopHist - 1; i > 0; i--) hopHist[i] = hopHist[i - 1];
        hopHist[0] = hopE / kHop; hopE = 0;
        const double now4 = hopHist[0] + hopHist[1] + hopHist[2] + hopHist[3];
        double lo = 1e30; for (int i = 4; i + 3 < kHopHist; i++) lo = std::min(lo, hopHist[i] + hopHist[i + 1] + hopHist[i + 2] + hopHist[i + 3]);
        loudEnv = std::max(now4, loudEnv * loudFall);                // the last second's loudest 21 ms, falling 60 dB a second
        if (tune.longAttack) attackNow = now4 > 4 * 1e-6 * 4 && now4 >= 4.0 * lo && now4 > 0.01 * loudEnv;
        else { double lo1 = 1e30; for (int i = 1; i < 7; i++) lo1 = std::min(lo1, hopHist[i]); attackNow = hopHist[0] > 1e-6 && hopHist[0] >= 4.0 * lo1; }
        if (attackNow) lastAttack = frames + 1;
        sinceHop = 0; analyse(); return true;
    }
    int samplesPerFrame() const { return kHop * D; }
    double frameSeconds() const { return kHop / rate; }
    uint64_t frameCount() const { return frames; }
    int noteCount() const { return count; }
    const Heard &note(int i) const { return heard[i]; }
    float windowDb() const { return winDb; }
    uint64_t lastAttackFrame() const { return lastAttack; }   // the frame of the newest attack (0: none yet)

private:
    void analyse() {
        frames++;
        // the newest kN kept samples, oldest first, windowed
        double e = 0;
        for (int i = 0; i < kN; i++) { float v = ring[(w + i) & (kN - 1)]; e += (double)v * v; frame[i] = v * win[i]; }
        winDb = (float)(10 * std::log10(e / kN + 1e-24));
        count = 0;
        if (winDb < -66) return;                                // silence (or a string well gone)
        DSPSplitComplex z = {re.data(), im.data()};
        vDSP_ctoz(reinterpret_cast<const DSPComplex *>(frame.data()), 2, &z, 1, kN / 2);
        vDSP_fft_zrip(fft, &z, 1, kLog2N, FFT_FORWARD);
        // vDSP's forward real FFT is 2x the plain DFT; a Hann window keeps half: a sine of amplitude A peaks at A N / 2
        const float k = 1.0f / kN;   // -> A/2 per bin at the peak
        re[0] = 0; im[0] = 0;
        for (int i = 0; i < kN / 2; i++) { float m = std::sqrt(re[i] * re[i] + im[i] * im[i]) * k; mag[i] = m; s[i] = std::sqrt(m); }
        // the noise floor: the MEDIAN of the square-rooted spectrum 60 Hz .. 5 kHz (a mean is lifted by the harmonics
        // themselves, so in a strum the top notes looked like noise)
        const int b0 = std::max(1, (int)(60 / bin));
        double fl;
        if (tune.medianFloor) {
            std::copy(s.begin() + b0, s.begin() + hiBin, scratch.begin());
            std::nth_element(scratch.begin(), scratch.begin() + (hiBin - b0) / 2, scratch.begin() + (hiBin - b0));
            fl = std::max(1e-6f, scratch[(hiBin - b0) / 2]);
        } else { fl = 0; for (int i = b0; i < hiBin; i++) fl += s[i]; fl = std::max(1e-6, fl / std::max(1, hiBin - b0)); }
        float first = 0; int misses = 0;
        for (int n = 0; n < kMaxNotes; n++) {
            int best = -1; float bv = 0;
            for (int c = 0; c < cands; c++) { float v = salience(candHz[c]); if (v > bv) { bv = v; best = c; } }
            if (best < 0) break;
            double f = candHz[best];
            // octave checks. Below: if the octave under it has its own odd harmonics (f/2, 3f/2, 5f/2), the string is
            // really that one and this is its 2nd harmonic (a fading note's weak fundamental makes this the usual error).
            // Above: a note whose odd harmonics are missing is really the octave above.
            if (tune.subOctave && best >= 12 * steps) {
                const double g = f / 2; float odd = 0, even = 0;
                for (int h = 1; h <= 6 && h * g < 5000; h++) (h & 1 ? odd : even) += peakAt(h * g);
                int oddReal = 0; for (int h = 1; h <= 5; h += 2) oddReal += peakAt(h * g) > 4.0f * (float)fl;
                if (odd > 0.5f * even && oddReal >= 2) { f = g; bv = salience(f); }
            }
            if (f == candHz[best] && best + 12 * steps < cands) {
                float odd = 0, even = 0;
                for (int h = 1; h <= 6 && h * f < 5000; h++) (h & 1 ? odd : even) += peakAt(h * f);
                if (odd < 0.35f * even && salience(2 * f) > 0.6f * bv) { f *= 2; bv = salience(f); }
            }
            float wsum = 0; int real = 0;
            for (int h = 1; h * f < 5000 && h <= 12; h++) { wsum += weight(f, h); real += h <= 8 && peakAt(h * f) > tune.realK * (float)fl; }
#ifdef CHOIRLEAD_DEBUG
            if (frames == 30) printf("  try %d: f %.2f score %.4f (first %.4f) floor*w %.4f real %d\n", n, f, bv, first, 2.2f * (float)fl * wsum, real);
#endif
            if (bv < 2.2f * (float)fl * wsum) break;               // not clearly over the noise
            if (real < tune.realMin) { cut(f); n--; if (++misses > 3) break; continue; }   // one or two peaks is the body's thump, not a string
            if (n == 0) first = bv;
            else {
                // on another found note's harmonic series (an octave, a 12th...) it is more likely that note's leftover:
                // it must score 0.6 of the first, not 0.3
                bool onSeries = false;
                for (int j = 0; j < count && !onSeries; j++) { double r = f / heard[j].hz, k = std::round(r); onSeries = k >= 2 && std::fabs(r / k - 1) < 0.012; }
                if (bv < (onSeries ? tune.onSeriesRatio : tune.keepRatio) * first) { if (onSeries) { cut(f); n--; if (++misses > 3) break; continue; } break; }
            }
            // refine from the first six harmonics, measure, and cancel them. Cancel by SPECTRAL SMOOTHNESS (Klapuri 2003):
            // each harmonic is only taken down by what a smooth series predicts (the smaller of it and the mean of it and
            // its two neighbours), so a partial this note shares with another (A2's 5th = C#4's 2nd) keeps the excess.
            double num = 0, den = 0, amp2 = 0;
            int nh = 0, kbs[12]; float ah[12];
            for (int h = 1; h <= 12 && h * f < 5000; h++) { kbs[nh] = peakBin(h * f); ah[nh] = s[kbs[nh]]; nh++; }
            for (int j = 0; j < nh; j++) {
                const int h = j + 1, kb = kbs[j]; if (kb < 2) continue;
                float a = mag[kb];
                if (h <= 6 && a > 0) {
                    double y0 = std::log(mag[kb - 1] + 1e-12), y1 = std::log(a + 1e-12), y2 = std::log(mag[kb + 1] + 1e-12);
                    double dd = y0 - 2 * y1 + y2, off = dd < 0 ? 0.5 * (y0 - y2) / dd : 0;
                    off = std::clamp(off, -0.5, 0.5);
                    num += a * ((kb + off) * bin / h); den += a;
                }
                float nb = ah[j], cnt = 1; if (j > 0) { nb += ah[j - 1]; cnt++; } if (j + 1 < nh) { nb += ah[j + 1]; cnt++; }
                const float smooth = std::min(ah[j], nb / cnt), r = !tune.smoothCancel ? 1.f : ah[j] > 0 ? smooth / ah[j] : 0;
                const float ownA = 2.0f * a * r;                    // this note's own share of the harmonic's amplitude
                amp2 += (double)ownA * ownA;
                const float keep = 1.f - 0.85f * r;
                for (int q = std::max(1, kb - 2); q <= std::min(kN / 2 - 1, kb + 2); q++) s[q] *= keep;
            }
            if (den <= 0) break;
            heard[count].hz = (float)(num / den);
            heard[count].level = (float)std::sqrt(amp2);
            count++;
        }
    }
    void cut(double f) {                                             // take a non-note's peaks out so the search moves on
        for (int h = 1; h <= 12 && h * f < 5000; h++) { int kb = peakBin(h * f); for (int j = std::max(1, kb - 2); j <= std::min(kN / 2 - 1, kb + 2); j++) s[j] *= 0.15f; }
    }
    static float weight(double f, int h) { return (float)((f + 27.0) / (h * f + 320.0)); }
    int peakBin(double hz) const {                                  // the biggest bin within +-1.2% of hz (at least +-1 bin)
        double c = hz / bin; int lo = (int)std::floor(c * (1 - tune.tol)), hi = (int)std::ceil(c * (1 + tune.tol));
        lo = std::max(1, std::min(lo, (int)c - 1)); hi = std::min(kN / 2 - 2, std::max(hi, (int)c + 1));
        int kb = lo; float m = s[lo];
        for (int j = lo + 1; j <= hi; j++) if (s[j] > m) { m = s[j]; kb = j; }
        return kb;
    }
    float peakAt(double hz) const { return hz / bin >= kN / 2 - 2 ? 0.f : s[peakBin(hz)]; }
    float salience(double f) const {
        float v = 0;
        for (int h = 1; h <= 12 && h * f < 5000; h++) v += weight(f, h) * peakAt(h * f);
        return v;
    }

    double sr = 48000, rate = 24000, bin = 24000.0 / kN;
    int D = 2, dc = 0, sinceHop = 0, hiBin = 400; unsigned w = 0;
    frost::Biquad aa1, aa2;
    FFTSetup fft = nullptr;
    std::vector<float> ring, win, frame, re, im, mag, s, scratch;
    double candHz[kMaxCands] = {}; int steps = 3, cands = kMaxCands;
    Heard heard[kMaxNotes]; int count = 0; uint64_t frames = 0; float winDb = -120;
    static constexpr int kHopHist = 16;                       // 85 ms of hop energies, newest first
    double hopE = 0, hopHist[kHopHist] = {}, loudEnv = 0, loudFall = 0.99; bool attackNow = false; uint64_t lastAttack = 0;
};

// Notes over time, and the one the choir sings.
class LeadPicker {
public:
    static constexpr int kTracks = 6;
    Tuning tune;
    struct Track {
        bool live = false;
        float midi = 0, hz = 0, level = 0, peak = 0;   // pitch now; level now; the loudest it has been since its pluck
        uint64_t born = 0, seen = 0;                     // frame of its pluck; last frame it was heard
        int hits = 0;                                    // frames it was heard in: a note heard once is not yet a pluck
        bool plucked = false;                            // born within a few frames of an attack (else: a string ringing in sympathy)
        bool overtone = false;                           // born an octave, a 12th or two octaves over a ringing string: maybe its harmonic
    };
    void reset() { for (auto &t : tr) t = Track(); lead = -1; leadHz = 0; leadPeak = 0; leadMidi = 0; leadPeakRec = 0; leadBorn = 0; leadLive = false; onsets = 0; }
    // one analysed window. strumFrames: notes born this close together are one strum (43 ms = 8 frames of 5.3 ms)
    void update(const NoteTracker &nt) {
        const int strumFrames = tune.strumFrames, holdFrames = tune.holdFrames;
        const uint64_t now = nt.frameCount();
        bool used[kTracks] = {};
        float loudest = 0; for (auto &t : tr) if (t.live) loudest = std::max(loudest, t.level);
        for (int i = 0; i < nt.noteCount(); i++) {
            const Heard &h = nt.note(i);
            const float m = 69.f + 12.f * std::log2(h.hz / 440.f);
            int bestT = -1; float bd = 0.7f;
            for (int t = 0; t < kTracks; t++) if (tr[t].live && !used[t]) { float d = std::fabs(tr[t].midi - m); if (d < bd) { bd = d; bestT = t; } }
            if (bestT < 0 && tune.octaveContinue) {
                // an octave, a 12th or two octaves ABOVE a ringing note it was not matched to: that note's own harmonic
                // standing out as its fundamental fades. Same note; keep its pitch. An octave BELOW: the note's real
                // fundamental, heard late (its 2nd harmonic was taken for it at the pluck). Same note; move it down.
                float shift = 0;
                for (int t = 0; t < kTracks && bestT < 0; t++) if (tr[t].live && !used[t]) {
                    const float d = m - tr[t].midi;
                    for (float k : {12.f, 19.f, 24.f, -12.f}) if (std::fabs(d - k) < 0.5f) { bestT = t; shift = k; break; }
                }
                if (bestT >= 0) {
                    Track &t = tr[bestT]; used[bestT] = true; t.seen = now; t.hits++;
                    if (shift < 0) { t.midi = m; t.hz = h.hz; t.level = h.level; t.peak = std::max(t.peak, h.level); }
                    else t.level = std::max(t.level * 0.7f, std::min(h.level, t.level));
                    continue;
                }
            }
            if (bestT >= 0) {
                Track &t = tr[bestT]; used[bestT] = true;
                const bool replucked = h.level > 1.8f * t.level && h.level > 0.25f * t.peak && now - t.born > (uint64_t)strumFrames;
                t.midi += 0.5f * (m - t.midi); t.hz = 440.f * std::exp2((t.midi - 69.f) / 12.f);
                t.level = h.level; t.seen = now; t.hits++;
                if (replucked) { t.born = now; t.peak = h.level; t.plucked = true; onsets++; }
                else t.peak = std::max(t.peak, h.level);
                continue;
            }
            // a new note must be a pluck: over -50 dBFS and within 10 dB of the loudest note ringing (a ghost of the
            // window's leftovers, 30-60 dB under the strings, is not one)
            if (h.level < 0.0032f || h.level < 0.32f * loudest) continue;
            int slot = -1;                                          // a new note: a free track, else the quietest
            for (int t = 0; t < kTracks; t++) if (!tr[t].live) { slot = t; break; }
            if (slot < 0) { float q = 1e9f; for (int t = 0; t < kTracks; t++) if (!used[t] && t != lead && tr[t].level < q) { q = tr[t].level; slot = t; } }
            if (slot < 0) continue;
            Track &t = tr[slot]; used[slot] = true;
            t.live = true; t.midi = m; t.hz = h.hz; t.level = h.level; t.peak = h.level; t.born = now; t.seen = now; t.hits = 1; onsets++;
            t.plucked = nt.lastAttackFrame() > 0 && now <= nt.lastAttackFrame() + (uint64_t)tune.pluckFrames;
            t.overtone = false;
            for (int o = 0; o < kTracks; o++) if (o != slot && tr[o].live)
                for (float k : {12.f, 19.f, 24.f}) if (std::fabs(m - tr[o].midi - k) < 0.5f) t.overtone = true;
        }
        for (int t = 0; t < kTracks; t++)                            // a note not heard for holdFrames, or 40 dB under its pluck, has died
            if (tr[t].live && (now - tr[t].seen > (uint64_t)(t == lead ? tune.leadHoldFrames : holdFrames) || tr[t].level < 0.01f * tr[t].peak)) tr[t].live = false;
        // the lead: the highest note of the newest strum, if it is newer than the lead
        // a note may lead if it was plucked, or if it is louder than a lead still ringing (a hammer-on, a slide onto a
        // new string); a quiet string waking in sympathy may not, and once the lead has died only a pluck starts again
        const float leadNow = lead >= 0 && tr[lead].live ? tr[lead].level : 0.f, leadPluck = lead >= 0 && tr[lead].live ? tr[lead].peak : 0.f;
        auto may = [&](const Track &t) { return t.live && t.hits >= 2 && (t.plucked || (!t.overtone && now - t.born <= (uint64_t)strumFrames && (leadNow > 0 || !tune.deadNeedsPluck) && t.level > 1.5f * leadNow && t.level > tune.legatoPluckFrac * leadPluck)); };
        uint64_t newest = 0; for (auto &t : tr) if (may(t)) newest = std::max(newest, t.born);
        // only the attack's STRONG notes may lead: a weak note found first (a slide's start, a ghost of the ear) must not
        // take it from the strings that sound (his banjo, 4.6 s: a D#4 at 0.004 led over an A2 at 0.015 and an A4 at 0.013)
        float attackLoudest = 0;
        for (auto &t : tr) if (may(t) && t.born + strumFrames >= newest) attackLoudest = std::max(attackLoudest, t.level);
        int pick = -1;
        for (int t = 0; t < kTracks; t++)
            if (may(tr[t]) && tr[t].born + strumFrames >= newest && tr[t].level >= tune.strongFrac * attackLoudest && (pick < 0 || tr[t].midi > tr[pick].midi)) pick = t;
        // judged against the last lead even after it has died: when a chord's top string dies the choir lets go; it
        // does not fall back to the strum's lower strings
        // (a note an octave, a 12th or two octaves UNDER the lead is the lead's own fundamental, found late: it corrects it)
        bool under = false; for (float k : {12.f, 19.f, 24.f}) if (pick >= 0 && std::fabs(leadMidi - tr[pick].midi - k) < 0.5f) under = true;
        // (and a note over twice the lead's pluck -- once the lead has died, over its pluck at all -- is the real note
        // under a stray first guess, not a quieter string of the chord)
        if (pick >= 0 && lead >= 0 && pick != lead && !under && tr[pick].level < (tr[lead].live ? tune.strongerX : 1.0f) * leadPeakRec) {
            if (tr[pick].born < leadBorn) pick = -1;                                                 // never back to an older strum
            else if (tr[pick].midi < leadMidi && tr[pick].born < leadBorn + (uint64_t)tune.lowerAfterFrames) pick = -1;   // same strum: keep its top
        }
        if (pick >= 0) { if (pick != lead) leadPeakRec = 0; lead = pick; leadBorn = tr[pick].born; leadMidi = tr[pick].midi; }
        if (lead >= 0 && tr[lead].live) leadPeakRec = std::max(leadPeakRec, tr[lead].peak);   // the newest strum's top note always wins
        leadLive = lead >= 0 && tr[lead].live;
        if (leadLive) { leadHz = tr[lead].hz; leadPeak = tr[lead].peak; }
    }
    bool leadIsLive() const { return leadLive; }
    float leadPitch() const { return leadHz; }        // Hz; holds the last pitch after the note dies
    float leadLevel() const { return leadPeak; }      // the lead's pluck: its loudest since it was plucked
    float leadLevelNow() const { return leadLive ? tr[lead].level : 0.f; }   // ... and now, as it fades
    const Track &track(int i) const { return tr[i]; }
    int leadIndex() const { return lead; }
    uint64_t onsetCount() const { return onsets; }

private:
    Track tr[kTracks];
    int lead = -1; float leadHz = 0, leadPeak = 0, leadMidi = 0, leadPeakRec = 0; bool leadLive = false; uint64_t onsets = 0, leadBorn = 0;
};

}  // namespace choirlead
