// FROST CHOIR LEAD offline: checks of the pedal's ears (and, once the engine is built, the whole pedal), and renders of
// his own takes through it. Nothing is played aloud.
//   clang++ -std=c++17 -O2 -arch arm64 -framework Accelerate -o build/choirleadtest tools/choirleadtest.cpp
//   build/choirleadtest notes "<folder of note folders>"     score the tracker on labelled one-shots (folder name = note)
//   build/choirleadtest ears                                  the tracker on notes and strums of known pitch
//   build/choirleadtest engine                                the whole pedal: silence, reset, block sizes, rates, levels, CPU
//   build/choirleadtest real                                  the whole pedal on HIS real strum and banjo take (register, notes)
//   build/choirleadtest render in.wav out.wav [Knob=value ...] his take through the pedal (24-bit stereo), knobs by name
#include "../src/choirlead.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <functional>
#include <map>
#include "../../FrostTuner/src/frost_tuner.hpp"   // a second, differently built ear (YIN) to check the first against
#include <string>

using namespace choirlead;

static int noteNumber(const std::string &name) {                  // "A#2" -> 46
    static const char *N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    for (int pc = 11; pc >= 0; pc--) {
        size_t l = strlen(N[pc]);
        if (name.compare(0, l, N[pc]) == 0 && name.size() > l && (isdigit(name[l]) || name[l] == '-')) return 12 * (atoi(name.c_str() + l) + 1) + pc;
    }
    return -1;
}
static std::vector<std::string> list(const std::string &dir, bool dirs) {
    std::vector<std::string> out; DIR *d = opendir(dir.c_str()); if (!d) return out;
    while (dirent *e = readdir(d)) { if (e->d_name[0] == '.') continue; bool isDir = e->d_type == DT_DIR; if (isDir == dirs) out.push_back(e->d_name); }
    closedir(d); std::sort(out.begin(), out.end()); return out;
}

// run the tracker over a file, frame by frame: what the lead was
struct LeadFrame { double t; bool live; float hz; float level; int notes; };
static Tuning gTune;
static std::vector<LeadFrame> track(const std::vector<float> &x, double rate) {
    NoteTracker nt; nt.tune = gTune; nt.prepare(rate); LeadPicker lp; lp.tune = gTune; lp.reset();
    std::vector<LeadFrame> out;
    for (size_t i = 0; i < x.size(); i++)
        if (nt.push(x[i])) { lp.update(nt); out.push_back({(double)i / rate, lp.leadIsLive(), lp.leadPitch(), lp.leadLevel(), nt.noteCount()}); }
    return out;
}

static int notes(const std::string &root) {
    int files = 0, framesLive = 0, framesRight = 0, framesOct = 0, framesOther = 0, missed = 0;
    std::vector<double> firstRight, centsErr;
    std::map<std::string, std::string> perNote;
    for (const std::string &nd : list(root, true)) {
        int want = noteNumber(nd); if (want < 0) continue;
        int nf = 0, nr = 0, nl = 0;
        for (const std::string &f : list(root + "/" + nd, false)) {
            std::vector<float> x; double rate;
            if (!frost::wav::readMono(root + "/" + nd + "/" + f, x, rate)) { printf("cannot read %s\n", f.c_str()); continue; }
            files++; nf++;
            // the pluck: the first sample over 1/10 of the file's peak
            float pk = 0; for (float v : x) pk = std::max(pk, std::fabs(v));
            size_t on = 0; while (on < x.size() && std::fabs(x[on]) < 0.1f * pk) on++;
            const double tOn = (double)on / rate;
            bool got = false; int live = 0, right = 0;
            for (const LeadFrame &l : track(x, rate)) {
                if (l.t < tOn || !l.live) continue;
                live++;
                const double m = 69 + 12 * std::log2(l.hz / 440.0), d = m - want;
                const double dn = std::fabs(d - 12 * std::round(d / 12));
                if (std::fabs(d) < 0.5) { right++; centsErr.push_back(100 * d); if (!got) { got = true; firstRight.push_back(l.t - tOn); } }
                else if (dn < 0.5) framesOct++;
                else framesOther++;
                if (std::fabs(d) >= 0.5 && getenv("SHOW")) printf("    %s %s t=%.2f lead %.1f Hz (%+.1f st) level %.4f\n", nd.c_str(), f.c_str(), l.t - tOn, l.hz, d, l.level);
            }
            if (!got) { missed++; if (getenv("MISSED")) printf("  never right: %s/%s\n", nd.c_str(), f.c_str()); }
            framesLive += live; framesRight += right; nl += live; nr += right;
        }
        char b[96]; snprintf(b, sizeof b, "%2d files, %5.1f%% of live frames right", nf, nl ? 100.0 * nr / nl : 0); perNote[nd] = b;
    }
    for (auto &kv : perNote) printf("  %-4s %s\n", kv.first.c_str(), kv.second.c_str());
    std::sort(firstRight.begin(), firstRight.end()); std::vector<double> ae; for (double c : centsErr) ae.push_back(std::fabs(c)); std::sort(ae.begin(), ae.end());
    auto pct = [](const std::vector<double> &v, double p) { return v.empty() ? NAN : v[std::min(v.size() - 1, (size_t)(p * v.size()))]; };
    printf("files %d, never right %d\n", files, missed);
    printf("live frames %d: right note %.2f%%, an octave off %.2f%%, another note %.2f%%\n", framesLive, 100.0 * framesRight / framesLive, 100.0 * framesOct / framesLive, 100.0 * framesOther / framesLive);
    printf("pluck -> first right frame: median %.1f ms, 90%% %.1f ms, worst %.1f ms\n", 1000 * pct(firstRight, 0.5), 1000 * pct(firstRight, 0.9), 1000 * (firstRight.empty() ? NAN : firstRight.back()));
    printf("cents off (right frames): median %.1f, 95%% %.1f\n", pct(ae, 0.5), pct(ae, 0.95));
    return 0;
}

