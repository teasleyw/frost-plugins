// FROST CHIP's LEAD DESK (au/ChipDesk.h says why it exists). Dressed as a Windows 95 window (owner, 2026-11-30: "make the
// window look like windows 95"): a navy title bar, grey faces with the two-step bevel, sunken white fields, navy selection
// with white words, checkboxes, Microsoft Sans Serif, the teal desktop behind the icons. Inside it: a row of icons down the side (the sound browsers, and doors to the chip's older screens: THE CLOUD, 3D HANDS,
// DRUMS) beside a little Windows 95 PC whose screen shows a Frutiger Aero world (desk_picture.h: the glass ice castle,
// bubbles and a light ribbon that move with the sound; owner, 2026-11-30, "add some frutiger aero type aesthetics"),
// PREV / CRAFT / NEXT / CHAOS under it, the FX rack of six places below, tabs over a green-screen scope in the middle
// (SAMPLER, OSC, FX, TEXTURE, CHORDS, WATERFALL), MASTER / EQ / TAPE / FILTER on the right, and keys you can play across
// the bottom, lit by every note sounding (the chord's, the waterfall's).
// Every word is 13 pt or more (FrostSuite/kit/view_ink.h: line() never shrinks below it and counts what still does not
// fit; the overlap sweep runs every draw). He is colour-blind: a chosen block is the DARK (navy) one with white words and a
// drawn ▶ at its left against grey ones with black words, a switch is a checkbox with a drawn tick, the open tab stands
// taller with a ▶, a lit key is the dark one with a dot -- never told by hue.
#import "ChipDesk.h"
#include "../../FrostSuite/kit/view_ink.h"
#include "win95.h"                                             // the palette and chrome, shared with ChipView.mm
#include "../src/slots.h"
#include "../src/craft.hpp"
#include "../src/craft_measure.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include <dlfcn.h>
#include <memory>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <random>
#include <string>

static const CGFloat DW = 1386, DH = 774;
using namespace w95;
// the palette and the Windows 95 chrome (bevels, raised, sunken, checkbox tick, arrows): au/win95.h

// the six tabs and the seven icons
enum { tSampler = 0, tOsc, tFx, tTexture, tChords, tFall, kTabs };
static const char *kTabNames[kTabs] = {"SAMPLER", "OSC", "FX", "TEXTURE", "CHORDS", "WATERFALL"};
// THE CLOUD, 3D HANDS and DRUMS are doors to the chip's older screens (every older sound, the 3D land, the drum kit); the
// desk's own tabs already hold the effects, textures and chords, so no icon repeats one
enum { iPresets = 0, iShots, iCloud, iHands, iDrums, iSave, iHistory, kIcons };
static const char *kIconNames[kIcons] = {"PRESETS", "ONE-SHOTS", "THE CLOUD", "3D HANDS", "DRUMS", "SAVE", "HISTORY"};
static const int kIconDoor[kIcons][2] = {{-1, 0}, {-1, 0}, {0, 0}, {1, 1}, {2, 0}, {-1, 0}, {-1, 0}};   // the window's menu, hands
enum { bNone = 0, bPresets, bShots, bHistory };          // what the big middle panel is browsing (none = the tabs)

// the pages of sounds in the PRESETS browser: each a list of groups, a heading over each
struct DeskPage { const char *name; int groups[4]; };
static const DeskPage kDeskPages[] = {
    {"FROST LEAD", {cgLeadLead, cgLeadKeys, cgLeadPads, -1}}, {"MY SOUNDS", {-1, -1, -1, -1}}, {"ADVENTURE", {cgInstrument, cgEffect, -1, -1}},
    {"SONG LAYERS", {cgLayer, -1, -1, -1}}, {"CASTLE", {cgCastleLead, cgCastleKeys, cgCastleLow, -1}}, {"CASTLE FX", {cgCastleEffect, -1, -1, -1}},
    {"GENESIS", {cgGenLead, cgGenKeys, cgGenLow, -1}}, {"GAME BOY", {cgGbLead, cgGbKeys, cgGbLow, -1}}, {"JUNGLE", {cgJungleLead, cgJungleKeys, cgJungleLow, -1}},
};
enum { kDeskPageCount = sizeof kDeskPages / sizeof *kDeskPages, kMinePage = 1 };
static const char *groupHead(int g) {
    switch (g) {
        case cgLeadLead: case cgCastleLead: case cgGenLead: case cgGbLead: case cgJungleLead: return "LEADS";
        case cgLeadKeys: case cgCastleKeys: case cgGenKeys: case cgGbKeys: return "KEYS + CHORDS";
        case cgLeadPads: return "PADS + WATERFALLS";
        case cgJungleKeys: return "PADS + KEYS";
        case cgCastleLow: case cgGenLow: case cgGbLow: case cgJungleLow: return "BASS + DRUMS";
        case cgInstrument: return "INSTRUMENTS";
        case cgEffect: case cgCastleEffect: return "SOUND EFFECTS";
        case cgLayer: return "SONG LAYERS";
    }
    return "";
}
static int deskPageOf(int preset) {
    if (preset < 0 || preset >= kNumChipPresets) return 0;
    for (int pg = 0; pg < kDeskPageCount; pg++) for (int g : kDeskPages[pg].groups) if (g >= 0 && g == kChipPresets[preset].group) return pg;
    return 0;
}

// what a press can land on: the desk is drawn and its hit list made in the same pass
enum { hBar = 1, hBlock, hStep, hTab, hIcon, hCraft, hChaos, hPrev, hPresetStep, hPreset, hPage, hShot, hSlotFor, hHistory, hMine, hDoor,
       hOct, hClose, hReveal, hSlot, hAudition, hKeys, hNext, hPlace };
struct Hot { CGRect r; int kind, a, b; NSString *name; };

// a saved snapshot of every control: the history, PREV
struct Snap { std::string name; std::vector<float> v; };
// what the desk remembers for one plugin while the plugin lives: closing the window and opening it again (FL makes a new
// window each time) keeps the history, where PREV is in it, the open tab and the PRESETS page. ChipView.mm forgets it
// when the plugin goes (chipDeskAUGone).
struct DeskMemory { std::vector<Snap> hist; int histAt = -1, crafts = 0, tab = 0, page = 0; };
static std::map<void *, DeskMemory> &deskMemory() { static std::map<void *, DeskMemory> m; return m; }
void chipDeskAUGone(void *au) { deskMemory().erase(au); }

// the six units of the FX RACK, in their numbers' order (src/chip_params.h kcRack1: 0 COMP .. 5 WIDE). `c`, `d`: a second
// row of controls (the FX tab draws every one; the rack on the left draws `a` and `b`)
struct RackUnit { int on; const char *name; int a; const char *la; int b; const char *lb; int c; const char *lc; int d; const char *ld; };
static const RackUnit kRack[kRackUnits] = {
    {kcFxComp, "COMP", kcFxCompSqueeze, "SQUEEZE", -1, "", -1, "", -1, ""},
    {kcFxChorus, "CHORUS", kcFxChorusMix, "MIX", kcFxChorusDepth, "DEPTH", -1, "", -1, ""},
    {kcFxPhaser, "PHASER", kcFxPhaserRate, "RATE", kcFxPhaserDepth, "DEPTH", -1, "", -1, ""},
    {kcFxDelay, "DELAY", kcFxDelayMix, "MIX", kcFxDelayTime, "TIME", kcFxDelayFeedback, "FEEDBACK", kcFxDelayPing, "PING PONG"},
    {kcFxReverb, "REVERB", kcFxReverbMix, "MIX", kcFxReverbRoom, "ROOM", -1, "", -1, ""},
    {kcFxWide, "WIDE", kcFxWideWidth, "WIDTH", -1, "", -1, "", -1, ""}};

// ---------------------------------------------------------------- the picture: a Windows 95 PC showing a Frutiger Aero
// world (au/desk_picture.h); the view writes the words on its screen
#include "desk_picture.h"

// ---------------------------------------------------------------- the view
@interface DESK_CLASS : NSView <ChipDeskView> {
    __weak id<ChipDeskHost> _host;
    BOOL _gone;
    std::vector<Hot> _hots;
    int _tab, _browse, _icon, _page, _forSlot, _oct, _keyHeld, _drag, _dragKind;
    CGRect _dragR; CGFloat _lastX;
    ChipScope _scope; ChipLeadInfo _lead; ChipSlotInfo _slot[2];
    uint32_t _px[aero::PW * aero::PH]; double _t;
    std::vector<Snap> _hist; int _histAt;
    std::vector<std::pair<std::string, std::string>> _mine;   // MY SOUNDS: name, file
    std::mt19937 _rng; int _crafts;
    int _dropSlot;                                            // a sound being dragged over a slot: which (-1 none)
    int _playSerial, _playNote;                               // the newest "play it once it is loaded" (an older one gives way); its key (-1: the sound's own)
    NSString *_flash; double _flashUntil;                     // a line said for a moment (SAVED ..., NOTHING BEFORE THIS)
    void *_key;                                               // the plugin (deskMemory)
    int _plant;                                               // tools/au_check.mm's control: 1 = the PRESETS columns too narrow
}
- (void)setHost:(id<ChipDeskHost>)h;
FROST_INK_SWEEP_ASKS
@end

NSView<ChipDeskView> *chipMakeDesk(NSRect frame, id<ChipDeskHost> host) {
    DESK_CLASS *d = [[DESK_CLASS alloc] initWithFrame:frame]; [d setHost:host]; return d;
}

static NSString *soundsDir() {
    if (const char *e = getenv("FROSTCHIP_SOUNDS_DIR")) return @(e);                    // tools/au_check.mm: never his own folder
    NSString *music = NSSearchPathForDirectoriesInDomains(NSMusicDirectory, NSUserDomainMask, YES).firstObject ?: [NSHomeDirectory() stringByAppendingPathComponent:@"Music"];
    return [[music stringByAppendingPathComponent:@"Frost Chip"] stringByAppendingPathComponent:@"Sounds"];
}

@implementation DESK_CLASS
FROST_INK_SWEEP_ANSWERS

