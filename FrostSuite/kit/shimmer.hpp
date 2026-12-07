#pragma once
// FROST SUITE: the one SHIMMER -- a big hall whose tail climbs an octave as it rings. Header-only C++17, no Apple code.
//
// Born inside Frost Chip (its MAGIC > SHIMMER control, FrostChip/src/chip.hpp), moved here 2026-12-02 by the choir
// pedal's session (PedalCircuits/src/choirlead.hpp) so both run the SAME shimmer (SUITE.md rule 1). Frost Chip calls it
// with its old numbers and renders byte for byte as before (render_all of every factory sound, and every 9th sound
// with SHIMMER 100 for 6 s, compared as raw floats; control: a hall 1% longer differs).
//
// The parts, in order:
//   four smearing all-passes (4.7, 3.6, 12.7, 9.3 ms, g 0.62) turn an attack into a cloud;
//   an 8-path feedback hall (59-128 ms paths, no two in step, a Hadamard mix, each path's highs dying sooner than its
//   lows), its decay set by rt60;
//   the octave above, IN the hall's feedback: two read heads glide through the last 50 ms at double speed, each faded
//   in and out so they never click, half a sweep apart (their fades always add up to one); only 190 Hz .. 2.7 kHz
//   climbs, so nothing low can feed itself, and what climbs is gently held back (x / (1 + |x|)), so it never runs away.
//   `climb` is how much of that octave goes back into the hall (Frost Chip: 0.3).
//
//   frost::Shimmer s; s.prepare(fs);            // allocates; rt60 4.2 s, climb 0.3 unless given
//   s.run(in, wl, wr);                          // one sample: in mono, out the hall's two sides (add them to the sound)
//   s.clear();                                  // silence, as fresh
//   s.energy()                                  // the hall's last |taps| sum: under 1e-7 means it has died
#include <cmath>
#include <cstddef>
#include <vector>

namespace frost {

class Shimmer {
public:
    void prepare(double sampleRate, double rt60 = 4.2, double climb = 0.3) {
        fs = sampleRate; climbBack = climb;
        static const double kF[8] = {0.0593, 0.0671, 0.0757, 0.0859, 0.0958, 0.1074, 0.1173, 0.1275};   // seconds, no two in step
        for (int i = 0; i < 8; i++) { fdnLen[i] = (int)(kF[i] * fs); fdn[i].assign((size_t)fdnLen[i] + 2, 0.0f); }
        setDecay(rt60);
        static const double kD[4] = {0.0047, 0.0036, 0.0127, 0.0093};
        for (int i = 0; i < 4; i++) { difLen[i] = (int)(kD[i] * fs); dif[i].assign((size_t)difLen[i] + 2, 0.0f); }
        shf.assign(8192, 0.0f);
        clear();
    }
    // the hall's decay (seconds to -60 dB); cheap, any time
    void setDecay(double rt60) {
        static const double kF[8] = {0.0593, 0.0671, 0.0757, 0.0859, 0.0958, 0.1074, 0.1173, 0.1275};
        for (int i = 0; i < 8; i++) fdnG[i] = std::pow(10.0, -3.0 * kF[i] / rt60);
    }
    void setClimb(double climb) { climbBack = climb; }
    void clear() {
        for (int i = 0; i < 8; i++) { std::fill(fdn[i].begin(), fdn[i].end(), 0.0f); fdnW[i] = 0; fdnLp[i] = 0; }
        for (int i = 0; i < 4; i++) { std::fill(dif[i].begin(), dif[i].end(), 0.0f); difW[i] = 0; }
        std::fill(shf.begin(), shf.end(), 0.0f); shfW = 0; shfPh = 0; shfLp = 0; shfHp = 0; shfBack = 0; e = 0;
    }
    double energy() const { return e; }

    void run(double x, double &wl, double &wr) {
        double in = x + climbBack * shfBack;
        for (int i = 0; i < 4; i++) {                    // smear the attack into a cloud
            const size_t n = dif[i].size(); double d = dif[i][(difW[i] + n - difLen[i]) % n], v = in + 0.62 * d;
            dif[i][difW[i]] = (float)v; difW[i] = (difW[i] + 1) % n; in = d - 0.62 * v;
        }
        double o[8]; e = 0;
        for (int i = 0; i < 8; i++) { const size_t n = fdn[i].size(); o[i] = fdn[i][(fdnW[i] + n - fdnLen[i]) % n]; }
        double h[8]; for (int i = 0; i < 8; i++) h[i] = o[i];
        for (int s = 1; s < 8; s <<= 1) for (int i = 0; i < 8; i++) if (!(i & s)) { double a = h[i], b = h[i + s]; h[i] = a + b; h[i + s] = a - b; }
        for (int i = 0; i < 8; i++) {
            double fb = h[i] * 0.35355339059327373 * fdnG[i];
            fdnLp[i] += (fb - fdnLp[i]) * 0.55;               // the highs die sooner than the lows
            const size_t n = fdn[i].size(); fdn[i][fdnW[i]] = (float)(fdnLp[i] + in * ((i * 5 + 1) % 3 == 0 ? -0.5 : 0.5)); fdnW[i] = (fdnW[i] + 1) % n;
            e += std::fabs(o[i]);
        }
        wl = o[0] - o[2] + o[4] - o[6] + 0.5 * (o[1] + o[5]); wr = o[1] - o[3] + o[5] - o[7] + 0.5 * (o[2] + o[6]);
        // the octave above (see the top of this file)
        double mono = 0.25 * (o[0] + o[1] + o[2] + o[3] + o[4] + o[5] + o[6] + o[7]);
        shfHp += (mono - shfHp) * 0.025; shfLp += (mono - shfHp - shfLp) * 0.35; shf[shfW] = (float)shfLp;   // only 190 Hz .. 2.7 kHz climbs
        const double W = 0.05 * fs; shfPh += 1.0 / W; shfPh -= std::floor(shfPh);
        double up = 0; for (int k = 0; k < 2; k++) { double ph = shfPh + 0.5 * k; ph -= std::floor(ph); double d = 2 + W * (1 - ph), w = std::sin(kPi * ph); up += w * w * tap(shf, shfW, d); }
        shfW = (shfW + 1) % shf.size();
        shfBack = up / (1 + std::fabs(up));               // gently held back, so the climb can never run away
    }

private:
    static constexpr double kPi = 3.14159265358979323846;
    static double tap(const std::vector<float> &b, size_t w, double d) {      // read d samples back, smoothly between samples
        const size_t n = b.size(); double fi = std::floor(d), fr = d - fi; size_t i0 = (w + n - (size_t)fi) % n, i1 = (i0 + n - 1) % n;
        return b[i0] + fr * (b[i1] - b[i0]);
    }
    double fs = 48000, climbBack = 0.3, e = 0;
    std::vector<float> fdn[8]; int fdnLen[8] = {}; size_t fdnW[8] = {}; double fdnLp[8] = {}, fdnG[8] = {};
    std::vector<float> dif[4]; int difLen[4] = {}; size_t difW[4] = {};
    std::vector<float> shf; size_t shfW = 0; double shfPh = 0, shfLp = 0, shfHp = 0, shfBack = 0;
};

}  // namespace frost
