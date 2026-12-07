// FROST GUITAR 808 offline: checks of the pedal on known notes and on HIS own guitar one-shots, and renders of his takes
// through it. Nothing is played aloud. The 808's pitch is read OFF THE RENDERED AUDIO by Frost Tuner's YIN (a second,
// differently built ear), never off the engine's own numbers.
//   clang++ -std=c++17 -O2 -arch arm64 -framework Accelerate -o build/guitar808test tools/guitar808test.cpp
//   build/guitar808test check                    every check below, each with a control that must fail
//   build/guitar808test notes "<folder of note folders>"   his labelled one-shots: hit time, the 808's note, how soon
//   build/guitar808test render in.wav out.wav [Knob=value ...]   a take through the pedal (24-bit stereo), knobs by name
//   build/guitar808test lines "<folder of note folders>"   bass lines laid from his LOW one-shots at known times (150-300 ms
//                                                apart, one strength at a time, the string stopped or left ringing): how
//                                                many picks hit exactly once. Fails under its floor (see FLOOR there)
//   build/guitar808test takes a.wav b.wav ...    his FULL takes against Frost Sampler's pluck cutter (another ear: 10 ms
//                                                loudness jumps, 150 ms apart): plucks on time, late, missed; loud picks
//                                                whose 808 is 15 dB+ under the guitar; extra hits. Fails a take on any of
//                                                its three lines (at takes() itself; the 2026-12-03 reviews)
//   build/guitar808test sounds a.wav b.wav ... [Bar=5.5] [Fit=1] [Secs=0]   every 808 on his same takes, whole: how loud each hits
//                                                and its loudness over the take, within Bar LU; no peak over Ceil. Fit=1 on a
//                                                -DG808_NO_TRIM build prints the kSoundTrimDb table (control: that build fails)
//   build/guitar808test names                    the Sound choice's list, numbered from 0, each with its LOOK AT ME shelf
//   build/guitar808test trace in.wav             frame by frame: hits, the 808's note, the ear's tracks
#include "../src/guitar808.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include "../../FrostTuner/src/frost_tuner.hpp"
#include "../../FrostSampler/src/cutter.hpp"
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <map>
#include <string>
#include <vector>

using namespace guitar808;

static int failures = 0;
static void check(const char *what, bool ok, const std::string &got) { printf("%-92s %s  %s\n", what, ok ? "ok  " : "FAIL", got.c_str()); if (!ok) failures++; }
static std::string fmt(const char *f, ...) { char b[320]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
static int noteNumber(const std::string &name) {                  // "A#2" -> 46
    static const char *N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    for (int pc = 11; pc >= 0; pc--) { size_t l = strlen(N[pc]); if (name.compare(0, l, N[pc]) == 0 && name.size() > l && isdigit(name[l])) return 12 * (atoi(name.c_str() + l) + 1) + pc; }
    return -1;
}
static std::vector<std::string> list(const std::string &dir, bool dirs) {
    std::vector<std::string> out; DIR *d = opendir(dir.c_str()); if (!d) return out;
    while (dirent *e = readdir(d)) { if (e->d_name[0] == '.') continue; if ((e->d_type == DT_DIR) == dirs) out.push_back(e->d_name); }
    closedir(d); std::sort(out.begin(), out.end()); return out;
}
static int paramId(const std::string &name) { for (size_t i = 0; i < std::size(kParams); i++) if (name == kParams[i].name) return (int)i; return -1; }

// a plucked string of known pitch (harmonics 1/h, the higher ones dying faster, and a pick click); `bendTo`: the pitch slides there over
// `bendS` from `bendAt` (a slide on the string); `muteAt`: the string is damped there (gone in ~20 ms)
struct Pluck { double hz, at = 0, amp = 0.3, bendTo = 0, bendAt = 0, bendS = 0, muteAt = 1e9; };
static std::vector<float> strings(const std::vector<Pluck> &ps, double rate, double secs) {
    std::vector<float> x((size_t)(secs * rate), 0.f);
    for (const Pluck &p : ps) for (int h = 1; h * p.hz < 0.45 * rate && h <= 24; h++) {
        const double a = p.amp / h, tau = 1.5 / (1 + 0.25 * h); double ph = 0.37 * h;
        for (size_t i = (size_t)(p.at * rate); i < x.size(); i++) {
            const double t = i / rate - p.at;
            double f = p.hz; if (p.bendTo > 0 && t > p.bendAt) f = p.hz * std::pow(p.bendTo / p.hz, std::min(1.0, (t - p.bendAt) / std::max(1e-3, p.bendS)));
            ph += 2 * M_PI * h * f / rate;
            double g = a * std::exp(-t / tau) * std::min(1.0, t / 0.001); if (t + p.at > p.muteAt) g *= std::exp(-(t + p.at - p.muteAt) / 0.005);
            x[i] += (float)(g * std::sin(ph));
        }
        // the pick's click: a 2 ms burst of bright noise at the pick (a plectrum leaving the string), as loud as the string
    }
    for (const Pluck &p : ps) { uint32_t r = (uint32_t)(p.hz * 1000) + 7; double lp = 0;
        for (size_t i = (size_t)(p.at * rate), e = std::min(x.size(), i + (size_t)(0.008 * rate)); i < e; i++) {
            r = r * 1664525u + 1013904223u; const double nz = (r >> 8) / 8388608.0 - 1.0, hp = nz - lp; lp += 0.5 * (nz - lp);
            x[i] += (float)(p.amp * 0.6 * hp * std::exp(-(i / rate - p.at) / 0.002)); } }
    return x;
}

struct Run { std::vector<float> out; std::vector<int> hitAt; std::vector<float> pickDb; double cpu = 0; };
static Run run(const std::vector<float> &x, double rate, const std::map<std::string, float> &knobs = {}, int block = 256) {
    Engine e; e.prepare(rate, 4096);
    for (size_t i = 0; i < std::size(kParams); i++) e.set((int)i, kParams[i].def);
    for (auto &k : knobs) { int id = paramId(k.first); if (id >= 0) e.set(id, k.second); else printf("no knob %s\n", k.first.c_str()); }
    e.reset();   // as the AU does when it starts (Initialize / Reset): the knobs start where they are set
    Run r; r.out = x; int hits = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t at = 0; at < x.size(); at += block) {
        const int n = (int)std::min<size_t>(block, x.size() - at);
        e.process(&r.out[at], &r.out[at], n);
        if (e.hitCount() != hits) { hits = e.hitCount(); r.hitAt.push_back((int)(at + n)); r.pickDb.push_back(e.lastPickDb()); }   // the end of the block it landed in
    }
    r.cpu = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / (x.size() / rate);
    return r;
}
// the 808's pitch off the rendered audio, every 10 ms: MIDI, or -1 where YIN hears no clear pitch
struct Heard { double t, midi; float rms; };
static std::vector<Heard> hear(const std::vector<float> &y, double rate) {
    frosttune::Analyser an; an.prepare(rate); std::vector<Heard> out; const int hop = (int)(0.01 * rate);
    for (size_t at = 0; at + hop <= y.size(); at += hop) {
        an.push(&y[at], nullptr, hop);
        double e = 0; for (int i = 0; i < hop; i++) e += (double)y[at + i] * y[at + i];
        const frosttune::Reading r = an.analyse();
        out.push_back({(double)(at + hop) / rate, r.pitched && r.clarity > 0.8f ? 69 + 12 * std::log2(r.hz / 440.0) : -1, (float)std::sqrt(e / hop)});
    }
    return out;
}
// the share of sounding frames from `from` to `to` (s) whose pitch is `want` (+-0.5 st), and the median pitch there
static double shareOn(const std::vector<Heard> &h, double want, double from, double to, double *median = nullptr, float floor = 0.01f) {
    int n = 0, ok = 0; std::vector<double> m;
    for (const Heard &f : h) if (f.t >= from && f.t <= to && f.rms > floor) { n++; if (f.midi > 0) { m.push_back(f.midi); ok += std::fabs(f.midi - want) < 0.5; } }
    if (median) { std::sort(m.begin(), m.end()); *median = m.empty() ? NAN : m[m.size() / 2]; }
    if (getenv("SHOW")) { printf("    want %.0f %.2f-%.2f s:", want, from, to); for (const Heard &f : h) if (f.t >= from && f.t <= to && f.rms > floor) printf(" %.1f", f.midi); printf("\n"); }
    return n ? (double)ok / n : 0;
}
static double rmsDb(const std::vector<float> &y, double rate, double from, double to) {
    double e = 0; size_t n = 0; for (size_t i = (size_t)(from * rate); i < std::min(y.size(), (size_t)(to * rate)); i++) { e += (double)y[i] * y[i]; n++; }
    return 10 * std::log10(e / std::max<size_t>(1, n) + 1e-20);
}