static std::vector<float> pluck(const std::vector<double> &hz, double rate, double secs, double amp);
static int trace(const std::string &path) {
    std::vector<float> x; double rate;
    if (path == "strum") { rate = 48000; x = pluck({110.0, 164.81, 220.0, 277.18}, rate, 1.2, 0.3); }
    else if (!frost::wav::readMono(path, x, rate)) return 1;
    NoteTracker nt; nt.prepare(rate); LeadPicker lp; lp.reset(); int k = 0;
    for (size_t i = 0; i < x.size(); i++) if (nt.push(x[i])) {
        lp.update(nt);
        static const bool every = getenv("EVERY") != nullptr;
        if (k++ % (every ? 1 : 6)) continue;
        printf("%6.3f %6.1fdB lead %s %7.2f Hz |", i / rate, nt.windowDb(), lp.leadIsLive() ? "on " : "off", lp.leadPitch());
        if (every) { for (int t = 0; t < LeadPicker::kTracks; t++) { const auto &r = lp.track(t); if (r.live) printf(" [%s%.1f b%llu %s%s%.4f]", t == lp.leadIndex() ? "*" : "", r.midi, (unsigned long long)r.born, r.plucked ? "P" : "", r.overtone ? "O" : "", r.level); } printf(" atk%llu f%llu |", (unsigned long long)nt.lastAttackFrame(), (unsigned long long)nt.frameCount()); }
        for (int j = 0; j < nt.noteCount(); j++) printf(" %7.2f(%.4f)", nt.note(j).hz, nt.note(j).level);
        printf("\n");
    }
    return 0;
}

// a plucked string of known pitch: harmonics 1/h, each decaying faster the higher it is
static std::vector<float> pluck(const std::vector<double> &hz, double rate, double secs, double amp) {
    std::vector<float> x((size_t)(secs * rate), 0.f);
    for (double f : hz) for (int h = 1; h * f < 0.45 * rate && h <= 30; h++) {
        double a = amp / h / hz.size(), tau = 1.5 / (1 + 0.25 * h), ph = 0.37 * h;
        for (size_t i = 0; i < x.size(); i++) { double t = i / rate; x[i] += (float)(a * std::exp(-t / tau) * std::sin(2 * M_PI * h * f * t + ph)); }
    }
    return x;
}
static double medianLeadCents(const std::vector<float> &x, double rate, double wantHz, double from, double to, double *right = nullptr) {
    std::vector<double> c; int n = 0, r = 0;
    for (auto &l : track(x, rate)) if (l.t >= from && l.t <= to && l.live) { n++; double d = 1200 * std::log2(l.hz / wantHz); if (std::fabs(d) < 50) { r++; c.push_back(d); } }
    if (right) *right = n ? (double)r / n : 0;
    if (c.empty()) return NAN; std::sort(c.begin(), c.end()); return c[c.size() / 2];
}
static int failures = 0;
static void check(const char *what, bool ok, const std::string &got) { printf("%-86s %s  %s\n", what, ok ? "ok  " : "FAIL", got.c_str()); if (!ok) failures++; }
static std::string fmt(const char *f, ...) { char b[256]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }

