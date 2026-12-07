#pragma once
// FROST: DEEP VOICE -- the whole voice moved down (or up) by a set number of semitones, still his voice: no snapping to
// notes, no key. Pedal shape (FrostSuite/kit/pedal.hpp): its own FL plugin AND the DEEP block of Frost Vocals, one source.
// 2026-12-07 (his "the effects ruin the voice"): it used Frost: Tune's shifter, which reads the voice back slower like a
// tape, so his mouth and throat moved down with the pitch (-5.00 st of envelope at Pitch -5, the same as a tape slowed by
// 3/4): a monster, not him lower. Now it is pitch-synchronous: Tune's detector finds the length of one wave of his voice,
// each wave is cut out (two waves long, under a Hann window) and laid down again one wave per new period, so the waves
// keep their shape (his throat) and only their spacing (the pitch) changes. Where there is no pitch (s, t, breath) the
// waves are laid at the spacing they came in at, which puts the voice back as it was.
// It looks ahead a period and a half of the lowest voice it reads: latency() reports it (23 ms) and FL lines the track up.
// TONE darkens what comes out (a 24 dB high cut from 1.2 kHz at 0, open at 100); MIX blends it with the untouched
// voice, held back the same 23 ms so the two line up.
#include "tune.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace vocaldeep {

enum { kPitch, kTone, kMix, kNumParams };
inline constexpr frost::Param kParams[] = {
    {"Pitch", -12, 12, -5, frost::Unit::Generic},     // semitones; -5 is a fourth down
    {"Tone", 0, 100, 70, frost::Unit::Percent},       // 100 = nothing cut; 0 = everything over 1.2 kHz rolled off
    {"Mix", 0, 100, 100, frost::Unit::Percent},       // 100 = the deep voice only
};
inline constexpr frost::PedalInfo kInfo = {"Deep Voice", "FDep", "DeepVoice", kParams, std::size(kParams), frost::Io::Stereo};

// the high cut TONE sets, in Hz (100 = open: no filter at all)
inline double toneHz(double tone) { return 1200.0 * std::pow(16.0, std::clamp(tone, 0.0, 100.0) / 100.0); }

