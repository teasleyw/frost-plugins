// FROST CHIP's WINDOWS 95 KIT: the palette and the chrome both of its windows are drawn with -- the LEAD DESK
// (ChipDesk.mm) and the older screens behind its icons, THE CLOUD, SOUNDS + KNOBS, 3D HANDS, DRUMS and YOUR SOUND
// (ChipView.mm). Owner, 2026-11-30: "make the window look like windows 95", then, asked whether the older screens should
// follow: "Windows 95 too". One copy of each piece, here; both files include it (SUITE.md rule 1: one owner).
// Every colour is told apart by lightness and shape as well as hue (he is colour-blind): chosen = navy with white words and
// a drawn ▶, not chosen = raised grey with black words; a switch is a checkbox with a drawn tick.
#pragma once
#import <Cocoa/Cocoa.h>
#include "../../FrostSuite/kit/view_ink.h"
#include <algorithm>
#include <cmath>

namespace w95 {
// the palette: Windows 95. The face grey, its bevel's white / light grey / dark grey / black, sunken white fields, navy for
// what is chosen (white words on it), the teal desktop, the green scope
enum { kFace = 0xc0c0c0, kHi = 0xffffff, kLight = 0xdfdfdf, kShadow = 0x808080, kBlack = 0x000000, kDesk = 0x008080, kNavy = 0x000080,
       kBg = kFace, kInk = kBlack, kDim = 0x3c3c3c, kOn = kNavy, kOnText = kHi, kField = 0xffffff,
       kScopeBg = 0x02060a, kScope = 0x8ff5d0, kScopeGrid = 0x12302a };

// Windows 95's own lettering: Microsoft Sans Serif (MS Sans Serif's outline cut, on every Mac), and Tahoma Bold (made by
// the same hand as its successor) for the bold words; the system font if either is missing
static NSFont *uiFont(CGFloat size, bool bold) {
    NSFont *f = [NSFont fontWithName:bold ? @"Tahoma-Bold" : @"MicrosoftSansSerif" size:size];
    return f ?: [NSFont systemFontOfSize:size weight:bold ? NSFontWeightBold : NSFontWeightRegular];
}
static NSFont *B13() { return uiFont(13, true); }
static NSFont *R13() { return uiFont(13, false); }
// ---- Windows 95 chrome: one-pixel lines, the two-step bevel, raised and sunken
static void hline(CGFloat x, CGFloat y, CGFloat w, int hex) { [rgb(hex) setFill]; NSRectFill(CGRectMake(x, y, w, 1)); }
static void vline(CGFloat x, CGFloat y, CGFloat h, int hex) { [rgb(hex) setFill]; NSRectFill(CGRectMake(x, y, 1, h)); }
// outer top-left `a`, outer bottom-right `b`, inner top-left `c`, inner bottom-right `d`
static void bevel(CGRect r, int a, int b, int c, int d) {
    r = CGRectIntegral(r); const CGFloat x = r.origin.x, y = r.origin.y, w = r.size.width, h = r.size.height;
    hline(x, y, w - 1, a); vline(x, y, h - 1, a); hline(x, y + h - 1, w, b); vline(x + w - 1, y, h, b);
    hline(x + 1, y + 1, w - 3, c); vline(x + 1, y + 1, h - 3, c); hline(x + 1, y + h - 2, w - 2, d); vline(x + w - 2, y + 1, h - 2, d);
}
static void raised(CGRect r, int face = kFace) { [rgb(face) setFill]; NSRectFill(CGRectIntegral(r)); bevel(r, kHi, kBlack, kLight, kShadow); }
static void sunken(CGRect r, int fill = kField) { [rgb(fill) setFill]; NSRectFill(CGRectIntegral(r)); bevel(r, kShadow, kHi, kBlack, kLight); }
// an etched frame (a group box's line): dark grey, a white line inside it
static void etched(CGRect r) {
    r = CGRectIntegral(r); [rgb(kShadow) setStroke]; NSBezierPath *a = [NSBezierPath bezierPathWithRect:CGRectMake(r.origin.x + 0.5, r.origin.y + 0.5, r.size.width - 2, r.size.height - 2)]; a.lineWidth = 1; [a stroke];
    [rgb(kHi) setStroke]; NSBezierPath *b = [NSBezierPath bezierPathWithRect:CGRectMake(r.origin.x + 1.5, r.origin.y + 1.5, r.size.width - 2, r.size.height - 2)]; b.lineWidth = 1; [b stroke];
}
// a tick, drawn (a checkbox's): in the box `b`
static void tick(CGRect b, NSColor *c) {
    NSBezierPath *t = [NSBezierPath bezierPath]; const CGFloat x = b.origin.x, y = b.origin.y, w = b.size.width;
    [t moveToPoint:NSMakePoint(x + w * 0.22, y + w * 0.5)]; [t lineToPoint:NSMakePoint(x + w * 0.42, y + w * 0.72)]; [t lineToPoint:NSMakePoint(x + w * 0.8, y + w * 0.26)];
    t.lineWidth = 2.4; t.lineCapStyle = NSLineCapStyleSquare; [c setStroke]; [t stroke];
}
// a stepper's ◀ or ▶, drawn (no letter for the word sweep to weigh): its tip at `tip`, pointing left (dir -1) or right (1)
static void arrowMark(CGPoint tip, int dir, NSColor *c) {
    const CGFloat back = tip.x - 6 * dir; NSBezierPath *t = [NSBezierPath bezierPath];
    inkDrew(dir < 0 ? @"\u25c0" : @"\u25b6", CGRectMake(std::min(tip.x, back) - 1, tip.y - 9, 8, 18));   // a word drawn over it is caught
    [t moveToPoint:NSMakePoint(tip.x, tip.y)]; [t lineToPoint:NSMakePoint(back, tip.y - 5)]; [t lineToPoint:NSMakePoint(back, tip.y + 5)]; [t closePath]; [c setFill]; [t fill];
}
// the ▶ that marks what is chosen: drawn, not typed, at the left of the block, so the words keep their whole width
static void chosenMark(CGRect r, NSColor *c) {
    const CGFloat h = std::min<CGFloat>(9, r.size.height - 8), x = r.origin.x + 5, y = CGRectGetMidY(r);      // ends by x + 13
    NSBezierPath *t = [NSBezierPath bezierPath]; [t moveToPoint:NSMakePoint(x, y - h / 2)]; [t lineToPoint:NSMakePoint(x + h * 0.85, y)]; [t lineToPoint:NSMakePoint(x, y + h / 2)]; [t closePath]; [c setFill]; [t fill];
}
// the window's little icon, 22 x 22 at (x, y): a chip with its legs, on white
static void chipIcon(CGFloat x, CGFloat y) {
    [rgb(kHi) setFill]; NSRectFill(CGRectMake(x, y, 22, 22)); [rgb(kBlack) setFill];
    NSRectFill(CGRectMake(x + 3, y + 4, 16, 14)); [rgb(kDesk) setFill]; NSRectFill(CGRectMake(x + 5, y + 6, 12, 10));
    for (int k = 0; k < 3; k++) { [rgb(kBlack) setFill]; NSRectFill(CGRectMake(x + 6 + k * 4, y + 1, 2, 3)); NSRectFill(CGRectMake(x + 6 + k * 4, y + 18, 2, 3)); }
}
}  // namespace w95