static int ears() {
    for (double rate : {44100.0, 48000.0, 96000.0}) {
        double worst = 0, worstRight = 1; int worstM = 0;
        for (int m = 40; m <= 88; m += 3) {
            double hz = 440 * std::exp2((m - 69) / 12.0), right;
            double c = medianLeadCents(pluck({hz}, rate, 1.5, 0.3), rate, hz, 0.15, 1.4, &right);
            if (!(std::fabs(c) <= worst)) { worst = std::fabs(c); worstM = m; }
            worstRight = std::min(worstRight, right);
        }
        check(fmt("single plucked notes E2..E6 at %.1f kHz: median pitch within 3 cents, every frame the right note", rate / 1000).c_str(), worst < 3 && worstRight > 0.99, fmt("worst %.2f c (midi %d), worst share right %.3f", worst, worstM, worstRight));
    }
    // a strum: the lead is the top note; then a newer, lower note takes it
    {   const double rate = 48000; auto x = pluck({110.0, 164.81, 220.0, 277.18}, rate, 1.2, 0.3);   // A2 E3 A3 C#4, all at once
        double right; double c = medianLeadCents(x, rate, 277.18, 0.15, 1.1, &right);
        check("a strum A2 E3 A3 C#4: the choir sings the top note, C#4", right > 0.95, fmt("%.1f%% of frames, median %.1f c", 100 * right, c));
        auto y = x; auto z = pluck({196.0}, rate, 1.2, 0.3); y.resize(x.size() + z.size(), 0.f);
        for (size_t i = 0; i < z.size(); i++) y[(size_t)(0.6 * rate) + i] += z[i];
        double r2; medianLeadCents(y, rate, 196.0, 0.75, 1.7, &r2);
        check("then a G3 plucked under the ringing chord: the newest pluck leads", r2 > 0.9, fmt("%.1f%% of frames on G3", 100 * r2));
        double r3; medianLeadCents(x, rate, 110.0, 0.15, 1.1, &r3);
        check("control: the same strum is NOT read as its bottom note", r3 < 0.05, fmt("%.1f%% of frames on A2", 100 * r3));
    }
    // a note ringing in sympathy (no attack, 12 dB under) does not take the lead
    {   const double rate = 48000; auto x = pluck({220.0}, rate, 2.0, 0.3); auto z = pluck({146.83}, rate, 1.4, 0.075);
        for (size_t i = 0; i < z.size(); i++) { double t = i / rate, fade = std::min(1.0, t / 0.3); x[(size_t)(0.5 * rate) + i] += (float)(z[i] * fade); }
        double right; medianLeadCents(x, rate, 220.0, 0.15, 1.8, &right);
        check("a string waking slowly in sympathy, 12 dB under: the plucked A3 keeps the lead", right > 0.97, fmt("%.1f%% of frames on A3", 100 * right));
    }
    // silence and noise sing nothing
    {   const double rate = 48000; std::vector<float> x((size_t)rate * 2, 0.f); uint32_t r = 1;
        for (auto &v : x) { r = r * 1664525u + 1013904223u; v = 0.003f * ((r >> 8) / 8388608.f - 1.f); }
        int live = 0; for (auto &l : track(x, rate)) live += l.live;
        check("hiss at -55 dBFS: the choir sings no note", live == 0, fmt("%d live frames", live));
    }
    printf(failures ? "%d FAILED\n" : "all checks pass\n", failures);
    return failures ? 1 : 0;
}

// the bias on his own notes: this tracker against Frost Tuner's YIN, over the same frames
static int versusYin(const std::string &root) {
    std::vector<double> diff;
    for (const std::string &nd : list(root, true)) for (const std::string &f : list(root + "/" + nd, false)) {
        std::vector<float> x; double rate; if (!frost::wav::readMono(root + "/" + nd + "/" + f, x, rate)) continue;
        frosttune::Analyser an; an.prepare(rate); NoteTracker nt; nt.prepare(rate); LeadPicker lp; lp.reset();
        for (size_t i = 0; i < x.size(); i++) {
            an.push(&x[i], nullptr, 1);
            if (nt.push(x[i])) { lp.update(nt); if (nt.frameCount() % 8 == 0 && lp.leadIsLive() && i > rate * 0.2 && i < rate * 1.5) {
                frosttune::Reading r = an.analyse();
                if (r.pitched && r.clarity > 0.9f) { double d = 1200 * std::log2(lp.leadPitch() / r.hz); if (std::fabs(d) < 50) diff.push_back(d); } } }
        }
    }
    std::sort(diff.begin(), diff.end());
    printf("this tracker minus Frost Tuner's YIN on his notes, 0.2-1.5 s after the pluck: %zu readings, median %.2f c, 5%% %.2f, 95%% %.2f\n", diff.size(), diff[diff.size() / 2], diff[diff.size() / 20], diff[diff.size() * 19 / 20]);
    return 0;
}