class Engine {
public:
    void prepare(double sampleRate, int /*maxBlock*/) {
        sr = sampleRate;
        det.prepare(sr); det.setRange(1);
        pMax = sr / vocaltune::kRangeLo[1]; pUnvoiced = 0.005 * sr;
        D = (int)std::ceil(1.625 * pMax + 0.0015 * sr);   // the pulse search looks half a period and an eighth ahead of a cut's centre
        size = 1; while (size < (int)(pMax * 4 + D + 64)) size <<= 1;
        for (auto &b : in) b.assign(size, 0.f);
        for (auto &d : dry) d.assign(D + 1, 0.f);
        reset();
    }
    void reset() {
        det.reset(); det.setRange(1);
        for (auto &b : in) std::fill(b.begin(), b.end(), 0.f);
        for (auto &d : dry) std::fill(d.begin(), d.end(), 0.f);
        w = 0; dw = 0; clock = 0; nextLaunch = 0; sinceVoiced = 1LL << 40; mark = -1; lastMark = -1; lastVoiced = false; nGrains = 0; P = pUnvoiced; voiced = false;
        toneSm = tone; mixSm = mix; designed = -1;
        for (auto &c : lp) for (auto &b : c) b.reset();
    }
    void set(int id, float v) {
        switch (id) {
            case kPitch: pitch = std::clamp((double)std::lround(v), -12.0, 12.0); break;
            case kTone: tone = std::clamp((double)v, 0.0, 100.0); break;
            case kMix: mix = std::clamp(v * 0.01, 0.0, 1.0); break;
        }
    }
    int latency() const { return D; }
    double tail() const { return 0.05; }
    double pitchNow() const { return pitch; }
    void process(float *L, float *R, int n) {
        toneSm += (tone - toneSm) * std::min(1.0, n / (0.02 * sr));   // TONE and MIX glide over ~20 ms
        const bool open = toneSm > 99.5;
        if (!open && std::fabs(toneSm - designed) > 0.05) {
            designed = toneSm; double f = std::min(toneHz(toneSm), 0.45 * sr);
            for (auto &c : lp) { c[0].lowpass(f, 0.5412, sr); c[1].lowpass(f, 1.3066, sr); }   // 4th-order Butterworth
        }
        const double ratio = std::exp2(pitch / 12.0);
        const int mask = size - 1, dsz = D + 1;
        for (int i = 0; i < n; i++) {
            const float l = L[i], r = R[i];
            in[0][w & mask] = l; in[1][w & mask] = r;
            // Tune's detector calls a breathy or bending sung note "no pitch" now and then: keep shifting with the last
            // period it heard until it has heard none for 150 ms, or the note would come through unshifted
            if (det.push(0.5f * (l + r)) && det.last.voiced) { P = std::clamp(sr / det.last.hz, sr / vocaltune::kRangeHi[1], pMax); sinceVoiced = 0; }
            voiced = sinceVoiced < (long long)(kHold * sr); sinceVoiced++;
            if (clock >= nextLaunch) launch(voiced ? P : pUnvoiced, voiced ? ratio : 1.0);
            double yl = 0, yr = 0;
            for (int g = 0; g < nGrains;) {
                Grain &G = grains[g];
                const int k = (int)(clock - G.start);
                if (k >= G.len) { grains[g] = grains[--nGrains]; continue; }
                const double win = G.gain * (0.5 - 0.5 * std::cos(6.283185307179586 * k / G.len));
                const long long at = G.from + k;
                yl += win * in[0][at & mask]; yr += win * in[1][at & mask];
                g++;
            }
            // the untouched voice, D samples ago (the ring holds D+1: the next slot is the oldest)
            dry[0][dw] = l; dry[1][dw] = r; int rd = dw + 1; if (rd >= dsz) rd -= dsz;
            const double dl = dry[0][rd], dr = dry[1][rd]; dw = rd;
            if (!open) { yl = lp[0][1].run(lp[0][0].run(yl)); yr = lp[1][1].run(lp[1][0].run(yr)); }
            mixSm += (mix - mixSm) * (1.0 / (0.02 * sr));
            L[i] = (float)(mixSm * yl + (1 - mixSm) * dl);
            R[i] = (float)(mixSm * yr + (1 - mixSm) * dr);
            w++; clock++;
        }
    }

private:
    struct Grain { long long start = 0, from = 0; int len = 0; double gain = 1; };
    // a new wave goes down now: cut from the input around the wave mark nearest to where the voice should be read
    void launch(double pDet, double ratio) {
        const bool sung = ratio != 1.0;
        double p = sung && lastVoiced ? lastP : pDet;                 // step on from the last wave's own period
        const double target = (double)clock + p - D;                  // input time this wave's centre should come from
        if (mark < 0 || std::fabs(mark - target) > 3 * p) mark = std::floor(target);
        while (mark + 0.5 * p < target) mark += p;                    // wave marks are one period apart: whole waves
        while (mark - 0.5 * p > target) mark -= p;                    //   are skipped (down) or repeated (up)
        // where in its wave the cut is centred matters: a cut between two pulses carries half of each, and the old pitch
        // comes through as strongly as the new one. So at the start of a sung or spoken sound the cut is centred on the
        // wave's pulse (its loudest eighth within half a period), and after that each cut is placed where its wave best
        // matches the last cut's (within a sixth of a period), so every cut sits at the same place in its wave.
        const int mask = size - 1;
        auto sample = [&](long long t) { return (double)(in[0][t & mask] + in[1][t & mask]); };
        const long long latest = clock - 1;
        if (ratio != 1.0) {
            const long long m0 = (long long)std::lround(mark);
            if (!lastVoiced) {
                const int q = std::max(1, (int)std::lround(p / 8)), h = (int)std::lround(0.5 * p);
                const long long lo = m0 - h, hi = std::min(m0 + h, latest - q);
                if (hi > lo) {
                    double run = 0; for (long long t = lo - q; t <= lo + q; t++) run += sample(t) * sample(t);
                    double best = run; long long at = lo;
                    for (long long t = lo + 1; t <= hi; t++) { double u = sample(t + q), v = sample(t - q - 1); run += u * u - v * v; if (run > best) { best = run; at = t; } }
                    if (best > 1e-12) mark = (double)at;
                }
            } else {
                const int h = std::max(1, (int)std::lround(p / 10)), half = (int)std::lround(0.5 * p);
                const long long ref = (long long)std::lround(lastMark);
                double best = -2; long long at = m0;
                for (long long t = m0 - h; t <= m0 + h; t++) {
                    if (t + half > latest) break;
                    double xy = 0, ea = 0, eb = 0;
                    for (int k = -half; k <= half; k++) { double u = sample(ref + k), v = sample(t + k); xy += u * v; ea += u * u; eb += v * v; }
                    double sc = xy / std::sqrt(ea * eb + 1e-18);
                    if (sc > best) { best = sc; at = t; }
                }
                mark = (double)at;
            }
        }
        // the period of THIS wave, measured where it is cut (the detector's reading is ~14 ms older and, on his sung take
        // against pYIN, an octave or a twelfth low about one time in five: a 268 Hz note read as 90 and 135 Hz. Tune does
        // not care, a note an octave off is still in the key, but a cut two periods long keeps the old pitch). Inside a
        // note it follows the last wave's period (fine-tuned within 8%) while that still repeats; at a new note it takes
        // the shortest of the detector's period, its half, third and quarter that repeats within 10% as well as the best.
        if (sung) {
            const long long c = (long long)std::lround(mark);
            const double pMin = sr / vocaltune::kRangeHi[1];
            // every candidate is scored over the same stretch (two of the longest candidate's periods), so the scores
            // compare: scored over two of its OWN periods, a lag of 3P won over P in the middle of a held note
            auto rep = [&](double lag, int L) {
                const int g = (int)std::lround(lag); double xy = 0, ea = 0, eb = 0;
                for (int k = 0; k < L; k++) { const long long t = c + g / 8 - k; double u = sample(t), v = sample(t - g); xy += u * v; ea += u * u; eb += v * v; }
                return xy / std::sqrt(ea * eb + 1e-18);
            };
            auto refine = [&](double around, double &out) {          // the best lag within 8%
                const int L = (int)std::lround(2 * std::min(around * 1.08, pMax)); double bestR = -2; out = around;
                for (int g = std::max((int)std::floor(around * 0.92), (int)pMin); g <= std::min((int)std::ceil(around * 1.08), (int)pMax); g++) {
                    double v = rep(g, L); if (v > bestR) { bestR = v; out = g; }
                }
                return bestR;
            };
            double pr = p, rr = lastVoiced ? refine(lastP, pr) : -2;
            if (rr > 0.4) {                                             // inside a note: follow the last wave's period,
                p = pr;                                                 //   unless a half or a third of it repeats as well
                const int L = (int)std::lround(2 * std::min(pr, pMax));   //   (twice the period repeats too, so a note
                for (int k = 3; k >= 2; k--) if (pr / k >= pMin) {         //   started on it would otherwise keep it)
                    double sub = pr / k, rs = refine(sub, sub);
                    if (rs > 0.6 && rs >= 0.9 * rep(pr, L)) { p = sub; break; }
                }
            }
            else {                                                      // a new note, or the period stopped repeating
                double cand[6]; int nc = 0;
                for (int k = 1; k <= 4; k++) if (pDet / k >= pMin) cand[nc++] = pDet / k;
                if (lastVoiced) cand[nc++] = lastP;                     // the detector's reading can be wrong at every share
                const int L = (int)std::lround(2 * std::min(std::max(pDet, lastVoiced ? lastP : 0.0), pMax));
                double r[6], best = -2; for (int i = 0; i < nc; i++) { r[i] = rep(cand[i], L); best = std::max(best, r[i]); }
                double pick = pDet, shortest = 1e9;
                for (int i = 0; i < nc; i++) if (r[i] > 0.6 && r[i] >= 0.9 * best && cand[i] < shortest) { shortest = cand[i]; pick = cand[i]; }
                double pf = pick; p = refine(pick, pf) > 0.3 ? pf : pick;
            }
        }
        lastMark = mark; lastVoiced = sung; lastP = p;
        const double ps = p / ratio;                                  // the new spacing: the new period
        if (nGrains < kMaxGrains) {
            Grain &G = grains[nGrains++];
            G.len = std::max(4, (int)std::lround(2 * p)); G.start = clock; G.from = (long long)std::lround(mark) - G.len / 2;
            // keep the voice's loudness: fewer waves a second (down) each carry a little more
            G.gain = ratio == 1.0 ? 1.0 : std::clamp(1.15 * std::sqrt(ps / p), 0.5, 1.7);   // 1.15: measured 1.2 dB short on his takes
        }
        nextLaunch = clock + std::max(1LL, (long long)std::lround(ps));
    }
    static constexpr int kStep = 64, kMaxGrains = 12;
    static constexpr double kHold = 0.15;   // 0.04 was tried: no smoother (worst tenth -0.2 against -0.1)
    double sr = 48000, pMax = 640, pUnvoiced = 240, P = 240, mark = -1, lastMark = -1, lastP = 240; int D = 400, size = 1, dw = 0, nGrains = 0; bool voiced = false, lastVoiced = false;
    long long w = 0, clock = 0, nextLaunch = 0, sinceVoiced = 1LL << 40;
    vocaltune::Detector det; std::vector<float> in[2], dry[2]; Grain grains[kMaxGrains];
    frost::Biquad lp[2][2];
    double pitch = -5, tone = 70, mix = 1, toneSm = 70, mixSm = 1, designed = -1;
};

}  // namespace vocaldeep
