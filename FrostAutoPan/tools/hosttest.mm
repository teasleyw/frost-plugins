// hosttest: the BUILT FrostAutoPan.component, loaded and used the way a host does (FL's tempo and beat through the AU
// host callbacks). Nothing is played aloud.
//   tools/hosttest au/build/FrostAutoPan.component shots
// Build: clang++ -std=c++17 -fobjc-arc -arch arm64 tools/hosttest.mm -framework AudioToolbox -framework AudioUnit
//        -framework AppKit -framework CoreAudio -framework QuartzCore -o tools/hosttest
#import <Cocoa/Cocoa.h>
#include <objc/message.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/autopan.hpp"
#include "../au/ap_look.h"
namespace hc = frost::hostcheck;
using namespace autopan;
using Wave = std::vector<float>;
constexpr double kSr = 48000, kBpm = 87, kSpb = kSr * 60 / kBpm;

// the "song": its clock is the sample about to be rendered
static double gPos = 0; static bool gPlaying = true;
static OSStatus beatAndTempo(void *, Float64 *beat, Float64 *tempo) { if (beat) *beat = gPos / kSpb; if (tempo) *tempo = kBpm; return noErr; }
static OSStatus musicalTime(void *, UInt32 *toNext, Float32 *num, UInt32 *den, Float64 *downbeat) {
    const double b = gPos / kSpb; if (toNext) *toNext = 0; if (num) *num = 4; if (den) *den = 4; if (downbeat) *downbeat = std::floor(b / 4) * 4; return noErr; }
