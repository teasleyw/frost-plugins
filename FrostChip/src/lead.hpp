// FROST CHIP LEAD: what makes Frost Chip a lead instrument (owner 2026-11-30, pointing at the LEADR plugin: "this should
// basically be what frost chip is"). It sits round the chip engine (src/chip.hpp) and adds:
//   CHORD LOCK  one key plays a chord: the same chord on every key, the chord that belongs to the key in the song's key
//               (IN KEY), or a whole progression from one held key (PROGRESSION); STRUM rolls its notes in
//   WATERFALL   a cascading arp in time with the song: every note keeps ringing under the next ones, so it pours
//   SAMPLER     two slots (A, B) of one-shots -- the factory ones made from the Frost plugins, or a sound you drop on a
//               slot -- played on the keys beside the synth, with their own volume shape, loop, reverse, and the
//               SAMPLE <-> SYNTH fader between the two
//   TEXTURE     a bed under the notes: vinyl, tape hiss, rain, wind, snowfall, chimes, radio
//   FILTER, EQ, TAPE and the FX RACK (delay, reverb, chorus, comp, wide, phaser). The rack's pieces are the Frost suite's
//               own engines, included by path (FrostSuite/SUITE.md rule 1): Booth Echo, Booth Reverb, Booth Chorus,
//               Frost Compressor and the PH-3 Phase Shifter -- change one of those and Frost Chip follows.
// With every LEAD control at its default this passes the chip's sound through untouched (sample for sample), so the
// 229 older sounds and every saved project sound as they did.
#pragma once
#include "chip.hpp"
#include "slots.h"                                  // kChipOneShots (au/oneshots/, made by tools/make_oneshots.cpp) and chipSlotName
#include <new>
#include "../../FrostBoothFX/src/boothfx.hpp"          // boothfx::Echo / Reverb / Chorus (Booth Echo, Booth Reverb, Booth Chorus)
#include "../../FrostCompressor/src/frostcomp.hpp"     // frostcomp::Compressor (Frost Compressor)
#include "../../PedalCircuits/src/ph3.hpp"             // ph3::Engine (PH-3 Phase Shifter)
#include "../../FrostSuite/kit/biquad.hpp"
#include "../../FrostSuite/kit/ladder.hpp"
#include <memory>

// the FX rack's own controls: LOCK FX keeps these when a sound is picked

namespace chip {

// a one-shot as the sampler plays it: mono samples at their own rate, the note they sound, and their peak
struct Clip { std::vector<float> x; double rate = 48000; int root = 60; float peak = 1; };

// the note a recording sounds, from its autocorrelation over its loudest tenth of a second (60 = C4 when unsure)
inline int clipRoot(const std::vector<float> &x, double rate) {
    const size_t win = (size_t)(0.1 * rate); if (x.size() < win * 2 || rate <= 0) return 60;
    size_t best = 0; double bestE = -1;
    for (size_t a = 0; a + win < x.size() && a < (size_t)(3 * rate); a += win / 4) { double e = 0; for (size_t i = a; i < a + win; i++) e += x[i] * x[i]; if (e > bestE) { bestE = e; best = a; } }
    const int lagLo = (int)(rate / 1000), lagHi = (int)(rate / 40);
    double e0 = 0; for (size_t i = best; i < best + win; i++) e0 += x[i] * x[i]; if (e0 <= 1e-9) return 60;
    std::vector<double> r(lagHi + 2, 0.0);
    for (int L = lagLo; L <= lagHi; L++) { double s = 0; for (size_t i = best; i + L < best + win; i++) s += x[i] * x[i + L]; r[L] = s / e0; }
    int bestL = 0; double bestR = 0;
    for (int L = lagLo + 1; L < lagHi; L++) if (r[L] > r[L - 1] && r[L] >= r[L + 1] && r[L] > bestR * 1.1 && r[L] > 0.3) { if (!bestL || r[L] > 0.85 * bestR) { if (r[L] > bestR) { bestR = r[L]; bestL = L; } } }
    if (!bestL || bestR < 0.45) return 60;
    double hz = rate / bestL; int n = (int)std::lround(69 + 12 * std::log2(hz / 440.0));
    return std::max(24, std::min(96, n));
}

// CHORD LOCK's notes for one key: `step` = which chord of a PROGRESSION. Returns how many (up to 8).
inline int chipChordNotes(const float *p, int note, int step, int out[8]) {
    const ChipChordType &t = kChipChordTypes[std::max(0, std::min((int)kNumChordTypes - 1, (int)std::lround(p[kcChordType])))];
    const int mode = std::max(0, std::min(2, (int)std::lround(p[kcChordMode])));
    int n = 0;
    auto add = [&](int x) { if (n < 8) out[n++] = x; };
    if (mode == 0) { for (int i = 0; i < t.n; i++) add(note + t.iv[i]); }
    else {
        int tonic, deg, minor;
        if (mode == 1) {                                  // IN KEY: the chord on this key's note of the song's scale
            const int key = std::max(0, std::min(11, (int)std::lround(p[kcChordKey])));
            minor = p[kcChordScale] >= 0.5f;
            const int pc = ((note - key) % 12 + 12) % 12;
            deg = 0; for (int d = 0; d < 7; d++) if (kChipScaleSteps[minor][d] <= pc) deg = d;     // a note outside the scale takes the one below
            tonic = note - pc;
        } else {                                          // PROGRESSION: the key you hold is the tonic
            const ChipProg &g = kChipProgs[std::max(0, std::min((int)kNumProgs - 1, (int)std::lround(p[kcChordProg])))];
            minor = g.minor; tonic = note; deg = g.deg[((step % g.n) + g.n) % g.n];
            if (kChipScaleSteps[minor][deg % 7] > 5) tonic -= 12;  // V, VI and VII sit BELOW the held key, so the chords stay round your hand instead of climbing
        }
        auto degNote = [&](int d) { return tonic + kChipScaleSteps[minor][d % 7] + 12 * (d / 7); };
        if (t.stack > 0) for (int i = 0; i < t.stack; i++) add(degNote(deg + 2 * i));
        else { const int r = degNote(deg); for (int i = 0; i < t.n; i++) add(r + t.iv[i]); }
    }
    const int voicing = std::max(0, std::min(3, (int)std::lround(p[kcChordVoicing])));
    if (n >= 3 && voicing == 1) out[1] += 12;                                     // OPEN: the second note up an octave
    else if (n >= 2 && voicing == 2) { out[n - 1] += 12; add(out[0] - 12); }      // WIDE: the top up, the root doubled below
    else if (n >= 2 && voicing == 3) { for (int i = 1; i < n; i++) out[i] += 12; add(out[0] - 12); }   // LOW + HIGH
    std::sort(out, out + n);
    int k = 0; for (int i = 0; i < n; i++) if (out[i] >= 0 && out[i] <= 127 && (k == 0 || out[k - 1] != out[i])) out[k++] = out[i];
    return k;
}

class Lead {
public:
    explicit Lead(Engine &e) : eng(e) {}
    ~Lead() { for (auto &r : pool) delete r.load(); }
    Engine &eng;

