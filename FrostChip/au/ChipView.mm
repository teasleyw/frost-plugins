// FROST CHIP's older screens, behind the LEAD DESK's icons, drawn in code (no image files): THE CLOUD (the main screen),
// SOUNDS + KNOBS (every factory sound as a button, on six pages, and every control as a row in three columns: a trackbar
// to drag -- double-click = default, Shift = fine, scroll = nudge -- a row of choices, a checkbox, or a spin box; the third
// column is the GENESIS FM chip with a drawing of how its four operators are hooked up, the GAME BOY wave in a box you draw
// your own wave in, and the picture), 3D HANDS (a ROOM to stand the sound in round your head, a WAVE LAND to drive a path
// across, a ball to SCULPT: au/ChipHands.hpp), DRUMS and YOUR SOUND. Across the top of each: the sound itself drawn in one
// of five 3D views (au/ChipScene.hpp) in one of three scenes, framed sunken, and it can be GRABBED -- drag it sideways for
// tone, up and down for brightness, scroll for space. Every 3D move is a control, so FL records and draws it as automation.
// The look is WINDOWS 95, the same as the LEAD DESK (owner, 2026-11-30: "Windows 95 too"): a navy title bar, the grey face,
// raised panels and buttons, sunken fields, Tahoma, every word 13 pt or more (FrostSuite "Readable windows"). The kit is
// au/win95.h, shared with au/ChipDesk.mm. The scene changes only the pictures; the controls look the same in all three.
// He is colour-blind: what is chosen is a SUNKEN NAVY block with white words (and a drawn ▶ where it fits) among raised grey
// ones with black words -- told by lightness and shape, never by hue; a switch is a checkbox with a drawn tick and the word
// ON or OFF.
#import <Cocoa/Cocoa.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <AudioToolbox/AudioToolbox.h>
#include "../src/chip_params.h"
#include "ChipScene.hpp"
#include "../src/chip.hpp"
#include "ChipHands.hpp"
#include "ChipCloud.hpp"
#include "host_window.h"
#import "ChipDesk.h"                                          // the LEAD DESK: the screen the window opens on
#include "win95.h"                                            // the Windows 95 kit: palette, raised / sunken, ticks, marks
#include <functional>
#include "../../FrostSuite/kit/live_au.hpp"                  // frost::live: every call into the plugin goes through with()
static void chipViewsAUGone(void *au);                        // below; frost::live::gone calls it (onGone, in init)
static NSHashTable *chipLiveViews() { static NSHashTable *t; static dispatch_once_t o; dispatch_once(&o, ^{ t = [NSHashTable weakObjectsHashTable]; }); return t; }
#include <cmath>
#include <vector>
#include "../../FrostSuite/kit/window_size.h"   // every Frost window can be resized: its grip, its saved size (SUITE.md rule 1)

#define VIEW_CLASS FrostChipView_15
#define FACTORY_CLASS FrostChipViewFactory_15
using namespace w95;

static const CGFloat W = 1386, H = 774;                    // the window; across its top, the title bar (4..38) and the picture
// the picture: 462 x 64 pixels shown 3x from y 10, seen through a sunken frame (its top 32 rows, sky, sit under the title bar)
static const NSRect kPicFrame = NSMakeRect(4, 40, W - 8, 164), kPicHit = NSMakeRect(6, 42, W - 12, 160);
static const CGFloat kPicY = 10, kPicMid = 122, kGrabSpan = 62;    // the grab's cross-hair: 62 px up or down = +-100
static const CGFloat kPresetX = 18, kLayerY = 240, kPageY = 301, kPresetY = 338, kPresetW = 150, kPresetH = 22;     // the sounds: song layers, then the page's sounds
static const CGFloat kLeftR = 476, kRightL = 494, kRightR = 1374, kPanelTop = 206;
static const NSRect kLeftPanel = NSMakeRect(6, kPanelTop, kLeftR - 6, H - 6 - kPanelTop), kRightPanel = NSMakeRect(kRightL, kPanelTop, kRightR - kRightL, H - 6 - kPanelTop);
static const CGFloat kColA = 502, kColB = 788, kColC = 1080, kRowsY = 210, kRowH = 26, kHeadH = 32, kColW = 282;   // the controls
static const CGFloat kBarDX = 108, kBarW = 90, kValDX = 206, kSegW = 166;     // a row: its name, then its trackbar / spin box, then its value
static const CGFloat kAudX = 16, kAudY = 748;
static const CGFloat kAlgoH = 80, kDrawH = 92;            // the operator drawing and the wave-drawing box
static const CGFloat kStageH = 226, kStageW = 272;         // a 3D HANDS stage (its picture is 136 x 111 shown 2x)
static const CGFloat kModeX = 270, kModeW = 100;           // the KNOBS | 3D HANDS switch, bottom left
static const CGFloat kNoteY = 712;                         // the kit's and HELD KEYS' notes, under columns A and B

enum { rkHeader = 0, rkSlider, rkSeg, rkToggle, rkStepper, rkChip, rkAlgo, rkDraw, rkRoom, rkLand, rkSculpt, rkUse, rkTool, rkStart };
enum { stNone = 0, stRoom, stLand, stSculpt, stGrab, stCloud };      // what a drag is moving
enum { toolShape = 0, toolSmooth, toolTurn };
struct Row { int kind; int param; const char *label; CGFloat x, y, h; };

static std::vector<Row> buildRows(bool hands) {
    struct Def { int kind, param; const char *label; };
    static const Def a[] = {
        {rkHeader, -1, "WAVE"}, {rkChip, kcWave, ""}, {rkSeg, kcWave, "NES WAVE"}, {rkSeg, kcDuty, "PULSE WIDTH"}, {rkSlider, kcDutyCycle, "WIDTH CYCLE"},
        {rkHeader, -1, "VOLUME"}, {rkSlider, kcAttack, "ATTACK"}, {rkSlider, kcDecay, "DECAY"}, {rkSlider, kcSustain, "SUSTAIN"},
        {rkSlider, kcRelease, "RELEASE"}, {rkSlider, kcLevel, "LEVEL"},
        {rkHeader, -1, "EXTRAS"}, {rkToggle, kcCrunch, "CRUNCH"}, {rkSlider, kcDetune, "DETUNE"}, {rkSlider, kcEchoLevel, "ECHO"}, {rkSlider, kcEchoTime, "ECHO TIME"},
        {rkSlider, kcShimmer, "SHIMMER"}, {rkSlider, kcSpread, "SPREAD"},
    };
    static const Def b[] = {
        {rkHeader, -1, "PITCH"}, {rkSlider, kcSlideFrom, "SLIDE FROM"}, {rkSlider, kcSlideTime, "SLIDE TIME"}, {rkSlider, kcSweep, "SWEEP ST/SEC"},
        {rkSlider, kcVibDepth, "VIBRATO"}, {rkSlider, kcVibRate, "VIB RATE"}, {rkSlider, kcVibDelay, "VIB DELAY"}, {rkToggle, kcMono, "ONE NOTE"}, {rkSlider, kcGlide, "GLIDE"},
        {rkHeader, -1, "ARP"}, {rkStepper, kcArp, "PATTERN"}, {rkSlider, kcArpSpeed, "NOTES A SEC"}, {rkToggle, kcArpLoop, "LOOP"}, {rkStepper, kcArpSync, "MATCH BPM"},
        {rkHeader, -1, "NOISE"}, {rkSlider, kcNoiseLayer, "NOISE LAYER"}, {rkToggle, kcNoiseMetal, "METAL"}, {rkToggle, kcKit, "DRUM KIT"},
    };
    static const Def c[] = {
        {rkHeader, -1, "GENESIS FM"}, {rkStepper, kcFmAlgo, "HOOK-UP"}, {rkAlgo, kcFmAlgo, ""}, {rkStepper, kcFmRatioA, "OP 1 PITCH"}, {rkStepper, kcFmRatioB, "OP 2 PITCH"},
        {rkStepper, kcFmRatioC, "OP 3 PITCH"}, {rkSlider, kcFmDepth, "BRIGHTNESS"}, {rkSeg, kcFmFeedback, "FEEDBACK"}, {rkSlider, kcFmFall, "BRIGHT FALL"},
        {rkHeader, -1, "GAME BOY WAVE"}, {rkStepper, kcWaveShape, "SHAPE"}, {rkDraw, kcWaveShape, ""},
        {rkHeader, -1, "PICTURE"}, {rkSeg, kcScene, "SCENE"}, {rkStepper, kcView, "3D VIEW"},
        {rkToggle, kcKitOuts, "DRUM OUTS"},             // the kit: each drum out of its own output (here because the NOISE column is full)
    };
    // 3D HANDS
    static const Def ha[] = {
        {rkHeader, -1, "ROOM"}, {rkRoom, -1, ""}, {rkSlider, kcRoomX, "LEFT RIGHT"}, {rkSlider, kcRoomFront, "FRONT BACK"}, {rkSlider, kcRoomHeight, "HEIGHT"},
        {rkStepper, kcRoomOrbit, "CIRCLE YOU"},
        {rkHeader, -1, "GRAB THE PICTURE"}, {rkSlider, kcGrabTone, "TONE"}, {rkSlider, kcGrabBright, "BRIGHT"}, {rkSlider, kcGrabSpace, "SPACE"},
    };
    static const Def hb[] = {
        {rkHeader, -1, "WAVE LAND"}, {rkLand, -1, ""}, {rkUse, 6, "PLAY IT"}, {rkSlider, kcLandPlace, "PLACE"}, {rkSlider, kcLandTilt, "TILT"},
        {rkStepper, kcLandTravel, "TRAVEL"}, {rkSlider, kcLandSpan, "TRAVEL WIDTH"},
    };
    static const Def hc[] = {
        {rkHeader, -1, "SCULPT"}, {rkSculpt, -1, ""}, {rkUse, 7, "PLAY IT"}, {rkTool, -1, "HAND"}, {rkStart, -1, "START"},
        {rkSlider, kcSculptDepth, "DENT SIZE"}, {rkSlider, kcSculptTilt, "TIP"}, {rkSlider, kcSculptSpin, "TURN"},
    };
    std::vector<Row> rows;
    auto col = [&](const Def *d, size_t n, CGFloat x) {
        CGFloat y = kRowsY;
        for (size_t i = 0; i < n; i++) {
            const int k = d[i].kind;
            CGFloat h = k == rkHeader ? kHeadH : k == rkAlgo ? kAlgoH : k == rkDraw ? kDrawH : (k == rkRoom || k == rkLand || k == rkSculpt) ? kStageH : kRowH;
            rows.push_back({k, d[i].param, d[i].label, x, y + h / 2, h}); y += h;
        }
    };
    if (hands) { col(ha, sizeof ha / sizeof *ha, kColA); col(hb, sizeof hb / sizeof *hb, kColB); col(hc, sizeof hc / sizeof *hc, kColC); }
    else { col(a, sizeof a / sizeof *a, kColA); col(b, sizeof b / sizeof *b, kColB); col(c, sizeof c / sizeof *c, kColC); }
    return rows;
}
static const std::vector<Row> &rows(bool hands) { static std::vector<Row> r[2] = {buildRows(false), buildRows(true)}; return r[hands ? 1 : 0]; }
static const Row *rowOf(int kind, bool hands = false) { for (const Row &r : rows(hands)) if (r.kind == kind) return &r; return nullptr; }
static NSRect stageRect(const Row &r) { return NSMakeRect(r.x, r.y - r.h / 2 + 2, kStageW, kStageH - 4); }
// ---------------------------------------------------------------- the MAIN screen: the cloud over the village
// The picture (462 x 258 pixels shown 3x) fills a sunken frame under the title bar. Across the bottom of the sky a raised
// board holds the few simple things: four shapes, SHAPE / BEND / SYNC, CHIP STEPS, and whether a click plays a note.
// Everything else -- the 229 sounds, every knob, the 3D HANDS, the DRUMS, YOUR SOUND -- is one click away behind the
// buttons in the title bar; BACK TO THE CLOUD comes home. A status bar along the bottom says what the keys play.
static const NSRect kCloudFrame = NSMakeRect(4, 40, W - 8, H - 70);           // the picture's sunken frame
static const NSRect kCloudHit = NSMakeRect(140, 50, W - 280, 400);          // press the cloud here to bend it
static const CGFloat kBoardY = 480, kBoardH = 96, kShapeX = 34, kShapeW = 116, kShapeGap = 8;
static const NSRect kBoard = NSMakeRect(16, kBoardY - 30, W - 32, kBoardH + 30);
static const NSRect kMenuBtn[2] = {NSMakeRect(1096, 8, 160, 26), NSMakeRect(1264, 8, 110, 26)};   // SOUNDS + KNOBS, 3D HANDS
static const NSRect kDrumsBtn = NSMakeRect(996, 8, 92, 26), kYourBtn = NSMakeRect(858, 8, 130, 26), kDeskBtn = NSMakeRect(730, 8, 120, 26);   // DRUMS, YOUR SOUND, LEAD DESK
// in the title bar of the other screens: LEAD DESK, BACK TO THE CLOUD, and straight across (DRUMS, or SOUNDS + KNOBS on DRUMS)
static const NSRect kDeskBtnOld = NSMakeRect(908, 8, 120, 26), kBackBtn = NSMakeRect(1036, 8, 170, 26), kSideBtn = NSMakeRect(1214, 8, 160, 26);
static const NSRect kHearBox = NSMakeRect(1180, kBoardY + 16, 182, 24);     // A CLICK PLAYS A NOTE, on the board
static const NSRect kNowField = NSMakeRect(6, H - 28, 900, 22), kDropField = NSMakeRect(910, H - 28, W - 916, 22);   // the status bar
static const char *kShapeNames[4] = {"SINE", "TRIANGLE", "SQUARE", "SAW"};
static NSRect shapeBtn(int i) { return NSMakeRect(kShapeX + i * (kShapeW + kShapeGap), kBoardY + 10, kShapeW, kBoardH - 20); }
static const std::vector<Row> &mainRows() {
    static std::vector<Row> r = {
        {rkSlider, kcShape, "SHAPE", 540, kBoardY + 28, kRowH}, {rkSlider, kcShapeBend, "BEND", 880, kBoardY + 28, kRowH},
        {rkSlider, kcShapeSync, "SYNC", 540, kBoardY + 68, kRowH}, {rkToggle, kcCrunch, "CHIP STEPS", 880, kBoardY + 68, kRowH},
    };
    return r;
}
// the SOUND CHIP row: NES, GENESIS, GAME BOY and 3D (WAVE LAND or SCULPT), the whole column wide
static const char *kChips[4] = {"NES", "GENESIS", "GAME BOY", "3D"};
static const char *kTools[3] = {"SHAPE", "SMOOTH", "TURN"}, *kStarts[4] = {"BALL", "SPIKES", "RIDGES", "LUMPS"};

// which factory sound sits in which cell
struct Cell { int preset; CGFloat x, y; };
//   ADVENTURE   instruments | sound effects (two columns)        CASTLE     leads | keys and chords | bass and drums
//   CASTLE FX   the castle sound effects, three columns          GENESIS    leads | keys and chords | bass and drums
//   GAME BOY    leads | keys and chords | bass and drums         the song layers show on every page
//   JUNGLE      leads | pads and keys | bass and drums
enum { kNumPages = 6 };
static const char *kPages[kNumPages] = {"ADVENTURE", "CASTLE", "CASTLE FX", "GENESIS", "GAME BOY", "JUNGLE"};
static const char *kHeads[kNumPages][3] = {{"INSTRUMENTS", "SOUND EFFECTS", ""}, {"LEADS", "KEYS CHORDS", "BASS DRUMS"}, {"SOUND EFFECTS", "", ""},
                                           {"LEADS", "KEYS CHORDS", "BASS DRUMS"}, {"LEADS", "KEYS CHORDS", "BASS DRUMS"}, {"LEADS", "PADS KEYS", "BASS DRUMS"}};
