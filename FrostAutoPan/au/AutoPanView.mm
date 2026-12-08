// FROST: AUTO PAN's own window. Drawn in code, no pictures.
// Left: a HEAD SEEN FROM ABOVE (nose at the top), its two ears with a big L and R beside them, and a white dot that
// moves between the ears live, where the sound is now; two ticks on its path mark how far Width lets it swing, and a
// line under the head says it in words ("LEFT 70%", "MIDDLE", "RIGHT 35%").
// Right: SHAPE (five buttons), RATE (the note lengths, and SYNC), a line saying what it is doing, then the knobs.
// He is colour-blind: nothing is told by hue. Left and right are told by POSITION and the letters L and R; a chosen
// button is LIGHT with dark letters and a thick frame (the others dark with light letters); a knob that does nothing
// in the chosen shape is dim AND reads "not used"; sync on or off is written as words.
// Every word is 13 pt or more and fits, and none prints on another (kit/view_ink.h's sweeps; tools/hosttest.mm fails on
// either; its control is a build with -DAP_TEXT_CONTROL).
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "ap_look.h"
#include "../src/autopan.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/live_view.h"
#include "../../FrostSuite/kit/window_size.h"
#include "../../FrostSuite/kit/view_ink.h"
#include <cstring>

#define VIEW_CLASS FrostAutoPanView_1
#define FACTORY_CLASS FrostAutoPanViewFactory_1

namespace apv {
using namespace autopan;
constexpr CGFloat kW = 980, kH = 430;
const CGRect kHeadPanel = {{18, 18}, {340, 394}}, kCtl = {{376, 18}, {586, 394}};
const CGPoint kHead = {188, 210}; constexpr CGFloat kR = 92;
// the night stage of the suite: near-black, pale light; lightness carries every state
constexpr int kTop = 0x16202E, kFoot = 0x070A10, kPanel = 0x0F1620, kGlow = 0xEAF2FF, kPaper = 0xF2F5FA, kDim = 0x8E9AAE,
              kInk = 0x0A0E14, kButton = 0x1C2634, kSkin = 0x3A4658, kSkinEdge = 0xB8C4D6, kMetal = 0xD6DCE6, kMetalDark = 0x5E6878;
// the buttons
constexpr CGFloat kShapeY = 66, kRateY1 = 150, kRateY2 = 192, kBtnH = 34, kDialY = 330, kDialR = 22;
// rate grid: row 1 the plain lengths, row 2 dotted and triplet, then SYNC
constexpr int kRow1[7] = {k2Bars, k1Bar, kHalf, kQuarter, kEighth, kSixteenth, kThirtySecond};
constexpr int kRow2[6] = {kQuarterDot, kQuarterTrip, kEighthDot, kEighthTrip, kSixteenthDot, kSixteenthTrip};
inline NSString *rateShort(int r) {
    static NSString *const s[kNumRates] = {@"2 bars", @"1 bar", @"1/2", @"1/4", @"1/4 .", @"1/4 T", @"1/8", @"1/8 .", @"1/8 T", @"1/16", @"1/16 .", @"1/16 T", @"1/32"};
    return s[r];
}
inline NSString *shapeShort(int s) { static NSString *const n[kNumShapes] = {@"Sine", @"Triangle", @"Square", @"Random", @"Ping-Pong"}; return n[s]; }
constexpr CGFloat kGap = 6;
inline CGRect shapeBtn(int s) { const CGFloat w = (kCtl.size.width - 32 - 4 * kGap) / 5; return CGRectMake(kCtl.origin.x + 16 + s * (w + kGap), kShapeY, w, kBtnH); }
inline CGRect gridBtn(int row, int col) { const CGFloat w = (kCtl.size.width - 32 - 6 * kGap) / 7; return CGRectMake(kCtl.origin.x + 16 + col * (w + kGap), row ? kRateY2 : kRateY1, w, kBtnH); }
inline CGRect rateBtn(int r) {
    for (int c = 0; c < 7; c++) if (kRow1[c] == r) return gridBtn(0, c);
    for (int c = 0; c < 6; c++) if (kRow2[c] == r) return gridBtn(1, c);
    return CGRectZero;
}
inline CGRect syncBtn() { return gridBtn(1, 6); }
// the knobs, in this order across the bottom
constexpr int kDials[8] = {kWidth, kCenter, kPhase, kSmooth, kMix, kSteps, kSense, kFreeRate};
inline NSString *dialName(int p) {
    switch (p) { case kWidth: return @"WIDTH"; case kCenter: return @"CENTER"; case kPhase: return @"PHASE"; case kSmooth: return @"SMOOTH";
                 case kMix: return @"MIX"; case kSteps: return @"STEPS"; case kSense: return @"SENSE"; default: return @"FREE HZ"; }
}
constexpr CGFloat kDialStep = 70;
inline CGPoint dialAt(int i) { return CGPointMake(kCtl.origin.x + 16 + kDialStep * (i + 0.5) + 4, kDialY); }
inline NSString *reads(int p, float v) {
    switch (p) {
        case kCenter: return std::fabs(v) < 0.5f ? @"middle" : [NSString stringWithFormat:@"%@ %.0f", v < 0 ? @"L" : @"R", std::fabs(v)];
        case kPhase: return [NSString stringWithFormat:@"%.0f deg", v];
        case kSmooth: return [NSString stringWithFormat:@"%.0f ms", v];
        case kSteps: return [NSString stringWithFormat:@"%.0f", v];
        case kFreeRate: return [NSString stringWithFormat:v < 10 ? @"%.2f Hz" : @"%.1f Hz", v];
        default: return [NSString stringWithFormat:@"%.0f%%", v];
    }
}
// where the dot is drawn for a place -1..+1: along an arc in front of the face, from one ear to the other
inline CGPoint dotAt(double p) {
    p = std::clamp(p, -1.0, 1.0);
    return CGPointMake(kHead.x + p * (kR + 10), kHead.y - 0.62 * kR * std::sqrt(std::max(0.0, 1 - p * p)));
}
}  // namespace apv

