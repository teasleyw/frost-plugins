// CHOIR LEAD -- a pedal that turns a banjo or a guitar into the lead of a choir, with a shimmer behind it: the choir
// in Left 4 Dead's finale song "Skin on Our Teeth", played by whatever you pick. A Frost original (no real pedal to
// copy), in the suite's pedal shape (FrostSuite/kit/pedal.hpp), so it runs as its own FL plugin and as a slot in Frost
// Cab's pedalboard.
//
// His ask, 2026-12-02: "a effect like pedal that turns a banjo or guuitar into the lead of the choir and it plays like
// a shimmer effect behind whatever the instrument plays". Asked how dry and choir should mix: "should be a wet knob you
// make the default/ preset whatever sounds most correct". Asked what the choir sings over a chord: "whatever the song
// does" -- and the song's choir sings ONE note in unison (README, "Choir Lead": every passage is one harmonic series),
// so the choir sings the TOP NOTE OF THE NEWEST PLUCK OR STRUM, like a melody line.
//
// The parts, in order:
//   1. the ear (choirlead_tracker.hpp): every 5.3 ms it lists the notes ringing in the last 85 ms and which of them
//      leads (the newest strum's top note; a string waking in sympathy, a chord's low strings and a harmonic never do).
//      Measured on his 103 guitar one-shots: 97.2% of frames on the right note, 0.3% an octave off, the right note
//      48 ms after the pluck (median; 90% within 75 ms). It adds no delay: the choir swells in over 0.7 s anyway.
//   2. the choir (FrostSuite/kit/choir.hpp, the suite's ONE choir voice, shared with Frost Strings' choir rows): up to
//      eight singers on the lead's pitch, through the song's measured vowel. It swells while the note rings, holding at
//      the pluck's strength (squashed, so a soft pick still sings), and lets go when the note dies.
//   3. the shimmer (FrostSuite/kit/shimmer.hpp, the suite's ONE shimmer, the same hall Frost Chip's MAGIC uses): the
//      choir and a little of the instrument go into a big hall whose tail climbs an octave -- the song's wash of
//      higher notes after each held note.
// Zero latency. No allocation after prepare(). reset() renders exactly as fresh (the choir's singers are seeded).
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include "../../FrostSuite/kit/choir.hpp"     // frost::choir::Section, the suite's one choir (SUITE.md rule 1)
#include "../../FrostSuite/kit/shimmer.hpp"   // frost::Shimmer, the suite's one shimmer
#include "choirlead_tracker.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace choirlead {

// ------------------------------------------------------------------------------------------------ parameters
// The vowels are the shared choir's own (kVowels), in its order: kSkinHeld is the song's choir (its held G#4), kSkin
// the song's sliding lead line (a slide guitar / violin, the shared voice's owner found; not the choir).
inline constexpr const char *kVowelNames[] = {"Song's slide", "Song's choir", "Ah", "Aw", "Oo", "Ee"};
static_assert(std::size(kVowelNames) == (size_t)frost::choir::kNumVowels, "one name per shared vowel");
inline constexpr const char *kOctaveNames[] = {"Down", "As played", "Up", "Song's range"};   // only ever APPEND
inline constexpr const char *kStyleNames[] = {"Held choir", "Sliding line"};   // kHeld (the song's choir) / kMelody (its slide line)
enum { kWet = 0, kChoir, kShimmer, kSwell, kDecay, kVowel, kVoices, kOctave, kStyle, kGlide, kWidth, kSettle };   // only ever APPEND
inline constexpr frost::Param kParams[] = {
    {"Wet", 0, 100, 60, frost::Unit::Percent},          // 50: guitar and choir both full; under, less choir; over, less guitar
    {"Choir", 0, 100, 100, frost::Unit::Percent},       // the singers' level inside the wet
    {"Shimmer", 0, 100, 50, frost::Unit::Percent},      // the climbing hall's level inside the wet
    {"Swell", 50, 2000, 700, frost::Unit::Milliseconds},// the choir's rise (10-90%); the song: 0.71-1.06 s
    {"Decay", 0.5f, 10, 2.5f, frost::Unit::Seconds},    // the shimmer's tail to -60 dB
    {"Vowel", 0, frost::choir::kNumVowels - 1, frost::choir::kSkinHeld, frost::Unit::Indexed, kVowelNames},
    {"Voices", 1, frost::choir::kMaxSingers, 6, frost::Unit::Generic},
    {"Octave", 0, 3, 3, frost::Unit::Indexed, kOctaveNames},   // Song's range: a lead under A3 is sung up an octave (or two) into the choir's register
    {"Style", 0, 1, 0, frost::Unit::Indexed, kStyleNames},
    {"Slide", 0, 500, 50, frost::Unit::Milliseconds},   // a new lead note is slid to over this long
    {"Spread", 0, 400, 180, frost::Unit::Percent},          // the singers across the stereo: 0 one spot, 100 wall to wall, over 100 the sides lifted
    {"Wait", 0, 600, 80, frost::Unit::Milliseconds},    // a new note must lead this long before the choir moves to it
};
inline constexpr frost::PedalInfo kInfo = {"Choir Lead", "ChLd", "ChoirLead", kParams, std::size(kParams), frost::Io::MonoIn};