static int checks() {
    const double rate = 48000;
    check("the default Sound is the Yeern 101 808 (LOOK AT ME's own preset at that place)", std::string(f808::kPresets[kDefaultSound].name) == "YEERN 101", f808::kPresets[kDefaultSound].name);
    check("every Sound choice is named by LOOK AT ME's own list", kParams[kSound].choices[f808::kNumPresets - 1] == f808::kPresets[f808::kNumPresets - 1].name && kParams[kSound].max == f808::kNumPresets - 1, fmt("%d sounds", f808::kNumPresets));
    // 1. a plucked E2 hits ONE 808 on E1
    {   auto x = strings({{82.41, 0.2}}, rate, 2.0); Run r = run(x, rate); auto h = hear(r.out, rate); double med;
        const double share = shareOn(h, 28, 0.35, 1.2, &med);
        check("a plucked low E (E2): one hit, the 808 on E1 (read off the audio)", r.hitAt.size() == 1 && share > 0.9, fmt("%zu hits, %.0f%% of frames on E1, median %.2f", r.hitAt.size(), 100 * share, med));
        const double late = r.hitAt.empty() ? 1e9 : (r.hitAt[0] - 0.2 * rate) / rate * 1000;
        check("... the hit lands within 15 ms of the pick (to the end of its 256-sample block)", late >= 0 && late < 15 + 256 / rate * 1000, fmt("%.1f ms", late));
        check("control: the same E2 is NOT read as F1", shareOn(h, 29, 0.35, 1.2) < 0.05, fmt("%.0f%% on F1", 100 * shareOn(h, 29, 0.35, 1.2)));
        // Octave: 1 down = E1 too for E2; 2 down = E0 (YIN reaches 28 Hz: E0 is 20.6, so check the 1 down only)
        Run r1 = run(x, rate, {{"Octave", 1}}); double s1 = shareOn(hear(r1.out, rate), 28, 0.35, 1.2);
        check("Octave 1 down: E2 plays E1", s1 > 0.9, fmt("%.0f%%", 100 * s1));
    }
    // 2. a strum A2 E3 A3 C#4: the 808 plays its LOWEST note, A1
    {   auto x = strings({{110.0, 0.2}, {164.81, 0.205}, {220.0, 0.21}, {277.18, 0.215}}, rate, 2.0); Run r = run(x, rate); auto h = hear(r.out, rate); double med;
        const double share = shareOn(h, 33, 0.35, 1.2, &med);
        check("a strum A2 E3 A3 C#4: one hit, the 808 on its lowest note folded (A1)", r.hitAt.size() == 1 && share > 0.9, fmt("%zu hits, %.0f%% on A1, median %.2f", r.hitAt.size(), 100 * share, med));
        check("control: not on the top note's class (C#2/C#1)", shareOn(h, 37, 0.35, 1.2) + shareOn(h, 25, 0.35, 1.2) < 0.05, "");
    }
    // 3. a line E2 G2 A2 picked: three hits, the 808 follows; the guess (last note) is corrected under the drop
    {   auto x = strings({{82.41, 0.2, 0.3, 0, 0, 0, 0.65}, {98.0, 0.7, 0.3, 0, 0, 0, 1.15}, {110.0, 1.2}}, rate, 2.2); Run r = run(x, rate); auto h = hear(r.out, rate);
        const double a = shareOn(h, 28, 0.32, 0.62), b = shareOn(h, 31, 0.82, 1.12), c = shareOn(h, 33, 1.32, 2.0);
        check("a line E2 G2 A2, each muted before the next: 3 hits, the 808 on E1 G1 A1", r.hitAt.size() == 3 && a > 0.85 && b > 0.85 && c > 0.85, fmt("%zu hits, %.0f / %.0f / %.0f%%", r.hitAt.size(), 100 * a, 100 * b, 100 * c));
    }
    // 4. the same note picked 8 times: 8 hits, all on the note (the re-pick keeps its note)
    {   std::vector<Pluck> ps; for (int k = 0; k < 8; k++) ps.push_back({82.41, 0.2 + 0.25 * k, 0.3, 0, 0, 0, 0.2 + 0.25 * (k + 1)});   // a re-pick stops the string's last note
        auto x = strings(ps, rate, 2.6); Run r = run(x, rate); auto h = hear(r.out, rate);
        double s = 0; for (int k = 0; k < 8; k++) s += shareOn(h, 28, 0.2 + 0.25 * k + 0.16, 0.2 + 0.25 * k + 0.24) / 8;   // each hit's own drop is the sound (Yeern 101: still +0.4 st at 100-130 ms on the record) and YIN reads ~20 ms late: read after it
        check("E2 picked 8 times, 250 ms apart: 8 hits, the 808 on E1 160-240 ms after each", r.hitAt.size() == 8 && s > 0.85, fmt("%zu hits, %.0f%%", r.hitAt.size(), 100 * s));
    }
    // 5. a slide on the string, A2 up to C3 over 200 ms: the 808 slides with it (Slide Follow), stays (Slide Off)
    {   auto x = strings({{110.0, 0.2, 0.3, 130.81, 0.7, 0.2}}, rate, 2.0); Run r = run(x, rate); auto h = hear(r.out, rate);
        const double before = shareOn(h, 33, 0.35, 0.85), after = shareOn(h, 36, 1.25, 1.7);   // the slide: 0.9-1.1 s
        check("a slide A2 -> C3 on one pick: one hit, the 808 slides A1 -> C2", r.hitAt.size() == 1 && before > 0.85 && after > 0.8, fmt("%zu hits, %.0f%% A1 before, %.0f%% C2 after", r.hitAt.size(), 100 * before, 100 * after));
        Run o = run(x, rate, {{"Slide", 1}}); auto ho = hear(o.out, rate); const double off = shareOn(ho, 36, 1.35, 1.7);
        int glided = 0; for (const Heard &f : ho) if (f.t > 0.95 && f.t < 1.2 && f.midi > 33.6 && f.midi < 35.4) glided++;   // in between A1 and C2
        check("control: Slide Off does not glide, it hits C2 again (2 hits)", o.hitAt.size() == 2 && off > 0.8 && glided == 0, fmt("%zu hits, %.0f%% C2 after, %d frames in between", o.hitAt.size(), 100 * off, glided));
        // Slide time scales the glide onto a hammer-on (a new note with no pick: the 808 glides over a third of it, 30 ms on
        // Yeern 101). A slide ALONG the string is not it: the 808 follows the string's own pitch there (the slide is his)
        auto ham = strings({{110.0, 0.2, 0.3, 130.81, 0.9, 0.004}}, rate, 2.0);
        auto between = [&](float pct, double *landed, size_t *hits) { Run q = run(ham, rate, {{"Slide time", pct}}); auto hq = hear(q.out, rate); int n = 0;
            for (const Heard &f : hq) if (f.t > 0.85 && f.t < 1.6 && f.midi > 33.6 && f.midi < 35.4) n++; *landed = shareOn(hq, 36, 1.45, 1.7); *hits = q.hitAt.size(); return n; };
        double l100, l400; size_t h100, h400; const int b100 = between(0, &l100, &h100), b400 = between(2, &l400, &h400);
        check("a hammer-on A2 -> C3: one hit, the 808 glides A1 -> C2 and lands", h100 == 1 && l100 > 0.8, fmt("%zu hits, %.0f%% C2 after, %d frames between", h100, 100 * l100, b100));
        check("... Slide time +2 (four times): it glides slower (more frames between A1 and C2), still one hit, still lands", h400 == 1 && b400 > b100 && l400 > 0.8, fmt("%d vs %d frames, %.0f%% C2 after", b400, b100, 100 * l400));
    }
    // 6. muting the string stops the 808
    {   auto x = strings({{82.41, 0.2, 0.3, 0, 0, 0, 0.8}}, rate, 2.0); Run r = run(x, rate);
        const double on = rmsDb(r.out, rate, 0.4, 0.7), off = rmsDb(r.out, rate, 1.0, 1.5);
        check("E2 muted at 0.8 s: the 808 is 40 dB down 200 ms later", on - off > 40, fmt("%.1f dB -> %.1f dB", on, off));
        auto y = strings({{82.41, 0.2}}, rate, 2.0); Run c = run(y, rate);
        check("control: let ring, it is still sounding then", rmsDb(c.out, rate, 0.4, 0.7) - rmsDb(c.out, rate, 1.0, 1.5) < 10, fmt("%.1f dB down", rmsDb(c.out, rate, 0.4, 0.7) - rmsDb(c.out, rate, 1.0, 1.5)));
        // Length scales the sound's own tail (Yeern 101: 6.5 s to -60 dB, about 9 dB a second while the string rings)
        auto fall = [&](float pct) { Run q = run(y, rate, {{"Length", pct}}); return rmsDb(q.out, rate, 0.4, 0.7) - rmsDb(q.out, rate, 1.0, 1.5); };
        const double f25 = fall(-2), f100 = fall(0), f400 = fall(2);
        check("Length -2 (a quarter of the sound's own): the let-ring 808 falls faster (10 dB more by 1-1.5 s)", f25 > f100 + 10, fmt("%.1f vs %.1f dB down", f25, f100));
        check("Length +2 (four times): it falls slower than at 0", f400 < f100 - 3, fmt("%.1f vs %.1f dB down", f400, f100));
    }
    // 7. silence, hiss and a too-soft pick hit nothing; the Gate is the line
    {   std::vector<float> z((size_t)(2 * rate), 0.f); Run r = run(z, rate); double pk = 0; for (float v : r.out) pk = std::max(pk, (double)std::fabs(v));
        check("silence: no hit, silent out", r.hitAt.empty() && pk == 0, fmt("%zu hits, peak %.2g", r.hitAt.size(), pk));
        uint32_t s = 1; for (auto &v : z) { s = s * 1664525u + 1013904223u; v = 0.003f * ((s >> 8) / 8388608.f - 1.f); }
        Run hs = run(z, rate); size_t late = 0; for (int at : hs.hitAt) late += at > 0.1 * rate;   // its switching on is an onset (one hit, let go in 150 ms): steady, none
        check("steady hiss at -50 dBFS: no hit after it starts", late == 0, fmt("%zu hits after 0.1 s (%zu in all)", late, hs.hitAt.size()));
        auto soft = strings({{82.41, 0.2, 0.0035}}, rate, 1.0);   // peak about -40 dBFS
        double sp = 0; for (float v : soft) sp = std::max(sp, (double)std::fabs(v));
        check("a pick at about -40 dBFS with the Gate at -30: no hit", run(soft, rate, {{"Gate", -30}}).hitAt.empty(), fmt("peak %.1f dBFS", 20 * std::log10(sp)));
        check("control: the same pick at the default Gate hits once", run(soft, rate).hitAt.size() == 1, "");
    }
    // 8. Wet: 100 = the 808 alone (no guitar above 300 Hz), 0 = the guitar untouched
    {   auto x = strings({{220.0, 0.2}}, rate, 1.5); Run dry = run(x, rate, {{"Wet", 0}});
        double d = 0; for (size_t i = 0; i < x.size(); i++) d = std::max(d, (double)std::fabs(dry.out[i] - x[i]));
        check("Wet 0: the guitar comes out untouched", d < 1e-6, fmt("max diff %.2g", d));
        Run w = run(x, rate);   // A3 -> A1: the guitar's 220 Hz must be gone (the 808's own 4th harmonic sits at 220 too, so measure 440, A3's 2nd)
        auto band = [&](const std::vector<float> &y, double hz) { double re = 0, im = 0; for (size_t i = (size_t)(0.5 * rate); i < (size_t)(1.0 * rate); i++) { re += y[i] * std::cos(2 * M_PI * hz * i / rate); im += y[i] * std::sin(2 * M_PI * hz * i / rate); } return 20 * std::log10(std::hypot(re, im) / (0.5 * rate) + 1e-12); };
        check("Wet 100: the guitar's own 660 Hz (A3's 3rd) is 30 dB under the input's", band(x, 660) - band(w.out, 660) > 30, fmt("%.1f dB", band(x, 660) - band(w.out, 660)));
    }
    // 9. reset renders exactly as fresh; block size does not change the sound
    {   auto x = strings({{82.41, 0.2}, {110.0, 0.9}}, rate, 1.6);
        Engine e; e.prepare(rate, 512); for (size_t i = 0; i < std::size(kParams); i++) e.set((int)i, kParams[i].def);
        auto a = x; e.process(a.data(), a.data(), (int)a.size()); e.reset(); auto b = x; e.process(b.data(), b.data(), (int)b.size());
        double d = 0; for (size_t i = 0; i < a.size(); i++) d = std::max(d, (double)std::fabs(a[i] - b[i]));
        check("reset(): the second render equals the first", d == 0, fmt("max diff %.2g", d));
        Run r1 = run(x, rate, {}, 1), r2 = run(x, rate, {}, 208), r3 = run(x, rate, {}, 4096);
        double d2 = 0; for (size_t i = 0; i < x.size(); i++) d2 = std::max({d2, (double)std::fabs(r1.out[i] - r2.out[i]), (double)std::fabs(r1.out[i] - r3.out[i])});
        check("blocks of 1, 208 and 4096 samples render the same", d2 == 0, fmt("max diff %.2g", d2));
    }
    // 10. rates, level, no runaway, CPU
    for (double sr : {44100.0, 96000.0}) {
        auto x = strings({{82.41, 0.2}}, sr, 1.5); Run r = run(x, sr); const double s = shareOn(hear(r.out, sr), 28, 0.35, 1.2);
        check(fmt("at %.1f kHz: E2 plays E1", sr / 1000).c_str(), r.hitAt.size() == 1 && s > 0.9, fmt("%.0f%%", 100 * s));
    }
    {   auto x = strings({{82.41, 0.2, 0.9}}, rate, 1.5); Run r = run(x, rate); double pk = 0; for (float v : r.out) pk = std::max(pk, (double)std::fabs(v));
        check("a very hard pick (input peak near 0 dBFS): the 808 stays under -1 dBFS", pk < 0.8913, fmt("peak %.1f dBFS", 20 * std::log10(pk)));
        Run h = run(x, rate, {{"Wet", 50}}); double ph = 0; for (float v : h.out) ph = std::max(ph, (double)std::fabs(v));
        check("... and at Wet 50, the guitar and the 808 together, under -1 dBFS too", ph < 0.8913, fmt("peak %.1f dBFS", 20 * std::log10(ph)));
        double px = 0; for (float v : x) px = std::max(px, (double)std::fabs(v));
        check("control: that pick itself peaks over -1 dBFS (the ceiling has something to hold)", px > 0.8913, fmt("input peak %.1f dBFS", 20 * std::log10(px)));
        std::vector<Pluck> ps; for (int k = 0; k < 40; k++) ps.push_back({82.41 * std::pow(2.0, (k % 7) / 12.0), 0.1 + 0.11 * k, 0.4, 0, 0, 0, 0.1 + 0.11 * (k + 1)});   // one string: each pick stops the last note
        auto y = strings(ps, rate, 5.0); Run f = run(y, rate);
        double worst = 0; bool finite = true; for (float v : f.out) { worst = std::max(worst, (double)std::fabs(v)); finite &= std::isfinite(v); }
        // (how many of these picks hit is not graded here: this string is brighter than his guitar; `lines` grades fast picks on his own notes)
        check("40 picks 110 ms apart over 7 notes: stays finite and under 0 dBFS, never more hits than picks (how many it CATCHES at speed: `lines`)", finite && worst < 1.0 && f.hitAt.size() >= 10 && f.hitAt.size() <= 40, fmt("peak %.2f, %zu hits", worst, f.hitAt.size()));
        Run c = run(y, rate, {}, 208);
        check("CPU at 48 kHz, FL's 208 blocks: under 2% of a core (suite aim: 1%)", c.cpu < 0.02, fmt("%.2f%% of a core", 100 * c.cpu));
    }
    printf(failures ? "%d FAILED\n" : "all checks pass\n", failures);
    return failures ? 1 : 0;
}