static int pageOf(int preset) {
    switch (kChipPresets[preset].group) {
        case cgInstrument: case cgEffect: return 0;
        case cgCastleLead: case cgCastleKeys: case cgCastleLow: return 1;
        case cgCastleEffect: return 2;
        case cgGenLead: case cgGenKeys: case cgGenLow: return 3;
        case cgGbLead: case cgGbKeys: case cgGbLow: return 4;
        case cgJungleLead: case cgJungleKeys: case cgJungleLow: return 5;
        default: return -1;
    }
}
static std::vector<Cell> buildCells(int page) {
    std::vector<int> col[3], lay, fx;
    static const int threeCols[kNumPages][3] = {{-1, -1, -1}, {cgCastleLead, cgCastleKeys, cgCastleLow}, {-1, -1, -1}, {cgGenLead, cgGenKeys, cgGenLow}, {cgGbLead, cgGbKeys, cgGbLow}, {cgJungleLead, cgJungleKeys, cgJungleLow}};
    for (int i = 0; i < kNumChipPresets; i++) {
        int g = kChipPresets[i].group;
        if (g == cgLayer) lay.push_back(i);
        else if (page == 0 && g == cgInstrument) col[0].push_back(i);
        else if (page == 0 && g == cgEffect) fx.push_back(i);
        else if (page == 2 && g == cgCastleEffect) fx.push_back(i);
        else for (int k = 0; k < 3; k++) if (g == threeCols[page][k]) col[k].push_back(i);
    }
    int first = page == 0 ? 1 : 0, cols = page == 0 ? 2 : 3;          // the effects fill the columns after the instruments', evenly
    if (!fx.empty()) { size_t per = (fx.size() + cols - 1) / cols; for (size_t i = 0; i < fx.size(); i++) col[first + i / per].push_back(fx[i]); }
    std::vector<Cell> c;
    for (size_t i = 0; i < lay.size(); i++) c.push_back({lay[i], kPresetX + kPresetW * (i % 3), kLayerY + (i / 3) * kPresetH});      // the song layers, three across
    for (int k = 0; k < 3; k++) for (size_t i = 0; i < col[k].size(); i++) c.push_back({col[k][i], kPresetX + kPresetW * k, kPresetY + i * kPresetH});
    return c;
}
static const std::vector<Cell> &cells(int page) { static std::vector<Cell> c[kNumPages] = {buildCells(0), buildCells(1), buildCells(2), buildCells(3), buildCells(4), buildCells(5)}; return c[std::max(0, std::min(kNumPages - 1, page))]; }
static NSRect cellRect(const Cell &c) { return NSMakeRect(c.x, c.y, kPresetW - 2, kPresetH - 2); }

static void fill(NSRect r) { NSRectFillUsingOperation(r, NSCompositingOperationSourceOver); }   // NSRectFill ignores a colour's alpha
// ---------------------------------------------------------------- words
// Microsoft Sans Serif, as Windows 95's dialogs drew them (Tahoma Bold for names on buttons and headers), never under 13 pt.
// tools/au_check.mm's record of the words drawn (FrostSuite "Readable windows"): while startWords: has a list open, every
// word text() draws goes in it with its size, its box and its room (gRoom: the button or field it must fit). gWordsWhat 9
// plants the sweep's control: a 10 pt word, two words drawn on each other and one too long for its box (all three flagged).
static int gWordsWhat = 0; static NSMutableArray<NSDictionary *> *gWords; static NSRect gRoom = NSZeroRect;
static NSFont *vfont(CGFloat size, bool bold) { return uiFont(size, bold); }       // the desk's faces (win95.h): one lettering for the whole plugin
static CGFloat textW(NSString *s, CGFloat size, bool bold) { return [s sizeWithAttributes:@{NSFontAttributeName: vfont(std::max<CGFloat>(13, size), bold)}].width; }
static void textAt(NSString *s, CGFloat x, CGFloat y, CGFloat size, NSColor *c, int align, BOOL bold) {    // no floor: only the planted control uses it bare
    if (!s.length) return;
    NSDictionary *at = @{NSFontAttributeName: vfont(size, bold), NSForegroundColorAttributeName: c};
    NSSize sz = [s sizeWithAttributes:at];
    CGFloat ox = align == 0 ? -sz.width / 2 : (align < 0 ? 0 : -sz.width);
    if (gWords) [gWords addObject:@{@"text": s, @"size": @(size), @"box": [NSValue valueWithRect:NSMakeRect(x + ox, y - sz.height / 2, sz.width, sz.height)], @"room": [NSValue valueWithRect:gRoom]}];
    [s drawAtPoint:NSMakePoint(x + ox, y - sz.height / 2) withAttributes:at];
}
static void text(NSString *s, CGFloat x, CGFloat y, CGFloat size, NSColor *c, int align = -1, BOOL bold = NO) {   // align: -1 left, 0 centre, 1 right
    textAt(s, x, y, std::max<CGFloat>(13, size), c, align, bold);
}
// words lettered over a picture: white on a black drop a step down and right (the sweep lets a word's own drop sit under it)
static void overPicture(NSString *s, CGFloat x, CGFloat y, int align, NSColor *face = nil, NSColor *drop = nil) {
    // a full black outline (eight steps round it, drawn outside the word sweep: they are the same word) so it reads on any picture
    { NSMutableArray *was = gWords; gWords = nil;
      for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) if (dx || dy) text(s, x + dx, y + dy, 13, drop ?: rgb(kBlack), align, YES);
      gWords = was; }
    text(s, x, y, 13, face ?: rgb(kHi), align, YES);
}
// a name somebody chose (a dropped file) cut to `w` with ".." so it never runs out of its field
static NSString *fitTo(NSString *s, CGFloat w, bool bold) {
    if (textW(s, 13, bold) <= w) return s;
    NSString *t = s; while (t.length > 1 && textW([t stringByAppendingString:@".."], 13, bold) > w) t = [t substringToIndex:t.length - 1];
    return [t stringByAppendingString:@".."];
}
static void plantWords() {                                     // the sweep's control (gWordsWhat 9): it must flag all three
    textAt(@"PLANTED 10 PT", 600, 300, 10, rgb(kInk), -1, NO);
    textAt(@"PLANTED ON", 600, 330, 13, rgb(kInk), -1, NO); textAt(@"TOP OF IT", 640, 332, 13, rgb(kInk), -1, NO);
    gRoom = NSMakeRect(600, 350, 40, 20); textAt(@"TOO LONG FOR ITS BOX", 600, 360, 13, rgb(kInk), -1, NO); gRoom = NSZeroRect;
}
// ---------------------------------------------------------------- the Windows 95 pieces this window draws
// a panel's or a column's name: bold, with an etched line running on to the right of it (a group box's top)
// `sub`: smaller plain words after the name, before the line (the line starts past them, never through them)
static void heading(NSString *s, CGFloat x, CGFloat y, CGFloat right, CGFloat size = 14, NSString *sub = nil) {
    text(s, x, y, size, rgb(kInk), -1, YES);
    CGFloat lx = x + textW(s, size, true) + 8;
    if (sub) { text(sub, lx + 4, y, 13, rgb(kInk)); lx += 4 + textW(sub, 13, false) + 8; }
    if (right - lx > 8) { hline(lx, y + 1, right - lx, kShadow); hline(lx, y + 2, right - lx, kHi); }
}
// a block that is chosen or not: chosen = pushed in, navy, white words, and a drawn ▶ when it fits; not chosen = a raised
// grey button with black words. Dimmed (it does nothing with the present settings, but still works): grey words, a grey
// fill when chosen. Bold when chosen and it fits, else regular.
static void block(NSRect q, NSString *t, BOOL on, BOOL dim = NO, int align = 0) {
    const CGFloat bw = textW(t, 13, true), rw = textW(t, 13, false);
    const BOOL mark = on && q.size.width - 18 >= rw;
    const CGFloat l = mark ? 15 : 4, room = q.size.width - l - 3;
    const BOOL bold = on && bw <= room;
    if (on) { sunken(q, dim ? kShadow : kNavy); if (mark) chosenMark(q, rgb(kOnText)); } else raised(q);
    NSColor *ink = on ? rgb(kOnText) : rgb(dim ? kShadow : kInk);
    gRoom = q;
    if (align < 0) text(t, q.origin.x + l, NSMidY(q), 13, ink, -1, bold);
    else text(t, q.origin.x + l + room / 2, NSMidY(q), 13, ink, 0, bold);
    gRoom = NSZeroRect;
}
// a door to another screen, or an action: a raised button, black bold words, and a drawn ◀ (dir -1) or ▶ (dir 1) (0: none)
static void door(NSRect q, NSString *t, int dir, BOOL enabled = YES) {
    raised(q); NSColor *ink = rgb(enabled ? kInk : kShadow);
    const CGFloat tw = textW(t, 13, true), all = tw + (dir ? 13 : 0), x0 = NSMidX(q) - all / 2;
    gRoom = q;
    if (dir < 0) { arrowMark(CGPointMake(x0, NSMidY(q)), -1, ink); text(t, x0 + 13, NSMidY(q), 13, ink, -1, YES); }
    else if (dir > 0) { text(t, x0, NSMidY(q), 13, ink, -1, YES); arrowMark(CGPointMake(x0 + all, NSMidY(q)), 1, ink); }
    else text(t, NSMidX(q), NSMidY(q), 13, ink, 0, YES);
    gRoom = NSZeroRect;
}
// a checkbox: a sunken white box with a drawn tick when on; its name to the right (or the word ON / OFF)
static void checkBox(CGFloat x, CGFloat y, BOOL on, NSString *label, BOOL dim = NO, BOOL bold = YES) {
    NSRect b = NSMakeRect(x, y - 7, 14, 14); sunken(b, dim ? kFace : kField);
    if (on) tick(b, rgb(dim ? kShadow : kBlack));
    text(label, x + 21, y, 13, rgb(dim ? kShadow : kInk), -1, bold);
}
// the window's title bar: navy, the chip icon, "FROST CHIP - <name>" in bold white
static void titleBar(NSString *name) {
    [rgb(kNavy) setFill]; NSRectFill(NSMakeRect(4, 4, W - 8, 34));
    chipIcon(12, 10);
    text([@"FROST CHIP - " stringByAppendingString:name], 44, 21, 18, rgb(kHi), -1, YES);
}

@interface VIEW_CLASS : NSView <ChipDeskHost> {
    AudioUnit _au;
    AUEventListenerRef _listener;
    int _drag;            // control being dragged, -1 none
    CGFloat _lastX;
    BOOL _audition;       // clicking a sound plays it
    int _auditionNote;    // the key the last click is still holding, -1 none
    int _auditionSerial;
    int _loadSerial;      // the newest sound clicked: an older one still waiting for its one-shots gives way
    int _page;            // which page of sounds is showing
    BOOL _drawing; int _drawLast;     // drawing your own wave: the last column touched
    chipscene::State _scene;          // the last second or so of sound, as rows of ground
    ChipScope _scope; unsigned _lastCount;
    NSTimer *_timer; unsigned _frame;
    uint32_t _px[chipscene::SW * chipscene::SH];
    BOOL _hands;                      // the right side shows 3D HANDS, not the knobs
    int _tool;                        // the sculpt's hand: shape, smooth or turn
    int _stage;                       // what a drag is moving (stRoom ...), stNone
    NSPoint _from; float _fromA, _fromB; double _lastTheta;
    BOOL _holding;                    // a 3D drag is holding a note so you hear it change
    uint32_t _roomPx[chiphands::PW * chiphands::PH], _landPx[chiphands::PW * chiphands::PH], _sculptPx[chiphands::PW * chiphands::PH];
    ChipSculpt _sculptShown; float _sculptKey[4];     // what the sculpt picture was last drawn from
    int _menu;                        // 0 the CLOUD over the village, 1 the sounds and knobs (or 3D HANDS), 2 the DRUMS, 3 YOUR SOUND, 4 the LEAD DESK (it opens on it)
    NSView<ChipDeskView> *_desk;      // the LEAD DESK (au/ChipDesk.mm), laid over the window while _menu is 4
    int _drumSel;                     // DRUMS: the pad picked (0..11, KICK..CRASH)
    uint32_t _cloudPx[chipcloud::CW * chipcloud::CH], _villagePx[chipscene::SW * chipscene::SH];
    BOOL _dropHover;                  // a sound is being dragged over the window
    ChipYourSoundInfo _your;          // YOUR SOUND as the plugin last built it (name, both waves)
}
- (void)tick;
- (instancetype)initWithAU:(AudioUnit)au;
@end

static void listenerProc(void *ref, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) {
    [(__bridge VIEW_CLASS *)ref setNeedsDisplay:YES];
}

@implementation VIEW_CLASS