// ------------------------------------------------------------------------------------------------ the engine
class Engine {
public:
    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate;
        envA = 1.f - (float)std::exp(-1.0 / (kEnvRmsS * fs)); envRel = (float)std::exp(-1.0 / (kEnvHoldS * fs));
        ear.prepare(fs);
        shim.prepare(fs, decay, kClimb);
        prepared = true;
        rebuildChoir();
        reset();
    }
    void reset() {
        ear.reset(); pick.reset(); choir.reset(); shim.clear();
        gateNow = 0; hzNow = 0; live = false; sung = -1; sungBorn = 0; pending = -1; pendingBorn = 0; pendingSince = 0; sungSince = 0; levelS = 0; atHold = -1; lastHzFrom = -1; lastHzBorn = 0; env2 = 0; envHold = 0; foldMul = 1;
        dryS = dryT; wetS = wetT; choirS = choirT; shimS = shimT;
    }
    void set(int id, float v) {
        switch (id) {
        case kWet: { const float w = std::clamp(v, 0.f, 100.f) / 100; dryT = std::min(1.f, 2 * (1 - w)); wetT = std::min(1.f, 2 * w); break; }
        case kChoir: choirT = std::clamp(v, 0.f, 100.f) / 100; break;
        case kShimmer: shimT = std::clamp(v, 0.f, 100.f) / 100; break;
        case kSwell: swellMs = std::clamp(v, 50.f, 2000.f); choir.shape.onMs = swellMs; break;
        case kDecay: decay = std::clamp(v, 0.5f, 10.f); shim.setDecay(decay); break;
        case kVowel: { const int w = std::clamp((int)std::lround(v), 0, frost::choir::kNumVowels - 1); if (w != vowel) { vowel = w; choir.setVowel(vowel); } break; }
        case kVoices: { const int n = std::clamp((int)std::lround(v), 1, frost::choir::kMaxSingers); if (n != voices) { voices = n; rebuildChoir(); } break; }
        case kOctave: octave = std::clamp((int)std::lround(v), 0, 3); break;
        case kStyle: { const int s = std::clamp((int)std::lround(v), 0, 1); if (s != style) { style = s; applyShape(); } break; }
        case kGlide: glideMs = std::clamp(v, 0.f, 500.f); choir.shape.glideMs = glideMs; break;
        case kWidth: width = std::clamp(v, 0.f, 400.f) * 0.01f; choir.shape.dryWidth = width; break;   // dryWidth: the width of the voice's DRY output (kit/choir.hpp)
        case kSettle: settleMs = std::clamp(v, 0.f, 600.f); break;
        }
    }
    void process(float *L, float *R, int n) {
        for (int at = 0; at < n; at += kChunk) {
            const int m = std::min(kChunk, n - at);
            float *l = L + at, *r = R + at; const bool mono = L == R;
            // 1. the ear, a sample at a time; the choir's pitch and strength follow it
            for (int i = 0; i < m; i++) {
                if (ear.push(l[i])) { pick.update(ear); follow(); }
                hzBuf[i] = hzNow; gateBuf[i] = gateNow;
                dry[i] = l[i]; cl[i] = 0; cr[i] = 0;
                env2 += (l[i] * l[i] - env2) * envA; envHold = std::max(std::sqrt(env2), envHold * envRel);   // the guitar's loudness, held
            }
            // 2. the choir
            choir.process(hzBuf, gateBuf, cl, cr, m);
            // 3. the shimmer behind it, and the mix
            for (int i = 0; i < m; i++) {
                dryS += (dryT - dryS) * kSmooth; wetS += (wetT - wetS) * kSmooth;
                choirS += (choirT - choirS) * kSmooth; shimS += (shimT - shimS) * kSmooth;
                double wl, wr;
                shim.run(kShimFromChoir * kChoirOut * 0.5 * (cl[i] + cr[i]) + kShimFromDry * dry[i], wl, wr);
                const float sl = (float)wl * kShimOut * shimS, sr = (float)wr * kShimOut * shimS;
                const float wetL = kChoirOut * choirS * cl[i] + sl, wetR = kChoirOut * choirS * cr[i] + sr;
                if (mono) l[i] = dryS * dry[i] + wetS * kMonoLift * 0.5f * (wetL + wetR);   // one buffer (Frost Cab's board): the middle, the wet made up
                else { l[i] = dryS * dry[i] + wetS * wetL; r[i] = dryS * dry[i] + wetS * wetR; }
            }
        }
    }
    int latency() const { return 0; }
    // one analysed frame: which note the choir sings, and how strongly
    void follow() {
        const int li = pick.leadIndex();
        const bool leadLive = pick.leadIsLive();
        const bool sungLive = sung >= 0 && pick.track(sung).live && pick.track(sung).born == sungBorn;
        if (!leadLive && !sungLive) { live = false; sung = -1; pending = -1; gateNow = 0; return; }
        const uint64_t now = ear.frameCount();
        if (leadLive && (li != sung || pick.track(li).born != sungBorn)) {
            // a new lead: the choir moves to it once it has led for the Settle time -- at once if the choir's note
            // has died (a new phrase), so a fast roll does not drag the singers through every note of it
            const uint64_t b = pick.track(li).born;
            if (li != pending || b != pendingBorn) { pending = li; pendingBorn = b; pendingSince = now; }
            const bool quiet = choir.levelNow() < 0.05f * std::max(1e-6f, gateNow);   // the choir has let go: a new phrase
            // and once the choir has moved, it stays at least kMinSungMs (a roll's in-between notes flickered it: 17 of
            // 30 notes on the L4D2 rolls lasted under 0.15 s), unless it has let go
            const bool heldLongEnough = (double)(now - sungSince) * ear.frameSeconds() * 1000 >= minSungMs;
            if (sung < 0 || quiet || ((double)(now - pendingSince) * ear.frameSeconds() * 1000 >= settleMs && heldLongEnough)) {
                sung = li; sungBorn = b; pending = -1; sungSince = now;
                levelS = pick.track(sung).level; atHold = -1;
            }
        } else pending = -1;
        if (sung < 0) { live = false; gateNow = 0; return; }
        if (!(pick.track(sung).live && pick.track(sung).born == sungBorn)) { live = true; return; }   // its string died: hold the note while the next one settles
        const auto &t = pick.track(sung);
        live = true;
        // the pitch follows the string only while it still sounds (within 12 dB of its pluck): a string being muted or
        // dying bends sharp (his strum's E2 slid to F2 as he damped it), and the choir must not bend with it
        if (t.level >= kFollowFrac * t.peak || hzNow <= 0 || sung != lastHzFrom || t.born != lastHzBorn)
        {   // Song's range: the octave fold is chosen when the note starts and KEPT while it slides -- folded per frame, a
            // slide across A3 made the choir leap an octave mid-note (the L4D2 rolls: G#4 to A3 inside one note)
            if (sung != lastHzFrom || t.born != lastHzBorn) foldMul = songRange(t.hz) / std::max(1e-6f, t.hz);
            hzNow = octave == 3 ? t.hz * foldMul : t.hz * kOct[octave];
        }
        lastHzFrom = sung; lastHzBorn = t.born;
        // the song's shape: swell to the pluck's strength and HOLD it (the record holds 1.3-1.5 s at full), then fade
        // with the string; a new pluck of the note (the tracker restarts its `born`) starts it again
        levelS += (t.level - levelS) * 0.15f;                                        // ~35 ms, over the frames
        const double age = (double)(now - t.born) * ear.frameSeconds();
        float fade = 1;
        if (age > swellMs * 0.001 + kHoldS) { if (atHold < 0) atHold = std::max(levelS, 1e-9f); fade = std::min(1.f, levelS / atHold); }
        gateNow = strength(envHold) * fade;
    }
    double tail() const { return decay + 1.5; }

    // what the window's lamp and the tests read
    bool singing() const { return live; }
    double minSungMs = kMinSungMs;           // not a knob: the tests set 0 for their control
    int sungTrack() const { return sung; }   // which of the ear's tracks the choir is on (the tests read it)
    uint64_t sungBornFrame() const { return sungBorn; }
    float leadHz() const { return hzNow; }
    float choirLevel() const { return choir.levelNow(); }
    const NoteTracker &tracker() const { return ear; }
    const LeadPicker &picker() const { return pick; }

    // THE CALIBRATION (reviewer round 2, 2026-12-02): the choir's strength is the GUITAR's own loudness -- the dry's RMS
    // over 400 ms (so a pick's click does not count; 10 ms put a let-ring note 9 dB in front), held and let down over
    // kEnvHoldS -- taken linearly: playing 10 dB softer sings the choir 10 dB softer, and a full strum sings it as loud as
    // the strum, not as loud as its one lead string. (It was the lead note's harmonic to the 0.4 power: his soft take got
    // a choir 13 dB in front of him and the L4D2 rolls one 10 dB under.) Swept on six takes (README): choir vs guitar -2.7
    // to +3.9 dB, against the record's -2 to +3 (kit/choir.hpp). The voice's gate is 0..1 and closes under 0.01.
    static float strength(float env) { return std::min(1.f, kEnvGain * std::max(0.f, env)); }

