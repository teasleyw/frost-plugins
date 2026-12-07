// FROST CHIP'S WINDOW SINCE THE MERGE (2026-12-07, his ask: "Frost Chip for all instruments"): the strip of pages over the
// page's own window (FrostSuite/kit/nest_view.h). Page 0 is Frost Chip's own window, made by its own factory
// (au/ChipView.mm, kChipViewFactoryClass), unchanged; every other page is that instrument's own window.
#include "AudioUnitSDK.h"
#include "../src/chip_params.h"
#define FROST_NEST_VIEW_CLASS FrostChipNestView_1
#define FROST_NEST_FACTORY_CLASS FrostChipNestFactory_1
#include "../../FrostSuite/kit/nest_view.h"

// Frost Chip's own window for this plugin (+1 retained, handed to the strip as a void *)
void *chipOwnView(AudioUnit au) {
    Class c = NSClassFromString(@kChipViewFactoryClass);
    if (!c) return nullptr;
    id<AUCocoaUIBase> f = [[c alloc] init];
    NSView *v = [f uiViewForAudioUnit:au withSize:NSZeroSize];
    return v ? (void *)CFBridgingRetain(v) : nullptr;
}
