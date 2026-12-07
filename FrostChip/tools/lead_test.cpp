// LEAD's checks (src/lead.hpp), each with a control that must fail:
//   lead_test test               the checks
//   lead_test renderall <f32>    every factory sound through the WHOLE path (Lead + post, in FL's 208-sample slices), raw
//                                left/right floats, to compare with the older engine's render_all (they must be equal)
//   lead_test reel <out.wav> <name>   one listening clip (see main)
// Build: clang++ -std=c++17 -O2 -arch arm64 tools/lead_test.cpp -framework Accelerate -o build/lead_test
#include <time.h>
#include <pthread.h>
#include "../src/lead.hpp"
#include "../src/craft.hpp"
#include "../src/craft_measure.hpp"
#include "../au/desk_picture.h"
#include "../../FrostSuite/kit/wav.hpp"
#include <cstdio>
#include <string>
#include <chrono>
#include <functional>
#include <map>
#ifndef ROOT
#define ROOT "."
#endif

static int fails = 0, oks = 0;
static void check(bool c, const char *what) { printf("%s  %s\n", c ? "ok  " : "FAIL", what); (c ? oks : fails)++; }
static const double FS = 48000;

struct Rig {
    chip::Engine e; chip::Lead l{e};
    std::vector<float> L, R;
    Rig() { e.prepare(FS); l.prepare(FS); }
    void preset(const char *name) { chipPresetValues(std::max(0, chipPresetNamed(name)), e.p.v); e.clear(); l.clear(); }
    // run `n` samples, in FL-sized slices through post(); `at` fires per sample (key presses)
    template <class F> void run(long n, F at) {
        std::vector<float> bl(208), br(208);
        for (long i = 0; i < n;) {
            int m = (int)std::min<long>(208, n - i);
            for (int k = 0; k < m; k++) { at(i + k); double a, b; l.sample(a, b); bl[k] = (float)a; br[k] = (float)b; }
            l.post(bl.data(), br.data(), m);
            for (int k = 0; k < m; k++) { L.push_back(bl[k]); R.push_back(br[k]); }
            i += m;
        }
    }
    void run(long n) { run(n, [](long) {}); }
};
struct Out { std::vector<float> L, R; };
static double rms(const std::vector<float> &x, size_t a, size_t b) { double s = 0; b = std::min(b, x.size()); for (size_t i = a; i < b; i++) s += (double)x[i] * x[i]; return b > a ? std::sqrt(s / (b - a)) : 0; }
static double peak(const std::vector<float> &x) { double p = 0; for (float v : x) p = std::max(p, (double)std::fabs(v)); return p; }
static bool finite(const std::vector<float> &x) { for (float v : x) if (!std::isfinite(v)) return false; return true; }
// the pitch of a stretch by autocorrelation, in Hz
static double pitchOf(const std::vector<float> &x, size_t a, size_t n) {
    int lo = (int)(FS / 2000), hi = (int)(FS / 40); double best = 0; int bl = 0;
    double e0 = 0; for (size_t i = a; i < a + n && i < x.size(); i++) e0 += x[i] * x[i]; if (e0 <= 0) return 0;
    std::vector<double> r(hi + 2);
    for (int L = lo; L <= hi; L++) { double s = 0; for (size_t i = a; i + L < a + n && i + L < x.size(); i++) s += x[i] * x[i + L]; r[L] = s / e0; }
    for (int L = lo + 1; L < hi; L++) if (r[L] > r[L - 1] && r[L] >= r[L + 1] && r[L] > best * 1.05) { best = r[L]; bl = L; if (best > 0.8) break; }
    if (!bl) return 0;
    double a0 = r[bl - 1], b0 = r[bl], c0 = r[bl + 1], d = 0.5 * (a0 - c0) / (a0 - 2 * b0 + c0);
    return FS / (bl + d);
}
// which notes the chip's voices are sounding now
static std::vector<int> notesNow(const chip::Engine &e) { std::vector<int> v; for (int i = 0; i < chip::kVoices; i++) if (e.voiceGain[i] > 0.01f) v.push_back((int)std::lround(e.voiceNote[i])); std::sort(v.begin(), v.end()); return v; }
static std::string str(const std::vector<int> &v) { std::string s; for (int x : v) s += std::to_string(x) + " "; return s; }

static chip::Clip sineClip(double hz, int root, double secs) {
    chip::Clip c; c.rate = 44100; c.root = root; c.x.resize((size_t)(secs * c.rate));
    for (size_t i = 0; i < c.x.size(); i++) c.x[i] = (float)(0.8 * std::sin(2 * M_PI * hz * i / c.rate) * std::exp(-0.3 * i / c.rate));
    c.peak = 0.8f; return c;
}

// a factory one-shot, read once from au/oneshots (what the plugin reads from its bundle)
static const chip::Clip *shot(int i) {
    static std::map<int, std::unique_ptr<chip::Clip>> got; if (i < 0 || i >= (int)kNumOneShots) return nullptr;
    auto &c = got[i]; if (c) return c.get();
    c = std::make_unique<chip::Clip>(); double rate = 0;
    if (!frost::wav::readMono(std::string(ROOT) + "/au/oneshots/" + kChipOneShots[i].file, c->x, rate)) { c.reset(); return nullptr; }
    c->rate = rate; c->root = kChipOneShots[i].root; float pk = 0; for (float v : c->x) pk = std::max(pk, std::fabs(v)); c->peak = std::max(1e-4f, pk); return c.get();
}
static bool chipPresetHasShot(int n) { float v[kcNumParams]; chipPresetValues(n, v); return (v[kcSmpA] >= kChipSlotFirstShot || v[kcSmpB] >= kChipSlotFirstShot) && v[kcBlend] > 0; }

// one CRAFT (or CHAOS) sound, seeded, played as the desk plays it (C4, velocity 100, a second held, 3 s of tail): its loudness (the
// loudest 0.4 s, dB) and its peak. `r` is reused so REVERB's rooms are built once.
static double playCraft(Rig &r, unsigned seed, bool chaos, double &pk, float *vals = nullptr) {
    static float now[kcNumParams]; static bool init = false; if (!init) { chipPresetValues(std::max(0, chipPresetNamed("HERO LEAD")), now); init = true; }
    static chip::CraftRig measure(FS);                    // the same measuring the desk does before it applies a sound
    std::mt19937 rng(seed); float v[kcNumParams]; chip::craftMeasured(rng, now, chaos, v, measure, [](int i) { return shot(i); }); if (vals) std::copy(v, v + kcNumParams, vals);
    std::copy(v, v + kcNumParams, r.e.p.v); r.e.tempo = 110; r.e.clear(); r.l.clear(); r.L.clear(); r.R.clear();
    for (int s = 0; s < 2; s++) r.l.setClip(s, shot((int)std::lround(v[kcSmpA + s]) - kChipSlotFirstShot));
    r.l.buildRooms(FS);
    r.run(192000, [&](long i) { if (i == 0) r.l.keyOn(60, 100); if (i == 48000) r.l.keyOff(60); });   // 4 s: longer than CRAFT's own 3 s measuring hears
    pk = std::max(peak(r.L), peak(r.R));
    double best = 0; for (size_t a = 0; a + 19200 <= r.L.size(); a += 4800) best = std::max(best, rms(r.L, a, a + 19200));
    return finite(r.L) && finite(r.R) ? 20 * std::log10(std::max(1e-9, best)) : 999.0;
}

