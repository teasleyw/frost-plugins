// FROST SUITE KIT: the window of a merged plugin (kit/nest_au.hpp) -- a strip of plates across the top, one per piece,
// and under it the chosen piece's OWN window, the very view its own plugin opens, scaled to fit.
// His ask, 2026-12-07: Frost Chip holds every instrument, Frost Voice every vocal effect (with the amps and pedals).
//
//   #define FROST_NEST_VIEW_CLASS FrostVoiceNestView_1      // unique per bundle: ObjC classes share one namespace in FL
//   #define FROST_NEST_FACTORY_CLASS FrostVoiceNestFactory_1
//   #include "../../FrostSuite/kit/nest_view.h"
// and the plugin answers kAudioUnitProperty_CocoaUI with FROST_NEST_FACTORY_CLASS and frost::nest::kHostProperty with
// its frost::nest::Host*.
//
// THE STRIP: each plate is the piece's name. A plate with a lamp (Host::switchable) is switched by a click on its lamp or a
// double-click: ON is a filled white disc, OFF a dark ring with an x (lightness and shape, never hue: he is colour-blind).
// The plate whose window is shown has a thick white frame; the others a thin grey one. A piece that is not installed
// reads dim and its page says so.
// The window is drawn at 1200 x 856 (strip 96, page 760) and resizes by kit/window_size.h like every Frost window. The
// piece's window keeps its own drawing size and is scaled into the page; its own corner grip is hidden (the merged
// window's grip resizes the whole).
// ObjC++ with -fobjc-arc; link AppKit, QuartzCore, AudioToolbox, CoreAudioKit.
#pragma once
#if !defined(__OBJC__) || !__has_feature(objc_arc)
#error "kit/nest_view.h is ObjC++ and needs -fobjc-arc"
#endif
#ifndef FROST_NEST_VIEW_CLASS
#error "define FROST_NEST_VIEW_CLASS (unique per plugin bundle) before including kit/nest_view.h"
#endif
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include <algorithm>
#include "nest_au.hpp"
#include "live_au.hpp"
#include "live_view.h"
#include "window_size.h"

namespace frost::nest::view {
constexpr CGFloat kW = 1200, kStrip = 96, kPage = 760, kH = kStrip + kPage;
constexpr CGFloat kTitleW = 205, kPad = 8, kRows = 2, kLamp = 26;
inline NSColor *grey(CGFloat w, CGFloat a = 1) { return [NSColor colorWithCalibratedWhite:w alpha:a]; }
}  // namespace frost::nest::view

@interface FROST_NEST_VIEW_CLASS : NSView
- (instancetype)initWithAU:(AudioUnit)au;
@end

@implementation FROST_NEST_VIEW_CLASS {
    AudioUnit _au;
    frost::live::Ticket _ticket;
    frost::nest::Host *_host;
    NSView *_page;        // the piece's own window, scaled into the page
    int _shown;           // the piece whose window is in the page (-1: none yet)
    NSTimer *_clock;
    double _last;
    NSString *_note;      // a word in the page when there is no window to show
}

- (instancetype)initWithAU:(AudioUnit)au {
    using namespace frost::nest::view;
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, kW, kH)])) return nil;
    _au = au; _shown = -1; _host = nullptr;
    _ticket = frost::live::ticket(au);
    frost::nest::Host *h = nullptr; UInt32 sz = sizeof h;
    if (AudioUnitGetProperty(au, frost::nest::kHostProperty, kAudioUnitScope_Global, 0, &h, &sz) == noErr) _host = h;
    self.wantsLayer = YES;
    [self showSelected];
    return self;
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

// run f with the Host only while the plugin is alive
- (bool)withHost:(const std::function<void(frost::nest::Host &)> &)f {
    if (!_host) return false;
    frost::nest::Host *h = _host;
    return frost::live::with(_ticket, [&] { f(*h); });
}

- (NSRect)plate:(int)i of:(int)n {
    using namespace frost::nest::view;
    int perRow = (int)std::ceil(n / kRows);
    CGFloat w = (kW - kTitleW - kPad) / std::max(1, perRow), h = (kStrip - kPad * 3) / kRows;
    int r = i / perRow, c = i % perRow;
    return NSMakeRect(kTitleW + c * w, kPad + r * (h + kPad), w - kPad, h);
}
- (NSRect)pageRect { using namespace frost::nest::view; return NSMakeRect(0, kStrip, kW, kPage); }