- (instancetype)initWithAU:(AudioUnit)au {
    if (!(self = [super initWithFrame:NSMakeRect(0, 0, W, H)])) return nil;
    _au = au; _drag = -1; _audition = YES; _auditionNote = -1; _drawLast = -1; _sculptKey[0] = -999;
    _hands = [self wave] == 6 || [self wave] == 7; _menu = 4;     // it opens on the LEAD DESK (2026-11-30)
    { int cur = [self presentPreset]; _page = cur >= 0 && cur < kNumChipPresets ? std::max(0, pageOf(cur)) : 0; }      // open on the page the loaded sound is on
    if (AUEventListenerCreate(listenerProc, (__bridge void *)self, CFRunLoopGetMain(), kCFRunLoopDefaultMode, 0.02, 0.02, &_listener) == noErr) {
        for (int i = 0; i < kcNumParams; i++) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_ParameterValueChange;
            e.mArgument.mParameter = {_au, (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
        for (AudioUnitPropertyID pid : {(AudioUnitPropertyID)kAudioUnitProperty_PresentPreset, (AudioUnitPropertyID)kChipProperty_UserWave, (AudioUnitPropertyID)kChipProperty_Sculpt}) {
            AudioUnitEvent e{}; e.mEventType = kAudioUnitEvent_PropertyChange;
            e.mArgument.mProperty = {_au, pid, kAudioUnitScope_Global, 0};
            AUEventListenerAddEventType(_listener, (__bridge void *)self, &e);
        }
    }
    __weak VIEW_CLASS *weak = self;                       // twelve new rows of ground a second
    _timer = [NSTimer timerWithTimeInterval:1.0 / 12 repeats:YES block:^(NSTimer *t) { [weak tick]; }];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
    [chipLiveViews() addObject:self];
    frost::live::onGone(chipViewsAUGone);
    [self registerForDraggedTypes:@[NSPasteboardTypeFileURL, @"NSFilenamesPboardType"]];     // drop any sound on the window
    memset(&_your, 0, sizeof _your); [self readYour];
    _desk = chipMakeDesk(self.bounds, self); _desk.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable; [self addSubview:_desk];
    return self;
}
// the plugin is going: stop the timer and the listener, and never call it again
- (void)auGone:(AudioUnit)u {
    if (u != _au) return;
    [_timer invalidate]; _timer = nil;
    if (_listener) { AUListenerDispose(_listener); _listener = nullptr; }
    _auditionNote = -1; _au = nullptr; [_desk hostGone];
}
- (void)viewDidMoveToWindow {
    if (!self.window) return;
    __weak NSView *weak = self;   // FL places its frame (the bar with the ✕) just after it adds the picture
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.25 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{ if (weak.window) frostKeepWithFL(weak); });
}
- (void)dealloc {
    [_timer invalidate];
    if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0);
    if (_listener) AUListenerDispose(_listener);
}
- (int)sceneNo { return std::max(0, std::min(2, (int)std::lround([self get:kcScene]))); }
// one more row of ground from the newest sound; if the host has stopped asking for sound the land settles
- (void)tick {
    UInt32 sz = sizeof _scope; chipscene::Slice sl; memset(&sl, 0, sizeof sl);
    AudioUnit u = _au; OSStatus got = -1;
    if (!frost::live::with(u, [&] { got = AudioUnitGetProperty(u, kChipProperty_Scope, kAudioUnitScope_Global, 0, &_scope, &sz); })) { [self auGone:u]; return; }
    if (got == noErr && _scope.count != _lastCount) {
        _lastCount = _scope.count; sl = chipscene::slice(_scope.samples, kChipScopeN, _scope.sampleRate, _scope.notes, _scope.gains);
    }
    chipscene::push(_scene, sl); _scene.time += 1.0 / 12; _frame++;
    if (_menu == 4) { [_desk tick]; return; }                   // the LEAD DESK draws itself
    if ([self readYour] && _menu == 3) [self setNeedsDisplay:YES];      // YOUR SOUND was (re)built: draw its new waves
    if (_menu == 0) { [self setNeedsDisplay:YES]; return; }     // the main screen: the cloud sways and rains, the village moves
    [self setNeedsDisplayInRect:kPicHit];                // the picture moves
    if (_hands && _menu == 1) {                           // the ball circling you and the path travelling move on their own
        if ([self get:kcRoomOrbit] >= 0.5f) [self setNeedsDisplayInRect:stageRect(*rowOf(rkRoom, true))];
        if ([self get:kcLandTravel] >= 0.5f) [self setNeedsDisplayInRect:stageRect(*rowOf(rkLand, true))];
    }
}
// the picture across the top: the sound in its 3D view, seen through a sunken frame under the title bar, its help lettered
// white on a black drop along its foot, and where it is GRABBED a cross-hair
- (void)drawScene {
    int scene = [self sceneNo], view = std::max(0, std::min(4, (int)std::lround([self get:kcView])));
    chipscene::render(_scene, scene, view, _px, [self get:kcGrabTone] / 100.0f, [self get:kcGrabBright] / 100.0f);
    sunken(kPicFrame, kBlack);
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef dp = CGDataProviderCreateWithData(nullptr, _px, sizeof _px, nullptr);
    CGImageRef img = CGImageCreate(chipscene::SW, chipscene::SH, 8, 32, chipscene::SW * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, dp, nullptr, false, kCGRenderingIntentDefault);
    CGContextSaveGState(g); CGContextClipToRect(g, kPicHit);
    CGContextSetInterpolationQuality(g, kCGInterpolationNone);          // hard pixels
    CGContextTranslateCTM(g, 0, kPicY + 3 * chipscene::SH); CGContextScaleCTM(g, 1, -1);
    CGContextDrawImage(g, CGRectMake(0, 0, W, 3 * chipscene::SH), img);
    CGContextRestoreGState(g);
    CGImageRelease(img); CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
    const CGFloat foot = NSMaxY(kPicHit) - 28;                         // above the OLD MAP's border (its bottom 15 pt), on every scene
    const char *vn = kChipParams[kcView].choices[view];
    overPicture([NSString stringWithFormat:@"3D VIEW: %s", vn], NSMaxX(kPicHit) - 24, foot, 1);
    // GRAB THE PICTURE: a cross-hair where it is held, and what it is doing
    float gx = [self get:kcGrabTone], gy = [self get:kcGrabBright], gs = [self get:kcGrabSpace];
    if (gx != 0 || gy != 0 || gs != 0 || _stage == stGrab) {
        CGFloat cx = W / 2 + gx / 100 * (W / 2 - 80), cy = kPicMid - gy / 100 * kGrabSpan, rr = 9 + gs / 100 * 16;
        for (int pass = 0; pass < 2; pass++) {
            NSColor *col = pass ? rgb(kHi) : rgb(kBlack); CGFloat o = pass ? 0 : 1.5;
            [col setStroke]; NSBezierPath *b = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - rr + o, cy - rr + o, 2 * rr, 2 * rr)]; b.lineWidth = 2.5; [b stroke];
            [col setFill]; fill(NSMakeRect(cx - rr - 8 + o, cy - 1 + o, 7, 2.5)); fill(NSMakeRect(cx + rr + 1 + o, cy - 1 + o, 7, 2.5)); fill(NSMakeRect(cx - 1 + o, cy - rr - 8 + o, 2.5, 7)); fill(NSMakeRect(cx - 1 + o, cy + rr + 1 + o, 2.5, 7));
        }
        overPicture([NSString stringWithFormat:@"GRAB:  TONE %@   BRIGHT %@   SPACE %@   (DOUBLE-CLICK TO LET GO)", [self valueText:kcGrabTone], [self valueText:kcGrabBright], [self valueText:kcGrabSpace]], 24, foot, -1);
    } else overPicture(@"DRAG THE PICTURE TO BEND THE SOUND, SCROLL ON IT FOR SPACE", 24, foot, -1);
}
// the top of the knobs, 3D HANDS, DRUMS and YOUR SOUND screens: the title bar with its doors, then the picture
- (void)drawTop {
    titleBar(_menu == 2 ? @"DRUMS" : _menu == 3 ? @"YOUR SOUND" : _hands ? @"3D HANDS" : @"SOUNDS + KNOBS");
    door(kDeskBtnOld, @"LEAD DESK", -1);
    door(kBackBtn, @"BACK TO THE CLOUD", -1);
    door(kSideBtn, _menu == 2 ? @"SOUNDS + KNOBS" : @"DRUMS", 1);      // straight across to the other screen
    [self drawScene];
}
// ---------------------------------------------------------------- the MAIN screen
// one cycle of the wave the sound is making now, -1..1, for the cloud: worked out from the controls (not the live output),
// so the cloud holds still and shows the shape itself, whether or not a key is down
- (void)cloudWave:(float *)w {
    const int N = chipcloud::NW; const int wave = [self wave]; std::vector<double> v(N);
    if (wave == 8) for (int i = 0; i < N; i++) v[i] = chipShapeAt([self get:kcShape], [self get:kcShapeBend], [self get:kcShapeSync], (double)i / (N - 1));
    else if (wave == 0) { static const double d[4] = {0.125, 0.25, 0.5, 0.75}; double du = d[std::max(0, std::min(3, (int)std::lround([self get:kcDuty])))]; for (int i = 0; i < N; i++) v[i] = (double)i / N < du ? 1 : -1; }
    else if (wave == 1) for (int i = 0; i < N; i++) { int k = i * 32 / N, s = k < 16 ? 15 - k : k - 16; v[i] = (s - 7.5) / 7.5; }
    else if (wave == 2) for (int i = 0; i < N; i++) v[i] = 2.0 * i / N - 1;
    else if (wave == 3) { int seed = (int)(_scene.time * 6); for (int i = 0; i < N; i++) v[i] = chipscene::hashf(i * 32 / N * 7 + seed * 131) * 2 - 1; }
    else if (wave == 4) {                                  // GENESIS FM, run to a steady cycle the way the engine runs it
        const unsigned char *feeds = kChipFmFeeds[std::max(0, std::min(7, (int)std::lround([self get:kcFmAlgo])))];
        const double r[4] = {chipFmRatio((int)std::lround([self get:kcFmRatioA])), chipFmRatio((int)std::lround([self get:kcFmRatioB])), chipFmRatio((int)std::lround([self get:kcFmRatioC])), 1.0};
        static const double fbAmt[8] = {0, 0.12, 0.25, 0.42, 0.65, 0.95, 1.35, 1.9};
        const double index = [self get:kcFmDepth] / 100.0 * 7.0 / (2 * chip::kPi), fb = fbAmt[std::max(0, std::min(7, (int)std::lround([self get:kcFmFeedback])))] / (2 * chip::kPi);
        double ph[4] = {0, 0, 0, 0}, f0 = 0, f1 = 0;
        for (int n = 0; n < 3 * N; n++) {
            double in[4] = {0, 0, 0, 0}, heard = 0;
            for (int o = 0; o < 4; o++) {
                double x = o == 0 ? ph[0] + fb * 0.5 * (f0 + f1) : ph[o] + in[o], out = std::sin(2 * chip::kPi * x);
                if (o == 0) { f1 = f0; f0 = out; }
                if (feeds[o]) { for (int t = 1; t < 4; t++) if (feeds[o] & (1 << t)) in[t] += index * out; } else heard += out;
                ph[o] += r[o] / N; ph[o] -= std::floor(ph[o]);
            }
            if (n >= 2 * N) v[n - 2 * N] = heard;
        }
    } else if (wave == 5) { ChipUserWave g = [self shownWave]; for (int i = 0; i < N; i++) v[i] = (g.v[i * 32 / N] - 7.5) / 7.5; }
    else if (wave == 6) {                                  // WAVE LAND where the path stands (not travelling)
        double pos = [self get:kcLandPlace] / 100.0 * 11.0, tilt = [self get:kcLandTilt] / 100.0;
        unsigned char rows[12][32]; for (int r = 0; r < 12; r++) chipWaveShape(kChipLandRow[r], rows[r]);
        for (int i = 0; i < N; i++) { int k = i * 32 / N; double rr = std::max(0.0, std::min(11.0, pos + tilt * (k / 31.0 - 0.5) * 8.0)); int a = std::min(10, (int)rr); double f = rr - a; v[i] = rows[a][k] * (1 - f) + rows[a + 1][k] * f; }
    } else {                                               // SCULPT: the ball's outline
        double o[chip::kLinN]; chip::Engine::sculptOutline([self sculptNow], [self get:kcSculptDepth], [self get:kcSculptTilt], [self get:kcSculptSpin], o);
        for (int i = 0; i < N; i++) { double x = (double)i / N * chip::kLinN; int k = (int)x; double f = x - k; v[i] = o[k % chip::kLinN] * (1 - f) + o[(k + 1) % chip::kLinN] * f; }
    }
    double mean = 0, peak = 0; for (double x : v) mean += x / N;
    for (double &x : v) { x -= mean; peak = std::max(peak, std::fabs(x)); }
    for (int i = 0; i < N; i++) w[i] = peak > 1e-6 ? (float)(v[i] / peak) : 0.0f;
}
- (void)drawMain {
    const int scene = [self sceneNo];
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    raised(self.bounds);
    titleBar(@"THE CLOUD");
    door(kDeskBtn, @"LEAD DESK", -1);
    door(kYourBtn, @"YOUR SOUND", 1);
    door(kDrumsBtn, @"DRUMS", 1);
    door(kMenuBtn[0], @"SOUNDS + KNOBS", 1);
    door(kMenuBtn[1], @"3D HANDS", 1);
    // ---- the picture: the village (the live sound as hills, the first 3D view) under the cloud, in a sunken frame
    chipscene::gBare = true; chipscene::render(_scene, scene, 0, _villagePx, [self get:kcGrabTone] / 100.0f, [self get:kcGrabBright] / 100.0f); chipscene::gBare = false;
    float w[chipcloud::NW]; [self cloudWave:w];
    chipcloud::render(_cloudPx, _villagePx, scene, _scene.time, w, _scene.rows[0].amount);
    sunken(kCloudFrame, kBlack);
    {
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGDataProviderRef dp = CGDataProviderCreateWithData(nullptr, _cloudPx, sizeof _cloudPx, nullptr);
        CGImageRef img = CGImageCreate(chipcloud::CW, chipcloud::CH, 8, 32, chipcloud::CW * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, dp, nullptr, false, kCGRenderingIntentDefault);
        CGContextSaveGState(g); CGContextClipToRect(g, NSInsetRect(kCloudFrame, 2, 2)); CGContextSetInterpolationQuality(g, kCGInterpolationNone);
        CGContextTranslateCTM(g, 0, H); CGContextScaleCTM(g, 1, -1); CGContextDrawImage(g, CGRectMake(0, 0, W, H), img);
        CGContextRestoreGState(g); CGImageRelease(img); CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
    }
    // ---- the status bar: what the keys play now, and that a sound can be dropped on the window
    const int wave = [self wave], cur = [self presentPreset];
    NSString *now = wave == 8 ? [NSString stringWithFormat:@"THE CLOUD IS YOUR WAVE:  %@", [self valueText:kcShape]]
                              : [NSString stringWithFormat:@"THE CLOUD IS YOUR WAVE:  %s%@", kChipParams[kcWave].choices[wave], cur >= 0 && cur < kNumChipPresets ? [NSString stringWithFormat:@"  (%s)", kChipPresets[cur].name] : @""];
    if ([self yourPlays]) now = [NSString stringWithFormat:@"THE KEYS PLAY YOUR SOUND:  %@ (8-BIT)", fitTo([self yourName], 560, false)];
    sunken(kNowField, kFace); sunken(kDropField, kFace);
    gRoom = kNowField; text(now, kNowField.origin.x + 8, NSMidY(kNowField), 13, rgb(kInk));
    gRoom = kDropField; text(@"DROP ANY SOUND HERE TO 8-BITIFY IT", kDropField.origin.x + 8, NSMidY(kDropField), 13, rgb(kInk)); gRoom = NSZeroRect;
    // ---- the board: a raised panel across the bottom of the sky, the drag's help as its name
    raised(kBoard);
    heading(@"DRAG THE CLOUD:  SIDEWAYS = SHAPE    UP / DOWN = BEND    SCROLL ON IT = SYNC    DOUBLE-CLICK = STRAIGHT AGAIN", kBoard.origin.x + 12, kBoard.origin.y + 14, NSMaxX(kBoard) - 12, 13);
    // ---- four shapes: the chosen one sunken navy with a ▶, its line and name white; the others raised grey, drawn black
    for (int i = 0; i < 4; i++) {
        NSRect q = shapeBtn(i); BOOL on = wave == 8 && std::fabs([self get:kcShape] - i * 100) < 0.5f;
        if (on) { sunken(q, kNavy); chosenMark(NSMakeRect(q.origin.x, NSMaxY(q) - 24, q.size.width, 20), rgb(kOnText)); } else raised(q);
        NSColor *ink = on ? rgb(kOnText) : rgb(kInk);
        NSBezierPath *ln = [NSBezierPath bezierPath]; NSRect ic = NSMakeRect(q.origin.x + 14, q.origin.y + 8, q.size.width - 28, 30);
        for (int k = 0; k <= 64; k++) {
            double u = k / 64.0, y = chipShapeAt(i * 100, 0, 0, std::min(u, 0.9999));
            NSPoint pt = NSMakePoint(ic.origin.x + u * ic.size.width, NSMidY(ic) - y * ic.size.height / 2);
            if (k == 0) [ln moveToPoint:pt]; else [ln lineToPoint:pt];
        }
        [ink setStroke]; ln.lineWidth = 3; ln.lineJoinStyle = NSLineJoinStyleRound; [ln stroke];
        gRoom = q; text(@(kShapeNames[i]), NSMidX(q) + (on ? 6 : 0), NSMaxY(q) - 14, 13, ink, 0, on); gRoom = NSZeroRect;
    }
    // ---- SHAPE, BEND, SYNC and CHIP STEPS, drawn like every other control
    for (const Row &r : mainRows()) {
        BOOL off = [self dimmed:r];
        gRoom = NSMakeRect(r.x - 1, r.y - 12, kBarDX - 5, 24); text(@(r.label), r.x, r.y, 13, rgb(off ? kShadow : kInk)); gRoom = NSZeroRect;
        if (r.kind == rkSlider) [self bar:r dim:off]; else [self toggle:r dim:off];
    }
    checkBox(kHearBox.origin.x, NSMidY(kHearBox), _audition, @"A CLICK PLAYS A NOTE");
}
// a press on the main screen: YES if it was taken (the rows below take the rest)
- (BOOL)mainDown:(NSPoint)p event:(NSEvent *)e {
    if (NSPointInRect(p, kDeskBtn)) { [self goMenu:4 hands:_hands]; return YES; }
    for (int i = 0; i < 2; i++) if (NSPointInRect(p, kMenuBtn[i])) { [self goMenu:1 hands:i == 1]; return YES; }
    if (NSPointInRect(p, kDrumsBtn)) { [self goMenu:2 hands:_hands]; return YES; }
    if (NSPointInRect(p, kYourBtn)) { [self goMenu:3 hands:_hands]; return YES; }
    for (int i = 0; i < 4; i++) if (NSPointInRect(p, shapeBtn(i))) {
        if ([self wave] != 8) [self change:kcWave to:8];
        [self change:kcShape to:i * 100];
        if (_audition) {                                  // play it for a moment, like a factory sound
            [self hold]; _holding = NO; int serial = _auditionSerial; __weak VIEW_CLASS *weak = self;
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 600 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ VIEW_CLASS *me = weak; if (me) [me release:serial]; });
        }
        [self setNeedsDisplay:YES]; return YES;
    }
    if (NSPointInRect(p, kHearBox)) { _audition = !_audition; if (!_audition) [self release:_auditionSerial]; [self setNeedsDisplay:YES]; return YES; }
    if (NSPointInRect(p, kCloudHit) && p.y < NSMinY(kBoard)) {
        if (e.clickCount == 2) { [self change:kcShapeBend to:0]; [self change:kcShapeSync to:0]; return YES; }
        if ([self wave] != 8) [self change:kcWave to:8];
        _stage = stCloud; _from = p; _fromA = [self get:kcShape]; _fromB = [self get:kcShapeBend];
        [self gesture:kcShape begin:YES]; [self gesture:kcShapeBend begin:YES]; [self hold]; return YES;
    }
    return NO;
}
// ---------------------------------------------------------------- the YOUR SOUND screen: a dropped recording, 8-bitified
// Owner 2026-11-23: "you should be able to drag a sound into frost chip to 8 bitify it". Drop a sound anywhere on the window
// (from Finder, or FL's browser if it hands the file over) or LOAD A SOUND; the keys then play it the way the chip would have
// (src/bitify.hpp). Both waves are drawn, as recorded and as the chip plays it. Every word here is 13 pt (FrostSuite
// "Readable windows"); on/off is told by the lever's place and its ON / OFF word, never by hue.
// Laid out like the DRUMS screen, round the panel's pillar (kLeftR..kRightL): the switches, buttons and notes in the left panel,
// the two waves (or the place to drop one) in the right.
static const CGFloat kYourL = 24, kYourColR = 466, kWaveL = 506, kWaveR = W - 24, kWaveH = 196, kWave1Y = 240, kWave2Y = 478;
static const NSRect kYourLoad = NSMakeRect(24, 560, 442, 32), kYourHear = NSMakeRect(24, 602, 214, 32), kYourForget = NSMakeRect(252, 602, 214, 32);
static const NSRect kYourZone = NSMakeRect(506, 240, W - 530, 434), kYourLoadBig = NSMakeRect(506 + (W - 530) / 2 - 150, 520, 300, 36);
static const CGFloat kYourBarX = 180;                // where the bars and levers start; their 13 pt names are lettered to the left
static const std::vector<Row> &yourRows() {
    static std::vector<Row> r = {
        {rkToggle, kcDrop, "THE KEYS PLAY IT", kYourBarX - kBarDX, 372, kRowH}, {rkToggle, kcDropMetal, "METAL BUZZ", kYourBarX - kBarDX, 410, kRowH},
        {rkSlider, kcDropNoise, "CHIP NOISE", kYourBarX - kBarDX, 448, kRowH}, {rkSlider, kcDropRate, "STEP RATE", kYourBarX - kBarDX, 486, kRowH},
    };
    return r;
}
static NSArray<NSString *> *kAudioExts() { return @[@"wav", @"wave", @"aif", @"aiff", @"aifc", @"mp3", @"m4a", @"aac", @"flac", @"caf", @"ogg"]; }
// a sound file as mono floats at its own rate, up to kChipYourMaxSeconds (ExtAudioFile reads every format macOS knows)
static bool readSound(NSURL *url, std::vector<float> &x, double &rate) {
    ExtAudioFileRef f = nullptr; if (ExtAudioFileOpenURL((__bridge CFURLRef)url, &f) != noErr || !f) return false;
    AudioStreamBasicDescription ff{}; UInt32 sz = sizeof ff; bool ok = false;
    if (ExtAudioFileGetProperty(f, kExtAudioFileProperty_FileDataFormat, &sz, &ff) == noErr && ff.mSampleRate > 0 && ff.mChannelsPerFrame > 0) {
        const UInt32 ch = ff.mChannelsPerFrame; rate = ff.mSampleRate;
        AudioStreamBasicDescription cf{}; cf.mSampleRate = rate; cf.mFormatID = kAudioFormatLinearPCM; cf.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
        cf.mChannelsPerFrame = ch; cf.mBitsPerChannel = 32; cf.mFramesPerPacket = 1; cf.mBytesPerFrame = cf.mBytesPerPacket = 4 * ch;
        if (ExtAudioFileSetProperty(f, kExtAudioFileProperty_ClientDataFormat, sizeof cf, &cf) == noErr) {
            const size_t most = (size_t)(kChipYourMaxSeconds * rate); std::vector<float> buf(4096 * ch); x.clear();
            while (x.size() < most) {
                UInt32 n = 4096; AudioBufferList bl; bl.mNumberBuffers = 1; bl.mBuffers[0] = {ch, (UInt32)(buf.size() * 4), buf.data()};
                if (ExtAudioFileRead(f, &n, &bl) != noErr || n == 0) break;
                for (UInt32 i = 0; i < n && x.size() < most; i++) { double a = 0; for (UInt32 c = 0; c < ch; c++) a += buf[i * ch + c]; x.push_back((float)(a / ch)); }
            }
            ok = !x.empty();
        }
    }
    ExtAudioFileDispose(f); return ok;
}
- (BOOL)readYour {                     // the plugin's newest YOUR SOUND info; YES when it changed
    ChipYourSoundInfo i; UInt32 sz = sizeof i;
    if (!_au || AudioUnitGetProperty(_au, kChipProperty_YourSoundInfo, kAudioUnitScope_Global, 0, &i, &sz) != noErr || i.version == _your.version) return NO;
    _your = i; return YES;
}
- (BOOL)yourHas { return _your.frames > 0; }
- (BOOL)yourPlays { return [self yourHas] && [self get:kcDrop] >= 0.5f; }
- (NSString *)yourName { char n[65] = {}; memcpy(n, _your.name, 64); return [[NSString stringWithUTF8String:n] ?: @"YOUR SOUND" uppercaseString]; }
// hand a sound file to the plugin and switch the keys over to it; NO if it could not be read
- (BOOL)loadYour:(NSURL *)url {
    std::vector<float> x; double rate = 0;
    if (!_au || !readSound(url, x, rate)) return NO;
    std::vector<char> blob(sizeof(ChipYourSoundHead) + x.size() * sizeof(float));
    ChipYourSoundHead h{(unsigned)x.size(), (float)rate, {}}; strncpy(h.name, url.URLByDeletingPathExtension.lastPathComponent.UTF8String ?: "", sizeof h.name - 1);
    memcpy(blob.data(), &h, sizeof h); memcpy(blob.data() + sizeof h, x.data(), x.size() * sizeof(float));
    if (AudioUnitSetProperty(_au, kChipProperty_YourSound, kAudioUnitScope_Global, 0, blob.data(), (UInt32)blob.size()) != noErr) return NO;
    [self change:kcDrop to:1]; [self goMenu:3 hands:_hands];
    if (_audition) { __weak VIEW_CLASS *weak = self; dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 250 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ [weak hearYour]; }); }   // once it is built, play it
    return YES;
}
- (void)hearYour {
    if (!_au || ![self yourPlays]) return;
    if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0);
    _auditionNote = 60; int serial = ++_auditionSerial; MusicDeviceMIDIEvent(_au, 0x90, 60, 110, 0);
    __weak VIEW_CLASS *weak = self;                       // it plays to its end anyway; the key comes up after a moment
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ VIEW_CLASS *me = weak; if (me) [me release:serial]; });
}
- (void)forgetYour {
    ChipYourSoundHead h{0, 0, {}}; AudioUnitSetProperty(_au, kChipProperty_YourSound, kAudioUnitScope_Global, 0, &h, sizeof h);
    [self change:kcDrop to:0]; [self setNeedsDisplay:YES];
}
- (void)openYour {
    NSOpenPanel *op = [NSOpenPanel openPanel]; op.canChooseDirectories = NO; op.allowsMultipleSelection = NO; op.message = @"Pick a sound for Frost Chip to 8-bitify";
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    op.allowedFileTypes = kAudioExts();
#pragma clang diagnostic pop
    NSURL *lib = [NSURL fileURLWithPath:[NSHomeDirectory() stringByAppendingPathComponent:@"Music/FL Samples"]];
    if ([[NSFileManager defaultManager] fileExistsAtPath:lib.path]) op.directoryURL = lib;
    __weak VIEW_CLASS *weak = self;
    [op beginWithCompletionHandler:^(NSModalResponse r) { if (r == NSModalResponseOK && op.URL) [weak loadYour:op.URL]; }];
}
// a wave as columns of its loudest point, mirrored round the middle line: navy on a sunken white field
- (void)yourWave:(const float *)pk in:(NSRect)q {
    sunken(NSInsetRect(q, -2, -2), kField);
    hline(q.origin.x + 2, NSMidY(q), q.size.width - 4, kShadow);
    const CGFloat cw = (q.size.width - 4) / kChipYourCols; [rgb(kNavy) setFill];
    for (int c = 0; c < kChipYourCols; c++) { CGFloat h = std::max(1.0f, pk[c] * (float)(q.size.height / 2 - 4)); fill(NSMakeRect(q.origin.x + 2 + c * cw, NSMidY(q) - h, std::max((CGFloat)1, cw), 2 * h)); }
}
- (void)startWords:(NSNumber *)what { gWords = [NSMutableArray array]; gWordsWhat = what.intValue; [self setNeedsDisplay:YES]; }
- (NSArray *)stopWords { NSArray *a = gWords; gWords = nil; gWordsWhat = 0; [self setNeedsDisplay:YES]; return a; }
- (void)drawYour {
    NSColor *ink = rgb(kInk);
    heading(@"YOUR SOUND", kYourL, 222, kLeftR - 12);
    text(@"DROP ANY SOUND ON FROST CHIP AND", kYourL, 252, 13, ink);
    text(@"IT COMES OUT AS IF THE CHIP MADE IT", kYourL, 272, 13, ink);
    if ([self yourHas]) {
        text(fitTo([self yourName], kYourColR - kYourL, true), kYourL, 308, 13, ink, -1, YES);
        text([NSString stringWithFormat:@"%.2f S, RECORDED AT %.0f HZ", _your.seconds, _your.rate], kYourL, 330, 13, ink);
        heading(@"AS RECORDED", kWaveL, kWave1Y - 16, kWaveR, 13); [self yourWave:_your.before in:NSMakeRect(kWaveL, kWave1Y, kWaveR - kWaveL, kWaveH)];
        heading(@"AS FROST CHIP PLAYS IT", kWaveL, kWave2Y - 16, kWaveR, 13); [self yourWave:_your.after in:NSMakeRect(kWaveL, kWave2Y, kWaveR - kWaveL, kWaveH)];
        text(@"DROP ANOTHER SOUND ANYWHERE ON THE WINDOW TO SWAP IT", kWaveL, 702, 13, ink);
        door(kYourLoad, @"LOAD ANOTHER SOUND...", 0);
        door(kYourHear, @"HEAR IT ON C4", 1);
        door(kYourForget, @"FORGET IT", 0);
    } else {                                             // nothing yet: one big place to drop it
        text(@"NO SOUND YET", kYourL, 308, 13, ink, -1, YES);
        sunken(kYourZone, kField);
        NSBezierPath *z = [NSBezierPath bezierPathWithRect:NSInsetRect(kYourZone, 12.5, 12.5)];
        const CGFloat dash[2] = {6, 4}; [z setLineDash:dash count:2 phase:0]; z.lineWidth = 1; [rgb(kInk) setStroke]; [z stroke];
        if (!_dropHover) {                               // while a sound is dragged over, the dialog says it instead
        text(@"DROP A SOUND HERE", NSMidX(kYourZone), 360, 26, ink, 0, YES);
        text(@"FROM FINDER, OR FROM FL STUDIO'S BROWSER", NSMidX(kYourZone), 408, 13, ink, 0);
        text(@"WAV, AIFF, MP3, M4A, FLAC: THE FIRST 20 SECONDS", NSMidX(kYourZone), 432, 13, ink, 0);
        text(@"OR", NSMidX(kYourZone), 488, 13, ink, 0);
        door(kYourLoadBig, @"LOAD A SOUND...", 0); }
    }
    for (const Row &r : yourRows()) {
        text(@(r.label), r.x + kBarDX - 14, r.y, 13, ink, 1, YES);
        if (r.kind == rkSlider) [self bar:r dim:NO]; else [self toggle:r dim:NO];
    }
    text(@"LOWER STEP RATE = GRITTIER", kYourL, 522, 13, ink);
    static NSString *const notes[5] = {@"C4 PLAYS IT AS RECORDED; HIGHER KEYS", @"PLAY IT FASTER AND HIGHER.", @"EACH KEY PLAYS IT ONCE, TO THE END.",
                                       @"SAVED WITH YOUR PROJECT. A FACTORY", @"SOUND SWITCHES THE KEYS BACK TO THE CHIP."};
    for (int i = 0; i < 5; i++) text(notes[i], kYourL, 662 + i * 22, 13, ink);
}
- (BOOL)yourDown:(NSPoint)p event:(NSEvent *)e {        // YES if taken (the rows below take the rest)
    if (NSPointInRect(p, kDeskBtnOld)) { [self goMenu:4 hands:_hands]; return YES; }
    if (NSPointInRect(p, kBackBtn)) { [self goMenu:0 hands:_hands]; return YES; }
    if (NSPointInRect(p, kSideBtn)) { [self goMenu:2 hands:_hands]; return YES; }
    if (NSPointInRect(p, kPicHit)) { [self handsDown:p event:e]; return YES; }          // the picture can still be grabbed
    if (![self yourHas]) { if (NSPointInRect(p, kYourLoadBig)) { [self openYour]; return YES; } }
    else {
        if (NSPointInRect(p, kYourLoad)) { [self openYour]; return YES; }
        if (NSPointInRect(p, kYourHear)) { [self hearYour]; return YES; }
        if (NSPointInRect(p, kYourForget)) { [self forgetYour]; return YES; }
    }
    return NO;
}
// ---- a sound dragged over the window from Finder or a sample browser
- (NSURL *)soundIn:(id<NSDraggingInfo>)info {
    NSPasteboard *pb = info.draggingPasteboard;
    NSMutableArray<NSURL *> *urls = [NSMutableArray array];
    for (NSURL *u in [pb readObjectsForClasses:@[NSURL.class] options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}] ?: @[]) [urls addObject:u];
    id names = [pb propertyListForType:@"NSFilenamesPboardType"];
    if ([names isKindOfClass:NSArray.class]) for (id n in names) if ([n isKindOfClass:NSString.class]) [urls addObject:[NSURL fileURLWithPath:n]];
    for (NSURL *u in urls) if ([kAudioExts() containsObject:u.pathExtension.lowercaseString]) return u;
    return nil;
}
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)info { BOOL ok = [self soundIn:info] != nil; if (ok != _dropHover) { _dropHover = ok; [self setNeedsDisplay:YES]; } return ok ? NSDragOperationCopy : NSDragOperationNone; }
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)info { return [self soundIn:info] ? NSDragOperationCopy : NSDragOperationNone; }
- (void)draggingExited:(id<NSDraggingInfo>)info { _dropHover = NO; [self setNeedsDisplay:YES]; }
- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)info { return [self soundIn:info] != nil; }
- (BOOL)performDragOperation:(id<NSDraggingInfo>)info { _dropHover = NO; NSURL *u = [self soundIn:info]; BOOL ok = u && [self loadYour:u]; [self setNeedsDisplay:YES]; return ok; }
- (void)drawDropHover {                                  // the whole window says it will take the sound: dimmed, and a 95 dialog saying so
    [[NSColor colorWithWhite:0 alpha:0.55] setFill]; fill(NSMakeRect(0, 0, W, H));
    if (gWords) [gWords removeAllObjects];               // the screen under the dimming is weighed in its own photographs: here, the dialog's words
    // on YOUR SOUND the dialog sits over the drop zone and covers its words, so no half-hidden word peeks out round it
    const NSRect d = _menu == 3 ? NSMakeRect(NSMidX(kYourZone) - 390, H / 2 - 90, 780, 180) : NSMakeRect(W / 2 - 330, H / 2 - 80, 660, 160);
    raised(d); [rgb(kNavy) setFill]; NSRectFill(NSMakeRect(d.origin.x + 3, d.origin.y + 3, d.size.width - 6, 26));
    chipIcon(d.origin.x + 8, d.origin.y + 5);
    text(@"FROST CHIP", d.origin.x + 38, d.origin.y + 16, 13, rgb(kHi), -1, YES);
    text(@"LET GO: FROST CHIP WILL 8-BITIFY IT", NSMidX(d), d.origin.y + 72, 24, rgb(kInk), 0, YES);
    text(@"THE KEYS WILL PLAY IT: C4 AS RECORDED", NSMidX(d), d.origin.y + 116, 15, rgb(kInk), 0);
}

