// DESIGN 2026-12-02: CHOIR LEAD's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its bundle
// by au/build-choirlead.sh; also drawn without a plugin by tools/design-views.sh). A Frost ORIGINAL -- there is no real
// pedal to copy -- so it is a Frost enclosure (the kit's shell, FROST at the top left, as the Blue Box and Phase 90's
// windows are): graphite black (his rulings retire navy, 2026-11-24), the three that set the sound big along the top (WET, CHOIR, SHIMMER), the six that
// shape the choir in a row under them, the choir's three choices on nameplates down the right, the footswitch and its
// light at the bottom. Names, ranges and choices all come from choirlead::kParams; nothing is retyped.
// Every word 13 pt or more (FrostSuite SUITE.md "Readable windows"); he is colour-blind, so a choice reads by its frame,
// a dot, lightness and its words, and on / off by a glow and the words ON / OFF, never by hue.
#include "../src/choirlead.hpp"
#include <iterator>
using choirlead::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostChoirLeadView_1
#define FACTORY_CLASS FrostChoirLeadViewFactory_1
#define PV_BASE FrostChoirLeadViewBase_1
#include "pedal_view.h"
using namespace choirlead;

static const int kOn = (int)std::size(kParams);                       // FROST_PEDAL_AU_WINDOW's footswitch
static const CGFloat W = 1180, H = 640;
static const Ctl kKnobs[] = {
    {kWet, 140, 200, 50, kParams[kWet].name}, {kChoir, 330, 200, 50, kParams[kChoir].name}, {kShimmer, 520, 200, 50, kParams[kShimmer].name},
    {kSwell, 95, 418, 32, kParams[kSwell].name}, {kDecay, 215, 418, 32, kParams[kDecay].name}, {kGlide, 335, 418, 32, kParams[kGlide].name},
    {kSettle, 455, 418, 32, kParams[kSettle].name}, {kWidth, 575, 418, 32, kParams[kWidth].name}, {kVoices, 695, 418, 32, kParams[kVoices].name},
};
static const Picker kPickers[] = {
    {kVowel, 820, 132, 320, 44, (int)std::size(kVowelNames), true},
    {kOctave, 820, 434, 154, 44, (int)std::size(kOctaveNames), true},
    {kStyle, 986, 434, 154, 44, (int)std::size(kStyleNames), true},
};
static const Ctl kStomp = {kOn, 400, 560, 30, "ON"};
static const CGFloat kLedY = 560;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au {
    if ((self = [self initSuiteWithAU:au size:NSMakeSize(W, H)])) _offInk = 0.68;   // unpicked choices at 4.5:1 or more on the plates
    return self;
}
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self shell:Shell{0x3c3d41, 0x242528, 0x111214, 23, 220, 0.14, true} g:g];   // graphite black, brushed, the pale stripe
    [self title:@(kInfo.name) sub:@"THE CHOIR SINGS THE NOTE YOU PICK, A SHIMMER BEHIND IT"];
    for (const Ctl &k : kKnobs) [self knob:k g:g];
    NSFont *head = font(@"AvenirNextCondensed-Bold", [self pt:15]);
    // the choices, down the right: each heading over its plates
    text(@"VOWEL", 980, 112, head, rgb(_ink), 3);
    [self picker:kPickers[0] names:kVowelNames g:g];
    text([@(kParams[kOctave].name) uppercaseString], 897, 414, head, rgb(_ink), 3);
    [self picker:kPickers[1] names:kOctaveNames g:g];
    text([@(kParams[kStyle].name) uppercaseString], 1063, 414, head, rgb(_ink), 3);
    [self picker:kPickers[2] names:kStyleNames g:g];
    // a thin rule between the sound's three and the choir's shape
    [rgb(_ink, 0.25) setFill]; NSRectFill(NSMakeRect(40, 322, 720, 1.5));
    text(@"HOW THE CHOIR SINGS", 400, 340, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(_ink, 0.7), 2);
    // the footswitch, its light beside it
    [self led:kOn x:kStomp.x - 120 y:kLedY g:g];
    [self stompSwitch:kStomp g:g];
}
- (NSString *)valueText:(int)p {
    const float v = [self get:p];
    switch (p) {
    case kSwell: case kGlide: case kSettle: return [NSString stringWithFormat:@"%.0f ms", v];
    case kDecay: return [NSString stringWithFormat:@"%.1f s", v];
    case kWidth: return [NSString stringWithFormat:@"%.0f%%", v];   // 100% = the singers wall to wall
    case kVoices: return [NSString stringWithFormat:@"%.0f %@", v, std::lround(v) == 1 ? @"singer" : @"singers"];
    default: return [super valueText:p];
    }
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param { return pvPickerAt(kPickers, p, param); }
- (int)switchAt:(NSPoint)p { return std::hypot(p.x - kStomp.x, p.y - kStomp.y) <= kStomp.r + 8 || std::hypot(p.x - (kStomp.x - 120), p.y - kLedY) <= 16 ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Choir Lead")