- (void)showSelected {
    int sel = -1; AudioUnit u = nullptr; void *own = nullptr; bool inst = true;
    NSString *name = @"";
    [self withHost:[&](frost::nest::Host &h) {
        sel = h.selected();
        if (sel < 0 || sel >= h.count()) return;
        inst = h.installed(sel);
        name = [NSString stringWithUTF8String:h.label(sel)];
        own = h.ownView(sel);
        if (!own && inst) u = h.unitFor(sel);
    }];
    if (sel == _shown && _page) return;
    [_page removeFromSuperview];
    _page = nil; _note = nil; _shown = sel;
    NSView *v = own ? (NSView *)CFBridgingRelease(own) : nil;
    if (!v && u) v = [self ownWindowOf:u];
    if (!v) _note = inst ? [NSString stringWithFormat:@"%@ has no window", name]
                         : [NSString stringWithFormat:@"%@ is not installed on this Mac", name];
    if (v) {
        // its own grip would resize only itself inside ours: hidden (ours resizes the whole)
        for (NSView *s in v.subviews) if ([NSStringFromClass(s.class) hasPrefix:@"FrostSizeGrip_"]) s.hidden = YES;
        _page = v;
        [self addSubview:v];
        [self placePage];
    }
    [self setNeedsDisplay:YES];
}

// the window the piece's own plugin opens (its CocoaUI factory, from its own bundle)
- (NSView *)ownWindowOf:(AudioUnit)u {
    UInt32 sz = 0; Boolean w = false;
    if (AudioUnitGetPropertyInfo(u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &sz, &w) != noErr || !sz) return nil;
    std::vector<char> buf(sz);
    auto *info = reinterpret_cast<AudioUnitCocoaViewInfo *>(buf.data());
    if (AudioUnitGetProperty(u, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, info, &sz) != noErr) return nil;
    NSURL *url = (__bridge_transfer NSURL *)info->mCocoaAUViewBundleLocation;
    NSString *cls = (__bridge_transfer NSString *)info->mCocoaAUViewClass[0];
    for (UInt32 k = 1; k < (sz - sizeof(CFURLRef)) / sizeof(CFStringRef); k++) if (info->mCocoaAUViewClass[k]) CFRelease(info->mCocoaAUViewClass[k]);
    NSBundle *b = [NSBundle bundleWithURL:url];
    Class c = [b classNamed:cls];
    if (!c || ![c conformsToProtocol:@protocol(AUCocoaUIBase)]) return nil;
    id<AUCocoaUIBase> f = [[c alloc] init];
    return [f uiViewForAudioUnit:u withSize:NSZeroSize];
}

// the piece's window at its own drawing size, scaled to fit the page and centred
- (void)placePage {
    if (!_page) return;
    NSRect pr = [self pageRect];
    NSSize d = frost::winsize::designSize(_page);
    if (d.width <= 0) d = _page.bounds.size;
    if (d.width <= 0 || d.height <= 0) return;
    CGFloat s = std::min(pr.size.width / d.width, pr.size.height / d.height);
    NSSize now = NSMakeSize(std::round(d.width * s), std::round(d.height * s));
    [_page setFrame:NSMakeRect(pr.origin.x + (pr.size.width - now.width) / 2, pr.origin.y + (pr.size.height - now.height) / 2, now.width, now.height)];
    if (frost::winsize::designSize(_page).width <= 0) [_page setBoundsSize:d];   // a window the kit never fitted
}

