// booth_check: opens a BUILT FrostBooth.component the way a host does (registered in this process only) and checks that
// each block is its own installed plugin doing its own job inside Frost Booth: the sound passes through untouched, Voice
// Booth records a take that holds exactly what was played, Booth Sheet hears the plucks, Sampler Mic hears them only while
// its lamp is on (the control: lamp off, nothing heard), FL's knobs reach the blocks, a saved song brings them back, and
// the window shows each block's own window. Nothing is played aloud. Every file the blocks write goes to a scratch folder
// (TMPDIR, FROST_ACOUSTIC_SAMPLES, FROST_BOOTH_*), never his sample library or the booth's takes.
//   clang++ -std=c++17 -O2 -arch arm64 -fobjc-arc -I../FrostSuite/third_party/AudioUnitSDK -I../FrostSuite/third_party \
//     tools/booth_check.mm -framework AudioToolbox -framework AppKit -framework CoreAudio -framework QuartzCore -o build/booth_check
//   build/booth_check build/FrostBooth.component <scratch-folder> [photo-folder]
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../../FrostSuite/kit/wav.hpp"
#include "../../FrostSuite/kit/web_check.h"
#include "../../FrostSuite/kit/nest_au.hpp"       // frost::nest::Host: the block's own unit, as the window reaches it
#include "../../FrostVoiceBooth/au/vb_params.h"
#include "../../FrostBoothSheet/au/bs_params.h"
#include "../../FrostSampler/au/fs_params.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace frost::hostcheck;
static const double kRate = 48000;
static const UInt32 kBlock = 512;
static const AudioComponentDescription kBooth = {'aufx', 'FBth', 'FrML', 0, 0};
struct B { const char *name; OSType code; bool on; };
static const B kBlocks[] = {{"Voice Booth", 'FVBo', true}, {"Booth Sheet", 'FBSh', true}, {"Sampler Mic", 'FSmM', false}};
static const int kN = (int)std::size(kBlocks);
static AudioComponent gBooth;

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
static AudioUnit booth(Src &s) { return openEffect(gBooth, kRate, 2, {feed, &s}, nullptr, kBlock); }
static void setOn(AudioUnit u, int b, bool on) { AudioUnitSetParameter(u, (AudioUnitParameterID)b, kAudioUnitScope_Global, 0, on ? 1 : 0, 0); }
static void dispose(AudioUnit u) { if (u) { AudioUnitUninitialize(u); AudioComponentInstanceDispose(u); } }
static WKWebView *findWeb(NSView *v) {   // the booth page inside the window (WebKit draws out of process: photograph it itself)
    if ([v isKindOfClass:[WKWebView class]]) return (WKWebView *)v;
    for (NSView *c in v.subviews) if (WKWebView *w = findWeb(c)) return w;
    return nil;
}
static AudioUnit inner(AudioUnit outer, int b) {   // the block's own unit, as the window reaches it
    frost::nest::Host *h = nullptr; UInt32 sz = sizeof h;
    if (AudioUnitGetProperty(outer, frost::nest::kHostProperty, kAudioUnitScope_Global, 0, &h, &sz) != noErr || !h) return nullptr;
    return h->unitFor(b);
}
static uint32_t sheetHits(AudioUnit u) {
    BsReading r{}; UInt32 sz = sizeof r;
    return AudioUnitGetProperty(u, kBsReadingProperty, kAudioUnitScope_Global, 0, &r, &sz) == noErr ? r.hits : 0;
}
static uint32_t micHits(AudioUnit u) {
    frostsampler::Recorder *rec = nullptr; UInt32 sz = sizeof rec;
    if (AudioUnitGetProperty(u, frostsampler::kMicRecorderProperty, kAudioUnitScope_Global, 0, &rec, &sz) != noErr || !rec) return 0;
    pump(0.3);   // its worker takes the ring every 10 ms
    rec->settle();
    return rec->snapshot().hits;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 3) { fprintf(stderr, "usage: booth_check FrostBooth.component <scratch-folder> [photo-folder]\n"); return 2; }
        NSString *scratch = @(argv[2]);
        for (NSString *d in @[@"tmp", @"samples", @"sets", @"takes"])
            [[NSFileManager defaultManager] createDirectoryAtPath:[scratch stringByAppendingPathComponent:d] withIntermediateDirectories:YES attributes:nil error:nil];
        setenv("TMPDIR", [[scratch stringByAppendingPathComponent:@"tmp"] stringByAppendingString:@"/"].UTF8String, 1);
        setenv("FROST_ACOUSTIC_SAMPLES", [scratch stringByAppendingPathComponent:@"samples"].UTF8String, 1);
        setenv("FROST_BOOTH_PORT", "5297", 1);
        setenv("FROST_BOOTH_SETS", [scratch stringByAppendingPathComponent:@"sets"].UTF8String, 1);
        setenv("FROST_BOOTH_TAKES", [scratch stringByAppendingPathComponent:@"takes"].UTF8String, 1);
        setenv("FROST_BOOTH_HOME", scratch.UTF8String, 1);
        setenv("FROST_BOOTH_LOG", [scratch stringByAppendingPathComponent:@"booth.log"].UTF8String, 1);
        setenv("BOOTH_PROJECTOR", "off", 1);   // never his projector

        [NSApplication sharedApplication];
        gBooth = registerBundle(argv[1], CFSTR("FrostBoothAUFactory"), kBooth, CFSTR("Frost: Frost Booth (check)"));
        check(gBooth != nullptr, "the built bundle registers in this process");
        if (!gBooth) return 1;

        // plucks: an A2 string, struck every 0.6 s and dying away, 6 s; the right side a little quieter
        Src s;
        for (int i = 0; i < (int)(6 * kRate); i++) {
            double t = i / kRate, since = std::fmod(t, 0.6), ph = 2 * M_PI * 110 * t, v = 0;
            for (int h = 1; h < 10; h++) v += std::sin(h * ph) / h;
            float x = (float)(0.4 * v * std::exp(-since * 6));
            s.x[0].push_back(x); s.x[1].push_back(x * 0.9f);
        }
        std::vector<float> L, R, L2, R2;

        // 1. a fresh Frost Booth: Voice Booth and Booth Sheet listening, Sampler Mic waiting; the sound untouched
        AudioUnit v = booth(s);
        check(v != nullptr, "Frost Booth opens and initializes");
        if (!v) return 1;
        for (int b = 0; b < kN; b++) {
            Float32 lamp = -1; AudioUnitGetParameter(v, (AudioUnitParameterID)b, kAudioUnitScope_Global, 0, &lamp);
            check(lamp == (kBlocks[b].on ? 1 : 0), (std::string(kBlocks[b].name) + "'s lamp starts " + (kBlocks[b].on ? "ON" : "OFF")).c_str(), lamp);
            check(inner(v, b) != nullptr, (std::string(kBlocks[b].name) + " is installed and opens inside Frost Booth").c_str());
        }
        run(v, s, L, R);
        check(maxDiff(L, s.x[0]) == 0 && maxDiff(R, s.x[1]) == 0, "as it opens: output = input exactly", maxDiff(L, s.x[0]));
        check(sheetHits(inner(v, 1)) >= 8, "Booth Sheet inside Frost Booth hears the plucks (10 played)", sheetHits(inner(v, 1)));
        check(micHits(inner(v, 2)) == 0, "Sampler Mic, lamp off, hears nothing (the control for the next line)", micHits(inner(v, 2)));
        dispose(v);

        // 2. each block alone = its own plugin alone; with every lamp on = the input untouched
        for (int b = 0; b < kN; b++) {
            AudioComponentDescription d = {'aufx', kBlocks[b].code, 'FrML', 0, 0};
            AudioComponent c = AudioComponentFindNext(nullptr, &d);
            if (!c) { check(false, (std::string(kBlocks[b].name) + " is installed").c_str()); continue; }
            AudioUnit own = openEffect(c, kRate, 2, {feed, &s}, nullptr, kBlock);
            AudioUnit vv = booth(s);
            for (int k = 0; k < kN; k++) setOn(vv, k, k == b);
            bool ok1 = run(own, s, L, R), ok2 = run(vv, s, L2, R2);
            double dd = std::max(maxDiff(L, L2), maxDiff(R, R2));
            check(ok1 && ok2 && dd == 0, (std::string(kBlocks[b].name) + " alone inside Frost Booth = " + kBlocks[b].name + " alone, sample for sample").c_str(), dd);
            if (b == 1) check(sheetHits(inner(vv, 1)) == sheetHits(own) && sheetHits(own) >= 8,
                              "Booth Sheet counts the same hits inside Frost Booth as alone", sheetHits(inner(vv, 1)), sheetHits(own));
            if (b == 2) check(micHits(inner(vv, 2)) >= 8 && micHits(inner(vv, 2)) == micHits(own),
                              "Sampler Mic, lamp on, hears the plucks inside Frost Booth as it does alone", micHits(inner(vv, 2)), micHits(own));
            pump(0.3);
            dispose(own); dispose(vv);
        }
        {
            AudioUnit vv = booth(s);
            for (int k = 0; k < kN; k++) setOn(vv, k, true);
            run(vv, s, L, R);
            check(maxDiff(L, s.x[0]) == 0 && maxDiff(R, s.x[1]) == 0, "every lamp on: output = input exactly", maxDiff(L, s.x[0]));
            pump(0.3);
            dispose(vv);
        }

        // 3. Voice Booth records, through Frost Booth: RECORD, the song, STOP -> a WAV holding exactly what was played
        {
            AudioUnit vv = booth(s);
            AudioUnit vb = inner(vv, 0);
            uint32_t cmd = kVbStart;
            OSStatus e1 = AudioUnitSetProperty(vb, kVbCommandProperty, kAudioUnitScope_Global, 0, &cmd, sizeof cmd);
            run(vv, s, L, R);
            cmd = kVbStop;
            OSStatus e2 = AudioUnitSetProperty(vb, kVbCommandProperty, kAudioUnitScope_Global, 0, &cmd, sizeof cmd);
            VbStatus st{};
            for (int i = 0; i < 50; i++) {
                UInt32 sz = sizeof st;
                AudioUnitGetProperty(vb, kVbStatusProperty, kAudioUnitScope_Global, 0, &st, &sz);
                if (st.state >= 3) break;
                pump(0.1);
            }
            check(e1 == noErr && e2 == noErr && st.state == 3, (std::string("Voice Booth inside Frost Booth records a take: ") + st.path).c_str(), st.state);
            std::vector<std::vector<float>> ch; double rate = 0;
            bool read = st.state == 3 && frost::wav::readChannels(st.path, ch, rate) && ch.size() == 2;
            double dl = read ? maxDiff(ch[0], s.x[0]) : INFINITY, dr = read ? maxDiff(ch[1], s.x[1]) : INFINITY;
            // the take is every frame FL sent, whole blocks: the song, then the last block's padding of silence
            size_t want = L.size(), got = read ? ch[0].size() : 0;
            double tail = 0;
            if (read) for (size_t i = s.x[0].size(); i < got; i++) tail = std::max(tail, (double)std::fabs(ch[0][i]) + std::fabs(ch[1][i]));
            check(read && got == want && std::max(dl, dr) < 1.0 / (1 << 22) && tail == 0,
                  "the take holds exactly what was played, every frame FL sent (24-bit; frames short or over, then the largest difference)",
                  (double)got - (double)want, std::max(dl, dr));
            cmd = kVbClear; AudioUnitSetProperty(vb, kVbCommandProperty, kAudioUnitScope_Global, 0, &cmd, sizeof cmd);
            pump(0.3);
            dispose(vv);
        }

        // 4. FL's knobs reach the blocks; 5. a saved song brings the lamps and the knobs back
        {
            AudioUnit vv = booth(s);
            const AudioUnitParameterID sheetLine = 10000 * 2 + 0;   // Booth Sheet (block 1) knob 0 = its Line
            AudioUnitParameterInfo info{}; UInt32 isz = sizeof info;
            OSStatus e = AudioUnitGetProperty(vv, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, sheetLine, &info, &isz);
            char nm[128] = "";
            if (e == noErr && (info.flags & kAudioUnitParameterFlag_HasCFNameString)) CFStringGetCString(info.cfNameString, nm, sizeof nm, kCFStringEncodingUTF8);
            check(e == noErr && strcmp(nm, "Booth Sheet: Line") == 0, (std::string("FL sees the sheet's Line knob by its own name: \"") + nm + "\"").c_str());
            AudioUnitSetParameter(vv, sheetLine, kAudioUnitScope_Global, 0, 7, 0);
            Float32 own = -1; AudioUnitGetParameter(inner(vv, 1), 0, kAudioUnitScope_Global, 0, &own);
            check(own == 7, "the Line set through Frost Booth is the sheet's own Line", own);
            setOn(vv, 0, false); setOn(vv, 2, true);
            CFPropertyListRef st = nullptr; UInt32 ssz = sizeof st;
            AudioUnitGetProperty(vv, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &ssz);
            AudioUnit w = booth(s);
            Float32 before = 0; AudioUnitGetParameter(w, sheetLine, kAudioUnitScope_Global, 0, &before);
            AudioUnitSetProperty(w, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st);
            Float32 after = 0, on0 = 1, on1 = 0, on2 = 0;
            AudioUnitGetParameter(w, sheetLine, kAudioUnitScope_Global, 0, &after);
            AudioUnitGetParameter(w, 0, kAudioUnitScope_Global, 0, &on0);
            AudioUnitGetParameter(w, 1, kAudioUnitScope_Global, 0, &on1);
            AudioUnitGetParameter(w, 2, kAudioUnitScope_Global, 0, &on2);
            check(after == 7 && on0 == 0 && on1 == 1 && on2 == 1, "a saved song restores the sheet's Line and the three lamps (Line, before the load:)", after, before);
            if (st) CFRelease(st);
            pump(0.3);
            dispose(w);

            // 6. the window: each block's own window under the strip, photographed
            if (argc > 3) {
                NSString *dir = @(argv[3]);
                NSView *win = openWindow(vv);
                check(win != nil, "the window opens");
                if (win) {
                    const char *file[] = {"booth-window-voice-booth.png", "booth-window-booth-sheet.png", "booth-window-sampler-mic.png"};
                    CGFloat w2 = (1200 - 205 - 8) / 2.0;
                    for (int b = 0; b < kN; b++) {   // plates: two to a row
                        int r = b / 2, c = b % 2;
                        click(win, NSMakePoint(205 + c * w2 + w2 / 2 + 20, 8 + r * (36 + 8) + 17));
                        pump(b == 0 ? 6.0 : 2.0);   // the booth page starts its helper and loads
                        shot(win, [dir stringByAppendingPathComponent:@(file[b])]);
                        if (b == 0) {   // Voice Booth's window is the booth's web page, served by its helper
                            WKWebView *web = findWeb(win);
                            frost::webcheck::Wait wait = [](double t) { pump(t); };
                            bool loaded = web && frost::webcheck::until(web, @"document.body && document.body.innerText.length > 40", 15, wait);
                            check(loaded, "Voice Booth's own booth page loads inside Frost Booth (its helper answered)");
                            if (web) frost::webcheck::photo(web, [dir stringByAppendingPathComponent:@"booth-window-voice-booth-page.png"], wait);
                        }
                    }
                }
            }
            pump(0.5);
            dispose(vv);
        }
        printf("\n%d ok, %d failed\n", oks(), fails());
        return fails() ? 1 : 0;
    }
}