    static constexpr int kMaxBlock = 512;
    void prepare(double sampleRate) {
        fs = sampleRate;
        echo.setup(fs); chorus.setup(fs); rev.setup(fs, kMaxBlock);
        comp.prepare(fs, 2); for (auto &x : ph) x.prepare(fs, kMaxBlock);
        wl.assign(kMaxBlock, 0.f); wr.assign(kMaxBlock, 0.f); dl.assign(kMaxBlock, 0.f); dr.assign(kMaxBlock, 0.f);
        clear();
    }
    void clear() {
        for (auto &v : sv) v = SVoice();
        nKeys = 0; nEv = 0; runKey = -1; fallOn = false; fallPool = 0;
        for (auto &a : active) a = false; for (auto &a : plain) a = false; for (int i = 0; i < 16; i++) { keyN[i] = 0; keyOf[i] = -1; }
        for (auto &l : lad) l.reset(); for (auto &b : bq) b.reset(); for (auto &b : eq) b.reset(); tapeLp[0] = tapeLp[1] = 0;
        echo.clear(); chorus.clear(); comp.clear(); for (auto &x : ph) x.reset();
        // REVERB starts as a new one would: a room taken after a reset fades in from nothing, never from the room the sound
        // before it used (boothfx::Reverb crossfades rooms, and its clear() keeps the fade it was in). The pool owns every room.
        if (rev.current() || roomNow >= 0) { rev.~Reverb(); new (&rev) boothfx::Reverb(); rev.setup(fs, kMaxBlock); roomNow = -1; }
        else rev.clear();
        for (auto &a : fxAmt) a = 0; texEnv = 0; tex = Tex();
        volNow = eng.p.v[kcVolume] / 100.0; volFresh = true;
        rng = 0x2545F4914F6CDD1Dull;
    }

    // ---- the sampler's sounds: the owner (the plugin, or a test tool) loads them off the audio thread and keeps them
    // alive; the audio thread only reads the pointer. nullptr = the slot is empty.
    void setClip(int slot, const Clip *c) { clip[slot & 1].store(c, std::memory_order_release); }
    const Clip *clipOf(int slot) const { return clip[slot & 1].load(std::memory_order_acquire); }

    // ---- REVERB's rooms are built off the audio thread (each is a long convolution): roomWanted() says which the
    // controls ask for, buildRooms() makes any that is wanted and missing (call it from a helper thread, or once before
    // rendering offline). Built rooms are kept for the plugin's life.
    bool roomReady() const { return eng.p.v[kcFxReverb] >= 0.5f && pool[roomWanted()].load(std::memory_order_acquire) != nullptr; }
    int roomWanted() const { return std::max(0, std::min(3, (int)std::lround(eng.p.v[kcFxReverbRoom]))); }
    void buildRooms(double sampleRate) {
        const int i = roomWanted();
        if (eng.p.v[kcFxReverb] >= 0.5f && !pool[i].load(std::memory_order_acquire)) pool[i].store(boothfx::buildRoom(sampleRate, roomKnobs(i)).release(), std::memory_order_release);
    }
    static boothfx::ReverbKnobs roomKnobs(int i) {
        boothfx::ReverbKnobs k; k.pre = 0.05; k.diff = 1; k.locut = 0.1; k.hicut = 1; k.sep = 1;
        static const double size[4] = {0.2, 0.6, 0.75, 0.95}, decay[4] = {0.33, 0.55, 0.62, 0.72}, damp[4] = {0.6, 0.85, 1.0, 0.75}, er[4] = {0.5, 0.3, 0.45, 0.25};
        k.size = size[i]; k.decay = decay[i]; k.damp = damp[i]; k.er = er[i];
        return k;
    }

