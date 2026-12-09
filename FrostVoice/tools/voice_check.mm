// voice_check: opens a BUILT FrostVoice.component the way a host does (registered in this process only) and checks that
// each block sounds exactly like its own installed plugin, that all-off leaves the voice untouched, that FL's knobs reach
// the blocks, that a saved song brings every block back, and photographs the window. Nothing is played aloud.
//   clang++ -std=c++20 -O2 -arch arm64 -fobjc-arc -I../FrostSuite/third_party/AudioUnitSDK tools/voice_check.mm \
//     -framework AudioToolbox -framework AppKit -framework CoreAudio -o build/voice_check
//   build/voice_check build/FrostVoice.component [in.wav] [photo-folder]
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../../FrostSuite/kit/wav.hpp"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace frost::hostcheck;
static const double kRate = 48000;
static const UInt32 kBlock = 512;
static const AudioComponentDescription kVoice = {'aufx', 'FVce', 'FrML', 0, 0};
struct B { const char *name; OSType code; };
static const B kBlocks[] = {{"Tune", 'FTne'}, {"Deep Voice", 'FDep'}, {"Frost EQ", 'FrEQ'}, {"Frost Compressor", 'FrCp'},
                            {"Frost Distortion", 'FDst'}, {"Frost Cab", 'FCab'}, {"Frost Room", 'FRom'}, {"Vocal Double", 'FVDb'},
                            {"Booth Chorus", 'FBCh'}, {"Booth Echo", 'FBEc'}, {"Booth Reverb", 'FBRv'}, {"Vocals", 'FVoc'}};
static const int kN = (int)std::size(kBlocks);
static AudioComponent gVoice;