- (void)drawRect:(NSRect)dirty {
    using namespace frost::nest::view;
    [grey(0.07) setFill]; NSRectFill(self.bounds);
    [grey(0.12) setFill]; NSRectFill(NSMakeRect(0, 0, kW, kStrip));
    [grey(0.30) setFill]; NSRectFill(NSMakeRect(0, kStrip - 2, kW, 2));
    std::string title = "FROST";
    struct Row { std::string label; bool sw, on, inst, sel; };
    std::vector<Row> rows;
    [self withHost:[&](frost::nest::Host &h) {
        title = h.title();
        for (int i = 0; i < h.count(); i++) rows.push_back({h.label(i), h.switchable(i), h.isOn(i), h.installed(i), h.selected() == i});
    }];
    NSDictionary *ta = @{NSFontAttributeName: [NSFont systemFontOfSize:24 weight:NSFontWeightHeavy],
                         NSForegroundColorAttributeName: grey(0.96)};
    NSString *t = [NSString stringWithUTF8String:title.c_str()];
    NSSize ts = [t sizeWithAttributes:ta];
    [t drawAtPoint:NSMakePoint(16, (kStrip - ts.height) / 2) withAttributes:ta];
    for (int i = 0; i < (int)rows.size(); i++) {
        const Row &r = rows[i];
        NSRect p = [self plate:i of:(int)rows.size()];
        NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(p, 1, 1) xRadius:6 yRadius:6];
        [(r.sel ? grey(0.27) : grey(0.17)) setFill]; [b fill];
        b.lineWidth = r.sel ? 3 : 1; [(r.sel ? grey(1.0) : grey(0.40)) setStroke]; [b stroke];
        CGFloat x = p.origin.x + 10;
        if (r.sw) {   // the lamp: ON a filled white disc, OFF a dark ring with an x
            NSRect l = NSMakeRect(x, NSMidY(p) - 7, 14, 14);
            NSBezierPath *c = [NSBezierPath bezierPathWithOvalInRect:l];
            if (r.on) { [grey(1.0) setFill]; [c fill]; [grey(0.0) setStroke]; c.lineWidth = 1; [c stroke]; }
            else {
                [grey(0.05) setFill]; [c fill]; [grey(0.55) setStroke]; c.lineWidth = 1.5; [c stroke];
                NSBezierPath *xx = [NSBezierPath bezierPath]; xx.lineWidth = 1.5;
                [xx moveToPoint:NSMakePoint(l.origin.x + 4, l.origin.y + 4)]; [xx lineToPoint:NSMakePoint(NSMaxX(l) - 4, NSMaxY(l) - 4)];
                [xx moveToPoint:NSMakePoint(NSMaxX(l) - 4, l.origin.y + 4)]; [xx lineToPoint:NSMakePoint(l.origin.x + 4, NSMaxY(l) - 4)];
                [xx stroke];
            }
            x += kLamp - 4;
        }
        CGFloat size = 14;
        NSDictionary *a;
        NSString *s = [NSString stringWithUTF8String:r.label.c_str()];
        CGFloat room = NSMaxX(p) - 6 - x;
        do {   // the name at 14 pt, smaller only down to 13 if it must, never cut
            a = @{NSFontAttributeName: [NSFont systemFontOfSize:size weight:NSFontWeightBold],
                  NSForegroundColorAttributeName: r.inst ? grey(r.sw && !r.on && !r.sel ? 0.75 : 0.98) : grey(0.45)};
            if ([s sizeWithAttributes:a].width <= room || size <= 13) break;
            size -= 0.5;
        } while (true);
        NSSize ss = [s sizeWithAttributes:a];
        [s drawAtPoint:NSMakePoint(x, NSMidY(p) - ss.height / 2) withAttributes:a];
    }
    if (_note) {
        NSDictionary *na = @{NSFontAttributeName: [NSFont systemFontOfSize:20 weight:NSFontWeightSemibold],
                             NSForegroundColorAttributeName: grey(0.85)};
        NSSize ns = [_note sizeWithAttributes:na];
        NSRect pr = [self pageRect];
        [_note drawAtPoint:NSMakePoint(NSMidX(pr) - ns.width / 2, NSMidY(pr) - ns.height / 2) withAttributes:na];
    }
}

- (int)plateAt:(NSPoint)p lamp:(bool *)lamp {
    int n = 0;
    [self withHost:[&](frost::nest::Host &h) { n = h.count(); }];
    for (int i = 0; i < n; i++) {
        NSRect r = [self plate:i of:n];
        if (NSPointInRect(p, r)) { if (lamp) *lamp = p.x < r.origin.x + frost::nest::view::kLamp + 6; return i; }
    }
    return -1;
}
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    bool lamp = false;
    int i = [self plateAt:p lamp:&lamp];
    if (i < 0) return;
    [self withHost:[&](frost::nest::Host &h) {
        if (h.switchable(i) && (lamp || e.clickCount == 2)) h.setOn(i, !h.isOn(i));
        if (!lamp || !h.switchable(i)) h.select(i);
    }];
    [self showSelected];
    [self setNeedsDisplay:YES];
}

- (void)tick {
    int sel = -1;
    if (![self withHost:[&](frost::nest::Host &h) { sel = h.selected(); }]) { frost::liveview::stopClock(_clock); return; }
    if (sel != _shown) [self showSelected];   // the host changed it (automation, a preset)
    [self setNeedsDisplayInRect:NSMakeRect(0, 0, frost::nest::view::kW, frost::nest::view::kStrip)];
}
- (void)viewWillMoveToWindow:(NSWindow *)w { frost::liveview::willMoveToWindow(w, _clock); }
- (void)viewDidMoveToWindow {
    frost::liveview::didMoveToWindow(self, _clock, _host != nullptr, _last, @selector(tick), 4);
}
- (void)setFrameSize:(NSSize)s { [super setFrameSize:s]; }
@end

#ifdef FROST_NEST_FACTORY_CLASS
@interface FROST_NEST_FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FROST_NEST_FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size {
    return frost::winsize::fit([[FROST_NEST_VIEW_CLASS alloc] initWithAU:au]);
}
@end
#endif