// ---- the sweep: every switch in Tuning against his notes and the chord checks
struct Take { int want; std::vector<float> x; double rate; size_t on; };
static std::vector<Take> gTakes;
static void loadTakes(const std::string &root) {
    for (const std::string &nd : list(root, true)) { int want = noteNumber(nd); if (want < 0) continue;
        for (const std::string &f : list(root + "/" + nd, false)) { Take t; t.want = want; if (!frost::wav::readMono(root + "/" + nd + "/" + f, t.x, t.rate)) continue;
            float pk = 0; for (float v : t.x) pk = std::max(pk, std::fabs(v)); t.on = 0; while (t.on < t.x.size() && std::fabs(t.x[t.on]) < 0.1f * pk) t.on++; gTakes.push_back(std::move(t)); } }
}
struct Score { double early, all, octave, strum, strumCtl, under, sympathy; bool hiss; };
static Score score() {
    Score sc{}; long le = 0, re = 0, la = 0, ra = 0, oc = 0;
    for (const Take &t : gTakes) for (const LeadFrame &l : track(t.x, t.rate)) {
        const double dt = l.t - (double)t.on / t.rate; if (dt < 0 || !l.live) continue;
        const double d = 69 + 12 * std::log2(l.hz / 440.0) - t.want; const bool ok = std::fabs(d) < 0.5;
        la++; ra += ok; if (!ok && std::fabs(d - 12 * std::round(d / 12)) < 0.5) oc++;
        if (dt < 1.5) { le++; re += ok; }
    }
    sc.early = 100.0 * re / std::max(1L, le); sc.all = 100.0 * ra / std::max(1L, la); sc.octave = 100.0 * oc / std::max(1L, la);
    const double rate = 48000; auto x = pluck({110.0, 164.81, 220.0, 277.18}, rate, 1.2, 0.3);
    medianLeadCents(x, rate, 277.18, 0.15, 1.1, &sc.strum); medianLeadCents(x, rate, 110.0, 0.15, 1.1, &sc.strumCtl);
    auto y = x; auto z = pluck({196.0}, rate, 1.2, 0.3); y.resize(x.size() + z.size(), 0.f);
    for (size_t i = 0; i < z.size(); i++) y[(size_t)(0.6 * rate) + i] += z[i];
    medianLeadCents(y, rate, 196.0, 0.75, 1.7, &sc.under);
    auto a = pluck({220.0}, rate, 2.0, 0.3); auto b = pluck({146.83}, rate, 1.4, 0.075);
    for (size_t i = 0; i < b.size(); i++) { double tt = i / rate, fade = std::min(1.0, tt / 0.3); a[(size_t)(0.5 * rate) + i] += (float)(b[i] * fade); }
    medianLeadCents(a, rate, 220.0, 0.15, 1.8, &sc.sympathy);
    std::vector<float> h((size_t)rate * 2, 0.f); uint32_t r = 1; for (auto &v : h) { r = r * 1664525u + 1013904223u; v = 0.003f * ((r >> 8) / 8388608.f - 1.f); }
    int live = 0; for (auto &l : track(h, rate)) live += l.live; sc.hiss = live == 0;
    for (double *v : {&sc.strum, &sc.strumCtl, &sc.under, &sc.sympathy}) *v *= 100;
    return sc;
}
static double objective(const Score &s) {   // the first 1.5 s matter most; chords must work; the controls must hold
    double o = s.early + 0.3 * s.all - s.octave;
    if (s.strum < 90) o -= (90 - s.strum); if (s.strumCtl > 5) o -= 50; if (s.under < 90) o -= (90 - s.under); if (s.sympathy < 97) o -= 2 * (97 - s.sympathy); if (!s.hiss) o -= 50;
    return o;
}
static void show(const char *what, const Score &s) {
    printf("%-34s early %5.2f%%  all %5.2f%%  octave %4.2f%%  strum-top %5.1f%%  bottom %4.1f%%  under %5.1f%%  sympathy %5.1f%%  hiss %s  -> %.2f\n", what, s.early, s.all, s.octave, s.strum, s.strumCtl, s.under, s.sympathy, s.hiss ? "ok" : "NO", objective(s));
    fflush(stdout);
}
static int sweep(const std::string &root) {
    loadTakes(root);
    struct Flip { const char *name; std::function<void(Tuning &)> f; };
    std::vector<Flip> flips = {
        {"floor mean<->median", [](Tuning &t) { t.medianFloor = !t.medianFloor; }},
        {"grid 1 st +-2.5% <-> 1/3 st +-1.2%", [](Tuning &t) { if (t.steps == 3) { t.steps = 1; t.tol = 0.025f; } else { t.steps = 3; t.tol = 0.012f; } }},
        {"cancel smooth<->cut", [](Tuning &t) { t.smoothCancel = !t.smoothCancel; }},
        {"on-series ratio 0.6<->0.3", [](Tuning &t) { t.onSeriesRatio = t.onSeriesRatio > 0.45f ? 0.3f : 0.6f; }},
        {"sub-octave test on<->off", [](Tuning &t) { t.subOctave = !t.subOctave; }},
        {"attack 21 ms<->5 ms", [](Tuning &t) { t.longAttack = !t.longAttack; }},
        {"pluck window 30<->8 frames", [](Tuning &t) { t.pluckFrames = t.pluckFrames == 30 ? 8 : 30; }},
        {"hold 12<->6 frames", [](Tuning &t) { t.holdFrames = t.holdFrames == 12 ? 6 : 12; }},
        {"octave continuation on<->off", [](Tuning &t) { t.octaveContinue = !t.octaveContinue; }},
        {"dead lead needs pluck on<->off", [](Tuning &t) { t.deadNeedsPluck = !t.deadNeedsPluck; }},
        {"legato needs 1/4 pluck <-> none", [](Tuning &t) { t.legatoPluckFrac = t.legatoPluckFrac > 0 ? 0.f : 0.25f; }},
        {"real harmonics 3<->2", [](Tuning &t) { t.realMin = t.realMin == 3 ? 2 : 3; }},
        {"keep ratio 0.3->0.45->0.6->0.3", [](Tuning &t) { t.keepRatio = t.keepRatio < 0.4f ? 0.45f : t.keepRatio < 0.5f ? 0.6f : 0.3f; }},
        {"keep ratio 0.3->0.6->0.45->0.3", [](Tuning &t) { t.keepRatio = t.keepRatio < 0.4f ? 0.6f : t.keepRatio < 0.5f ? 0.3f : 0.45f; }},
        {"stronger 2->1.5->3->2", [](Tuning &t) { t.strongerX = t.strongerX == 2.f ? 1.5f : t.strongerX == 1.5f ? 3.f : 2.f; }},
        {"stronger 2->3->1.5->2", [](Tuning &t) { t.strongerX = t.strongerX == 2.f ? 3.f : t.strongerX == 3.f ? 1.5f : 2.f; }},
        {"lead hold 6<->12", [](Tuning &t) { t.leadHoldFrames = t.leadHoldFrames == 6 ? 12 : 6; }},
        {"lower after 22->12->34->22", [](Tuning &t) { t.lowerAfterFrames = t.lowerAfterFrames == 22 ? 12 : t.lowerAfterFrames == 12 ? 34 : 22; }},
        {"lower after 22->34->12->22", [](Tuning &t) { t.lowerAfterFrames = t.lowerAfterFrames == 22 ? 34 : t.lowerAfterFrames == 34 ? 12 : 22; }},
        {"real K 4->6->8->4", [](Tuning &t) { t.realK = t.realK < 5 ? 6.f : t.realK < 7 ? 8.f : 4.f; }},
        {"real K 4->8->6->4", [](Tuning &t) { t.realK = t.realK < 5 ? 8.f : t.realK < 7 ? 4.f : 6.f; }},
    };
    Tuning best = gTune; gTune = best; Score bs = score(); show("start (the defaults)", bs);
    for (int pass = 0; pass < 4; pass++) {
        bool moved = false;
        for (auto &fl : flips) {
            Tuning t = best; fl.f(t); gTune = t; Score sc = score(); show(fl.name, sc);
            if (objective(sc) > objective(bs) + 0.05) { best = t; bs = sc; moved = true; printf("   ^ kept\n"); }
        }
        if (!moved) break;
    }
    gTune = best; show("BEST", bs);
    printf("best: medianFloor %d steps %d tol %.3f smooth %d onSeries %.2f subOctave %d longAttack %d pluck %d hold %d octCont %d deadPluck %d legato %.2f real %d\n",
           best.medianFloor, best.steps, best.tol, best.smoothCancel, best.onSeriesRatio, best.subOctave, best.longAttack, best.pluckFrames, best.holdFrames, best.octaveContinue, best.deadNeedsPluck, best.legatoPluckFrac, best.realMin);
    printf("      keepRatio %.2f realK %.1f leadHold %d lowerAfter %d stronger %.1f\n", best.keepRatio, best.realK, best.leadHoldFrames, best.lowerAfterFrames, best.strongerX);
    return 0;
}

