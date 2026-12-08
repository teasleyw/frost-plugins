// ROUND FUZZ's window: the two-transistor fuzz circuit (src/fuzzface.hpp), named for what it does.
// The plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its bundle by au/build-*.sh);
// also drawn without a plugin by tools/design-views.sh.
// 2026-12-08, the owner's ask: "change the name and look of all the pedals that we modeled that are probably not close to the
// real thing ... it should look more like a real boss stompbox". So this window no longer copies the pedal the circuit
// came from (2026-11-23 rule "stay the color and keep the knobs where they are", now replaced): it is a Frost compact,
// the kit's bossBody (73 x 129 mm, CHECK light, hinged plate, rubber pad), in the same colour as this pedal on the
// Frost Cab board, its name from kInfo so it cannot disagree with FL's list. Anything a compact has no room for sits
// beside it. Every word 13 pt or more (FrostSuite SUITE.md "Readable windows"); the owner is colour-blind, so choices read by
// frame, lightness and words, never by hue.
// VOLUME and FUZZ on the pedal; the transistors, bias, room temperature and the guitar's own knobs beside it.
#include "../src/fuzzface.hpp"
#include <iterator>
using fuzzface::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostFuzzFaceView_3
#define FACTORY_CLASS FrostFuzzFaceViewFactory_3
#define PV_BASE FrostFuzzFaceViewBase_3
#include "pedal_view.h"
using namespace fuzzface;

static const int kOn = (int)std::size(kParams);                       // FROST_PEDAL_AU_WINDOW's footswitch
static const CGFloat W = 840, H = 650;
static const NSRect kBody = NSMakeRect(60, 36, 330, 580);              // a compact, 73 x 129 mm
static CGFloat bx(CGFloat f) { return kBody.origin.x + f * kBody.size.width; }
static CGFloat by(CGFloat f) { return kBody.origin.y + f * kBody.size.height; }
static const Ctl kKnobs[] = {
    {kVolume, bx(0.25), by(0.095), 32, kParams[kVolume].name}, {kFuzz, bx(0.75), by(0.095), 32, kParams[kFuzz].name},
    {kBias, 605, 300, 28, kParams[kBias].name}, {kTemperature, 755, 300, 28, kParams[kTemperature].name},
    {kGuitarVolume, 605, 490, 28, "Volume"}, {kGuitarTone, 755, 490, 28, "Tone"},
};
static const Picker kPickers[] = { {kTransistors, 545, 116, 270, 48, 2, true} };

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self bossBody:kBody color:0xa3221b ink:0xf2f2f2 name:@(kInfo.name) model:@(kInfo.kind) onParam:kOn g:g];
    for (int i = 0; i < 2; i++) [self capKnob:kKnobs[i] labelDY:48 ink:0xf2f2f2 g:g];
    // beside the pedal: the transistors, the bias and the room, and the guitar in front of it
    [self aside:680 y:30];
    text([@(kParams[kTransistors].name) uppercaseString], 680, 100, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self picker:kPickers[0] names:kTransistorNames g:g];
    [self knob:kKnobs[2] g:g]; [self knob:kKnobs[3] g:g];
    text(@"THE GUITAR", 680, 410, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self knob:kKnobs[4] g:g]; [self knob:kKnobs[5] g:g];
}
- (NSString *)valueText:(int)p {
    char t[32];   // the room in degrees Fahrenheit, as he reads it (FrostSuite/kit/plain_words.hpp kPlainUnits)
    if (p == kTemperature && frost::plainValue(kParams[p].name, [self get:p], t, sizeof t)) return @(t);
    return [super valueText:p];
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param { return pvPickerAt(kPickers, p, param); }
- (int)switchAt:(NSPoint)p { return [self onBossPlate:p body:kBody] ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Frostbite")
