// GUITAR 808 -- a pedal that turns a guitar (or a banjo, a bass) into an 808: every pick or strum hits an 808 on the
// lowest note you played, folded down into the 808's range, and the 808 slides when the string slides. A Frost original
// (no real pedal to copy), in the suite's pedal shape (FrostSuite/kit/pedal.hpp), so it runs as its own FL plugin and as
// a slot on Frost Cab's pedalboard.
//
// His ask, 2026-12-03: "can you work on making a pedal effect that turns a guitar into an 808 sound", with "aim for look
// at me" -- the 808 is LOOK AT ME's own (LookAtMe/src/frost808.hpp, the suite's one 808, shared with Frost Trap), never a
// copy. His answers the same day: the default sound is the Yeern 101 808 (the Sound choice lists every 808 LOOK AT ME
// has, in its own order); the 808 plays the LOWEST note of the newest pick or strum, folded into the 808's range; a Wet
// knob, the 808 alone by default.
//
// The parts, in order:
//   1. the ear (choirlead_tracker.hpp, Choir Lead's, included, never copied): every 5.3 ms it lists the notes ringing in
//      the last 85 ms as tracks, and flags each pick's ATTACK within a frame or two of it.
//   2. the trigger: an attack over the Gate hits the 808 AT ONCE, on the last note played (a guess). The ear names the
//      real note 20-60 ms later; by then the 808 is still falling through its own drop (Yeern 101 starts 28 semitones
//      high and is still ~2 above the note at 50 ms), so the pitch is moved onto the real note under the drop, not by a
//      second hit. A string re-picked on the same note keeps the guess, which was right.
//   3. the pitch: the lowest strong note of the newest strum, folded by whole octaves into C1..B1 (E2, the guitar's low E,
//      is E1, Yeern 101's own note). A new note in a line takes the octave nearest the last one, so a line does not leap.
//      While the string rings the 808 follows its pitch (a slide, a bend); a hammer-on or a slide onto a new note glides
//      the 808 there (Slide: Follow) or hits it again (Slide: Off).
//   4. the end: the 808 lets go when its string dies or is muted, or when nothing pitched answers a hit (a muted chuck)
//      within kGiveUpS.
// Zero latency. No allocation after prepare(). reset() renders exactly as fresh.
#pragma once
#include "../../FrostSuite/kit/pedal.hpp"
#include <cstdio>
#include <string>
#include "../../LookAtMe/src/frost808.hpp"   // f808::Engine, the suite's one 808 (SUITE.md rule 1)
#include "choirlead_tracker.hpp"              // Choir Lead's ear (NoteTracker + its track keeper)
#include "../../FrostSuite/kit/biquad.hpp"   // frost::Biquad, the suite's one biquad
#include <algorithm>
#include <cmath>
#include <iterator>