    // ---- keys in (at their sample)
    void keyOn(int note, int vel) {
        const float *p = eng.p.v;
        if (p[kcKit] >= 0.5f || (p[kcChord] < 0.5f && p[kcFall] < 0.5f)) { eng.noteOn(note, vel); if (p[kcKit] < 0.5f) samplerOn(note, vel); if (note >= 0 && note < 128) plain[note] = true; return; }   // as it always was
        if (nKeys < 16) { keys[nKeys] = note; keyVel[nKeys] = vel; nKeys++; }
        const bool prog = p[kcChord] >= 0.5f && (int)std::lround(p[kcChordMode]) == 2;
        if (prog) { endRun(); runKey = note; runVel = vel; runStep = 0; runLeft = chordSamples(); }
        if (p[kcFall] >= 0.5f) { refillPool(); if (!fallOn) { fallOn = true; fallStep = 0; fallLeft = 0; fallIdx = 0; } return; }
        playChord(note, vel, prog ? 0 : -1);
    }
    void keyOff(int note) {
        const float *p = eng.p.v;
        int k = 0; bool was = false; for (int i = 0; i < nKeys; i++) if (keys[i] != note) { keys[k] = keys[i]; keyVel[k] = keyVel[i]; k++; } else was = true;
        nKeys = k;
        if (!was) { eng.noteOff(note); samplerOff(note); if (note >= 0 && note < 128) plain[note] = false; return; }             // a key the plain path started
        if (note == runKey) endRun();
        if (p[kcFall] >= 0.5f || fallOn) { refillPool(); if (!fallPool) fallOn = false; return; }
        releaseKey(note);
    }
    void allOff() { eng.allOff(); for (auto &v : sv) if (v.on && v.held) release(v); nKeys = 0; nEv = 0; runKey = -1; fallOn = false; fallPool = 0; for (int n = 0; n < 128; n++) if (active[n]) { active[n] = false; } for (auto &a : plain) a = false; for (int i = 0; i < 16; i++) keyN[i] = 0; }

    // ---- one sample: the keys' timing, the synth, the sampler, the texture
    void sample(double &L, double &R) {
        if (nEv || runKey >= 0 || fallOn) tick();
        const float *p = eng.p.v;
        const double b = p[kcBlend] / 100.0, gS = std::min(1.0, 2 * (1 - b)), gP = std::min(1.0, 2 * b);
        double l = eng.process(), r = eng.lastR;
        if (gS != 1) { l *= gS; r *= gS; }
        if (anySv && gP > 0) { double s = samplerTick() * gP; l += s; r += s; }
        else if (anySv) samplerTick();
        const int tx = (int)std::lround(p[kcTexture]);
        if (tx > 0 || texEnv > 0) { double tl, tr; texture(tx, tl, tr); l += tl; r += tr; }
        L = l; R = r;
    }

    // ---- after the voices, a block at a time: FILTER, EQ, TAPE, then the FX RACK
    void post(float *L, float *R, int n) {
        for (int at = 0; at < n; at += kMaxBlock) postBlock(L + at, R + at, std::min(kMaxBlock, n - at));
    }

    double tailSeconds() const {
        const float *p = eng.p.v; double t = eng.tailSeconds() + p[kcSmpRelease] / 1000.0;
        if (p[kcFall] >= 0.5f) t += 2.0;
        if (p[kcFxBypass] < 0.5f) { if (p[kcFxDelay] >= 0.5f) t += 4.0; if (p[kcFxReverb] >= 0.5f) t += 6.0; }
        if (p[kcTexture] >= 0.5f) t += 1.0;
        return t;
    }
    // for the window: which keys the chord lock / waterfall is sounding now
    bool sounding(int note) const { return note >= 0 && note < 128 && (active[note] || plain[note]); }

private:
    double fs = 48000;
    // ---- the timed notes: strummed chord notes, a waterfall's note-offs
    struct Ev { long at; int note, vel, key; bool on; };
    Ev ev[192]; int nEv = 0; long clock = 0;
    int keys[16], keyVel[16], nKeys = 0;
    int keyNotes[16][8], keyN[16]; int keyOf[16];      // the notes each key's chord is sounding (by key slot)
    bool active[128] = {}, plain[128] = {};
    int runKey = -1, runVel = 100, runStep = 0; long runLeft = 0;
    bool fallOn = false; int fallPool = 0, poolNotes[64], fallStep = 0, fallIdx = 0; long fallLeft = 0;
    uint64_t rng = 0x2545F4914F6CDD1Dull;
    double rnd() { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (double)(rng >> 11) * (1.0 / 9007199254740992.0); }

    double beatSamples() const { return fs * 60.0 / std::max(20.0, std::min(999.0, eng.tempo)); }
    long chordSamples() const { return (long)(beatSamples() * kChipChordBeats[std::max(0, std::min(2, (int)std::lround(eng.p.v[kcChordBars])))]); }

    void voiceOn(int note, int vel) {
        if (note < 0 || note > 127) return;
        if (active[note]) { eng.noteOff(note); samplerOff(note); }       // the same note again: struck afresh
        eng.noteOn(note, vel); samplerOn(note, vel); active[note] = true;
    }
    void voiceOff(int note) { if (note < 0 || note > 127 || !active[note]) return; eng.noteOff(note); samplerOff(note); active[note] = false; }
    void push(long delay, int note, int vel, int key, bool on) { if (nEv < 192) ev[nEv++] = {clock + delay, note, vel, key, on}; }