// ---- the whole pedal
static const int kKnobs = (int)kInfo.paramCount;
struct Knobs { float v[16]; Knobs() { for (int i = 0; i < kKnobs; i++) v[i] = kParams[i].def; } };
static bool knobFromArg(Knobs &k, const char *arg) {
    const char *eq = strchr(arg, '='); if (!eq) return false;
    std::string name(arg, eq - arg);
    for (int i = 0; i < kKnobs; i++) if (name == kParams[i].name) { k.v[i] = (float)atof(eq + 1); return true; }
    return false;
}
// mono in -> stereo out, in blocks of `block`
static void runPedal(Engine &e, const Knobs &k, const std::vector<float> &x, std::vector<float> &L, std::vector<float> &R, int block) {
    for (int i = 0; i < kKnobs; i++) e.set(i, k.v[i]);
    e.reset();
    L = x; R = x;
    for (size_t at = 0; at < x.size(); at += block) { int n = (int)std::min<size_t>(block, x.size() - at); e.process(&L[at], &R[at], n); }
}
static std::vector<float> withTail(std::vector<float> x, double rate, double secs) { x.resize(x.size() + (size_t)(secs * rate), 0.f); return x; }
static double rmsDb(const std::vector<float> &a, size_t from, size_t to) { double s = 0; to = std::min(to, a.size()); for (size_t i = from; i < to; i++) s += (double)a[i] * a[i]; return 10 * std::log10(s / std::max<size_t>(1, to - from) + 1e-30); }
static double peakOf(const std::vector<float> &a) { double p = 0; for (float v : a) p = std::max(p, (double)std::fabs(v)); return p; }


