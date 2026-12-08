// GREEN DRIVE's window: the TS808 / TS9 / TS10 overdrive circuits (src/tubescreamer.hpp), named for what it does.
// The plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its bundle by au/build-*.sh);
// also drawn without a plugin by tools/design-views.sh.
// 2026-12-08, the owner's ask: "change the name and look of all the pedals that we modeled that are probably not close to the
// real thing ... it should look more like a real boss stompbox". So this window no longer copies the pedal the circuit
// came from (2026-11-23 rule "stay the color and keep the knobs where they are", now replaced): it is a Frost compact,
// the kit's bossBody (73 x 129 mm, CHECK light, hinged plate, rubber pad), in the same colour as this pedal on the
// Frost Cab board, its name from kInfo so it cannot disagree with FL's list. Anything a compact has no room for sits
// beside it. Every word 13 pt or more (FrostSuite SUITE.md "Readable windows"); the owner is colour-blind, so choices read by
// frame, lightness and words, never by hue.
// DRIVE and LEVEL up top, TONE under the light; the voicing (Classic / Bright / Thick) and the input trim beside it.
#include "../src/tubescreamer.hpp"
#include <iterator>
using tubescreamer::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostTubeScreamerView_3
#define FACTORY_CLASS FrostTubeScreamerViewFactory_3
#define PV_BASE FrostTubeScreamerViewBase_3
#include "pedal_view.h"
using namespace tubescreamer;

static const int kOn = (int)std::size(kParams);                       // FROST_PEDAL_AU_WINDOW's footswitch
static const CGFloat W = 720, H = 650;
static const NSRect kBody = NSMakeRect(60, 36, 330, 580);              // a compact, 73 x 129 mm
static CGFloat bx(CGFloat f) { return kBody.origin.x + f * kBody.size.width; }
static CGFloat by(CGFloat f) { return kBody.origin.y + f * kBody.size.height; }
static const Ctl kKnobs[] = { {kDrive, bx(0.21), by(0.075), 30, kParams[kDrive].name}, {kLevel, bx(0.79), by(0.075), 30, kParams[kLevel].name},
    {kTone, bx(0.5), by(0.175), 30, kParams[kTone].name}, {kInput, 565, 500, 34, kParams[kInput].name}, };
static const Picker kPickers[] = { {kModel, 490, 170, 150, 50, 3, true} };

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self bossBody:kBody color:0x3d8a47 ink:0x111111 name:@(kInfo.name) model:@"Overdrive" onParam:kOn g:g];
    [self capKnob:kKnobs[0] labelDY:44 ink:0x111111 g:g];
    [self capKnob:kKnobs[1] labelDY:44 ink:0x111111 g:g];
    [self capKnob:kKnobs[2] labelDY:-42 ink:0x111111 g:g];
    // beside the pedal: the voicing (which of the three circuits) and the input trim
    [self aside:565 y:130];
    text([@(kParams[kModel].name) uppercaseString], 565, 156, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(_ink), 2);
    [self picker:kPickers[0] names:kModels g:g];
    [self knob:kKnobs[3] g:g];
}
- (NSString *)valueText:(int)p { return p == kInput ? [NSString stringWithFormat:@"%.1f", [self get:p]] : [super valueText:p]; }
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param { return pvPickerAt(kPickers, p, param); }
- (int)switchAt:(NSPoint)p { return [self onBossPlate:p body:kBody] ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Green Drive")