@interface VIEW_CLASS : NSView {
    AudioUnit _au; frost::live::Ticket _ticket; AUEventListenerRef _listener; NSTimer *_timer; double _last;
    float _knob[autopan::kNumParams]; ApLook _look; float _trail[10]; int _turning; CGFloat _grabY; float _grabValue;
}
- (instancetype)initWithAU:(AudioUnit)au;
- (void)auGone:(void *)au;
FROST_INK_SWEEP_ASKS
@end

@implementation VIEW_CLASS
- (instancetype)initWithAU:(AudioUnit)au {
    self = [super initWithFrame:NSMakeRect(0, 0, apv::kW, apv::kH)];
    if (!self) return nil;
    _au = au; _ticket = frost::live::ticket(au); _listener = nullptr; _turning = -1;
    memset(&_look, 0, sizeof _look); for (float &t : _trail) t = 0;
    for (int p = 0; p < autopan::kNumParams; p++) _knob[p] = autopan::kParams[p].def;
    frost::liveview::add(self);
    [self hear];
    for (float &t : _trail) t = _look.pan;
    return self;
}
// the kit's window clock and teardown (kit/live_view.h), each one call
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (void)viewDidMoveToWindow { frost::liveview::didMoveToWindow(self, _timer, _au != nullptr, _last, @selector(beat)); }
- (void)viewWillMoveToWindow:(NSWindow *)to { frost::liveview::willMoveToWindow(to, _timer); }
- (void)auGone:(void *)gone { frost::liveview::auGone(gone, _ticket, _au, _listener, _timer); }
- (void)dealloc { frost::liveview::dropAU(_listener, _timer); }
FROST_INK_SWEEP_ANSWERS