// bass lines laid from his own LOW one-shots (E2..G3) at known times: one strength at a time, 150, 200 and 300 ms apart;
// "string stopped": each note damped 4 ms before the next pick (a re-pick on the same string), "rings": left ringing (the
// next pick on another string). Every 3rd pick repeats the note before it. A pick is caught when exactly one hit lands
// from 5 ms before it to 45 ms after. "Stray" hits land nowhere near a pick (his C#3 05 (soft) holds a real second pick
// 200 ms in, so a few strays are real picks). Built because the synthetic string is about 10 dB brighter above 1.5 kHz than
// his guitar (80-110 ms after a pick: -33 vs -35 dB on E2, but -29 vs -16 dB on A#2 at 1/h harmonics), so it flattered
// nothing and blamed the wrong thing.
static int lines(const std::string &root, const std::map<std::string, float> &knobs) {
    const char *low[] = {"E2", "G2", "A#2", "C#3", "D#3", "E3", "G3"}; double fs = 48000; const bool show = getenv("SHOW") != nullptr;
    struct Shot { std::vector<float> x; size_t on; std::string name; };
    int tot = 0, caught = 0, stray = 0, slowTot = 0, slowCaught = 0;
    for (const char *cls : {"hard", "medium", "soft"}) {
        std::vector<Shot> shots;
        for (const char *nd : low) for (const std::string &f : list(root + "/" + nd, false)) {
            if (f.find(std::string("(") + cls + ")") == std::string::npos) continue;
            Shot sh; double r; if (!frost::wav::readMono(root + "/" + nd + "/" + f, sh.x, r)) continue; fs = r;
            float pk = 0; for (float v : sh.x) pk = std::max(pk, std::fabs(v));
            sh.on = 0; while (sh.on < sh.x.size() && std::fabs(sh.x[sh.on]) < 0.1f * pk) sh.on++;
            sh.name = std::string(nd) + "/" + f; shots.push_back(sh);
        }
        if (shots.empty()) { printf("no %s one-shots under %s\n", cls, root.c_str()); return 1; }
        for (int stopped = 1; stopped >= 0; stopped--) for (double gap : {0.150, 0.200, 0.300}) {
            std::vector<double> at; std::vector<size_t> who; size_t k = 0;
            for (int i = 0; i < 48; i++) { at.push_back(0.3 + gap * i); who.push_back(i % 3 == 2 ? who.back() : (k = (k + 5) % shots.size())); }
            std::vector<float> y((size_t)((at.back() + 1.5) * fs), 0.f);
            for (size_t i = 0; i < at.size(); i++) {
                const Shot &sh = shots[who[i]]; const size_t pre = std::min(sh.on, (size_t)(0.004 * fs)), st = (size_t)(at[i] * fs) - pre;
                const double end = stopped && i + 1 < at.size() ? at[i + 1] - 0.004 : 1e9;
                for (size_t j = sh.on - pre; j < sh.x.size(); j++) {
                    const size_t o = st + j - (sh.on - pre); if (o >= y.size()) break;
                    const double t = o / fs, g = t < end ? 1.0 : std::exp(-(t - end) / 0.005); if (g < 1e-4) break;
                    y[o] += (float)(g * sh.x[j]);
                }
            }
            Run r = run(y, fs, knobs, 208);
            int one = 0, none = 0, more = 0, st = 0;
            for (size_t i = 0; i < at.size(); i++) {
                int c = 0; for (int h : r.hitAt) { const double u = h / fs; c += u >= at[i] - 0.005 && u < at[i] + 0.045; }
                if (c == 1) one++; else if (c == 0) { none++; if (show) printf("   missed %.2f %s (after %s)\n", at[i], shots[who[i]].name.c_str(), i ? shots[who[i - 1]].name.c_str() : "-"); } else more++;
            }
            for (int h : r.hitAt) { const double u = h / fs; bool near = false; for (double t : at) near |= u >= t - 0.005 && u < t + 0.045; st += !near && u < at.back() + 0.3; }
            printf("%-6s %-14s %3.0f ms apart: 48 picks, caught %2d, missed %2d, hit twice %d, stray hits %d\n", cls, stopped ? "string stopped" : "rings", gap * 1000, one, none, more, st);
            tot += 48; caught += one; stray += st;
            if (gap > 0.25 && std::string(cls) != "soft") { slowTot += 48; slowCaught += one; }
        }
    }
    // FLOOR (2026-12-03, kRatio 3.5 + the ear's attack after 150 ms): all 72%, hard and medium picks 300 ms apart 89%
    const double all = 100.0 * caught / tot, slow = 100.0 * slowCaught / slowTot;
    printf("ALL: %d of %d picks caught (%.0f%%), %d stray hits; hard and medium, 300 ms apart: %.0f%%\n", caught, tot, all, stray, slow);
    const bool ok = all >= 70 && slow >= 85;
    printf(ok ? "lines: at or over the floor (70%% all, 85%% hard and medium at 300 ms)\n" : "lines: UNDER THE FLOOR (70%% all, 85%% hard and medium at 300 ms)\n");
    return ok ? 0 : 1;
}

