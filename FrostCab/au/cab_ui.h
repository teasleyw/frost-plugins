// What Frost Cab's plugin (FrostCabAU.cpp), its window (CabView.mm) and its check (tools/cab_check.mm) share.
#pragma once
#define kCabBundleId "com.frostmilano.frostcab"
// Objective-C class names live in one process-wide namespace: unique to this plugin and version (bump the suffix when
// the window changes; a host that loaded one must not get it back). _2 = the stage window of 2026-11-22; _3 = the pedal
// board of 2026-12-08 (compact stompboxes from above, knobs that turn on their faces, the rooms rendered).
#define kCabViewFactoryClass "FrostCabViewFactory_3"
#define CAB_VIEW_CLASS FrostCabView_3
#define CAB_FACTORY_CLASS FrostCabViewFactory_3
enum { kCabLevelProperty = 64100 };   // Float32: the output's peak, falling, for the window's lamp

// The window's click areas, by kind (the check asks the window where each one is).
enum CabHotKind {
    kHotKnob,        // id = a parameter: drag, scroll, double-click
    kHotStep,        // id = an Indexed parameter, dir = -1 / +1
    kHotToggle,      // id = a Switch parameter
    kHotPreset,      // dir = -1 / +1
    kHotTheme,       // id = the theme
    kHotSelect,      // id = the piece: kPieceHead, kPieceCab, or a board pedal's index
    kHotAdd,         // the empty spot on the floor: puts the next pedal down
    kHotSwap,        // dir: the selected pedal for the next one not on the floor
    kHotTakeOff,     // the selected pedal off the floor
    kHotFaceKnob,    // id = a parameter, dir = the board pedal it is on: a knob on that pedal's face (turns it, picks the pedal)
};
enum { kPieceHead = 1000, kPieceCab = 1001 };
// The smallest words the window draws, in points (he asked for readable words: "lots of the cab has unreadable text").
#define kCabMinTextPt 13.0
// The one exception (the owner's pick 2026-12-08, "Add small knob labels"): the print ON a board pedal, its name and kind
// on its label strip and its knobs' names, is part of the pedal's picture and scales with it, as small as a real pedal's
// silkscreen; never smaller than this. Every word of it is also said at kCabMinTextPt or more (under the toe, in the strip).
#define kCabMinPrintPt 2.8