    // a key's chord: played now, or rolled in by STRUM
    void playChord(int key, int vel, int step) {
        const float *p = eng.p.v; int notes[8], n;
        if (p[kcChord] >= 0.5f) n = chipChordNotes(p, key, std::max(0, step), notes); else { notes[0] = key; n = 1; }
        const double soft = n > 2 ? std::min(1.0, 1.6 / std::sqrt((double)n)) : 1.0;
        const int v = std::max(1, (int)std::lround(vel * soft));
        const bool strum = p[kcStrum] >= 0.5f && n > 1; const long gap = (long)(p[kcStrumTime] / 1000.0 * fs);
        const bool down = p[kcStrumDown] >= 0.5f;
        int slot = slotOf(key, true); keyN[slot] = n;
        for (int i = 0; i < n; i++) {
            const int note = notes[down ? n - 1 - i : i]; keyNotes[slot][i] = note;
            if (strum && i > 0) push(gap * i, note, v, key, true); else voiceOn(note, v);
        }
    }
    int slotOf(int key, bool make) {
        for (int i = 0; i < 16; i++) if (keyOf[i] == key && keyN[i] > 0) return i;
        if (!make) return -1;
        for (int i = 0; i < 16; i++) if (keyN[i] <= 0) { keyOf[i] = key; return i; }
        keyOf[0] = key; return 0;
    }
    void releaseKey(int key) {
        int k = 0; for (int i = 0; i < nEv; i++) if (!(ev[i].on && ev[i].key == key)) ev[k++] = ev[i]; nEv = k;    // strummed notes not yet in: never
        const int s = slotOf(key, false); if (s < 0) return;
        for (int i = 0; i < keyN[s]; i++) { bool other = false; for (int j = 0; j < 16; j++) if (j != s && keyN[j] > 0) for (int q = 0; q < keyN[j]; q++) other |= keyNotes[j][q] == keyNotes[s][i]; if (!other) voiceOff(keyNotes[s][i]); }
        keyN[s] = 0;
    }
    void endRun() { if (runKey < 0) return; const int k = runKey; runKey = -1; if (eng.p.v[kcFall] < 0.5f) releaseKey(k); }

    // the waterfall's notes: every held key's chord (or the keys), over its octaves
    void refillPool() {
        const float *p = eng.p.v; int base[32], nb = 0;
        for (int i = 0; i < nKeys; i++) {
            int notes[8], n;
            if (p[kcChord] >= 0.5f) n = chipChordNotes(p, keys[i], keys[i] == runKey ? runStep : 0, notes); else { notes[0] = keys[i]; n = 1; }
            for (int j = 0; j < n && nb < 32; j++) { bool have = false; for (int q = 0; q < nb; q++) have |= base[q] == notes[j]; if (!have) base[nb++] = notes[j]; }
        }
        std::sort(base, base + nb);
        const int oct = std::max(1, std::min(4, (int)std::lround(p[kcFallOct])));
        fallPool = 0;
        for (int o = 0; o < oct; o++) for (int i = 0; i < nb && fallPool < 64; i++) if (base[i] + 12 * o <= 127) poolNotes[fallPool++] = base[i] + 12 * o;
    }
    int fallNext() {
        const int N = fallPool, way = std::max(0, std::min(4, (int)std::lround(eng.p.v[kcFallDir]))); const int s = fallStep++;
        if (N <= 1) return 0;
        switch (way) {
            case 1: return N - 1 - s % N;
            case 2: { const int per = 2 * N - 2, k = s % per; return k < N ? k : per - k; }
            case 3: { int i = (int)(rnd() * N); if (i == fallIdx) i = (i + 1 + (int)(rnd() * (N - 1))) % N; return i; }
            case 4: { const int run = std::min(4, N), k = s % run, start = (s / run) % N; return (start + k) % N; }
            default: return s % N;
        }
    }
    void tick() {
        clock++;
        for (int i = 0; i < nEv;) {
            if (ev[i].at <= clock) { const Ev e = ev[i]; ev[i] = ev[--nEv]; if (e.on) voiceOn(e.note, e.vel); else voiceOff(e.note); }
            else i++;
        }
        const float *p = eng.p.v;
        if (runKey >= 0 && --runLeft <= 0) {                // PROGRESSION: on to the next chord
            runLeft = chordSamples(); runStep++;
            if (p[kcFall] >= 0.5f) refillPool();
            else { const int s = slotOf(runKey, false); if (s >= 0) { for (int i = 0; i < keyN[s]; i++) voiceOff(keyNotes[s][i]); keyN[s] = 0; } playChord(runKey, runVel, runStep); }
        }
        if (fallOn && --fallLeft <= 0) {                     // WATERFALL: the next note pours in
            const double per = kChipFallPerBeat[std::max(0, std::min(5, (int)std::lround(p[kcFallRate])))];
            fallLeft = std::max(1L, (long)std::lround(beatSamples() / per));
            if (fallPool > 0) {
                const int idx = fallNext(); fallIdx = idx; const int note = poolNotes[idx];
                int vel = 100; for (int i = 0; i < nKeys; i++) vel = i == 0 ? keyVel[i] : std::max(vel, keyVel[i]);
                const double fade = p[kcFallFade] / 100.0, pos = fallPool > 1 ? (double)((fallStep - 1) % fallPool) / (fallPool - 1) : 0;
                vel = std::max(1, (int)std::lround(vel * (1.0 - 0.75 * fade * pos)));
                voiceOn(note, vel);
                for (int i = 0; i < nEv; i++) if (!ev[i].on && ev[i].note == note) ev[i].at = -1;     // its older note-off would cut this one
                for (int i = 0; i < nEv;) if (!ev[i].on && ev[i].at < 0) ev[i] = ev[--nEv]; else i++;
                const long ring = (long)std::lround(p[kcFallRing]) * fallLeft;
                push(ring, note, 0, -1, false);
            }
        }
    }