- (BOOL)hear {
    AudioUnit au = _au; if (!au) return NO;
    BOOL moved = NO;
    frost::live::with(_ticket, [&] {
        ApLook look; UInt32 size = sizeof look;
        if (!AudioUnitGetProperty(au, kApLookProperty, kAudioUnitScope_Global, 0, &look, &size) && memcmp(&look, &_look, sizeof look)) { _look = look; moved = YES; }
        for (int p = 0; p < autopan::kNumParams; p++) { AudioUnitParameterValue v; if (!AudioUnitGetParameter(au, p, kAudioUnitScope_Global, 0, &v) && v != _knob[p]) { _knob[p] = v; moved = YES; } }
    });
    return moved;
}
- (void)beat {
    const BOOL moved = [self hear];
    const BOOL trailing = std::fabs(_trail[0] - _look.pan) > 1e-3f;
    for (int i = 9; i > 0; i--) _trail[i] = _trail[i - 1];
    _trail[0] = _look.pan;
    if (moved || trailing) self.needsDisplay = YES;
}
- (void)turn:(int)p to:(float)v {
    const frost::Param &s = autopan::kParams[p];
    _knob[p] = std::min(s.max, std::max(s.min, v));
    if (s.unit == frost::Unit::Indexed || p == autopan::kSteps || p == autopan::kSync) _knob[p] = std::round(_knob[p]);
    frost::liveview::setParam(_au, _listener, (__bridge void *)self, p, _knob[p]);
    self.needsDisplay = YES;
}
- (bool)shapeIs:(int)s { return (int)std::lround(_knob[autopan::kShape]) == s; }
// does this knob do anything in the chosen shape?
- (bool)used:(int)p {
    using namespace autopan;
    const bool ping = [self shapeIs:kPingPong], free = _knob[kSync] < 0.5f || _look.bpm <= 0;
    if (p == kSteps || p == kSense) return ping;
    if (p == kFreeRate) return !ping && free;
    return true;
}

- (void)mouseDown:(NSEvent *)e {
    using namespace autopan;
    const CGPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    for (int i = 0; i < 8; i++) {
        const CGPoint c = apv::dialAt(i); const int id = apv::kDials[i];
        if (std::hypot(p.x - c.x, p.y - c.y) > apv::kDialR + 6) continue;
        if (e.clickCount > 1) { [self turn:id to:kParams[id].def]; return; }
        _turning = id; _grabY = p.y; _grabValue = _knob[id];
        frost::liveview::gesture(_au, _listener, (__bridge void *)self, id, true);
        return;
    }
    for (int s = 0; s < kNumShapes; s++) if (CGRectContainsPoint(apv::shapeBtn(s), p)) { [self turn:kShape to:s]; return; }
    for (int r = 0; r < kNumRates; r++) if (CGRectContainsPoint(apv::rateBtn(r), p)) { [self turn:kRate to:r]; return; }
    if (CGRectContainsPoint(apv::syncBtn(), p)) [self turn:kSync to:_knob[kSync] >= 0.5f ? 0 : 1];
}
- (void)mouseDragged:(NSEvent *)e {
    if (_turning < 0) return;
    const CGPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    const frost::Param &s = autopan::kParams[_turning];
    [self turn:_turning to:_grabValue + (float)((_grabY - p.y) / 170.0) * (s.max - s.min)];
}
- (void)mouseUp:(NSEvent *)e {
    if (_turning >= 0) frost::liveview::gesture(_au, _listener, (__bridge void *)self, _turning, false);
    _turning = -1;
}

- (void)button:(CGRect)r text:(NSString *)t on:(bool)on dim:(bool)dim {
    using namespace apv;
    fillRound(r, 7, rgb(on ? kPaper : kButton));
    if (on) strokeRound(CGRectInset(r, -2, -2), 9, rgb(kGlow), 3);
    line(t, CGPointMake(CGRectGetMidX(r), CGRectGetMidY(r)), slab(15, on), rgb(on ? kInk : dim ? kMetalDark : kPaper), r.size.width - 8);
}

