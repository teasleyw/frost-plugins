// FROST VOICE (aufx FVce FrML): every Frost vocal effect in one plugin, the amps and pedals too.
// His ask, 2026-12-07: fewer, bigger plugins; Frost Voice holds every vocal effect, the basic ones included, and can
// use the amps and distortion pedals ("he likes an amp sound on his voice"). Every old plugin stays installed.
//
// Each block IS the installed plugin, played inside this one (FrostSuite/kit/nest_au.hpp): the same binary, its own
// sound, its own window (kit/nest_view.h shows it under the strip). Nothing is copied: change Frost EQ and Frost Voice's
// EQ changes with it. The amps and pedals are Frost Cab, whole (its board, its four heads, its cabinets and mic).
//
// SIGNAL, in kBlocks order, each block only while its lamp is on (all off = the voice untouched):
//   Tune > Deep Voice > Frost EQ > Frost Compressor > Frost Distortion > Frost Cab > Frost Room > Vocal Double >
//   Booth Chorus > Booth Echo > Booth Reverb > Vocals (the whole Travis rack)
// PARAMETER IDS: 0..kBlockCount-1 the blocks' On switches; block b's own knob k is 10000*(b+1) + k (its own id), so FL can
// automate every knob of every block; only ever APPEND blocks.
// State: this plugin's switches, plus each block's own saved state (its ClassInfo) under "frost-pieces".
#include "AudioUnitSDK.h"
#define FROST_NEST_VIEW_CLASS FrostVoiceNestView_1
#define FROST_NEST_FACTORY_CLASS FrostVoiceNestFactory_1
#include "../../FrostSuite/kit/au_effect.hpp"
#include "../../FrostSuite/kit/nest_view.h"
#include "../../FrostSuite/kit/nest_rack.hpp"   // the plugin's whole body, shared with Frost Booth since 2026-12-08

namespace {

struct VoiceSpec {
    // the blocks, in signal order; labels are each plugin's own name (FL lists it as "Frost: <name>"). A fresh Frost Voice starts with Tune, Booth Echo and Booth Reverb on
    // (2026-12-08, his "the effects ... dont really do anything": with every lamp off it changed nothing at all); a saved
    // song keeps its own lamps.
    static constexpr frost::nest::Block kBlocks[] = {
        {"Tune", 'aufx', 'FTne', true},
        {"Deep Voice", 'aufx', 'FDep'},
        {"Frost EQ", 'aufx', 'FrEQ'},
        {"Frost Compressor", 'aufx', 'FrCp'},
        {"Frost Distortion", 'aufx', 'FDst'},
        {"Frost Cab", 'aufx', 'FCab'},            // the amps and every pedal
        {"Frost Room", 'aufx', 'FRom'},
        {"Vocal Double", 'aufx', 'FVDb'},
        {"Booth Chorus", 'aufx', 'FBCh'},
        {"Booth Echo", 'aufx', 'FBEc', true},
        {"Booth Reverb", 'aufx', 'FBRv', true},
        {"Vocals", 'aufx', 'FVoc'},               // the Travis Scott rack, whole
    };
    static constexpr const char *kTitle = "FROST VOICE";
    static constexpr const char *kViewFactory = "FrostVoiceNestFactory_1";
    static CFStringRef bundleId() { return CFSTR("com.frostmilano.frostvoice"); }
};

class FrostVoiceAU : public frost::nest::EffectRack<VoiceSpec> {
public:
    using EffectRack::EffectRack;
};

}  // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, FrostVoiceAU)