    // ---- SAMPLER
    static constexpr double kSmpLevel = 0.3;          // a full slot's peak lands where a chip note's does
    struct SVoice { bool on = false, held = false; int note = 60, slot = 0; const Clip *c = nullptr; double pos = 0, inc = 1, env = 0, relFrom = 0, relT = 0, vel = 1, gain = 1; int stage = 0; uint64_t age = 0; bool rev = false, loop = false; };
    SVoice sv[32]; uint64_t svAge = 0; bool anySv = false;
    std::atomic<const Clip *> clip[2] = {nullptr, nullptr};
    void samplerOn(int note, int vel) {
        const float *p = eng.p.v; if (p[kcBlend] <= 0) return;
        for (int s = 0; s < 2; s++) {
            const Clip *c = clipOf(s); const int choice = (int)std::lround(p[kcSmpA + s]);
            if (!c || choice == kChipSlotEmpty || c->x.size() < 16 || p[kcSmpALevel + s] <= 0) continue;
            SVoice *v = &sv[0]; for (auto &x : sv) if (!x.on) { v = &x; break; } else if (x.age < v->age) v = &x;
            *v = SVoice(); v->on = v->held = true; v->note = note; v->slot = s; v->c = c; v->age = ++svAge; v->vel = vel / 127.0;
            const double semis = note - c->root + 12.0 * std::lround(p[kcSmpAOct + s]) + std::lround(p[kcSmpATune + s]);
            v->inc = std::exp2(semis / 12.0) * c->rate / fs;
            v->rev = p[kcSmpARev + s] >= 0.5f; v->loop = p[kcSmpALoop + s] >= 0.5f;
            v->gain = kSmpLevel * p[kcSmpALevel + s] / 100.0 * (p[kcSmpNorm] >= 0.5f ? 0.9 / std::max(1e-4f, c->peak) : 1.0);
            anySv = true;
        }
    }
    void samplerOff(int note) { for (auto &v : sv) if (v.on && v.held && v.note == note) release(v); }
    void release(SVoice &v) { v.held = false; v.stage = 2; v.relFrom = v.env; v.relT = 0; }
    static double at(const std::vector<float> &x, double i) {       // cubic between samples
        const long n = (long)x.size(); long k = (long)std::floor(i); double t = i - k;
        auto s = [&](long j) { return j < 0 || j >= n ? 0.0 : (double)x[j]; };
        double y0 = s(k - 1), y1 = s(k), y2 = s(k + 1), y3 = s(k + 2);
        return y1 + 0.5 * t * (y2 - y0 + t * (2 * y0 - 5 * y1 + 4 * y2 - y3 + t * (3 * (y1 - y2) + y3 - y0)));
    }
    double samplerTick() {
        const float *p = eng.p.v; const double dt = 1.0 / fs;
        const double a = p[kcSmpAttack] / 1000.0, d = p[kcSmpDecay] / 1000.0, su = p[kcSmpSustain] / 100.0, r = p[kcSmpRelease] / 1000.0;
        const bool declick = p[kcSmpDeclick] >= 0.5f; double out = 0; bool any = false;
        for (auto &v : sv) {
            if (!v.on) continue;
            const std::vector<float> &x = v.c->x; const double len = (double)x.size();
            if (v.stage == 0) { v.env = a <= 0 ? 1.0 : v.env + dt / a; if (v.env >= 1) { v.env = 1; v.stage = 1; } }
            else if (v.stage == 1) { if (v.env > su) v.env = std::max(su, v.env - dt * (1 - su) / std::max(d, 1e-4)); }
            else { v.relT += dt; v.env = v.relFrom * std::max(0.0, 1 - v.relT / std::max(r, 1e-4)); if (v.env <= 0) { v.on = false; continue; } }
            // the loop: the middle of the sound, joined with a short crossfade
            const double ls = 0.25 * len, le = 0.85 * len, xf = std::min(0.03 * v.c->rate, 0.2 * (le - ls));
            if (v.pos >= len - 1 && !(v.loop && v.held)) { v.on = false; continue; }
            auto rd = [&](double q) { return at(x, v.rev ? len - 1 - q : q); };
            double y = rd(v.pos);
            if (v.loop && v.held && len > 0.2 * v.c->rate && v.pos > le - xf) { const double t = (v.pos - (le - xf)) / xf; y = (1 - t) * y + t * rd(v.pos - (le - ls)); }
            if (declick) {
                const double inN = 0.002 * v.c->rate, outN = 0.006 * v.c->rate;
                if (v.pos < inN) y *= v.pos / inN;
                if (!(v.loop && v.held) && len - v.pos < outN) y *= std::max(0.0, (len - v.pos) / outN);
            }
            out += y * v.env * v.vel * v.gain; any = true;
            v.pos += v.inc * (eng.bend != 0 ? std::exp2(eng.bend / 12.0) : 1.0);
            if (v.loop && v.held && len > 0.2 * v.c->rate && v.pos >= le) v.pos -= (le - ls);
        }
        anySv = any;
        return out;
    }