// his labelled one-shots: when the hit lands, and the 808's note over the first second, read off the audio
static int notes(const std::string &root, const std::map<std::string, float> &knobs) {
    int files = 0, oneHit = 0, noHit = 0, extra = 0; std::vector<double> late, onRight, settle, firstDb, extraDb; std::map<std::string, std::string> per;
    for (const std::string &nd : list(root, true)) {
        const int want = noteNumber(nd); int nf = 0; double ns = 0;
        for (const std::string &f : list(root + "/" + nd, false)) {
            std::vector<float> x; double rate; if (!frost::wav::readMono(root + "/" + nd + "/" + f, x, rate)) continue;
            float pk = 0; for (float v : x) pk = std::max(pk, std::fabs(v)); size_t on = 0; while (on < x.size() && std::fabs(x[on]) < 0.1f * pk) on++;
            const double tOn = (double)on / rate;
            Run r = run(x, rate, knobs, 208); files++; nf++;
            if (r.hitAt.empty()) { noHit++; printf("  no hit: %s/%s (peak %.1f dBFS)\n", nd.c_str(), f.c_str(), 20 * std::log10(pk)); continue; }
            int inNote = 0; for (size_t k = 1; k < r.hitAt.size(); k++) inNote += r.hitAt[k] / rate - tOn < 1.5;   // the files are cut from a long take: their tails hold his next moves
            if (inNote == 0) oneHit++; else { extra++; if (getenv("SHOW")) printf("  %d extra hits in the note's first 1.5 s: %s/%s\n", inNote, nd.c_str(), f.c_str()); }
            late.push_back((r.hitAt[0] / rate - tOn) * 1000); firstDb.push_back(r.pickDb[0]);
            for (size_t k = 1; k < r.pickDb.size(); k++) { extraDb.push_back(r.pickDb[k]); if (getenv("SHOW")) printf("  extra hit %s/%s at %.2f s, pick %.1f dB (first %.1f)\n", nd.c_str(), f.c_str(), r.hitAt[k] / rate, r.pickDb[k], r.pickDb[0]); }
            if (want < 0) continue;
            double w = want; while (w >= 36) w -= 12; while (w < 24) w += 12;   // the note folded into C1..B1
            auto h = hear(r.out, rate);
            const double s = shareOn(h, w, tOn + 0.1, tOn + 1.0); onRight.push_back(s); ns += s;
            double first = -1; for (const Heard &q : h) if (q.t > tOn && q.midi > 0 && std::fabs(q.midi - w) < 0.5) { first = q.t - tOn; break; }
            if (first >= 0) settle.push_back(first * 1000);
            if (s < 0.8 && getenv("SHOW")) { double med; shareOn(h, w, tOn + 0.1, tOn + 1.0, &med); printf("  %s/%s: %.0f%% on %.0f, median %.2f\n", nd.c_str(), f.c_str(), 100 * s, w, med); }
        }
        if (want >= 0 && nf) per[nd] = fmt("%2d files, %5.1f%% of the first second on the folded note", nf, 100 * ns / nf);
    }
    for (auto &kv : per) printf("  %-4s %s\n", kv.first.c_str(), kv.second.c_str());
    auto pct = [](std::vector<double> v, double p) -> double { if (v.empty()) return NAN; std::sort(v.begin(), v.end()); return v[std::min(v.size() - 1, (size_t)(p * v.size()))]; };
    printf("files %d: one hit in the note's first 1.5 s %d, more than one %d, none %d\n", files, oneHit, extra, noHit);
    printf("the pick as the Gate read it: softest %.1f, 10%% %.1f, median %.1f dBFS; extra hits: loudest %.1f, median %.1f dBFS\n", pct(firstDb, 0), pct(firstDb, 0.1), pct(firstDb, 0.5), pct(extraDb, 1.0), pct(extraDb, 0.5));
    printf("pick -> hit: median %.1f ms, 90%% %.1f ms, worst %.1f ms (FL's 208-sample blocks)\n", pct(late, 0.5), pct(late, 0.9), pct(late, 1.0));
    if (!onRight.empty()) printf("the 808 on the folded note, 0.1-1.0 s: mean %.1f%% (worst file %.1f%%); first right frame: median %.0f ms, 90%% %.0f ms\n",
        100 * [&] { double s = 0; for (double v : onRight) s += v; return s / onRight.size(); }(), 100 * pct(onRight, 0), pct(settle, 0.5), pct(settle, 0.9));
    return 0;
}

