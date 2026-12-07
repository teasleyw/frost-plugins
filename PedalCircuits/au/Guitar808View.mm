// DESIGN 2026-12-03: GUITAR 808's own window (FROST_PEDAL_AU_WINDOW, FrostSuite/kit/pedal_au.hpp, built into its bundle by
// au/build-guitar808.sh; also drawn without a plugin by tools/design-views.sh). A Frost ORIGINAL -- no real pedal to copy --
// in the kit's Frost enclosure, its look taken from LOOK AT ME (his "aim for look at me"), whose 808 it plays: candy red
// with the pale stripe, and the 808s on a black panel under LOOK AT ME's own five shelves (f808::kGroupNames: LONG,
// SHORT, DISTORTED, GROWL / SUB, KICKS). WET and LEVEL big at the top left, what the pedal listens for (GATE, OCTAVE,
// SLIDE) under them, every 808 on the right, one click each, the chosen 808's LENGTH and SLIDE TIME under the KICKS, the
// footswitch and its light at the bottom. Names, ranges, choices and shelves all come from guitar808::kParams /
// f808::kPresets; nothing is retyped. Every word 13 pt or more (SUITE.md "Readable windows"); he is colour-blind, so the picked choice reads by its
// frame, a dot, lightness and its words, and on / off by a glow and the words ON / OFF, never by hue.
#include "../src/guitar808.hpp"
#include <array>
#include <iterator>
using guitar808::kParams;
typedef frost::Param ParamSpec;
#define VIEW_CLASS FrostGuitar808View_1
#define FACTORY_CLASS FrostGuitar808ViewFactory_1
#define PV_BASE FrostGuitar808ViewBase_1
#include "pedal_view.h"
using namespace guitar808;

static const int kOn = (int)std::size(kParams);                       // FROST_PEDAL_AU_WINDOW's footswitch
static const CGFloat W = 1180, H = 700;
static const Ctl kKnobs[] = {
    {kWet, 150, 205, 50, kParams[kWet].name}, {kLevel, 400, 205, 50, kParams[kLevel].name},
    {kGate, 112, 452, 34, kParams[kGate].name},
    {kLength, 1059, 398, 34, kParams[kLength].name}, {kSlideTime, 1059, 556, 34, kParams[kSlideTime].name},   // under the KICKS
};
static const Picker kPickers[] = {
    {kOctave, 222, 410, 170, 44, (int)std::size(kOctaveNames), true},
    {kSlide, 408, 410, 140, 44, (int)std::size(kSlideNames), true},
};
// the 808s on LOOK AT ME's shelves: LONG and SHORT, DISTORTED and GROWL / SUB, KICKS (its presets are not stored in shelf
// order: LOOK AT ME is a LONG, YEERN 101 a DISTORTED), each shelf a heading and a column of plates
struct Shelf { int n = 0; int idx[f808::kNumPresets]; const char *name[f808::kNumPresets]; };
static const std::array<Shelf, f808::kNumGroups> kShelves = [] {
    std::array<Shelf, f808::kNumGroups> s{};
    for (int i = 0; i < f808::kNumPresets; i++) { Shelf &h = s[f808::kPresets[i].group]; h.idx[h.n] = i; h.name[h.n++] = kSoundNames.n[i]; }
    return s;
}();
static const int kColumnOf[f808::kNumGroups] = {0, 0, 1, 1, 2};
static const CGFloat kGridX = 604, kGridY = 140, kColW = 184, kRowH = 32, kHeadH = 30;
static CGFloat shelfTop(int g) {   // the heading's middle
    CGFloat y = kGridY; for (int k = 0; k < g; k++) if (kColumnOf[k] == kColumnOf[g]) y += kHeadH + kShelves[k].n * kRowH + 8;
    return y;
}
static Picker shelfPicker(int g) { return {kSound, kGridX + kColumnOf[g] * kColW, shelfTop(g) + 16, kColW - 10, kRowH, kShelves[g].n, true}; }
static const int kCols = 3;
// LOOK AT ME's own lettering on its black panel (LookAtMe/au/LookAtMeView.mm, "the concept's palette"): ice white names,
// cyan headings and knob names; the picked 808 an ice-white bar with near-black letters and a filled dot, the others an
// open ring (lightness and shape, never hue: he is colour-blind)
static const int cInk = 0x05080c, cIce = 0xeef8ff, cCyan = 0x8fe9ff, cCyanDim = 0x4f8fa3;
static const Ctl kStomp = {kOn, 330, 616, 30, "ON"};
static const CGFloat kLedX = 200, kLedY = 616;