namespace guitar808 {

// ------------------------------------------------------------------------------------------------ parameters
// The 808s are LOOK AT ME's own, in its own order (kPresets is append-only there too, so a saved Sound keeps its 808).
struct SoundNames { const char *n[f808::kNumPresets]; SoundNames() { for (int i = 0; i < f808::kNumPresets; i++) n[i] = f808::kPresets[i].name; } };
inline const SoundNames kSoundNames;
inline constexpr int kDefaultSound = 30;   // the Yeern 101 808 (the test checks the name at this place)
// Each 808's level trim in dB, added to its own Volume (applied after its drive, so only the loudness moves), so changing
// Sound does not jump in level (his ask 2026-12-04, "Yes, match them"): at LOOK AT ME's own levels the 31 were 8 to 12 LU
// apart on his takes. Fitted by guitar808test `sounds ... Fit=1` (a -DG808_NO_TRIM build) on WHOLE takes, his six dry
// takes (library folder "1 Before - dry") and his full 17-min Take 4, by two measures, how loud each HITS (its loudest
// 400 ms) and its loudness over the take: each sound's worst gap to Yeern 101 - 1.5 dB made as small as it goes (Yeern
// 101 itself -1.5: room for the quiet clicky sounds; the Level knob gives it back), capped so no peak on those takes
// goes over -1.5 dBFS (the soft ceiling starts at -4 and takes 0.4 dB off a -1.5 dBFS peak). PLUCKED, CHIP KNOCK and
// REESE stop at that cap, about 2 dB short: his loudest picks would take their clicks into the ceiling. Checked by
// `sounds` on his whole Takes 2 and 3, which the fit never saw. Indexed like f808::kPresets.
inline constexpr float kSoundTrimDb[] = {-0.3f, 1.5f, -1.0f, 1.1f, 4.0f, -0.8f, 1.1f, 1.0f, 2.3f, -1.8f, 2.1f, 4.3f, -0.3f, -0.5f, 1.0f, 0.7f,
                                         1.0f, 1.6f, 2.9f, 1.4f, -2.0f, 2.7f, 3.6f, -0.8f, -2.4f, 0.8f, 1.8f, -0.9f, 2.1f, 2.1f, -1.5f};
static_assert(std::size(kSoundTrimDb) == f808::kNumPresets, "a trim for every LOOK AT ME 808: a new one there needs its own here");
#ifdef G808_NO_TRIM
inline constexpr float kTrimOn = 0;   // the control build of guitar808test `sounds` only: the 808s at LOOK AT ME's own levels
#else
inline constexpr float kTrimOn = 1;
#endif
inline constexpr const char *kOctaveNames[] = {"808 range", "1 octave down", "2 octaves down"};   // only ever APPEND
inline constexpr const char *kSlideNames[] = {"Follow", "Off"};                                  // only ever APPEND
enum { kWet = 0, kLevel, kSound, kOctave, kSlide, kGate, kLength, kSlideTime };                   // only ever APPEND
inline constexpr frost::Param kParams[] = {
    {"Wet", 0, 100, 100, frost::Unit::Percent},          // 100: the 808 alone; 50: guitar and 808 both full; 0: the guitar alone
    {"Level", -24, 12, 0, frost::Unit::Decibels},        // the 808 into the mix
    {"Sound", 0, f808::kNumPresets - 1, kDefaultSound, frost::Unit::Indexed, kSoundNames.n},
    {"Octave", 0, 2, 0, frost::Unit::Indexed, kOctaveNames},
    {"Slide", 0, 1, 0, frost::Unit::Indexed, kSlideNames},
    // a pick quieter than this does not hit the 808 (its click: rms dBFS above 1.5 kHz, 15 ms). -68, not -76 (2026-12-03,
    // measured on his four full takes against Frost Sampler's pluck cutter): the same plucks caught or more on every take
    // (Take 4 246 -> 249 of 302), extra hits 15 -> 8 on Take 1 (8 plucks), 115 -> 100 on Take 3 (70), 497 -> 444 on Take 4;
    // his one-shot lines and notes identical from -76 to -68 (-64 began losing Take 1's softest pick)
    {"Gate", -90, -30, -68, frost::Unit::Decibels},
    // the chosen 808's own tail and glide, in doublings: 0 (the knob's middle) is the sound as LOOK AT ME plays it (Yeern
    // 101: 6.5 s to -60 dB while the string rings, 90 ms glide onto a hammer-on), -2 a quarter of it, +2 four times; the
    // window shows the seconds and milliseconds they come to
    {"Length", -2, 2, 0, frost::Unit::Generic},
    {"Slide time", -2, 2, 0, frost::Unit::Generic},
};
inline constexpr frost::PedalInfo kInfo = {"Guitar 808", "Gt88", "Guitar808", kParams, std::size(kParams), frost::Io::MonoIn};
// what the Length and Slide time knobs come to on a sound (in the 808's own ranges, frost808.hpp kParams): the windows
// show these, this pedal's and Frost Cab's strip, so a knob reads "6.5 s", not "0.0"
inline float soundBase(int sound, int f808Param) { float b[f808::kNumParams]; f808::presetValues(std::clamp(sound, 0, f808::kNumPresets - 1), b); return b[f808Param]; }
inline float lengthSeconds(int sound, float v) { return std::clamp(soundBase(sound, f808::kLength) * std::exp2(std::clamp(v, -2.f, 2.f)), 0.05f, 100.f); }
inline float slideMs(int sound, float v) { return std::clamp(soundBase(sound, f808::kSlideTime) * std::exp2(std::clamp(v, -2.f, 2.f)), 5.f, 1000.f); }
// the words both windows print (this pedal's and Frost Cab's strip), so they cannot disagree
inline std::string lengthText(float s) { char b[24]; std::snprintf(b, sizeof b, s < 10 ? "%.1f s" : "%.0f s", s); return b; }
inline std::string slideText(float ms) { char b[24]; std::snprintf(b, sizeof b, "%.0f ms", ms); return b; }
inline std::string wetText(float v) {
    if (v <= 0.5f) return "GUITAR ONLY"; if (v >= 99.5f) return "808 ONLY"; if (std::fabs(v - 50) < 0.5f) return "EVEN MIX";
    char b[16]; std::snprintf(b, sizeof b, "%.0f%%", v); return b; }

// ------------------------------------------------------------------------------------------------ the pick's click
// The tracker's attack flag reads the whole band, where a string picked again while it rings barely changes (8 re-picks
// of a ringing E2 gave it one attack). A pick's CLICK is bright: above 1.5 kHz a fresh pick jumps over a ringing string,
// whose top harmonics have mostly died. So: the guitar high-passed (4th order, 1.5 kHz), its energy summed in 2.5 ms
// blocks; a pick is the newest 15 ms kRatio times the 30 ms before it (taken as 15 ms' worth), then nothing for kRefractS.
// 15 ms because a string's top harmonics swell and fade once a cycle of its note (12 ms for the low E): read over 1 ms,
// a single E2 "picked" 19 times. kRatio 3.5 (+5.4 dB), chosen on HIS notes (guitar808test lines and notes): bass lines
// built from his low one-shots hit once on 72% of picks at 3.5, 70% at 4, 75% at 3; his 103 single notes are hit a
// second time by string noise in 3 files at 3.5, 2 at 4, 5 at 3 (2026-12-03). Owned here; nothing else in the suite hears
// picks in real time.
class PickEar {
public:
    void prepare(double fs) {
        hp1.highpass(kHz, 0.5411961, fs); hp2.highpass(kHz, 1.3065630, fs);
        block = std::max(1, (int)std::lround(0.0025 * fs)); refract = (int)std::ceil(kRefractS / 0.0025); reset();
    }
    void reset() { hp1.reset(); hp2.reset(); for (double &v : ring) v = 0; for (double &v : full) v = 0; acc = accFull = 0; n = 0; wait = 0; filled = 0; addedNow = 0; brightNow = 0; }
    // the whole band's energy the newest 15 ms ADDED over the 30 ms before (mean square): how hard the newest pick was,
    // not how loud the string still ringing is (the Gate reads this: a finger touching a dying string adds nothing)
    double added() const { return addedNow; }
    // the bright band's level now (mean square above 1.5 kHz over the newest 15 ms): how loud the pick's click is
    double bright() const { return brightNow; }
    bool push(float x) {
        const double y = hp2.run(hp1.run((double)x)); acc += y * y; accFull += (double)x * x;
        if (++n < block) return false;
        for (int i = kBlocks - 1; i > 0; i--) { ring[i] = ring[i - 1]; full[i] = full[i - 1]; }
        ring[0] = acc / block; full[0] = accFull / block; acc = accFull = 0; n = 0; if (filled < kBlocks) filled++;
        double fNow = 0, fBefore = 0;
        for (int i = 0; i < kNow; i++) fNow += full[i];
        for (int i = kNow; i < kBlocks; i++) fBefore += full[i];
        addedNow = std::max(0.0, (fNow - fBefore * kNow / (kBlocks - kNow)) / kNow);
        double now = 0, before = 0;
        for (int i = 0; i < kNow; i++) now += ring[i];
        brightNow = now / kNow;
        if (wait > 0) { wait--; return false; }
        for (int i = kNow; i < kBlocks; i++) before += ring[i];
        before *= (double)kNow / (kBlocks - kNow);
        if (now > kFloor * kNow && now > kRatio * before) { wait = refract; firedNow = now; firedBefore = before; return true; }
        return false;
    }
    double firedNow = 0, firedBefore = 0;   // the last pick's click and what it rose over (the tests read them)
private:
    static constexpr int kNow = 6, kBlocks = 18;             // 15 ms now, the 30 ms before
    static constexpr double kHz = 1500, kRefractS = 0.045, kRatio = 3.5, kFloor = 1e-10;   // the Gate decides what is loud enough
    frost::Biquad hp1, hp2; double ring[kBlocks] = {}, full[kBlocks] = {}, acc = 0, accFull = 0, addedNow = 0, brightNow = 0; int n = 0, block = 120, wait = 0, refract = 18, filled = 0;
};

// ------------------------------------------------------------------------------------------------ the engine
class Engine {
public:
    void prepare(double sampleRate, int /*maxBlock*/) {
        fs = sampleRate;
        pkRel = (float)std::exp(-1.0 / (kPeakFallS * fs));
        clickWaitN = (int)(0.015 * fs); idleN = (int)(kIdleS * fs); peakWinN = (int)(kPeakWinS * fs);
        gainK = 1.f - (float)std::exp(-1.0 / (0.002 * fs));
        outRel = (float)std::exp(-1.0 / (0.05 * fs));   // the 808's output read with a 50 ms fall (its lowest note's cycle is 37 ms)
        playRel = (float)std::pow(10.0, -kPlayFallDbS / 20.0 / fs);
        ear.prepare(fs); click.prepare(fs);
        bass.prepare(fs);
        reset();
    }
    void reset() {
        ear.reset(); pick.reset(); click.reset(); bass.clear(); loadSound();
        pk = 0; clickWait = 0; clickFired = 0; clickPeak = 0; idle = 0; noteGain = gainS = 0; outF = outPeak = 0; peakLeft = 0; playPk = 0; hitKind = 0; sounding = false; unsure = false; keyDown = -1; hitFrame = 0; strumFrom = 0; lastAttack = 0;
        rootT = -1; rootBorn = 0; lastHeard = 0; steadySince = 0; steadyMidi = -100; rootMidi = -1; rootPeak = 0; lastNote = -1; pickAnchor = -1; foldShift = 0; bendNow = bendT = 0; bendK = 1; hits = 0;
        dryS = dryT; wetS = wetT; levelS = levelT;
    }
    void set(int id, float v) {
        switch (id) {
        case kWet: {   // equal power: at 50 the guitar and the 808 each 3 dB down (both full summed past 0 dBFS on his hard picks, review 2026-12-03)
            const float w = std::clamp(v, 0.f, 100.f) / 100; dryT = w >= 1 ? 0.f : (float)std::cos(w * M_PI / 2); wetT = (float)std::sin(w * M_PI / 2); break; }
        case kLevel: levelT = (float)std::pow(10.0, std::clamp(v, -24.f, 12.f) / 20.0); break;
        case kSound: { const int s = std::clamp((int)std::lround(v), 0, f808::kNumPresets - 1); if (s != sound) { sound = s; loadSound(); } break; }
        case kOctave: octave = std::clamp((int)std::lround(v), 0, 2); break;
        case kSlide: follow = std::lround(v) == 0; break;
        case kGate: gateDb = std::clamp(v, -90.f, -30.f); break;
        case kLength: lengthX = std::exp2(std::clamp(v, -2.f, 2.f)); scaleSound(); break;
        case kSlideTime: slideX = std::exp2(std::clamp(v, -2.f, 2.f)); scaleSound(); break;
        }
    }
    void process(float *L, float *R, int n) {
        const bool mono = L == R;
        for (int i = 0; i < n; i++) {
            const float x = L[i];
            pk = std::max(std::fabs(x), pk * pkRel);
            playPk = std::max(pk, playPk * playRel);
            if (peakLeft > 0) { peakLeft--; noteGain = std::max(noteGain, kMatch * pk); }
            gainS += (noteGain - gainS) * gainK;
            // a click opens a 15 ms wait for the pick's energy to arrive (the click comes first: at its first 2.5 ms the
            // pick has added almost nothing yet), and the 808 hits the moment it passes the Gate
            if (click.push(x)) { clickFired++; clickWait = clickWaitN; clickPeak = 0; }
            if (clickWait > 0) { clickWait--; clickPeak = std::max(clickPeak, click.bright()); if (clickIsLoud()) { clickWait = 0; startPick(true); } }
            if (ear.push(x)) { pick.update(ear); frame(); }
            bendNow += (bendT - bendNow) * bendK;
            bass.setBend(bendNow);
            dryS += (dryT - dryS) * kSmooth; wetS += (wetT - wetS) * kSmooth; levelS += (levelT - levelS) * kSmooth;
            // the 808 at rest (every voice off, its oversampling filter and DC blocker drained for kIdleS) is not run:
            // a silent Yeern 101 still costs a quarter of a percent of a core
            float y = 0;
            float b = 0;
            if (idle < idleN) { b = bass.next(); idle = bass.silent() ? idle + 1 : 0; }
            else if (!bass.silent()) { idle = 0; b = bass.next(); }
            outF = std::max(std::fabs(b), outF * outRel); outPeak = std::max(outPeak, outF);   // how loud the 808 itself rings
            y = b * levelS * gainS;
            float out = dryS * x + wetS * y;
            // with any 808 in the mix, a soft ceiling: nothing over -1 dBFS (kCeil), untouched under -4 dBFS (kKnee). At Wet 0 the
            // guitar passes exactly as it came in
            if (wetS > 1e-6f && std::fabs(out) > kKnee) out = std::copysign(kKnee + (kCeil - kKnee) * std::tanh((std::fabs(out) - kKnee) / (kCeil - kKnee)), out);
            L[i] = out; if (!mono) R[i] = out;
        }
    }
    int latency() const { return 0; }
    double tail() const { return 2.5; }

