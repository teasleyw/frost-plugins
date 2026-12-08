// pantest: Frost: Auto Pan's engine (src/autopan.hpp), offline. Nothing is played aloud.
// A hat-like click train (16th notes at 87 BPM, 48 kHz, seeded noise bursts) goes through every shape and each check
// has a CONTROL that must fail it, so the check can fail at all. It also writes the dry train and each factory preset
// to renders/ (24-bit WAV through the kit's one writer) and prints their left/right levels.
//   clang++ -std=c++17 -O2 -I. tools/pantest.cpp -o tools/pantest && tools/pantest renders
#include "../src/autopan.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include <cstdio>
#include <cstring>
#include <string>

using namespace autopan;
using Wave = std::vector<float>;
constexpr double kSr = 48000, kBpm = 87, kSpb = kSr * 60 / kBpm;   // samples per beat (33103.45)
constexpr int kBlock = 208;                                        // FL's buffer

static int oks = 0, fails = 0;
static void check(bool ok, const char *what, double a = NAN, double b = NAN) {
    if (std::isnan(a)) printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    else if (std::isnan(b)) printf("%s  %s: %g\n", ok ? "ok  " : "FAIL", what, a);
    else printf("%s  %s: %g (control %g)\n", ok ? "ok  " : "FAIL", what, a, b);
    ok ? oks++ : fails++;
}

// one hat: a seeded noise burst, sharp attack, 25 ms decay, with a bright high-pass (first difference)
struct Train { Wave x; std::vector<double> hitBeats; };
static Train hats(double beats, double every = 0.25, double rollFrom = 1e9, double rollEvery = 0.125, double amp = 0.8) {
    Train t; t.x.assign((size_t)(beats * kSpb) + 4800, 0.f);
    uint32_t seed = 12345;
    for (double b = 0; b < beats - 1e-9; b += (b >= rollFrom - 1e-9 ? rollEvery : every)) {
        t.hitBeats.push_back(b);
        const size_t s = (size_t)std::llround(b * kSpb); float prev = 0;
        for (int i = 0; i < 2400 && s + i < t.x.size(); i++) {
            seed = seed * 1664525u + 1013904223u; const float n = ((seed >> 8) / 8388608.0f) - 1;
            const float v = n * std::exp(-i / (0.025f * (float)kSr) * 4.6f);
            t.x[s + i] += amp * 0.5f * (v - prev); prev = v;
        }
    }
    return t;
}
struct Out { Wave l, r; };
// run the engine over `in` (both sides the same unless inR given) from sample `from`, the host saying the beat there
static Out run(Engine &e, const Wave &in, size_t from, size_t to, bool host = true, double beatAtFrom = NAN, const Wave *inR = nullptr) {
    Out o; o.l.assign(in.begin() + from, in.begin() + to); o.r = inR ? Wave(inR->begin() + from, inR->begin() + to) : o.l;
    const double b0 = std::isnan(beatAtFrom) ? from / kSpb : beatAtFrom;
    for (size_t at = 0; at < o.l.size(); at += kBlock) {
        const int n = (int)std::min<size_t>(kBlock, o.l.size() - at);
        e.transport(host, kBpm, b0 + at / kSpb);
        e.process(o.l.data() + at, o.r.data() + at, n);
    }
    return o;
}
static Engine make(std::initializer_list<std::pair<int, float>> knobs) {
    Engine e; e.prepare(kSr, kBlock);
    for (int i = 0; i < kNumParams; i++) e.set(i, kParams[i].def);
    for (auto &k : knobs) e.set(k.first, k.second);
    return e;
}
// each hit's balance: (R - L) / (R + L) of its energy over the first 4 ms after it comes out (latency counted)
static std::vector<double> balance(const Out &o, const std::vector<double> &beats, int latency, size_t from = 0) {
    std::vector<double> b;
    for (double hb : beats) {
        const long s = std::llround(hb * kSpb) + latency - (long)from;
        if (s < 0 || s + 192 > (long)o.l.size()) continue;
        double el = 0, er = 0;
        for (long i = s; i < s + 192; i++) { el += o.l[i] * o.l[i]; er += o.r[i] * o.r[i]; }
        b.push_back(el + er > 1e-12 ? (er - el) / (er + el) : 0);
    }
    return b;
}
// share of neighbouring hits that sit in opposite ears, each clearly to one side (|balance| > 0.5)
static double flips(const std::vector<double> &b) {
    int n = 0; for (size_t i = 1; i < b.size(); i++) n += b[i] * b[i - 1] < 0 && std::fabs(b[i]) > 0.5 && std::fabs(b[i - 1]) > 0.5;
    return b.size() > 1 ? (double)n / (b.size() - 1) : 0;
}
static double peakOf(const Wave &w) { double p = 0; for (float v : w) p = std::max(p, (double)std::fabs(v)); return p; }
static double rmsDb(const Wave &w) { double s = 0; for (float v : w) s += (double)v * v; return 10 * std::log10(s / std::max<size_t>(1, w.size()) + 1e-20); }