// a whole input through a unit, block by block; out L/R
static bool run(AudioUnit u, Src &s, std::vector<float> &L, std::vector<float> &R) {
    s.pos = 0; L.clear(); R.clear();
    size_t len = s.x[0].size();
    while (s.pos < len) {
        if (render(u, kBlock, L, &R) != noErr) return false;
        s.pos += kBlock;
    }
    return true;
}
static double maxDiff(const std::vector<float> &a, const std::vector<float> &b) {
    size_t n = std::min(a.size(), b.size());
    if (!n) return INFINITY;
    double m = 0; for (size_t i = 0; i < n; i++) m = std::max(m, (double)std::fabs(a[i] - b[i]));
    return m;
}
static AudioUnit voice(Src &s) {
    AURenderCallbackStruct cb{feed, &s};
    return openEffect(gVoice, kRate, 2, cb, nullptr, kBlock);
}
static void setOn(AudioUnit u, int b, bool on) { AudioUnitSetParameter(u, (AudioUnitParameterID)b, kAudioUnitScope_Global, 0, on ? 1 : 0, 0); }
// a fresh Frost Voice with every lamp switched off (since 2026-12-08 it starts with Tune, Booth Echo and Booth Reverb on)
static AudioUnit voiceOff(Src &s) { AudioUnit u = voice(s); if (u) for (int b = 0; b < kN; b++) setOn(u, b, false); return u; }
static void dispose(AudioUnit u) { if (u) { AudioUnitUninitialize(u); AudioComponentInstanceDispose(u); } }

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 2) { fprintf(stderr, "usage: voice_check FrostVoice.component [in.wav] [photo-folder]\n"); return 2; }
        [NSApplication sharedApplication];
        gVoice = registerBundle(argv[1], CFSTR("FrostVoiceAUFactory"), kVoice, CFSTR("Frost: Frost Voice (check)"));
        check(gVoice != nullptr, "the built bundle registers in this process");
        if (!gVoice) return 1;

        Src s;
        std::vector<std::vector<float>> ch; double rate = 0;
        if (argc > 2 && frost::wav::readChannels(argv[2], ch, rate) && !ch.empty()) {
            size_t n = std::min<size_t>(ch[0].size(), (size_t)(6 * rate));
            s.x[0].assign(ch[0].begin(), ch[0].begin() + n);
            s.x[1].assign((ch.size() > 1 ? ch[1] : ch[0]).begin(), (ch.size() > 1 ? ch[1] : ch[0]).begin() + n);
            printf("input: %s, %.1f s\n", argv[2], n / (double)rate);
        } else {   // a sung-ish test: a gliding voiced tone with breaths of noise, 4 s
            unsigned seed = 7;
            for (int i = 0; i < (int)(4 * kRate); i++) {
                double t = i / kRate, f = 140 * std::pow(2.0, std::sin(t * 1.3) * 0.25), ph = 0;
                ph = 2 * M_PI * f * t;
                double v = 0; for (int h = 1; h < 12; h++) v += std::sin(h * ph) / h * std::exp(-h * 0.15);
                seed = seed * 1664525u + 1013904223u;
                double noise = ((seed >> 9) / 8388608.0 - 1) * 0.02;
                float x = (float)(0.25 * v * (0.6 + 0.4 * std::sin(t * 3.1)) + noise);
                s.x[0].push_back(x); s.x[1].push_back(x * 0.9f);
            }
            printf("input: test tone, 4.0 s\n");
        }

        std::vector<float> L, R, L2, R2;
        // 0. a fresh Frost Voice starts with Tune, Booth Echo and Booth Reverb on and nothing else
        {
            AudioUnit f = voice(s);
            std::string lit;
            for (int b = 0; b < kN; b++) { Float32 on = 0; if (f) AudioUnitGetParameter(f, (AudioUnitParameterID)b, kAudioUnitScope_Global, 0, &on); if (on > 0.5f) lit += std::string(lit.empty() ? "" : ", ") + kBlocks[b].name; }
            check(lit == "Tune, Booth Echo, Booth Reverb", ("a fresh Frost Voice's lamps: " + lit).c_str());
            run(f, s, L, R);
            check(maxDiff(L, s.x[0]) > 0.01, "a fresh Frost Voice changes the voice (max difference from the input)", maxDiff(L, s.x[0]));
            dispose(f);
        }
        // 1. all off: the voice untouched, bit for bit
        AudioUnit v = voiceOff(s);
        check(v != nullptr, "Frost Voice opens and initializes");
        if (!v) return 1;
        UInt32 sz = 0;
        AudioUnitGetPropertyInfo(v, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &sz, nullptr);
        printf("parameters offered to FL: %u\n", (unsigned)(sz / sizeof(AudioUnitParameterID)));
        run(v, s, L, R);
        check(maxDiff(L, s.x[0]) == 0 && maxDiff(R, s.x[1]) == 0, "every block off: output = input exactly", maxDiff(L, s.x[0]));
        dispose(v);

        // 2. each block alone = its own installed plugin, fresh instances, same input, same block size
        for (int b = 0; b < kN; b++) {
            AudioComponentDescription d = {'aufx', kBlocks[b].code, 'FrML', 0, 0};
            AudioComponent c = AudioComponentFindNext(nullptr, &d);
            if (!c) { check(false, (std::string(kBlocks[b].name) + " is installed").c_str()); continue; }
            AudioUnit own = openEffect(c, kRate, 2, {feed, &s}, nullptr, kBlock);
            AudioUnit vv = voiceOff(s);
            setOn(vv, b, true);
            bool ok1 = run(own, s, L, R), ok2 = run(vv, s, L2, R2);
            double dl = maxDiff(L, L2), dr = maxDiff(R, R2), ctl = maxDiff(L2, s.x[0]);
            char what[160];
            snprintf(what, sizeof what, "%s inside Frost Voice = %s alone (max difference, both sides; control: vs the dry input)", kBlocks[b].name, kBlocks[b].name);
            check(ok1 && ok2 && dl <= 1e-6 && dr <= 1e-6, what, std::max(dl, dr), ctl);
            // the same with every knob moved to 30% of its range: set on the plugin alone, and through Frost Voice's ids
            {
                AudioUnit own2 = openEffect(c, kRate, 2, {feed, &s}, nullptr, kBlock);
                AudioUnit v2 = voiceOff(s);
                setOn(v2, b, true);
                UInt32 psz = 0; AudioUnitGetPropertyInfo(own2, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &psz, nullptr);
                std::vector<AudioUnitParameterID> ids(psz / sizeof(AudioUnitParameterID));
                AudioUnitGetProperty(own2, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &psz);
                int moved = 0;
                for (AudioUnitParameterID id : ids) {
                    AudioUnitParameterInfo pi{}; UInt32 isz = sizeof pi;
                    if (AudioUnitGetProperty(own2, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &pi, &isz)) continue;
                    if ((pi.flags & kAudioUnitParameterFlag_HasCFNameString) && (pi.flags & kAudioUnitParameterFlag_CFNameRelease)) CFRelease(pi.cfNameString);
                    Float32 x = pi.minValue + 0.3f * (pi.maxValue - pi.minValue);
                    if (pi.unit == kAudioUnitParameterUnit_Indexed || pi.unit == kAudioUnitParameterUnit_Boolean) x = std::round(x);
                    AudioUnitSetParameter(own2, id, kAudioUnitScope_Global, 0, x, 0);
                    AudioUnitSetParameter(v2, 10000 * (b + 1) + id, kAudioUnitScope_Global, 0, x, 0);
                    moved++;
                }
                pump(2.0);   // a piece that builds its room off the audio thread once the knobs hold still (Booth Reverb) has built it
                AudioUnitReset(own2, kAudioUnitScope_Global, 0); AudioUnitReset(v2, kAudioUnitScope_Global, 0);
                // the control for a piece that is not repeatable on its own (Booth Reverb builds its room on a timer, so
                // under load the block that picks it up moves): a second copy alone, the same knobs, the same wait
                AudioUnit own3 = openEffect(c, kRate, 2, {feed, &s}, nullptr, kBlock);
                for (AudioUnitParameterID id : ids) { Float32 x = 0; AudioUnitGetParameter(own2, id, kAudioUnitScope_Global, 0, &x); AudioUnitSetParameter(own3, id, kAudioUnitScope_Global, 0, x, 0); }
                pump(2.0); AudioUnitReset(own3, kAudioUnitScope_Global, 0);
                std::vector<float> L3, R3;
                bool k1 = run(own2, s, L, R), k2 = run(v2, s, L2, R2), k3 = run(own3, s, L3, R3);
                double d2 = std::max(maxDiff(L, L2), maxDiff(R, R2)), self = std::max(maxDiff(L, L3), maxDiff(R, R3));
                snprintf(what, sizeof what, "%s, %d knobs moved to 30%%, set through Frost Voice = alone (control: the plugin alone vs a second copy of itself)", kBlocks[b].name, moved);
                check(k1 && k2 && k3 && d2 <= std::max(1e-6, 2 * self), what, d2, self);
                dispose(own3);
                pump(0.3);   // let queued main-thread work of the pieces run before they are freed (the installed Frost EQ crashes otherwise: fixed in source 2026-12-07, not reinstalled)
                dispose(own2); dispose(v2);
            }
            dispose(own); dispose(vv);
        }

        // 3. a chain: EQ then Cab inside Voice = EQ into Cab, both alone
        {
            AudioComponentDescription de = {'aufx', 'FrEQ', 'FrML', 0, 0}, dc = {'aufx', 'FCab', 'FrML', 0, 0};
            AudioUnit eq = openEffect(AudioComponentFindNext(nullptr, &de), kRate, 2, {feed, &s}, nullptr, kBlock);
            std::vector<float> eL, eR; run(eq, s, eL, eR);
            Src s2; s2.x[0] = eL; s2.x[1] = eR;
            AudioUnit cab = openEffect(AudioComponentFindNext(nullptr, &dc), kRate, 2, {feed, &s2}, nullptr, kBlock);
            run(cab, s2, L, R);
            AudioUnit vv = voiceOff(s); setOn(vv, 2, true); setOn(vv, 5, true);
            run(vv, s, L2, R2);
            check(std::max(maxDiff(L, L2), maxDiff(R, R2)) <= 1e-6, "Frost EQ then Frost Cab inside Voice = the two chained alone", std::max(maxDiff(L, L2), maxDiff(R, R2)));
            dispose(eq); dispose(cab); dispose(vv);
        }

        // 4. FL's knob for a block's own knob reaches the block; 5. a saved song brings every block back
        {
            AudioUnit vv = voice(s);
            const AudioUnitParameterID cabOutput = 10000 * 6 + 6;   // Frost Cab (block 5) knob 6 = its Output
            AudioUnitParameterInfo info{}; UInt32 isz = sizeof info;
            OSStatus e = AudioUnitGetProperty(vv, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, cabOutput, &info, &isz);
            char nm[128] = "";
            if (e == noErr && (info.flags & kAudioUnitParameterFlag_HasCFNameString)) CFStringGetCString(info.cfNameString, nm, sizeof nm, kCFStringEncodingUTF8);
            check(e == noErr && strcmp(nm, "Frost Cab: Output") == 0, (std::string("FL sees the Cab's Output knob by its own name: \"") + nm + "\"").c_str());
            {   // a block knob that shows its value as words: FL (and auval) asks Frost Voice, the block answers
                const AudioUnitParameterID revSize = 10000 * 11 + 0;   // Booth Reverb (block 10) knob 0
                Float32 val = 0; AudioUnitGetParameter(vv, revSize, kAudioUnitScope_Global, 0, &val);
                AudioUnitParameterStringFromValue q{revSize, &val, nullptr}; UInt32 qs = sizeof q;
                OSStatus qe = AudioUnitGetProperty(vv, kAudioUnitProperty_ParameterStringFromValue, kAudioUnitScope_Global, 0, &q, &qs);
                char w[64] = ""; if (qe == noErr && q.outString) { CFStringGetCString(q.outString, w, sizeof w, kCFStringEncodingUTF8); CFRelease(q.outString); }
                check(qe == noErr && w[0], (std::string("Booth Reverb's first knob reads as words through Frost Voice: \"") + w + "\"").c_str());
            }
            AudioUnitSetParameter(vv, cabOutput, kAudioUnitScope_Global, 0, -3.5f, 0);
            setOn(vv, 5, true); setOn(vv, 0, true);
            Float32 got = 0; AudioUnitGetParameter(vv, cabOutput, kAudioUnitScope_Global, 0, &got);
            check(got == -3.5f, "a knob set through Frost Voice reads back", got);
            CFPropertyListRef st = nullptr; UInt32 ssz = sizeof st;
            AudioUnitGetProperty(vv, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &ssz);
            AudioUnit w = voice(s);
            Float32 before = 0; AudioUnitGetParameter(w, cabOutput, kAudioUnitScope_Global, 0, &before);
            AudioUnitSetProperty(w, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st);
            Float32 after = 0, on5 = 0, on0 = 0, on2 = 1;
            AudioUnitGetParameter(w, cabOutput, kAudioUnitScope_Global, 0, &after);
            AudioUnitGetParameter(w, 5, kAudioUnitScope_Global, 0, &on5);
            AudioUnitGetParameter(w, 0, kAudioUnitScope_Global, 0, &on0);
            AudioUnitGetParameter(w, 2, kAudioUnitScope_Global, 0, &on2);
            check(after == -3.5f && on5 == 1 && on0 == 1 && on2 == 0, "a saved song restores the blocks' knobs and lamps (Cab Output, before the load:)", after, before);
            run(vv, s, L, R); run(w, s, L2, R2);
            check(std::max(maxDiff(L, L2), maxDiff(R, R2)) <= 1e-6, "the restored copy sounds the same as the one saved", std::max(maxDiff(L, L2), maxDiff(R, R2)));
            if (st) CFRelease(st);
            dispose(w);

            // 6. the window, photographed
            if (argc > 3) {
                NSString *dir = @(argv[3]);
                NSView *win = openWindow(vv);
                check(win != nil, "the window opens");
                if (win) {
                    pump(1.5);
                    shot(win, [dir stringByAppendingPathComponent:@"voice-window-tune.png"]);
                    // the Frost Cab plate (row 0, 6th of 6): click its name
                    NSView *inner = win;
                    CGFloat w6 = (1200 - 205 - 8) / 6.0;
                    click(inner, NSMakePoint(205 + 5 * w6 + w6 / 2 + 20, 8 + 17));
                    pump(1.5);
                    shot(win, [dir stringByAppendingPathComponent:@"voice-window-cab.png"]);
                    click(inner, NSMakePoint(205 + 5 * w6 + w6 / 2 + 20, 8 + 34 + 8 + 17));   // Vocals (row 1, 6th)
                    pump(2.5);
                    shot(win, [dir stringByAppendingPathComponent:@"voice-window-vocals.png"]);
                }
            }
            dispose(vv);
        }
        printf("\n%d ok, %d failed\n", oks(), fails());
        return fails() ? 1 : 0;
    }
}
