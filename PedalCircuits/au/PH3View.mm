// SPIRAL PHASER's window: the four-stage phaser circuit (src/ph3.hpp).
// The plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its bundle by au/build-*.sh);
// also drawn without a plugin by tools/design-views.sh. Anything a compact has no room for sits beside it. Every word
// 13 pt or more (FrostSuite SUITE.md "Readable windows"); the owner is colour-blind, so choices read by frame, lightness and
// words. An ON switch marked PROPOSED is a parameter the pedal does not have yet.
// 2026-12-08: renamed (the owner's ask: pedals that are "probably not close to the real thing" get a name of their own), so the
// plate prints the Frost name from kInfo and a word for what it does, not the maker's model number. The body is the
// kit's compact (bossBody), as it has always been; its colour matches this pedal on the Frost Cab board.
#include "../src/ph3.hpp"
using ph3::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostPH3View_3
#define FACTORY_CLASS FrostPH3ViewFactory_3
#define PV_BASE FrostPH3ViewBase_3
#include "pedal_view.h"
using namespace ph3;
static const int kOn = (int)std::size(kParams);                       // PROPOSED parameter
static const CGFloat W = 450, H = 650;
static const NSRect kBody = NSMakeRect(60, 36, 330, 580);              // a compact, 73 x 129 mm
static CGFloat bx(CGFloat f) { return kBody.origin.x + f * kBody.size.width; }
static CGFloat by(CGFloat f) { return kBody.origin.y + f * kBody.size.height; }
// four black knobs in a row on a black panel, labels above in white, the CHECK light centred over the row
static const Ctl kKnobs[] = { {kRate, bx(0.155), by(0.17), 27, kParams[kRate].name}, {kDepth, bx(0.385), by(0.17), 27, kParams[kDepth].name},
    {kRes, bx(0.615), by(0.17), 27, kParams[kRes].name}, {kMode, bx(0.845), by(0.17), 27, "Stage"}, };

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self bossBody:kBody color:0x2c66ad ink:0xf2f2f2 name:@(kInfo.name) model:@"Phaser" onParam:kOn panel:YES jack:@"EXP/CTL" g:g];
    for (const Ctl &k : kKnobs) [self capKnob:k labelDY:-40 ink:0xf2f2f2 chrome:NO g:g];
    // the STAGE selector's position, printed under it
    text([@(kModeNames[(int)std::lround([self get:kMode])]) uppercaseString], kKnobs[3].x, kKnobs[3].y + 42,
         font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(0xf2f2f2), 1);
}

- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)switchAt:(NSPoint)p { return [self onBossPlate:p body:kBody] ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Spiral Phaser")