    // ---- TEXTURE
    struct Tex { double a = 0, b = 0, c = 0, d = 0, crack = 0, crackR = 0, ph = 0, lfo = 0; double ping[8] = {}, pingF[8] = {}, pingP[8] = {}, pingPan[8] = {}; int nPing = 0; frost::Biquad f[4]; double lastCut = -1; };
    Tex tex; double texEnv = 0;
    double noise() { return rnd() * 2 - 1; }
    void texture(int type, double &L, double &R) {
        const float *p = eng.p.v;
        bool playing = nKeys > 0 || anySv; for (int i = 0; i < kVoices && !playing; i++) playing = eng.voiceGain[i] > 1e-3f;   // a key down counts however softly it was played
        for (int n = 0; n < 128 && !playing; n++) playing = plain[n];
        const double target = type <= 0 ? 0.0 : (p[kcTextureFollow] < 0.5f || playing ? 1.0 : 0.0);
        const double k = target > texEnv ? 1 - std::exp(-1 / (0.08 * fs)) : 1 - std::exp(-1 / (0.9 * fs));
        texEnv += (target - texEnv) * k; if (texEnv < 1e-6 && target == 0) { texEnv = 0; L = R = 0; return; }
        const double lvl = p[kcTextureLevel] / 100.0 * 0.12 * texEnv; double l = 0, r = 0;
        Tex &t = tex;
        auto pings = [&](double decay) { for (int i = 0; i < t.nPing;) { t.pingP[i] += t.pingF[i] / fs; double y = t.ping[i] * (std::sin(6.283185307 * t.pingP[i]) + 0.35 * std::sin(6.283185307 * 2.76 * t.pingP[i])); l += y * (1 - t.pingPan[i]); r += y * (1 + t.pingPan[i]); t.ping[i] *= decay; if (t.ping[i] < 1e-4) { t.nPing--; t.ping[i] = t.ping[t.nPing]; t.pingF[i] = t.pingF[t.nPing]; t.pingP[i] = t.pingP[t.nPing]; t.pingPan[i] = t.pingPan[t.nPing]; } else i++; } };
        auto ping = [&](double hz, double amp) { if (t.nPing < 8) { int i = t.nPing++; t.ping[i] = amp; t.pingF[i] = hz; t.pingP[i] = 0; t.pingPan[i] = rnd() * 1.4 - 0.7; } };
        switch (type) {
            case 1: {   // VINYL: crackle, a soft hiss, a low rumble
                if (rnd() < 0.00035) t.crack = (rnd() < 0.5 ? -1 : 1) * (0.4 + 0.6 * rnd()); if (rnd() < 0.00035) t.crackR = (rnd() < 0.5 ? -1 : 1) * (0.4 + 0.6 * rnd());
                const double n = noise(); t.a += (n - t.a) * 0.05; t.b += (noise() - t.b) * 0.002;
                l = t.crack + 0.12 * (n - t.a) + 0.6 * t.b; r = t.crackR + 0.12 * (n - t.a) + 0.6 * t.b; t.crack *= 0.55; t.crackR *= 0.55; break;
            }
            case 2: { const double n1 = noise(), n2 = noise(); t.a += (n1 - t.a) * 0.4; t.b += (n2 - t.b) * 0.4; l = 0.35 * (n1 - t.a); r = 0.35 * (n2 - t.b); break; }   // TAPE HISS
            case 3: {   // RAIN: a bed of soft noise and drops
                t.a += (noise() - t.a) * 0.18; t.b += (noise() - t.b) * 0.18; l = 0.25 * t.a; r = 0.25 * t.b;
                if (rnd() < 0.0025) ping(2200 + 3000 * rnd(), 0.12 + 0.12 * rnd());
                pings(std::exp(-1 / (0.004 * fs))); break;
            }
            case 4: {   // WIND: noise through a band that wanders, in gusts
                t.lfo += 1 / fs; const double c = 380 + 320 * std::sin(0.31 * 6.283 * t.lfo) + 140 * std::sin(0.13 * 6.283 * t.lfo + 1);
                if (std::fabs(c - t.lastCut) > 4) { t.f[0].highpass(c, 2.2, fs); t.f[1].lowpass(c, 2.2, fs); t.f[2].highpass(c * 1.15, 2.2, fs); t.f[3].lowpass(c * 1.15, 2.2, fs); t.lastCut = c; }
                const double gust = 0.55 + 0.45 * std::sin(0.07 * 6.283 * t.lfo) * std::sin(0.19 * 6.283 * t.lfo + 0.5);
                l = 1.6 * gust * t.f[1].run(t.f[0].run(noise())); r = 1.6 * gust * t.f[3].run(t.f[2].run(noise())); break;
            }
            case 5: {   // SNOWFALL: hushed air and tiny glints
                t.a += (noise() - t.a) * 0.03; t.b += (noise() - t.b) * 0.03; l = 0.35 * t.a; r = 0.35 * t.b;
                if (rnd() < 0.0005) ping(4200 + 4000 * rnd(), 0.05 + 0.05 * rnd());
                pings(std::exp(-1 / (0.07 * fs))); break;
            }
            case 6: {   // CHIMES: wind chimes on the song's key, five notes of its scale
                static const int penta[2][5] = {{0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}};
                if (rnd() < 1.3 / fs) { const int key = (int)std::lround(p[kcChordKey]), sc = p[kcChordScale] >= 0.5f; const int nn = 84 + key + penta[sc][(int)(rnd() * 5) % 5] + (rnd() < 0.3 ? 12 : 0); ping(440 * std::exp2((nn - 69) / 12.0), 0.18 + 0.1 * rnd()); }
                pings(std::exp(-1 / (1.4 * fs))); break;
            }
            case 7: {   // RADIO: static in a narrow band, bursts, a faint whistle drifting
                t.lfo += 1 / fs; if (t.lastCut < 0) { t.f[0].highpass(900, 0.9, fs); t.f[1].lowpass(3200, 0.9, fs); t.lastCut = 1; }
                if (rnd() < 0.0004) t.crack = 0.8 * rnd();
                const double s = t.f[1].run(t.f[0].run(noise())) * (0.5 + t.crack); t.crack *= 0.9995;
                t.ph += (1150 + 220 * std::sin(0.09 * 6.283 * t.lfo)) / fs; const double w = 0.04 * std::sin(6.283185307 * t.ph);
                l = r = 0.7 * s + w; break;
            }
            default: break;
        }
        L = l * lvl; R = r * lvl;
    }

    // ---- FILTER, EQ, TAPE, RACK
    frost::Ladder lad[2]; frost::Biquad bq[4], eq[6]; double cutNow = 20000; int filtMode = 0; double eqNow[3] = {0, 0, 0}; double tapeLp[2] = {0, 0};
    boothfx::Echo echo; boothfx::Chorus chorus; boothfx::Reverb rev; frostcomp::Compressor comp; ph3::Engine ph[2];
    std::atomic<boothfx::Convolver *> pool[4] = {nullptr, nullptr, nullptr, nullptr}; int roomNow = -1;
    double fxAmt[6] = {0, 0, 0, 0, 0, 0};
    std::vector<float> wl, wr, dl, dr;
    boothfx::EchoKnobs echoK; boothfx::ChorusKnobs chorusK; double compSq = -1, phRate = -1, phDepth = -1;