    // what the window's lamp and the tests read
    bool playing() const { return sounding; }
    int hitCount() const { return hits; }
    int clickCount() const { return clickFired; }
    int lastHitKind() const { return hitKind; }   // the newest hit: 1 a click on a ringing 808, 2 a click from rest, 3 / 4 the ear's attack (ringing / rest), 5 a new note with Slide Off
    float lastPickDb() const { return pickDb; }   // the newest hit's pick, as the Gate read it (rms dBFS)
    double noteNow() const { return keyDown < 0 ? -1 : keyDown + bendNow; }   // the 808's pitch now (MIDI, the drop not counted)
    const choirlead::NoteTracker &tracker() const { return ear; }
    const PickEar &clicks() const { return click; }

private:
    using Track = choirlead::LeadPicker::Track;
    // the 808's level per unit of the pick's peak: at Level 0 dB the 808 is as loud as the guitar that played it. 0.78 put
    // the middle of his seven guitar takes and two banjo takes at 0 LU (808 alone vs the dry take, BS.1770 loudness;
    // tools/guitar808_levels.py); they spread -5 to +7 LU. Before (a fixed level): +6 to +38 LU, his quiet takes the most.
    static constexpr float kMatch = 0.78f;
    static constexpr float kCeil = 0.891251f, kKnee = 0.630957f;   // -1 dBFS, -4 dBFS
    static constexpr double kPeakWinS = 0.03;   // a pick's peak is read over its first 30 ms (his guitar's attack peaks 20-40 ms in)
    // a pick must also be within 24 dB of the playing (the guitar's peak, falling 1.5 dB a second): between his notes the
    // hands and the dying strings click 45-60 dB under a real pick, and at -30 dB falling 6 dB a second (2.5 s of quiet
    // let the floor fall 15 dB) they hit. Measured on his full takes against Frost Sampler's pluck cutter
    // (tools/guitar808test takes), 2026-12-03 review: Take 3 (70 plucks) 161 hits -> 115, Take 4 (302 plucks) 635 -> 497,
    // Take 4's caught plucks 258 -> 246; his one-shot lines unchanged (72 %, hard and medium at 300 ms 93 %). A test that
    // the whole band rises after a click (energy or peak, 0-6 dB, 15-60 ms) cut 10-20 more extra hits on Take 3 but lost
    // 6-28 % of the lines' real picks: his re-picks of a ringing string start quieter than the ring. Not shipped.
    static constexpr float kRelGain = 0.0630957f;   // -24 dB
    static constexpr double kPlayFallDbS = 1.5;
    static constexpr double kIdleS = 0.2;       // the 808 silent this long: stop running it (its filter is 0.5 ms long, its DC blocker falls 16 ms per e-fold)
    static constexpr double kMinGapS = 0.05;    // two hits at least this far apart: a strum's strings are one hit
    static constexpr double kRetargetS = 0.25;  // a note born this soon after the hit is the pick's own (a lower string found late; the real note after a phantom: a hard C#3 read A2 for 144 ms), moved to with no new hit
    static constexpr double kGiveUpS = 0.15;    // a hit nothing pitched answers within this (a muted chuck) is let go
    static constexpr double kPeakFallS = 0.03;  // the pick's peak, held over 30 ms
    static constexpr float kFollowFrac = 0.25f; // the 808 follows a string's pitch only within 12 dB of its pick (a dying string bends sharp)
    static constexpr float kStrongFrac = 0.3f;  // a note of the strum counts if it is within ~10 dB of the strum's loudest
    static constexpr int kRangeLo = 24;         // 808 range: C1 (32.7 Hz) .. B1 (61.7 Hz)
    static constexpr float kSmooth = 0.002f;    // knob moves glide over ~10 ms
    static constexpr uint64_t kAttackGap = 2;   // frames with no attack between two picks
    static constexpr double kAttackAfterS = 0.15; // the ear's attack hits a sounding 808 only this long after its hit: a low
                                                // note picked right after a brighter one has a click the ringing note hides
                                                // (his hard E2 after a hard E3: x2.1), but the whole band jumps 6 dB. Sooner,
                                                // the ear's attack still fires inside its own pick (a C#4, 107 ms in)
    static constexpr int kLegatoHits = 10;      // a new note with no pick of its own: held still 53 ms before the 808 goes to it
    static constexpr double kEarlyS = 0.035;    // ... and not in the hit's first 35 ms (his E2 read a steady B1 for 3 frames, 22-32 ms in; the drop covers the wait)
    static constexpr int kPickSteady = 3;       // frames (16 ms) a pick's note must hold still before the 808 moves onto it
    static constexpr float kLegatoFrac = 0.25f; // ... and at least this share of the pick's loudest note (a decaying string's junk is not a hammer-on)
    static constexpr float kSteady = 0.15f;     // semitones: a note "holding still" (a slide is not a new note until it stops)
    static constexpr float kSameNote = 0.7f;    // semitones: the same note (the ear's own matching width)
    static constexpr double kGraceS = 0.06;     // the 808's note unheard this long: let go
    static constexpr int kStableHits = 4;       // a note heard this many frames running (21 ms) before the 808 moves to it: the ear's
                                                // first 2-3 guesses on a fresh pick are often wrong notes (a pick of E2 read as A#1)