// ---------------------------------------------------------------- the DRUMS screen: swap each kit drum's sound
// Left: the kit as 12 pads in key order (C KICK .. B CRASH), each a drawing of its drum with the sound it plays now; click
// one to pick it and hear it. Right: what the picked pad can play -- its BUILT-IN sound, or any factory drum sound, in six
// families. His rule for gear pickers (Frost Room, 2026-11-22): swap the real things, not lists of switches. Every word
// here is 13 pt or more (FrostSuite "Readable windows"); the picked pad and sound are told by LIGHTNESS and a ▶, never hue.
static const CGFloat kPadX = 24, kPadY = 300, kPadW = 141, kPadH = 104, kPadGapX = 7, kPadGapY = 7;
static NSRect padRect(int d) { return NSMakeRect(kPadX + (d % 3) * (kPadW + kPadGapX), kPadY + (d / 3) * (kPadH + kPadGapY), kPadW, kPadH); }
static const CGFloat kFamX = 506, kFamW = 143, kFamY = 318, kSndH = 30, kSndStep = 35;
static const NSRect kBuiltInBtn = NSMakeRect(506, 250, 330, 32), kAllBuiltInBtn = NSMakeRect(1098, 721, 262, 32);
static const NSRect kKitLever = NSMakeRect(24, 246, 170, 26), kOutsLever = NSMakeRect(214, 246, 190, 26), kHearLever = NSMakeRect(506, 724, 330, 26);
static NSRect soundRect(int c) {                         // c = 1..kNumKitSounds: its family's column, its place in that family
    const int fam = kChipKitSounds[c - 1].family; int row = 0;
    for (int k = 0; k < c - 1; k++) row += kChipKitSounds[k].family == fam;
    return NSMakeRect(kFamX + fam * kFamW, kFamY + 22 + row * kSndStep, kFamW - 8, kSndH);
}
static const char *kKeyNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
- (int)drumChoice:(int)d { return std::max(0, std::min((int)kNumKitSounds, (int)std::lround([self get:kcKitSound + d]))); }
- (NSString *)drumSoundName:(int)d { int c = [self drumChoice:d]; return c ? @(kChipKitSounds[c - 1].name) : @"BUILT-IN"; }
// a line drawing of the drum a pad stands for, in the pad's ink
- (void)drumIcon:(int)d in:(NSRect)r ink:(NSColor *)ink {
    const CGFloat cx = NSMidX(r), cy = NSMidY(r);
    [ink setStroke]; [[ink colorWithAlphaComponent:0.18] setFill];
    auto drum = [&](CGFloat w, CGFloat h, CGFloat x, CGFloat y) {         // a shell: the head as an ellipse, the sides, the bottom rim
        NSBezierPath *b = [NSBezierPath bezierPath]; b.lineWidth = 2.5;
        [b appendBezierPathWithOvalInRect:NSMakeRect(x - w / 2, y - h / 2, w, w * 0.32)];
        [b moveToPoint:NSMakePoint(x - w / 2, y - h / 2 + w * 0.16)]; [b lineToPoint:NSMakePoint(x - w / 2, y + h / 2 - w * 0.16)];
        [b moveToPoint:NSMakePoint(x + w / 2, y - h / 2 + w * 0.16)]; [b lineToPoint:NSMakePoint(x + w / 2, y + h / 2 - w * 0.16)];
        [b appendBezierPathWithArcWithCenter:NSMakePoint(x, y + h / 2 - w * 0.16) radius:w / 2 startAngle:0 endAngle:180 clockwise:NO];
        NSBezierPath *body = [NSBezierPath bezierPathWithRect:NSMakeRect(x - w / 2, y - h / 2 + w * 0.16, w, h - w * 0.32)]; [body fill];
        [b stroke];
    };
    auto cymbal = [&](CGFloat w, CGFloat y, CGFloat lift) {               // a thin plate on a stand; lift = a second plate above (hats)
        NSBezierPath *b = [NSBezierPath bezierPath]; b.lineWidth = 2.5;
        [b appendBezierPathWithOvalInRect:NSMakeRect(cx - w / 2, y - 4, w, 8)];
        if (lift >= 0) [b appendBezierPathWithOvalInRect:NSMakeRect(cx - w / 2, y - 4 - lift - 3, w, 8)];
        [b moveToPoint:NSMakePoint(cx, y + 4)]; [b lineToPoint:NSMakePoint(cx, NSMaxY(r) - 2)];
        [b moveToPoint:NSMakePoint(cx - 12, NSMaxY(r) - 2)]; [b lineToPoint:NSMakePoint(cx + 12, NSMaxY(r) - 2)];
        [b stroke];
    };
    switch (d) {
        case 0: {                                                          // KICK: the big drum seen from the front
            NSBezierPath *b = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 19, cy - 19, 38, 38)]; b.lineWidth = 2.5; [b fill]; [b stroke];
            NSBezierPath *c = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 9, cy - 9, 18, 18)]; c.lineWidth = 2; [c stroke];
            break; }
        case 1: { drum(40, 22, cx, cy + 4); NSBezierPath *s = [NSBezierPath bezierPath]; s.lineWidth = 3;      // RIM: a stick across the rim
            [s moveToPoint:NSMakePoint(cx - 26, cy - 14)]; [s lineToPoint:NSMakePoint(cx + 18, cy + 2)]; [s stroke]; break; }
        case 2: drum(46, 24, cx, cy + 2); break;                           // SNARE
        case 3: for (int h = -1; h <= 1; h += 2) {                         // CLAP: two hands meeting
            NSBezierPath *b = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(cx + h * 9 - 7, cy - 17, 14, 32) xRadius:7 yRadius:7]; b.lineWidth = 2.5;
            NSAffineTransform *t = [NSAffineTransform transform]; [t translateXBy:cx + h * 9 yBy:cy]; [t rotateByDegrees:h * 18]; [t translateXBy:-(cx + h * 9) yBy:-cy];
            [b transformUsingAffineTransform:t]; [b fill]; [b stroke]; } break;
        case 4: drum(34, 18, cx, cy + 4); break;                           // TIGHT SNARE: a smaller snare
        case 5: drum(48, 28, cx, cy - 4); break;                           // LOW TOM: the biggest (kept clear of its name)
        case 7: drum(38, 28, cx, cy + 2); break;                           // MID TOM
        case 9: drum(32, 22, cx, cy + 4); break;                           // HIGH TOM: the smallest
        case 6: cymbal(44, cy - 8, 0); break;                              // CLOSED HAT: the two plates shut
        case 8: { cymbal(44, cy - 8, 0); NSBezierPath *f = [NSBezierPath bezierPath]; f.lineWidth = 3;          // PEDAL HAT: and the foot pedal
            [f moveToPoint:NSMakePoint(cx + 4, NSMaxY(r) - 2)]; [f lineToPoint:NSMakePoint(cx + 24, NSMaxY(r) - 9)]; [f stroke]; break; }
        case 10: cymbal(44, cy - 4, 9); break;                             // OPEN HAT: the plates apart
        default: {                                                         // CRASH: one wide plate, tilted
            NSBezierPath *b = [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(cx - 27, cy - 14, 54, 10)]; b.lineWidth = 2.5;
            NSAffineTransform *t = [NSAffineTransform transform]; [t translateXBy:cx yBy:cy - 9]; [t rotateByDegrees:-12]; [t translateXBy:-cx yBy:-(cy - 9)];
            [b transformUsingAffineTransform:t]; [b stroke];
            NSBezierPath *s = [NSBezierPath bezierPath]; s.lineWidth = 2.5; [s moveToPoint:NSMakePoint(cx, cy - 6)]; [s lineToPoint:NSMakePoint(cx, NSMaxY(r) - 2)];
            [s moveToPoint:NSMakePoint(cx - 12, NSMaxY(r) - 2)]; [s lineToPoint:NSMakePoint(cx + 12, NSMaxY(r) - 2)]; [s stroke]; }
    }
}
- (void)drawDrums {
    const BOOL kitOn = [self get:kcKit] >= 0.5f; const int sel = std::max(0, std::min(11, _drumSel));
    // ---- left: the kit's switches, then the pads
    heading(@"DRUM KIT", kPadX, 222, kLeftR - 12);
    checkBox(kKitLever.origin.x, NSMidY(kKitLever), kitOn, @"KIT ON");
    checkBox(kOutsLever.origin.x, NSMidY(kOutsLever), [self get:kcKitOuts] >= 0.5f, @"DRUM OUTS", !kitOn);
    text(kitOn ? @"CLICK A PAD: HEAR IT, PICK ITS SOUND" : @"THE KIT IS OFF: TICK KIT ON TO PLAY IT", kPadX, 284, 13, rgb(kInk), -1, !kitOn);
    for (int d = 0; d < 12; d++) {
        NSRect q = padRect(d); const BOOL on = d == sel;
        if (on) sunken(q, kNavy); else raised(q);
        NSColor *ink = on ? rgb(kOnText) : rgb(kitOn ? kInk : kShadow);
        gRoom = q;
        text(@(kKeyNames[d]), q.origin.x + 8, q.origin.y + 13, 13, ink, -1, YES);
        if (on) chosenMark(NSMakeRect(NSMaxX(q) - 22, q.origin.y + 3, 20, 20), ink);
        [self drumIcon:d in:NSMakeRect(q.origin.x + 30, q.origin.y + 6, kPadW - 60, 48) ink:ink];
        text(@(kChipKit[d].name), NSMidX(q), q.origin.y + 68, 13, ink, 0, YES);
        text([self drumSoundName:d], NSMidX(q), q.origin.y + 88, 13, ink, 0);
        gRoom = NSZeroRect;
    }
    // ---- right: what the picked pad plays
    const int cur = [self drumChoice:sel];
    heading([NSString stringWithFormat:@"%s PLAYS", kChipKit[sel].name], kFamX, 222, kRightR - 12);
    block(kBuiltInBtn, [NSString stringWithFormat:@"BUILT-IN %s", kChipKit[sel].name], cur == 0);
    BOOL anySwapped = NO; for (int d = 0; d < 12; d++) anySwapped |= [self drumChoice:d] != 0;
    door(kAllBuiltInBtn, @"EVERY DRUM BUILT-IN", 0, anySwapped);          // nothing to put back: its words grey
    for (int f = 0; f < kNumKitFamilies; f++) { gRoom = NSMakeRect(kFamX + f * kFamW, kFamY - 10, kFamW - 4, 20); text(@(kChipKitFamilies[f]), kFamX + f * kFamW + 2, kFamY, 13, rgb(kInk), -1, YES); gRoom = NSZeroRect; }
    for (int c = 1; c <= kNumKitSounds; c++) block(soundRect(c), @(kChipKitSounds[c - 1].name), c == cur);
    NSColor *note = rgb(kInk);
    text(@"A SWAPPED DRUM PLAYS THAT FACTORY SOUND ON ITS OWN KEY.", kFamX, 608, 13, note);
    text(@"IT KEEPS ITS DRUM OUT, ITS HAT CHOKE AND THE TUNED HAT KEYS.", kFamX, 630, 13, note);
    text(@"THE KNOBS DO NOT CHANGE KIT DRUMS: EACH DRUM IS ITS OWN SOUND.", kFamX, 652, 13, note);
    text(@"SAVED WITH YOUR PROJECT, AND KEPT WHEN YOU LOAD ANOTHER SOUND.", kFamX, 674, 13, note);
    checkBox(kHearLever.origin.x, NSMidY(kHearLever), _audition, @"A CLICK PLAYS IT");
}
// hear a pad: its key, for a moment (only while the kit is on -- otherwise the key would play the ordinary sound)
- (void)hitPad:(int)d {
    if (!_audition || [self get:kcKit] < 0.5f) return;
    if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0);
    _auditionNote = 36 + d; int serial = ++_auditionSerial;
    MusicDeviceMIDIEvent(_au, 0x90, 36 + d, 100, 0);
    __weak VIEW_CLASS *weak = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ VIEW_CLASS *me = weak; if (me) [me release:serial]; });
}
- (void)drumsDown:(NSPoint)p event:(NSEvent *)e {
    if (NSPointInRect(p, kDeskBtnOld)) { [self goMenu:4 hands:_hands]; return; }
    if (NSPointInRect(p, kBackBtn)) { [self goMenu:0 hands:_hands]; return; }
    if (NSPointInRect(p, kSideBtn)) { [self goMenu:1 hands:NO]; return; }
    if (NSPointInRect(p, kPicHit)) { [self handsDown:p event:e]; return; }          // the picture can still be grabbed
    for (int d = 0; d < 12; d++) if (NSPointInRect(p, padRect(d))) { _drumSel = d; [self hitPad:d]; [self setNeedsDisplay:YES]; return; }
    const int sel = std::max(0, std::min(11, _drumSel));
    if (NSPointInRect(p, kBuiltInBtn)) { [self change:kcKitSound + sel to:0]; [self hitPad:sel]; return; }
    for (int c = 1; c <= kNumKitSounds; c++) if (NSPointInRect(p, soundRect(c))) { [self change:kcKitSound + sel to:c]; [self hitPad:sel]; return; }
    if (NSPointInRect(p, kAllBuiltInBtn)) { for (int d = 0; d < 12; d++) if ([self drumChoice:d]) [self change:kcKitSound + d to:0]; [self hitPad:sel]; return; }
    if (NSPointInRect(p, kKitLever)) { [self change:kcKit to:[self get:kcKit] >= 0.5f ? 0 : 1]; return; }
    if (NSPointInRect(p, kOutsLever)) { [self change:kcKitOuts to:[self get:kcKitOuts] >= 0.5f ? 0 : 1]; return; }
    if (NSPointInRect(p, kHearLever)) { _audition = !_audition; if (!_audition) [self release:_auditionSerial]; [self setNeedsDisplay:YES]; return; }
}
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }

