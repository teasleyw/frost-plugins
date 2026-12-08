// OCTAVE FUZZ's window: the octave-up fuzz circuits (src/octavia.hpp), named for what it does.
// The plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its bundle by au/build-*.sh);
// also drawn without a plugin by tools/design-views.sh.
// 2026-12-08, the owner's ask: "change the name and look of all the pedals that we modeled that are probably not close to the
// real thing ... it should look more like a real boss stompbox". So this window no longer copies the pedal the circuit
// came from (2026-11-23 rule "stay the color and keep the knobs where they are", now replaced): it is a Frost compact,
// the kit's bossBody (73 x 129 mm, CHECK light, hinged plate, rubber pad), in the same colour as this pedal on the
// Frost Cab board, its name from kInfo so it cannot disagree with FL's list. Anything a compact has no room for sits
// beside it. Every word 13 pt or more (FrostSuite SUITE.md "Readable windows"); the owner is colour-blind, so choices read by
// frame, lightness and words, never by hue.
// VOLUME and BOOST on the pedal; the voicing (Transformer / Transistor) and the guitar's own knobs beside it.
#include "../src/octavia.hpp"
#include <iterator>
using octavia::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostOctaviaView_3
#define FACTORY_CLASS FrostOctaviaViewFactory_3
#define PV_BASE FrostOctaviaViewBase_3
#include "pedal_view.h"
using namespace octavia;

static const int kOn = (int)std::size(kParams);                       // FROST_PEDAL_AU_WINDOW's footswitch
static const CGFloat W = 740, H = 650;
static const NSRect kBody = NSMakeRect(60, 36, 330, 580);              // a compact, 73 x 129 mm
static CGFloat bx(CGFloat f) { return kBody.origin.x + f * kBody.size.width; }
static CGFloat by(CGFloat f) { return kBody.origin.y + f * kBody.size.height; }
static const Ctl kKnobs[] = {
    {kVolume, bx(0.25), by(0.095), 32, kParams[kVolume].name}, {kBoost, bx(0.75), by(0.095), 32, kParams[kBoost].name},
    {kGuitarVolume, 520, 470, 28, "Volume"}, {kGuitarTone, 660, 470, 28, "Tone"},
};
static const Picker kPickers[] = { {kVoicing, 455, 160, 270, 48, 2, true} };

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self bossBody:kBody color:0xb4b8be ink:0x111111 name:@(kInfo.name) model:@(kInfo.kind) onParam:kOn g:g];
    for (int i = 0; i < 2; i++) [self capKnob:kKnobs[i] labelDY:48 ink:0x111111 g:g];
    // beside the pedal: the voicing (which splitter) and the guitar in front of it
    [self aside:590 y:40];
    text([@(kParams[kVoicing].name) uppercaseString], 590, 140, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self picker:kPickers[0] names:kVoicingNames g:g];
    text(@"THE GUITAR", 590, 390, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self knob:kKnobs[2] g:g]; [self knob:kKnobs[3] g:g];
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param { return pvPickerAt(kPickers, p, param); }
- (int)switchAt:(NSPoint)p { return [self onBossPlate:p body:kBody] ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Avalanche")