// (two words that are not knobs: Secs=N renders only the take's first N seconds; Peak=-1 lowers the whole render so its peak
// sits at -1 dBFS when it would go over, for library files: the gain it took is printed)
static int render(const std::string &in, const std::string &out, std::map<std::string, float> knobs) {
    std::vector<float> x; double rate; if (!frost::wav::readMono(in, x, rate)) { printf("cannot read %s\n", in.c_str()); return 1; }
    double peakDb = 99; if (knobs.count("Peak")) { peakDb = knobs["Peak"]; knobs.erase("Peak"); }
    if (knobs.count("Secs")) { x.resize(std::min(x.size(), (size_t)(knobs["Secs"] * rate))); knobs.erase("Secs");
        const size_t f = std::min(x.size(), (size_t)(0.01 * rate)); for (size_t i = 0; i < f; i++) x[x.size() - 1 - i] *= (float)i / f; }   // a 10 ms fade at the cut
    x.resize(x.size() + (size_t)(2.5 * rate), 0.f);
    Run r = run(x, rate, knobs, 208);
    double pk = 0; for (float v : r.out) pk = std::max(pk, (double)std::fabs(v));
    if (pk > std::pow(10.0, peakDb / 20)) { const double g = std::pow(10.0, peakDb / 20) / pk; for (float &v : r.out) v = (float)(v * g); pk *= g; printf("lowered %.1f dB to peak at %.0f dBFS\n", 20 * std::log10(g), peakDb); }
    if (!frost::wav::writeChannels(out, {r.out, r.out}, rate)) { printf("cannot write %s\n", out.c_str()); return 1; }
    printf("%s: %zu hits, peak %.1f dBFS, %.2f%% of a core\n", out.c_str(), r.hitAt.size(), 20 * std::log10(pk + 1e-12), 100 * r.cpu);
    return 0;
}

