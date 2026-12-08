// HARD CLIP's window: the hard-clipping distortion circuit (src/ds1.hpp).
// The plugin's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its bundle by au/build-*.sh);
// also drawn without a plugin by tools/design-views.sh. Anything a compact has no room for sits beside it. Every word
// 13 pt or more (FrostSuite SUITE.md "Readable windows"); the owner is colour-blind, so choices read by frame, lightness and
// words. An ON switch marked PROPOSED is a parameter the pedal does not have yet.
// 2026-12-08: renamed (the owner's ask: pedals that are "probably not close to the real thing" get a name of their own), so the
// plate prints the Frost name from kInfo and a word for what it does, not the maker's model number. The body is the
// kit's compact (bossBody), as it has always been; its colour matches this pedal on the Frost Cab board.
#include "../src/ds1.hpp"
using ds1::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostDS1View_3
#define FACTORY_CLASS FrostDS1ViewFactory_3
#define PV_BASE FrostDS1ViewBase_3
#include "pedal_view.h"
using namespace ds1;
static const int kOn = (int)std::size(kParams);                       // PROPOSED parameter
static const CGFloat W = 720, H = 650;
static const NSRect kBody = NSMakeRect(60, 36, 330, 580);              // a Boss compact, 73 x 129 mm
static CGFloat bx(CGFloat f) { return kBody.origin.x + f * kBody.size.width; }
static CGFloat by(CGFloat f) { return kBody.origin.y + f * kBody.size.height; }
static const Ctl kKnobs[] = { {kTone, bx(0.21), by(0.075), 30, kParams[kTone].name}, {kDist, bx(0.79), by(0.075), 30, kParams[kDist].name},
    {kLevel, bx(0.5), by(0.175), 30, kParams[kLevel].name}, {kInput, 570, 300, 34, kParams[kInput].name}, };

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au { return [self initSuiteWithAU:au size:NSMakeSize(W, H)]; }
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self floor:g];
    [self bossBody:kBody color:0xf08519 ink:0x111111 name:@(kInfo.name) model:@"Distortion" onParam:kOn g:g];
    [self capKnob:kKnobs[0] labelDY:44 ink:0x111111 g:g];
    [self capKnob:kKnobs[1] labelDY:44 ink:0x111111 g:g];
    [self capKnob:kKnobs[2] labelDY:-42 ink:0x111111 g:g];
    [self aside:570 y:190];
    [self knob:kKnobs[3] g:g];
}
- (NSString *)valueText:(int)p { return p == kInput ? [NSString stringWithFormat:@"%.1f", [self get:p]] : [super valueText:p]; }
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)switchAt:(NSPoint)p { return [self onBossPlate:p body:kBody] ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Hard Clip")