private:
    static constexpr int kChunk = 256;
    static constexpr double kClimb = 0.3;              // as Frost Chip's MAGIC > SHIMMER: the octave fed back into the hall
    static constexpr float kShimFromChoir = 1.0f, kShimFromDry = 0.35f, kShimOut = 0.55f;
    // ON A MONO BOARD (Frost Cab runs process(L, L, n)) only the middle of the choir and shimmer survives: their two sides
    // are decorrelated, so the middle is 2.6-3.1 dB under their stereo level (measured 2026-12-02 on his single notes, his
    // Take 1, his banjo take and the L4D2 rolls). The dry is the same on both sides and loses nothing. This lift puts the
    // wet back so the choir sits against the dry as it does in stereo; the dry is untouched.
    static constexpr float kMonoLift = 1.36f;   // +2.7 dB
#ifndef CL_ENV_GAIN
#define CL_ENV_GAIN 6.0f
#endif
#ifndef CL_ENV_HOLD
#define CL_ENV_HOLD 1.0
#endif
    static constexpr float kEnvGain = CL_ENV_GAIN;   // +15.6 dB: the voice opens fully at -15.6 dBFS (very hot playing), closes under -55.6 (CL_ macros: sweep hooks only)
#ifndef CL_ENV_RMS
#define CL_ENV_RMS 0.4
#endif
    static constexpr double kEnvRmsS = CL_ENV_RMS;   // the window the guitar's loudness is read over
    static constexpr double kEnvHoldS = CL_ENV_HOLD;  // a 1 s hold (8.7 dB a second): the 0.4 s window already falls 10.9 dB/s, so it never acts (swept 0.2-1 s: same render)