// FLICKERS (reviewer round 2): on his banjo take the choir moved to a new note and away again inside 0.15 s, and a slide
// across A3 made it leap an octave inside one note. Counts both; `minSung` 0 is the control (the engine before the fix).
struct Flick { int real = 0, leaps = 0, changes = 0; };
static Flick flickersOn(const std::string &path, double minSung) {
    Flick f; std::vector<float> x; double rate; if (!frost::wav::readMono(path, x, rate)) return f;
    Engine e; e.prepare(rate, 512); Knobs k; for (int i = 0; i < kKnobs; i++) e.set(i, k.v[i]); e.reset(); e.minSungMs = minSung;
    std::vector<float> a = x, b = x; int prev = -999; uint64_t prevWho = 0; double runT = 0;
    for (size_t at = 0; at + 256 <= a.size(); at += 256) {
        e.process(&a[at], &b[at], 256); if (!e.singing()) { prev = -999; continue; }
        const int n = (int)std::lround(69 + 12 * std::log2(e.leadHz() / 440.0));
        const uint64_t who = (uint64_t)e.sungTrack() * 1000003u + e.sungBornFrame();
        if (n != prev && prev != -999) { f.changes++; if (who != prevWho && runT < 0.15) f.real++; if (who == prevWho && std::abs(n - prev) >= 7) f.leaps++; runT = 0; }
        runT += 256 / rate; prev = n; prevWho = who;
    }
    return f;
}
// HIS REAL PLAYING (the reviewer's find, 2026-12-02): on his real strum the choir sang the LOW E string, on his banjo take
// two octaves under him. These read his own files and must stay right; the control is the old behaviour (Octave "As
// played"), which must fail the same reading, so the check is shown able to fail.
struct Sung { double total = 0, inClass = 0, high = 0; };
static Sung singOver(const std::string &path, std::initializer_list<int> classes, int octaveKnob) {
    Sung r; std::vector<float> x; double rate;
    if (!frost::wav::readMono(path, x, rate)) { printf("cannot read %s\n", path.c_str()); return r; }
    choirlead::Engine e; e.prepare(rate, 256);
    for (int i = 0; i < (int)std::size(choirlead::kParams); i++) e.set(i, choirlead::kParams[i].def);
    e.set(choirlead::kOctave, (float)octaveKnob); e.reset();
    std::vector<float> a = x, b = x;
    for (size_t at = 0; at + 256 <= a.size(); at += 256) {
        e.process(&a[at], &b[at], 256);
        if (!e.singing() || e.leadHz() <= 0) continue;
        const int m = (int)std::lround(69 + 12 * std::log2(e.leadHz() / 440.0)), d = 256;
        r.total += d; r.high += d * (m >= 57);
        for (int c : classes) if (((m % 12) + 12) % 12 == c) r.inClass += d;
    }
    return r;
}
static int realChecks() {
    const std::string home = getenv("HOME");
    const std::string take1 = home + "/Music/FL Samples/6 My Recordings/My Acoustic Guitar/0 Full takes/Take 1 - test, 20 s.wav";
    const std::string banjo = home + "/RiderProjects/FrostMilano/evidence/woodshed-banjo-slide/full/take.wav";
    // his E strum (E2 E3 B3 E4): the choir sings E or B, at A3 or over (the old pedal: E2, 87% of the time)
    Sung s = singOver(take1, {4, 11}, 3), c = singOver(take1, {4, 11}, 1);
    check("his E strum (Take 1): the choir sings the chord's E or B", s.total > 0 && s.inClass > 0.95 * s.total, fmt("%.0f%% of sung time", 100 * s.inClass / std::max(1.0, s.total)));
    check("... in the choir's register, A3 or over (control: As played sings E2)", s.total > 0 && s.high > 0.95 * s.total && c.high < 0.5 * c.total,
          fmt("%.0f%%; control %.0f%%", 100 * s.high / std::max(1.0, s.total), 100 * c.high / std::max(1.0, c.total)));
    // his banjo slide lesson (A major, slides): register, and most of it on the chord's A, C# or E
    Sung bj = singOver(banjo, {9, 1, 4}, 3), bc = singOver(banjo, {9, 1, 4}, 1);
    check("his banjo take: the choir sings A3 or over (control: As played sang A2)", bj.total > 0 && bj.high > 0.98 * bj.total && bc.high < 0.9 * bc.total,
          fmt("%.0f%%; control %.0f%%", 100 * bj.high / std::max(1.0, bj.total), 100 * bc.high / std::max(1.0, bc.total)));
    check("his banjo take: mostly on the chord's A, C# or E (slides pass through the rest)", bj.total > 0 && bj.inClass > 0.65 * bj.total, fmt("%.0f%% of sung time", 100 * bj.inClass / std::max(1.0, bj.total)));
    printf(failures ? "%d FAILED\n" : "all checks pass\n", failures);
    {   const std::string banjo = std::string(getenv("HOME")) + "/RiderProjects/FrostMilano/evidence/woodshed-banjo-slide/full/take.wav";
        const Flick now = flickersOn(banjo, Engine().minSungMs), ctl = flickersOn(banjo, 0);
        check("his banjo take: the choir holds each note 0.15 s or more (control: no minimum flickers)", now.real <= 2 && ctl.real > now.real + 4,
              fmt("%d real flickers in %d note changes; control %d in %d", now.real, now.changes, ctl.real, ctl.changes));
        check("his banjo take: no octave leap inside one sung note", now.leaps == 0, fmt("%d leaps", now.leaps)); }
    return failures ? 1 : 0;
}
static int engineChecks() {
    const double rate = 48000;
    Knobs k;
    auto x = withTail(pluck({220.0}, rate, 2.0, 0.3), rate, 4);
    std::vector<float> L, R, L2, R2;
    // silence in, silence out
    { Engine e; e.prepare(rate, 512); std::vector<float> z((size_t)rate * 3, 0.f); runPedal(e, k, z, L, R, 512);
      check("silence in: silence out (no hum, no hiss, no stray note)", peakOf(L) == 0 && peakOf(R) == 0, fmt("peak %.3g", std::max(peakOf(L), peakOf(R)))); }
    // reset renders exactly as fresh
    { Engine e; e.prepare(rate, 512); runPedal(e, k, x, L, R, 512); runPedal(e, k, x, L2, R2, 512);
      check("reset: a second render after reset() is the first, sample for sample", L == L2 && R == R2, L == L2 && R == R2 ? "identical" : "differs");
      Engine f; f.prepare(rate, 512); runPedal(f, k, x, L2, R2, 512);
      check("... and equals a fresh engine's", L == L2 && R == R2, L == L2 && R == R2 ? "identical" : "differs"); }
    // block size does not matter
    { Engine e; e.prepare(rate, 4096); runPedal(e, k, x, L, R, 512); runPedal(e, k, x, L2, R2, 37);
      double d = 0; for (size_t i = 0; i < L.size(); i++) d = std::max(d, (double)std::fabs(L[i] - L2[i]) + std::fabs(R[i] - R2[i]));
      check("blocks of 37 and of 512 render the same", d == 0, fmt("max difference %.3g", d)); }
    // ON A MONO BOARD (one buffer for both sides, as Frost Cab runs it): the dry is exactly the input at Wet 0, and the wet
    // keeps its stereo level within 1 dB (the middle of a decorrelated choir alone is ~2.7 dB under; kMonoLift puts it back)
    { auto mono = [&](Knobs kk, std::vector<float> &M) { Engine e; e.prepare(rate, 512); for (int i = 0; i < kKnobs; i++) e.set(i, kk.v[i]); e.reset();
          M = x; for (size_t at = 0; at < M.size(); at += 512) { int n = (int)std::min<size_t>(512, M.size() - at); e.process(&M[at], &M[at], n); } };
      Knobs dryK = k; dryK.v[kWet] = 0; std::vector<float> M; mono(dryK, M);
      double d = 0; for (size_t i = 0; i < M.size(); i++) d = std::max(d, (double)std::fabs(M[i] - x[i]));
      check("mono board, Wet 0: the dry is the input itself", d < 1e-6, fmt("max difference %.3g", d));
      Knobs wetK = k; wetK.v[kWet] = 100; mono(wetK, M); Engine e; e.prepare(rate, 512); runPedal(e, wetK, x, L, R, 512);
      std::vector<float> both(L); both.insert(both.end(), R.begin(), R.end());
      const double st = rmsDb(both, 0, both.size()), mo = rmsDb(M, 0, M.size());
      check("mono board, Wet 100: the choir and shimmer keep their stereo level within 1 dB", std::fabs(mo - st) < 1.0, fmt("stereo %.1f, mono %.1f dB (%+.1f)", st, mo, mo - st)); }
    // the choir sings the played note, and only when there is one
    { Engine e; e.prepare(rate, 512); for (int i = 0; i < kKnobs; i++) e.set(i, k.v[i]); e.reset();
      std::vector<float> a = x, b = x; int sang = 0, right = 0;
      for (size_t at = 0; at < a.size(); at += 256) { e.process(&a[at], &b[at], 256);
        if (at > rate * 0.2 && at < rate * 1.8) { sang += e.singing(); right += e.singing() && std::fabs(1200 * std::log2(e.leadHz() / 220.0)) < 20; } }
      check("an A3 pluck: the choir sings A3 while it rings", right > 0.95 * ((1.6 * rate) / 256), fmt("%d of %d blocks", right, (int)(1.6 * rate / 256))); }
    // the choir is there, at a sensible level, and the tail dies
    { Engine e; e.prepare(rate, 512); Knobs dryOnly = k; dryOnly.v[kWet] = 0; runPedal(e, dryOnly, x, L2, R2, 512);
      runPedal(e, k, x, L, R, 512);
      // the wet in BOTH channels (a wide choir lives partly in the sides, which a mid-only reading misses), as the takes are read
      std::vector<float> wl(L.size()), wr(L.size()); for (size_t i = 0; i < L.size(); i++) { wl[i] = L[i] - 0.8f * x[i]; wr[i] = R[i] - 0.8f * x[i]; }
      const double guitar = rmsDb(x, (size_t)(0.1 * rate), (size_t)(2 * rate)),
                   choir = 10 * std::log10(0.5 * (std::pow(10, rmsDb(wl, (size_t)(0.8 * rate), (size_t)(2 * rate)) / 10) + std::pow(10, rmsDb(wr, (size_t)(0.8 * rate), (size_t)(2 * rate)) / 10)));
      check("Wet 0: the guitar alone, untouched", L2 == x && R2 == x, L2 == x ? "bit for bit" : "changed");
      check("Wet 60: the choir sings within 12 dB of the guitar", std::fabs(choir - guitar) < 12, fmt("guitar %.1f dB, choir+shimmer %.1f dB", guitar, choir));
      const double end = std::max(rmsDb(L, L.size() - (size_t)(0.5 * rate), L.size()), rmsDb(R, R.size() - (size_t)(0.5 * rate), R.size()));
      check("4 s after the note: the tail is down by 60 dB", end < guitar - 60, fmt("last half second %.1f dB", end)); }
    // full-scale input does not blow up
    { Engine e; e.prepare(rate, 512); auto y = withTail(pluck({82.4, 123.5, 164.8, 207.7, 246.9, 329.6}, rate, 2.0, 1.9), rate, 3);
      double pin = peakOf(y); Knobs hot = k; hot.v[kWet] = 100; hot.v[kShimmer] = 100; runPedal(e, hot, y, L, R, 512);
      bool finite = true; for (float v : L) finite &= std::isfinite(v); for (float v : R) finite &= std::isfinite(v);
      check("a full-scale strum, Wet and Shimmer 100: finite, under +6 dBFS", finite && peakOf(L) < 2 && peakOf(R) < 2, fmt("in peak %.2f, out peak %.2f / %.2f", pin, peakOf(L), peakOf(R))); }
    // other rates
    for (double r2 : {44100.0, 96000.0}) { Engine e; e.prepare(r2, 512); auto y = withTail(pluck({220.0}, r2, 2.0, 0.3), r2, 1);
      for (int i = 0; i < kKnobs; i++) e.set(i, k.v[i]); e.reset(); std::vector<float> a = y, b = y; int right = 0, n = 0;
      for (size_t at = 0; at + 256 <= a.size(); at += 256) { e.process(&a[at], &b[at], 256); if (at > r2 * 0.3 && at < r2 * 1.8) { n++; right += e.singing() && std::fabs(1200 * std::log2(e.leadHz() / 220.0)) < 20; } }
      check(fmt("at %.1f kHz: the choir sings the A3", r2 / 1000).c_str(), right > 0.95 * n, fmt("%d of %d blocks", right, n)); }
    // CPU: a minute of guitar, one core
    { Engine e; e.prepare(rate, 512); std::vector<float> y; for (int i = 0; i < 20; i++) { auto p = pluck({196.0 * std::exp2((i % 7) / 12.0)}, rate, 3.0, 0.3); y.insert(y.end(), p.begin(), p.end()); }
      for (int i = 0; i < kKnobs; i++) e.set(i, k.v[i]); e.reset(); std::vector<float> a = y, b = y;
      auto t0 = std::chrono::steady_clock::now();
      for (size_t at = 0; at + 512 <= a.size(); at += 512) e.process(&a[at], &b[at], 512);
      const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), audio = y.size() / rate;
      printf("CPU: %.2f%% of one core (%.0f s of audio in %.3f s, 6 singers, 48 kHz)\n", 100 * secs / audio, audio, secs); }
    printf(failures ? "%d FAILED\n" : "all checks pass\n", failures);
    return failures ? 1 : 0;
}