    // a rack slot's switch, eased over 20 ms so nothing clicks: false when it is off and quiet (skip it)
    bool fxEase(int i, bool on, int n, double &a0, double &a1) {
        a0 = fxAmt[i]; const double step = n / (0.02 * fs);
        fxAmt[i] = on ? std::min(1.0, fxAmt[i] + step) : std::max(0.0, fxAmt[i] - step); a1 = fxAmt[i];
        return a0 > 0 || a1 > 0;
    }
    void postBlock(float *L, float *R, int n) {
        const float *p = eng.p.v;
        // FILTER
        const int fm = std::max(0, std::min(4, (int)std::lround(p[kcFilter])));
        if (fm) {
            const double target = std::max(20.0, std::min(0.45 * fs, (double)p[kcFilterCut])), res = p[kcFilterRes] / 100.0;
            if (fm != filtMode) { for (auto &l : lad) l.reset(); for (auto &b : bq) b.reset(); cutNow = target; }
            cutNow += (target - cutNow) * std::min(1.0, n / (0.015 * fs));
            if (fm == 1) {
                const double k = res * 3.7; for (auto &l : lad) l.place(cutNow, fs);
                for (int i = 0; i < n; i++) { L[i] = (float)lad[0].run(L[i] * (1 + 0.7 * k), k, k > 0 ? 0.15 : 0); R[i] = (float)lad[1].run(R[i] * (1 + 0.7 * k), k, k > 0 ? 0.15 : 0); }
            } else {
                // HIGH PASS rings at most +14 dB at the cutoff. BAND PASS is two band-pass sections whose peak is 1 (RBJ, 0 dB at
                // the centre), so RESONANCE narrows the band and never piles gain on gain: it was a resonant high-pass into a
                // resonant low-pass at one frequency, which multiplied their peaks (16 times full scale at RESONANCE 76).
                const double q = 0.707 + res * 4.3;
                // A band-pass of peak 1 is half of (the sound minus its all-pass at the same frequency and q): the suite's one
                // biquad (FrostSuite/kit/biquad.hpp) has the all-pass, so the band is built from it.
                const double bw = 0.6 + res * 5;
                for (int c = 0; c < 2; c++) {
                    if (fm == 2) bq[c].highpass(cutNow, q, fs);
                    else if (fm == 3) { bq[c].allpass(cutNow, bw, fs); bq[2 + c].allpass(cutNow, bw, fs); }
                    else bq[c].peak(cutNow, 0.5 + res * 6, -40, fs);
                }
                for (int i = 0; i < n; i++) {
                    double l, r;
                    if (fm == 3) {
                        l = 0.5 * (L[i] - bq[0].run(L[i])); r = 0.5 * (R[i] - bq[1].run(R[i]));
                        l = 0.5 * (l - bq[2].run(l)) * (1.4 + res); r = 0.5 * (r - bq[3].run(r)) * (1.4 + res);   // the band's own loudness back
                    } else { l = bq[0].run(L[i]); r = bq[1].run(R[i]); }
                    L[i] = (float)l; R[i] = (float)r;
                }
            }
        }
        filtMode = fm;
        // EQ
        const double e[3] = {p[kcEqLow], p[kcEqMid], p[kcEqHigh]};
        if (e[0] != 0 || e[1] != 0 || e[2] != 0) {
            if (e[0] != eqNow[0] || e[1] != eqNow[1] || e[2] != eqNow[2]) for (int c = 0; c < 2; c++) { eq[c].lowshelf(200, 0.707, e[0], fs); eq[2 + c].peak(1000, 0.8, e[1], fs); eq[4 + c].highshelf(5000, 0.707, e[2], fs); }
            for (int i = 0; i < n; i++) { L[i] = (float)eq[4].run(eq[2].run(eq[0].run(L[i]))); R[i] = (float)eq[5].run(eq[3].run(eq[1].run(R[i]))); }
        } else if (eqNow[0] != 0 || eqNow[1] != 0 || eqNow[2] != 0) for (auto &b : eq) b.reset();
        for (int i = 0; i < 3; i++) eqNow[i] = e[i];
        // TAPE
        if (p[kcTape] > 0) {
            const double t = p[kcTape] / 100.0, push = 1 + 3 * t, lp = 1 - std::exp(-6.283185307 * (16000 - 9000 * t) / fs);
            for (int i = 0; i < n; i++) {
                tapeLp[0] += (frost::softDrive((double)L[i], push) - tapeLp[0]) * lp; tapeLp[1] += (frost::softDrive((double)R[i], push) - tapeLp[1]) * lp;
                L[i] = (float)tapeLp[0]; R[i] = (float)tapeLp[1];
            }
        } else tapeLp[0] = tapeLp[1] = 0;
        // THE RACK: six places, each holding one unit (kcRack1..6: 0 COMP, 1 CHORUS, 2 PHASER, 3 DELAY, 4 REVERB, 5 WIDE),
        // run in the places' order. As it comes the places hold them in that order (every older sound is unchanged); a
        // unit named twice runs once, at its first place, and a unit in no place runs after the last, so none is lost.
        const bool by = p[kcFxBypass] >= 0.5f; double a0, a1;
        auto ramp = [&](int i) { return a0 + (a1 - a0) * (double)i / n; };
        auto unit = [&](int u) {
        switch (u) {
        case 0: if (fxEase(3, !by && p[kcFxComp] >= 0.5f, n, a0, a1)) {
            if (a0 == 0) comp.clear();
            if (compSq != p[kcFxCompSqueeze]) { compSq = p[kcFxCompSqueeze]; frostcomp::Settings s; s.autogain = false; comp.s = frostcomp::hitSettings(frostcomp::kVocalT, compSq / 100.0, s); }
            std::copy(L, L + n, dl.begin()); std::copy(R, R + n, dr.begin());
            const float *in[2] = {dl.data(), dr.data()}; float *out[2] = {wl.data(), wr.data()};
            comp.process(in, out, 2, nullptr, 0, n);
            for (int i = 0; i < n; i++) { const double g = ramp(i); L[i] = (float)(L[i] * (1 - g) + wl[i] * g); R[i] = (float)(R[i] * (1 - g) + wr[i] * g); }
        }
        break;
        case 1: if (fxEase(2, !by && p[kcFxChorus] >= 0.5f, n, a0, a1)) {
            if (a0 == 0) chorus.clear();
            if (chorusK.depth != p[kcFxChorusDepth] / 100.0) { chorusK.depth = p[kcFxChorusDepth] / 100.0; chorus.set(chorusK); }
            chorus.process(L, R, wl.data(), wr.data(), n);
            const double m = p[kcFxChorusMix] / 100.0;
            for (int i = 0; i < n; i++) { const double g = ramp(i) * m; L[i] = (float)(L[i] * (1 - 0.4 * g) + wl[i] * g); R[i] = (float)(R[i] * (1 - 0.4 * g) + wr[i] * g); }
        }
        break;
        case 2: if (fxEase(5, !by && p[kcFxPhaser] >= 0.5f, n, a0, a1)) {
            if (a0 == 0) { for (auto &x : ph) x.reset(); }
            if (phRate != p[kcFxPhaserRate] || phDepth != p[kcFxPhaserDepth]) { phRate = p[kcFxPhaserRate]; phDepth = p[kcFxPhaserDepth]; for (auto &x : ph) { x.set(ph3::kRate, (float)phRate); x.set(ph3::kDepth, (float)phDepth); } }
            std::copy(L, L + n, wl.begin()); std::copy(R, R + n, wr.begin());
            ph[0].process(wl.data(), wl.data(), n); ph[1].process(wr.data(), wr.data(), n);
            for (int i = 0; i < n; i++) { const double g = ramp(i); L[i] = (float)(L[i] * (1 - g) + wl[i] * g); R[i] = (float)(R[i] * (1 - g) + wr[i] * g); }
        }
        break;
        case 3: if (fxEase(0, !by && p[kcFxDelay] >= 0.5f, n, a0, a1)) {
            if (a0 == 0) echo.clear();
            boothfx::EchoKnobs k; k.mode = p[kcFxDelayPing] >= 0.5f ? 1.0 : 0.0; k.fb = p[kcFxDelayFeedback] / 100.0; k.cutoff = 0.62;
            k.time = (kChipDelaySixteenths[std::max(0, std::min(6, (int)std::lround(p[kcFxDelayTime])))] - 1) / 15.0; k.offset = 0.5;
            echo.set(k, 60.0 / std::max(20.0, eng.tempo), a0 == 0);
            const double m = p[kcFxDelayMix] / 100.0 * 0.8;
            for (int i = 0; i < n; i++) { const double g = ramp(i) * m; dl[i] = (float)(L[i] * g); dr[i] = (float)(R[i] * g); }
            echo.process(dl.data(), dr.data(), wl.data(), wr.data(), n);
            for (int i = 0; i < n; i++) { L[i] += wl[i]; R[i] += wr[i]; }
        }
        break;
        case 4: if (fxEase(1, !by && p[kcFxReverb] >= 0.5f, n, a0, a1)) {
            const int want = roomWanted();
            if (want != roomNow && rev.canTake()) if (boothfx::Convolver *c = pool[want].load(std::memory_order_acquire)) { rev.take(c); roomNow = want; }
            rev.takeRetired();                               // the pool owns every room: nothing to free
            if (a0 == 0) rev.clear();
            const double m = p[kcFxReverbMix] / 100.0 * 1.1;
            for (int i = 0; i < n; i++) dl[i] = (float)(0.5 * (L[i] + R[i]) * ramp(i) * m);
            rev.process(dl.data(), wl.data(), wr.data(), n);
            for (int i = 0; i < n; i++) { L[i] += wl[i]; R[i] += wr[i]; }
        }
        break;
        case 5: if (fxEase(4, !by && p[kcFxWide] >= 0.5f, n, a0, a1)) {
            const double w = p[kcFxWideWidth] / 100.0;
            for (int i = 0; i < n; i++) { const double g = ramp(i), m = 0.5 * (L[i] + R[i]), s = 0.5 * (L[i] - R[i]) * (1 + g * (w - 1)); L[i] = (float)(m + s); R[i] = (float)(m - s); }
        }
        break;
        } };
        int order[kRackUnits]; chipRackOrder(p, order); for (int u : order) unit(u);
        // VOLUME, last: glided across the block so a move never clicks; at 100% (every older sound) it is not touched
        const double vt = p[kcVolume] / 100.0;
        if (volFresh) { volNow = vt; volFresh = false; }   // the first block after a reset: the sound's own VOLUME from its first sample (a
                                                          // plugin is reset before the host's values reach it, so no glide up from 100%)
        if (vt != 1.0 || volNow != 1.0) {
            const double v0 = volNow; volNow = vt;
            for (int i = 0; i < n; i++) { const double g = v0 + (vt - v0) * (i + 1) / n; L[i] = (float)(L[i] * g); R[i] = (float)(R[i] * g); }
        }
    }
    double volNow = 1.0; bool volFresh = true;
};

} // namespace chip
