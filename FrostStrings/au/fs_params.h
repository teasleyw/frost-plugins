// FROST STRINGS: its knobs, and what its window and its audio side tell each other (private Audio Unit properties).
// A saved project keeps each knob by its place in this list: only ever add to the end (FrostSuite SUITE.md rule 4).
// WHICH SOUND is not a knob: a project keeps it by the sound's id (src/sounds.hpp).
#pragma once
#include "../src/sounds.hpp"
#include <cstdint>

enum FsParam : uint32_t { kFsVolume = 0, kFsSection, kFsSpread, kFsVibrato, kFsAttack, kFsRelease, kFsBright, kFsOctave, kFsBow, kFsBody, kFsWidth, kFsRoom, kFsTune, kFsShimmer, kFsNumParams };
enum FsUnit { kFsPlain = 0, kFsDb, kFsCents };
// `key` is the knob's name for a tool's --set; `lands` is where it goes in the engine
struct FsParamSpec { const char *name, *key; float min, max, def; FsUnit unit; float fstr::Knobs::*lands; };
inline constexpr FsParamSpec kFsParams[kFsNumParams] = {
    {"Volume", "volume", -36, 12, 0, kFsDb, &fstr::Knobs::volumeDb},
    {"Section", "section", 0, 2, 1, kFsPlain, &fstr::Knobs::section},     // 0 one player a desk, 1 the sound's own, 2 full desks
    {"Spread", "spread", 0, 3, 1, kFsPlain, &fstr::Knobs::spread},        // how far out of tune with each other, x the sound's own
    {"Vibrato", "vibrato", 0, 3, 1, kFsPlain, &fstr::Knobs::vibrato},     // its swing, x the sound's own
    {"Attack", "attack", -3, 3, 0, kFsPlain, &fstr::Knobs::attack},       // the bow coming on, octaves of time either side of the sound's own
    {"Release", "release", -2, 4, 0, kFsPlain, &fstr::Knobs::release},    // letting go, octaves of time
    {"Bright", "bright", -2, 2, 0, kFsPlain, &fstr::Knobs::bright},       // the low-pass, octaves either side of the sound's own
    {"Octave", "octave", fstr::kOctaveOff, 0, fstr::kOctaveOff, kFsDb, &fstr::Knobs::octave},   // the desk an octave up, dB; all the way down none (the record has none)
    {"Bow", "bow", 0, 3, 1, kFsPlain, &fstr::Knobs::bow},                 // the bow's noise, x the sound's own
    {"Body", "body", 0, 2, 1, kFsPlain, &fstr::Knobs::body},              // 0 plain sawtooths, 1 the sound's own body, 2 twice over
                                                                          // (a choir row: VOWEL, 0 "oo", 1 the record's "aah", 2 "ee")
    {"Width", "width", 0, 2, 1, kFsPlain, &fstr::Knobs::width},
    {"Room", "room", 0, 2, 1, kFsPlain, &fstr::Knobs::room},
    {"Tune", "tune", -100, 100, 0, kFsCents, &fstr::Knobs::tune},
    {"Shimmer", "shimmer", 0, 1, 0, kFsPlain, &fstr::Knobs::shimmer},     // (2026-12-02) the suite's shimmer beside the room, 0 none (as the record)
};

constexpr uint32_t kFsSoundProperty = 70600;   // the sound's place in the list, a UInt32 (read and written by the window)
constexpr uint32_t kFsLookProperty = 70601;    // what the window draws, read about 30 times a second
struct FsLook {
    float key[128];      // each key's light, 0..1
    float level;         // how loud it is right now, 0..1
    float players;       // how many players are bowing right now, every key
    float desk[3];       // ... on the loudest key: its note desk, its octave-up desk and its desk an octave under (the
                         //     section picture draws these)
};

// STARTING POINTS: knob settings a click away, each a change from where the knobs start (every knob not named goes back
// to its start). They are settings of the measured sound, not other records: only "As the record" is the record.
struct FsStart { const char *name; struct { int param; float value; } set[6]; };   // param -1 ends the list
inline constexpr FsStart kFsStarts[] = {
    {"As the record", {{-1, 0}}},
    {"Stabs", {{kFsAttack, -1.5f}, {kFsRelease, -1.0f}, {kFsBow, 1.8f}, {kFsBright, 0.4f}, {-1, 0}}},
    {"Slow and wide", {{kFsAttack, 2.0f}, {kFsRelease, 2.5f}, {kFsRoom, 1.6f}, {kFsBright, -0.5f}, {-1, 0}}},
    {"One violin", {{kFsSection, 0.0f}, {kFsVibrato, 1.6f}, {kFsBow, 1.5f}, {-1, 0}}},
    {"String machine", {{kFsBody, 0.0f}, {kFsSpread, 1.8f}, {kFsVibrato, 0.4f}, {kFsBow, 0.0f}, {kFsOctave, -6.0f}, {-1, 0}}},
    {"Dry, up close", {{kFsRoom, 0.0f}, {kFsWidth, 0.5f}, {kFsBow, 1.6f}, {-1, 0}}},
};
inline constexpr int kFsNumStarts = (int)(sizeof kFsStarts / sizeof *kFsStarts);
// ... and a choir row's: the same six places, in a choir's words (Bow is its breath, Body its vowel)
inline constexpr FsStart kFsChoirStarts[] = {
    {"As the record", {{kFsShimmer, 0.5f}, {-1, 0}}},   // (his pick, 2026-12-02: As the record turns the shimmer on, at 50%)
    {"Far off", {{kFsAttack, 1.5f}, {kFsRelease, 1.5f}, {kFsRoom, 1.8f}, {kFsBright, -0.6f}, {kFsShimmer, 0.8f}, {-1, 0}}},
    {"Ooh", {{kFsBody, 0.0f}, {kFsShimmer, 0.5f}, {-1, 0}}},
    {"Eeh", {{kFsBody, 2.0f}, {kFsBright, 0.5f}, {kFsShimmer, 0.5f}, {-1, 0}}},
    {"Three voices", {{kFsSection, 0.4f}, {kFsVibrato, 1.4f}, {kFsBow, 1.6f}, {kFsShimmer, 0.5f}, {-1, 0}}},
    {"Dry, up close", {{kFsRoom, 0.0f}, {kFsWidth, 0.5f}, {kFsBow, 1.6f}, {-1, 0}}},
};
static_assert(sizeof kFsChoirStarts / sizeof *kFsChoirStarts == kFsNumStarts, "the window has six starting-point rows");
inline const FsStart *fsStarts(const fstr::Sound &s) { return s.vowel >= 0 ? kFsChoirStarts : kFsStarts; }
// what a starting point sets knob p to
inline float fsStartValue(const FsStart &st, int p) { for (auto &one : st.set) { if (one.param < 0) break; if (one.param == p) return one.value; } return kFsParams[p].def; }

// THE WINDOW'S SOUND CARDS AND STARTING-POINT ROWS, one place for the window and its host test: since the choir rows
// (2026-12-02) two cards and six rows share the left slab with FROST STRINGS under them, so both are shorter than the
// 52 and 36 they were with one sound
constexpr float kFsCardTall = 42, kFsRowTall = 27;
// a knob's name on this sound: a choir has breath where strings have a bow, and a vowel where they have a body
inline const char *fsKnobName(int p, const fstr::Sound &s) {
    if (s.vowel >= 0 && p == kFsBow) return "Breath";
    if (s.vowel >= 0 && p == kFsBody) return "Vowel";
    return kFsParams[p].name;
}

#define kFsViewFactoryClass "FrostStringsViewFactory_1"