@interface VIEW_CLASS : PV_BASE
@end
@implementation VIEW_CLASS
- (void)drawRect:(NSRect)dirty {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    [self shell:Shell{0xb3141b, 0x7d0c11, 0x3f0507, 808, 200, 0.22, true} g:g];   // candy red, LOOK AT ME's truck, the pale stripe
    [self title:@(kInfo.name) sub:@"EVERY PICK HITS AN 808 ON THE LOWEST NOTE YOU PLAY"];
    for (const Ctl &k : kKnobs) if (k.param != kLength && k.param != kSlideTime) [self knob:k g:g];
    NSFont *head = font(@"AvenirNextCondensed-Bold", [self pt:15]);
    // the pick (the Gate: how soft a pick still hits) and the note (Octave, Slide): a rule, then the three
    [rgb(_ink, 0.3) setFill]; NSRectFill(NSMakeRect(40, 326, 520, 1.5));
    text(@"THE PICK AND THE NOTE", 300, 344, font(@"AvenirNextCondensed-Bold", [self pt:13]), rgb(_ink, 0.75), 2);
    text([@(kParams[kOctave].name) uppercaseString], kPickers[0].x + kPickers[0].w / 2, 390, head, rgb(_ink), 3);
    [self picker:kPickers[0] names:kOctaveNames g:g];
    text([@(kParams[kSlide].name) uppercaseString], kPickers[1].x + kPickers[1].w / 2, 390, head, rgb(_ink), 3);
    [self picker:kPickers[1] names:kSlideNames g:g];
    // the 808s, on a black panel as LOOK AT ME lists them
    const CGFloat px = kGridX - 14, py = kGridY - 46, pw = kCols * kColW + 18, ph = 556 + 108 - py;   // starts under the pale stripe, ends under SLIDE TIME
    CGContextSaveGState(g); CGContextSetShadowWithColor(g, CGSizeMake(0, 4), 10, rgb(0x000000, 0.6).CGColor);
    [rgb(cInk) setFill]; [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(px, py, pw, ph) xRadius:12 yRadius:12] fill];
    CGContextRestoreGState(g);
    NSBezierPath *rim = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(NSMakeRect(px, py, pw, ph), 1.5, 1.5) xRadius:11 yRadius:11];
    rim.lineWidth = 3; [rgb(0xc8ced6, 0.85) setStroke]; [rim stroke];                    // iced silver rim
    text([NSString stringWithFormat:@"%@: LOOK AT ME'S 808s", [@(kParams[kSound].name) uppercaseString]], px + pw / 2, py + 19, head, rgb(cIce), 3);
    const int chosen = (int)std::lround([self get:kSound]);
    for (int s = 0; s < f808::kNumGroups; s++) {
        const Picker pk = shelfPicker(s); const Shelf &h = kShelves[s];
        // the shelf's name, small and dim over its plates, a short rule either side (LOOK AT ME's shelf headings)
        const CGFloat cx = pk.x + pk.w / 2, hy = shelfTop(s);
        text(@(f808::kGroupNames[s]), cx, hy, font(@"AvenirNextCondensed-Bold", [self pt:14]), rgb(cCyan), 2.5);
        [rgb(cCyanDim) setFill]; NSRectFill(NSMakeRect(pk.x + 6, hy, 22, 1.5)); NSRectFill(NSMakeRect(pk.x + pk.w - 28, hy, 22, 1.5));
        for (int i = 0; i < h.n; i++) {
            const NSRect r = pvPlate(pk, i); const BOOL on = h.idx[i] == chosen;
            if (on) { [rgb(cIce) setFill]; [[NSBezierPath bezierPathWithRoundedRect:r xRadius:4 yRadius:4] fill]; }
            NSBezierPath *dot = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(r.origin.x + 10, NSMidY(r) - 5, 10, 10)];
            if (on) { [rgb(cInk) setFill]; [dot fill]; } else { dot.lineWidth = 1.6; [rgb(cIce, 0.8) setStroke]; [dot stroke]; }
            NSString *w = [@(h.name[i]) uppercaseString]; CGFloat size = [self pt:15];
            while (size > [self pt:1] && [w sizeWithAttributes:@{NSFontAttributeName: font(@"AvenirNextCondensed-Bold", size), NSKernAttributeName: @1}].width > r.size.width - 36) size -= 0.5;
            text(w, r.origin.x + 28, NSMidY(r), font(@"AvenirNextCondensed-Bold", size), rgb(on ? cInk : cIce), 1, -1);   // -1: from the left, after its ring
        }
    }
    // the chosen 808's tail and glide, under the KICKS
    [rgb(cCyanDim) setFill]; NSRectFill(NSMakeRect(kGridX + 2 * kColW + 6, 336, kColW - 22, 1.5));
    const int ink = _ink; _ink = cCyan;                      // LOOK AT ME's cyan knob names on its panel
    for (const Ctl &k : kKnobs) if (k.param == kLength || k.param == kSlideTime) [self knob:k g:g];
    _ink = ink;
    // the footswitch, its light beside it
    [self led:kOn x:kLedX y:kLedY g:g];
    [self stompSwitch:kStomp g:g];
}
- (instancetype)initWithAU:(AudioUnit)au {
    if ((self = [self initSuiteWithAU:au size:NSMakeSize(W, H)])) _offInk = 0.68;   // the Octave and Slide choices not picked, at 4.5:1 or more on their plates
    return self;
}
- (NSString *)valueText:(int)p {
    const float v = [self get:p];
    switch (p) {
    case kWet: return @(wetText(v).c_str());
    case kLevel: return [NSString stringWithFormat:@"%+.1f dB", v];
    case kGate: return [NSString stringWithFormat:@"%.0f dB", v];
    case kLength: return @(lengthText(lengthSeconds((int)std::lround([self get:kSound]), v)).c_str());
    case kSlideTime: return @(slideText(slideMs((int)std::lround([self get:kSound]), v)).c_str());
    default: return [super valueText:p];
    }
}
// every knob's ends say what they are: Length and Slide time (a quarter of the chosen 808's own to four times it) in
// seconds and ms, Wet GUITAR to 808, Level and Gate in dB
- (NSString *)scaleEnd:(int)p max:(BOOL)top {
    const int snd = (int)std::lround([self get:kSound]); const float v = top ? 2.f : -2.f;
    if (p == kLength) return @(lengthText(lengthSeconds(snd, v)).c_str());
    if (p == kSlideTime) return @(slideText(slideMs(snd, v)).c_str());
    if (p == kWet) return top ? @"808" : @"GUITAR";                   // the two ends of the blend, in words
    if (p == kLevel || p == kGate)                                    // the dB the knob runs between
        return [NSString stringWithFormat:p == kLevel ? @"%+.0f dB" : @"%.0f dB", top ? kParams[p].max : kParams[p].min];
    return [super scaleEnd:p max:top];
}
- (int)knobAt:(NSPoint)p { return pvKnobAt(kKnobs, p); }
- (int)choiceAt:(NSPoint)p param:(int *)param {
    const int ch = pvPickerAt(kPickers, p, param);
    if (ch >= 0) return ch;
    for (int s = 0; s < f808::kNumGroups; s++) {
        const Picker pk = shelfPicker(s);
        for (int i = 0; i < pk.n; i++) if (NSPointInRect(p, pvPlate(pk, i))) { *param = kSound; return kShelves[s].idx[i]; }
    }
    return -1;
}
- (int)switchAt:(NSPoint)p { return std::hypot(p.x - kStomp.x, p.y - kStomp.y) <= kStomp.r + 8 || std::hypot(p.x - kLedX, p.y - kLedY) <= 16 ? kOn : -1; }
@end
PV_FACTORY(FACTORY_CLASS, VIEW_CLASS, @"Frost Guitar 808")