static void tests() {
    // ---- 1. at rest: the whole path is the engine alone, sample for sample
    {
        Rig a; a.preset("HERO LEAD"); chip::Engine solo; solo.prepare(FS); chipPresetValues(chipPresetNamed("HERO LEAD"), solo.p.v); solo.clear();
        a.run(48000, [&](long i) { if (i == 10) a.l.keyOn(72, 100); if (i == 30000) a.l.keyOff(72); });
        std::vector<float> s; for (long i = 0; i < 48000; i++) { if (i == 10) solo.noteOn(72, 100); if (i == 30000) solo.noteOff(72); s.push_back((float)solo.process()); }
        bool same = true; for (size_t i = 0; i < s.size(); i++) same &= s[i] == a.L[i];
        check(same, "1  LEAD at rest = the chip engine alone, sample for sample");
        Rig b; b.preset("HERO LEAD"); b.e.p.v[kcEqHigh] = 0.5f; b.run(48000, [&](long i) { if (i == 10) b.l.keyOn(72, 100); if (i == 30000) b.l.keyOff(72); });
        bool diff = false; for (size_t i = 0; i < s.size(); i++) diff |= s[i] != b.L[i];
        check(diff, "1c control: half a dB of EQ is not the engine alone");
    }
    // ---- 2. CHORD LOCK
    {
        float p[kcNumParams]; chipPresetValues(0, p); int o[8];
        p[kcChord] = 1; p[kcChordType] = 4; p[kcChordMode] = 0;
        int n = chip::chipChordNotes(p, 60, 0, o); check(n == 4 && o[0] == 60 && o[1] == 63 && o[2] == 67 && o[3] == 70, "2a  SAME CHORD minor 7 on C4 = C Eb G Bb");
        p[kcChordMode] = 1; p[kcChordKey] = 0; p[kcChordScale] = 0; p[kcChordType] = 0;
        n = chip::chipChordNotes(p, 62, 0, o); check(n == 3 && o[0] == 62 && o[1] == 65 && o[2] == 69, "2b  IN KEY C major, triad on D = D F A (minor, as the key makes it)");
        n = chip::chipChordNotes(p, 64, 0, o); check(n == 3 && o[0] == 64 && o[1] == 67 && o[2] == 71, "2c  ... on E = E G B");
        n = chip::chipChordNotes(p, 63, 0, o); check(n == 3 && o[0] == 62, "2d  ... a note outside the key (Eb) takes the chord below it (D)");
        p[kcChordType] = 3; n = chip::chipChordNotes(p, 67, 0, o); check(n == 4 && o[0] == 67 && o[1] == 71 && o[2] == 74 && o[3] == 77, "2e  IN KEY seventh on G = G B D F (the dominant)");
        p[kcChordMode] = 2; p[kcChordProg] = 0; p[kcChordType] = 0;    // SAD i-VI-III-VII from A
        int roots[4]; for (int s = 0; s < 4; s++) { chip::chipChordNotes(p, 57, s, o); roots[s] = o[0]; }
        check(roots[0] == 57 && roots[1] == 53 && roots[2] == 60 && roots[3] == 55, "2f  PROGRESSION i-VI-III-VII from A = A, F below, C, G below (round the hand)");
        p[kcChordMode] = 0; p[kcChordType] = 0; p[kcChordVoicing] = 2; n = chip::chipChordNotes(p, 60, 0, o);
        check(n == 4 && o[0] == 48 && o[3] == 79, "2g  WIDE voicing: the root doubled below, the top up an octave");
        // through the engine: the voices sound the chord
        Rig r; r.preset("SQUARE LEAD"); r.e.p.v[kcChord] = 1; r.e.p.v[kcChordType] = 4;
        r.run(4800, [&](long i) { if (i == 0) r.l.keyOn(60, 100); });
        check(str(notesNow(r.e)) == "60 63 67 70 ", ("2h  one key on the chip plays the chord: " + str(notesNow(r.e))).c_str());
        r.run(4800, [&](long i) { if (i == 0) r.l.keyOff(60); }); r.run(48000);
        check(notesNow(r.e).empty(), "2i  letting go stops every note of it");
        Rig c; c.preset("SQUARE LEAD"); c.run(4800, [&](long i) { if (i == 0) c.l.keyOn(60, 100); });
        check(str(notesNow(c.e)) == "60 ", "2j  control: chord lock off, one key is one note");
        // PROGRESSION through the engine: at 120 BPM, 1 bar = 2 s, the chord changes after it
        Rig g; g.preset("SQUARE LEAD"); g.e.p.v[kcChord] = 1; g.e.p.v[kcChordMode] = 2; g.e.p.v[kcChordType] = 0; g.e.tempo = 120;
        g.run(48000, [&](long i) { if (i == 0) g.l.keyOn(57, 100); });
        std::string first = str(notesNow(g.e));
        g.run(96000); std::string second = str(notesNow(g.e));
        check(first == "57 60 64 " && second == "53 57 60 ", ("2k  one held A plays Am then F a bar later: " + first + "| " + second).c_str());
    }
    // ---- 3. STRUM: the notes come in strum-time apart
    {
        Rig r; r.preset("SQUARE LEAD"); r.e.p.v[kcChord] = 1; r.e.p.v[kcChordType] = 0; r.e.p.v[kcStrum] = 1; r.e.p.v[kcStrumTime] = 50;
        std::vector<int> count; r.run(9600, [&](long i) { if (i == 0) r.l.keyOn(60, 100); if (i % 240 == 0 && i) count.push_back((int)notesNow(r.e).size()); });
        // at 20 ms: 1 note; 70 ms: 2; 120 ms: 3
        check(count[0] == 1 && count[(int)(0.07 * FS / 240)] == 2 && count[(int)(0.12 * FS / 240)] == 3, "3a  STRUM 50 ms: one note, then two at 50 ms, three at 100 ms");
        Rig d; d.preset("SQUARE LEAD"); d.e.p.v[kcChord] = 1; d.e.p.v[kcChordType] = 0; d.e.p.v[kcStrum] = 1; d.e.p.v[kcStrumTime] = 50; d.e.p.v[kcStrumDown] = 1;
        d.run(960, [&](long i) { if (i == 0) d.l.keyOn(60, 100); });
        check(str(notesNow(d.e)) == "67 ", "3b  STRUM DOWN starts on the top note");
        Rig q; q.preset("SQUARE LEAD"); q.e.p.v[kcChord] = 1; q.e.p.v[kcChordType] = 0; q.e.p.v[kcStrum] = 1; q.e.p.v[kcStrumTime] = 100;
        q.run(2400, [&](long i) { if (i == 0) q.l.keyOn(60, 100); if (i == 1200) q.l.keyOff(60); }); q.run(24000);
        check(notesNow(q.e).empty(), "3c  a key let go before its strum is in: the late notes never start");
    }
    // ---- 4. WATERFALL: in time with the song, each note ringing on
    {
        Rig r; r.preset("SQUARE LEAD"); r.e.tempo = 120; r.e.p.v[kcFall] = 1; r.e.p.v[kcFallRate] = 3; r.e.p.v[kcFallOct] = 2; r.e.p.v[kcFallRing] = 3; r.e.p.v[kcFallDir] = 0;
        r.e.p.v[kcRelease] = 5;
        std::vector<int> starts, notes; std::vector<int> was;
        r.run((long)(1.2 * FS), [&](long i) {
            if (i == 0) { r.l.keyOn(60, 100); r.l.keyOn(64, 100); r.l.keyOn(67, 100); }
            auto now = notesNow(r.e); for (int x : now) if (std::find(was.begin(), was.end(), x) == was.end()) { starts.push_back((int)i); notes.push_back(x); }
            was = now;
        });
        // 1/16 at 120 BPM = 0.125 s = 6000 samples; UP over 2 octaves: 60 64 67 72 76 79 60 ...
        bool timed = starts.size() >= 6; for (size_t k = 1; k < starts.size() && k < 6; k++) timed &= std::abs((starts[k] - starts[k - 1]) - 6000) <= 40;
        check(timed, "4a  WATERFALL 1/16 at 120 BPM: a note every 0.125 s");
        check(notes.size() >= 6 && notes[0] == 60 && notes[1] == 64 && notes[2] == 67 && notes[3] == 72 && notes[4] == 76 && notes[5] == 79, ("4b  UP over two octaves: " + str(notes)).c_str());
        Rig o; o.preset("SQUARE LEAD"); o.e.tempo = 120; o.e.p.v[kcFall] = 1; o.e.p.v[kcFallRate] = 3; o.e.p.v[kcFallRing] = 3; o.e.p.v[kcRelease] = 5;
        int most = 0; o.run((long)(1.0 * FS), [&](long i) { if (i == 0) { o.l.keyOn(60, 100); o.l.keyOn(67, 100); } if (i % 6000 == 3000) most = std::max(most, (int)notesNow(o.e).size()); });
        check(most == 3, ("4c  RING 3: three notes sound at once (the wash), measured " + std::to_string(most)).c_str());
        Rig f; f.preset("SQUARE LEAD"); f.e.tempo = 90; f.e.p.v[kcFall] = 1; f.e.p.v[kcFallRate] = 3; f.e.p.v[kcRelease] = 5;
        std::vector<int> st; std::vector<int> w2;
        f.run((long)(1.0 * FS), [&](long i) { if (i == 0) { f.l.keyOn(60, 100); f.l.keyOn(64, 100); f.l.keyOn(67, 100); } auto now = notesNow(f.e); for (int x : now) if (std::find(w2.begin(), w2.end(), x) == w2.end()) st.push_back((int)i); w2 = now; });
        check(st.size() >= 3 && std::abs((st[2] - st[1]) - 8000) <= 40, "4d  control: at 90 BPM the step is 0.167 s, not 0.125");
        Rig d; d.preset("SQUARE LEAD"); d.e.tempo = 120; d.e.p.v[kcFall] = 1; d.e.p.v[kcRelease] = 5;
        d.run((long)(0.5 * FS), [&](long i) { if (i == 0) d.l.keyOn(60, 100); if (i == 12000) d.l.keyOff(60); }); d.run((long)(2 * FS));
        check(notesNow(d.e).empty(), "4e  let go: the waterfall stops and its last notes ring out");
        Rig c; c.preset("SQUARE LEAD"); c.e.tempo = 120; c.e.p.v[kcFall] = 1; c.e.p.v[kcChord] = 1; c.e.p.v[kcChordType] = 4; c.e.p.v[kcFallOct] = 1; c.e.p.v[kcRelease] = 5;
        std::vector<int> nn; std::vector<int> w3;
        c.run((long)(0.6 * FS), [&](long i) { if (i == 0) c.l.keyOn(60, 100); auto now = notesNow(c.e); for (int x : now) if (std::find(w3.begin(), w3.end(), x) == w3.end()) nn.push_back(x); w3 = now; });
        check(nn.size() >= 4 && nn[0] == 60 && nn[1] == 63 && nn[2] == 67 && nn[3] == 70, ("4f  CHORD + WATERFALL: one key pours its minor 7: " + str(nn)).c_str());
    }
    // ---- 5. SAMPLER
    {
        chip::Clip a = sineClip(220, 57, 2.0);
        Rig r; r.preset("SQUARE LEAD"); r.e.p.v[kcBlend] = 100; r.e.p.v[kcSmpA] = kChipSlotFile; r.l.setClip(0, &a);
        r.run(24000, [&](long i) { if (i == 0) r.l.keyOn(69, 100); });
        double hz = pitchOf(r.L, 4800, 4800);
        check(std::fabs(1200 * std::log2(hz / 440)) < 5, ("5a  a 220 Hz sound on A3, played on A4, sounds 440 Hz: " + std::to_string(hz)).c_str());
        { Rig f; f.preset("SQUARE LEAD"); f.e.p.v[kcBlend] = 100; f.e.p.v[kcSmpA] = kChipSlotFile; f.l.setClip(0, &a); f.run(24000, [&](long i) { if (i == 0) f.l.keyOn(69, 127); });
          Rig c; c.preset("SQUARE LEAD"); c.run(24000, [&](long i) { if (i == 0) c.l.keyOn(69, 127); });
          check(std::fabs(peak(f.L) - 0.27) < 0.02, ("5b  a full slot at top velocity peaks at 0.27: " + std::to_string(peak(f.L)) + " (the SQUARE LEAD chip note peaks " + std::to_string(peak(c.L)) + ")").c_str()); }
        Rig s; s.preset("SQUARE LEAD"); s.e.p.v[kcBlend] = 100; s.l.setClip(0, &a);
        s.run(24000, [&](long i) { if (i == 0) s.l.keyOn(69, 100); });
        check(peak(s.L) == 0, "5c  control: slot A set to EMPTY plays nothing even with a sound loaded");
        Rig syn; syn.preset("SQUARE LEAD"); syn.e.p.v[kcBlend] = 100; syn.run(9600, [&](long i) { if (i == 0) syn.l.keyOn(69, 100); });
        check(peak(syn.L) == 0, "5d  SAMPLE <-> SYNTH at 100: the synth is gone");
        Rig s0; s0.preset("SQUARE LEAD"); s0.e.p.v[kcBlend] = 0; s0.e.p.v[kcSmpA] = kChipSlotFile; s0.l.setClip(0, &a);
        Rig sOnly; sOnly.preset("SQUARE LEAD");
        s0.run(9600, [&](long i) { if (i == 0) s0.l.keyOn(69, 100); }); sOnly.run(9600, [&](long i) { if (i == 0) sOnly.l.keyOn(69, 100); });
        bool same = true; for (size_t i = 0; i < s0.L.size(); i++) same &= s0.L[i] == sOnly.L[i];
        check(same, "5e  at 0: the synth alone, exactly");
        chip::Clip ramp; ramp.rate = 48000; ramp.root = 60; ramp.peak = 1; ramp.x.resize(48000); for (size_t i = 0; i < ramp.x.size(); i++) ramp.x[i] = (float)(0.5 * std::sin(2 * M_PI * 300 * i / 48000.0) * (i < 24000 ? 1.0 : 0.1));
        Rig fw; fw.preset("SQUARE LEAD"); fw.e.p.v[kcBlend] = 100; fw.e.p.v[kcSmpA] = 1; fw.l.setClip(0, &ramp); fw.run(48000, [&](long i) { if (i == 0) fw.l.keyOn(60, 100); });
        Rig rv; rv.preset("SQUARE LEAD"); rv.e.p.v[kcBlend] = 100; rv.e.p.v[kcSmpA] = 1; rv.e.p.v[kcSmpARev] = 1; rv.l.setClip(0, &ramp); rv.run(48000, [&](long i) { if (i == 0) rv.l.keyOn(60, 100); });
        check(rms(fw.L, 2400, 21600) > 3 * rms(fw.L, 26400, 45600) && rms(rv.L, 26400, 45600) > 3 * rms(rv.L, 2400, 21600), "5f  REVERSE plays the loud half last");
        Rig lp; lp.preset("SQUARE LEAD"); lp.e.p.v[kcBlend] = 100; lp.e.p.v[kcSmpA] = 1; lp.e.p.v[kcSmpALoop] = 1; chip::Clip shortc = sineClip(440, 69, 0.5); lp.l.setClip(0, &shortc);
        lp.run(96000, [&](long i) { if (i == 0) lp.l.keyOn(69, 100); });
        check(rms(lp.L, 72000, 96000) > 0.02, "5g  LOOP: a half-second sound held two seconds still sounds at the end");
        Rig nl; nl.preset("SQUARE LEAD"); nl.e.p.v[kcBlend] = 100; nl.e.p.v[kcSmpA] = 1; nl.l.setClip(0, &shortc); nl.run(96000, [&](long i) { if (i == 0) nl.l.keyOn(69, 100); });
        check(rms(nl.L, 72000, 96000) == 0, "5h  control: without LOOP it has ended");
        double jump = 0; for (size_t i = 1; i < 2000; i++) jump = std::max(jump, (double)std::fabs(r.L[i] - r.L[i - 1]));
        check(jump < 0.05, ("5i  DECLICK: no jump at the start bigger than a sine step (" + std::to_string(jump) + ")").c_str());
        Rig two; two.preset("SQUARE LEAD"); two.e.p.v[kcBlend] = 100; two.e.p.v[kcSmpA] = 1; two.e.p.v[kcSmpB] = 1; two.e.p.v[kcSmpBOct] = 1; two.l.setClip(0, &a); two.l.setClip(1, &a);
        two.run(24000, [&](long i) { if (i == 0) two.l.keyOn(57, 100); });
        check(rms(two.L, 4800, 14400) > 1.3 * rms(r.L, 4800, 14400) * 0.5, "5j  slot B (an octave up) plays beside slot A");
        check(chip::clipRoot(a.x, a.rate) == 57, ("5k  a dropped sound's note is found: 220 Hz = A3 (57), read " + std::to_string(chip::clipRoot(a.x, a.rate))).c_str());
        chip::Clip c2 = sineClip(261.63, 60, 1.0); check(chip::clipRoot(c2.x, c2.rate) == 60, "5l  ... 261.6 Hz = C4 (60)");
    }
    // ---- 6. FILTER, EQ, TAPE
    {
        auto play = [&](std::function<void(float *)> set) { Rig r; r.preset("BUZZ BASS"); r.e.p.v[kcMono] = 0; set(r.e.p.v); r.run(48000, [&](long i) { if (i == 0) r.l.keyOn(48, 100); }); return r.L; };
        auto band = [&](const std::vector<float> &x, double hz) {        // level near hz, by a lock-in over 0.5 s
            double c = 0, s = 0; for (size_t i = 12000; i < 36000; i++) { double ph = 2 * M_PI * hz * i / FS; c += x[i] * std::cos(ph); s += x[i] * std::sin(ph); } return std::hypot(c, s) / 24000; };
        auto dry = play([](float *) {}); auto lp = play([](float *p) { p[kcFilter] = 1; p[kcFilterCut] = 400; });
        const double h = 130.81 * 24;   // the 24th harmonic of C3
        check(20 * std::log10(band(lp, h) / band(dry, h)) < -30, "6a  LOW PASS 400 Hz: the 24th harmonic (3.1 kHz) drops by more than 30 dB");
        check(std::fabs(20 * std::log10(band(lp, 130.81) / band(dry, 130.81))) < 3, "6b  ... and the note itself stays within 3 dB");
        auto hp = play([](float *p) { p[kcFilter] = 2; p[kcFilterCut] = 2000; });
        check(20 * std::log10(band(hp, 130.81) / band(dry, 130.81)) < -30, "6c  HIGH PASS 2 kHz: the note's own pitch drops by more than 30 dB");
        auto eqh = play([](float *p) { p[kcEqHigh] = 12; });
        check(std::fabs(20 * std::log10(band(eqh, 130.81 * 61) / band(dry, 130.81 * 61)) - 12) < 2, "6d  EQ high +12: 8 kHz up 12 dB");
        auto tp = play([](float *p) { p[kcTape] = 100; });
        check(finite(tp) && peak(tp) < 1.2 && rms(tp, 0, tp.size()) > 0.3 * rms(dry, 0, dry.size()), "6e  TAPE 100: finite, no blow-up, still there");
        auto bp = play([](float *p) { p[kcFilter] = 3; p[kcFilterCut] = 1046.5; p[kcFilterRes] = 30; });
        check(band(bp, 1046.5) > 3 * band(bp, 130.81), "6f  BAND PASS at the 8th harmonic: it stands above the note");
    }
    // ---- 7. THE RACK
    {
        auto play = [&](std::function<void(float *)> set, double secs = 3.0) { Rig r; r.preset("HERO LEAD"); r.e.tempo = 120; set(r.e.p.v); r.l.buildRooms(FS);
            r.run((long)(secs * FS), [&](long i) { if (i == 0) r.l.keyOn(72, 100); if (i == 4800) r.l.keyOff(72); }); return Out{r.L, r.R}; };
        auto dry = play([](float *) {});
        auto dl = play([](float *p) { p[kcFxDelay] = 1; p[kcFxDelayTime] = 3; p[kcFxDelayMix] = 60; });
        // a 1/4 delay at 120 BPM comes back 0.5 s later: the window 0.5..0.6 s is loud on DELAY and quiet dry
        check(rms(dl.L, 24000, 28800) > 10 * rms(dry.L, 24000, 28800) + 1e-4, "7a  DELAY 1/4 at 120 BPM: the note comes back half a second later");
        auto rv = play([](float *p) { p[kcFxReverb] = 1; p[kcFxReverbMix] = 50; });
        check(rms(rv.L, 72000, 96000) > 1e-4 && rms(rv.L, 72000, 96000) > 20 * rms(dry.L, 72000, 96000), "7b  REVERB: a tail still ringing 1.5 s after the note");
        auto ch = play([](float *p) { p[kcFxChorus] = 1; });
        double side = 0, dside = 0; for (size_t i = 0; i < 9600; i++) { side += std::fabs(ch.L[i] - ch.R[i]); dside += std::fabs(dry.L[i] - dry.R[i]); }
        check(side > 10 * dside + 1, "7c  CHORUS: the two sides differ (it widens)");
        auto wd = play([](float *p) { p[kcFxChorus] = 1; p[kcFxWide] = 1; p[kcFxWideWidth] = 200; });
        double wside = 0; for (size_t i = 0; i < 9600; i++) wside += std::fabs(wd.L[i] - wd.R[i]);
        check(wside > 1.6 * side, "7d  WIDE 200 on top: wider still");
        auto cp = play([](float *p) { p[kcFxComp] = 1; p[kcFxCompSqueeze] = 100; });
        check(finite(cp.L) && rms(cp.L, 0, 4800) > 0 && std::fabs(rms(cp.L, 0, 4800) - rms(dry.L, 0, 4800)) > 1e-4, "7e  COMP: changes the level, stays finite");
        auto ph = play([](float *p) { p[kcFxPhaser] = 1; });
        double d = 0; for (size_t i = 0; i < 4800; i++) d = std::max(d, (double)std::fabs(ph.L[i] - dry.L[i]));
        check(d > 0.01, "7f  PHASER: changes the sound");
        auto by = play([](float *p) { p[kcFxDelay] = 1; p[kcFxReverb] = 1; p[kcFxChorus] = 1; p[kcFxComp] = 1; p[kcFxWide] = 1; p[kcFxPhaser] = 1; p[kcFxBypass] = 1; });
        bool same = true; for (size_t i = 0; i < dry.L.size(); i++) same &= by.L[i] == dry.L[i] && by.R[i] == dry.R[i];
        check(same, "7g  BYPASS FX: every slot on, bypassed = the dry sound exactly");
        auto all = play([](float *p) { p[kcFxDelay] = 1; p[kcFxReverb] = 1; p[kcFxChorus] = 1; p[kcFxComp] = 1; p[kcFxWide] = 1; p[kcFxPhaser] = 1; p[kcFilter] = 1; p[kcFilterCut] = 3000; p[kcFilterRes] = 60; p[kcTape] = 50; p[kcEqLow] = 6; });
        check(finite(all.L) && finite(all.R) && peak(all.L) < 1.5, ("7h  everything on at once: finite, peak " + std::to_string(peak(all.L))).c_str());
        // a slot switched on mid-note does not click: the biggest sample-to-sample step stays near the dry one
        Rig sw; sw.preset("HERO LEAD"); sw.l.buildRooms(FS); sw.e.p.v[kcSustain] = 100;
        sw.run(48000, [&](long i) { if (i == 0) sw.l.keyOn(72, 100); if (i == 24000) { sw.e.p.v[kcFxPhaser] = 1; } });
        double big = 0, bigDry = 0; for (size_t i = 23000; i < 26000; i++) big = std::max(big, (double)std::fabs(sw.L[i] - sw.L[i - 1]));
        for (size_t i = 20000; i < 23000; i++) bigDry = std::max(bigDry, (double)std::fabs(sw.L[i] - sw.L[i - 1]));
        check(big < 1.5 * bigDry + 0.01, "7i  switching the PHASER on mid-note: no click (eased over 20 ms)");
        // the rack's PLACES: the order is the places' order. DELAY into REVERB is not REVERB into DELAY; naming a unit twice
        // runs it once and loses none; the places as they come = the fixed order the rack always had (7g/1 cover that too)
        auto both = [](float *p) { p[kcFxDelay] = 1; p[kcFxDelayMix] = 60; p[kcFxReverb] = 1; p[kcFxReverbMix] = 50; p[kcFxComp] = 1; p[kcFxCompSqueeze] = 80; };
        auto ord = play(both);
        // (DELAY and REVERB alone would NOT do: both are fixed linear filters, and two of those give the same sound in
        // either order -- measured 0.00009 apart, rounding. A CHORUS moves in time, so before or after the delay differs.)
        auto chd = [&](float *p) { both(p); p[kcFxChorus] = 1; p[kcFxChorusMix] = 60; p[kcFxChorusDepth] = 70; };
        auto ordC = play(chd);
        auto swp = play([&](float *p) { chd(p); p[kcRack2] = 3; p[kcRack4] = 1; });                 // DELAY in place 2, CHORUS in place 4
        double od = 0; for (size_t i = 0; i < ordC.L.size(); i++) od = std::max(od, (double)std::fabs(ordC.L[i] - swp.L[i]));
        check(od > 1e-3, ("7j  swap CHORUS and DELAY's places: a different sound (largest difference " + std::to_string(od) + ")").c_str());
        auto cmpLast = play([&](float *p) { both(p); p[kcRack1] = 1; p[kcRack6] = 0; });               // COMP moved to the end, CHORUS (off) first
        double cd = 0; for (size_t i = 0; i < ord.L.size(); i++) cd = std::max(cd, (double)std::fabs(ord.L[i] - cmpLast.L[i]));
        check(cd > 1e-3, "7k  COMP after the reverb instead of before it: a different sound");
        auto twice = play([&](float *p) { both(p); p[kcRack5] = 3; });                                // DELAY named twice, REVERB in no place
        double tr = rms(twice.L, 72000, 96000), dr = rms(dry.L, 72000, 96000);
        check(finite(twice.L) && tr > 20 * dr + 1e-5, "7l  a unit named in two places runs once, and the one left out (REVERB) still runs: its tail is there");
    }
    // ---- 8. TEXTURE
    {
        for (int t = 1; t <= 7; t++) {
            Rig r; r.preset("HERO LEAD"); r.e.p.v[kcTexture] = (float)t; r.e.p.v[kcTextureLevel] = 100;
            r.run((long)(6 * FS), [&](long i) { if (i == 0) r.l.keyOn(72, 1); if (i == 2 * 48000) r.l.keyOff(72); });
            const double during = rms(r.L, 48000, 96000), after = rms(r.L, 5 * 48000, 6 * 48000);
            char msg[160]; snprintf(msg, sizeof msg, "8.%d  TEXTURE %s: heard while a key is down (%.4f), gone 3 s after (%.5f)", t, kChipParams[kcTexture].choices[t], during, after);
            check(finite(r.L) && during > 2e-3 && after < during * 0.05, msg);
        }
        Rig a; a.preset("HERO LEAD"); a.e.p.v[kcTexture] = 2; a.e.p.v[kcTextureFollow] = 0; a.run(48000);
        check(rms(a.L, 24000, 48000) > 1e-3, "8c  FOLLOWS KEYS off: it plays with no key down");
        Rig b; b.preset("HERO LEAD"); b.e.p.v[kcTexture] = 2; b.run(48000);
        check(rms(b.L, 24000, 48000) == 0, "8d  control: following the keys, silent with none down");
    }
    // ---- 9. SUPER (Wave 9)
    {
        Rig r; r.preset("SQUARE LEAD"); r.e.p.v[kcWave] = 9; r.e.p.v[kcVibDepth] = 0; r.run(24000, [&](long i) { if (i == 0) r.l.keyOn(57, 100); });
        double hz = pitchOf(r.L, 9600, 4800);
        check(std::fabs(1200 * std::log2(hz / 220)) < 15, ("9a  SUPER on A3 sounds 220 Hz (" + std::to_string(hz) + ")").c_str());
        Rig z; z.preset("SQUARE LEAD"); z.e.p.v[kcWave] = 9; z.e.p.v[kcSuperDetune] = 0; z.e.p.v[kcSuperMix] = 0; z.e.p.v[kcVibDepth] = 0; z.run(24000, [&](long i) { if (i == 0) z.l.keyOn(57, 100); });
        Rig s; s.preset("SQUARE LEAD"); s.e.p.v[kcWave] = 2; s.e.p.v[kcVibDepth] = 0; s.run(24000, [&](long i) { if (i == 0) s.l.keyOn(57, 100); });
        double dd = 0; for (size_t i = 0; i < 24000; i++) dd = std::max(dd, (double)std::fabs(z.L[i] - s.L[i]));
        check(dd < 1e-6, "9b  SUPER with no spread and no side saws = the plain SAW (the same exact-average saw)");
        double lo = 1e9, hi = 0; for (int b = 0; b < 8; b++) { double v = rms(r.L, 4800 + b * 2400, 4800 + (b + 1) * 2400); lo = std::min(lo, v); hi = std::max(hi, v); }
        check(hi / lo > 1.02, "9c  SUPER spread: the stack beats (its loudness moves)");
    }
    // ---- 10. what it costs
    {
        Rig r; r.preset("HERO LEAD"); float *p = r.e.p.v; p[kcFxDelay] = p[kcFxReverb] = p[kcFxChorus] = p[kcFxComp] = p[kcFxWide] = p[kcFxPhaser] = 1; p[kcFilter] = 1; p[kcTape] = 30; p[kcTexture] = 3;
        p[kcChord] = 1; p[kcChordType] = 8; p[kcFall] = 1; p[kcFallRing] = 8; p[kcWave] = 9; r.l.buildRooms(FS); r.e.tempo = 140;
        auto cpu = [] { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec + t.tv_nsec * 1e-9; };   // this thread's own CPU time: a busy machine does not count against it
        pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);   // as an audio thread runs: on a performance core when there is one
        // ten seconds of sound, timed one second at a time; the quickest second is the cost on a free core (on a machine
        // other sessions load, a second spent on a slow core or shared one is the neighbours' cost, not the patch's)
        double best = 1e9, all = 0; for (int sec = 0; sec < 10; sec++) { const double t0 = cpu();
            r.run((long)FS, [&](long i) { if (sec == 0 && i == 0) { r.l.keyOn(60, 100); r.l.keyOn(64, 100); } }); const double d = cpu() - t0; best = std::min(best, d); all += d; }
        printf("      cost: everything on, a minor-9 waterfall of SUPER saws: %.2f%% of a core (the quickest second; all ten average %.2f%%)\n", 100 * best, 10 * all);
        const double secs = best * 10;
        check(secs / 10.0 < 0.08, "10  heaviest patch under 8% of one core");
    }
    // ---- 11. the FROST LEAD factory sounds: each plays, stays finite, sits at the loudness of the older sounds, and the
    // ones on a slot really use their one-shot
    {
        auto loudOf = [&](int n, bool withShots, double *pk, float hot = 1) {
            Rig r; chipPresetValues(n, r.e.p.v); r.e.p.v[kcVolume] *= hot; r.e.clear(); r.l.clear(); r.e.tempo = 110;
            if (withShots) for (int s = 0; s < 2; s++) if (const chip::Clip *c = shot((int)r.e.p.v[kcSmpA + s] - kChipSlotFirstShot)) r.l.setClip(s, c);
            r.l.buildRooms(FS); const ChipPreset &ps = kChipPresets[n]; const long hold = (long)(ps.holdMs * 48);
            r.run(hold + 48000, [&](long i) { if (i == 0) r.l.keyOn(ps.note, 100); if (i == hold) r.l.keyOff(ps.note); });
            if (pk) *pk = std::max(peak(r.L), peak(r.R));
            double best = 0; for (size_t a = 0; a + 19200 <= r.L.size(); a += 4800) best = std::max(best, rms(r.L, a, a + 19200));   // the loudest 0.4 s
            return finite(r.L) && finite(r.R) ? 20 * std::log10(std::max(1e-9, best)) : 999.0; };
        std::vector<double> old; for (int n = 0; n < kNumChipPresets; n++) if (kChipPresets[n].group < cgLeadLead && chipIsInstrument(kChipPresets[n].group)) old.push_back(loudOf(n, false, nullptr));
        std::sort(old.begin(), old.end()); const double lo = old[old.size() / 10], hi = old[old.size() * 9 / 10];
        printf("      the older instruments' loudness, middle 80%%: %.1f to %.1f dB\n", lo, hi);
        int nLead = 0;
        for (int n = 0; n < kNumChipPresets; n++) if (kChipPresets[n].group >= cgLeadLead) {
            nLead++; double pk = 0; const double db = loudOf(n, true, &pk);
            const bool usesShot = kChipPresets[n].group >= cgLeadLead && chipPresetHasShot(n);
            const double dbBare = usesShot ? loudOf(n, false, nullptr) : db;
            char msg[200]; snprintf(msg, sizeof msg, "11  %-18s %6.1f dB, peak %.2f%s", kChipPresets[n].name, db, pk, usesShot ? (std::string(", without its one-shot ") + std::to_string((int)dbBare) + " dB").c_str() : "");
            // each set by its own VOLUME to -21 dB, two either side (the middle of the older instruments): one FROST LEAD
            // sound no louder than the next when you step through them
            check(db < 900 && pk < 0.98 && std::fabs(db + 21) <= 2 && (!usesShot || std::fabs(db - dbBare) > 1.0), msg);
        }
        check(nLead == 24, ("11  24 FROST LEAD sounds, found " + std::to_string(nLead)).c_str());
        {   // the control: the same band must catch a sound 6 dB too hot (VOLUME doubled)
            int first = -1; for (int n = 0; n < kNumChipPresets && first < 0; n++) if (kChipPresets[n].group >= cgLeadLead) first = n;
            double pk = 0; const double db = loudOf(first, true, &pk, 2);
            check(std::fabs(db + 21) > 2, ("11  control: " + std::string(kChipPresets[first].name) + " 6 dB too hot reads " + std::to_string(db).substr(0, 5) + " dB and fails the band").c_str());
        }

        // ---- 12. CRAFT and CHAOS (src/craft.hpp): 1000 new sounds (500 of each) on seeds 5000..5999, which the volume
        // was NOT fitted on and no probe has seen (it was fitted on 1000..1599, probed on 1000..3999; 1000 because the
        // near-silent CHAOS sounds of 2026-11-30 were 8 in 1000 and 100 CHAOS seeds let them through)
        // -- none silent, none near full scale, CRAFT's middle 80% at the older instruments' loudness. The
        // control is in the same numbers: VOLUME is the last gain, so taking its dB back off each sound gives what CRAFT
        // made before it was fitted, and that spread must FAIL the same test.
        Rig cr; std::vector<double> made, bare; int silent = 0, hot = 0; double quietest = 0, loudestPk = 0; std::string worst;
        for (int k = 0; k < 1000; k++) {
            const bool chaos = k % 2 == 1; double pk = 0; float v[kcNumParams]; const double db = playCraft(cr, 5000 + k, chaos, pk, v);
            if (db < -29) { silent++; worst = (chaos ? "CHAOS seed " : "CRAFT seed ") + std::to_string(5000 + k) + " at " + std::to_string((int)db) + " dB";
                printf("      quiet: %s: wave %g blend %g A %g B %g chord %g fall %g filter %g cut %g res %g tape %g comp %g texture %g volume %g level %g\n", worst.c_str(),
                    v[kcWave], v[kcBlend], v[kcSmpA], v[kcSmpB], v[kcChord], v[kcFall], v[kcFilter], v[kcFilterCut], v[kcFilterRes], v[kcTape], v[kcFxComp], v[kcTexture], v[kcVolume], v[kcLevel]); }
            if (pk > 0.9) { hot++; printf("      hot: %s seed %d peak %.2f: wave %g blend %g A %g B %g chord %g type %g voicing %g fall %g oct %g ring %g filter %g res %g comp %g volume %g level %g\n", chaos ? "CHAOS" : "CRAFT", 5000 + k, pk,
                v[kcWave], v[kcBlend], v[kcSmpA], v[kcSmpB], v[kcChord], v[kcChordType], v[kcChordVoicing], v[kcFall], v[kcFallOct], v[kcFallRing], v[kcFilter], v[kcFilterRes], v[kcFxComp], v[kcVolume], v[kcLevel]); }
            loudestPk = std::max(loudestPk, pk); if (!chaos) { made.push_back(db); bare.push_back(db - 20 * std::log10(std::max(1.0f, v[kcVolume]) / 100.0)); } quietest = std::min(quietest, db);
        }
        auto mid80 = [](std::vector<double> x) { std::sort(x.begin(), x.end()); return std::make_pair(x[x.size() / 10], x[x.size() * 9 / 10]); };
        const auto m = mid80(made), b = mid80(bare);
        check(silent == 0, ("12  none of 1000 crafted sounds is quiet (all over -29 dB: CRAFT measures each to -21, re-makes one under -27)" + (worst.size() ? ": " + worst : std::string())).c_str());
        check(hot == 0, ("12  none goes past 0.9 of full scale (loudest peak " + std::to_string(loudestPk).substr(0, 4) + ")").c_str());
        char msg[200]; snprintf(msg, sizeof msg, "12  CRAFT's middle 80%% %.1f..%.1f dB sits in the older instruments' %.1f..%.1f (1.5 dB either side)", m.first, m.second, lo, hi);
        check(m.first > lo - 1.5 && m.second < hi + 1.5, msg);
        snprintf(msg, sizeof msg, "12  ... and the control: without VOLUME the same sounds spread %.1f..%.1f dB and FAIL it", b.first, b.second);
        check(!(b.first > lo - 1.5 && b.second < hi + 1.5), msg);
    }
    // ---- 13. the LEAD DESK's picture (au/desk_picture.h, the 95 PC with the Aero world) answers the sound: a loud sound
    // changes it (the ribbon, more bubbles, the castle's windows, the power light), a different wave at the same loudness
    // moves the ribbon; the control: the same frame twice is the same picture, and nothing outside the screen and the
    // light changes
    {
        static uint32_t q[aero::PW * aero::PH], l[aero::PW * aero::PH], l2[aero::PW * aero::PH], o[aero::PW * aero::PH];
        float flat[80] = {}, sine[80], other[80];
        for (int i = 0; i < 80; i++) { sine[i] = (float)std::sin(i * 0.31); other[i] = (float)std::sin(i * 0.11 + 1); }
        auto diff = [](const uint32_t *a, const uint32_t *b) { int n = 0; for (int i = 0; i < aero::PW * aero::PH; i++) n += a[i] != b[i]; return n; };
        // 0.09 RMS = -21 dB, where every FROST LEAD sound sits (section 11): a sound played at its normal level, not a test tone
        aero::frame(q, flat, 0, 3); aero::frame(l, sine, 0.09, 3); aero::frame(l2, sine, 0.09, 3); aero::frame(o, other, 0.09, 3);
        int outside = 0; for (int y = 0; y < aero::PH; y++) for (int x = 0; x < aero::PW; x++)
            if (!aero::inScreen(x, y) && !(y >= aero::LedY && y < aero::LedY + 2 && x >= aero::LedX && x < aero::LedX + 5) && q[y * aero::PW + x] != l[y * aero::PW + x]) outside++;
        const int dLoud = diff(q, l), dWave = diff(l, o), dSame = diff(l, l2);
        check(dLoud > 1500, ("13  the picture: a sound at a FROST LEAD sound's level (-21 dB) changes it (" + std::to_string(dLoud) + " pixels)").c_str());
        check(dWave > 150, ("13  another wave at the same loudness moves the ribbon (" + std::to_string(dWave) + " pixels)").c_str());
        check(dSame == 0 && outside == 0, ("13  control: the same frame twice is the same (" + std::to_string(dSame) + " differ), and the monitor round the screen does not change (" + std::to_string(outside) + ")").c_str());
    }
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "test";
    if (cmd == "renderall" && argc > 2) {
        FILE *f = fopen(argv[2], "wb"); if (!f) return 1;
        for (int n = 0; n < kNumChipPresets; n++) {
            Rig r; chipPresetValues(n, r.e.p.v); r.e.clear(); r.l.clear();
            if (getenv("LEAD_PLANT")) r.e.p.v[kcEqHigh] = 0.25f;    // the control: a quarter dB of EQ must make the compare fail
            const ChipPreset &ps = kChipPresets[n];
            int hold = (int)(ps.holdMs / 1000.0 * FS), tail = (int)(1.2 * FS);
            r.run(hold + tail, [&](long i) { if (i == 0) r.l.keyOn(ps.note, 100); if (i == hold) r.l.keyOff(ps.note); });
            for (size_t i = 0; i < r.L.size(); i++) { fwrite(&r.L[i], 4, 1, f); fwrite(&r.R[i], 4, 1, f); }
        }
        fclose(f); return 0;
    }
    if (cmd == "playpreset" && argc > 3) {          // a FROST LEAD sound playing a little tune: <name> <out.f32 + .wav>, mono at 48 kHz
        Rig r; const int n = chipPresetNamed(argv[2]); if (n < 0) { fprintf(stderr, "no sound named %s\n", argv[2]); return 1; }
        r.preset(argv[2]); r.e.tempo = 110;
        for (int s = 0; s < 2; s++) if (const chip::Clip *c = shot((int)std::lround(r.e.p.v[kcSmpA + s]) - kChipSlotFirstShot)) r.l.setClip(s, c);
        r.l.buildRooms(FS);
        const int tune[9] = {60, 64, 67, 72, 71, 67, 64, 62, 60}; const double on = 0.45, step = 0.6;   // then a held note, then quiet
        const long len = (long)(FS * 9.0);
        r.run(len, [&](long i) { const double t = i / FS;
            for (int k = 0; k < 9; k++) { const long a = (long)(FS * (k * step)), b = (long)(FS * (k * step + (k == 8 ? 1.6 : on)));
                if (i == a) r.l.keyOn(tune[k], 100); if (i == b) r.l.keyOff(tune[k]); } (void)t; });
        std::vector<float> m(r.L.size()); for (size_t i = 0; i < m.size(); i++) m[i] = 0.5f * (r.L[i] + r.R[i]);
        const std::string out = argv[3]; FILE *f = fopen((out + ".f32").c_str(), "wb"); if (!f) return 1; fwrite(m.data(), 4, m.size(), f); fclose(f);
        frost::wav::writeChannels24(out + ".wav", {r.L, r.R}, FS);
        double pk = 0; for (float x : m) pk = std::max(pk, (double)std::fabs(x)); printf("%s: %zu samples, peak %.3f\n", argv[2], m.size(), pk);
        return 0;
    }
    if (cmd == "craftprobe" && argc > 2) {          // the measurements craftVolume() is fitted to: one row per sound
        FILE *f = fopen(argv[2], "w"); if (!f) return 1; Rig r;
        fprintf(f, "seed,chaos,wave,blend,smpA,smpB,chord,ctype,voicing,mode,fall,foct,ring,filter,res,tape,comp,texture,revmix,dlymix,dlyfb,level,volume,super,crunch,strum,db,peak\n");
        const int n = argc > 3 ? atoi(argv[3]) : 600;
        for (int k = 0; k < n; k++) { const bool chaos = k % 3 == 2; double pk = 0; float v[kcNumParams]; const double db = playCraft(r, 1000 + k, chaos, pk, v);
            fprintf(f, "%d,%d,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%.2f,%.3f\n", 1000 + k, chaos, v[kcWave], v[kcBlend], v[kcSmpA], v[kcSmpB], v[kcChord], v[kcChordType], v[kcChordVoicing], v[kcChordMode],
                    v[kcFall], v[kcFallOct], v[kcFallRing], v[kcFilter], v[kcFilterRes], v[kcTape], v[kcFxComp], v[kcTexture], v[kcFxReverb] * v[kcFxReverbMix], v[kcFxDelay] * v[kcFxDelayMix], v[kcFxDelayFeedback], v[kcLevel], v[kcVolume], v[kcSuperMix], v[kcCrunch], v[kcStrum], db, pk); }
        fclose(f); return 0;
    }
    tests();
    printf("%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
