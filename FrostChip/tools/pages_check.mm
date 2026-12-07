// pages_check: opens a BUILT FrostChip.component (registered in this process only, ahead of the installed one) and checks the
// merge (2026-12-07): page 0 still plays exactly as the installed Frost Chip; every other page plays exactly as its own
// installed instrument on the same keys (control: that instrument against a second copy of itself); a saved song brings
// the page back; photographs the window. Nothing is played aloud.
//   clang++ -std=c++20 -O2 -arch arm64 -fobjc-arc -I../FrostSuite/third_party/AudioUnitSDK -I../FrostSuite/third_party \
//     tools/pages_check.mm -framework AudioToolbox -framework AppKit -framework CoreAudio -o build/pages_check
//   build/pages_check au/build/FrostChip.component [photo-folder]
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../../FrostSuite/kit/nest_au.hpp"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace frost::hostcheck;
static const double kRate = 48000;
static const UInt32 kBlock = 512;
static const AudioComponentDescription kChip = {'aumu', 'FrCh', 'FrML', 0, 0};
struct P { const char *name; OSType code; };
static const P kPages[] = {{"Frost Piano", 'FPno'}, {"LOOK AT ME", 'LkMe'}, {"Frost Trap", 'FrTr'}, {"Frost Strings", 'FStr'},
                           {"Frost Synth Bass", 'FSyB'}, {"Frost Funk Bass", 'FFnk'}, {"Frost Acoustic", 'FAco'},
                           {"Frost Acoustic Bass", 'FABs'}, {"Frost Water Harp", 'FWHp'}, {"Frost Sampler", 'FSmp'}};

// the same keys for every instrument: a phrase over 3 s, then 1 s of let-go; notes at block-crossing frames
struct Note { double t; UInt8 key, vel; double len; };
static const Note kPhrase[] = {{0.00, 48, 100, 0.40}, {0.25, 55, 90, 0.30}, {0.50, 60, 110, 0.80}, {0.90, 64, 80, 0.50},
                               {1.30, 67, 120, 0.25}, {1.60, 36, 127, 0.70}, {2.10, 72, 70, 0.60}, {2.40, 62, 100, 0.50}};