- (void)setHost:(id<ChipDeskHost>)h {
    _host = h; _tab = tSampler; _browse = bNone; _icon = -1; _oct = 3; _keyHeld = -1; _drag = -1; _forSlot = 0; _dropSlot = -1; _histAt = -1; _playNote = -1;
    if (const char *e = getenv("FROSTCHIP_CRAFT_SEED")) _rng.seed((unsigned)atol(e));          // tools/au_check.mm: the same crafts every run
    else _rng.seed((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
    memset(&_scope, 0, sizeof _scope); memset(&_lead, 0, sizeof _lead); memset(_slot, 0, sizeof _slot);
    _page = deskPageOf([h presentPreset]);
    _key = [h unitKey];
    auto m = deskMemory().find(_key);                          // the window was open before on this plugin: as it was left
    if (_key && m != deskMemory().end()) { _hist = m->second.hist; _histAt = m->second.histAt; _crafts = m->second.crafts; _tab = m->second.tab; _page = m->second.page; }
    [self registerForDraggedTypes:@[NSPasteboardTypeFileURL, @"NSFilenamesPboardType"]];
    [self readMine];
}
- (void)keep { if (!_gone && _key) { DeskMemory &m = deskMemory()[_key]; m.hist = _hist; m.histAt = _histAt; m.crafts = _crafts; m.tab = _tab; m.page = _page; } }
- (void)dealloc { [self keep]; }
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (void)hostGone { _gone = YES; if (_keyHeld >= 0) _keyHeld = -1; deskMemory().erase(_key); }
- (float)get:(int)p { return _gone ? kChipParams[p].def : [_host get:p]; }
- (void)tick {
    if (_gone || self.hidden) return;
    _t += 1.0 / 12;
    [_host getProperty:kChipProperty_Scope element:0 data:&_scope size:sizeof _scope];
    [_host getProperty:kChipProperty_Lead element:0 data:&_lead size:sizeof _lead];
    for (int s = 0; s < 2; s++) { ChipSlotInfo i; memset(&i, 0, sizeof i); if ([_host getProperty:kChipProperty_SlotInfo element:s data:&i size:sizeof i]) _slot[s] = i; }
    [self setNeedsDisplay:YES];
}

// ---------------------------------------------------------------- small drawing pieces
// a shadow under big lettering: the same words a step down and right, which the overlap sweep would count as words drawn
// on words, so it is drawn outside the sweep
static void shadowLine(NSString *s, CGPoint p, NSFont *f, NSColor *c, CGFloat w) { const bool was = gInkPass; gInkPass = false; line(s, p, f, c, w, 0); gInkPass = was; }
// a name somebody chose (a dropped file, a saved sound, a history line holding one) cut to `w` with "…" so it never runs
// out of its block. A factory sound's name is never cut this way: it goes to line() whole, so the word sweep counts it
// if it does not fit (tools/au_check.mm draws every PRESETS page).
static bool isFactoryName(NSString *s) { for (int i = 0; i < kNumChipPresets; i++) if ([s isEqualToString:@(kChipPresets[i].name)]) return true; return false; }
static NSString *fitName(NSString *s, NSFont *f, CGFloat w) {
    if (isFactoryName(s)) return s;
    NSDictionary *a = @{NSFontAttributeName: f}; if ([s sizeWithAttributes:a].width <= w) return s;
    NSString *t = s; while (t.length > 1 && [[t stringByAppendingString:@"\u2026"] sizeWithAttributes:a].width > w) t = [t substringToIndex:t.length - 1];
    return [[t stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]] stringByAppendingString:@"\u2026"];
}
- (void)hot:(CGRect)r kind:(int)k a:(int)a b:(int)b name:(NSString *)n { _hots.push_back({r, k, a, b, n}); }
// a raised Windows 95 face, its name in bold over an etched line across its top (nil: no name)
static void panel(CGRect r, NSString *title) {
    raised(r);
    if (title) { line(title, CGPointMake(r.origin.x + 10, r.origin.y + 13), uiFont(14, true), rgb(kInk), r.size.width - 20, -1);
        hline(r.origin.x + 4, r.origin.y + 25, r.size.width - 8, kShadow); hline(r.origin.x + 4, r.origin.y + 26, r.size.width - 8, kHi); }
}
// a block that is chosen or not: chosen = pushed in, navy, white words and a ▶ (a list's selection); not = a raised grey
// button with black words
- (void)block:(CGRect)r text:(NSString *)t on:(BOOL)on kind:(int)k a:(int)a b:(int)b name:(NSString *)n {
    if (on) { sunken(r, kNavy); chosenMark(r, rgb(kOnText)); } else raised(r);
    line(t, CGPointMake(CGRectGetMidX(r) + 5, CGRectGetMidY(r)), on ? B13() : R13(), on ? rgb(kOnText) : rgb(kInk), r.size.width - 20, 0);   // the words start past the ▶
    if (k) [self hot:r kind:k a:a b:b name:n];
}
- (void)button:(CGRect)r text:(NSString *)t kind:(int)k a:(int)a b:(int)b name:(NSString *)n {      // a door / an action: a raised button
    raised(r);
    line(t, CGPointMake(CGRectGetMidX(r), CGRectGetMidY(r)), B13(), rgb(kInk), r.size.width - 8, 0);
    if (k) [self hot:r kind:k a:a b:b name:n];
}
static float normOf(int p, float v) {
    const ChipParamSpec &s = kChipParams[p]; float n = (v - s.min) / (s.max - s.min);
    if (!strcmp(s.unit, "ms")) return std::sqrt(std::max(0.0f, n));
    if (!strcmp(s.unit, "Hz") && s.min > 0) return std::log(v / s.min) / std::log(s.max / s.min);
    return n;
}
static float valueOf(int p, float n) {
    const ChipParamSpec &s = kChipParams[p]; n = std::max(0.0f, std::min(1.0f, n));
    if (!strcmp(s.unit, "ms")) return s.min + (s.max - s.min) * n * n;
    if (!strcmp(s.unit, "Hz") && s.min > 0) return s.min * std::pow(s.max / s.min, n);
    return s.min + (s.max - s.min) * n;
}
static NSString *valText(int p, float v) {
    const ChipParamSpec &s = kChipParams[p]; const char *u = s.unit;
    if (s.kind == ckChoice) { int i = std::max(0, std::min((int)s.max, (int)std::lround(v))); return (p == kcSmpA || p == kcSmpB) ? @(chipSlotName(i)) : @(s.choices[i]); }
    if (s.kind == ckToggle) return v >= 0.5f ? @"ON" : @"OFF";
    if (!strcmp(u, "ms")) return v >= 1000 ? [NSString stringWithFormat:@"%.2f s", v / 1000] : [NSString stringWithFormat:@"%.0f ms", v];
    if (!strcmp(u, "Hz")) return v >= 1000 ? [NSString stringWithFormat:@"%.1f kHz", v / 1000] : [NSString stringWithFormat:@"%.0f Hz", v];
    if (!strcmp(u, "dB")) return std::fabs(v) < 0.05f ? @"0 dB" : [NSString stringWithFormat:@"%+.1f dB", v];
    if (!strcmp(u, "st")) return [NSString stringWithFormat:@"%+d st", (int)std::lround(v)];
    if (!strcmp(u, "oct")) return [NSString stringWithFormat:@"%+d", (int)std::lround(v)];
    if (!strcmp(u, "%")) return [NSString stringWithFormat:@"%d%%", (int)std::lround(v)];
    return [NSString stringWithFormat:@"%d", (int)std::lround(v)];
}
// a bar: its name and value on a line, a trackbar under them -- a sunken channel and a raised thumb (drag, double-click =
// as it came, Shift = fine, scroll)
- (void)bar:(CGRect)r param:(int)p label:(NSString *)label dim:(BOOL)dim {
    const float v = [self get:p], n = normOf(p, v); const CGFloat a = dim ? 0.45 : 1;
    NSString *vt = valText(p, v); const CGFloat vw = std::min<CGFloat>(r.size.width * 0.5, [vt sizeWithAttributes:@{NSFontAttributeName: R13()}].width + 1);
    line(label, CGPointMake(r.origin.x, r.origin.y + 8), B13(), rgb(kInk, a), r.size.width - vw - 8, -1);         // the name gets what the value leaves
    line(vt, CGPointMake(CGRectGetMaxX(r), r.origin.y + 8), R13(), rgb(_drag == p ? kNavy : kDim, a), r.size.width * 0.5, 1);
    CGRect ch = CGRectMake(r.origin.x, r.origin.y + 21, r.size.width, 7); sunken(ch, dim ? kFace : kField);
    const BOOL bi = kChipParams[p].min < 0; const CGFloat from = bi ? 0.5 : 0, lo = std::min<CGFloat>(from, n), hi = std::max<CGFloat>(from, n), span = ch.size.width - 4;
    [rgb(kNavy, dim ? 0.35 : 1) setFill]; NSRectFill(CGRectMake(ch.origin.x + 2 + lo * span, ch.origin.y + 2, (hi - lo) * span, 3));
    CGRect th = CGRectMake(std::round(ch.origin.x + 2 + n * span - 5), r.origin.y + 17, 10, 15); raised(th);
    if (dim) { [rgb(kFace, 0.5) setFill]; NSRectFillUsingOperation(th, NSCompositingOperationSourceOver); }
    [self hot:CGRectMake(r.origin.x, r.origin.y, r.size.width, 32) kind:hBar a:p b:0 name:[NSString stringWithFormat:@"bar:%d", p]];
}
// a checkbox: a sunken white box, ticked when on, and its name
static void checkbox(CGRect r, BOOL on, NSString *label) {
    CGRect b = CGRectMake(r.origin.x, CGRectGetMidY(r) - 7, 14, 14); sunken(b);
    if (on) tick(b, rgb(kBlack));
    line(label, CGPointMake(r.origin.x + 21, CGRectGetMidY(r)), B13(), rgb(kInk), r.size.width - 22, -1);
}
- (void)lever:(CGRect)r param:(int)p label:(NSString *)label {
    const BOOL on = [self get:p] >= 0.5f;
    checkbox(r, on, label);
    [self hot:r kind:hBlock a:p b:on ? 0 : 1 name:[NSString stringWithFormat:@"lever:%d", p]];
}
// ◀ value ▶: a sunken white field between two raised arrow buttons; the left half steps down, the right half up
static void spinBox(CGRect r, NSString *t) {
    sunken(r);
    CGRect lb = CGRectMake(r.origin.x + 2, r.origin.y + 2, 17, r.size.height - 4), rb = CGRectMake(CGRectGetMaxX(r) - 19, r.origin.y + 2, 17, r.size.height - 4);
    raised(lb); raised(rb);
    arrowMark(CGPointMake(lb.origin.x + 5, CGRectGetMidY(lb)), -1, rgb(kBlack)); arrowMark(CGPointMake(CGRectGetMaxX(rb) - 5, CGRectGetMidY(rb)), 1, rgb(kBlack));
    line(t, CGPointMake(CGRectGetMidX(r), CGRectGetMidY(r)), B13(), rgb(kInk), r.size.width - 42, 0);   // clear of both arrows
}
- (void)stepper:(CGRect)r param:(int)p text:(NSString *)t {
    spinBox(r, t ?: valText(p, [self get:p]));
    [self hot:CGRectMake(r.origin.x, r.origin.y, r.size.width / 2, r.size.height) kind:hStep a:p b:-1 name:[NSString stringWithFormat:@"step-:%d", p]];
    [self hot:CGRectMake(CGRectGetMidX(r), r.origin.y, r.size.width / 2, r.size.height) kind:hStep a:p b:1 name:[NSString stringWithFormat:@"step+:%d", p]];
}
// a row of choices for one control: each a block, the chosen one navy with a ▶
- (void)choices:(CGRect)r param:(int)p from:(int)lo to:(int)hi cols:(int)cols names:(const char *const *)names {
    const int cur = (int)std::lround([self get:p]), n = hi - lo + 1, rowsN = (n + cols - 1) / cols;
    const CGFloat gap = 6, w = (r.size.width - gap * (cols - 1)) / cols, h = (r.size.height - gap * (rowsN - 1)) / rowsN;
    for (int i = 0; i < n; i++) { const int v = lo + i; CGRect q = CGRectMake(r.origin.x + (i % cols) * (w + gap), r.origin.y + (i / cols) * (h + gap), w, h);
        [self block:q text:@(names ? names[i] : kChipParams[p].choices[v]) on:cur == v kind:hBlock a:p b:v name:[NSString stringWithFormat:@"choice:%d:%d", p, v]]; }
}

// ---------------------------------------------------------------- the whole desk
- (void)drawRect:(NSRect)dirty {
    inkBeginPass(); _hots.clear();
    raised(self.bounds);                                                // the window's own frame
    sunken(CGRectMake(8, 46, 108, 416), kDesk);                         // the desktop the icons stand on
    [self drawTitle];
    [self drawIcons];
    [self drawPicture];
    [self drawPresetStrip];
    [self drawRack];
    if (_browse == bNone) { [self drawTabs]; [self drawScope]; [self drawTab]; } else [self drawBrowser];
    [self drawFader];
    [self drawMaster];
    [self drawKeys];
    if (_dropSlot >= 0) [self drawDropOver];
    inkEndPass();
    [self keep];
}
// the title bar: navy into blue, the window's little icon, its name in bold white
- (void)drawTitle {
    CGRect bar = CGRectMake(4, 4, DW - 8, 34);
    [rgb(kNavy) setFill]; NSRectFill(bar);                                // 95's title bar is one navy (the gradient came with 98)
    chipIcon(12, 10);                                                    // the window's icon: a chip with its legs
    line(@"FROST CHIP - LEAD DESK", CGPointMake(44, CGRectGetMidY(bar)), uiFont(18, true), rgb(kHi), 420, -1);
    if (_flash && _t < _flashUntil) line(_flash, CGPointMake(DW - 18, CGRectGetMidY(bar)), B13(), rgb(kHi), 520, 1);
    else line(@"OLD GAME CONSOLE SOUND CHIP", CGPointMake(DW - 18, CGRectGetMidY(bar)), R13(), rgb(kHi), 520, 1);
}
// the icons down the side, on the teal desktop: a little picture drawn white with a black drop, its name in white under
// it; the open one's name on navy with a ▶
- (void)drawIcons {
    for (int i = 0; i < kIcons; i++) {
        CGRect q = CGRectMake(12, 52 + i * 58, 100, 54); const BOOL on = i == _icon; const CGFloat cx = CGRectGetMidX(q), cy = q.origin.y + 17;
        for (int pass = 0; pass < 2; pass++) {                              // the black drop a step down-right, then the white picture
            NSColor *ink = rgb(pass ? kHi : kBlack); [ink setFill]; [ink setStroke];
            NSAffineTransform *tr = [NSAffineTransform transform]; [tr translateXBy:pass ? 0 : 1.5 yBy:pass ? 0 : 1.5]; [NSGraphicsContext saveGraphicsState]; [tr concat];
            switch (i) {
                case iPresets: for (int k = 0; k < 3; k++) { NSRectFill(CGRectMake(cx - 14 + k * 4, cy - 10 + k * 4, 20, 2)); NSRectFill(CGRectMake(cx - 14 + k * 4, cy - 10 + k * 4, 2, 10)); } break;   // stacked cards
                case iShots: { NSBezierPath *b = [NSBezierPath bezierPath]; for (int k = 0; k <= 28; k++) { CGFloat x = cx - 14 + k, y = cy + std::sin(k * 0.6) * 9 * std::exp(-k / 14.0); if (!k) [b moveToPoint:NSMakePoint(x, y)]; else [b lineToPoint:NSMakePoint(x, y)]; } b.lineWidth = 2; [b stroke]; } break;
                case iCloud: for (int k = 0; k < 3; k++) [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 17 + k * 10, cy - (k == 1 ? 11 : 5), k == 1 ? 16 : 14, k == 1 ? 16 : 12)] fill];   // a cloud
                    NSRectFill(CGRectMake(cx - 15, cy + 3, 30, 4)); break;
                case iHands: NSRectFill(CGRectMake(cx - 8, cy - 1, 16, 11)); for (int k = 0; k < 4; k++) NSRectFill(CGRectMake(cx - 8 + k * 4.4, cy - 11 + (k == 0 || k == 3 ? 3 : 0), 3, 11));   // a hand
                    NSRectFill(CGRectMake(cx + 8, cy - 2, 6, 3)); break;
                case iDrums: { NSBezierPath *b = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 13, cy - 9, 26, 8)]; b.lineWidth = 2; [b stroke];   // a drum and its sticks
                    NSRectFill(CGRectMake(cx - 13, cy - 5, 2, 13)); NSRectFill(CGRectMake(cx + 11, cy - 5, 2, 13)); NSRectFill(CGRectMake(cx - 13, cy + 7, 26, 2));
                    NSBezierPath *st = [NSBezierPath bezierPath]; [st moveToPoint:NSMakePoint(cx - 4, cy - 7)]; [st lineToPoint:NSMakePoint(cx - 14, cy - 15)]; [st moveToPoint:NSMakePoint(cx + 4, cy - 7)]; [st lineToPoint:NSMakePoint(cx + 14, cy - 15)]; st.lineWidth = 2; [st stroke]; } break;
                case iSave: NSRectFill(CGRectMake(cx - 10, cy - 10, 20, 20)); if (pass) { [rgb(kDesk) setFill]; NSRectFill(CGRectMake(cx - 6, cy - 10, 12, 7)); NSRectFill(CGRectMake(cx - 6, cy + 2, 12, 6)); } break;   // a floppy disk
                case iHistory: { NSBezierPath *b = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 10, cy - 10, 20, 20)]; b.lineWidth = 2; [b stroke]; NSRectFill(CGRectMake(cx - 1, cy - 7, 2, 8)); NSRectFill(CGRectMake(cx - 1, cy - 1, 7, 2)); } break;   // a clock
            }
            [NSGraphicsContext restoreGraphicsState];
        }
        NSString *nm = @(kIconNames[i]); const CGFloat tw = std::min<CGFloat>(q.size.width, [nm sizeWithAttributes:@{NSFontAttributeName: B13()}].width + (on ? 22 : 8));
        CGRect lab = CGRectMake(cx - tw / 2, q.origin.y + 34, tw, 19);
        if (on) { [rgb(kNavy) setFill]; NSRectFill(lab); chosenMark(CGRectMake(lab.origin.x - 2, lab.origin.y, 16, lab.size.height), rgb(kHi)); }
        line(nm, CGPointMake(cx + (on ? 7 : 0), CGRectGetMidY(lab)), B13(), rgb(kHi), q.size.width - (on ? 20 : 6), 0);
        if (kIconDoor[i][0] >= 0) [self hot:q kind:hDoor a:kIconDoor[i][0] b:kIconDoor[i][1] name:[NSString stringWithFormat:@"door:%s", kIconNames[i]]];
        else [self hot:q kind:hIcon a:i b:0 name:[NSString stringWithFormat:@"icon:%s", kIconNames[i]]];
    }
}
- (double)level { double s = 0; for (int i = kChipScopeN - 2048; i < kChipScopeN; i++) s += _scope.samples[i] * _scope.samples[i]; return std::sqrt(s / 2048); }
- (void)drawPicture {
    CGRect r = CGRectMake(120, 52, 354, 406);
    float wave[80]; double pk = 1e-4; for (int i = 0; i < 80; i++) { wave[i] = _scope.samples[kChipScopeN - 640 + i * 8]; pk = std::max(pk, (double)std::fabs(wave[i])); }
    for (float &w : wave) w = (float)(w / pk);
    aero::frame(_px, wave, [self level], _t);
    CGContextRef g = NSGraphicsContext.currentContext.CGContext;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef dp = CGDataProviderCreateWithData(nullptr, _px, sizeof _px, nullptr);
    CGImageRef img = CGImageCreate(aero::PW, aero::PH, 8, 32, aero::PW * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, dp, nullptr, false, kCGRenderingIntentDefault);
    CGContextSaveGState(g); CGContextSetInterpolationQuality(g, kCGInterpolationNone);
    CGContextTranslateCTM(g, 0, CGRectGetMaxY(r) + r.origin.y); CGContextScaleCTM(g, 1, -1); CGContextDrawImage(g, r, img);
    CGContextRestoreGState(g); CGImageRelease(img); CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
    bevel(CGRectInset(r, -2, -2), kShadow, kHi, kBlack, kLight);       // set into the window like a picture box
    // the words on the little screen: the icons' names on the desktop's teal (as 95 draws them over a wallpaper), Start,
    // the FROST CHIP task, the clock
    for (int k = 0; k < aero::kWords; k++) {
        const aero::Word w = aero::wordAt(k); NSFont *f = w.bold ? B13() : R13();
        NSString *s = k == aero::kWords - 1 ? [self clock] : @(w.text);
        const CGFloat x0 = r.origin.x + w.x0 * 2, x1 = r.origin.x + w.x1 * 2, cy = r.origin.y + w.y * 2;
        if (w.box) { const CGFloat tw = std::min(x1 - x0, [s sizeWithAttributes:@{NSFontAttributeName: f}].width); [rgb(kDesk) setFill];
                     NSRectFill(CGRectMake((x0 + x1 - tw) / 2 - 3, cy - 9, tw + 6, 18)); }
        line(s, CGPointMake(w.align < 0 ? x0 : (x0 + x1) / 2, cy), f, rgb(w.box ? kHi : kInk), x1 - x0, w.align);
    }
    // CRAFT: a new sound from the parts (the window's default button: a black ring round the raised one); PREV / NEXT:
    // back and forward through what you have had; CHAOS: anything goes
    CGRect craft = CGRectMake(r.origin.x + 52, r.origin.y + 296, 250, 52);
    [rgb(kBlack) setFill]; NSRectFill(craft); raised(CGRectInset(craft, 1, 1));
    line(@"CRAFT", CGPointMake(CGRectGetMidX(craft), CGRectGetMidY(craft)), uiFont(28, true), rgb(kInk), 230, 0);
    [self hot:craft kind:hCraft a:0 b:0 name:@"craft"];
    [self button:CGRectMake(r.origin.x + 12, r.origin.y + 358, 108, 34) text:@"\xe2\x97\x80 PREV" kind:hPrev a:0 b:0 name:@"prev"];
    [self button:CGRectMake(CGRectGetMaxX(r) - 120, r.origin.y + 358, 108, 34) text:@"CHAOS" kind:hChaos a:0 b:0 name:@"chaos"];
    [self button:CGRectMake(r.origin.x + 128, r.origin.y + 358, 98, 34) text:@"NEXT \xe2\x96\xb6" kind:hNext a:0 b:0 name:@"next"];
}
- (NSString *)clock {                                                    // the little screen's clock: this Mac's time, as 95 shows it
    static NSDateFormatter *df; if (!df) { df = [NSDateFormatter new]; df.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"]; df.dateFormat = @"h:mm a"; }
    return [[df stringFromDate:[NSDate date]] uppercaseString];
}
- (NSString *)soundName {
    const int cur = [_host presentPreset];
    if (_histAt >= 0 && _histAt < (int)_hist.size() && _hist[_histAt].name.size()) return @(_hist[_histAt].name.c_str());
    return cur >= 0 && cur < kNumChipPresets ? @(kChipPresets[cur].name) : @"YOUR OWN SOUND";
}
- (void)drawPresetStrip {
    CGRect r = CGRectMake(12, 468, 462, 36); panel(r, nil);
    [self button:CGRectMake(r.origin.x + 6, r.origin.y + 5, 40, 26) text:@"\xe2\x97\x80" kind:hPresetStep a:-1 b:0 name:@"preset-"];
    [self button:CGRectMake(CGRectGetMaxX(r) - 46, r.origin.y + 5, 40, 26) text:@"\xe2\x96\xb6" kind:hPresetStep a:1 b:0 name:@"preset+"];
    CGRect nm = CGRectMake(r.origin.x + 54, r.origin.y + 4, r.size.width - 108, 28); sunken(nm);
    line(fitName([self soundName], uiFont(16, true), nm.size.width - 10), CGPointMake(CGRectGetMidX(nm), CGRectGetMidY(nm)), uiFont(16, true), rgb(kInk), nm.size.width - 8, 0);
    [self hot:nm kind:hIcon a:iPresets b:0 name:@"sound-name"];
}
// the FX RACK: six places, the sound going through them in their numbers' order (the FX tab changes which unit stands in
// which place); each unit switched on and off on its own
- (void)drawRack {
    CGRect r = CGRectMake(12, 512, 462, 250); panel(r, @"FX RACK");
    [self lever:CGRectMake(r.origin.x + 150, r.origin.y + 3, 138, 20) param:kcFxLock label:@"LOCK"];
    [self lever:CGRectMake(r.origin.x + 300, r.origin.y + 3, 156, 20) param:kcFxBypass label:@"BYPASS"];
    const BOOL by = [self get:kcFxBypass] >= 0.5f;
    std::vector<float> now = [self values]; int order[kRackUnits]; chipRackOrder(now.data(), order);
    for (int i = 0; i < kRackUnits; i++) {
        const RackUnit &u = kRack[order[i]]; CGRect q = CGRectMake(r.origin.x + 8 + (i % 3) * 150, r.origin.y + 30 + (i / 3) * 110, 144, 104);
        const BOOL on = [self get:u.on] >= 0.5f;
        etched(q);
        // the unit's own switch: its name in a block, navy with a ▶ when on
        [self block:CGRectMake(q.origin.x + 6, q.origin.y + 6, q.size.width - 12, 24) text:[NSString stringWithFormat:@"%d %s", i + 1, u.name] on:on kind:hBlock a:u.on b:on ? 0 : 1 name:[NSString stringWithFormat:@"unit:%s", u.name]];
        [self bar:CGRectMake(q.origin.x + 8, q.origin.y + 36, q.size.width - 16, 32) param:u.a label:@(u.la) dim:!on || by];
        if (u.b >= 0 && kChipParams[u.b].kind == ckChoice)            // DELAY's time, REVERB's room: a stepper the unit's width
            [self stepper:CGRectMake(q.origin.x + 6, q.origin.y + 74, q.size.width - 12, 24) param:u.b text:u.b == kcFxReverbRoom ? [valText(u.b, [self get:u.b]) stringByReplacingOccurrencesOfString:@" ROOM" withString:@""] : nil]; else if (u.b >= 0) [self bar:CGRectMake(q.origin.x + 8, q.origin.y + 68, q.size.width - 16, 32) param:u.b label:@(u.lb) dim:!on || by];
        else line(by ? @"BYPASSED" : (on ? @"" : @"OFF"), CGPointMake(CGRectGetMidX(q), q.origin.y + 84), R13(), rgb(kDim), q.size.width - 12, 0);
    }
}
// the tabs, as a Windows 95 property sheet's: raised, the open one standing taller with its name in bold and a ▶
- (void)drawTabs {
    CGFloat x = 486; int chars = 0; for (int i = 0; i < kTabs; i++) chars += (int)strlen(kTabNames[i]);
    const CGFloat per = (1094 - 486 - 5 * 4 - 34.0 * kTabs) / chars;
    for (int i = 0; i < kTabs; i++) {
        const CGFloat w = 34 + per * strlen(kTabNames[i]); const BOOL on = i == _tab; CGRect q = on ? CGRectMake(x - 2, 50, w + 4, 36) : CGRectMake(x, 55, w, 31); x += w + 4;
        raised(q);
        if (on) chosenMark(CGRectMake(q.origin.x + 2, q.origin.y, 20, q.size.height), rgb(kBlack));
        line(@(kTabNames[i]), CGPointMake(CGRectGetMidX(q) + 4, CGRectGetMidY(q)), on ? B13() : R13(), rgb(kInk), w - 26, 0);
        [self hot:q kind:hTab a:i b:0 name:[NSString stringWithFormat:@"tab:%s", kTabNames[i]]];
    }
}
// the scope: the newest sound as a green line on a black screen set into the window, with what is playing over it
- (void)drawScope {
    CGRect r = CGRectMake(486, 90, 608, 142);
    sunken(CGRectInset(r, -2, -2), kScopeBg);
    [rgb(kScopeGrid) setFill]; for (int k = 1; k < 8; k++) NSRectFill(CGRectMake(r.origin.x + k * r.size.width / 8, r.origin.y + 2, 1, r.size.height - 4)); NSRectFill(CGRectMake(r.origin.x + 2, CGRectGetMidY(r), r.size.width - 4, 1));
    const int N = 1200; double pk = 0.05; for (int i = kChipScopeN - N; i < kChipScopeN; i++) pk = std::max(pk, (double)std::fabs(_scope.samples[i]));
    NSBezierPath *b = [NSBezierPath bezierPath]; const CGFloat mid = CGRectGetMidY(r) + 10, amp = (r.size.height - 48) / 2;
    for (int x = 0; x < (int)r.size.width - 8; x++) { int i = kChipScopeN - N + x * N / ((int)r.size.width - 8); CGFloat y = mid - _scope.samples[i] / pk * amp; if (!x) [b moveToPoint:NSMakePoint(r.origin.x + 4 + x, y)]; else [b lineToPoint:NSMakePoint(r.origin.x + 4 + x, y)]; }
    [rgb(kScope, 0.3) setStroke]; b.lineWidth = 5; [b stroke]; [rgb(kScope) setStroke]; b.lineWidth = 1.6; [b stroke];
    line([@"NOW: " stringByAppendingString:fitName([self soundName], B13(), 340)], CGPointMake(r.origin.x + 10, r.origin.y + 13), B13(), rgb(kScope), 390, -1);
    const float bpm = _lead.tempo > 0 ? _lead.tempo : 120;
    line([NSString stringWithFormat:@"%.0f BPM", bpm], CGPointMake(CGRectGetMaxX(r) - 10, r.origin.y + 13), B13(), rgb(kScope), 180, 1);
}
- (void)drawTab {
    CGRect r = CGRectMake(486, 240, 608, 320); panel(r, nil);
    switch (_tab) {
        case tSampler: [self tabSampler:r]; break; case tOsc: [self tabOsc:r]; break; case tFx: [self tabFx:r]; break;
        case tTexture: [self tabTexture:r]; break; case tChords: [self tabChords:r]; break; case tFall: [self tabFall:r]; break;
    }
}
// ---- SAMPLER: the two slots, then the sampler's own volume shape
- (void)slotCard:(int)s in:(CGRect)q {
    const int pSnd = kcSmpA + s; const int choice = (int)std::lround([self get:pSnd]); const ChipSlotInfo &si = _slot[s];
    etched(q);
    if (_dropSlot == s) return;                                // a sound held over it: the drop sign covers the card
    line(s ? @"B" : @"A", CGPointMake(q.origin.x + 16, q.origin.y + 18), uiFont(18, true), rgb(kInk), 24, 0);
    const bool file = choice == kChipSlotFile && si.frames;       // a dropped file's name is his: cut to fit; a one-shot's is whole
    NSString *nm = file ? fitName([@(si.name) uppercaseString], B13(), q.size.width - 80) : @(chipSlotName(choice));
    [self button:CGRectMake(q.origin.x + 32, q.origin.y + 5, q.size.width - 38, 26) text:[nm stringByAppendingString:@"  \xe2\x96\xbc"] kind:hSlot a:s b:0 name:[NSString stringWithFormat:@"slot:%d", s]];
    CGRect wv = CGRectMake(q.origin.x + 6, q.origin.y + 36, q.size.width - 12, 50);
    sunken(CGRectInset(wv, -2, -2), kScopeBg);
    if (choice != kChipSlotEmpty && si.frames && si.choice == choice) {
        [rgb(kScope, 0.85) setFill]; const BOOL rev = [self get:kcSmpARev + s] >= 0.5f;
        for (int x = 0; x < (int)wv.size.width; x++) { int k = x * kChipSlotCols / (int)wv.size.width; if (rev) k = kChipSlotCols - 1 - k; CGFloat h = std::max<CGFloat>(1, si.wave[k] * (wv.size.height - 6)); NSRectFill(CGRectMake(wv.origin.x + x, CGRectGetMidY(wv) - h / 2, 1, h)); }
        line([NSString stringWithFormat:@"%.1f s", si.seconds], CGPointMake(CGRectGetMaxX(wv) - 6, wv.origin.y + 10), R13(), rgb(kScope), 70, 1);
    } else line(choice == kChipSlotEmpty ? @"PICK ONE ABOVE OR DROP A SOUND" : @"LOADING", CGPointMake(CGRectGetMidX(wv), CGRectGetMidY(wv)), R13(), rgb(kScope), wv.size.width - 10, 0);
    const CGFloat hw = (q.size.width - 20) / 2;
    [self bar:CGRectMake(q.origin.x + 6, q.origin.y + 92, hw, 32) param:kcSmpALevel + s label:@"LEVEL" dim:choice == kChipSlotEmpty];
    [self bar:CGRectMake(q.origin.x + 14 + hw, q.origin.y + 92, hw, 32) param:kcSmpATune + s label:@"TUNE" dim:choice == kChipSlotEmpty];
    line(@"OCT", CGPointMake(q.origin.x + 6, q.origin.y + 140), B13(), rgb(kInk), 38, -1);
    [self stepper:CGRectMake(q.origin.x + 42, q.origin.y + 128, 84, 24) param:kcSmpAOct + s text:nil];
    [self block:CGRectMake(q.origin.x + 132, q.origin.y + 128, 64, 24) text:@"LOOP" on:[self get:kcSmpALoop + s] >= 0.5f kind:hBlock a:kcSmpALoop + s b:[self get:kcSmpALoop + s] >= 0.5f ? 0 : 1 name:[NSString stringWithFormat:@"loop:%d", s]];
    [self block:CGRectMake(q.origin.x + 202, q.origin.y + 128, q.size.width - 208, 24) text:@"REVERSE" on:[self get:kcSmpARev + s] >= 0.5f kind:hBlock a:kcSmpARev + s b:[self get:kcSmpARev + s] >= 0.5f ? 0 : 1 name:[NSString stringWithFormat:@"rev:%d", s]];
}
- (CGRect)slotRect:(int)s { return CGRectMake(494 + s * 300, 248, 292, 160); }
- (void)tabSampler:(CGRect)r {
    for (int s = 0; s < 2; s++) [self slotCard:s in:[self slotRect:s]];
    const CGFloat w = (r.size.width - 16 - 3 * 12) / 4; const int ps[4] = {kcSmpAttack, kcSmpDecay, kcSmpSustain, kcSmpRelease}; const char *ls[4] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
    line(@"SLOT VOLUME SHAPE", CGPointMake(r.origin.x + 8, r.origin.y + 182), B13(), rgb(kInk), 400, -1);
    for (int i = 0; i < 4; i++) [self bar:CGRectMake(r.origin.x + 8 + i * (w + 12), r.origin.y + 196, w, 32) param:ps[i] label:@(ls[i]) dim:NO];
    [self lever:CGRectMake(r.origin.x + 8, r.origin.y + 240, 200, 24) param:kcSmpDeclick label:@"NO CLICKS"];
    [self lever:CGRectMake(r.origin.x + 226, r.origin.y + 240, 240, 24) param:kcSmpNorm label:@"SAME LOUDNESS"];
}
// ---- OSC: the chip's waves, SUPER, the volume shape, and the doors to the chip's own older screens
- (void)tabOsc:(CGRect)r {
    static const char *waves[10] = {"PULSE", "TRIANGLE", "SAW", "NOISE", "GENESIS FM", "GAME BOY", "WAVE LAND", "SCULPT", "SHAPES", "SUPER"};
    [self choices:CGRectMake(r.origin.x + 8, r.origin.y + 8, r.size.width - 16, 62) param:kcWave from:0 to:9 cols:5 names:waves];
    const BOOL sup = (int)std::lround([self get:kcWave]) == 9; const CGFloat hw = (r.size.width - 28) / 2, qw = (r.size.width - 16 - 36) / 4;
    [self bar:CGRectMake(r.origin.x + 8, r.origin.y + 80, hw, 32) param:kcSuperDetune label:@"SUPER SPREAD" dim:!sup];
    [self bar:CGRectMake(r.origin.x + 20 + hw, r.origin.y + 80, hw, 32) param:kcSuperMix label:@"SUPER MIX" dim:!sup];
    const int ps[4] = {kcAttack, kcDecay, kcSustain, kcRelease}; const char *ls[4] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
    for (int i = 0; i < 4; i++) [self bar:CGRectMake(r.origin.x + 8 + i * (qw + 12), r.origin.y + 122, qw, 32) param:ps[i] label:@(ls[i]) dim:NO];
    const CGFloat lw = 160, bw = (r.size.width - 16 - 36 - lw) / 3;          // three bars and the ONE NOTE switch
    [self bar:CGRectMake(r.origin.x + 8, r.origin.y + 164, bw, 32) param:kcDetune label:@"DETUNE" dim:NO];
    [self bar:CGRectMake(r.origin.x + 20 + bw, r.origin.y + 164, bw, 32) param:kcVibDepth label:@"VIBRATO" dim:NO];
    [self bar:CGRectMake(r.origin.x + 32 + 2 * bw, r.origin.y + 164, bw, 32) param:kcGlide label:@"GLIDE" dim:[self get:kcMono] < 0.5f];
    [self lever:CGRectMake(r.origin.x + 44 + 3 * bw, r.origin.y + 168, lw, 24) param:kcMono label:@"ONE NOTE"];
    [self lever:CGRectMake(r.origin.x + 8, r.origin.y + 208, 170, 24) param:kcCrunch label:@"CHIP STEPS"];
    [self bar:CGRectMake(r.origin.x + 200, r.origin.y + 204, r.size.width - 208, 32) param:kcLevel label:@"CHIP LEVEL (NOT THE SLOTS)" dim:NO];
    line(@"MORE OF THE CHIP", CGPointMake(r.origin.x + 8, r.origin.y + 279), B13(), rgb(kInk), 170, -1);     // (THE CLOUD, 3D HANDS, DRUMS: the icons)
    static const char *doors[2] = {"ALL KNOBS", "YOUR SOUND"}; static const int to[2][2] = {{1, 0}, {3, 0}};
    for (int i = 0; i < 2; i++) [self button:CGRectMake(r.origin.x + 190 + i * 206, r.origin.y + 262, 196, 34) text:@(doors[i]) kind:hDoor a:to[i][0] b:to[i][1] name:[NSString stringWithFormat:@"door:%s", doors[i]]];
}
// ---- FX: the rack's six places, each a card: which unit stands there (its arrows swap it with the place holding the
// next unit, so every unit keeps a place), the unit's switch, and every knob it has
- (void)tabFx:(CGRect)r {
    std::vector<float> now = [self values];
    for (int k = 0; k < kRackUnits; k++) {
        const RackUnit &u = kRack[chipRackUnitAt(now.data(), k)]; const BOOL on = [self get:u.on] >= 0.5f;
        CGRect q = CGRectMake(r.origin.x + 8 + (k % 2) * 300, r.origin.y + 6 + (k / 2) * 104, 292, 100);
        etched(q);
        line([NSString stringWithFormat:@"%d", k + 1], CGPointMake(q.origin.x + 16, q.origin.y + 18), uiFont(18, true), rgb(kInk), 22, 0);
        CGRect st = CGRectMake(q.origin.x + 32, q.origin.y + 5, 168, 26);
        [self stepper:st param:-1 text:@(u.name)]; _hots.pop_back(); _hots.pop_back();       // the place's own arrows (swap), not a control's
        [self hot:CGRectMake(st.origin.x, st.origin.y, st.size.width / 2, st.size.height) kind:hPlace a:k b:-1 name:[NSString stringWithFormat:@"place-:%d", k]];
        [self hot:CGRectMake(CGRectGetMidX(st), st.origin.y, st.size.width / 2, st.size.height) kind:hPlace a:k b:1 name:[NSString stringWithFormat:@"place+:%d", k]];
        [self block:CGRectMake(q.origin.x + 208, q.origin.y + 5, 78, 26) text:on ? @"ON" : @"OFF" on:on kind:hBlock a:u.on b:on ? 0 : 1 name:[NSString stringWithFormat:@"fx:%s", u.name]];
        const CGFloat hw = (q.size.width - 24) / 2;
        // a bar; a stepper (its value says what it is: 1/4 DOTTED, HALL); a switch as a block, pale with a ▶ when on
        auto put = [&](int prm, const char *lab, CGRect c) {
            if (prm < 0) return;
            if (kChipParams[prm].kind == ckChoice) [self stepper:CGRectMake(c.origin.x, c.origin.y + 2, c.size.width, 26) param:prm text:nil];
            else if (kChipParams[prm].kind == ckToggle) { const BOOL t = [self get:prm] >= 0.5f;
                [self block:CGRectMake(c.origin.x, c.origin.y + 2, c.size.width, 26) text:@(lab) on:t kind:hBlock a:prm b:t ? 0 : 1 name:[NSString stringWithFormat:@"lever:%d", prm]]; }
            else [self bar:CGRectMake(c.origin.x, c.origin.y, c.size.width, 32) param:prm label:@(lab) dim:!on];
        };
        const bool one = u.b < 0;                                          // one knob: the whole width
        put(u.a, u.la, CGRectMake(q.origin.x + 8, q.origin.y + 36, one ? q.size.width - 16 : hw, 32));
        put(u.c >= 0 ? u.c : u.b, u.c >= 0 ? u.lc : u.lb, CGRectMake(q.origin.x + 16 + hw, q.origin.y + 36, hw, 32));
        if (u.c >= 0) { put(u.b, u.lb, CGRectMake(q.origin.x + 8, q.origin.y + 68, hw, 30)); put(u.d, u.ld, CGRectMake(q.origin.x + 16 + hw, q.origin.y + 68, hw, 30)); }
    }
}
// ---- TEXTURE: a bed under the notes
- (void)tabTexture:(CGRect)r {
    [self choices:CGRectMake(r.origin.x + 8, r.origin.y + 8, r.size.width - 16, 72) param:kcTexture from:0 to:7 cols:4 names:nullptr];
    const BOOL on = [self get:kcTexture] >= 0.5f;
    [self bar:CGRectMake(r.origin.x + 8, r.origin.y + 96, 290, 32) param:kcTextureLevel label:@"LEVEL" dim:!on];
    [self lever:CGRectMake(r.origin.x + 316, r.origin.y + 100, 284, 24) param:kcTextureFollow label:@"ONLY WHILE KEYS PLAY"];
}
// ---- CHORDS: CHORD LOCK and STRUM
- (void)tabChords:(CGRect)r {
    const BOOL on = [self get:kcChord] >= 0.5f; const int mode = (int)std::lround([self get:kcChordMode]);
    [self block:CGRectMake(r.origin.x + 8, r.origin.y + 8, 160, 28) text:@"CHORD LOCK" on:on kind:hBlock a:kcChord b:on ? 0 : 1 name:@"chord-lock"];
    [self choices:CGRectMake(r.origin.x + 176, r.origin.y + 8, r.size.width - 184, 28) param:kcChordMode from:0 to:2 cols:3 names:nullptr];
    static const char *types[12] = {"MAJOR", "MINOR", "SEVENTH", "MAJOR 7", "MINOR 7", "SUS 2", "SUS 4", "ADD 9", "MINOR 9", "POWER", "DIMINISHED", "OCTAVES"};
    [self choices:CGRectMake(r.origin.x + 8, r.origin.y + 44, r.size.width - 16, 84) param:kcChordType from:0 to:11 cols:4 names:types];
    line(@"KEY", CGPointMake(r.origin.x + 8, r.origin.y + 151), B13(), rgb(kInk, mode == 1 ? 1 : 0.45), 40, -1);
    [self stepper:CGRectMake(r.origin.x + 48, r.origin.y + 138, 110, 26) param:kcChordKey text:nil];
    [self choices:CGRectMake(r.origin.x + 166, r.origin.y + 138, 180, 26) param:kcChordScale from:0 to:1 cols:2 names:nullptr];
    line(@"VOICING", CGPointMake(r.origin.x + 358, r.origin.y + 151), B13(), rgb(kInk), 70, -1);
    [self stepper:CGRectMake(r.origin.x + 432, r.origin.y + 138, 168, 26) param:kcChordVoicing text:nil];
    line(@"PROGRESSION", CGPointMake(r.origin.x + 8, r.origin.y + 187), B13(), rgb(kInk, mode == 2 ? 1 : 0.45), 110, -1);
    [self stepper:CGRectMake(r.origin.x + 118, r.origin.y + 174, 200, 26) param:kcChordProg text:nil];
    static const char *lengths[3] = {"1/2 BAR", "1 BAR", "2 BARS"};
    [self choices:CGRectMake(r.origin.x + 326, r.origin.y + 174, r.size.width - 334, 26) param:kcChordBars from:0 to:2 cols:3 names:lengths];
    const BOOL st = [self get:kcStrum] >= 0.5f;
    [self block:CGRectMake(r.origin.x + 8, r.origin.y + 214, 120, 28) text:@"STRUM" on:st kind:hBlock a:kcStrum b:st ? 0 : 1 name:@"strum"];
    [self bar:CGRectMake(r.origin.x + 140, r.origin.y + 210, 220, 32) param:kcStrumTime label:@"STRUM TIME" dim:!st];
    [self lever:CGRectMake(r.origin.x + 378, r.origin.y + 216, 222, 24) param:kcStrumDown label:@"TOP NOTE FIRST"];
}
// ---- WATERFALL: the cascading arp
- (void)tabFall:(CGRect)r {
    const BOOL on = [self get:kcFall] >= 0.5f;
    [self block:CGRectMake(r.origin.x + 8, r.origin.y + 8, 170, 28) text:@"WATERFALL" on:on kind:hBlock a:kcFall b:on ? 0 : 1 name:@"waterfall"];
    line(@"STEP (IN TIME WITH THE SONG)", CGPointMake(r.origin.x + 8, r.origin.y + 54), B13(), rgb(kInk), r.size.width - 16, -1);
    [self choices:CGRectMake(r.origin.x + 8, r.origin.y + 66, r.size.width - 16, 28) param:kcFallRate from:0 to:5 cols:6 names:nullptr];
    line(@"DIRECTION", CGPointMake(r.origin.x + 8, r.origin.y + 112), B13(), rgb(kInk), r.size.width - 16, -1);
    [self choices:CGRectMake(r.origin.x + 8, r.origin.y + 124, r.size.width - 16, 28) param:kcFallDir from:0 to:4 cols:5 names:nullptr];
    line(@"OCTAVES", CGPointMake(r.origin.x + 8, r.origin.y + 181), B13(), rgb(kInk), 76, -1);
    [self stepper:CGRectMake(r.origin.x + 86, r.origin.y + 168, 100, 26) param:kcFallOct text:nil];
    [self bar:CGRectMake(r.origin.x + 200, r.origin.y + 165, 190, 32) param:kcFallRing label:@"RING ON" dim:!on];
    [self bar:CGRectMake(r.origin.x + 406, r.origin.y + 165, 194, 32) param:kcFallFade label:@"FADE" dim:!on];
}
// ---- the browsers that take over the middle: PRESETS, ONE-SHOTS, HISTORY
- (void)drawBrowser {
    CGRect r = CGRectMake(486, 52, 608, 508); panel(r, _browse == bPresets ? @"PRESETS" : _browse == bShots ? @"ONE-SHOTS" : @"HISTORY");
    [self button:CGRectMake(CGRectGetMaxX(r) - 104, r.origin.y + 3, 98, 20) text:@"CLOSE \xe2\x9c\x95" kind:hClose a:0 b:0 name:@"close"];
    const CGFloat colW = (r.size.width - 16 - 2 * 8) / 3, rowH = 21; const int perCol = 20;
    auto put = [&](int idx, CGFloat &x, CGFloat &y) { int c = idx / perCol, k = idx % perCol; x = r.origin.x + 8 + c * (colW + 8); y = r.origin.y + 70 + k * rowH; };
    if (_browse == bPresets) {
        [self stepper:CGRectMake(r.origin.x + 8, r.origin.y + 32, 260, 28) param:-1 text:@(kDeskPages[_page].name)];
        _hots.pop_back(); _hots.pop_back();                                 // the page stepper is the browser's own, not a control
        [self hot:CGRectMake(r.origin.x + 8, r.origin.y + 32, 130, 28) kind:hPage a:-1 b:0 name:@"page-"]; [self hot:CGRectMake(r.origin.x + 138, r.origin.y + 32, 130, 28) kind:hPage a:1 b:0 name:@"page+"];
        int idx = 0; const int cur = [_host presentPreset];
        if (_page == kMinePage) {
            if (_mine.empty()) line(@"NOTHING SAVED YET: CLICK SAVE ON THE LEFT", CGPointMake(r.origin.x + 10, r.origin.y + 86), R13(), rgb(kDim), r.size.width - 20, -1);
            for (size_t i = 0; i < _mine.size() && idx < perCol * 3; i++, idx++) { CGFloat x, y; put(idx, x, y);
                [self block:CGRectMake(x, y, colW, rowH - 3) text:fitName(@(_mine[i].first.c_str()), B13(), colW - 30) on:NO kind:hMine a:(int)i b:0 name:[NSString stringWithFormat:@"mine:%d", (int)i]]; }
            [self button:CGRectMake(r.origin.x + 8, CGRectGetMaxY(r) - 34, 220, 26) text:@"SHOW THE FOLDER" kind:hReveal a:0 b:0 name:@"reveal"];
        } else for (int g : kDeskPages[_page].groups) { if (g < 0) continue;
            CGFloat x, y; if (idx % perCol == perCol - 1) idx++;                        // a heading never sits alone at a column's foot
            put(idx++, x, y); line(@(groupHead(g)), CGPointMake(x + 2, y + rowH / 2), uiFont(14, true), rgb(kInk), colW - 4, -1);
            for (int i = 0; i < kNumChipPresets; i++) if (kChipPresets[i].group == g) { put(idx++, x, y);
                [self block:CGRectMake(x, y, _plant == 1 ? colW - 70 : colW, rowH - 3) text:@(kChipPresets[i].name) on:i == cur kind:hPreset a:i b:0 name:[NSString stringWithFormat:@"preset:%d", i]]; }
        }
    } else if (_browse == bShots) {
        line(@"FOR SLOT", CGPointMake(r.origin.x + 8, r.origin.y + 46), B13(), rgb(kInk), 80, -1);
        for (int s = 0; s < 2; s++) [self block:CGRectMake(r.origin.x + 92 + s * 60, r.origin.y + 32, 54, 28) text:s ? @"B" : @"A" on:_forSlot == s kind:hSlotFor a:s b:0 name:[NSString stringWithFormat:@"for:%d", s]];
        const int cur = (int)std::lround([self get:kcSmpA + _forSlot]);
        [self block:CGRectMake(r.origin.x + 230, r.origin.y + 32, 120, 28) text:@"EMPTY" on:cur == kChipSlotEmpty kind:hShot a:kChipSlotEmpty b:0 name:@"shot:0"];
        line(@"OR DROP ANY SOUND ON A SLOT", CGPointMake(r.origin.x + 362, r.origin.y + 46), R13(), rgb(kDim), 236, -1);
        int idx = 0;                                                     // the five families in turn, down three columns
        for (int f = 0; f < 5; f++) {
            CGFloat x, y; if (idx % perCol == perCol - 1) idx++;           // a heading never sits alone at a column's foot
            put(idx++, x, y); line(@(kChipOneShotFamilies[f]), CGPointMake(x + 2, y + rowH / 2), uiFont(14, true), rgb(kInk), colW - 4, -1);
            for (int i = 0; i < (int)kNumOneShots; i++) if (kChipOneShots[i].family == f) { put(idx++, x, y);
                const int ch = kChipSlotFirstShot + i;
                [self block:CGRectMake(x, y, colW, rowH - 3) text:@(kChipOneShots[i].name) on:cur == ch kind:hShot a:ch b:0 name:[NSString stringWithFormat:@"shot:%d", ch]]; }
        }
    } else {
        if (_hist.empty()) line(@"NOTHING HERE YET: PICK OR CRAFT A SOUND", CGPointMake(r.origin.x + 10, r.origin.y + 50), R13(), rgb(kDim), r.size.width - 20, -1);
        const CGFloat hw = (r.size.width - 16 - 8) / 2;                     // two wide columns of twenty: the newest 40
        for (int i = 0; i < (int)_hist.size() && i < 40; i++) { const CGFloat x = r.origin.x + 8 + (i / 20) * (hw + 8), y = r.origin.y + 40 + (i % 20) * 22;
            [self block:CGRectMake(x, y, hw, 19) text:fitName([NSString stringWithFormat:@"%d  %s", i + 1, _hist[i].name.c_str()], B13(), hw - 30) on:i == _histAt kind:hHistory a:i b:0 name:[NSString stringWithFormat:@"hist:%d", i]]; }
    }
}
// SYNTH <-> SAMPLE: the chip against the slots
- (void)drawFader {
    CGRect r = CGRectMake(486, 568, 608, 72); panel(r, nil);
    const float v = [self get:kcBlend];
    line(@"SYNTH", CGPointMake(r.origin.x + 12, CGRectGetMidY(r)), uiFont(16, true), rgb(kInk, 0.5 + 0.5 * (1 - v / 100)), 70, -1);
    line(@"SAMPLE", CGPointMake(CGRectGetMaxX(r) - 12, CGRectGetMidY(r)), uiFont(16, true), rgb(kInk, 0.5 + 0.5 * v / 100), 86, 1);
    CGRect tr = CGRectMake(r.origin.x + 96, CGRectGetMidY(r) - 6, r.size.width - 200, 12);
    sunken(CGRectMake(tr.origin.x, tr.origin.y + 2, tr.size.width, 8)); vline(CGRectGetMidX(tr), tr.origin.y - 6, 4, kBlack); vline(CGRectGetMidX(tr), tr.origin.y + 14, 4, kBlack);   // a tick at the middle
    const CGFloat hx = std::round(tr.origin.x + v / 100 * tr.size.width);
    raised(CGRectMake(hx - 7, tr.origin.y - 8, 14, 28)); vline(hx, tr.origin.y - 3, 18, kShadow);
    [self hot:CGRectMake(tr.origin.x - 10, r.origin.y + 8, tr.size.width + 20, r.size.height - 16) kind:hBar a:kcBlend b:1 name:@"blend"];
    _dragR = _drag == kcBlend ? CGRectMake(tr.origin.x, r.origin.y, tr.size.width, 30) : _dragR;
}
// MASTER, EQ, TAPE and FILTER: what everything goes through last
- (void)drawMaster {
    CGRect r = CGRectMake(1106, 52, 268, 588); panel(r, @"MASTER");
    const CGFloat x = r.origin.x + 12, w = r.size.width - 24;
    [self bar:CGRectMake(x, r.origin.y + 32, w, 32) param:kcVolume label:@"VOLUME" dim:NO];
    line(@"EQ", CGPointMake(x, r.origin.y + 86), uiFont(14, true), rgb(kInk), w, -1);
    [self bar:CGRectMake(x, r.origin.y + 100, w, 32) param:kcEqLow label:@"LOW" dim:NO];
    [self bar:CGRectMake(x, r.origin.y + 140, w, 32) param:kcEqMid label:@"MIDDLE" dim:NO];
    [self bar:CGRectMake(x, r.origin.y + 180, w, 32) param:kcEqHigh label:@"HIGH" dim:NO];
    [self bar:CGRectMake(x, r.origin.y + 226, w, 32) param:kcTape label:@"TAPE" dim:NO];
    line(@"FILTER", CGPointMake(x, r.origin.y + 280), uiFont(14, true), rgb(kInk), w, -1);
    [self stepper:CGRectMake(x, r.origin.y + 294, w, 28) param:kcFilter text:nil];
    const BOOL fon = [self get:kcFilter] >= 0.5f;
    [self bar:CGRectMake(x, r.origin.y + 330, w, 32) param:kcFilterCut label:@"CUTOFF" dim:!fon];
    [self bar:CGRectMake(x, r.origin.y + 370, w, 32) param:kcFilterRes label:@"RESONANCE" dim:!fon];
    line(@"KEYS", CGPointMake(x, r.origin.y + 424), uiFont(14, true), rgb(kInk), w, -1);
    line(@"OCTAVE", CGPointMake(x, r.origin.y + 452), B13(), rgb(kInk), 70, -1);
    CGRect oc = CGRectMake(x + 80, r.origin.y + 439, w - 80, 26);
    spinBox(oc, [NSString stringWithFormat:@"C%d TO C%d", _oct, _oct + 3]);
    [self hot:CGRectMake(oc.origin.x, oc.origin.y, oc.size.width / 2, oc.size.height) kind:hOct a:-1 b:0 name:@"oct-"]; [self hot:CGRectMake(CGRectGetMidX(oc), oc.origin.y, oc.size.width / 2, oc.size.height) kind:hOct a:1 b:0 name:@"oct+"];
    [self auditionLever:CGRectMake(x, r.origin.y + 476, w, 24) name:@"audition-master"];
}
// the keys: three octaves and a C, from the OCTAVE; a lit key (sounding now) is drawn dark with a dot, the one you hold
// with a ▼; a press low on a key plays it louder
static const int kWhiteSteps[7] = {0, 2, 4, 5, 7, 9, 11};
- (CGRect)keysRect { return CGRectMake(486, 648, 888, 114); }
- (int)noteAt:(NSPoint)p vel:(int *)vel {
    CGRect r = [self keysRect]; if (!CGRectContainsPoint(r, p)) return -1;
    const int nW = 22; const CGFloat ww = r.size.width / nW; const int base = 12 * (_oct + 1);
    if (vel) *vel = (int)std::lround(60 + 67 * std::max(0.0, std::min(1.0, (p.y - r.origin.y) / r.size.height)));
    if (p.y < r.origin.y + r.size.height * 0.6) for (int i = 0; i < nW - 1; i++) { int st = kWhiteSteps[i % 7]; if (st == 4 || st == 11) continue;
        CGRect bk = CGRectMake(r.origin.x + (i + 1) * ww - ww * 0.3, r.origin.y, ww * 0.6, r.size.height * 0.6); if (CGRectContainsPoint(bk, p)) return base + 12 * (i / 7) + st + 1; }
    int i = std::min(nW - 1, (int)((p.x - r.origin.x) / ww)); return base + 12 * (i / 7) + kWhiteSteps[i % 7];
}
// A CLICK PLAYS IT: the window's own switch (it holds it for every screen), drawn as a checkbox
- (void)auditionLever:(CGRect)al name:(NSString *)name {
    const BOOL au = [_host auditionOn];
    checkbox(al, au, @"A CLICK PLAYS IT");
    [self hot:al kind:hAudition a:0 b:0 name:name];
}
- (void)drawKeys {
    CGRect r = [self keysRect]; const int nW = 22; const CGFloat ww = r.size.width / nW; const int base = 12 * (_oct + 1);
    sunken(CGRectInset(r, -3, -3), kBlack);
    auto mark = [&](CGRect k, int n, BOOL black) {
        const BOOL lit = n >= 0 && n < 128 && _lead.lit[n], held = n == _keyHeld;
        if (lit) { [rgb(black ? 0xdfe6ff : kNavy) setFill]; NSRectFill(CGRectInset(k, 1, 1)); [rgb(black ? kBlack : kHi) setFill];
            [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(CGRectGetMidX(k) - 4, CGRectGetMaxY(k) - (black ? 14 : 18), 8, 8)] fill]; }
        if (held) { [rgb(lit != black ? kHi : kBlack) setFill]; NSBezierPath *t = [NSBezierPath bezierPath]; CGFloat cx = CGRectGetMidX(k), ty = k.origin.y + 6;
            [t moveToPoint:NSMakePoint(cx - 6, ty)]; [t lineToPoint:NSMakePoint(cx + 6, ty)]; [t lineToPoint:NSMakePoint(cx, ty + 8)]; [t closePath]; [t fill]; }
    };
    for (int i = 0; i < nW; i++) {
        CGRect k = CGRectMake(r.origin.x + i * ww, r.origin.y, ww - 1, r.size.height); int n = base + 12 * (i / 7) + kWhiteSteps[i % 7];
        [rgb(0xffffff) setFill]; NSRectFill(k); [rgb(kLight) setFill]; NSRectFill(CGRectMake(k.origin.x, CGRectGetMaxY(k) - 6, k.size.width, 6));
        mark(k, n, NO);
        if (i % 7 == 0) line([NSString stringWithFormat:@"C%d", n / 12 - 1], CGPointMake(CGRectGetMidX(k), CGRectGetMaxY(k) - 30), B13(), rgb(_lead.lit[n] ? kHi : kBlack), ww - 2, 0);
    }
    for (int i = 0; i < nW - 1; i++) { int st = kWhiteSteps[i % 7]; if (st == 4 || st == 11) continue;
        CGRect k = CGRectMake(r.origin.x + (i + 1) * ww - ww * 0.3, r.origin.y, ww * 0.6, r.size.height * 0.6); [rgb(kBlack) setFill]; NSRectFill(k);
        [rgb(0x505050) setFill]; NSRectFill(CGRectMake(k.origin.x + 2, CGRectGetMaxY(k) - 6, k.size.width - 4, 4)); mark(k, base + 12 * (i / 7) + st + 1, YES); }
    [self hot:r kind:hKeys a:0 b:0 name:@"keys"];
}
- (void)drawDropOver {
    CGRect q = _browse == bNone && _tab == tSampler ? [self slotRect:_dropSlot] : CGRectMake(486, 52, 608, 508);
    [rgb(kFace, 0.92) setFill]; NSRectFill(q); [rgb(kBlack) setStroke]; NSFrameRectWithWidth(CGRectInset(q, 1, 1), 3); raised(CGRectInset(q, 4, 4), kFace);
    wrapped([NSString stringWithFormat:@"LET GO: SLOT %@ PLAYS THIS SOUND ON THE KEYS", _dropSlot ? @"B" : @"A"], CGRectInset(q, 16, q.size.height / 2 - 24), uiFont(16, true), rgb(kInk));
}