static void giveClock(AudioUnit u) {
    HostCallbackInfo h{}; h.beatAndTempoProc = beatAndTempo; h.musicalTimeLocationProc = musicalTime;
    AudioUnitSetProperty(u, kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, 0, &h, sizeof h);
}
static Wave hats(double beats) {
    Wave x((size_t)(beats * kSpb) + 4800, 0.f); uint32_t seed = 12345;
    for (double b = 0; b < beats - 1e-9; b += 0.25) {
        const size_t s = (size_t)std::llround(b * kSpb); float prev = 0;
        for (int i = 0; i < 2400 && s + i < x.size(); i++) { seed = seed * 1664525u + 1013904223u; const float n = ((seed >> 8) / 8388608.0f) - 1;
            const float v = n * std::exp(-i / (0.025f * (float)kSr) * 4.6f); x[s + i] += 0.4f * (v - prev); prev = v; }
    }
    return x;
}
static ApLook look(AudioUnit u) { ApLook k{}; UInt32 n = sizeof k; AudioUnitGetProperty(u, kApLookProperty, kAudioUnitScope_Global, 0, &k, &n); return k; }
static float knob(AudioUnit u, int p) { AudioUnitParameterValue v = 0; AudioUnitGetParameter(u, (AudioUnitParameterID)p, kAudioUnitScope_Global, 0, &v); return v; }
template <class T> static T ask(NSView *v, const char *sel) { return ((T (*)(id, SEL))objc_msgSend)(v, sel_registerName(sel)); }

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { puts("hosttest <FrostAutoPan.component> <folder for the photographs>"); return 2; }
        [NSApplication sharedApplication];
        NSString *shots = @(argv[2]);
        AudioComponent c = hc::registerBundle(argv[1], CFSTR("AutoPanAUFactory"), {kAudioUnitType_Effect, 'FAPn', 'FrML', 0, 0}, CFSTR("Frost: Auto Pan (host test)"));
        hc::Src src; src.x[0] = hats(8); src.x[1] = src.x[0];
        AudioUnit u = c ? hc::openEffect(c, kSr, 2, {hc::feed, &src}, nullptr, 1024) : nullptr;
        hc::check(c && u, "the built bundle loads and opens as a stereo effect at 48 kHz");
        if (!u) return 1;
        giveClock(u);
        Wave L, R;
        auto play = [&](size_t frames, bool tick = false) {
            for (size_t done = 0; done < frames; done += 208) { gPos = (double)src.pos; hc::render(u, 208, L, &R); src.pos += 208; if (tick) hc::pump(0.001); } };
        { Float64 lat = 0; UInt32 n = sizeof lat; AudioUnitGetProperty(u, kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0, &lat, &n);
          hc::check(std::fabs(lat - 144 / kSr) < 1e-9, "it tells the host its 3 ms look-ahead (seconds)", lat); }
        // presets
        { CFArrayRef list = nullptr; UInt32 n = sizeof list; AudioUnitGetProperty(u, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &list, &n);
          bool names = list && CFArrayGetCount(list) == kNumPresets;
          for (int i = 0; names && i < kNumPresets; i++) names = [(__bridge NSString *)((const AUPreset *)CFArrayGetValueAtIndex(list, i))->presetName isEqualToString:@(kPresets[i].name)];
          hc::check(names, "it lists the five factory presets by name");
          AUPreset p = {2, CFSTR("Roll Sweep 1/32")}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &p, sizeof p);
          bool set = true; for (int k = 0; k < kNumParams; k++) set &= knob(u, k) == kPresets[2].v[k];
          hc::check(set, "choosing Roll Sweep 1/32 sets every knob to it"); if (list) CFRelease(list); }
        // the built plugin is the offline engine, FL's clock and all (two presets)
        for (int pi : {0, 1}) {
            for (int k = 0; k < kNumParams; k++) AudioUnitSetParameter(u, k, kAudioUnitScope_Global, 0, kPresets[pi].v[k], 0);
            AudioUnitReset(u, kAudioUnitScope_Global, 0); src.pos = 0; L.clear(); R.clear();
            play((size_t)(6 * kSpb));
            Engine e; e.prepare(kSr, 1024); for (int k = 0; k < kNumParams; k++) e.set(k, kPresets[pi].v[k]);
            Wave el(src.x[0].begin(), src.x[0].begin() + L.size()), er = el;
            for (size_t at = 0; at < el.size(); at += 208) { e.transport(true, kBpm, at / kSpb, 4, std::floor(at / kSpb / 4) * 4); e.process(el.data() + at, er.data() + at, 208); }
            double d = 0, pk = 0; for (size_t i = 0; i < L.size(); i++) { d = std::max({d, (double)std::fabs(L[i] - el[i]), (double)std::fabs(R[i] - er[i])}); pk = std::max(pk, (double)std::fabs(L[i])); }
            char what[200]; snprintf(what, sizeof what, "%s through the plugin, on FL's clock, is the offline engine's samples (largest difference, peak)", kPresets[pi].name);
            hc::check(d < 1e-6 && pk > 0.05, what, d, pk);
            hc::check(look(u).synced == 1 && std::fabs(look(u).bpm - kBpm) < 0.01, "the window is told it is locked to the song and its tempo (BPM)", look(u).bpm);
        }
        // with no song clock it runs free (control for the above)
        { hc::Src s2; s2.x[0] = src.x[0]; s2.x[1] = s2.x[0]; AudioUnit u2 = hc::openEffect(c, kSr, 2, {hc::feed, &s2}, nullptr, 1024);
          Wave a, b; for (int i = 0; i < 100; i++) { hc::render(u2, 208, a, &b); s2.pos += 208; }
          hc::check(look(u2).synced == 0 && look(u2).bpm == 0, "control: a host that gives no tempo gets the free rate (synced flag, BPM)", look(u2).synced, look(u2).bpm);
          AudioUnitUninitialize(u2); AudioComponentInstanceDispose(u2); }

        // the window
        for (int k = 0; k < kNumParams; k++) AudioUnitSetParameter(u, k, kAudioUnitScope_Global, 0, kPresets[0].v[k], 0);
        NSView *v = hc::openWindow(u);
        hc::check(v && v.bounds.size.width == 980 && v.bounds.size.height == 430, "it has a window, drawn at 980 x 430");
        if (!v) return 1;
        src.pos = (size_t)(0.25 * kSpb) - 1800; play(2080, true); hc::pump(0.15);   // a hat landed at a 16th: the sound is right
        const float panA = look(u).pan; hc::shot(v, [shots stringByAppendingPathComponent:@"window.png"]);
        NSBitmapImageRep *ra = hc::cachedSnapshot(v);
        src.pos = (size_t)(0.5 * kSpb) - 1800; play(2080, true); hc::pump(0.15);
        const float panB = look(u).pan; NSBitmapImageRep *rb = hc::cachedSnapshot(v);
        long differ = 0; { const unsigned char *a = ra.bitmapData, *b = rb.bitmapData; const NSInteger bytes = ra.bytesPerRow * ra.pixelsHigh;
            for (NSInteger i = 0; i < bytes; i++) differ += a[i] != b[i]; }
        hc::check(panA > 0.6f && panB < -0.6f && differ > 1000, "the dot moves live: one 16th apart the sound is on the other side and the picture changed (pan then, pan now)", panA, panB);
        hc::shot(v, [shots stringByAppendingPathComponent:@"window-left.png"]);
        // clicks
        { const CGFloat bw = (586 - 32 - 4 * 6) / 5.0; hc::click(v, NSMakePoint(376 + 16 + 4 * (bw + 6) + bw / 2, 66 + 17));
          hc::check(knob(u, kShape) == kPingPong, "a click on Ping-Pong chooses it (shape)", knob(u, kShape));
          const CGFloat gw = (586 - 32 - 6 * 6) / 7.0; hc::click(v, NSMakePoint(376 + 16 + 5 * (gw + 6) + gw / 2, 150 + 17));
          hc::check(knob(u, kRate) == kSixteenth, "a click on 1/16 chooses it (rate)", knob(u, kRate));
          hc::click(v, NSMakePoint(376 + 16 + 6 * (gw + 6) + gw / 2, 192 + 17)); const float off = knob(u, kSync);
          hc::click(v, NSMakePoint(376 + 16 + 6 * (gw + 6) + gw / 2, 192 + 17));
          hc::check(off == 0 && knob(u, kSync) == 1, "SYNC clicked turns off, clicked again on (after one click, after two)", off, knob(u, kSync));
          const NSPoint width = NSMakePoint(376 + 16 + 70 * 0.5 + 4, 330); AudioUnitSetParameter(u, kWidth, kAudioUnitScope_Global, 0, 40, 0);
          hc::clickDrag(v, width, NSMakePoint(width.x, width.y - 60), 5); const float up = knob(u, kWidth); hc::click(v, width, 0, 2);
          hc::check(up > 60 && knob(u, kWidth) == kParams[kWidth].def, "WIDTH dragged up goes up, a double-click puts it back (after the drag, after the double-click)", up, knob(u, kWidth));
          play(2080, true); hc::pump(0.15); hc::shot(v, [shots stringByAppendingPathComponent:@"window-ping-pong.png"]); }
        // every word fits and none sits on another: every shape, sync on and off, pans across, centre and width extremes
        { for (int s = 0; s < kNumShapes; s++) for (int sync : {1, 0}) for (float cen : {-100.f, 0.f, 100.f}) for (float w : {0.f, 100.f}) {
              AudioUnitSetParameter(u, kShape, kAudioUnitScope_Global, 0, s, 0); AudioUnitSetParameter(u, kSync, kAudioUnitScope_Global, 0, sync, 0);
              AudioUnitSetParameter(u, kCenter, kAudioUnitScope_Global, 0, cen, 0); AudioUnitSetParameter(u, kWidth, kAudioUnitScope_Global, 0, w, 0);
              AudioUnitSetParameter(u, kSteps, kAudioUnitScope_Global, 0, 16, 0); AudioUnitSetParameter(u, kRate, kAudioUnitScope_Global, 0, kSixteenthTrip, 0);
              play(416, true); hc::pump(0.06); (void)hc::snapshot(v, 1); }
          const CGFloat worst = ask<CGFloat>(v, "worstFit"); const int cut = ask<int>(v, "cutWords"), over = ask<int>(v, "overlaps");
          if (cut) printf("      a word that did not fit: \"%s\"\n", ask<NSString *>(v, "cutWord").UTF8String);
          if (over) printf("      words printed on each other: %s\n", ask<NSString *>(v, "overlapPair").UTF8String);
          hc::check(worst >= 13 && cut == 0, "every word is 13 pt or more and fits, in 120 states (smallest size a word needed, words cut)", worst, cut);
          hc::check(over == 0, "no word is printed on top of another in those states (pairs sharing ink)", over); }
        // the window shrunk with the kit's grip size (60%): what it looks like on screen at that size
        { for (int k = 0; k < kNumParams; k++) AudioUnitSetParameter(u, k, kAudioUnitScope_Global, 0, kPresets[0].v[k], 0);
          play(2080, true); hc::pump(0.15);
          // the grip's own way (setFrameSize, which the kit's fit() taught this view's class to keep its drawing space
          // through); the kit's apply() is not called from here: the plugin bundle has its own hidden copy of the kit
          [v setFrameSize:NSMakeSize(588, 258)]; hc::pump(0.1); const CGFloat s = v.frame.size.width / v.bounds.size.width;
          NSBitmapImageRep *full = hc::cachedSnapshot(v);
          const NSSize f = v.frame.size;
          NSBitmapImageRep *small = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:(NSInteger)(f.width * 2) pixelsHigh:(NSInteger)(f.height * 2)
              bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
          [NSGraphicsContext saveGraphicsState]; NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:small];
          NSGraphicsContext.currentContext.imageInterpolation = NSImageInterpolationHigh;
          [full drawInRect:NSMakeRect(0, 0, f.width * 2, f.height * 2) fromRect:NSZeroRect operation:NSCompositingOperationCopy fraction:1 respectFlipped:YES hints:nil];
          [NSGraphicsContext restoreGraphicsState];
          hc::writePNG(small, [shots stringByAppendingPathComponent:@"window-shrunk-60.png"]); printf("      wrote %s/window-shrunk-60.png (bounds %.3f x %.3f)\n", shots.UTF8String, v.bounds.size.width, v.bounds.size.height);
          hc::check(std::fabs(s - 0.6) < 1e-6 && std::fabs(f.width - 588) < 1 && std::fabs(v.bounds.size.width - 980) < 0.5, "the kit's grip shrinks it to 60% (scale, frame width; it still draws in its own 980-wide space)", s, f.width);
          [v setFrameSize:NSMakeSize(980, 430)]; }
        AudioUnitUninitialize(u); AudioComponentInstanceDispose(u); hc::pump(0.3);
        int closed = 0; const int bad = hc::closeCheck(c, @"timer", false, &closed); hc::oks() += closed; hc::fails() += bad;
        printf("\n%d ok, %d failed\n", hc::oks(), hc::fails());
        return hc::fails() ? 1 : 0;
    }
}