// ---------------------------------------------------------------- what the LEAD DESK asks of the window (au/ChipDesk.h)
- (void)goMenu:(int)m hands:(BOOL)h {
    _menu = std::max(0, std::min(4, m)); if (m == 1) _hands = h;
    _desk.hidden = _menu != 4; [self setNeedsDisplay:YES]; if (_menu == 4) [_desk setNeedsDisplay:YES];
}
- (NSView *)desk { return _desk; }
- (BOOL)auditionOn { return _audition; }
- (void)setAuditionOn:(BOOL)on { _audition = on; if (!on) [self release:_auditionSerial]; [self setNeedsDisplay:YES]; }
- (void)keyDown:(int)note velocity:(int)vel { AudioUnit u = _au; if (u) frost::live::with(u, [&] { MusicDeviceMIDIEvent(u, 0x90, note & 127, std::max(1, std::min(127, vel)), 0); }); }
- (void)keyUp:(int)note { AudioUnit u = _au; if (u) frost::live::with(u, [&] { MusicDeviceMIDIEvent(u, 0x80, note & 127, 0, 0); }); }
- (BOOL)getProperty:(AudioUnitPropertyID)pid element:(UInt32)el data:(void *)data size:(UInt32)size {
    AudioUnit u = _au; OSStatus st = -1; UInt32 sz = size; if (!u) return NO;
    if (!frost::live::with(u, [&] { st = AudioUnitGetProperty(u, pid, kAudioUnitScope_Global, el, data, &sz); })) return NO;
    return st == noErr;
}
- (BOOL)setProperty:(AudioUnitPropertyID)pid data:(const void *)data size:(UInt32)size {
    AudioUnit u = _au; OSStatus st = -1; if (!u) return NO;
    if (!frost::live::with(u, [&] { st = AudioUnitSetProperty(u, pid, kAudioUnitScope_Global, 0, data, size); })) return NO;
    return st == noErr;
}
- (BOOL)readSoundAt:(NSURL *)url into:(std::vector<float> &)x rate:(double &)rate { return readSound(url, x, rate); }
- (void *)unitKey { return _au; }

// ---------------------------------------------------------------- values
- (float)get:(int)p { AudioUnitParameterValue v = 0; AudioUnitGetParameter(_au, p, kAudioUnitScope_Global, 0, &v); return v; }
- (int)wave { return std::max(0, std::min(8, (int)std::lround([self get:kcWave]))); }
- (const std::vector<Row> &)rowsNow { static const std::vector<Row> none; return _menu == 0 ? mainRows() : (_menu == 2 ? none : (_menu == 3 ? yourRows() : rows(_hands))); }
- (ChipSculpt)sculptNow { ChipSculpt h = {}; UInt32 sz = sizeof h; AudioUnitGetProperty(_au, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &h, &sz); return h; }
- (void)setSculpt:(const ChipSculpt &)h { AudioUnitSetProperty(_au, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &h, sizeof h); }
- (void)set:(int)p to:(float)v {
    const ChipParamSpec &s = kChipParams[p];
    v = std::fmin(s.max, std::fmax(s.min, v));
    if (s.kind != ckKnob) v = std::round(v);
    AudioUnitParameter ap = {_au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    AUParameterSet(_listener, (__bridge void *)self, &ap, v, 0);   // tells the host too (automation, FL's own knobs)
    [self setNeedsDisplay:YES];
}
- (void)gesture:(int)p begin:(BOOL)b {
    AudioUnitEvent e{}; e.mEventType = b ? kAudioUnitEvent_BeginParameterChangeGesture : kAudioUnitEvent_EndParameterChangeGesture;
    e.mArgument.mParameter = {_au, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0};
    AUEventListenerNotify(_listener, (__bridge void *)self, &e);
}
- (void)change:(int)p to:(float)v { [self gesture:p begin:YES]; [self set:p to:v]; [self gesture:p begin:NO]; }
// times are easier to set on a curve: the first half of the bar is the first quarter of the range
static BOOL curved(int p) { return !strcmp(kChipParams[p].unit, "ms"); }
- (float)norm:(int)p { const ChipParamSpec &s = kChipParams[p]; float n = ([self get:p] - s.min) / (s.max - s.min); return curved(p) ? std::sqrt(n) : n; }
- (float)valueAt:(float)n of:(int)p { const ChipParamSpec &s = kChipParams[p]; n = std::fmin(1, std::fmax(0, n)); return s.min + (s.max - s.min) * (curved(p) ? n * n : n); }
- (int)presentPreset {
    AUPreset pr{-1, nullptr}; UInt32 sz = sizeof pr;
    if (AudioUnitGetProperty(_au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, &sz) != noErr) return -1;
    if (pr.presetName) CFRelease(pr.presetName);
    return pr.presetNumber;
}
- (void)loadPreset:(int)i {
    AUPreset pr{i, nullptr};
    AudioUnitSetProperty(_au, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
    for (int k = 0; k < kcNumParams; k++) {                       // the host's own knobs and automation follow
        AudioUnitParameter ap = {_au, (AudioUnitParameterID)k, kAudioUnitScope_Global, 0};
        AUParameterListenerNotify(nullptr, nullptr, &ap);
    }
    [self setNeedsDisplay:YES];
    if (_audition) [self play:i serial:++_loadSerial tries:0];
}
// a FROST LEAD sound loads its one-shots and builds its reverb room on a helper thread: its note waits for them (at most
// half a second), or it would start silent or dry
- (void)play:(int)i serial:(int)serial tries:(int)k {
    if (!_au || serial != _loadSerial) return;
    BOOL ready = YES;
    for (int s = 0; s < 2 && ready; s++) { const int c = (int)std::lround([self get:kcSmpA + s]); if (c < kChipSlotFirstShot) continue;
        ChipSlotInfo inf; memset(&inf, 0, sizeof inf); ready = [self getProperty:kChipProperty_SlotInfo element:s data:&inf size:sizeof inf] && inf.choice == c && inf.frames; }
    if (ready && [self get:kcFxReverb] >= 0.5f) { ChipLeadInfo l; memset(&l, 0, sizeof l); ready = ![self getProperty:kChipProperty_Lead element:0 data:&l size:sizeof l] || l.roomReady; }
    if (ready || k >= 12) { [self play:i]; return; }
    __weak VIEW_CLASS *weak = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 40 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ [weak play:i serial:serial tries:k + 1]; });
}
- (void)play:(int)i {
    const ChipPreset &ps = kChipPresets[i];
    if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0);
    _auditionNote = ps.note; int serial = ++_auditionSerial;
    MusicDeviceMIDIEvent(_au, 0x90, ps.note, 100, 0);
    __weak VIEW_CLASS *weak = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)ps.holdMs * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
        VIEW_CLASS *me = weak; if (!me) return;
        [me release:serial];
    });
}
- (void)release:(int)serial {
    if (serial != _auditionSerial || _auditionNote < 0) return;
    MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0); _auditionNote = -1;
}
// the wave the GAME BOY box shows: the chosen built-in shape, or the one you drew
- (ChipUserWave)shownWave {
    ChipUserWave w; int sh = std::max(0, std::min((int)kChipWaveOwn, (int)std::lround([self get:kcWaveShape])));
    if (sh == kChipWaveOwn) { UInt32 sz = sizeof w; if (AudioUnitGetProperty(_au, kChipProperty_UserWave, kAudioUnitScope_Global, 0, &w, &sz) != noErr) chipWaveShape(0, w.v); }
    else chipWaveShape(sh, w.v);
    return w;
}