// the choir's notes over a take: how often it moves, what it sings
static int followCmd(int argc, char **argv) {
    std::vector<float> x; double rate; if (!frost::wav::readMono(argv[2], x, rate)) return 1;
    const double from = argc > 3 ? atof(argv[3]) : 0, to = argc > 4 ? atof(argv[4]) : 1e9;
    Knobs k; for (int i = 5; i < argc; i++) if (!knobFromArg(k, argv[i])) { printf("unknown knob %s\n", argv[i]); return 2; }
    Engine e; e.prepare(rate, 512); for (int i = 0; i < kKnobs; i++) e.set(i, k.v[i]); e.reset();
    std::vector<float> a = x, b = x; int prev = -999, changes = 0, flicks = 0, inNote = 0, leaps = 0; uint64_t prevWho = 0; double sing = 0, runT = 0; std::map<int, double> held;
    for (size_t at = 0; at + 256 <= a.size(); at += 256) {
        e.process(&a[at], &b[at], 256); const double t = at / rate; if (t < from || t > to) continue;
        if (!e.singing()) { prev = -999; continue; }
        const int n = (int)std::lround(69 + 12 * std::log2(e.leadHz() / 440.0)); sing += 256 / rate; held[n] += 256 / rate;
        const uint64_t who = (uint64_t)e.sungTrack() * 1000003u + e.sungBornFrame();
        if (n != prev && prev != -999 && who == prevWho && std::abs(n - prev) >= 7) leaps++;   // a leap inside one note: the fold, or an octave error
        if (n != prev && prev != -999) { changes++; if (runT < 0.15) { flicks++; if (who == prevWho) inNote++;
            if (getenv("CL_SHOW")) printf("  %.2f s: %d -> %d (%s)\n", t, prev, n, who == prevWho ? "same note, pitch moved" : "new note"); } runT = 0; }
        runT += 256 / rate; prev = n; prevWho = who;
    }
    printf("singing %.1f s, %d note changes = %.2f per second sung, %d notes held under 0.15 s (%d of them the same note's pitch moving: %d real), %d leaps of a fifth or more inside one note\n", sing, changes, sing > 0 ? changes / sing : 0, flicks, inNote, flicks - inNote, leaps);
    return 0;
}