int main(int argc, char **argv) {
    const std::string renders = argc > 1 ? argv[1] : "renders";
    const Train T = hats(16);                                // four bars of 16ths
    const int lat = make({}).latency();
    printf("hat train: %zu hits, 16ths at %.0f BPM, latency %d samples (%.1f ms)\n\n", T.hitBeats.size(), kBpm, lat, lat / kSr * 1000);

    // 1. L/R alternates at the chosen rate: each hit's balance is what the shape says for its beat (an oracle computed
    //    here from the beat alone: sin(pan * 90 deg) for equal power), across rates; control: Width 0 does not alternate
    for (int shape : {kSine, kTriangle, kSquare}) for (int rate : {kEighth, kHalf, kEighthTrip, k1Bar}) {
        Engine e = make({{kShape, (float)shape}, {kRate, (float)rate}, {kWidth, 100}, {kSmooth, 0}});   // Smooth 0: the glide's lag is not the shape
        const Out o = run(e, T.x, 0, T.x.size());
        const std::vector<double> b = balance(o, T.hitBeats, lat);
        // the oracle: the same 4 ms of each hit through the equal-power gains the shape gives each sample's beat
        double worst = 0;
        for (size_t i = 0; i < b.size(); i++) {
            const long s0 = std::llround(T.hitBeats[i] * kSpb); double el = 0, er = 0;
            for (long j = s0; j < s0 + 192; j++) {
                double t = j / kSpb / e.tripBeats(); t -= std::floor(t); double gl, gr; gains(shapeAt(shape, t), gl, gr);
                el += T.x[j] * T.x[j] * gl * gl; er += T.x[j] * T.x[j] * gr * gr; }
            worst = std::max(worst, std::fabs(b[i] - (er - el) / (er + el)));
        }
        char what[200]; snprintf(what, sizeof what, "%s at %s: every hit's L/R balance is the shape's place for its beat (worst error of %zu hits)", kShapeNames[shape], kRateNames[rate], b.size());
        check(worst < 0.12, what, worst);
    }
    { Engine e = make({{kShape, kSquare}, {kRate, kEighth}, {kWidth, 100}}); const double f = flips(balance(run(e, T.x, 0, T.x.size()), T.hitBeats, lat));
      Engine z = make({{kShape, kSquare}, {kRate, kEighth}, {kWidth, 0}}); const double fz = flips(balance(run(z, T.x, 0, T.x.size()), T.hitBeats, lat));
      check(f > 0.98 && fz < 0.02, "Square 1/8: neighbouring 16th hats sit in opposite ears (share of hits that flip); control Width 0 never flips", f, fz); }
    { Engine e = make({{kShape, kSine}, {kRate, kQuarter}, {kWidth, 100}}); const double f = flips(balance(run(e, T.x, 0, T.x.size()), T.hitBeats, lat));
      check(f < 0.02, "control: Sine at 1/4 does NOT flip every 16th (it goes L, middle, R, middle)", f); }

    // 2. sync: the pan at a beat is the same from bar 1 or from bar 3 (and bar 3 plus a 16th); the rate is 1/4 dotted, so
    //    bar 3 is NOT the start of a trip (a plugin that started its trip at play would match at 1/8). Controls: Sync off,
    //    and the host telling the engine beat 0 at bar 3, must both differ
    for (double startBeat : {8.0, 8.25}) {
        const size_t S0 = (size_t)std::llround(startBeat * kSpb), cmp = S0 + (size_t)kSpb;   // compare from one beat later
        auto from = [&](bool sync, bool honest) {
            Engine e = make({{kShape, kSine}, {kRate, kQuarterDot}, {kWidth, 100}, {kSync, sync ? 1.f : 0.f}});
            return run(e, T.x, S0, T.x.size(), true, honest ? S0 / kSpb : 0.0); };
        Engine a = make({{kShape, kSine}, {kRate, kQuarterDot}, {kWidth, 100}});
        const Out whole = run(a, T.x, 0, T.x.size()), late = from(true, true), free = from(false, true), lied = from(true, false);
        auto diff = [&](const Out &o) { double d = 0; for (size_t i = cmp; i < T.x.size(); i++) d = std::max({d, (double)std::fabs(whole.l[i] - o.l[i - S0]), (double)std::fabs(whole.r[i] - o.r[i - S0])}); return d; };
        char what[220]; snprintf(what, sizeof what, "synced 1/4 dotted: started at beat %.2f, every sample from a beat later equals the render from bar 1 (largest difference); control Sync off", startBeat);
        check(diff(late) < 1e-5 && diff(free) > 0.05, what, diff(late), diff(free));
        snprintf(what, sizeof what, "control: told beat 0 at beat %.2f, it does NOT match (largest difference)", startBeat);
        check(diff(lied) > 0.05, what, diff(lied));
    }
    // ping-pong synced: every bar starts at L, so bar 3 from bar 3 lands like bar 3 from bar 1
    { const size_t S0 = (size_t)std::llround(8 * kSpb);
      Engine a = make({{kShape, kPingPong}, {kWidth, 100}, {kSmooth, 1}}), b = make({{kShape, kPingPong}, {kWidth, 100}, {kSmooth, 1}});
      const Out whole = run(a, T.x, 0, T.x.size()), late = run(b, T.x, S0, T.x.size());
      std::vector<double> bars34(T.hitBeats.begin() + 32, T.hitBeats.end());
      const auto bw = balance(whole, bars34, lat), bl = balance(late, bars34, lat, S0);
      double d = 0; for (size_t i = 0; i < bw.size() && i < bl.size(); i++) d = std::max(d, std::fabs(bw[i] - bl[i]));
      check(bw.size() == 32 && bl.size() == 32 && d < 0.02, "ping-pong synced: bars 3-4 played from bar 3 land in the same ears as from bar 1 (largest balance difference over 32 hits)", d); }

    // 3. reset() then the same render is bit for bit the same, every shape synced and free; control: no reset differs
    for (int shape = 0; shape < kNumShapes; shape++) for (int sync : {1, 0}) {
        Engine e = make({{kShape, (float)shape}, {kSync, (float)sync}, {kRate, kEighthDot}, {kFreeRate, 3.3f}, {kSteps, 5}});
        const Out a = run(e, T.x, 0, T.x.size() / 2); const Out cont = run(e, T.x, 0, T.x.size() / 2);
        e.reset(); const Out b = run(e, T.x, 0, T.x.size() / 2);
        const bool same = !memcmp(a.l.data(), b.l.data(), a.l.size() * 4) && !memcmp(a.r.data(), b.r.data(), a.r.size() * 4);
        const bool contSame = !memcmp(a.l.data(), cont.l.data(), a.l.size() * 4) && !memcmp(a.r.data(), cont.r.data(), a.r.size() * 4);
        char what[200]; snprintf(what, sizeof what, "%s, %s: after reset() the render is bit for bit the first one%s", kShapeNames[shape], sync ? "synced" : "free",
                                 sync && shape != kPingPong ? "" : " (control: without reset it differs)");
        // synced LFO shapes depend only on the beat, so without reset they match too: their control is the free run
        check(same && (sync && shape != kPingPong ? true : !contSame), what);
    }

    // 4. never louder than the input, and the same loudness wherever it is (equal power): every shape and preset,
    //    mix 0/50/100, centre offsets, a stereo input with different sides
    { const Train S = hats(8); Wave other(S.x.size()); for (size_t i = 0; i < other.size(); i++) other[i] = 0.6f * S.x[(i + 777) % other.size()];
      double worst = 0; int runs = 0;
      for (int shape = 0; shape < kNumShapes; shape++) for (float mix : {0.f, 50.f, 100.f}) for (float c : {-100.f, -40.f, 0.f, 60.f}) {
          Engine e = make({{kShape, (float)shape}, {kMix, mix}, {kCenter, c}, {kWidth, 100}, {kSmooth, 0}});
          const Out o = run(e, S.x, 0, S.x.size(), true, NAN, &other); runs++;
          // output sample against its own side's input, look-ahead apart
          for (size_t i = lat; i < o.l.size(); i++) worst = std::max({worst, (double)std::fabs(o.l[i]) - std::fabs(S.x[i - lat]), (double)std::fabs(o.r[i]) - std::fabs(other[i - lat])}); }
      check(worst <= 1e-7, "no sample is ever louder than the same side's input sample (5 shapes x 3 mixes x 4 centres, worst excess)", worst, runs); }
    { // a steady tone swept full width by a 1-bar sine: total power in 10 ms windows stays put; control: a linear pan law
      Wave tone((size_t)(4 * kSpb)); for (size_t i = 0; i < tone.size(); i++) tone[i] = 0.5f * (float)std::sin(2 * M_PI * 1000 * i / kSr);
      Engine e = make({{kShape, kSine}, {kRate, k1Bar}, {kWidth, 100}}); const Out o = run(e, tone, 0, tone.size());
      double lo = 1e9, hi = -1e9, llo = 1e9, lhi = -1e9;
      for (size_t at = 4800; at + 480 < o.l.size(); at += 480) {
          double p = 0, lin = 0; for (size_t i = at; i < at + 480; i++) p += o.l[i] * o.l[i] + o.r[i] * o.r[i];
          // the control: the same swing through a linear law (left 1-x, right x)
          double t = (at + 240.0 - lat) / kSpb / 4; t -= std::floor(t); const double x = (shapeAt(kSine, t) + 1) / 2;
          for (size_t i = at; i < at + 480; i++) { const double v = tone[i - lat]; lin += v * v * ((1 - x) * (1 - x) + x * x); }
          const double db = 10 * std::log10(p), ldb = 10 * std::log10(lin);
          lo = std::min(lo, db); hi = std::max(hi, db); llo = std::min(llo, ldb); lhi = std::max(lhi, ldb); }
      check(hi - lo < 0.1 && lhi - llo > 2.5, "equal power: a tone swept L to R keeps its loudness within 0.1 dB (spread in dB); control a linear law swings ~3 dB", hi - lo, lhi - llo); }

    // 5. ping-pong: consecutive hits in opposite ears; Steps 8 walks a roll L to R; controls: Width 0, and a steady tone
    //    (no new hits) never moves
    { Engine e = make({{kShape, kPingPong}, {kWidth, 100}, {kSmooth, 1}}); const auto b = balance(run(e, T.x, 0, T.x.size()), T.hitBeats, lat);
      Engine z = make({{kShape, kPingPong}, {kWidth, 0}, {kSmooth, 1}}); const auto bz = balance(run(z, T.x, 0, T.x.size()), T.hitBeats, lat);
      double weakest = 1; for (double v : b) weakest = std::min(weakest, std::fabs(v));
      check(flips(b) > 0.99 && weakest > 0.95 && e.hits == (long)T.hitBeats.size(), "ping-pong: every 16th hat is in the other ear from the one before (share that flip; hits heard = hits played)", flips(b), (double)e.hits);
      check(weakest > 0.95, "ping-pong: each hit is fully in its ear (weakest |balance| of 64 hits)", weakest);
      check(flips(bz) < 0.01, "control: ping-pong at Width 0 never flips", flips(bz)); }
    { const Train R = hats(8, 0.25, 4, 0.125);   // bar 1 16ths, bar 2 a 1/32 roll
      Engine e = make({{kShape, kPingPong}, {kSteps, 8}, {kWidth, 100}, {kSmooth, 1}, {kSense, 60}});
      const auto b = balance(run(e, R.x, 0, R.x.size()), R.hitBeats, lat);
      std::vector<double> roll(b.begin() + 16, b.begin() + 24);   // the roll's first 8 hits (bar 2 starts again at L)
      bool up = true; for (size_t i = 1; i < roll.size(); i++) up &= roll[i] > roll[i - 1] + 0.05;
      printf("      roll walk (balance of its first 8 hits): "); for (double v : roll) printf("%+.2f ", v); printf("\n");
      check(up && roll.front() < -0.95 && roll.back() > 0.95, "Steps 8 on a 1/32 roll: 8 hits walk from full L to full R, each further right (first, last)", roll.front(), roll.back()); }
    { Wave tone((size_t)(2 * kSpb)); for (size_t i = 0; i < tone.size(); i++) tone[i] = 0.5f * (float)std::sin(2 * M_PI * 440 * i / kSr);
      Engine e = make({{kShape, kPingPong}}); run(e, tone, 0, tone.size());
      check(e.hits == 1, "control: a steady tone is one hit (its start), never a stream of them (hits heard)", (double)e.hits); }

    // 6. the renders: the dry train (bars 1-3 16ths, bar 4 half 16ths, half a 1/32 roll) and each factory preset
    { const Train D = hats(16, 0.25, 14, 0.125);
      auto save = [&](const std::string &name, const Out &o) {
          const std::string path = renders + "/" + name + ".wav";
          const bool ok = frost::wav::writeChannels(path, {o.l, o.r}, kSr);
          printf("      %-34s L %6.1f dB  R %6.1f dB  peak %.3f %s\n", (name + ".wav").c_str(), rmsDb(o.l), rmsDb(o.r), std::max(peakOf(o.l), peakOf(o.r)), ok ? "" : "COULD NOT WRITE");
          return ok; };
      printf("\nrenders (%s), RMS of each side over the whole file:\n", renders.c_str());
      bool all = save("00-dry-hats-87bpm", Out{D.x, D.x});
      for (int p = 0; p < kNumPresets; p++) {
          Engine e = make({}); for (int i = 0; i < kNumParams; i++) e.set(i, kPresets[p].v[i]);
          const Out o = run(e, D.x, 0, D.x.size());
          const auto b = balance(o, D.hitBeats, lat);
          int left = 0, right = 0; for (double v : b) { left += v < -0.3; right += v > 0.3; }
          std::string file = std::to_string(p + 1); file = "0" + file + "-";
          for (const char *c = kPresets[p].name; *c; c++) file += (*c == ' ' || *c == '/') ? '-' : (char)std::tolower(*c);
          all &= save(file, o);
          printf("      %-34s hits mostly left %d, mostly right %d, in between %d\n", "", left, right, (int)b.size() - left - right);
      }
      check(all, "every render written"); }

    printf("\n%d ok, %d failed\n", oks, fails);
    return fails ? 1 : 0;
}