- (NSString *)valueText:(int)p {
    float v = [self get:p]; const char *u = kChipParams[p].unit;
    if (p == kcFmFall && v <= 0) return @"stays";
    if (p == kcShape) {                                   // the shape by name, or the two it is melting between
        static const char *n[4] = {"SINE", "TRIANGLE", "SQUARE", "SAW"}; int i = std::min(2, (int)(v / 100)); float t = v / 100 - i;
        if (t < 0.005f) return @(n[i]); if (t > 0.995f) return @(n[i + 1]);
        return [NSString stringWithFormat:@"%.3s>%.3s %d%%", n[i], n[i + 1], (int)std::lround(t * 100)];
    }
    if (p == kcShapeBend) return std::fabs(v) < 0.5f ? @"STRAIGHT" : [NSString stringWithFormat:@"%+d", (int)std::lround(v)];
    if (p == kcShapeSync) return v < 0.5f ? @"OFF" : [NSString stringWithFormat:@"%d%%", (int)std::lround(v)];
    const int iv = (int)std::lround(std::fabs(v));
    if (p == kcRoomX) return iv == 0 ? @"MIDDLE" : [NSString stringWithFormat:@"%@ %d", v < 0 ? @"L" : @"R", iv];
    if (p == kcRoomFront) return iv == 0 ? @"BESIDE" : [NSString stringWithFormat:@"%@ %d", v < 0 ? @"BACK" : @"FRONT", iv];
    if (p == kcRoomHeight) return iv == 0 ? @"LEVEL" : [NSString stringWithFormat:@"%@ %d", v < 0 ? @"DOWN" : @"UP", iv];
    if (p == kcGrabTone) return iv == 0 ? @"AS IS" : [NSString stringWithFormat:@"%@ %d", v < 0 ? @"ROUND" : @"GRIT", iv];
    if (p == kcGrabBright) return iv == 0 ? @"AS IS" : [NSString stringWithFormat:@"%+d", (int)std::lround(v)];
    if (p == kcLandTilt) return iv == 0 ? @"FLAT" : [NSString stringWithFormat:@"%+d", (int)std::lround(v)];
    if (!strcmp(u, "deg")) return [NSString stringWithFormat:@"%d°", (int)std::lround(v)];
    if (!strcmp(u, "ms")) return v >= 1000 ? [NSString stringWithFormat:@"%.2f s", v / 1000] : [NSString stringWithFormat:@"%.0f ms", v];
    if (p == kcDropRate) return [NSString stringWithFormat:@"%.0f HZ", v];
    if (!strcmp(u, "Hz")) return v == 0 && p == kcDutyCycle ? @"OFF" : [NSString stringWithFormat:@"%.1f Hz", v];
    if (!strcmp(u, "st")) return [NSString stringWithFormat:@"%+.0f st", v];
    if (!strcmp(u, "st/s")) return [NSString stringWithFormat:@"%+.0f", v];
    if (!strcmp(u, "ct")) return [NSString stringWithFormat:@"%.0f ct", v];
    if (!strcmp(u, "/s")) return [NSString stringWithFormat:@"%.0f", v];
    return [NSString stringWithFormat:@"%.0f%%", v];
}

// ---------------------------------------------------------------- drawing
// the page tabs over the sounds, sized to their names (the chosen one is bold); one row from x 10
static NSRect pageRect(int i) {
    static CGFloat x0[kNumPages + 1] = {-1};
    if (x0[0] < 0) { x0[0] = 10; for (int k = 0; k < kNumPages; k++) x0[k + 1] = x0[k] + std::ceil(std::max(textW(@(kPages[k]), 13, true), textW(@(kPages[k]), 13, false))) + 12; }
    return NSMakeRect(x0[i], kPageY - 11, x0[i + 1] - x0[i], 22);
}
static const NSRect kTabPage = NSMakeRect(10, kPageY + 10, kLeftR - 16, 426);
static NSRect modeRect(int i) { return NSMakeRect(kModeX + i * kModeW, kAudY - 11, kModeW - 4, 22); }
static const NSRect kAudBox = NSMakeRect(kAudX, kAudY - 11, 230, 22);

// where a thing is drawn on the screen showing now, for tools/au_check.mm's clicks (so a test never carries this window's
// geometry): door:desk / back / side / knobs / hands / drums / your, shape:i, hear, audition, mode:i, page:i, preset:<n>,
// bar:<param> (the trackbar's span), toggle:<param>, step-:<param> / step+:<param>, seg:<param>:i, chip:i, use:6|7, tool:i,
// start:i, stage:room|land|sculpt, drawbox, picture, pad:d, sound:c, builtin, allbuiltin, kit, outs, hearlever, load, hearyour,
// forget, loadbig. NSZeroRect if it is not on this screen.
- (NSRect)rectFor:(NSString *)name {
    NSArray<NSString *> *a = [name componentsSeparatedByString:@":"]; NSString *k = a[0];
    const int n1 = a.count > 1 ? a[1].intValue : 0, n2 = a.count > 2 ? a[2].intValue : 0;
    auto row = [&](int kind, int param) -> const Row * { for (const Row &r : [self rowsNow]) if (r.kind == kind && (param < 0 || r.param == param)) return &r; return nullptr; };
    if ([k isEqual:@"picture"]) return _menu == 0 ? NSInsetRect(kCloudFrame, 2, 2) : kPicHit;
    if ([k isEqual:@"door"]) {
        NSString *d = a[1];
        if (_menu == 0) { if ([d isEqual:@"desk"]) return kDeskBtn; if ([d isEqual:@"knobs"]) return kMenuBtn[0]; if ([d isEqual:@"hands"]) return kMenuBtn[1];
                          if ([d isEqual:@"drums"]) return kDrumsBtn; if ([d isEqual:@"your"]) return kYourBtn; return NSZeroRect; }
        if ([d isEqual:@"desk"]) return kDeskBtnOld; if ([d isEqual:@"back"]) return kBackBtn; if ([d isEqual:@"side"]) return kSideBtn; return NSZeroRect;
    }
    if (_menu == 0) {
        if ([k isEqual:@"shape"]) return shapeBtn(n1);
        if ([k isEqual:@"hear"]) return NSMakeRect(kHearBox.origin.x, kHearBox.origin.y, 16, kHearBox.size.height);
    }
    if (_menu == 2) {
        if ([k isEqual:@"pad"]) return padRect(n1);
        if ([k isEqual:@"sound"]) return soundRect(n1);
        if ([k isEqual:@"builtin"]) return kBuiltInBtn; if ([k isEqual:@"allbuiltin"]) return kAllBuiltInBtn;
        if ([k isEqual:@"kit"]) return NSMakeRect(kKitLever.origin.x, kKitLever.origin.y, 16, kKitLever.size.height);
        if ([k isEqual:@"outs"]) return NSMakeRect(kOutsLever.origin.x, kOutsLever.origin.y, 16, kOutsLever.size.height);
        if ([k isEqual:@"hearlever"]) return NSMakeRect(kHearLever.origin.x, kHearLever.origin.y, 16, kHearLever.size.height);
        return NSZeroRect;
    }
    if (_menu == 3) {
        if ([k isEqual:@"load"]) return kYourLoad; if ([k isEqual:@"hearyour"]) return kYourHear; if ([k isEqual:@"forget"]) return kYourForget; if ([k isEqual:@"loadbig"]) return kYourLoadBig;
    }
    if (_menu == 1) {
        if ([k isEqual:@"audition"]) return NSMakeRect(kAudBox.origin.x, kAudBox.origin.y, 16, kAudBox.size.height);
        if ([k isEqual:@"mode"]) return modeRect(n1);
        if ([k isEqual:@"page"]) return pageRect(n1);
        if ([k isEqual:@"preset"]) { for (const Cell &c : cells(_page)) if (c.preset == n1) return cellRect(c); return NSZeroRect; }
        if ([k isEqual:@"chip"]) { const Row *r = row(rkChip, -1); return r ? [self segRects:*r][n1] : NSZeroRect; }
        if ([k isEqual:@"seg"]) { const Row *r = row(rkSeg, n1); if (!r) return NSZeroRect; std::vector<NSRect> q = [self segRects:*r]; return n2 >= 0 && n2 < (int)q.size() ? q[n2] : NSZeroRect; }
        if ([k isEqual:@"use"]) { for (const Row &r : [self rowsNow]) if (r.kind == rkUse && r.param == n1) return [self useRect:r]; return NSZeroRect; }
        if ([k isEqual:@"tool"] || [k isEqual:@"start"]) { const Row *r = row([k isEqual:@"tool"] ? rkTool : rkStart, -1); return r ? [self segRects:*r][n1] : NSZeroRect; }
        if ([k isEqual:@"stage"]) { const int kind = [a[1] isEqual:@"room"] ? rkRoom : [a[1] isEqual:@"land"] ? rkLand : rkSculpt; const Row *r = row(kind, -1); return r ? stageRect(*r) : NSZeroRect; }
        if ([k isEqual:@"drawbox"]) { const Row *r = row(rkDraw, -1); return r ? [self drawRectOf:*r] : NSZeroRect; }
    }
    if ([k isEqual:@"bar"]) { const Row *r = row(rkSlider, n1); return r ? NSMakeRect(r->x + kBarDX + 2, r->y - 8, kBarW - 4, 16) : NSZeroRect; }
    if ([k isEqual:@"toggle"]) { const Row *r = row(rkToggle, n1); return r ? NSMakeRect(r->x + kBarDX, r->y - 8, 16, 16) : NSZeroRect; }
    if ([k isEqual:@"step-"] || [k isEqual:@"step+"]) { const Row *r = row(rkStepper, n1); if (!r) return NSZeroRect;
        return NSMakeRect(r->x + kBarDX + ([k isEqual:@"step+"] ? kSegW - 21 : 2), r->y - 8, 19, 16); }
    return NSZeroRect;
}
- (void)drawRect:(NSRect)dirty {
    if (_menu == 4) return;                               // the LEAD DESK covers it all
    [self drawScreen:dirty];
    if (_dropHover) [self drawDropHover];
    if (gWords && gWordsWhat == 9) plantWords();         // the word sweep's control
}
- (void)drawScreen:(NSRect)dirty {
    if (_menu == 0) { [self drawMain]; return; }
    if (NSContainsRect(kPicHit, dirty)) { [self drawScene]; return; }      // only the picture moved
    if (_hands && _menu == 1) for (int k : {rkRoom, rkLand}) { const Row *sr = rowOf(k, true); if (NSContainsRect(stageRect(*sr), dirty)) { [self stage:*sr]; return; } }   // only a stage moved
    raised(self.bounds);                                  // the window's face
    [self drawTop];
    raised(kLeftPanel); raised(kRightPanel);
    if (_menu == 2) { [self drawDrums]; return; }
    if (_menu == 3) { [self drawYour]; return; }

    // ---- the sounds: the song layers, then the page tabs and the page's sounds
    heading(@"SONG LAYERS", kPresetX, 222, kLeftR - 12, 14, @"ONE FOR EACH PART OF AN OLD GAME TUNE");
    int cur = [self presentPreset];
    raised(kTabPage);
    for (int i = 0; i < kNumPages; i++) {                     // the tabs, as a 95 property sheet's: the open one grey, taller, joined to the page, its name bold (no room here for the desk's ▶)
        const BOOL on = i == _page; NSRect q = pageRect(i);
        if (on) { [rgb(kFace) setFill]; NSRectFill(NSMakeRect(q.origin.x, q.origin.y, q.size.width, q.size.height + 1));
                  hline(q.origin.x, q.origin.y, q.size.width - 1, kHi); vline(q.origin.x, q.origin.y, q.size.height + 1, kHi); vline(NSMaxX(q) - 1, q.origin.y, q.size.height + 1, kBlack); vline(NSMaxX(q) - 2, q.origin.y + 1, q.size.height, kShadow);
}
        else { NSRect t = NSMakeRect(q.origin.x + 1, q.origin.y + 3, q.size.width - 2, q.size.height - 3); [rgb(kFace) setFill]; NSRectFill(t);
               hline(t.origin.x + 1, t.origin.y, t.size.width - 2, kHi); vline(t.origin.x, t.origin.y + 1, t.size.height - 1, kHi); vline(NSMaxX(t) - 1, t.origin.y + 1, t.size.height - 1, kBlack); vline(NSMaxX(t) - 2, t.origin.y + 1, t.size.height - 1, kShadow); }
        gRoom = q; text(@(kPages[i]), NSMidX(q), NSMidY(q) + (on ? 0 : 1.5), 13, rgb(kInk), 0, on); gRoom = NSZeroRect;
    }
    for (int k = 0; k < 3; k++) text(@(kHeads[_page][k]), kPresetX + kPresetW * k + 2, kPresetY - 13, 13, rgb(kInk), -1, YES);
    for (const Cell &c : cells(_page)) block(cellRect(c), @(kChipPresets[c.preset].name), c.preset == cur, NO, -1);
    checkBox(kAudBox.origin.x, NSMidY(kAudBox), _audition, @"CLICK A SOUND TO HEAR IT");
    for (int i = 0; i < 2; i++) block(modeRect(i), i ? @"3D HANDS" : @"KNOBS", (i == 1) == (bool)_hands);   // the right side's two faces

    // ---- the controls
    for (const Row &r : [self rowsNow]) {
        if (r.kind == rkHeader) { heading(@(r.label), r.x, r.y - 1, r.x + kColW - 10, 14, !strcmp(r.label, "WAVE") ? @"AND ITS SOUND CHIP" : nil); continue; }
        if (r.kind == rkAlgo) { [self algo:r]; continue; }
        if (r.kind == rkDraw) { [self drawBox:r]; continue; }
        if (r.kind == rkRoom || r.kind == rkLand || r.kind == rkSculpt) { [self stage:r]; continue; }
        BOOL off = [self dimmed:r];
        // a name before a trackbar, spin box or checkbox must end 5 pt short of it: its room, so the word sweep weighs that
        const bool fixedStart = r.kind == rkSlider || r.kind == rkStepper || r.kind == rkToggle;
        if (fixedStart) gRoom = NSMakeRect(r.x - 1, r.y - 12, kBarDX - 5, 24);
        if (r.label[0]) text(@(r.label), r.x, r.y, 13, rgb(off ? kShadow : kInk));
        gRoom = NSZeroRect;
        if (r.kind == rkUse || r.kind == rkTool || r.kind == rkStart) { [self handsRow:r]; continue; }
        if (r.kind == rkSlider) [self bar:r dim:off];
        else if (r.kind == rkSeg || r.kind == rkChip) [self seg:r dim:off];
        else if (r.kind == rkToggle) [self toggle:r dim:off];
        else [self stepper:r dim:off];
    }
    // what the keys do when one voice is being several things
    if (_hands) return;
    NSColor *note = rgb(kInk);
    if ([self get:kcKit] >= 0.5f) {
        text(@"EACH KEY IS A DRUM:  C KICK,  C# RIM,  D SNARE,  D# CLAP,  E TIGHT SNARE,", kColA, kNoteY, 13, note);
        text(@"F LOW TOM,  F# HAT,  G MID TOM,  G# PEDAL HAT,  A HIGH TOM,  A# OPEN HAT,  B CRASH.", kColA, kNoteY + 18, 13, note);
        text(@"TUNED HAT: KEYS C5 TO C7 ARE ALL THE HAT, A SEMITONE APART (C7 NORMAL).", kColA, kNoteY + 36, 13, note);
    } else if ((int)std::lround([self get:kcArp]) == kArpHeld) {
        text(@"HELD KEYS: HOLD A CHORD AND THE ONE VOICE RUNS ROUND ITS NOTES,", kColA, kNoteY, 13, note);
        text(@"THE WAY A CHIP PLAYED CHORDS.", kColA, kNoteY + 18, 13, note);
    }
}