    void loadSound() { f808::presetValues(sound, bass.p); bass.p[f808::kVolume] += kTrimOn * kSoundTrimDb[sound]; baseLength = bass.p[f808::kLength]; baseSlide = bass.p[f808::kSlideTime]; scaleSound(); }
    void scaleSound() {   // the 808's own ranges (frost808.hpp kParams): 0.05-100 s, 5-1000 ms
        bass.p[f808::kLength] = std::clamp(baseLength * lengthX, 0.05f, 100.f);
        bass.p[f808::kSlideTime] = std::clamp(baseSlide * slideX, 5.f, 1000.f);
    }
    double secs(uint64_t frames) const { return (double)frames * ear.frameSeconds(); }
    // the 808 is always hit at full velocity, the sound LOOK AT ME plays (its drive and click unchanged); how hard he picked
    // sets its LEVEL instead (pickGain), so the 808 is as loud as the guitar that played it
    static constexpr float kVelocity = 1.f;
    // the folded note: Octave picks 808 range (the octave nearest the last note, inside A#0..C#2; else into C1..B1) or exact octaves
    double fold(double m) const { return fold(m, lastNote); }
    double fold(double m, double anchor) const {
        if (octave == 1) return m - 12;
        if (octave == 2) return m - 24;
        double best = m; while (best >= kRangeLo + 12) best -= 12; while (best < kRangeLo) best += 12;
        if (anchor >= 0) for (double c = best - 12; c <= best + 12; c += 12)
            if (c >= kRangeLo - 2 && c < kRangeLo + 14 && std::fabs(c - anchor) < std::fabs(best - anchor)) best = c;
        return best;
    }
    // the newest strum's lowest strong note (a live track born at or after `from`), or -1
    int rootOf(uint64_t from) const {
        float loud = 0;
        for (int t = 0; t < choirlead::LeadPicker::kTracks; t++) { const Track &r = pick.track(t); if (r.live && r.born >= from) loud = std::max(loud, r.level); }
        int best = -1;
        for (int t = 0; t < choirlead::LeadPicker::kTracks; t++) {
            const Track &r = pick.track(t);
            if (r.live && r.born >= from && r.hits >= kStableHits && r.level >= kStrongFrac * loud && (best < 0 || r.midi < pick.track(best).midi)) best = t;
        }
        return best;
    }
    void hit(double target, float vel) {
        // the pick's own peak, read over its first kPeakWinS as it rises; never under the 808 still ringing (a light touch
        // on a ringing string re-hit it 11 dB quieter, then 15: the reviewer's Take 3, 66.6 s)
        // (the 808's OWN output against its loudest since the last hit: Yeern 101 is driven, so its envelope alone read a
        // ring 4 dB too quiet)
        const float ringing = bass.silent() || outPeak <= 0 ? 0.f : gainS * std::min(1.f, outF / outPeak);
        noteGain = std::max(kMatch * pk, ringing); peakLeft = peakWinN; outPeak = 0;
        const int key = (int)std::lround(target);
        if (keyDown >= 0) bass.noteOff(keyDown);
        bass.noteOn(key, vel);
        keyDown = key; bendT = bendNow = target - key; bendK = 1;
        sounding = true; hits++;
    }
    void moveTo(double target, double ms) {   // the 808's pitch to `target` over about `ms` (no new hit)
        if (keyDown < 0) return;
        bendT = target - keyDown;
        bendK = ms <= 0 ? 1.f : 1.f - (float)std::exp(-1.0 / (ms * 0.001 * fs));
    }
    void letGo() { if (keyDown >= 0) bass.noteOff(keyDown); sounding = false; unsure = false; rootT = -1; }

