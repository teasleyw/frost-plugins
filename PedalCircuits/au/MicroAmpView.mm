// CLEAN BOOST's window: the one-op-amp boost circuit (src/microamp.hpp), named for what it does.
// The plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its bundle by au/build-*.sh);
// also drawn without a plugin by tools/design-views.sh.
// 2026-12-08, the owner's ask: "change the name and look of all the pedals that we modeled that are probably not close to the
// real thing ... it should look more like a real boss stompbox". So this window no longer copies the pedal the circuit
// came from (2026-11-23 rule "stay the color and keep the knobs where they are", now replaced): it is a Frost compact,
// the kit's bossBody (73 x 129 mm, CHECK light, hinged plate, rubber pad), in the same colour as this pedal on the
// Frost Cab board, its name from kInfo so it cannot disagree with FL's list. Anything a compact has no room for sits
// beside it. Every word 13 pt or more (FrostSuite SUITE.md "Readable windows"); the owner is colour-blind, so choices read by
// frame, lightness and words, never by hue.
// One big GAIN knob; while you turn it, it shows its boost in dB from the engine's own formula (microamp::part::gainDb),
// never retyped. The input trim sits beside it.
#include "../src/microamp.hpp"
#include <iterator>
using microamp::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostMicroAmpView_2
#define FACTORY_CLASS FrostMicroAmpViewFactory_2
#define PV_BASE FrostMicroAmpViewBase_2
#include "pedal_view.h"
using namespace microamp;

static const int kOn = (int)std::size(kParams);                       // FROST_PEDAL_AU_WINDOW's footswitch
static const CGFloat W = 720, H = 650;
static const NSRect kBody = NSMakeRect(60, 36, 330, 580);              // a compact, 73 x 129 mm
static CGFloat bx(CGFloat f) { return kBody.origin.x + f * kBody.size.width; }
static CGFloat by(CGFloat f) { return kBody.origin.y + f * kBody.size.height; }
static const Ctl kKnobs[] = { {kGain, bx(0.5), by(0.17), 40, kParams[kGain].name}, {kInput, 565, 300, 34, kParams[kInput].name} };

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self bossBody:kBody color:0xeadcb2 ink:0x161616 name:@(kInfo.name) model:@(kInfo.kind) onParam:kOn g:g];
    [self capKnob:kKnobs[0] labelDY:-56 ink:0x161616 g:g];   // one big GAIN knob; its boost in dB shows while you turn it
    // beside the pedal: the input trim
    [self aside:565 y:190];
    [self knob:kKnobs[1] g:g];
}
- (NSString *)valueText:(int)p {
    if (p == kGain) return [NSString stringWithFormat:@"%+.1f dB", part::gainDb([self get:p] / 100.0)];
    if (p == kInput) return [NSString stringWithFormat:@"%.1f", [self get:p]];
    return [super valueText:p];
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)switchAt:(NSPoint)p { return [self onBossPlate:p body:kBody] ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Icebreaker")