// a control that does nothing with the present settings is drawn faint (it still works)
- (BOOL)dimmed:(const Row &)r {
    const int p = r.param;
    if (p == kcScene || p == kcView) return NO;                                   // the picture's own, never the sound's
    if (p >= kcGrabTone && p <= kcRoomOrbit) return NO;                           // where you hold the sound: every sound
    if (p >= kcLandPlace && p <= kcLandSpan) return [self wave] != 6 || (p == kcLandSpan && [self get:kcLandTravel] < 0.5f);
    if (p >= kcSculptDepth && p <= kcSculptSpin) return [self wave] != 7;
    if (p >= kcShape && p <= kcShapeSync) return [self wave] != 8;             // the cloud's shape, bend and sync: SHAPES only
    if (p == kcKitOuts) return [self get:kcKit] < 0.5f;                          // only the kit has drums to send out
    if ([self get:kcKit] >= 0.5f) return !(p == kcKit || p == kcLevel || p == kcEchoLevel || p == kcCrunch || (p == kcEchoTime && [self get:kcEchoLevel] > 0));   // a kit's drums are sounds of their own
    int wave = [self wave];
    if (r.kind == rkChip) return NO;
    if (p == kcWave) return wave > 3;                                             // the NES waves, when another chip is playing
    if (p == kcDuty || p == kcDutyCycle) return wave != 0;
    if (p >= kcFmAlgo && p <= kcFmFall) return wave != 4;
    if (p == kcWaveShape) return wave != 5;
    if (p == kcArpLoop && (int)std::lround([self get:kcArp]) == kArpHeld) return YES;
    if (p == kcArpSpeed && [self get:kcArpSync] >= 0.5f) return YES;      // the tempo sets the speed
    if (p == kcArpSpeed || p == kcArpLoop || p == kcArpSync) return [self get:kcArp] < 0.5f;
    if (p == kcVibRate || p == kcVibDelay) return [self get:kcVibDepth] <= 0;
    if (p == kcSlideTime) return [self get:kcSlideFrom] == 0;
    if (p == kcEchoTime) return [self get:kcEchoLevel] <= 0;
    if (p == kcGlide) return [self get:kcMono] < 0.5f;
    if (p == kcNoiseLayer) return wave == 3;
    if (p == kcDetune) return wave == 3 || wave == 4;
    if (p == kcNoiseMetal) return wave != 3 && [self get:kcNoiseLayer] <= 0;
    return NO;
}

// a trackbar, as Windows 95 drew one: a sunken channel, navy filled up to the value (from the middle for a control that goes
// both ways), a raised thumb; the value to the right. The bar's span is x + 2 .. x + kBarW - 2.
- (void)bar:(const Row &)r dim:(BOOL)off {
    const ChipParamSpec &s = kChipParams[r.param];
    const CGFloat x = r.x + kBarDX, n = [self norm:r.param], span = kBarW - 4;
    sunken(NSMakeRect(x, r.y - 3, kBarW, 7), off ? kFace : kField);
    const BOOL bipolar = s.min < 0; const CGFloat from = bipolar ? 0.5 : 0, lo = std::fmin(from, n), hi = std::fmax(from, n);
    [rgb(kNavy, off ? 0.35 : 1) setFill]; fill(NSMakeRect(x + 2 + lo * span, r.y - 1, (hi - lo) * span, 3));
    if (bipolar) vline(x + kBarW / 2, r.y - 9, 4, kShadow);                         // the middle, marked above the channel
    NSRect th = NSMakeRect(std::round(x + 2 + n * span - 5), r.y - 8, 10, 16); raised(th);
    if (off) { [rgb(kFace, 0.5) setFill]; fill(th); }
    const BOOL inColumn = r.x == kColA || r.x == kColB || r.x == kColC;
    gRoom = NSMakeRect(r.x + kValDX - 2, r.y - 12, (inColumn ? kColW - kValDX : 126) + 2, 24);
    text([self valueText:r.param], r.x + kValDX, r.y, 13, rgb(off ? kShadow : kInk), -1, _drag == r.param);
    gRoom = NSZeroRect;
}
// the names of a row of blocks: the SOUND CHIP row's four chips, the NES WAVE row's first four waves, the sculpt's HAND and
// START FROM, or a choice control's choices
- (NSArray<NSString *> *)segNames:(const Row &)r {
    NSMutableArray<NSString *> *a = [NSMutableArray array];
    if (r.kind == rkChip) for (const char *c : kChips) [a addObject:@(c)];
    else if (r.kind == rkTool) for (const char *c : kTools) [a addObject:@(c)];
    else if (r.kind == rkStart) for (const char *c : kStarts) [a addObject:@(c)];
    else { const ChipParamSpec &s = kChipParams[r.param]; const int n = r.param == kcWave ? 4 : (int)s.max + 1;
           for (int i = 0; i < n; i++) [a addObject:r.param == kcWave && i == 1 ? @"TRI" : @(s.choices[i])]; }
    return a;
}
// where each block of such a row sits: from just past the row's name (the SOUND CHIP row: the whole column) to the column's
// right edge, each as wide as its name in bold and a ▶ need, what is left shared out
- (std::vector<NSRect>)segRects:(const Row &)r {
    NSArray<NSString *> *names = [self segNames:r]; std::vector<NSRect> out;
    const CGFloat x0 = r.kind == rkChip ? r.x : r.x + std::ceil(textW(@(r.label), 13, false)) + 12, x1 = r.x + kColW - 8, gap = 3;
    std::vector<CGFloat> need; CGFloat sum = 0; for (NSString *n in names) { need.push_back(r.kind == rkStart ? textW(n, 13, false) + 12 : textW(n, 13, true) + 22); sum += need.back(); }   // START AS's are buttons: no ▶
    const CGFloat avail = x1 - x0 - gap * (names.count - 1), extra = (avail - sum) / names.count;
    CGFloat x = x0;
    for (size_t k = 0; k < need.size(); k++) { const CGFloat w = extra >= 0 ? need[k] + extra : need[k] * avail / sum;
        out.push_back(NSMakeRect(std::round(x), r.y - 10, std::round(x + w) - std::round(x), 20)); x += w + gap; }
    return out;
}
- (int)segAt:(NSPoint)p row:(const Row &)r { std::vector<NSRect> q = [self segRects:r]; for (size_t i = 0; i < q.size(); i++) if (p.x >= q[i].origin.x - 2 && p.x < NSMaxX(q[i]) + 2) return (int)i; return -1; }
// a row of choices. The SOUND CHIP row is the Wave control seen as four chips; the NES WAVE row its first four waves
- (void)seg:(const Row &)r dim:(BOOL)off {
    NSArray<NSString *> *names = [self segNames:r]; std::vector<NSRect> q = [self segRects:r];
    const int wave = [self wave];
    const int cur = r.kind == rkChip ? (wave <= 3 ? 0 : wave == 8 ? -1 : wave >= 6 ? 3 : wave - 3) : (int)std::lround([self get:r.param]);     // SHAPES (8) is none of the chips: it lives on the cloud
    for (size_t i = 0; i < q.size(); i++) block(q[i], names[i], (int)i == cur, off);
}
// an ON / OFF switch: a checkbox, ticked when on, and the word
- (void)toggle:(const Row &)r dim:(BOOL)off {
    const BOOL on = [self get:r.param] >= 0.5f;
    checkBox(r.x + kBarDX, r.y, on, on ? @"ON" : @"OFF", off, on);
}
// ◀ value ▶: a sunken field between two raised arrow buttons; the left half steps back, the right half on
- (void)stepper:(const Row &)r dim:(BOOL)off {
    const NSRect q = NSMakeRect(r.x + kBarDX, r.y - 10, kSegW, 20); const int cur = (int)std::lround([self get:r.param]);
    sunken(q, off ? kFace : kField);
    const NSRect lb = NSMakeRect(q.origin.x + 2, q.origin.y + 2, 17, q.size.height - 4), rb = NSMakeRect(NSMaxX(q) - 19, q.origin.y + 2, 17, q.size.height - 4);
    raised(lb); raised(rb); NSColor *ink = rgb(off ? kShadow : kBlack);
    arrowMark(CGPointMake(lb.origin.x + 5, NSMidY(lb)), -1, ink); arrowMark(CGPointMake(NSMaxX(rb) - 5, NSMidY(rb)), 1, ink);
    NSString *v = @(kChipParams[r.param].choices[cur]);
    if (r.param >= kcFmRatioA && r.param <= kcFmRatioC) v = [@"x " stringByAppendingString:v];
    gRoom = NSMakeRect(NSMaxX(lb), q.origin.y, rb.origin.x - NSMaxX(lb), q.size.height);
    text(v, NSMidX(q), r.y, 13, ink, 0, YES); gRoom = NSZeroRect;
}

// how GENESIS FM's four operators are hooked up: a box for each, lines from each to the one it bends, and the ones you
// HEAR drawn sunken navy with a line to OUT (the others raised grey). Operator 1's loop is its feedback.
- (void)algo:(const Row &)r {
    static const float kPos[8][4][2] = {          // (column, row) of ops 1..4
        {{0, 1.5f}, {1, 1.5f}, {2, 1.5f}, {3, 1.5f}}, {{0, 1}, {0, 2}, {1, 1.5f}, {2, 1.5f}}, {{1, 1}, {0, 2}, {1, 2}, {2, 1.5f}}, {{0, 1}, {1, 1}, {1, 2}, {2, 1.5f}},
        {{0, 1}, {1, 1}, {0, 2}, {1, 2}}, {{0, 1.5f}, {1, 0.5f}, {1, 1.5f}, {1, 2.5f}}, {{0, 0.5f}, {1, 0.5f}, {1, 1.5f}, {1, 2.5f}}, {{0, 0}, {0, 1}, {0, 2}, {0, 3}},
    };
    const BOOL off = [self wave] != 4;
    int al = std::max(0, std::min(7, (int)std::lround([self get:kcFmAlgo])));
    const unsigned char *feeds = kChipFmFeeds[al];
    const CGFloat bx = r.x + 10, by = r.y - r.h / 2 + 6, cw = 46, rh = 18, bw = 24, bh = 16, outX = r.x + 190;
    auto at = [&](int o) { return NSMakePoint(bx + kPos[al][o][0] * cw, by + kPos[al][o][1] * rh + bh / 2); };
    NSColor *ink = rgb(off ? kShadow : kInk);
    [ink setStroke];
    for (int o = 0; o < 4; o++) {
        NSPoint p = at(o); NSBezierPath *l = [NSBezierPath bezierPath]; l.lineWidth = 1.5;
        if (feeds[o]) { for (int t = 1; t < 4; t++) if (feeds[o] & (1 << t)) { NSPoint q = at(t); [l moveToPoint:NSMakePoint(p.x + bw, p.y)]; [l lineToPoint:NSMakePoint(q.x, q.y)]; } }
        else { [l moveToPoint:NSMakePoint(p.x + bw, p.y)]; [l lineToPoint:NSMakePoint(outX - 6, p.y)]; [l lineToPoint:NSMakePoint(outX - 6, r.y)]; }
        [l stroke];
    }
    { NSBezierPath *l = [NSBezierPath bezierPath]; l.lineWidth = 1.5; NSPoint p = at(0);            // op 1's feedback loop, over its box
      [l moveToPoint:NSMakePoint(p.x + bw - 4, p.y - bh / 2)]; [l curveToPoint:NSMakePoint(p.x + 4, p.y - bh / 2) controlPoint1:NSMakePoint(p.x + bw, p.y - bh - 2) controlPoint2:NSMakePoint(p.x, p.y - bh - 2)]; [l stroke]; }
    for (int o = 0; o < 4; o++) {
        NSPoint p = at(o); NSRect q = NSMakeRect(p.x, p.y - bh / 2, bw, bh); BOOL heard = feeds[o] == 0;
        if (heard) sunken(q, off ? kShadow : kNavy); else raised(q);
        gRoom = q; text([NSString stringWithFormat:@"%d", o + 1], NSMidX(q), NSMidY(q), 13, heard ? rgb(kOnText) : ink, 0, YES); gRoom = NSZeroRect;
    }
    text(@"OUT", outX, r.y, 13, ink, -1, YES);                     // where the heard ones' lines end
    text(@"DARK = HEARD", r.x + kColW - 14, r.y + 24, 13, ink, 1);
}
- (NSRect)drawRectOf:(const Row &)r { return NSMakeRect(r.x + 4, r.y - r.h / 2 + 6, 32 * 8, 16 * 4); }
// the GAME BOY wave: 32 steps of 0..15 as a navy column each in a sunken white field. Press and drag in it to draw your own
// (it becomes YOUR OWN)
- (void)drawBox:(const Row &)r {
    NSRect q = [self drawRectOf:r]; ChipUserWave w = [self shownWave];
    BOOL own = (int)std::lround([self get:kcWaveShape]) == kChipWaveOwn, off = [self wave] != 5 && !own;
    sunken(NSInsetRect(q, -3, -3), kField);
    hline(q.origin.x, NSMidY(q), q.size.width, kLight);                     // the middle line
    for (int k = 0; k < 32; k++) {
        CGFloat h = (w.v[k] + 1) * 4, x = q.origin.x + k * 8;
        [rgb(off ? kShadow : kNavy) setFill]; fill(NSMakeRect(x + 1, NSMaxY(q) - h, 6, h));
        [rgb(kBlack) setFill]; fill(NSMakeRect(x + 1, NSMaxY(q) - h, 6, 2));    // its top, darker
    }
    text(own ? @"YOUR OWN WAVE: DRAG TO CHANGE IT" : @"DRAG IN HERE TO DRAW YOUR OWN WAVE", q.origin.x - 3, NSMaxY(q) + 13, 13, rgb(kInk));
}