// ---------------------------------------------------------------- what a press does
- (void)inkReset { gWorst = 999; gCut = 0; gCutWord = @""; gOverlapWorst = 0; gOverlapPair = @""; }   // tools/au_check.mm: one face at a time
- (void)say:(NSString *)s { _flash = s; _flashUntil = _t + 4; [self setNeedsDisplay:YES]; }
- (NSRect)hotRect:(NSString *)name { [self displayIfNeeded]; for (const Hot &h : _hots) if ([h.name isEqualToString:name]) return NSRectFromCGRect(h.r); return NSZeroRect; }
- (void)setPlant:(int)k { _plant = k; [self setNeedsDisplay:YES]; }
- (int)tab { return _tab; } - (int)browse { return _browse; } - (int)octave { return _oct; } - (int)historyCount { return (int)_hist.size(); } - (int)historyAt { return _histAt; }
- (void)playNow {
    if (![_host auditionOn]) return;
    const int cur = [_host presentPreset]; int n = _playNote >= 0 ? _playNote : cur >= 0 && cur < kNumChipPresets ? kChipPresets[cur].note : 60; _playNote = -1;
    [self audition:n ms:900];
}
// a sound just changed: play it once its one-shots are loaded and its reverb room is built (they load on a helper
// thread; a note started before is silent or dry), or after half a second whatever happens
- (BOOL)soundReady {
    for (int s = 0; s < 2; s++) { const int c = (int)std::lround([self get:kcSmpA + s]); if (c < kChipSlotFirstShot) continue;
        ChipSlotInfo i; memset(&i, 0, sizeof i); if (![_host getProperty:kChipProperty_SlotInfo element:s data:&i size:sizeof i] || i.choice != c || !i.frames) return NO; }
    if ([self get:kcFxReverb] >= 0.5f) { ChipLeadInfo l; memset(&l, 0, sizeof l); if ([_host getProperty:kChipProperty_Lead element:0 data:&l size:sizeof l] && !l.roomReady) return NO; }
    return YES;
}
- (void)playWhenReady { [self playWhenReady:++_playSerial tries:0]; }
- (void)playWhenReady:(int)serial tries:(int)k {
    if (_gone || serial != _playSerial || ![_host auditionOn]) return;
    if (k >= 12 || [self soundReady]) { [self playNow]; return; }
    __weak DESK_CLASS *weak = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 40 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ [weak playWhenReady:serial tries:k + 1]; });
}
- (void)audition:(int)n ms:(int)ms {
    if (_keyHeld >= 0) [_host keyUp:_keyHeld]; _keyHeld = n; [_host keyDown:n velocity:100]; __weak DESK_CLASS *weak = self; int held = n;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ DESK_CLASS *me = weak; if (me && me->_keyHeld == held && !me->_gone) { [me->_host keyUp:held]; me->_keyHeld = -1; [me setNeedsDisplay:YES]; } });
}
// every control's value now
- (std::vector<float>)values { std::vector<float> v(kcNumParams); for (int p = 0; p < kcNumParams; p++) v[p] = [self get:p]; return v; }
- (void)apply:(const std::vector<float> &)v {
    const BOOL lock = [self get:kcFxLock] >= 0.5f;
    for (int p = 0; p < kcNumParams && p < (int)v.size(); p++) { if (chipKeptOnLoad(p) || (lock && chipRackParam(p))) continue; if (v[p] != [self get:p]) [_host set:p to:v[p]]; }
}
// the history: what was there before a change is kept, so PREV can always go back to it
- (void)remember:(const std::string &)name values:(const std::vector<float> &)v {
    if (_histAt >= 0 && _histAt + 1 < (int)_hist.size()) _hist.resize(_histAt + 1);       // a new branch from where PREV left you
    _hist.push_back({name, v}); if (_hist.size() > 40) _hist.erase(_hist.begin()); _histAt = (int)_hist.size() - 1;
}
// before a new sound replaces this one: keep this one as it is now, so PREV comes back to it with every edit made since
- (void)rememberNow {
    std::vector<float> now = [self values];
    if (_histAt >= 0 && _histAt < (int)_hist.size()) { bool same = true; for (int p = 0; p < kcNumParams && same; p++) same = chipKeptOnLoad(p) || std::fabs(now[p] - _hist[_histAt].v[p]) < 1e-4f; if (same) return; }
    std::string name = [[self soundName] UTF8String];
    if (!_hist.empty() && name.rfind("CHANGED ", 0) != 0) name = "CHANGED " + name;
    [self remember:name values:now];
}
- (void)pickPreset:(int)i {
    if (i < 0 || i >= kNumChipPresets) return;
    [self rememberNow]; [_host loadPreset:i]; [self remember:kChipPresets[i].name values:[self values]]; [self setNeedsDisplay:YES];
}
- (void)prev {
    [self rememberNow];
    if (_histAt <= 0) { [self say:@"NOTHING BEFORE THIS ONE"]; return; }
    _histAt--; [self apply:_hist[_histAt].v]; [self playWhenReady]; [self setNeedsDisplay:YES];
}
- (void)goHistory:(int)i { if (i < 0 || i >= (int)_hist.size()) return; _histAt = i; [self apply:_hist[i].v]; [self playWhenReady]; [self setNeedsDisplay:YES]; }
// NEXT: forward again after PREV. Edits made to this one are kept in its own place in the history (a new branch would
// throw away everything after it)
- (void)next {
    if (_histAt < 0 || _histAt + 1 >= (int)_hist.size()) { [self say:@"NOTHING AFTER THIS ONE"]; return; }
    std::vector<float> now = [self values]; bool same = true;
    for (int p = 0; p < kcNumParams && same; p++) same = chipKeptOnLoad(p) || std::fabs(now[p] - _hist[_histAt].v[p]) < 1e-4f;
    if (!same) { _hist[_histAt].v = now; if (_hist[_histAt].name.rfind("CHANGED ", 0) != 0) _hist[_histAt].name = "CHANGED " + _hist[_histAt].name; }
    [self goHistory:_histAt + 1];
}
// the FX tab's place arrows: place k takes the next (or the one before) unit, and the place that held that unit takes
// k's old one, so the six places always hold the six units
- (void)stepPlace:(int)k by:(int)dir {
    std::vector<float> now = [self values]; const int was = chipRackUnitAt(now.data(), k), want = ((was + dir) % kRackUnits + kRackUnits) % kRackUnits;
    for (int j = 0; j < kRackUnits; j++) if (j != k && chipRackUnitAt(now.data(), j) == want) { [_host change:kcRack1 + j to:was]; break; }
    [_host change:kcRack1 + k to:want]; [self setNeedsDisplay:YES];
}
// CRAFT and CHAOS: src/craft.hpp makes the sound (tools/lead_test.cpp plays hundreds of them and holds their loudness)
// the factory one-shots for the measuring, read once from THIS bundle's Resources/oneshots (as ChipAU.cpp's factoryClip)
static const chip::Clip *deskShot(int i) {
    static std::map<int, std::unique_ptr<chip::Clip>> got; if (i < 0 || i >= (int)kNumOneShots) return nullptr;
    auto it = got.find(i); if (it != got.end()) return it->second.get();
    Dl_info di{}; std::string dir;
    if (dladdr((const void *)&deskShot, &di) && di.dli_fname) { dir = di.dli_fname; for (int up = 0; up < 2; up++) dir = dir.substr(0, dir.rfind('/')); dir += "/Resources"; }
    auto c = std::make_unique<chip::Clip>(); double rate = 0;
    if (dir.empty() || !frost::wav::readMono(dir + "/oneshots/" + kChipOneShots[i].file, c->x, rate) || c->x.size() < 16) { got[i] = nullptr; return nullptr; }
    c->rate = rate; c->root = kChipOneShots[i].root; float pk = 0; for (float x : c->x) pk = std::max(pk, std::fabs(x)); c->peak = std::max(1e-4f, pk);
    const chip::Clip *p = c.get(); got[i] = std::move(c); return p;
}
// CRAFT and CHAOS are made, then played on a scratch engine and set to the FROST LEAD loudness from what was measured
// (src/craft_measure.hpp: a near-silent one is made again)
- (std::vector<float>)craftValues:(BOOL)chaos {
    static chip::CraftRig *rig = new chip::CraftRig(48000);              // kept: its reverb rooms are built once
    std::vector<float> v(kcNumParams), now = [self values]; chip::craftMeasured(_rng, now.data(), chaos, v.data(), *rig, deskShot); return v;
}
- (void)craft:(BOOL)chaos {
    [self rememberNow];
    std::vector<float> v = [self craftValues:chaos]; [self apply:v];
    _crafts++; const std::string name = std::string(chaos ? "CHAOS " : "CRAFT ") + std::to_string(_crafts);
    [self remember:name values:[self values]]; [self playWhenReady]; [self setNeedsDisplay:YES];
}
// MY SOUNDS: a sound in a small file in Music/Frost Chip/Sounds, listed in every project: every control's value, and what
// the controls cannot hold -- a sound dropped on a slot (as the project keeps it: 16-bit), the wave drawn for YOUR OWN,
// the SCULPT ball -- so loading it gives back the sound, not the knobs over whatever slot is loaded now
- (void)readMine {
    _mine.clear(); NSString *dir = soundsDir();
    NSArray *files = [[NSFileManager defaultManager] contentsOfDirectoryAtPath:dir error:nil];
    for (NSString *f in [files sortedArrayUsingSelector:@selector(localizedCaseInsensitiveCompare:)]) if ([f.pathExtension isEqualToString:@"frostchip"]) {
        NSDictionary *d = [NSDictionary dictionaryWithContentsOfFile:[dir stringByAppendingPathComponent:f]];
        NSString *n = [d[@"name"] isKindOfClass:[NSString class]] ? d[@"name"] : f.stringByDeletingPathExtension;
        _mine.push_back({std::string([n.uppercaseString UTF8String]), std::string([[dir stringByAppendingPathComponent:f] UTF8String])});
    }
}
static NSString *cleanName(NSString *name) { return [[name stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]] uppercaseString]; }
static NSString *mineFile(NSString *name) {
    NSString *safe = [[cleanName(name) componentsSeparatedByCharactersInSet:[[NSCharacterSet alphanumericCharacterSet] invertedSet]] componentsJoinedByString:@" "];
    return [soundsDir() stringByAppendingPathComponent:[safe stringByAppendingPathExtension:@"frostchip"]];
}
- (BOOL)saveSoundNamed:(NSString *)name {
    name = cleanName(name);
    if (!name.length) return NO;
    NSString *dir = soundsDir(); [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
    NSMutableArray *vals = [NSMutableArray array]; for (float x : [self values]) [vals addObject:@(x)];
    NSMutableDictionary *d = [@{@"name": name, @"values": vals, @"plugin": @"Frost Chip", @"version": @2} mutableCopy];
    CFPropertyListRef st = nullptr;                                     // the dropped files, as the plugin saves them with a project
    if ([_host getProperty:kAudioUnitProperty_ClassInfo element:0 data:&st size:sizeof st] && st) {
        if (CFGetTypeID(st) == CFDictionaryGetTypeID()) for (int s = 0; s < 2; s++) {
            if ((int)std::lround([self get:kcSmpA + s]) != kChipSlotFile) continue;
            id b = ((__bridge NSDictionary *)st)[s ? @"frostchip-slot-b" : @"frostchip-slot-a"]; if ([b isKindOfClass:[NSData class]]) d[s ? @"slot-b" : @"slot-a"] = b;
        }
        CFRelease(st);
    }
    ChipUserWave w; if ([_host getProperty:kChipProperty_UserWave element:0 data:&w size:sizeof w]) d[@"wave"] = [NSData dataWithBytes:&w length:sizeof w];
    ChipSculpt sc; if ([_host getProperty:kChipProperty_Sculpt element:0 data:&sc size:sizeof sc]) d[@"sculpt"] = [NSData dataWithBytes:&sc length:sizeof sc];
    NSData *bytes = [NSPropertyListSerialization dataWithPropertyList:d format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
    if (!bytes || ![bytes writeToFile:mineFile(name) atomically:YES]) { [self say:@"COULD NOT SAVE IT"]; return NO; }
    [self readMine]; [self say:[@"SAVED: " stringByAppendingString:name]];
    [self remember:std::string(name.UTF8String) values:[self values]]; return YES;
}
- (void)askSave {
    NSAlert *a = [NSAlert new]; a.messageText = @"Save this sound"; a.informativeText = @"It goes in your Music folder, Frost Chip, Sounds, and shows under PRESETS, MY SOUNDS in every project.";
    NSTextField *f = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)]; f.stringValue = [NSString stringWithFormat:@"MY SOUND %d", (int)_mine.size() + 1]; a.accessoryView = f;
    [a addButtonWithTitle:@"Save"]; [a addButtonWithTitle:@"Cancel"]; a.window.initialFirstResponder = f;
    if ([a runModal] == NSAlertFirstButtonReturn && cleanName(f.stringValue).length) {
        BOOL go = YES;
        if ([[NSFileManager defaultManager] fileExistsAtPath:mineFile(f.stringValue)]) {      // never over one of his without asking
            NSAlert *b = [NSAlert new]; b.messageText = [NSString stringWithFormat:@"%@ is already saved", cleanName(f.stringValue)];
            b.informativeText = @"Replace it with this sound?"; [b addButtonWithTitle:@"Replace"]; [b addButtonWithTitle:@"Cancel"];
            go = [b runModal] == NSAlertFirstButtonReturn;
        }
        if (go && [self saveSoundNamed:f.stringValue]) { _browse = bPresets; _page = kMinePage; _icon = iPresets; }
    }
    [self setNeedsDisplay:YES];
}
- (void)loadMine:(int)i {
    if (i < 0 || i >= (int)_mine.size()) return;
    NSDictionary *d = [NSDictionary dictionaryWithContentsOfFile:@(_mine[i].second.c_str())]; NSArray *vals = d[@"values"];
    if (![vals isKindOfClass:[NSArray class]]) { [self say:@"THAT FILE IS NOT A FROST CHIP SOUND"]; return; }
    [self rememberNow];
    for (int s = 0; s < 2; s++) {                                       // its dropped sounds back on their slots
        NSData *b = d[s ? @"slot-b" : @"slot-a"]; if (![b isKindOfClass:[NSData class]] || b.length < sizeof(ChipSlotFileHead)) continue;
        ChipSlotFileHead h; memcpy(&h, b.bytes, sizeof h); const size_t n = std::min<size_t>(h.frames, (b.length - sizeof h) / 2);
        std::vector<char> msg(sizeof h + n * sizeof(float)); h.slot = (unsigned)s; h.frames = (unsigned)n; memcpy(msg.data(), &h, sizeof h);
        const UInt8 *q = (const UInt8 *)b.bytes + sizeof h; float *o = (float *)(msg.data() + sizeof h);
        for (size_t k = 0; k < n; k++) { int16_t x; memcpy(&x, q + 2 * k, 2); o[k] = x / 32768.0f; }
        [_host setProperty:kChipProperty_SlotFile data:msg.data() size:(UInt32)msg.size()];
    }
    NSData *w = d[@"wave"]; if ([w isKindOfClass:[NSData class]] && w.length == sizeof(ChipUserWave)) [_host setProperty:kChipProperty_UserWave data:w.bytes size:(UInt32)w.length];
    NSData *sc = d[@"sculpt"]; if ([sc isKindOfClass:[NSData class]] && sc.length == sizeof(ChipSculpt)) [_host setProperty:kChipProperty_Sculpt data:sc.bytes size:(UInt32)sc.length];
    std::vector<float> v(kcNumParams); for (int p = 0; p < kcNumParams; p++) v[p] = p < (int)vals.count && [vals[p] isKindOfClass:[NSNumber class]] ? [vals[p] floatValue] : kChipParams[p].def;   // a sound saved before newer controls: those at their rest
    [self apply:v]; [self remember:_mine[i].first values:[self values]]; [self playWhenReady]; [self setNeedsDisplay:YES];
}
- (void)mouseDown:(NSEvent *)e {
    if (_gone) return;
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    [self displayIfNeeded];
    const Hot *hit = nullptr; for (auto it = _hots.rbegin(); it != _hots.rend(); ++it) if (CGRectContainsPoint(it->r, p)) { hit = &*it; break; }
    if (!hit) return;
    const Hot h = *hit;
    switch (h.kind) {
        case hBar: {
            const int prm = h.a;
            if (e.clickCount == 2) { [_host change:prm to:kChipParams[prm].def]; return; }
            _drag = prm; _dragKind = h.b; _dragR = h.b ? CGRectMake(h.r.origin.x + 10, h.r.origin.y, h.r.size.width - 20, h.r.size.height) : CGRectMake(h.r.origin.x + 2, h.r.origin.y, h.r.size.width - 4, h.r.size.height);
            _lastX = p.x; [_host gesture:prm begin:YES];
            if (!(e.modifierFlags & NSEventModifierFlagShift)) [self dragTo:p];
            [self setNeedsDisplay:YES]; return; }
        case hBlock: if (h.a >= 0) [_host change:h.a to:h.b]; [self setNeedsDisplay:YES]; return;
        case hStep: { if (h.a < 0) return; const ChipParamSpec &s = kChipParams[h.a]; int v = (int)std::lround([self get:h.a]) + h.b;
            if (s.kind == ckChoice && !(h.a == kcSmpA || h.a == kcSmpB)) v = ((v - (int)s.min) % ((int)s.max - (int)s.min + 1) + ((int)s.max - (int)s.min + 1)) % ((int)s.max - (int)s.min + 1) + (int)s.min;
            [_host change:h.a to:std::max(s.min, std::min(s.max, (float)v))]; [self setNeedsDisplay:YES]; return; }
        case hTab: _tab = h.a; _browse = bNone; _icon = -1; [self setNeedsDisplay:YES]; return;
        case hIcon:
            switch (h.a) {
                case iPresets: if (_browse == bPresets && h.name && [h.name hasPrefix:@"icon"]) { _browse = bNone; _icon = -1; } else { _browse = bPresets; _icon = iPresets; _page = _page >= 0 ? _page : deskPageOf([_host presentPreset]); } break;
                case iShots: if (_browse == bShots) { _browse = bNone; _icon = -1; } else { _browse = bShots; _icon = iShots; } break;
                case iSave: _icon = iSave; [self setNeedsDisplay:YES]; [self askSave]; _icon = _browse == bPresets ? iPresets : -1; break;
                case iHistory: if (_browse == bHistory) { _browse = bNone; _icon = -1; } else { _browse = bHistory; _icon = iHistory; } break;
            }
            [self setNeedsDisplay:YES]; return;
        case hCraft: [self craft:NO]; return;
        case hChaos: [self craft:YES]; return;
        case hPrev: [self prev]; return;
        case hNext: [self next]; return;
        case hPlace: [self stepPlace:h.a by:h.b]; return;
        case hPresetStep: { int cur = [_host presentPreset]; if (cur < 0) cur = 0; [self pickPreset:((cur + h.a) % kNumChipPresets + kNumChipPresets) % kNumChipPresets]; _page = deskPageOf([_host presentPreset]); return; }
        case hPreset: [self pickPreset:h.a]; return;
        case hPage: _page = ((_page + h.a) % kDeskPageCount + kDeskPageCount) % kDeskPageCount; if (_page == kMinePage) [self readMine]; [self setNeedsDisplay:YES]; return;
        case hShot: [_host change:kcSmpA + _forSlot to:h.a];
            if (h.a != kChipSlotEmpty && [self get:kcBlend] < 1) [_host change:kcBlend to:50];     // a slot nobody could hear: bring the sampler in
            if (h.a != kChipSlotEmpty) { _playNote = 60; [self playWhenReady]; }        // the one-shot on middle C, once it is loaded
            [self setNeedsDisplay:YES]; return;
        case hSlotFor: _forSlot = h.a; [self setNeedsDisplay:YES]; return;
        case hSlot: _forSlot = h.a; _browse = bShots; _icon = iShots; [self setNeedsDisplay:YES]; return;
        case hHistory: [self goHistory:h.a]; return;
        case hMine: [self loadMine:h.a]; return;
        case hDoor: if (_keyHeld >= 0) { [_host keyUp:_keyHeld]; _keyHeld = -1; } [_host goMenu:h.a hands:h.b]; return;
        case hOct: _oct = std::max(0, std::min(7, _oct + h.a)); [self setNeedsDisplay:YES]; return;
        case hClose: _browse = bNone; _icon = -1; [self setNeedsDisplay:YES]; return;
        case hReveal: { NSString *dir = soundsDir(); [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil]; [[NSWorkspace sharedWorkspace] selectFile:nil inFileViewerRootedAtPath:dir]; return; }
        case hAudition: [_host setAuditionOn:![_host auditionOn]]; [self setNeedsDisplay:YES]; return;
        case hKeys: { int vel = 100; int n = [self noteAt:p vel:&vel]; if (n < 0 || n > 127) return; if (_keyHeld >= 0) [_host keyUp:_keyHeld]; _keyHeld = n; [_host keyDown:n velocity:vel]; _dragKind = 9; [self setNeedsDisplay:YES]; return; }
    }
}
- (void)dragTo:(NSPoint)p {
    if (_drag < 0) return;
    const float n = (p.x - _dragR.origin.x) / std::max<CGFloat>(1, _dragR.size.width);
    [_host set:_drag to:_dragKind == 1 ? std::max(0.0f, std::min(100.0f, n * 100)) : valueOf(_drag, n)];
}
- (void)mouseDragged:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (_dragKind == 9 && _keyHeld >= 0) { int vel = 100; int n = [self noteAt:p vel:&vel]; if (n >= 0 && n != _keyHeld) { [_host keyUp:_keyHeld]; _keyHeld = n; [_host keyDown:n velocity:vel]; [self setNeedsDisplay:YES]; } return; }   // a slide across the keys
    if (_drag < 0) return;
    if (e.modifierFlags & NSEventModifierFlagShift) { const float n = normOf(_drag, [self get:_drag]) + (p.x - _lastX) / std::max<CGFloat>(1, _dragR.size.width) / 8; [_host set:_drag to:_dragKind == 1 ? n * 100 : valueOf(_drag, n)]; }
    else [self dragTo:p];
    _lastX = p.x; [self setNeedsDisplay:YES];
}
- (void)mouseUp:(NSEvent *)e {
    if (_dragKind == 9) { if (_keyHeld >= 0) [_host keyUp:_keyHeld]; _keyHeld = -1; _dragKind = 0; [self setNeedsDisplay:YES]; return; }
    if (_drag >= 0) { [_host gesture:_drag begin:NO]; _drag = -1; [self setNeedsDisplay:YES]; }
}
- (void)scrollWheel:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil]; [self displayIfNeeded];
    for (auto it = _hots.rbegin(); it != _hots.rend(); ++it) if (CGRectContainsPoint(it->r, p)) {
        if (it->kind != hBar) return;
        const int prm = it->a; const float step = e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002f : 0.01f);
        [_host set:prm to:it->b == 1 ? [self get:prm] + step * 100 : valueOf(prm, normOf(prm, [self get:prm]) + step)]; [self setNeedsDisplay:YES]; return;
    }
}
// ---------------------------------------------------------------- a sound dropped on a slot
- (NSURL *)soundIn:(id<NSDraggingInfo>)info {
    NSArray<NSURL *> *urls = [info.draggingPasteboard readObjectsForClasses:@[[NSURL class]] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
    static NSArray *exts = @[@"wav", @"wave", @"aif", @"aiff", @"aifc", @"mp3", @"m4a", @"aac", @"flac", @"caf", @"ogg"];
    for (NSURL *u in urls) if ([exts containsObject:u.pathExtension.lowercaseString]) return u;
    return nil;
}
- (int)slotUnder:(id<NSDraggingInfo>)info { NSPoint p = [self convertPoint:info.draggingLocation fromView:nil]; return _browse == bNone && _tab == tSampler && CGRectContainsPoint([self slotRect:1], p) ? 1 : (_browse == bShots ? _forSlot : 0); }
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)info { if (![self soundIn:info]) return NSDragOperationNone; _dropSlot = [self slotUnder:info]; [self setNeedsDisplay:YES]; return NSDragOperationCopy; }
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)info { if (![self soundIn:info]) return NSDragOperationNone; int s = [self slotUnder:info]; if (s != _dropSlot) { _dropSlot = s; [self setNeedsDisplay:YES]; } return NSDragOperationCopy; }
- (void)draggingExited:(id<NSDraggingInfo>)info { _dropSlot = -1; [self setNeedsDisplay:YES]; }
- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)info { return [self soundIn:info] != nil; }
- (BOOL)performDragOperation:(id<NSDraggingInfo>)info {
    NSURL *u = [self soundIn:info]; const int s = _dropSlot < 0 ? 0 : _dropSlot; _dropSlot = -1; [self setNeedsDisplay:YES];
    return u && [self loadFile:u slot:s];
}
- (BOOL)loadFile:(NSURL *)url slot:(int)s {
    std::vector<float> x; double rate = 0;
    if (![_host readSoundAt:url into:x rate:rate] || x.empty()) { [self say:@"COULD NOT READ THAT SOUND"]; return NO; }
    const size_t n = std::min(x.size(), (size_t)(kChipSlotMaxSeconds * rate));
    std::vector<char> msg(sizeof(ChipSlotFileHead) + n * sizeof(float)); ChipSlotFileHead h; memset(&h, 0, sizeof h);
    h.slot = (unsigned)s; h.frames = (unsigned)n; h.rate = (float)rate; strncpy(h.name, url.lastPathComponent.UTF8String, sizeof h.name - 1);
    memcpy(msg.data(), &h, sizeof h); memcpy(msg.data() + sizeof h, x.data(), n * sizeof(float));
    if (![_host setProperty:kChipProperty_SlotFile data:msg.data() size:(UInt32)msg.size()]) return NO;
    if ([self get:kcBlend] < 1) [_host change:kcBlend to:50];
    _tab = tSampler; _browse = bNone; _icon = -1; [self say:[NSString stringWithFormat:@"SLOT %@: %@", s ? @"B" : @"A", url.lastPathComponent.uppercaseString]]; return YES;
}
@end