// BS.1770 integrated loudness (K-weighting at any rate, 400 ms blocks every 100 ms, -70 LUFS and -10 LU gates), the
// same measure as tools/guitar808_levels.py on one channel (that tool sums a file's channels, so the library's stereo
// renders, the same signal twice, read 3.0 dB louder there: Yeern 101 here -20.8, there -17.8)
static double lufs(const std::vector<float> &x, double rate, double *hitMax = nullptr) {
    auto biq = [](std::vector<double> &y, double b0, double b1, double b2, double a0, double a1, double a2) {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (double &v : y) { const double o = (b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0; x2 = x1; x1 = v; y2 = y1; y1 = o; v = o; } };
    std::vector<double> y(x.begin(), x.end());
    { const double A = std::pow(10.0, 4.0 / 40), w = 2 * M_PI * 1500 / rate, al = std::sin(w) / (2 * M_SQRT1_2), c = std::cos(w), r = 2 * std::sqrt(A) * al;
      biq(y, A * ((A + 1) + (A - 1) * c + r), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - r), (A + 1) - (A - 1) * c + r, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - r); }
    { const double w = 2 * M_PI * 38 / rate, al = std::sin(w) / (2 * 0.5), c = std::cos(w); biq(y, 1, -2, 1, 1 + al, -2 * c, 1 - al); }
    const size_t n = (size_t)(0.4 * rate), hop = (size_t)(0.1 * rate); std::vector<double> z;
    for (size_t i = 0; i + n <= y.size(); i += hop) { double s = 0; for (size_t j = i; j < i + n; j++) s += y[j] * y[j]; z.push_back(s / n); }
    auto gate = [&](double floorLufs) { std::vector<double> k; for (double v : z) if (-0.691 + 10 * std::log10(v + 1e-30) > floorLufs) k.push_back(v); return k; };
    auto mean = [](const std::vector<double> &k) { double s = 0; for (double v : k) s += v; return k.empty() ? 1e-30 : s / k.size(); };
    if (hitMax) { double m = 0; for (double v : z) m = std::max(m, v); *hitMax = -0.691 + 10 * std::log10(m + 1e-30); }
    const auto abs70 = gate(-70); if (abs70.empty()) return -200;
    return -0.691 + 10 * std::log10(mean(gate(-0.691 + 10 * std::log10(mean(abs70)) - 10)));
}
// every 808 on the same notes, over SEVERAL of his takes, WHOLE (or the first `Secs=`), the 808 alone, by two measures:
// how loud it HITS (its loudest 400 ms) and its loudness over the take (BS.1770 integrated). For each take and measure,
// the gap between the loudest and the quietest sound. Fails when any gap is over the bar (`Bar=`, default 5.5 LU: a long
// 808 rings on under a let-ring chord where a kick has died, which one fixed trim per sound cannot undo) or any 808
// peaks over `Ceil=` (default -1.5 dBFS: the soft ceiling starts at -4 and takes 0.4 dB off a -1.5 dBFS peak). `Fit=1`
// (with a -DG808_NO_TRIM build: the sounds at LOOK AT ME's own levels) prints the trims that make each sound's worst gap
// to Yeern 101 + `Ref=` (default -1.5 dB: room for the quiet clicky sounds) smallest over every take and measure, each
// capped so its peak stays under Ceil on every take: the table kSoundTrimDb holds. His "Yes, match them", 2026-12-04.
static int sounds(const std::vector<std::string> &files, std::map<std::string, float> knobs) {
    const double bar = knobs.count("Bar") ? knobs["Bar"] : 5.5; const bool fit = knobs.count("Fit") && knobs["Fit"] > 0;
    const double ref = knobs.count("Ref") ? knobs["Ref"] : -1.5, ceil = knobs.count("Ceil") ? knobs["Ceil"] : -1.5, secs = knobs.count("Secs") ? knobs["Secs"] : 0;
    const int S = f808::kNumPresets; std::vector<std::vector<double>> hit(S), integ(S), peak(S);
    for (const auto &f : files) {
        std::vector<float> x; double rate; if (!frost::wav::readMono(f, x, rate)) { printf("cannot read %s\n", f.c_str()); return 1; }
        if (secs > 0 && x.size() > (size_t)(secs * rate)) { x.resize((size_t)(secs * rate));   // Secs=: only the first part (0, the default: the whole take)
            const size_t n = std::min(x.size(), (size_t)(0.01 * rate)); for (size_t i = 0; i < n; i++) x[x.size() - 1 - i] *= (float)i / n; }
        x.resize(x.size() + (size_t)(2.5 * rate), 0.f);
        double hlo = 99, hhi = -99, ilo = 99, ihi = -99; int hloS = 0, hhiS = 0, iloS = 0, ihiS = 0;
        for (int s = 0; s < S; s++) {
            const Run r = run(x, rate, {{"Sound", (float)s}}, 208);
            double h; const double l = lufs(r.out, rate, &h); double pk = 0; for (float v : r.out) pk = std::max(pk, (double)std::fabs(v));
            hit[s].push_back(h); integ[s].push_back(l); peak[s].push_back(20 * std::log10(pk + 1e-12));
            if (h < hlo) { hlo = h; hloS = s; } if (h > hhi) { hhi = h; hhiS = s; } if (l < ilo) { ilo = l; iloS = s; } if (l > ihi) { ihi = l; ihiS = s; }
        }
        std::string name = f.substr(f.rfind('/') + 1); name = name.substr(0, name.find(" ("));
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".wav") == 0) name.resize(name.size() - 4);
        check(fmt("%-26s how loud they hit within %.1f LU", name.c_str(), bar).c_str(), fit || hhi - hlo <= bar, fmt("%.1f LU (%s to %s)", hhi - hlo, kSoundNames.n[hloS], kSoundNames.n[hhiS]));
        check(fmt("%-26s loudness over the take within %.1f LU", name.c_str(), bar).c_str(), fit || ihi - ilo <= bar, fmt("%.1f LU (%s to %s)", ihi - ilo, kSoundNames.n[iloS], kSoundNames.n[ihiS]));
    }
    double worstPk = -99; int worstS = 0;
    for (int s = 0; s < S; s++) for (double p : peak[s]) if (p > worstPk) { worstPk = p; worstS = s; }
    check(fmt("no 808 peaks over %.1f dBFS on any of these takes (the soft ceiling takes 0.4 dB off a -1.5 peak)", ceil).c_str(), fit || worstPk <= ceil + 0.05, fmt("loudest peak %.1f dBFS (%s)", worstPk, kSoundNames.n[worstS]));
    if (fit) {
        printf("\nfitted trims (dB), to Yeern 101 %+.1f dB by the worst gap over %zu takes x 2 measures, capped at %.1f dBFS peaks:\n", ref, files.size(), ceil);
        std::string table;
        for (int s = 0; s < S; s++) {
            double lo = 99, hi = -99, room = 99;
            for (size_t k = 0; k < files.size(); k++) {
                for (double d : {hit[kDefaultSound][k] - hit[s][k], integ[kDefaultSound][k] - integ[s][k]}) { lo = std::min(lo, d); hi = std::max(hi, d); }
                room = std::min(room, ceil - peak[s][k]);
            }
            const double want = (lo + hi) / 2 + ref, t = std::round(std::min(want, room) * 10) / 10;
            printf("%2d %-20s want %+5.1f (gaps %+5.1f..%+5.1f)  room %+5.1f  ->  %+5.1f%s\n", s, kSoundNames.n[s], want, lo, hi, room, t, t < want - 0.05 ? "  CAPPED" : "");
            table += fmt("%.1ff%s", t, s + 1 < S ? ", " : "");
        }
        printf("kSoundTrimDb = {%s}\n", table.c_str());
        return 0;
    }
    printf(failures ? "%d failed\n" : "all sounds matched\n", failures);
    return failures ? 1 : 0;
}
static int trace(const std::string &in, const std::map<std::string, float> &knobs) {
    std::vector<float> x; double rate = 48000;
    if (in == "e2") x = strings({{82.41, 0.2}}, rate, 1.0); else if (in == "strum") x = strings({{110.0, 0.2}, {164.81, 0.205}, {220.0, 0.21}, {277.18, 0.215}}, rate, 1.4); else if (in == "fast") { std::vector<Pluck> ps; for (int k = 0; k < 12; k++) ps.push_back({82.41 * std::pow(2.0, (k % 7) / 12.0), 0.1 + 0.11 * k, 0.4, 0, 0, 0, 0.1 + 0.11 * (k + 1)}); x = strings(ps, rate, 1.6); } else if (in == "slide") x = strings({{110.0, 0.2, 0.3, 130.81, 0.7, 0.2}}, rate, 1.6); else if (!frost::wav::readMono(in, x, rate)) return 1;
    Engine e; e.prepare(rate, 512); for (size_t i = 0; i < std::size(kParams); i++) e.set((int)i, kParams[i].def);
    for (auto &k : knobs) e.set(paramId(k.first), k.second); e.reset();
    int hits = 0, clicks = 0; uint64_t fr = 0;
    for (size_t i = 0; i < x.size(); i++) {
        float v = x[i]; e.process(&v, &v, 1);
        if (e.clickCount() != clicks) { clicks = e.clickCount(); printf("%7.3f click %.1f dB over %.1f dB (x%.1f)\n", i / rate, 10 * std::log10(e.clicks().firedNow / 6 + 1e-30), 10 * std::log10(e.clicks().firedBefore / 6 + 1e-30), e.clicks().firedNow / std::max(1e-30, e.clicks().firedBefore)); }
        if (e.tracker().frameCount() != fr) { fr = e.tracker().frameCount();
            if (e.hitCount() != hits || fr % (getenv("EVERY") ? 1 : 4) == 0) printf("%7.3f %s 808 %6.2f %s |", i / rate, e.hitCount() != hits ? "HIT" : "   ", e.noteNow(), e.playing() ? "on " : "off");
            else continue;
            hits = e.hitCount();
            for (int j = 0; j < e.tracker().noteCount(); j++) printf(" %.1f", 69 + 12 * std::log2(e.tracker().note(j).hz / 440.0));
            printf("\n"); }
    }
    return 0;
}