static int render(int argc, char **argv) {
    std::vector<float> x; double rate;
    if (!frost::wav::readMono(argv[2], x, rate)) { printf("cannot read %s\n", argv[2]); return 1; }
    Knobs k; for (int i = 4; i < argc; i++) if (!knobFromArg(k, argv[i])) { printf("unknown knob %s\n", argv[i]); return 2; }
    Engine e; e.prepare(rate, 512); x = withTail(x, rate, e.tail());
    std::vector<float> L, R; runPedal(e, k, x, L, R, 512);
    if (!frost::wav::writeChannels24(argv[3], {L, R}, rate)) { printf("cannot write %s\n", argv[3]); return 1; }
    printf("%s: %.1f s, peak %.2f dBFS\n", argv[3], x.size() / rate, 20 * std::log10(std::max(peakOf(L), peakOf(R)) + 1e-12));
    return 0;
}

int main(int argc, char **argv) {
    std::string cmd = argc > 1 ? argv[1] : "";
    if (cmd == "trace" && argc > 2) return trace(argv[2]);
    if (cmd == "ears") return ears();
    if (cmd == "engine") return engineChecks();
    if (cmd == "real") return realChecks();
    if (cmd == "render" && argc > 3) return render(argc, argv);
    if (cmd == "follow" && argc > 2) return followCmd(argc, argv);
    if (cmd == "sweep" && argc > 2) return sweep(argv[2]);
    if (cmd == "yin" && argc > 2) return versusYin(argv[2]);
    if (cmd == "notes" && argc > 2) return notes(argv[2]);
    printf("usage: choirleadtest notes <folder>\n");
    return 2;
}