    // how loud a pick is, against the Gate. A pick heard by its click: the click's own level (the bright band's loudest 15 ms
    // since the click). Not the energy the pick added to the whole band: his guitar's first 10 ms are QUIETER than the
    // string ringing before it (a hard E2: -16 dB, then -8 by 30 ms), so a hard re-pick added nothing and was gated out.
    // A pick heard only by the tracker's attack (from silence, no click): the energy it added.
    static double db(double ms) { return 10.0 * std::log10(std::max(ms, 1e-20)); }
    bool clickIsLoud() const { return db(clickPeak) >= gateDb && pk >= playPk * kRelGain; }
    bool attackIsLoud() const { return db(click.added()) >= gateDb && pk >= playPk * kRelGain; }
    // a pick, heard by its click or by the tracker's attack: hit now, on the last note (the ear names the real one under the drop)
    void startPick(bool byClick) {
        const uint64_t now = ear.frameCount();
        if (!(byClick ? clickIsLoud() : attackIsLoud())) return;
        // a pick inside kMinGapS of the last hit is the same hit, but its loudness still counts: reopen the 30 ms peak window.
        // A scrape just before a real pick fired the hit at the scrape's level and the real pick (45-48 ms later) was thrown
        // away, so his hardest picks played a near-silent 808 (review 2026-12-03, Take 4: 16 of 201 picks over -30 dBFS had
        // the 808 15-38 dB under the guitar, e.g. 353.51 s: guitar -8.3 dBFS, 808 -42.6)
        if (sounding && secs(now - hitFrame) < kMinGapS) { peakLeft = peakWinN; return; }
        const bool wasSounding = sounding;
        pickDb = (float)db(byClick ? clickPeak : click.added());
        strumFrom = now > 2 ? now - 2 : 0; pickAnchor = lastNote;
        hit(lastNote >= 0 ? lastNote : kRangeLo + 4, kVelocity);   // nothing played yet: E1
        hitFrame = now; unsure = true; hitKind = (byClick ? 1 : 3) + (wasSounding ? 0 : 1);
        // the same string picked again (no new track: the ear only restarts a track on a pick 1.8x its level) keeps its note
        if (carrierOf(rootMidi) >= 0) { unsure = false; lastHeard = now; }
    }
    // one analysed frame (5.3 ms)
    void frame() {
        const uint64_t now = ear.frameCount();
        // 1. a new pick: hit now, on the last note (the ear names the real one under the drop)
        // the ear flags EVERY frame of an attack (a pick from silence reads as one for ~85 ms): a new pick is an attack
        // after at least kAttackGap frames with none
        const uint64_t atk = ear.lastAttackFrame();
        const bool newPick = atk != lastAttack && (lastAttack == 0 || atk > lastAttack + kAttackGap);
        if (atk != lastAttack) lastAttack = atk;
        // a pick the click missed: from silence (a soft thumb), or kAttackAfterS after the last hit (a low note under a brighter one)
        if (newPick && (!sounding || secs(now - hitFrame) >= kAttackAfterS)) startPick(false);
        if (!sounding) return;
        // 2. which of the ear's tracks carries the 808's note now (the ear drops a note for a few frames, or moves it to a
        //    new track, while it still rings: the 808 follows the NOTE, not one track)
        int carrier = carrierOf(rootMidi);
        if (carrier >= 0) { rootT = carrier; rootBorn = pick.track(carrier).born; lastHeard = now; }
        else if (rootT >= 0 && pick.track(rootT).live && pick.track(rootT).born == rootBorn) lastHeard = now;   // its string still rings, sliding away (Slide Off)
        // 3. the newest strum's note
        const int r = rootOf(strumFrom);
        if (r >= 0 && std::fabs(pick.track(r).midi - steadyMidi) > kSteady) { steadyMidi = pick.track(r).midi; steadySince = now; }   // how long it has held still
        if (r >= 0) {
            const Track &t = pick.track(r);
            const bool other = rootMidi < 0 || std::fabs(t.midi - rootMidi) >= kSameNote;
            // born within kRetargetS of the hit: this pick's note (or a lower string of its strum, found late), moved to
            // under the drop. Born later with no pick: a hammer-on, a pull-off or a slide onto a new note, once it has held
            // kLegatoHits frames and the old note is gone (the ear misread a held A2 as E2 for 8 frames: no glide for that).
            const bool ofThisPick = secs(now - hitFrame) <= kRetargetS && (double)((int64_t)t.born - (int64_t)hitFrame) * ear.frameSeconds() <= kRetargetS;
            // (and only once it has held still kPickSteady frames: on a fresh pick the ear's first readings climb onto the
            // note -- his E2 read 36.2, 37.5, then 40.2 -- and a reading caught on the way up was folded wrong)
            const bool steady = now - steadySince >= (uint64_t)kPickSteady && secs(now - hitFrame) >= kEarlyS;
            if (other && (unsure || ofThisPick)) { if (steady) { adopt(r, true); moveTo(lastNote, unsure ? 3 : 6); } }
            else if (other && carrier < 0 && now - steadySince >= (uint64_t)kLegatoHits && t.level >= kLegatoFrac * rootPeak) {
                adopt(r);
                if (follow) moveTo(lastNote, std::max(5.f, bass.p[f808::kSlideTime] / 3));
                else { hit(lastNote, kVelocity); hitFrame = now; hitKind = 5; }
            }
            else if (!other && unsure && steady) adopt(r, true);   // the guess (the last note) was right
        }
        // 4. a slide or a bend on the ringing string (on the note as it is NOW: step 3 may have moved it)
        carrier = carrierOf(rootMidi);
        if (carrier >= 0 && follow) {
            const Track &t = pick.track(carrier);
            if (t.level >= kFollowFrac * t.peak && std::fabs(t.midi - rootMidi) > 0.05f) {
                rootMidi = t.midi; lastNote = t.midi + foldShift; moveTo(lastNote, 8); }
        }
        // 5. the end: nothing pitched answered the hit, or the note has not been heard for kGraceS (muted, or died)
        if (unsure ? secs(now - hitFrame) > kGiveUpS : secs(now - lastHeard) > kGraceS && secs(now - hitFrame) > kGiveUpS) letGo();
    }
    // the live track nearest `midi` (within kSameNote), the loudest if two
    int carrierOf(float midi) const {
        if (midi < 0) return -1;
        int best = -1;
        for (int t = 0; t < choirlead::LeadPicker::kTracks; t++) { const Track &r = pick.track(t); if (r.live && std::fabs(r.midi - midi) < kSameNote && (best < 0 || r.level > pick.track(best).level)) best = t; }
        return best;
    }
    void adopt(int r, bool ofPick = false) {
        const Track &t = pick.track(r);
        // a pick's note is folded against the note BEFORE the pick: the ear's first guess inside the pick may have been a
        // phantom under the note (his C#4 read G2 first), and folding near the phantom put the 808 an octave up
        if (rootMidi < 0 || std::fabs(t.midi - rootMidi) >= kSameNote) foldShift = (float)(fold(t.midi, ofPick ? pickAnchor : lastNote) - t.midi);
        if (ofPick || rootPeak <= 0) rootPeak = t.peak; else rootPeak = std::max(rootPeak, t.peak);
        rootT = r; rootBorn = t.born; rootMidi = t.midi; lastNote = t.midi + foldShift; lastHeard = ear.frameCount(); unsure = false;
    }