static int takes(int argc, char **argv, int from) {
    // Graded: the cutter's plucks within 24 dB of the take's playing level (its 90th-percentile pluck peak), the floor the
    // pedal itself keeps (kRelGain): quieter ones are hands and scrapes it ignores on purpose. A pluck is ON TIME with a hit
    // -20..+60 ms from its onset, LATE with its first hit +60..+300 ms, else MISSED. A LOUD pluck (within 12 dB of the
    // playing) whose 808 peaks 15 dB or more under the guitar over its first 300 ms is QUIET (a hard pick, a whisper of an
    // 808). Fails on: on time under 80 % of graded, more than 1.75 hits a pluck, quiet over 2 % of loud plucks.
    int bad = 0;
    for (int a = from; a < argc; a++) {
        std::vector<float> x; double fs = 48000;
        if (!frost::wav::readMono(argv[a], x, fs)) { printf("cannot read %s\n", argv[a]); bad++; continue; }
        frostsampler::Cutter cut; auto pl = cut.findPlucks(x.data(), x.size(), fs);
        Engine e; e.prepare(fs, 208); for (size_t i = 0; i < std::size(kParams); i++) e.set((int)i, kParams[i].def); e.reset();
        std::vector<double> hits; int h = 0; std::vector<float> y = x;   // y: the 808 alone (Wet 100, the default)
        for (size_t p = 0; p < y.size(); p += 208) { int n = (int)std::min<size_t>(208, y.size() - p); e.process(&y[p], &y[p], n); if (e.hitCount() != h) { h = e.hitCount(); hits.push_back((p + n) / fs); } }
        auto peakDb = [&](const std::vector<float> &v, double t0, double t1) { float m = 0;
            for (size_t i = (size_t)std::max(0.0, t0 * fs); i < std::min(v.size(), (size_t)(t1 * fs)); i++) m = std::max(m, std::fabs(v[i]));
            return 20 * std::log10(m + 1e-9); };
        std::vector<double> pk; for (auto &p : pl) pk.push_back(p.peakDb); std::sort(pk.begin(), pk.end());
        const double play = pk.empty() ? 0 : pk[pk.size() * 9 / 10];
        int graded = 0, onTime = 0, late = 0, loud = 0, quiet = 0, extra = 0, stray = 0; std::vector<int> used(hits.size(), 0);
        for (auto &p : pl) { const double t = p.onset / fs, end = t + std::max(0.1, p.soundS); int c = 0; double first = 1e9;
            for (size_t k = 0; k < hits.size(); k++) {
                if (hits[k] >= t - 0.02 && hits[k] < t + 0.3) first = std::min(first, hits[k] - t);
                if (hits[k] >= t - 0.02 && hits[k] < t + 0.06) { c++; used[k] = 1; } else if (hits[k] >= t + 0.06 && hits[k] < end && !used[k]) { extra++; used[k] = 2; } }
            if (p.peakDb < play - 24) continue;
            graded++; onTime += c > 0; late += c == 0 && first < 0.3;
            if (p.peakDb >= play - 12 && first < 0.3) { loud++; quiet += peakDb(y, t, t + 0.3) < peakDb(x, t, t + 0.3) - 15; } }
        for (int u : used) stray += u == 0;
        const double per = pl.empty() ? 0 : (double)hits.size() / pl.size(), got = graded ? (double)onTime / graded : 1, q = loud ? (double)quiet / loud : 0;
        const bool ok = per <= 1.75 && got >= 0.80 && q <= 0.02;
        std::string nm = argv[a]; nm = nm.substr(nm.rfind('/') + 1);
        printf("%s  %-44.44s plucks %3zu (graded %3d, playing %.0f dBFS): on time %3d (%2.0f%%), late %2d, missed %2d; loud %3d, 808 15 dB+ under %2d; hits %3zu (%.2f a pluck), extra inside %3d, outside %3d\n",
               ok ? "ok  " : "FAIL", nm.c_str(), pl.size(), graded, play, onTime, 100 * got, late, graded - onTime - late, loud, quiet, hits.size(), per, extra, stray);
        bad += !ok;
    }
    return bad ? 1 : 0;
}

