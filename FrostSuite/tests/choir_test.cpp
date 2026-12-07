// kit/choir.hpp: the one choir voice (Frost Strings' Skin Choir rows, the choir pedal). Numbers only, nothing is played.
//   clang++ -std=c++17 -O2 -arch arm64 tests/choir_test.cpp -o /tmp/choir_test && /tmp/choir_test
// Failing control: -DCHOIR_CONTROL breaks the test's inputs the way a broken voice would look (the second run is not
// reset, the release is cut to nothing in one sample, the glide is skipped): "renders exactly as a fresh one",
// "quiet() leaves without a click" and "the glide passes through the notes between" must FAIL.
#include "../kit/choir.hpp"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace frost::choir;
static int bad = 0;
static void check(bool ok, const char *what, double v, double w) {
    std::printf("  %s  %s (%.4g, %.4g)\n", ok ? "ok  " : "FAIL", what, v, w); bad += !ok;
}
static double db(double x) { return 20 * std::log10(std::max(1e-12, x)); }

// one run: n samples at hz with the gate held at g, added onto L/R
static void run(Section &s, float hz, float g, std::vector<float> &L, std::vector<float> &R, size_t from, size_t n) {
    std::vector<float> h(n, hz), gate(n, g);
    s.process(h.data(), gate.data(), L.data() + from, R.data() + from, (int)n);
}

