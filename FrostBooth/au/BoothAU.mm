// FROST BOOTH (aufx FBth FrML): the recording booth in one plugin -- Frost Voice Booth, Frost Booth Sheet and Frost Sampler
// Mic. His ask, 2026-12-08: "booth sheet and voice booth and sampler mic can be merged"; the name is his pick ("Frost Booth").
//
// Each block IS the installed plugin, played inside this one (FrostSuite/kit/nest_au.hpp, the body kit/nest_rack.hpp it
// shares with Frost Voice): the same binary, its own window under the strip (Voice Booth's booth page and its helper on
// :5201, the sheet, the sampler's list), its own takes and files. Nothing is copied, so a fix to Voice Booth reaches Frost
// Booth's on the next load. The three old plugins stay installed: a block whose plugin is missing does nothing and its
// page says so.
//
// All three pass the sound through untouched; they LISTEN. A block hears the track only while its lamp is on:
//   Voice Booth   ON  at start: RECORD / STOP in its page record the track and send the take to the booth.
//   Booth Sheet   ON  at start: counts takes while its page is shown (it counts in its window, as on its own).
//   Sampler Mic   OFF at start: it listens from the moment it hears and files every good pluck in the FL sample
//                 library by itself, so it waits for its lamp (one click) rather than filing a song's vocals.
// PARAMETER IDS: 0..2 the lamps; block b's own knob k is 10000*(b+1) + k. ONLY APPEND blocks.
#include "AudioUnitSDK.h"
#define FROST_NEST_VIEW_CLASS FrostBoothNestView_1
#define FROST_NEST_FACTORY_CLASS FrostBoothNestFactory_1
#include "../../FrostSuite/kit/au_effect.hpp"
#include "../../FrostSuite/kit/nest_view.h"
#include "../../FrostSuite/kit/nest_rack.hpp"

namespace {

struct BoothSpec {
    static constexpr frost::nest::Block kBlocks[] = {
        {"Voice Booth", 'aufx', 'FVBo', true},     // FrostVoiceBooth, "Frost: Frost Voice Booth"
        {"Booth Sheet", 'aufx', 'FBSh', true},     // FrostBoothSheet, "Frost: Frost Booth Sheet"
        {"Sampler Mic", 'aufx', 'FSmM', false},    // FrostSampler, "Frost: Frost Sampler Mic"
    };
    static constexpr const char *kTitle = "FROST BOOTH";
    static constexpr const char *kViewFactory = "FrostBoothNestFactory_1";
    static CFStringRef bundleId() { return CFSTR("com.frostmilano.frostbooth"); }
};

class FrostBoothAU : public frost::nest::EffectRack<BoothSpec> {
public:
    using EffectRack::EffectRack;
};

}  // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, FrostBoothAU)