int main(int argc, char **argv) {
    const std::string mode = argc > 1 ? argv[1] : "check";
    std::map<std::string, float> knobs;
    for (int i = mode == "render" ? 4 : 3; i < argc; i++) { std::string a = argv[i]; size_t q = a.find('='); if (q != std::string::npos) knobs[a.substr(0, q)] = std::stof(a.substr(q + 1)); }
    if (mode == "check") return checks();
    if (mode == "names") { for (int i = 0; i < f808::kNumPresets; i++) printf("%d\t%s\t%d %s\n", i, kSoundNames.n[i], f808::kPresets[i].group + 1, f808::kGroupNames[f808::kPresets[i].group]); return 0; }   // index, name, LOOK AT ME shelf
    if (mode == "notes" && argc > 2) return notes(argv[2], knobs);
    if (mode == "lines" && argc > 2) return lines(argv[2], knobs);
    if (mode == "render" && argc > 3) return render(argv[2], argv[3], knobs);
    if (mode == "trace" && argc > 2) return trace(argv[2], knobs);
    if (mode == "sounds" && argc > 2) { std::vector<std::string> fs; for (int i = 2; i < argc; i++) if (!strchr(argv[i], '=')) fs.push_back(argv[i]); return sounds(fs, knobs); }
    if (mode == "takes" && argc > 2) return takes(argc, argv, 2);
    printf("usage: check | notes <dir> [Knob=v] | lines <dir> | takes a.wav ... | render in out [Knob=v] | trace in | names\n");
    return 2;
}