static void play(AudioUnit u, std::vector<float> &L, std::vector<float> &R, double secs = 4.0) {
    L.clear(); R.clear();
    renderClock() = 0;
    UInt32 total = (UInt32)(secs * kRate);
    for (UInt32 at = 0; at < total; at += kBlock) {
        for (const Note &n : kPhrase) {
            UInt32 on = (UInt32)(n.t * kRate), off = (UInt32)((n.t + n.len) * kRate);
            if (on >= at && on < at + kBlock) MusicDeviceMIDIEvent(u, 0x90, n.key, n.vel, on - at);
            if (off >= at && off < at + kBlock) MusicDeviceMIDIEvent(u, 0x80, n.key, 0, off - at);
        }
        if (render(u, kBlock, L, &R) != noErr) { L.clear(); return; }
    }
}
static double maxDiff(const std::vector<float> &a, const std::vector<float> &b) {
    size_t n = std::min(a.size(), b.size());
    if (!n) return INFINITY;
    double m = 0; for (size_t i = 0; i < n; i++) m = std::max(m, (double)std::fabs(a[i] - b[i]));
    return m;
}
static double peak(const std::vector<float> &a) { double m = 0; for (float x : a) m = std::max(m, (double)std::fabs(x)); return m; }
static void dispose(AudioUnit u) { if (u) { AudioUnitUninitialize(u); AudioComponentInstanceDispose(u); } }
static frost::nest::Host *hostOf(AudioUnit u) {
    frost::nest::Host *h = nullptr; UInt32 sz = sizeof h;
    AudioUnitGetProperty(u, frost::nest::kHostProperty, kAudioUnitScope_Global, 0, &h, &sz);
    return h;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 2) { fprintf(stderr, "usage: pages_check FrostChip.component [photo-folder]\n"); return 2; }
        [NSApplication sharedApplication];
        // the installed Frost Chip (the old build), found BEFORE the new one shadows it
        AudioComponentDescription d = kChip;
        AudioComponent installed = AudioComponentFindNext(nullptr, &d);
        AudioComponent chip = registerBundle(argv[1], CFSTR("ChipAUFactory"), kChip, CFSTR("Frost: Frost Chip (check)"));
        check(chip != nullptr && installed != nullptr && chip != installed, "the built Frost Chip registers beside the installed one");
        if (!chip) return 1;
        std::vector<float> L, R, L2, R2, L3, R3;

        // page 0 = the installed Frost Chip, key for key
        {
            AudioUnit a = openInstrument(chip, kRate, 2, kBlock), b = openInstrument(installed, kRate, 2, kBlock);
            check(a && hostOf(a), "the new Frost Chip opens and offers its pages");
            play(a, L, R); play(b, L2, R2);
            check(peak(L) > 1e-3 && std::max(maxDiff(L, L2), maxDiff(R, R2)) <= 1e-6, "page 0 = the installed Frost Chip (max difference; control: its peak)", std::max(maxDiff(L, L2), maxDiff(R, R2)), peak(L));
            dispose(a); dispose(b);
        }
        // each page = its own instrument, alone
        for (int i = 0; i < (int)std::size(kPages); i++) {
            AudioComponentDescription pd = {'aumu', kPages[i].code, 'FrML', 0, 0};
            AudioComponent c = AudioComponentFindNext(nullptr, &pd);
            if (!c) { check(false, (std::string(kPages[i].name) + " is installed").c_str()); continue; }
            AudioUnit a = openInstrument(chip, kRate, 2, kBlock);
            frost::nest::Host *h = hostOf(a);
            h->select(i + 1);
            pump(1.0);   // an instrument that loads its sounds on a worker (Frost Piano's recordings) has them
            AudioUnit own = openInstrument(c, kRate, 2, kBlock), own2 = openInstrument(c, kRate, 2, kBlock);
            pump(5.0);   // Frost Acoustic reads his recordings on a thread and is silent until it has them (slow on a loaded Mac)
            play(own, L, R); play(a, L2, R2); play(own2, L3, R3);
            double dv = std::max(maxDiff(L, L2), maxDiff(R, R2)), self = std::max(maxDiff(L, L3), maxDiff(R, R3));
            char what[200];
            snprintf(what, sizeof what, "page %d %s = %s alone, the same keys (max difference; control: alone vs a second copy) [peak %.3f]", i + 1, kPages[i].name, kPages[i].name, peak(L2));
            check(h->selected() == i + 1 && dv <= std::max(1e-6, 2 * self) && (peak(L2) > 1e-3 || peak(L) <= 1e-3), what, dv, self);
            pump(0.3);
            dispose(a); dispose(own); dispose(own2);
        }
        // a saved song brings the page back, and its sound
        {
            AudioUnit a = openInstrument(chip, kRate, 2, kBlock);
            hostOf(a)->select(6);   // Frost Funk Bass
            CFPropertyListRef st = nullptr; UInt32 ssz = sizeof st;
            AudioUnitGetProperty(a, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &ssz);
            AudioUnit b = openInstrument(chip, kRate, 2, kBlock);
            int before = hostOf(b)->selected();
            AudioUnitSetProperty(b, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st);
            check(hostOf(b)->selected() == 6, "a saved song comes back on its page (page after the load; before)", hostOf(b)->selected(), before);
            play(a, L, R); play(b, L2, R2);
            check(peak(L) > 1e-3 && std::max(maxDiff(L, L2), maxDiff(R, R2)) <= 1e-6, "and plays the same", std::max(maxDiff(L, L2), maxDiff(R, R2)));
            if (st) CFRelease(st);
            pump(0.3);
            dispose(b);
            if (argc > 2) {   // the window: Frost Chip's own page, then Frost Piano's, photographed
                NSString *dir = @(argv[2]);
                hostOf(a)->select(0);
                // the factory by its own class (in this test the installed Frost Chip is loaded too, under the same bundle id,
                // so the CocoaUI property's bundle may name the old one; in FL only one is loaded)
                Class fc = NSClassFromString(@"FrostChipNestFactory_1");
                NSView *w = fc ? [(id<AUCocoaUIBase>)[[fc alloc] init] uiViewForAudioUnit:a withSize:NSZeroSize] : nil;
                if (w) { NSWindow *win = [[NSWindow alloc] initWithContentRect:w.frame styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
                         win.releasedWhenClosed = NO; win.contentView = w; [win orderFront:nil]; static NSMutableArray *keep = [NSMutableArray array]; [keep addObject:win]; }
                check(w != nil, "the window opens");
                if (w) {
                    pump(2.0); shot(w, [dir stringByAppendingPathComponent:@"chip-window-chip.png"]);
                    CGFloat pw = (1200 - 205 - 8) / 6.0;
                    click(w, NSMakePoint(205 + 1 * pw + 40, 8 + 17));   // Frost Piano, row 0 second plate
                    pump(2.0); shot(w, [dir stringByAppendingPathComponent:@"chip-window-piano.png"]);
                    check(hostOf(a)->selected() == 1, "a click on Frost Piano's plate makes it the page that plays", hostOf(a)->selected());
                    click(w, NSMakePoint(205 + 1 * pw + 40, 8 + 34 + 8 + 17));   // Frost Acoustic, row 1 second plate
                    pump(3.0); shot(w, [dir stringByAppendingPathComponent:@"chip-window-acoustic.png"]);
                }
            }
            pump(0.3);
            dispose(a);
        }
        printf("\n%d ok, %d failed\n", oks(), fails());
        return fails() ? 1 : 0;
    }
}