int main() {
    const double sr = 48000;
    // 1. reset: a section renders exactly as a fresh one with the same seed
    {
        Section a; a.shape = kMelody; a.prepare(sr, 8, 7);
        std::vector<float> L1(48000), R1(48000), L2(48000), R2(48000);
        run(a, 220, 1, L1, R1, 0, 48000);
#ifndef CHOIR_CONTROL
        a.reset();
#endif
        run(a, 220, 1, L2, R2, 0, 48000);
        double diff = 0; for (size_t i = 0; i < L1.size(); i++) diff = std::max(diff, (double)std::fabs(L1[i] - L2[i]) + std::fabs(R1[i] - R2[i]));
        check(diff == 0, "after reset() it renders exactly as a fresh one (largest difference, 0)", diff, 0);
    }
    // 2. every shape, 1 and 8 singers, low to high: no NaN, nothing near full scale, and a held gate is heard
    {
        double worst = 0, quietest = 1; bool finite = true; const char *qname = ""; float qhz = 0; int qn = 0;
        for (const Shape &sh : {kHeld, kMelody})
            for (int singers : {1, 8})
                for (float hz : {110.0f, 220.0f, 440.0f, 880.0f, 1760.0f}) {
                    Section s; s.shape = sh; s.prepare(sr, singers, 3);
                    std::vector<float> L(48000), R(48000); run(s, hz, 1, L, R, 0, 48000);
                    double pk = 0, rms = 0;
                    for (size_t i = 0; i < L.size(); i++) {
                        finite &= std::isfinite(L[i]) && std::isfinite(R[i]);
                        pk = std::max(pk, (double)std::max(std::fabs(L[i]), std::fabs(R[i])));
                        if (i >= 24000) rms += 0.5 * (L[i] * L[i] + R[i] * R[i]);
                    }
                    worst = std::max(worst, pk);
                    if (std::sqrt(rms / 24000) < quietest) { quietest = std::sqrt(rms / 24000); qname = &sh == &kHeld ? "held" : "melody"; qhz = hz; qn = singers; }
                }
        check(finite, "no NaN or infinity anywhere (1, 1)", finite, 1);
        check(worst < 0.9, "loudest sample of any shape, singers or pitch stays under 0.9 (peak, limit)", worst, 0.9);
        std::printf("        (the quietest: %s, %d singer(s), %.0f Hz)\n", qname, qn, qhz);
        check(db(quietest) > -50, "a held gate is heard at every pitch: the quietest is over -50 dBFS rms (dB, limit)", db(quietest), -50);
    }
    // 3. it ADDS: a closed gate leaves L/R as they were, a fresh section adds nothing
    {
        Section s; s.prepare(sr, 8, 1);
        std::vector<float> L(4800, 0.25f), R(4800, -0.25f); run(s, 220, 0, L, R, 0, 4800);
        double off = 0; for (size_t i = 0; i < L.size(); i++) off = std::max(off, (double)std::fabs(L[i] - 0.25f) + std::fabs(R[i] + 0.25f));
        check(off == 0, "with the gate closed it adds exactly nothing to what is there (largest change, 0)", off, 0);
    }
    // 4. the swell: a gate opened at once reaches 10% to 90% in onMs (the shape's measured 10-90% rise)
    {
        Section s; s.shape = kHeld; s.prepare(sr, 8, 1);
        std::vector<float> L(1), R(1); const float hz = 415.3f, g = 1; double t10 = -1, t90 = -1;
        for (int i = 0; i < 96000; i++) {
            s.process(&hz, &g, L.data(), R.data(), 1);
            if (t10 < 0 && s.levelNow() >= 0.1f) t10 = i / sr;
            if (t90 < 0 && s.levelNow() >= 0.9f) t90 = i / sr;
        }
        const double rise = (t90 - t10) * 1000;
        check(std::fabs(rise - kHeld.onMs) < 0.03 * kHeld.onMs, "the swell's 10-90% rise is the shape's onMs (ms, onMs)", rise, kHeld.onMs);
    }
    // 5. quiet(): gone to -40 dB within 40 ms, and the step between samples is no bigger than while it sang
    {
        Section s; s.shape = kMelody; s.prepare(sr, 8, 5);
        const size_t hold = 24000, tail = 4800; std::vector<float> L(hold + tail), R(hold + tail);
        run(s, 330, 1, L, R, 0, hold);
        auto d2 = [&](size_t i) { return (double)std::max(std::fabs(L[i] - 2 * L[i - 1] + L[i - 2]), std::fabs(R[i] - 2 * R[i - 1] + R[i - 2])); };
        double before = 0; for (size_t i = hold - 4800; i < hold; i++) before = std::max(before, d2(i));
        s.quiet(); run(s, 330, 1, L, R, hold, tail);
#ifdef CHOIR_CONTROL
        for (size_t i = hold + 10; i < L.size(); i++) L[i] = R[i] = 0;   // a release cut in one sample: a click
#endif
        double step = 0; for (size_t i = hold; i < L.size(); i++) step = std::max(step, d2(i));
        double levelAt40 = 0; { Section q; q.shape = kMelody; q.prepare(sr, 8, 5); std::vector<float> a(hold + 1920), b(hold + 1920); run(q, 330, 1, a, b, 0, hold); q.quiet(); run(q, 330, 1, a, b, hold, 1920); levelAt40 = db(q.levelNow()); }
        check(levelAt40 < -40, "quiet(): 40 ms later the level is under -40 dB (dB, limit)", levelAt40, -40);
        check(step <= 1.05 * before, "quiet() leaves without a click: no bend between samples sharper than while singing (quiet, singing)", step, before);
    }
    // 6. the glide: one clean singer jumps 220 -> 330 Hz; it passes through the notes between, and is there after the glide
    {
        Shape clean = kMelody; clean.spreadCents = 0; clean.vibCents = 0; clean.driftCents = 0; clean.breath = 0; clean.underDb = -60;
        clean.width = 0; clean.onMs = 1;
        Section s; s.shape = clean; s.prepare(sr, 1, 1);
        const size_t n = 48000; std::vector<float> L(n), R(n), hz(n), gate(n, 1);
        for (size_t i = 0; i < n; i++) hz[i] = i < 12000 ? 220.0f : 330.0f;
#ifdef CHOIR_CONTROL
        for (size_t i = 12000; i < n; i++) hz[i] = 330.0f; s.reset(); s.prepare(sr, 1, 1);   // no glide: start ON 330
        for (size_t i = 0; i < 12000; i++) hz[i] = 330.0f;
#endif
        s.process(hz.data(), gate.data(), L.data(), R.data(), (int)n);
        // the pitch by autocorrelation: the best lag between 2.5 and 6 ms (167-400 Hz) over a 30 ms window, refined
        auto at = [&](double t) {
            const int c = (int)(t * sr), w = 1440, lo = (int)(sr / 400), hi = (int)(sr / 167);
            double best = -1; int lag = lo; std::vector<double> r(hi + 2, 0);
            for (int k = lo - 1; k <= hi + 1; k++) {
                double a = 0, e1 = 0, e2 = 0;
                for (int i = c - w / 2; i < c + w / 2; i++) { a += L[i] * L[i + k]; e1 += L[i] * L[i]; e2 += L[i + k] * L[i + k]; }
                r[k] = a / std::sqrt(e1 * e2 + 1e-20);
                if (k >= lo && k <= hi && r[k] > best) { best = r[k]; lag = k; }
            }
            const double den = r[lag - 1] - 2 * r[lag] + r[lag + 1];
            const double frac = den != 0 ? 0.5 * (r[lag - 1] - r[lag + 1]) / den : 0;
            return sr / (lag + frac);
        };
        const double before = at(0.2), mid = at(0.25 + clean.glideMs * 0.001 * 0.25), after = at(0.25 + clean.glideMs * 0.001 * 3);
        check(std::fabs(1200 * std::log2(before / 220)) < 15, "before the jump it sings 220 Hz (Hz, 220)", before, 220);
        check(mid > 232 && mid < 318, "the glide passes through the notes between, a quarter of glideMs in (Hz, from 232 to 318)", mid, 275);
        check(std::fabs(1200 * std::log2(after / 330)) < 15, "after three glide times it sings 330 Hz (Hz, 330)", after, 330);
    }
    // 7. the vowel: a sawtooth through Skin against the record's own envelope, 28 bands from 225 Hz to 6.4 kHz (the mean
    //    of the sung line in two Demucs vocal stems, L4D1's song at 11.5-27.5 s and L4D2's at 33.3-46 s, read at the
    //    harmonics in 1/6-octave medians, each 0 dB at its loudest), and the cliff above 1.6 kHz that makes it a vowel
    {
        static const float rec[28][2] = {{225, -23.00f}, {252, -22.10f}, {283, -21.05f}, {318, -19.85f}, {449, -12.55f}, {505, -8.10f},
            {566, -6.50f}, {636, -7.10f}, {714, -13.95f}, {801, -2.55f}, {899, -0.25f}, {1009, -3.70f}, {1133, -7.85f},
            {1271, -1.35f}, {1427, -15.30f}, {1602, -25.50f}, {1798, -40.70f}, {2018, -43.95f}, {2265, -44.00f},
            {2543, -45.85f}, {2854, -38.60f}, {3204, -40.10f}, {3596, -41.60f}, {4036, -36.05f}, {4531, -43.55f},
            {5085, -56.10f}, {5708, -57.30f}, {6407, -58.40f}};
        Formants m; m.prepare(sr); m.set(kVowels[kSkin]);
        double ours[28], top = -1e9;
        for (int i = 0; i < 28; i++) { ours[i] = 20 * std::log10(260.0 / rec[i][0]) + db(m.response(rec[i][0])); top = std::max(top, ours[i]); }
        double e = 0, low = 0; for (int i = 0; i < 28; i++) { const double d = ours[i] - top - rec[i][1]; e += d * d; if (rec[i][0] < 1500) low += d * d; }
        const double rms = std::sqrt(e / 28), rmsLow = std::sqrt(low / 14);
        check(rms < 4, "Skin through a sawtooth is within 4 dB rms of the record's envelope, 28 bands (dB, limit)", rms, 4);
        check(rmsLow < 3, "and within 3 dB rms below 1.5 kHz, where the vowel is (dB, limit)", rmsLow, 3);
        const double cliff = db(m.response(1100)) - db(m.response(1800));
        check(cliff > 20, "the cliff: 1.1 kHz stands over 20 dB above 1.8 kHz, as on the record (dB, limit)", cliff, 20);
        double most = -1e9; for (double hz = 100; hz < 16000; hz *= 1.01) most = std::max(most, db(m.response(hz)));
        check(std::fabs(most) < 0.5, "the vowel is set so its loudest point is 0 dB (dB, 0)", most, 0);
        Formants h; h.prepare(sr); h.set(kVowels[kSkinHeld]); double mostH = -1e9; for (double hz = 100; hz < 16000; hz *= 1.01) mostH = std::max(mostH, db(h.response(hz)));
        check(std::fabs(mostH) < 0.5, "and so is Skin held, the held note's vowel (dB, 0)", mostH, 0);
    }
    // 8. the dry width (the pedal session's finding, 2026-12-02): Section's dry output reads like the song, not anti-phase
    {
        auto readWidth = [&](const Shape &sh, float hz, double &corr, double &sideDb) {
            corr = 0; sideDb = 0;
            for (uint64_t seed : {1, 2, 3, 4}) {
                Section s; s.shape = sh; s.prepare(sr, 8, seed);
                const int n = 4 * 48000; std::vector<float> L(n), R(n); run(s, hz, 1, L, R, 0, n);
                double lr = 0, ll = 0, rr = 0, m2 = 0, s2 = 0;
                for (int i = 24000; i < n; i++) { lr += L[i] * R[i]; ll += L[i] * L[i]; rr += R[i] * R[i];
                    const double m = 0.5 * (L[i] + R[i]), d = 0.5 * (L[i] - R[i]); m2 += m * m; s2 += d * d; }
                corr += lr / std::sqrt(ll * rr) / 4; sideDb += 10 * std::log10(s2 / m2) / 4;
            }
        };
        Shape held = kHeld, mel = kMelody;
#ifdef CHOIR_CONTROL
        held.dryWidth = 4.0f; mel.dryWidth = 4.0f;   // past wall to wall (the choir row's first, ungraded width): anti-phase
#endif
        double c, sd; readWidth(held, 415.3f, c, sd);
        check(c > 0.15 && c < 0.45 && sd > -4.5 && sd < -1, "kHeld dry, G#4: L/R correlation 0.15..0.45, side 1-4.5 dB under mid (the record +0.06 / +0.54 at 27 / 71 s; corr, side dB)", c, sd);
        readWidth(mel, 220.0f, c, sd);
        check(c > 0.18 && c < 0.36 && sd > -3.5 && sd < -1.2, "kMelody dry, A3: L/R correlation 0.18..0.36, side 1.2-3.5 dB under mid (the record 0.25-0.28, -2.2..-2.5; corr, side dB)", c, sd);
    }
    // 10. THE CHOIR'S vowel (Skin held) against the held note's own harmonics: a sawtooth on G#4 through it, h1..h5 against
    //     h2, each within 2.5 dB of the record (medians of six windows, 6-stem vocals at 71 s and the library stem at 27 and
    //     71 s); and a sawtooth through it on every key C3..C6 changes level by at most 3 dB from one key to the next
    {
        const Vowel &v =
#ifndef CHOIR_CONTROL
            kVowels[kSkinHeld];
#else
            kVowels[kSkin];   // the lead line's vowel (narrow peaks, a cliff): wrong for the choir, uneven across keys
#endif
        Formants m; m.prepare(sr); m.set(v);
        // a SECTION singing it (kHeld, six singers, four seatings) read as harms.py read the record: Hann frames as long
        // in time as its 8192 at 44.1 kHz, a quarter hop, power averaged, each harmonic the loudest bin within 3 of it
        const double rec[8] = {-13.5, 0, -11.5, -19, -28, -23, -27.5, -22}; double h[8] = {}, worstLow = 0, worstHigh = 0;
        {
            const int N = 8916, hop = N / 4; const double f0 = 415.3;
            for (int seat = 1; seat <= 4; seat++) {
                Section s; s.shape = kHeld; s.prepare(sr, 6, (uint64_t)seat); s.setVowel(v);
                const int n = 3 * 48000; std::vector<float> L(n), R(n); run(s, (float)f0, 1, L, R, 0, n);
                double P[8][7] = {}; int frames = 0;
                for (int at = 48000; at + N <= n; at += hop, frames++)
                    for (int k = 1; k <= 8; k++) for (int b = -3; b <= 3; b++) {
                        const int bin = (int)std::lround(k * f0 * N / sr) + b; double re = 0, im = 0;
                        for (int i = 0; i < N; i++) {
                            const double w = 0.5 - 0.5 * std::cos(2 * M_PI * i / N), x = w * 0.5 * (L[at + i] + R[at + i]);
                            re += x * std::cos(2 * M_PI * bin * i / N); im -= x * std::sin(2 * M_PI * bin * i / N);
                        }
                        P[k - 1][b + 3] += re * re + im * im;
                    }
                double hk[8];
                for (int k = 0; k < 8; k++) { double most = 0; for (int b = 0; b < 7; b++) most = std::max(most, P[k][b]); hk[k] = 10 * std::log10(most / frames + 1e-30); }
                for (int k = 0; k < 8; k++) h[k] += (hk[k] - hk[1]) / 4;
            }
        }
        for (int k = 0; k < 5; k++) worstLow = std::max(worstLow, std::fabs(h[k] - rec[k]));
        for (int k = 5; k < 8; k++) worstHigh = std::max(worstHigh, std::fabs(h[k] - rec[k]));
        printf("        a section on G#4 reads h1..h8: %+.1f %+.1f %+.1f %+.1f %+.1f %+.1f %+.1f %+.1f (the record -13.5 0 -11.5 -19 -28 -23 -27.5 -22)\n", h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7]);
        check(worstLow < 2.5 && worstHigh < 4.5, "Skin held, six singers on G#4 read as the record was: h1..h5 within 2.5 dB of it, h6..h8 within 4.5 (worst low, worst high)", worstLow, worstHigh);
        double last = 0, step = 0; int at = 0;
        for (int key = 48; key <= 84; key++) {
            const double f0 = 440 * std::pow(2.0, (key - 69) / 12.0); double p = 0;
            for (int k = 1; k * f0 < 16000; k++) p += std::pow(m.response(k * f0) / k, 2);
            const double lv = 10 * std::log10(p);
            if (key > 48 && std::fabs(lv - last) > step) { step = std::fabs(lv - last); at = key; }
            last = lv;
        }
        check(step <= 3, "Skin held: a sawtooth's level moves at most 3 dB from one key to the next, C3..C6 (worst dB, at key)", step, at);
    }
    // 9. the vibrato's delay holds back EVERY note, not only the first after reset (the pedal session's finding)
    {
        Shape clean = kMelody; clean.spreadCents = 0; clean.driftCents = 0; clean.breath = 0; clean.dryWidth = 0;
        clean.vibCents = 40; clean.vibDelayMs = 250; clean.onMs = 1; clean.offMs = 1;
        Section s; s.shape = clean; s.prepare(sr, 1, 1);
        const int n = 48000 * 3; std::vector<float> L(n), R(n), hz(n, 220.0f), gate(n, 1);
#ifndef CHOIR_CONTROL
        for (int i = 48000; i < 72000; i++) gate[i] = 0;   // let go at 1 s, a new note at 1.5 s
#else
        for (int i = 48000; i < 72000; i++) gate[i] = 0.5f;   // the old behaviour's look: the gate never closes, no new note
#endif
        s.process(hz.data(), gate.data(), L.data(), R.data(), n);
        auto cents = [&](double t) {   // autocorrelation pitch over 25 ms, against 220 Hz
            const int c = (int)(t * sr), w = 1200, lo = (int)(sr / 260), hi = (int)(sr / 185);
            double best = -1; int lag = lo; std::vector<double> r(hi + 2, 0);
            for (int k = lo - 1; k <= hi + 1; k++) {
                double a = 0, e1 = 0, e2 = 0;
                for (int i = c - w / 2; i < c + w / 2; i++) { a += L[i] * L[i + k]; e1 += L[i] * L[i]; e2 += L[i + k] * L[i + k]; }
                r[k] = a / std::sqrt(e1 * e2 + 1e-20); if (k >= lo && k <= hi && r[k] > best) { best = r[k]; lag = k; }
            }
            const double den = r[lag - 1] - 2 * r[lag] + r[lag + 1], frac = den != 0 ? 0.5 * (r[lag - 1] - r[lag + 1]) / den : 0;
            return 1200 * std::log2(sr / (lag + frac) / 220);
        };
        double early = 0, late = 0;
        for (double t = 1.52; t < 1.70; t += 0.01) early = std::max(early, std::fabs(cents(t)));   // the second note's first 200 ms
        for (double t = 2.10; t < 2.60; t += 0.01) late = std::max(late, std::fabs(cents(t)));    // and later, past the delay
        check(early < 8 && late > 25, "a new note waits vibDelayMs for its vibrato again (cents swing in its first 200 ms, after 600 ms)", early, late);
    }
    std::printf("%s\n", bad ? "FAILED" : "ok");
    return bad ? 1 : 0;
}