    double fs = 48000;
    choirlead::NoteTracker ear; choirlead::LeadPicker pick; PickEar click;
    f808::Engine bass; float baseLength = 2.5f, baseSlide = 90, lengthX = 1, slideX = 1;
    float pk = 0, pkRel = 0.999f;
    bool sounding = false, unsure = false, follow = true;
    int keyDown = -1, rootT = -1, sound = kDefaultSound, octave = 0, hits = 0, hitKind = 0;
    uint64_t hitFrame = 0, strumFrom = 0, lastAttack = 0, lastHeard = 0, steadySince = 0, rootBorn = 0; float steadyMidi = -100;
    float rootMidi = -1, rootPeak = 0, foldShift = 0; double lastNote = -1, pickAnchor = -1;
    float bendNow = 0, bendT = 0, bendK = 1;
    int idle = 0, idleN = 9600, peakLeft = 0, peakWinN = 1440; float outF = 0, outPeak = 0, outRel = 0.9996f; float noteGain = 0, gainS = 0, gainK = 0.01f, playPk = 0, playRel = 0.9999f; double clickPeak = 0; float gateDb = -68, pickDb = -200; int clickFired = 0, clickWait = 0, clickWaitN = 720;
    float dryT = 0, wetT = 1, levelT = 1, dryS = 0, wetS = 1, levelS = 1;
};

}  // namespace guitar808