- (void)drawRect:(NSRect)dirty {
    using namespace apv;
    inkBeginPass();
    shade(self.bounds, kTop, kFoot);
    const int shape = std::clamp((int)std::lround(_knob[kShape]), 0, kNumShapes - 1);
    const bool ping = shape == kPingPong, synced = _look.synced != 0;
    const double width = _knob[kWidth] / 100.0, center = _knob[kCenter] / 100.0;

    // ---- the head, seen from above
    fillRound(kHeadPanel, 10, rgb(kPanel));
    line(@"AUTO PAN", CGPointMake(kHeadPanel.origin.x + 16, kHeadPanel.origin.y + 24), slab(22, true), rgb(kGlow), 200, -1);
    // the swing's path (an arc in front of the face) and its two ends for this Width and Center
    NSBezierPath *path = [NSBezierPath bezierPath];
    for (int i = 0; i <= 40; i++) { const CGPoint q = dotAt(-1 + i / 20.0); i ? [path lineToPoint:q] : [path moveToPoint:q]; }
    path.lineWidth = 2; const CGFloat dash[2] = {5, 5}; [path setLineDash:dash count:2 phase:0]; [rgb(kDim) setStroke]; [path stroke];
    // the ears (left and right of the head), each with its letter outside
    for (int side : {-1, 1}) {
        const CGRect ear = CGRectMake(kHead.x + side * (kR + 2) - 11, kHead.y - 26, 22, 52);
        [rgb(kSkin) setFill]; [[NSBezierPath bezierPathWithOvalInRect:ear] fill];
        NSBezierPath *e = [NSBezierPath bezierPathWithOvalInRect:ear]; e.lineWidth = 2.5; [rgb(kSkinEdge) setStroke]; [e stroke];
        line(side < 0 ? @"L" : @"R", CGPointMake(kHead.x + side * (kR + 46), kHead.y), slab(34, true), rgb(kPaper), 44);
    }
    // the head and its nose (the nose points to the front: the top of the window)
    NSBezierPath *nose = [NSBezierPath bezierPath];
    [nose moveToPoint:NSMakePoint(kHead.x - 14, kHead.y - kR + 6)]; [nose lineToPoint:NSMakePoint(kHead.x, kHead.y - kR - 18)]; [nose lineToPoint:NSMakePoint(kHead.x + 14, kHead.y - kR + 6)]; [nose closePath];
    [rgb(kSkin) setFill]; [nose fill]; nose.lineWidth = 2.5; [rgb(kSkinEdge) setStroke]; [nose stroke];
    NSBezierPath *head = [NSBezierPath bezierPathWithOvalInRect:CGRectMake(kHead.x - kR, kHead.y - kR, 2 * kR, 2 * kR)];
    [rgb(kSkin) setFill]; [head fill]; head.lineWidth = 3; [rgb(kSkinEdge) setStroke]; [head stroke];
    line(@"FRONT", CGPointMake(kHead.x, kHead.y - kR - 34), slab(13, false), rgb(kDim), 80);
    [path stroke];   // the path again, over the head, so it reads across the face
    // the swing's two ends: dark-framed white ticks
    for (double end : {std::clamp(center - width, -1.0, 1.0), std::clamp(center + width, -1.0, 1.0)}) {
        const CGPoint q = dotAt(end);
        fillRound(CGRectMake(q.x - 3, q.y - 13, 6, 26), 2, rgb(kInk)); fillRound(CGRectMake(q.x - 1.5, q.y - 11, 3, 22), 1, rgb(kPaper));
    }
    // the trail, fading, then the dot: white with a heavy dark ring
    for (int i = 9; i >= 1; i--) {
        const CGPoint q = dotAt(_trail[i]); const CGFloat r = 9 - i * 0.5;
        [rgb(kPaper, 0.35 - i * 0.03) setFill]; [[NSBezierPath bezierPathWithOvalInRect:CGRectMake(q.x - r, q.y - r, 2 * r, 2 * r)] fill];
    }
    { const CGPoint q = dotAt(_look.pan); NSBezierPath *dot = [NSBezierPath bezierPathWithOvalInRect:CGRectMake(q.x - 13, q.y - 13, 26, 26)];
      [rgb(kPaper) setFill]; [dot fill]; dot.lineWidth = 4; [rgb(kInk) setStroke]; [dot stroke]; }
    // where it is, in words
    const double pan = _look.pan;
    NSString *where = std::fabs(pan) < 0.05 ? @"MIDDLE" : [NSString stringWithFormat:@"%@ %.0f%%", pan < 0 ? @"LEFT" : @"RIGHT", std::fabs(pan) * 100];
    line(where, CGPointMake(kHead.x, kHead.y + kR + 42), slab(24, true), rgb(kPaper), 280);
    NSString *swing = width < 0.005 ? @"Width 0: it stays put" : [NSString stringWithFormat:@"swings %.0f%% each way", width * 100];
    line(swing, CGPointMake(kHead.x, kHead.y + kR + 72), slab(14, false), rgb(kDim), 300);
    line(@"(your head, seen from above)", CGPointMake(kHead.x, CGRectGetMaxY(kHeadPanel) - 12), slab(13, false), rgb(kDim), 300);

    // ---- the controls
    fillRound(kCtl, 10, rgb(kPanel));
    line(@"SHAPE", CGPointMake(kCtl.origin.x + 16, kShapeY - 20), slab(16, true), rgb(kGlow), 120, -1);
    for (int s = 0; s < kNumShapes; s++) [self button:shapeBtn(s) text:shapeShort(s) on:s == shape dim:false];
    line(@"RATE", CGPointMake(kCtl.origin.x + 16, kRateY1 - 20), slab(16, true), rgb(kGlow), 120, -1);
    line(ping ? @"not used by Ping-Pong: each hit moves it" : @"one trip there and back", CGPointMake(CGRectGetMaxX(kCtl) - 16, kRateY1 - 20), slab(13, false), rgb(kDim), 380, 1);
    const int rate = std::clamp((int)std::lround(_knob[kRate]), 0, kNumRates - 1);
    for (int r = 0; r < kNumRates; r++) [self button:rateBtn(r) text:rateShort(r) on:r == rate && !ping dim:ping || !synced];
    [self button:syncBtn() text:_knob[kSync] >= 0.5f ? @"SYNCED" : @"FREE" on:_knob[kSync] >= 0.5f dim:false];
    // what it is doing, in one line
    NSString *doing;
    if (ping) doing = [NSString stringWithFormat:@"Each new hit moves it one step: %d places, L to R and back%@", (int)std::lround(_knob[kSteps]), synced ? @"; starts at L each bar" : @""];
    else if (synced) doing = [NSString stringWithFormat:@"Locked to the song at %.0f BPM: one trip every %@", _look.bpm, @(kRateNames[rate])];
    else if (_knob[kSync] >= 0.5f) doing = [NSString stringWithFormat:@"No song tempo yet: free at %.2f Hz", _knob[kFreeRate]];
    else doing = [NSString stringWithFormat:@"Sync off: free at %.2f Hz", _knob[kFreeRate]];
    line(doing, CGPointMake(kCtl.origin.x + 16, 252), slab(15, false), rgb(kPaper), kCtl.size.width - 32, -1);
    // the knobs
    for (int i = 0; i < 8; i++) {
        const int id = kDials[i]; const CGPoint c = dialAt(i); const frost::Param &s = kParams[id]; const bool used = [self used:id];
        line(dialName(id), CGPointMake(c.x, c.y - 38), slab(13, true), rgb(used ? kPaper : kMetalDark), kDialStep - 4);
        const CGRect disc = CGRectMake(c.x - kDialR, c.y - kDialR, 2 * kDialR, 2 * kDialR);
        [[[NSGradient alloc] initWithStartingColor:rgb(used ? kMetal : 0x3A4250) endingColor:rgb(used ? kMetalDark : 0x222834)] drawInBezierPath:[NSBezierPath bezierPathWithOvalInRect:disc] angle:90];
        if (!used) { line(@"not used", CGPointMake(c.x, c.y + 37), slab(13, false), rgb(kDim), kDialStep - 2); continue; }
        const double a = (-135 + 270 * (_knob[id] - s.min) / (s.max - s.min)) * M_PI / 180;
        NSBezierPath *hand = [NSBezierPath bezierPath]; hand.lineWidth = 4; hand.lineCapStyle = NSLineCapStyleRound;
        [hand moveToPoint:NSMakePoint(c.x + 5 * std::sin(a), c.y - 5 * std::cos(a))]; [hand lineToPoint:NSMakePoint(c.x + (kDialR - 4) * std::sin(a), c.y - (kDialR - 4) * std::cos(a))];
        [rgb(kInk) setStroke]; [hand stroke];
        line(reads(id, _knob[id]), CGPointMake(c.x, c.y + 37), slab(13, false), rgb(kGlow), kDialStep - 2);
    }
    line(@"drag a knob up or down; double-click puts it back", CGPointMake(kCtl.origin.x + 16, CGRectGetMaxY(kCtl) - 16), slab(13, false), rgb(kDim), kCtl.size.width - 32, -1);
#ifdef AP_TEXT_CONTROL   // the overlap sweep's failing control: a word printed on the RATE title
    line(@"RATE", CGPointMake(kCtl.origin.x + 30, kRateY1 - 20), slab(16, true), rgb(kGlow), 120, -1);
#endif
    inkEndPass();
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost: Auto Pan"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end