// ---------------------------------------------------------------- 3D HANDS
- (void)blit:(uint32_t *)px into:(NSRect)q {
    CGContextRef g = [NSGraphicsContext currentContext].CGContext;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef dp = CGDataProviderCreateWithData(nullptr, px, (size_t)chiphands::PW * chiphands::PH * 4, nullptr);
    CGImageRef img = CGImageCreate(chiphands::PW, chiphands::PH, 8, 32, chiphands::PW * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, dp, nullptr, false, kCGRenderingIntentDefault);
    CGContextSaveGState(g); CGContextSetInterpolationQuality(g, kCGInterpolationNone);
    CGContextTranslateCTM(g, q.origin.x, NSMaxY(q)); CGContextScaleCTM(g, 1, -1);
    CGContextDrawImage(g, CGRectMake(0, 0, q.size.width, q.size.height), img);
    CGContextRestoreGState(g); CGImageRelease(img); CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
}
// a line of help lettered over a stage: bold, its brightest step on a drop of its floor
- (void)caption:(NSString *)s x:(CGFloat)x y:(CGFloat)y scene:(int)scene align:(int)al in:(NSRect)q {
    const chiphands::Pal &P = chiphands::kPals[scene];
    gRoom = q; overPicture(s, x, y, al, rgb(P.ramp[4]), rgb(P.bg)); gRoom = NSZeroRect;
}
- (void)stage:(const Row &)r {
    const int scene = [self sceneNo]; NSRect q = stageRect(r); chiphands::Pix c;
    if (r.kind == rkRoom) {
        c.px = _roomPx; BOOL orb = [self get:kcRoomOrbit] >= 0.5f;
        float x = [self get:kcRoomX] / 100, z = [self get:kcRoomFront] / 100, h = [self get:kcRoomHeight] / 100;
        float lx = _scope.count ? _scope.roomX : x, lz = _scope.count ? _scope.roomZ : z;
        chiphands::room(c, scene, x, z, h, orb, lx, lz);
    } else if (r.kind == rkLand) {
        c.px = _landPx; float pos = [self get:kcLandTravel] >= 0.5f && _scope.count ? _scope.landPos : [self get:kcLandPlace] / 100 * 11;
        chiphands::land(c, scene, pos, [self get:kcLandTilt] / 100);
    } else {
        c.px = _sculptPx; ChipSculpt h = [self sculptNow];
        float key[4] = {[self get:kcSculptDepth], [self get:kcSculptTilt], [self get:kcSculptSpin], (float)scene};
        if (memcmp(key, _sculptKey, sizeof key) || memcmp(&h, &_sculptShown, sizeof h)) {
            chiphands::sculpt(c, scene, h, key[0], key[1], key[2]); memcpy(_sculptKey, key, sizeof key); _sculptShown = h;
        }
    }
    sunken(NSInsetRect(q, -2, -2), kBlack);
    [self blit:c.px into:q];
    const CGFloat x0 = q.origin.x + 6, y0 = q.origin.y + 12, y1 = y0 + 17;
    if (r.kind == rkRoom) { [self caption:@"BALL = SOUND, YOU = HEAD" x:x0 y:y0 scene:scene align:-1 in:q]; [self caption:@"DRAG IT ROUND, SCROLL = HEIGHT" x:x0 y:y1 scene:scene align:-1 in:q]; }
    else if (r.kind == rkLand) { [self caption:(scene == 2 ? @"THE INKED PATH IS THE WAVE" : @"THE BRIGHT PATH IS THE WAVE") x:x0 y:y0 scene:scene align:-1 in:q];
        [self caption:@"UP-DOWN MOVES IT, SIDEWAYS TILTS" x:x0 y:y1 scene:scene align:-1 in:q];
        [self caption:@"NEAR: SOFT SINE   FAR: BUZZ" x:NSMaxX(q) - 6 y:NSMaxY(q) - 12 scene:scene align:1 in:q]; }
    else { static NSString *const kHow[3] = {@"DRAG THE EDGE: PULL OUT, PUSH IN", @"RUB IT TO SMOOTH THE DENTS", @"DRAG TO ROLL THE BALL ROUND"};
        [self caption:(scene == 2 ? @"ITS INKED OUTLINE IS THE SOUND" : @"ITS BRIGHT OUTLINE IS THE SOUND") x:x0 y:y0 scene:scene align:-1 in:q]; [self caption:kHow[_tool] x:x0 y:y1 scene:scene align:-1 in:q]; }
}
// a row of buttons that are not one control: PLAY IT, the sculpt's HAND, START FROM
- (NSRect)useRect:(const Row &)r { return NSMakeRect(r.x + kBarDX, r.y - 10, kSegW, 20); }
- (void)handsRow:(const Row &)r {
    if (r.kind == rkUse) {
        const BOOL on = [self wave] == r.param;
        block([self useRect:r], on ? @"PLAYING IT NOW" : (r.param == 6 ? @"PLAY THE LAND" : @"PLAY THE BALL"), on);
        return;
    }
    NSArray<NSString *> *names = [self segNames:r]; std::vector<NSRect> q = [self segRects:r];
    for (size_t i = 0; i < q.size(); i++) block(q[i], names[i], r.kind == rkTool && (int)i == _tool);
}
- (NSPoint)stagePt:(NSPoint)p of:(int)kind { NSRect q = stageRect(*rowOf(kind, true)); return NSMakePoint((p.x - q.origin.x) / 2, (p.y - q.origin.y) / 2); }
- (void)hold {                                            // hold a note while a 3D drag moves, so you hear it change
    if (!_audition) return;
    if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0);
    _auditionNote = 60; ++_auditionSerial; MusicDeviceMIDIEvent(_au, 0x90, 60, 100, 0); _holding = YES;
}
- (void)roomTo:(NSPoint)p {
    NSPoint s = [self stagePt:p of:rkRoom]; float x, z;
    if (chiphands::roomCam().onPlane(s.x, s.y, [self get:kcRoomHeight] / 100, x, z)) { [self set:kcRoomX to:x * 100]; [self set:kcRoomFront to:z * 100]; }
}
// the land row under a stage height: where the middle of each ridge is drawn, read backwards
- (float)landRowAt:(CGFloat)sy {
    chiphands::Cam cam = chiphands::landCam(); float ys[12];
    for (int r = 0; r < 12; r++) { float x, d; cam.proj(chiphands::landPoint(15.5f, r, 7.5f), x, ys[r], d); }
    if (sy >= ys[0]) return 0; if (sy <= ys[11]) return 11;
    for (int r = 0; r < 11; r++) if (sy <= ys[r] && sy >= ys[r + 1]) return r + (ys[r] - sy) / std::max(1e-3f, ys[r] - ys[r + 1]);
    return 0;
}
- (void)sculptTo:(NSPoint)p first:(BOOL)first {
    NSPoint s = [self stagePt:p of:rkSculpt]; double th, rho; chiphands::sculptPolar(s.x, s.y, th, rho);
    if (rho > 2.0) return;
    ChipSculpt h = [self sculptNow]; float dp = [self get:kcSculptDepth], tl = [self get:kcSculptTilt], sp = [self get:kcSculptSpin];
    double from = first ? th : _lastTheta, d = std::remainder(th - from, 2 * M_PI); int n = std::max(1, (int)std::ceil(std::fabs(d) / 0.08));
    for (int k = 1; k <= n; k++) chiphands::sculptPull(h, dp, tl, sp, from + d * k / n, rho, _tool == toolSmooth);
    _lastTheta = th; [self setSculpt:h]; [self setNeedsDisplayInRect:stageRect(*rowOf(rkSculpt, true))];
}
- (BOOL)handsDown:(NSPoint)p event:(NSEvent *)e {          // a press on a stage or on the picture: YES if it was taken
    _from = p;
    if (NSPointInRect(p, kPicHit)) {                      // GRAB THE PICTURE
        if (e.clickCount == 2) { for (int k : {kcGrabTone, kcGrabBright, kcGrabSpace}) [self change:k to:0]; return YES; }
        _stage = stGrab; _fromA = [self get:kcGrabTone]; _fromB = [self get:kcGrabBright];
        [self gesture:kcGrabTone begin:YES]; [self gesture:kcGrabBright begin:YES]; [self hold]; [self setNeedsDisplay:YES]; return YES;
    }
    if (!_hands) return NO;
    if (NSPointInRect(p, stageRect(*rowOf(rkRoom, true)))) {
        _stage = stRoom; [self gesture:kcRoomX begin:YES]; [self gesture:kcRoomFront begin:YES]; [self roomTo:p]; [self hold]; return YES;
    }
    if (NSPointInRect(p, stageRect(*rowOf(rkLand, true)))) {
        _stage = stLand; _fromB = [self get:kcLandTilt]; [self gesture:kcLandPlace begin:YES]; [self gesture:kcLandTilt begin:YES];
        if ([self wave] != 6) [self change:kcWave to:6];
        [self set:kcLandPlace to:[self landRowAt:[self stagePt:p of:rkLand].y] / 11 * 100]; [self hold]; return YES;
    }
    if (NSPointInRect(p, stageRect(*rowOf(rkSculpt, true)))) {
        _stage = stSculpt; if ([self wave] != 7) [self change:kcWave to:7];
        if (_tool == toolTurn) { _fromA = [self get:kcSculptSpin]; _fromB = [self get:kcSculptTilt]; [self gesture:kcSculptSpin begin:YES]; [self gesture:kcSculptTilt begin:YES]; }
        else [self sculptTo:p first:YES];
        [self hold]; return YES;
    }
    return NO;
}
- (void)handsDrag:(NSPoint)p {
    CGFloat dx = p.x - _from.x, dy = p.y - _from.y;
    if (_stage == stCloud) { [self set:kcShape to:_fromA + dx / 3]; [self set:kcShapeBend to:_fromB - dy / 2]; return; }     // the cloud: 900 px across = every shape, 200 px up = full bend
    if (_stage == stGrab) { [self set:kcGrabTone to:_fromA + dx / (W / 2 - 80) * 100]; [self set:kcGrabBright to:_fromB - dy / kGrabSpan * 100]; }
    else if (_stage == stRoom) [self roomTo:p];
    else if (_stage == stLand) { [self set:kcLandPlace to:[self landRowAt:[self stagePt:p of:rkLand].y] / 11 * 100]; [self set:kcLandTilt to:_fromB + dx * 0.6f]; }
    else if (_stage == stSculpt) {
        if (_tool == toolTurn) { float sp = std::fmod(_fromA + dx * 1.2f, 360.0f); if (sp < 0) sp += 360; [self set:kcSculptSpin to:sp]; [self set:kcSculptTilt to:_fromB - dy * 0.8f]; }
        else [self sculptTo:p first:NO];
    }
}
- (void)handsUp {
    if (_stage == stCloud) { [self gesture:kcShape begin:NO]; [self gesture:kcShapeBend begin:NO]; }
    if (_stage == stGrab) { [self gesture:kcGrabTone begin:NO]; [self gesture:kcGrabBright begin:NO]; }
    else if (_stage == stRoom) { [self gesture:kcRoomX begin:NO]; [self gesture:kcRoomFront begin:NO]; }
    else if (_stage == stLand) { [self gesture:kcLandPlace begin:NO]; [self gesture:kcLandTilt begin:NO]; }
    else if (_stage == stSculpt && _tool == toolTurn) { [self gesture:kcSculptSpin begin:NO]; [self gesture:kcSculptTilt begin:NO]; }
    _stage = stNone;
    if (_holding) { _holding = NO; [self release:_auditionSerial]; }
    [self setNeedsDisplay:YES];
}

// ---------------------------------------------------------------- mouse
- (const Row *)rowAt:(NSPoint)p {
    for (const Row &r : [self rowsNow]) {
        if (r.kind == rkHeader || r.kind == rkAlgo || r.kind == rkDraw || r.kind == rkRoom || r.kind == rkLand || r.kind == rkSculpt || std::fabs(p.y - r.y) > kRowH / 2 - 1) continue;
        if (r.kind == rkSeg || r.kind == rkChip || r.kind == rkTool || r.kind == rkStart) { if ([self segAt:p row:r] >= 0) return &r; continue; }
        if (p.x >= r.x + kBarDX - 6 && p.x <= r.x + kBarDX + (r.kind == rkSlider ? kBarW : (r.kind == rkToggle ? 74 : kSegW)) + 6) return &r;
    }
    return nullptr;
}
- (int)presetAt:(NSPoint)p {
    for (const Cell &c : cells(_page)) if (NSPointInRect(p, cellRect(c))) return c.preset;
    return -1;
}
- (BOOL)drawAt:(NSPoint)p first:(BOOL)first {
    const Row *r = rowOf(rkDraw); NSRect q = [self drawRectOf:*r];
    if (first && !NSPointInRect(p, NSInsetRect(q, -3, -3))) return NO;
    int col = std::max(0, std::min(31, (int)((p.x - q.origin.x) / 8))), lv = std::max(0, std::min(15, (int)std::floor((NSMaxY(q) - p.y) / 4)));
    ChipUserWave w = [self shownWave];
    if (first && (int)std::lround([self get:kcWaveShape]) != kChipWaveOwn) {      // start from the shape you were looking at
        [self change:kcWaveShape to:kChipWaveOwn];
    }
    if (first && [self wave] != 5) [self change:kcWave to:5];
    int from = first || _drawLast < 0 ? col : _drawLast;
    for (int k = std::min(from, col); k <= std::max(from, col); k++) {           // fill the columns a fast drag skipped
        float t = from == col ? 1 : (float)(k - from) / (col - from); int a = w.v[from], b = lv;
        w.v[k] = (unsigned char)(k == col ? lv : std::lround(a + (b - a) * t));
    }
    _drawLast = col;
    AudioUnitSetProperty(_au, kChipProperty_UserWave, kAudioUnitScope_Global, 0, &w, sizeof w);
    [self setNeedsDisplay:YES];
    return YES;
}
- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (_menu == 0) { if ([self mainDown:p event:e]) return; }
    else if (_menu == 2) { [self drumsDown:p event:e]; return; }
    else if (_menu == 3) { if ([self yourDown:p event:e]) return; }
    else {
    if (NSPointInRect(p, kDeskBtnOld)) { [self goMenu:4 hands:_hands]; return; }
    if (NSPointInRect(p, kBackBtn)) { [self goMenu:0 hands:_hands]; return; }
    if (NSPointInRect(p, kSideBtn)) { [self goMenu:2 hands:_hands]; return; }
    for (int i = 0; i < kNumPages; i++) if (NSPointInRect(p, pageRect(i))) { _page = i; [self setNeedsDisplay:YES]; return; }
    int pr = [self presetAt:p];
    if (pr >= 0) { [self loadPreset:pr]; return; }
    if (NSPointInRect(p, kAudBox)) { _audition = !_audition; if (!_audition) [self release:_auditionSerial]; [self setNeedsDisplay:YES]; return; }
    for (int i = 0; i < 2; i++) if (NSPointInRect(p, modeRect(i))) { _hands = i == 1; [self setNeedsDisplay:YES]; return; }
    if ([self handsDown:p event:e]) return;
    _drawLast = -1;
    if (!_hands && [self drawAt:p first:YES]) {                    // drawing a wave: hold a note while you draw, so you hear it change
        _drawing = YES;
        if (_audition) { if (_auditionNote >= 0) MusicDeviceMIDIEvent(_au, 0x80, _auditionNote, 0, 0); _auditionNote = 60; ++_auditionSerial; MusicDeviceMIDIEvent(_au, 0x90, 60, 100, 0); }
        return;
    }
    }
    const Row *r = [self rowAt:p];
    if (!r) return;
    if (r->kind == rkUse) { if ([self wave] != r->param) [self change:kcWave to:r->param]; return; }
    if (r->kind == rkTool) { _tool = std::max(0, std::min(2, [self segAt:p row:*r])); [self setNeedsDisplay:YES]; return; }
    if (r->kind == rkStart) {
        int i = std::max(0, std::min(3, [self segAt:p row:*r])); ChipSculpt h; chipSculptStart(i, h); [self setSculpt:h];
        if ([self wave] != 7) [self change:kcWave to:7];
        if (_audition) { [self hold]; __weak VIEW_CLASS *weak = self; int serial = _auditionSerial;
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 700 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ VIEW_CLASS *me = weak; if (me) [me release:serial]; }); _holding = NO; }
        [self setNeedsDisplay:YES]; return;
    }
    const ChipParamSpec &s = kChipParams[r->param];
    CGFloat x = r->x + kBarDX;
    if (r->kind == rkSlider) {
        if (e.clickCount == 2) { [self change:r->param to:s.def]; return; }
        _drag = r->param; _lastX = p.x; [self gesture:_drag begin:YES];
        if (!(e.modifierFlags & NSEventModifierFlagShift)) [self set:_drag to:[self valueAt:(p.x - x - 2) / (kBarW - 4) of:_drag]];
        [self setNeedsDisplay:YES];
    } else if (r->kind == rkChip) {
        int i = std::max(0, [self segAt:p row:*r]), wave = [self wave];
        if (i == 0 && wave > 3) [self change:kcWave to:0]; else if (i == 1) [self change:kcWave to:4]; else if (i == 2) [self change:kcWave to:5];
        else if (i == 3) { if (wave != 6 && wave != 7) [self change:kcWave to:6]; _hands = YES; [self setNeedsDisplay:YES]; }
    } else if (r->kind == rkSeg) {
        int i = [self segAt:p row:*r];
        if (i >= 0) [self change:r->param to:i];
    } else if (r->kind == rkToggle) {
        [self change:r->param to:[self get:r->param] >= 0.5f ? 0 : 1];
    } else {
        int cur = (int)std::lround([self get:r->param]), n = (int)s.max + 1;
        [self change:r->param to:(cur + (p.x < x + kSegW / 2 ? n - 1 : 1)) % n];
    }
}
- (void)mouseDragged:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    if (_drawing) { [self drawAt:p first:NO]; return; }
    if (_stage != stNone) { [self handsDrag:p]; return; }
    if (_drag < 0) return;
    CGFloat x = 0; for (const Row &r : [self rowsNow]) if (r.kind == rkSlider && r.param == _drag) x = r.x + kBarDX;
    if (e.modifierFlags & NSEventModifierFlagShift) [self set:_drag to:[self valueAt:[self norm:_drag] + (p.x - _lastX) / (kBarW - 4) / 8 of:_drag]];
    else [self set:_drag to:[self valueAt:(p.x - x - 2) / (kBarW - 4) of:_drag]];
    _lastX = p.x;
}
- (void)mouseUp:(NSEvent *)e {
    if (_drawing) { _drawing = NO; _drawLast = -1; [self release:_auditionSerial]; return; }
    if (_stage != stNone) { [self handsUp]; return; }
    if (_drag >= 0) { [self gesture:_drag begin:NO]; _drag = -1; [self setNeedsDisplay:YES]; }
}
- (void)scrollWheel:(NSEvent *)e {
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    const CGFloat step = e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002 : 0.01);
    if (_menu == 0) { if (NSPointInRect(p, kCloudHit)) { if ([self wave] != 8) [self change:kcWave to:8]; [self set:kcShapeSync to:[self get:kcShapeSync] + step * 100]; } else { const Row *r = [self rowAt:p]; if (r && r->kind == rkSlider) [self set:r->param to:[self valueAt:[self norm:r->param] + step of:r->param]]; } return; }   // the cloud: sync
    if (NSPointInRect(p, kPicHit)) { [self set:kcGrabSpace to:[self get:kcGrabSpace] + step * 100]; return; }                       // the picture: space
    if (_hands && _menu == 1 && NSPointInRect(p, stageRect(*rowOf(rkRoom, true)))) { [self set:kcRoomHeight to:[self get:kcRoomHeight] + step * 200]; return; }   // the room: height
    const Row *r = [self rowAt:p];
    if (!r || r->kind != rkSlider) return;
    [self set:r->param to:[self valueAt:[self norm:r->param] + e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 0.002 : 0.01) of:r->param]];
}
@end

@interface FACTORY_CLASS : NSObject <AUCocoaUIBase>
@end
@implementation FACTORY_CLASS
- (unsigned)interfaceVersion { return 0; }
- (NSString *)description { return @"Frost Chip"; }
- (NSView *)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size { return frost::winsize::fit([[VIEW_CLASS alloc] initWithAU:au]); }
@end

static void chipViewsAUGone(void *u) {   // ChipAU's destructor (frost::live::gone): its windows stop their timers and stop calling it
    void (^stop)(void) = ^{ for (VIEW_CLASS *v in chipLiveViews().allObjects) [v auGone:(AudioUnit)u]; chipDeskAUGone(u); };
    if ([NSThread isMainThread]) stop(); else dispatch_async(dispatch_get_main_queue(), stop);
}