#ifndef CL_CHOIR_OUT
#define CL_CHOIR_OUT 1.40f
#endif
    static constexpr float kChoirOut = CL_CHOIR_OUT;   // +2.9 dB: the shared voice into the mix, set with kEnvGain so his six takes centre on the guitar
    static constexpr double kHoldS = 1.4;              // after the swell, held this long (the song: 1.3-1.5 s at full)
    static constexpr float kOct[3] = {0.5f, 1.f, 2.f};
    // Song's range: the record's choir sings G#4 (its loudest partial G#5). His strums and banjo rolls are heard by the ear
    // as their ROOT, often two octaves under what he hears on top (a strum's B3 and E4 are E2's own 3rd and 4th
    // harmonics; a banjo's A4 E5 A5 share A2 as their missing fundamental), so a lead under A3 is sung an octave up,
    // or two, until it is A3 or over. Measured on his soft strum and banjo take: README.
    // a sung note is held at least this long before the choir may move on (unless it has let go): swept 0/150/250/350 ms
    // on his banjo take and the L4D2 rolls, 250 left 0 and 1 real flickers under 0.15 s (from 12 and 6), his lines untouched
    static constexpr double kMinSungMs = 250;
    static constexpr float kFollowFrac = 0.25f;   // -12 dB under the pluck: past it, the choir holds its pitch
    static constexpr float kSongLowHz = 213.7f;   // a quarter-tone under A3, so an A3 sung a little flat is not thrown up an octave
    static float songRange(float hz) { while (hz > 0 && hz < kSongLowHz) hz *= 2; return hz; }
    static constexpr float kSmooth = 0.002f;           // knob moves glide over ~10 ms
    void applyShape() {
        choir.shape = style == 0 ? frost::choir::kHeld : frost::choir::kMelody;
        choir.shape.onMs = swellMs; choir.shape.glideMs = glideMs; choir.shape.dryWidth = width;
    }
    void rebuildChoir() {
        if (!prepared) return;
        applyShape();
        choir.prepare(fs, voices, 0xC401u);
        choir.setVowel(vowel);
    }
    double fs = 48000;
    bool prepared = false;
    NoteTracker ear; LeadPicker pick;
    frost::choir::Section choir; frost::Shimmer shim;
    float hzBuf[kChunk], gateBuf[kChunk], dry[kChunk], cl[kChunk], cr[kChunk];
    float hzNow = 0, gateNow = 0; bool live = false;
    int sung = -1, pending = -1; uint64_t sungBorn = 0, pendingBorn = 0, pendingSince = 0, sungSince = 0;   // the note sung; a lead waiting to settle
    float foldMul = 1;                                                                         // Song's range: this note's octave fold
    float env2 = 0, envHold = 0, envA = 0.002f, envRel = 0.99999f;                           // the dry's loudness
    float levelS = 0, atHold = -1;                                                            // the sung note's level; at the hold's end
    float dryT = 0.8f, wetT = 1, choirT = 1, shimT = 0.5f, dryS = 0.8f, wetS = 1, choirS = 1, shimS = 0.5f;
    float swellMs = 700, glideMs = 50, width = 1.8f, settleMs = 80; double decay = 2.5;
    int vowel = frost::choir::kSkinHeld, voices = 6, octave = 3, style = 0; int lastHzFrom = -1; uint64_t lastHzBorn = 0;   // the note the choir's pitch last followed
};

}  // namespace choirlead
