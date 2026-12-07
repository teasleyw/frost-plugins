// Open the BUILT plugin the way a host does, without installing it or opening FL: register its Audio Unit in this
// process only, then (1) lifecycle: formats, initialize, state save/restore, factory sounds, re-initialize;
// (2) sound: keys sent as MIDI come out exactly as the offline engine makes them; (3) the window: photographs at 2x
// and real mouse events on its controls. Nothing is played aloud.   Usage: au_check <bundle> <out-prefix>
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#include "../../FrostSuite/kit/host_check.h"
#include "../src/lead.hpp"
#include "../../FrostSuite/kit/wav.hpp"
#include <unistd.h>
#include "../src/bitify.hpp"
#include <cmath>
#include <vector>

static int fails = 0;
@interface ChipFakeDrag : NSObject            // what a drag from Finder hands the window: only its pasteboard is read
@property (strong) NSPasteboard *draggingPasteboard;
@property NSPoint draggingLocation;            // in the window (the LEAD DESK reads which slot it is over)
@end
@implementation ChipFakeDrag
@end
// what tools/au_check.mm asks of the LEAD DESK (au/ChipDesk.mm) beyond its protocol
@interface NSView (FrostChipDeskPeek)
- (NSRect)hotRect:(NSString *)name; - (int)tab; - (int)browse; - (int)octave; - (int)historyCount; - (int)historyAt; - (BOOL)saveSoundNamed:(NSString *)n; - (void)inkReset;
- (CGFloat)worstFit; - (int)cutWords; - (NSString *)cutWord; - (int)overlaps; - (NSString *)overlapPair; - (void)setPlant:(int)k;
- (BOOL)auditionOn; - (void)setAuditionOn:(BOOL)on; - (int)presentPreset;      // the window's, for the desk
- (NSRect)rectFor:(NSString *)name;                    // the window's (au/ChipView.mm): where a named control is drawn now
- (void)startWords:(NSNumber *)what; - (NSArray *)stopWords;      // its record of the words it draws
@end
static void check(const char *what, bool ok, NSString *detail = @"") { printf("%-78s %s  %s\n", what, ok ? "ok  " : "FAIL", detail.UTF8String); fails += !ok; }

using frost::hostcheck::shot;   // the suite's one window photograph (FrostSuite/kit/host_check.h)

// open + render: the suite's host helpers (FrostSuite/kit/host_check.h), one sample clock for the whole tool
static AudioUnit open(AudioComponent c, double fs, int channels) { return frost::hostcheck::openInstrument(c, fs, channels); }
static bool render(AudioUnit u, UInt32 n, std::vector<float> &L, std::vector<float> *R = nullptr) { return frost::hostcheck::render(u, n, L, R) == noErr; }

int main(int argc, char **argv) {
    setenv("FROSTCHIP_CRAFT_SEED", "7", 1);                       // the desk's CRAFT makes the same sounds every run
    @autoreleasepool {
        if (argc < 3) { printf("usage: au_check <bundle> <out-prefix>\n"); return 2; }
        [NSApplication sharedApplication];
        AudioComponentDescription d{kAudioUnitType_MusicDevice, 'FrCh', 'FrML', 0, 0};
        AudioComponent c = frost::hostcheck::registerBundle(argv[1], CFSTR("ChipAUFactory"), d, CFSTR("Frost: Frost Chip (test)"));
        if (!c) { printf("cannot load bundle, or no ChipAUFactory\n"); return 1; }

        // ---------------- lifecycle
        bool life = true;
        for (double fs : {44100.0, 48000.0, 96000.0}) for (int ch : {1, 2}) {
            AudioUnit u = open(c, fs, ch); if (!u) { life = false; printf("open failed at %g/%d\n", fs, ch); continue; }
            std::vector<float> L, R;
            MusicDeviceMIDIEvent(u, 0x90, 60, 100, 0); MusicDeviceMIDIEvent(u, 0x90, 67, 100, 100);
            for (int k = 0; k < 40; k++) {
                UInt32 n = 64 + (k * 37) % 960; if (!render(u, n, L, ch == 2 ? &R : nullptr)) life = false;
                if (k % 7 == 3) AudioUnitSetParameter(u, kcWave, kAudioUnitScope_Global, 0, (float)(k % 4), 0);
                if (k % 5 == 2) { AUPreset pr{(SInt32)(k % kNumChipPresets), nullptr}; if (AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr)) life = false; }
                if (k % 11 == 5) AudioUnitReset(u, kAudioUnitScope_Global, 0);
                if (k % 6 == 1) MusicDeviceMIDIEvent(u, k % 12 < 6 ? 0x90 : 0x80, 48 + k, 90, k);
            }
            for (float v : L) if (!std::isfinite(v)) life = false;
            if (ch == 2) for (size_t i = 0; i < L.size(); i++) if (L[i] != R[i]) { life = false; break; }
            CFPropertyListRef st = nullptr; UInt32 sz = sizeof st;
            if (AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz)) life = false;
            else { if (AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st)) life = false; CFRelease(st); }
            if (AudioUnitUninitialize(u) || AudioUnitInitialize(u)) life = false;       // FL re-initializes on a rate change
            AudioComponentInstanceDispose(u);                                             // dispose without uninitializing (allowed)
        }
        check("lifecycle: 3 rates x mono/stereo, keys, sounds, reset, state, re-initialize", life);

        // ---------------- the factory sounds and the saved state
        AudioUnit u = open(c, 48000, 1);
        CFArrayRef list = nullptr; UInt32 sz = sizeof list;
        OSStatus r = AudioUnitGetProperty(u, kAudioUnitProperty_FactoryPresets, kAudioUnitScope_Global, 0, &list, &sz);
        check("the host is offered every factory sound", r == noErr && list && CFArrayGetCount(list) == kNumChipPresets, [NSString stringWithFormat:@"%ld of %d", list ? (long)CFArrayGetCount(list) : 0, kNumChipPresets]);
        auto P = [&](int id) { AudioUnitParameterValue x; AudioUnitGetParameter(u, id, kAudioUnitScope_Global, 0, &x); return x; };
        auto S = [&](int id, float x) { AudioUnitSetParameter(u, id, kAudioUnitScope_Global, 0, x, 0); };
        int coin = -1; for (int i = 0; i < kNumChipPresets; i++) if (!strcmp(kChipPresets[i].name, "COIN")) coin = i;
        AUPreset pr{coin, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
        float want[kcNumParams]; chipPresetValues(coin, want); bool same = true; for (int i = 0; i < kcNumParams; i++) same &= P(i) == want[i];
        check("choosing COIN sets every control to COIN's values", same);
        S(kcSweep, 33); CFPropertyListRef st = nullptr; sz = sizeof st; AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &sz);
        S(kcSweep, -7); S(kcArp, 3);
        AudioUnitSetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st); CFRelease(st);
        check("a saved project gets its own settings back (sweep 33, arp TWO UP)", P(kcSweep) == 33 && P(kcArp) == 7, [NSString stringWithFormat:@"sweep %g arp %g", P(kcSweep), P(kcArp)]);

        // ---------------- sound: the plugin's output is the offline engine's, sample for sample
        auto viaAU = [&](int preset, bool breakIt) {
            AUPreset q{preset, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, sizeof q);
            if (breakIt) S(kcDuty, P(kcDuty) == 0 ? 1 : 0), S(kcDecay, P(kcDecay) * 0.8f);
            // a FROST LEAD sound's one-shots load and its reverb room is built on helper threads: wait for both, as a song would
            for (int s = 0; s < 2; s++) { const int ch = (int)std::lround(P(kcSmpA + s)); for (int k = 0; k < 150; k++) { ChipSlotInfo si{}; UInt32 z = sizeof si;
                AudioUnitGetProperty(u, kChipProperty_SlotInfo, kAudioUnitScope_Global, s, &si, &z); if (si.choice == ch && (ch == kChipSlotEmpty || si.frames > 0)) break; usleep(10000); } }
            if (P(kcFxReverb) >= 0.5f) { std::vector<float> junk; for (int k = 0; k < 300; k++) { render(u, 208, junk); ChipLeadInfo r{}; UInt32 z = sizeof r; AudioUnitGetProperty(u, kChipProperty_Lead, kAudioUnitScope_Global, 0, &r, &z); if (r.roomReady) break; usleep(5000); } }
            AudioUnitReset(u, kAudioUnitScope_Global, 0);
            const ChipPreset &ps = kChipPresets[preset]; std::vector<float> L; int hold = ps.holdMs * 48, total = hold + 48000, done = 0; bool off = false;
            MusicDeviceMIDIEvent(u, 0x90, ps.note, 110, 0);
            while (done < total) {                       // FL's 208-sample buffers; the key comes up at its exact sample
                UInt32 n = std::min(208, total - done);
                if (!off && hold < done + (int)n) { MusicDeviceMIDIEvent(u, 0x80, ps.note, 0, hold - done); off = true; }
                render(u, n, L); done += n;
            }
            return L;
        };
        // the offline reference: the chip engine through the LEAD engine (src/lead.hpp; at its rest it passes the chip through
        // untouched), with any one-shot a sound's slots name read from the bundle's own files
        static chip::Clip shotClips[kNumOneShots]; static bool shotRead[kNumOneShots] = {};
        auto shotClip = [&](int i) -> const chip::Clip * { if (i < 0 || i >= (int)kNumOneShots) return nullptr;
            if (!shotRead[i]) { shotRead[i] = true; chip::Clip &c = shotClips[i]; double rate = 0; frost::wav::readMono(std::string(argv[1]) + "/Contents/Resources/oneshots/" + kChipOneShots[i].file, c.x, rate);
                c.rate = rate; c.root = kChipOneShots[i].root; float pk = 0; for (float v : c.x) pk = std::max(pk, std::fabs(v)); c.peak = std::max(1e-4f, pk); }
            return shotClips[i].x.empty() ? nullptr : &shotClips[i]; };
        auto offline = [&](int preset) {
            chip::Engine e; e.prepare(48000); chipPresetValues(preset, e.p.v); e.clear(); chip::Lead l(e); l.prepare(48000); l.clear();
            for (int s = 0; s < 2; s++) l.setClip(s, shotClip((int)std::lround(e.p.v[kcSmpA + s]) - kChipSlotFirstShot));
            if (e.p.v[kcFxReverb] >= 0.5f) l.buildRooms(48000);
            const ChipPreset &ps = kChipPresets[preset]; std::vector<float> x; const int hold = ps.holdMs * 48, total = hold + 48000; float bl[208], br[208];
            for (int i = 0; i < total;) { int m = std::min(208, total - i); for (int k = 0; k < m; k++) { if (i + k == 0) l.keyOn(ps.note, 110); if (i + k == hold) l.keyOff(ps.note); double a, b; l.sample(a, b); bl[k] = (float)a; br[k] = (float)b; }
                l.post(bl, br, m); for (int k = 0; k < m; k++) x.push_back((float)(0.5 * ((double)bl[k] + br[k]))); i += m; }   // the plugin gives both ears mixed
            return x;
        };
        auto diff = [](const std::vector<float> &a, const std::vector<float> &b) { double m = 0; for (size_t i = 0; i < std::min(a.size(), b.size()); i++) m = std::max(m, (double)std::fabs(a[i] - b[i])); return a.size() == b.size() ? m : 9.0; };
        double worst = 0; int heard = 0, worstAt = -1;
        for (int i = getenv("AUC_LEADONLY") ? kNumChipPresets : 0; i < kNumChipPresets; i++) { auto a = viaAU(i, false); double d = diff(a, offline(i)); if (d > worst) { worst = d; worstAt = i; } if (d >= 1e-6) fprintf(stderr, "  differs: %s by %g\n", kChipPresets[i].name, d); float pk = 0; for (float v : a) pk = std::max(pk, std::fabs(v)); heard += pk > 0.03f; }
        check("every factory sound through the plugin = the offline engine (within a millionth)", worst < 1e-6, [NSString stringWithFormat:@"largest difference %g (%s)", worst, worstAt >= 0 ? kChipPresets[worstAt].name : "-"]);
        check("and every one of them makes sound through the plugin", heard == kNumChipPresets, [NSString stringWithFormat:@"%d of %d", heard, kNumChipPresets]);
        check("control: with two controls moved the plugin's output is NOT the offline one", diff(viaAU(coin, true), offline(coin)) > 0.01);

        // ---------------- LEAD: chord lock, waterfall, the sampler with a factory one-shot from the BUNDLE, and the FX
        // rack, through the plugin = the offline LEAD engine (src/lead.hpp) fed the same one-shot file
        {
            auto waitSlots = [&](unsigned a0, unsigned b0) { for (int k = 0; k < 100; k++) { ChipSlotInfo ia{}, ib{}; UInt32 z = sizeof ia; ia.version = 0;
                    AudioUnitGetProperty(u, kChipProperty_SlotInfo, kAudioUnitScope_Global, 0, &ia, &z); z = sizeof ib; AudioUnitGetProperty(u, kChipProperty_SlotInfo, kAudioUnitScope_Global, 1, &ib, &z);
                    if (ia.version > a0 && ib.version > b0) { usleep(150000); return true; } usleep(20000); } return false; };
            auto slotV = [&](int s) { ChipSlotInfo i{}; UInt32 z = sizeof i; AudioUnitGetProperty(u, kChipProperty_SlotInfo, kAudioUnitScope_Global, s, &i, &z); return i; };
            int hero = chipPresetNamed("SQUARE LEAD");
            auto setLead = [&](float *v) {      // the same LEAD patch on a value array (offline) and on the plugin
                v[kcChord] = 1; v[kcChordType] = 4; v[kcFall] = 1; v[kcFallRate] = 3; v[kcFallRing] = 4; v[kcSmpA] = kChipSlotFirstShot + 0;  // SALOON PIANO
                v[kcBlend] = 60; v[kcSmpDecay] = 900; v[kcFxDelay] = 1; v[kcFxReverb] = 1; v[kcFxChorus] = 1; v[kcFilter] = 1; v[kcFilterCut] = 5000; v[kcTape] = 20; 
                if (const char *pp = getenv("AUC_PARTS")) { int m = atoi(pp); if (!(m & 1)) v[kcChord] = 0; if (!(m & 2)) v[kcFall] = 0; if (!(m & 4)) v[kcBlend] = 0; if (!(m & 8)) v[kcFxDelay] = 0; if (!(m & 16)) v[kcFxReverb] = 0; if (!(m & 32)) v[kcFxChorus] = 0; if (!(m & 64)) v[kcFilter] = 0; if (!(m & 128)) v[kcTape] = 0; } };
            AUPreset q{hero, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, sizeof q);
            const unsigned a0 = slotV(0).version, b0 = slotV(1).version;
            float pv[kcNumParams]; for (int i = 0; i < kcNumParams; i++) pv[i] = P(i); setLead(pv); for (int i = 0; i < kcNumParams; i++) if (pv[i] != P(i)) S(i, pv[i]);
            S(kcSmpB, kChipSlotFirstShot + 1);  // B: SALOON HIGH, so B's info moves too
            const bool loaded = waitSlots(a0, b0);
            ChipSlotInfo ia = slotV(0);
            check("LEAD: slot A picks SALOON PIANO and the plugin loads it from its own bundle", loaded && ia.frames > 1000 && !strcmp(ia.name, "SALOON PIANO") && ia.root == 60,
                  [NSString stringWithFormat:@"%u frames, %.2f s, root %d, %s", ia.frames, ia.seconds, ia.root, ia.name]);
            float wmax = 0; for (int k = 0; k < kChipSlotCols; k++) wmax = std::max(wmax, ia.wave[k]);
            check("and the window is sent its wave picture (400 columns, peak 1)", std::fabs(wmax - 1) < 0.01, [NSString stringWithFormat:@"peak %g", wmax]);
            S(kcSmpB, 0);
            for (int k = 0; k < 20; k++) { usleep(20000); }
            { std::vector<float> junk; double t0 = CFAbsoluteTimeGetCurrent(); bool ready = P(kcFxReverb) < 0.5f; for (int k = 0; k < 200 && !ready; k++) { render(u, 208, junk); ChipLeadInfo r{}; UInt32 z = sizeof r; AudioUnitGetProperty(u, kChipProperty_Lead, kAudioUnitScope_Global, 0, &r, &z); ready = r.roomReady; if (!ready) usleep(10000); }
              check("REVERB on: its room is ready within 2 s (built off the audio thread)", ready, [NSString stringWithFormat:@"%.0f ms", 1000 * (CFAbsoluteTimeGetCurrent() - t0)]); }
            AudioUnitReset(u, kAudioUnitScope_Global, 0);
            std::vector<float> got; int total = 48000 * 2, hold = 48000, done = 0; bool off = false; ChipLeadInfo li{}; int litMid = 0;
            MusicDeviceMIDIEvent(u, 0x90, 60, 110, 0);
            while (done < total) { UInt32 n = std::min(208, total - done); if (!off && hold < done + (int)n) { MusicDeviceMIDIEvent(u, 0x80, 60, 0, hold - done); off = true; }
                render(u, n, got); done += n; if (done > 24000 && !litMid) { UInt32 z = sizeof li; AudioUnitGetProperty(u, kChipProperty_Lead, kAudioUnitScope_Global, 0, &li, &z); for (int k = 0; k < 128; k++) litMid += li.lit[k]; } }
            // offline: the same values, the same one-shot file read from the same bundle
            chip::Engine e; e.prepare(48000); for (int i = 0; i < kcNumParams; i++) e.p.v[i] = P(i); e.clear(); chip::Lead l(e); l.prepare(48000); l.clear();
            chip::Clip pc; double rate = 0; frost::wav::readMono(std::string(argv[1]) + "/Contents/Resources/oneshots/" + kChipOneShots[0].file, pc.x, rate); pc.rate = rate; pc.root = kChipOneShots[0].root;
            float pk = 0; for (float v : pc.x) pk = std::max(pk, std::fabs(v)); pc.peak = std::max(1e-4f, pk); l.setClip(0, &pc); l.buildRooms(48000);
            std::vector<float> want; float bl[208], br[208];
            for (int i = 0; i < total;) { int m = std::min(208, total - i); for (int k = 0; k < m; k++) { if (i + k == 0) l.keyOn(60, 110); if (i + k == hold) l.keyOff(60); double a, b; l.sample(a, b); bl[k] = (float)a; br[k] = (float)b; }
                l.post(bl, br, m); for (int k = 0; k < m; k++) want.push_back((float)(0.5 * ((double)bl[k] + br[k]))); i += m; }
            if (getenv("AUC_DUMP")) { FILE *f = fopen("lead-got.f32", "wb"); fwrite(got.data(), 4, got.size(), f); fclose(f); f = fopen("lead-want.f32", "wb"); fwrite(want.data(), 4, want.size(), f); fclose(f); }
            double dmax = diff(got, want), gpk = 0, tail = 0; for (float v : got) gpk = std::max(gpk, (double)std::fabs(v)); for (int i = 72000; i < 96000; i++) tail = std::max(tail, (double)std::fabs(got[i]));
            check("LEAD through the plugin = the offline LEAD engine (chord, waterfall, piano slot, delay, reverb, chorus, filter, tape)", dmax < 1e-5 && gpk > 0.05,
                  [NSString stringWithFormat:@"largest difference %g, peak %.3f", dmax, gpk]);
            check("and the reverb and delay still ring half a second after the key comes up", tail > 1e-3, [NSString stringWithFormat:@"%.4f", tail]);
            check("the window is told which keys sound (the chord's notes, not just the one held)", litMid >= 3, [NSString stringWithFormat:@"%d lit", litMid]);
            // control: the same compare against an offline engine WITHOUT the piano slot fails
            { chip::Engine e2; e2.prepare(48000); for (int i = 0; i < kcNumParams; i++) e2.p.v[i] = P(i); e2.p.v[kcSmpA] = 0; e2.clear(); chip::Lead m2(e2); m2.prepare(48000); m2.clear(); m2.buildRooms(48000); std::vector<float> w2;
              for (int i = 0; i < total;) { int m = std::min(208, total - i); for (int k = 0; k < m; k++) { if (i + k == 0) m2.keyOn(60, 110); if (i + k == hold) m2.keyOff(60); double a, b; m2.sample(a, b); bl[k] = (float)a; br[k] = (float)b; }
                  m2.post(bl, br, m); for (int k = 0; k < m; k++) w2.push_back((float)(0.5 * ((double)bl[k] + br[k]))); i += m; }
              check("control: the offline engine without the piano is NOT what the plugin played", diff(got, w2) > 0.01, [NSString stringWithFormat:@"largest difference %g", diff(got, w2)]); }
            if (getenv("AUC_LEADONLY")) return fails ? 1 : 0;          // a quick run of the LEAD compare alone (bisecting it)
            // LOCK FX: picking another sound keeps the rack
            float want0Wave; { float cv[kcNumParams]; chipPresetValues(coin, cv); want0Wave = cv[kcWave]; }
            S(kcFxLock, 1); AUPreset q2{coin, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q2, sizeof q2);
            check("LOCK FX on: picking COIN keeps DELAY, REVERB and CHORUS on (and takes COIN's wave)", P(kcFxDelay) == 1 && P(kcFxReverb) == 1 && P(kcFxChorus) == 1 && P(kcWave) == want0Wave);
            S(kcFxLock, 0); AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q2, sizeof q2);
            check("control: LOCK FX off, COIN brings its own rack (all off)", P(kcFxDelay) == 0 && P(kcFxReverb) == 0 && P(kcFxChorus) == 0);
            // YOUR FILE: a sound dropped on slot B is pitched where it was found, kept in the saved project, and restored
            const double RR = 44100; std::vector<float> sine((size_t)RR); for (size_t i = 0; i < sine.size(); i++) sine[i] = (float)(0.6 * std::sin(2 * M_PI * 220 * i / RR) * std::exp(-2.0 * i / RR));
            std::vector<char> msg(sizeof(ChipSlotFileHead) + sine.size() * 4); ChipSlotFileHead h{}; h.slot = 1; h.frames = (unsigned)sine.size(); h.rate = (float)RR; strcpy(h.name, "my-a3.wav");
            memcpy(msg.data(), &h, sizeof h); memcpy(msg.data() + sizeof h, sine.data(), sine.size() * 4);
            const unsigned bv = slotV(1).version;
            AudioUnitSetProperty(u, kChipProperty_SlotFile, kAudioUnitScope_Global, 0, msg.data(), (UInt32)msg.size());
            waitSlots(0, bv); ChipSlotInfo ib = slotV(1);
            check("drop a 220 Hz sound on slot B: slot B is YOUR FILE, found at A3 (57), named", P(kcSmpB) == kChipSlotFile && ib.root == 57 && !strcmp(ib.name, "my-a3.wav"),
                  [NSString stringWithFormat:@"choice %g, root %d, %s", P(kcSmpB), ib.root, ib.name]);
            CFPropertyListRef st2 = nullptr; UInt32 z2 = sizeof st2; AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st2, &z2);
            AudioUnit v2 = open(c, 48000, 1); AudioUnitSetProperty(v2, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st2, sizeof st2); CFRelease(st2);
            ChipSlotInfo rb{}; for (int k = 0; k < 100 && !rb.frames; k++) { usleep(20000); UInt32 z = sizeof rb; AudioUnitGetProperty(v2, kChipProperty_SlotInfo, kAudioUnitScope_Global, 1, &rb, &z); }
            check("a saved project brings YOUR FILE back in a new copy of the plugin (16-bit, same length, same note)", rb.frames == sine.size() && rb.root == 57 && !strcmp(rb.name, "my-a3.wav"),
                  [NSString stringWithFormat:@"%u frames, root %d", rb.frames, rb.root]);
            AudioUnit v3 = open(c, 48000, 1); ChipSlotInfo nb{}; usleep(200000); UInt32 z3 = sizeof nb; AudioUnitGetProperty(v3, kChipProperty_SlotInfo, kAudioUnitScope_Global, 1, &nb, &z3);
            check("control: a new copy that loads nothing has no file on slot B", nb.frames == 0);
            AudioComponentInstanceDispose(v2); AudioComponentInstanceDispose(v3);
            AUPreset q3{hero, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q3, sizeof q3); S(kcSmpA, 0); S(kcSmpB, 0);
        }

        // ---------------- DRUM OUTS: 13 outputs (MAIN, then KICK..CRASH); a snare lands on SNARE's output and nowhere else,
        // whichever output the host pulls first
        {
            AudioUnit k = nullptr; AudioComponentInstanceNew(c, &k);
            UInt32 nOut = 0, szc = sizeof nOut; AudioUnitGetProperty(k, kAudioUnitProperty_ElementCount, kAudioUnitScope_Output, 0, &nOut, &szc);
            auto nameOf = [&](UInt32 el) { CFStringRef s = nullptr; UInt32 z = sizeof s; if (AudioUnitGetProperty(k, kAudioUnitProperty_ElementName, kAudioUnitScope_Output, el, &s, &z) || !s) return std::string("?");
                char b2[64]; CFStringGetCString(s, b2, sizeof b2, kCFStringEncodingUTF8); CFRelease(s); return std::string(b2); };
            std::string names; for (UInt32 o = 0; o < nOut; o++) names += nameOf(o) + (o + 1 < nOut ? " " : "");
            check("13 outputs, named MAIN then each drum (KICK..CRASH)", nOut == 13 && nameOf(0) == "MAIN" && nameOf(1) == "KICK" && nameOf(3) == "SNARE" && nameOf(12) == "CRASH", [NSString stringWithUTF8String:names.c_str()]);
            AudioStreamBasicDescription f{48000, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 2, 32, 0};
            for (UInt32 o = 0; o < nOut; o++) AudioUnitSetProperty(k, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, o, &f, sizeof f);
            UInt32 mf = 1024; AudioUnitSetProperty(k, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mf, sizeof mf);
            check("and it opens with all 13 in stereo", AudioUnitInitialize(k) == noErr);
            int kitP = -1; for (int i = 0; i < kNumChipPresets; i++) if (!strcmp(kChipPresets[i].name, "DRUM KIT")) kitP = i;
            double kt = 0;
            auto hit = [&](bool outs, std::vector<std::vector<float>> &bus) {      // a snare (D), pulled SNARE first, then MAIN, then the rest
                AUPreset q{kitP, nullptr}; AudioUnitSetProperty(k, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, sizeof q);
                AudioUnitSetParameter(k, kcKitOuts, kAudioUnitScope_Global, 0, outs ? 1 : 0, 0); AudioUnitReset(k, kAudioUnitScope_Global, 0);
                bus.assign(13, {}); MusicDeviceMIDIEvent(k, 0x90, 50, 110, 0);
                static std::vector<float> a(1024), b(1024);
                for (int blk = 0; blk < 120; blk++) {
                    if (blk == 10) MusicDeviceMIDIEvent(k, 0x80, 50, 0, 0);
                    AudioTimeStamp ts{}; ts.mSampleTime = kt; ts.mFlags = kAudioTimeStampSampleTimeValid; kt += 208;
                    const UInt32 order[13] = {3, 0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12};
                    for (UInt32 o : order) {
                        struct { AudioBufferList l; AudioBuffer b2; } bl; bl.l.mNumberBuffers = 2; bl.l.mBuffers[0] = {1, 208 * 4, a.data()}; bl.b2 = {1, 208 * 4, b.data()};
                        AudioUnitRenderActionFlags fl = 0; if (AudioUnitRender(k, &fl, &ts, o, 208, &bl.l)) { bus.clear(); return; }
                        bus[o].insert(bus[o].end(), a.begin(), a.begin() + 208);
                    }
                }
            };
            auto peak = [](const std::vector<float> &x) { float m = 0; for (float v : x) m = std::max(m, std::fabs(v)); return m; };
            std::vector<std::vector<float>> on, off; hit(true, on); hit(false, off);
            float others = 0; if (on.size() == 13) for (int o = 0; o < 13; o++) if (o != 3) others = std::max(others, peak(on[o]));
            bool okOn = on.size() == 13 && peak(on[3]) > 0.05f && others == 0;
            check("DRUM OUTS on: the snare comes out of SNARE (pulled first) and nothing else, MAIN silent", okOn, okOn ? [NSString stringWithFormat:@"SNARE peak %.3f, the rest %g", peak(on[3]), others] : @"render failed");
            chip::Engine e; e.prepare(48000); chipPresetValues(kitP, e.p.v); e.p.v[kcKitOuts] = 1; e.clear(); std::vector<float> want; e.noteOn(50, 110);
            for (int i = 0; i < 120 * 208; i++) { if (i == 10 * 208) e.noteOff(50); e.process(); want.push_back(e.kitOut[2]); }
            check("and SNARE's output is the offline engine's snare, sample for sample", okOn && diff(on[3], want) < 1e-6, [NSString stringWithFormat:@"largest difference %g", okOn ? diff(on[3], want) : 9.0]);
            float offOthers = 0; if (off.size() == 13) for (int o = 1; o < 13; o++) offOthers = std::max(offOthers, peak(off[o]));
            check("control: DRUM OUTS off, the snare is on MAIN and the drum outputs are silent", off.size() == 13 && peak(off[0]) > 0.05f && offOthers == 0, [NSString stringWithFormat:@"MAIN peak %.3f", off.size() == 13 ? peak(off[0]) : 0.f]);
            AudioUnitUninitialize(k); AudioComponentInstanceDispose(k);
        }

        // ---------------- the window
        NSView *v = frost::hostcheck::openWindow(u);   // the suite's one way of opening a plugin's window (kit/host_check.h)
        if (!v) return 1;
        NSWindow *win = v.window;
        NSString *pre = @(argv[2]);
        auto ev = [&](NSEventType t, CGFloat x, CGFloat y, NSInteger clicks) { return frost::hostcheck::mouseEvent(v, t, NSMakePoint(x, y), clicks); };
        auto click = [&](CGFloat x, CGFloat y, int n) { frost::hostcheck::click(v, NSMakePoint(x, y), 0, n); };
        // every press on the window finds its target by NAME in the window's own layout (rectFor:, au/ChipView.mm), so a
        // control that moves takes its test with it. A name the screen does not have now is said, and the press lands nowhere.
#define NM(...) [NSString stringWithFormat:__VA_ARGS__]
        auto spot = [&](NSString *name) { NSRect r = [v rectFor:name]; if (NSIsEmptyRect(r)) printf("  (no control named %s on the window now)\n", name.UTF8String); return r; };
        auto at = [&](NSString *name) { NSRect r = spot(name); return NSMakePoint(NSMidX(r), NSMidY(r)); };
        auto hit = [&](NSString *name, int n = 1) { NSRect r = spot(name); if (!NSIsEmptyRect(r)) click(NSMidX(r), NSMidY(r), n); };
        auto along = [&](NSString *name, double f, int n = 1) { NSRect r = spot(name); if (!NSIsEmptyRect(r)) click(r.origin.x + r.size.width * f, NSMidY(r), n); };
        // the window's words, weighed: the screen drawn once with its record open (startWords:), then every word checked --
        // 13 pt or more, inside the window, inside its room (the button or field it belongs to), not across the pillar
        // between the two panels, not on another word (a word's own drop shadow, the same words within 4 px, may sit under it)
        struct Sweep { int words = 0, bad = 0, small = 0, outside = 0, pillar = 0, cut = 0, over = 0; CGFloat smallest = 1e9; std::string first; };
        auto sweepWords = [&](int what, const std::string &name, bool pillarRule) {
            Sweep s; [v startWords:@(what)]; frost::hostcheck::cachedSnapshot(v); NSArray *ws = [v stopWords]; s.words = (int)ws.count;
            const NSRect window = v.bounds;
            for (NSUInteger a = 0; a < ws.count; a++) {
                NSRect b = [ws[a][@"box"] rectValue], room = [ws[a][@"room"] rectValue]; CGFloat sz = [ws[a][@"size"] doubleValue]; s.smallest = std::min(s.smallest, sz);
                NSString *why = nil;
                if (sz < 13 - 1e-3) { why = NM(@"%.1f pt", sz); s.small++; }
                else if (!NSContainsRect(window, b)) { why = @"outside the window"; s.outside++; }
                else if (pillarRule && NSMinY(b) > 206 && NSMaxX(b) > 476 && NSMinX(b) < 494) { why = @"across the pillar between the panels"; s.pillar++; }
                else if (!NSIsEmptyRect(room) && !NSContainsRect(room, NSInsetRect(b, 0, 2))) { why = NM(@"wider than its box (%.0f in %.0f)", b.size.width, room.size.width); s.cut++; }
                else for (NSUInteger c = a + 1; c < ws.count; c++) { NSRect o = [ws[c][@"box"] rectValue];      // each pair once
                    if (NSIntersectsRect(NSInsetRect(b, 1, 3), NSInsetRect(o, 1, 3)) && !([ws[c][@"text"] isEqual:ws[a][@"text"]] && std::fabs(NSMinX(o) - NSMinX(b)) <= 4 && std::fabs(NSMinY(o) - NSMinY(b)) <= 4)) {
                        why = NM(@"on top of \"%@\"", ws[c][@"text"]); s.over++; break; } }
                if (why && !s.bad++) s.first = name + ": \"" + [ws[a][@"text"] UTF8String] + "\" " + why.UTF8String;
            }
            return s; };
        // and every photograph of the window below is weighed the same way first (the desk weighs its own faces)
        std::vector<std::string> badShots; int sweptShots = 0, sweptWords = 0;
        auto shot = [&](NSView *sv, NSString *path) {
            const int m = [[v valueForKey:@"_menu"] intValue];
            if (sv == v && m != 4) { const bool hover = [[v valueForKey:@"_dropHover"] intValue] != 0; const std::string nm = path.lastPathComponent.UTF8String;
                Sweep s = sweepWords(0, nm, !hover && m >= 1 && m <= 3); sweptShots++; sweptWords += s.words;
                const int least = hover ? 2 : 8;               // the drop dialog is weighed alone (the screen under it has its own photographs)
                if (s.bad || s.words < least) badShots.push_back(s.bad ? s.first + NM(@" (%d bad)", s.bad).UTF8String : nm + NM(@": only %d words", s.words).UTF8String); }
            frost::hostcheck::shot(sv, path); };
        // ---------------- the MAIN screen: the cloud over the village, the board of shapes and four rows under it, the doors in
        // the title bar (every press by name: rectFor:)
        {
            auto ivar0 = [&](const char *n) { return [[v valueForKey:@(n)] intValue]; };
            auto grab = [&](NSRect r) { NSBitmapImageRep *rep = frost::hostcheck::cachedSnapshot(v, r); return std::vector<unsigned char>(rep.bitmapData, rep.bitmapData + rep.bytesPerRow * rep.pixelsHigh); };
            auto differ = [&](const std::vector<unsigned char> &a, const std::vector<unsigned char> &b) { size_t n = 0; for (size_t i = 0; i + 3 < std::min(a.size(), b.size()); i += 4) n += a[i] != b[i] || a[i + 1] != b[i + 1] || a[i + 2] != b[i + 2]; return n; };
            auto peakAfter = [&]() { std::vector<float> q; for (int k = 0; k < 20; k++) render(u, 512, q); float pk = 0; for (float x : q) pk = std::max(pk, std::fabs(x)); return pk; };
            auto settle = [&]() { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.7]]; std::vector<float> q; for (int k = 0; k < 400; k++) render(u, 512, q); };
            const NSRect cloudR = NSMakeRect(140, 50, 1106, 400);
            // ---------------- the LEAD DESK (au/ChipDesk.mm): the screen the window opens on since 2026-11-30. Every press below
            // finds its target by NAME in the desk's own hit list (hotRect:), so a moved control moves its test with it.
            check("the window opens on the LEAD DESK", ivar0("_menu") == 4, [NSString stringWithFormat:@"menu %d", ivar0("_menu")]);
            NSView *d = [v valueForKey:@"_desk"];
            check("the desk covers the whole window and shows", d && !d.hidden && NSEqualRects(d.frame, v.bounds), d ? NSStringFromRect(d.frame) : @"no desk");
            if (d) {
                auto dv = [&](const char *n) { return [[d valueForKey:@(n)] intValue]; };
                auto at = [&](NSString *name) { NSRect r = [d hotRect:name]; return NSMakePoint(NSMidX(r), NSMidY(r)); };
                auto ink = [&]() { [d setNeedsDisplay:YES]; frost::hostcheck::cachedSnapshot(d); };
                auto press = [&](NSString *name, int n = 1) { ink(); NSRect r = [d hotRect:name]; if (NSIsEmptyRect(r)) { printf("  (no control named %s on the desk now)\n", name.UTF8String); return false; } frost::hostcheck::click(d, NSMakePoint(NSMidX(r), NSMidY(r)), 0, n); return true; };
                auto along = [&](int prm, double f, int n = 1) { ink(); NSRect r = [d hotRect:[NSString stringWithFormat:@"bar:%d", prm]]; if (NSIsEmptyRect(r)) return false;
                    frost::hostcheck::click(d, NSMakePoint(r.origin.x + 2 + (r.size.width - 4) * f, r.origin.y + 24), 0, n); return true; };
                // each face of the desk is drawn on its own and its words weighed: none under 13 pt, none cut, none on another
                std::vector<std::string> badFaces; int faces = 0;
                auto face = [&](const char *name) { [d inkReset]; ink(); faces++;
                    if ([d worstFit] < 13 - 1e-3 || [d cutWords] || [d overlaps]) badFaces.push_back(std::string(name) + ": " + [[NSString stringWithFormat:@"smallest %.1f pt, %d cut (%@), %d on another (%@)", [d worstFit], [d cutWords], [d cutWord], [d overlaps], [d overlapPair]] UTF8String]); };
                auto dshot = [&](const char *name) { face(name); shot(v, [pre stringByAppendingFormat:@"-desk-%s.png", name]); };
                auto lead = [&]() { ChipLeadInfo li; memset(&li, 0, sizeof li); UInt32 sz = sizeof li; AudioUnitGetProperty(u, kChipProperty_Lead, kAudioUnitScope_Global, 0, &li, &sz); return li; };
                auto pump = [&](int blocks) { std::vector<float> q; for (int k = 0; k < blocks; k++) render(u, 512, q); return q; };
                auto values = [&]() { std::vector<float> x(kcNumParams); for (int p = 0; p < kcNumParams; p++) x[p] = P(p); return x; };
                // a click plays the sound: off for the measured part (the measuring presses its own keys)
                if ([v auditionOn]) press(@"audition-master");
                check("A CLICK PLAYS IT on the desk switches the window's own audition", ![v auditionOn]);
                [d performSelector:@selector(tick)]; pump(40); dshot("open");
                // the six tabs, each drawn and photographed
                const char *tabs[6] = {"SAMPLER", "OSC", "FX", "TEXTURE", "CHORDS", "WATERFALL"}; int tabsOk = 0;
                for (int i = 0; i < 6; i++) { press([NSString stringWithFormat:@"tab:%s", tabs[i]]); tabsOk += [d tab] == i; std::string n = std::string("tab-") + tabs[i]; for (char &ch : n) ch = (char)tolower(ch); dshot(n.c_str()); }
                check("every tab opens: SAMPLER, OSC, FX, TEXTURE, CHORDS, WATERFALL", tabsOk == 6, [NSString stringWithFormat:@"%d of 6", tabsOk]);
                // MASTER: a bar, its log-scale CUTOFF, a double-click back to how it came
                along(kcVolume, 0.75); check("click three quarters along MASTER's VOLUME: 150%", std::fabs(P(kcVolume) - 150) < 2.5f, [NSString stringWithFormat:@"%g", P(kcVolume)]);
                along(kcVolume, 0.5, 2); check("double-click VOLUME: back to how it came (100%)", P(kcVolume) == kChipParams[kcVolume].def, [NSString stringWithFormat:@"%g", P(kcVolume)]);
                press(@"tab:OSC"); along(kcLevel, 0.75); check("OSC's CHIP LEVEL: three quarters along is 75", std::fabs(P(kcLevel) - 75) < 1.2f, [NSString stringWithFormat:@"%g", P(kcLevel)]);
                along(kcLevel, 0.5, 2); check("double-click CHIP LEVEL: back to how it came", P(kcLevel) == kChipParams[kcLevel].def, [NSString stringWithFormat:@"%g", P(kcLevel)]);
                S(kcFilter, 1); along(kcFilterCut, 0.5); { float want = std::sqrt(kChipParams[kcFilterCut].min * kChipParams[kcFilterCut].max);
                    check("click half along CUTOFF: the middle of the range by ear (log), not by number", std::fabs(P(kcFilterCut) / want - 1) < 0.06f, [NSString stringWithFormat:@"%.0f Hz, want %.0f", P(kcFilterCut), want]); }
                float f0 = P(kcFilter); press([NSString stringWithFormat:@"step+:%d", kcFilter]); check("FILTER's right arrow: the next filter", P(kcFilter) == f0 + 1, [NSString stringWithFormat:@"%g -> %g", f0, P(kcFilter)]);
                S(kcFilter, 0); S(kcFilterCut, kChipParams[kcFilterCut].def);
                // OSC: a wave block; CHORDS: a stepper that wraps; SAMPLER: LOOP; the rack: a unit's switch and LOCK
                press(@"tab:OSC"); press([NSString stringWithFormat:@"choice:%d:9", kcWave]); check("OSC: click SUPER", P(kcWave) == 9, [NSString stringWithFormat:@"%g", P(kcWave)]);
                press([NSString stringWithFormat:@"choice:%d:0", kcWave]); check("and PULSE", P(kcWave) == 0);
                press(@"tab:CHORDS"); S(kcChordProg, kChipParams[kcChordProg].max); press([NSString stringWithFormat:@"step+:%d", kcChordProg]);
                check("CHORDS: PROGRESSION's right arrow on the last wraps to the first", P(kcChordProg) == kChipParams[kcChordProg].min, [NSString stringWithFormat:@"%g", P(kcChordProg)]);
                press(@"chord-lock"); check("CHORD LOCK on", P(kcChord) == 1); press(@"chord-lock"); check("and off", P(kcChord) == 0);
                press(@"tab:SAMPLER"); float lp = P(kcSmpALoop); press(@"loop:0"); check("SAMPLER: slot A's LOOP flips", P(kcSmpALoop) != lp); S(kcSmpALoop, lp);
                float rv = P(kcFxReverb); press(@"unit:REVERB"); check("FX RACK: the REVERB unit's switch flips", P(kcFxReverb) != rv); S(kcFxReverb, rv);
                // the rack's places: FX tab, place 4's right arrow puts REVERB there and DELAY where REVERB was; the rack on the
                // left draws them in that order; the left arrow puts them back
                press(@"tab:FX"); press(@"place+:3"); ink();
                { NSRect rvR = [d hotRect:@"unit:REVERB"], dlR = [d hotRect:@"unit:DELAY"];
                  check("FX: place 4's right arrow: REVERB in place 4, DELAY in place 5, every unit still in a place", P(kcRack4) == 4 && P(kcRack5) == 3 && P(kcRack1) == 0 && P(kcRack6) == 5,
                        [NSString stringWithFormat:@"places %g %g %g %g %g %g", P(kcRack1), P(kcRack2), P(kcRack3), P(kcRack4), P(kcRack5), P(kcRack6)]);
                  check("and the rack on the left draws REVERB before DELAY", rvR.origin.x < dlR.origin.x && rvR.origin.y == dlR.origin.y, [NSString stringWithFormat:@"REVERB at %.0f, DELAY at %.0f", rvR.origin.x, dlR.origin.x]); }
                dshot("tab-fx-swapped");
                press(@"place-:3"); check("and its left arrow: back as they came", P(kcRack4) == 3 && P(kcRack5) == 4, [NSString stringWithFormat:@"%g %g", P(kcRack4), P(kcRack5)]);
                // PRESETS: the browser, a FROST LEAD sound, the strip's arrows
                press(@"icon:PRESETS"); check("PRESETS opens the sound browser", [d browse] == 1);
                int snow = -1; for (int i = 0; i < kNumChipPresets; i++) if (!strcmp(kChipPresets[i].name, "SNOW SUPER LEAD")) snow = i;
                for (int k = 0; k < 9 && dv("_page") != 0; k++) press(@"page+");           // FROST LEAD, the first page
                press([NSString stringWithFormat:@"preset:%d", snow]);
                { float want[kcNumParams]; chipPresetValues(snow, want); int off = 0; for (int p = 0; p < kcNumParams; p++) off += !chipKeptOnLoad(p) && std::fabs(P(p) - want[p]) > 1e-3f;
                  check("click SNOW SUPER LEAD: it is the sound, every control as it was made", snow >= 0 && [v presentPreset] == snow && off == 0, [NSString stringWithFormat:@"sound %d, %d controls differ", [v presentPreset], off]); }
                dshot("presets");
                { [d setPlant:1]; [d inkReset]; ink(); const int cut = [d cutWords]; NSString *w = [d cutWord]; [d setPlant:0]; ink();
                  bool factory = false; for (int i = 0; i < kNumChipPresets; i++) factory |= [w isEqualToString:@(kChipPresets[i].name)];
                  check("control: the PRESETS columns made 70 too narrow: the sweep counts a sound's name cut short", cut > 0 && factory, [NSString stringWithFormat:@"%d cut, last %@", cut, w]); }
                int pg0 = dv("_page"), pagesSeen = 0; for (int k = 0; k < 9; k++) { press(@"page+"); face([NSString stringWithFormat:@"presets page %d", dv("_page")].UTF8String); pagesSeen++; }
                check("PRESETS: nine pages round and back to the first", dv("_page") == pg0 && pagesSeen == 9, [NSString stringWithFormat:@"page %d", dv("_page")]);
                press(@"close"); check("CLOSE: the tabs again", [d browse] == 0);
                press(@"preset+"); check("the strip's right arrow: the next sound", [v presentPreset] == snow + 1, [NSString stringWithFormat:@"%d", [v presentPreset]]);
                press(@"preset-"); check("and the left arrow back", [v presentPreset] == snow);
                // a click on a FROST LEAD sound with A CLICK PLAYS IT on: its note waits for its one-shot to load (a note
                // started before is silent), so the moment the plugin lights the key the slot already holds the sound
                { int glass = -1; for (int i = 0; i < kNumChipPresets; i++) if (!strcmp(kChipPresets[i].name, "GLASS PIANO LEAD")) glass = i;
                  float gv[kcNumParams]; chipPresetValues(glass, gv); const int want = (int)gv[kcSmpA], key = kChipPresets[glass].note;
                  AudioUnitReset(u, kAudioUnitScope_Global, 0); pump(4); [v setAuditionOn:YES]; press(@"icon:PRESETS");
                  for (int k = 0; k < 9 && dv("_page") != 0; k++) press(@"page+");
                  auto slotA = [&]() { ChipSlotInfo si; memset(&si, 0, sizeof si); UInt32 sz = sizeof si; AudioUnitGetProperty(u, kChipProperty_SlotInfo, kAudioUnitScope_Global, 0, &si, &sz); return si; };
                  press([NSString stringWithFormat:@"preset:%d", glass]); ChipSlotInfo s0 = slotA(); const bool loadedAtClick = s0.choice == want && s0.frames, litAtClick = lead().lit[key];
                  bool lit = false, loadedWhenLit = false; double ms = 0; double t0 = CFAbsoluteTimeGetCurrent();
                  for (int w = 0; w < 150 && !lit; w++) { pump(1); [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]]; pump(1);
                      if (lead().lit[key]) { lit = true; ChipSlotInfo s1 = slotA(); loadedWhenLit = s1.choice == want && s1.frames; ms = 1000 * (CFAbsoluteTimeGetCurrent() - t0); } }
                  check("click GLASS PIANO LEAD to hear it: the key sounds only once its one-shot is loaded", lit && loadedWhenLit && !litAtClick,
                        [NSString stringWithFormat:@"lit %d after %.0f ms, loaded then %d, loaded at the click %d, lit at the click %d", lit, ms, loadedWhenLit, loadedAtClick, litAtClick]);
                  [v setAuditionOn:NO]; [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]]; pump(300); press(@"close"); }
                // ONE-SHOTS: a slot's name opens them for that slot
                press(@"tab:SAMPLER"); press(@"slot:1"); check("slot B's name opens ONE-SHOTS for slot B", [d browse] == 2 && dv("_forSlot") == 1);
                press([NSString stringWithFormat:@"shot:%d", kChipSlotFirstShot + 5]); check("click a one-shot: slot B plays it", P(kcSmpB) == kChipSlotFirstShot + 5, [NSString stringWithFormat:@"%g", P(kcSmpB)]);
                dshot("one-shots");
                press(@"close");
                // the KEYS: a press sounds the note and lights it; a press low on the key is louder; the octave buttons
                { NSRect kr = [d hotRect:@"keys"]; const CGFloat ww = kr.size.width / 22;
                  S(kcFall, 0); S(kcChord, 0); AudioUnitReset(u, kAudioUnitScope_Global, 0); pump(10);
                  auto keyPeak = [&](CGFloat fy) { [d mouseDown:frost::hostcheck::mouseEvent(d, NSEventTypeLeftMouseDown, NSMakePoint(kr.origin.x + ww * 2.5, kr.origin.y + kr.size.height * fy))];
                      auto q = pump(30); ChipLeadInfo li = lead(); [d performSelector:@selector(tick)]; ink(); int held = dv("_keyHeld");
                      [d mouseUp:frost::hostcheck::mouseEvent(d, NSEventTypeLeftMouseUp, NSMakePoint(kr.origin.x + ww * 2.5, kr.origin.y + kr.size.height * fy))];
                      float pk = 0; for (float x : q) pk = std::max(pk, std::fabs(x)); return std::make_tuple(pk, (int)li.lit[52], held); };
                  auto [pkLow, lit, held] = keyPeak(0.92); dshot("key-held"); const double lvHeld = [[d valueForKey:@"level"] doubleValue]; pump(300);
                  // three seconds after the key comes up: the picture at rest (the level its lights read is under its -45 dB floor)
                  { [d performSelector:@selector(tick)]; ink(); dshot("at-rest"); const double lvRest = [[d valueForKey:@"level"] doubleValue];
                    check("the picture's lights follow the sound: lit with the key held, at rest 3 s after it comes up", lvHeld > 0.02 && lvRest < 0.0056, [NSString stringWithFormat:@"level %.4f held, %.5f at rest", lvHeld, lvRest]); }
                  check("press the E3 key: it sounds, the plugin lights E3, the desk marks it held", pkLow > 0.02f && lit == 1 && held == 52, [NSString stringWithFormat:@"peak %.3f, lit %d, held %d", pkLow, lit, held]);
                  check("let go: the key is up", dv("_keyHeld") == -1 && lead().lit[52] == 0, [NSString stringWithFormat:@"held %d, lit %d", dv("_keyHeld"), lead().lit[52]]);
                  auto [pkHigh, lit2, held2] = keyPeak(0.08); pump(300); (void)lit2; (void)held2;
                  check("a press low on the key is louder than one at its top", pkLow > pkHigh * 1.2f, [NSString stringWithFormat:@"%.3f against %.3f", pkLow, pkHigh]);
                  press(@"oct+"); check("OCTAVE right arrow: the keys go up an octave", [d octave] == 4); press(@"oct-"); check("and back", [d octave] == 3); }
                // CRAFT, CHAOS, PREV, HISTORY: new sounds from the parts, every one playable
                press(@"tab:SAMPLER"); const int h0 = [d historyCount];
                auto before = values(); press(@"craft"); auto crafted = values();
                { int moved = 0, keptMoved = 0; for (int p = 0; p < kcNumParams; p++) { bool ch = std::fabs(crafted[p] - before[p]) > 1e-4f; moved += ch; keptMoved += ch && chipKeptOnLoad(p); }
                  check("CRAFT: a new sound (many controls move), the picture, view and drums kept", moved >= 8 && keptMoved == 0, [NSString stringWithFormat:@"%d moved, %d kept ones moved", moved, keptMoved]); }
                check("and the history holds what was there (with its edits) and the new one", [d historyCount] >= h0 + 1 && [d historyAt] == [d historyCount] - 1, [NSString stringWithFormat:@"%d sounds, at %d", [d historyCount], [d historyAt]]);
                dshot("crafted");
                press(@"prev"); { auto back = values(); int off = 0; for (int p = 0; p < kcNumParams; p++) off += std::fabs(back[p] - before[p]) > 1e-3f;
                  check("PREV: exactly the sound before CRAFT", off == 0, [NSString stringWithFormat:@"%d controls differ", off]); }
                press(@"next"); { auto fwd = values(); int off = 0; for (int p = 0; p < kcNumParams; p++) off += std::fabs(fwd[p] - crafted[p]) > 1e-3f;
                  const int at = [d historyAt]; press(@"next");
                  check("NEXT: the crafted sound again; NEXT on the newest stays there", off == 0 && [d historyAt] == at && at == [d historyCount] - 1, [NSString stringWithFormat:@"%d controls differ, at %d of %d", off, [d historyAt], [d historyCount]]); }
                // LOCK: the rack stays when a new sound is made
                S(kcFxLock, 1); S(kcFxReverb, 1); S(kcFxReverbMix, 33); S(kcFxDelay, 0); S(kcRack4, 4); S(kcRack5, 3);
                press(@"chaos"); check("with LOCK on, CHAOS keeps the rack (REVERB on at 33, DELAY off, REVERB before DELAY)", P(kcFxReverb) == 1 && std::fabs(P(kcFxReverbMix) - 33) < 0.01f && P(kcFxDelay) == 0 && P(kcRack4) == 4 && P(kcRack5) == 3,
                                       [NSString stringWithFormat:@"reverb %g mix %g delay %g places 4,5 %g %g", P(kcFxReverb), P(kcFxReverbMix), P(kcFxDelay), P(kcRack4), P(kcRack5)]);
                S(kcFxLock, 0); press(@"craft"); check("LOCK off: CRAFT puts the places back as they came", P(kcRack4) == 3 && P(kcRack5) == 4, [NSString stringWithFormat:@"%g %g", P(kcRack4), P(kcRack5)]);
                // 24 crafts and 12 chaos: each rendered for real -- it sounds, nothing is broken, nothing clips
                { int silent = 0, broken = 0, clipped = 0; float quiet = 1, loud = 0; std::string worst;
                  for (int k = 0; k < 36; k++) {
                      press(k < 24 ? @"craft" : @"chaos"); AudioUnitReset(u, kAudioUnitScope_Global, 0); pump(4);
                      for (int w = 0; w < 60; w++) { bool ok = true; for (int sl = 0; sl < 2; sl++) { const int c = (int)P(kcSmpA + sl); if (c < kChipSlotFirstShot) continue;
                          ChipSlotInfo si; memset(&si, 0, sizeof si); UInt32 sz = sizeof si; AudioUnitGetProperty(u, kChipProperty_SlotInfo, kAudioUnitScope_Global, sl, &si, &sz); ok &= si.choice == c && si.frames > 0; }
                          if (ok) break; pump(1); [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.02]]; }
                      if (P(kcFxReverb) >= 0.5f) for (int w = 0; w < 40 && !lead().roomReady; w++) [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
                      MusicDeviceMIDIEvent(u, 0x90, 60, 100, 0); auto q = pump(130); MusicDeviceMIDIEvent(u, 0x80, 60, 0, 0); auto t = pump(90); q.insert(q.end(), t.begin(), t.end());
                      double e = 0, pk = 0; bool fin = true; for (float x : q) { fin &= std::isfinite(x); e += x * x; pk = std::max(pk, (double)std::fabs(x)); }
                      const float rms = (float)std::sqrt(e / q.size()); broken += !fin; silent += rms < 0.003f; clipped += pk > 1.0;
                      if (pk > 1.0 || rms < 0.003f) printf("  %s %d: peak %.2f rms %.1f dB  wave %g blend %g A %g B %g chord %g type %g fall %g filt %g res %g level %g tape %g comp %g super %g/%g\n", k < 24 ? "craft" : "chaos", k, pk, 20 * std::log10(std::max(rms, 1e-9f)),
                          P(kcWave), P(kcBlend), P(kcSmpA), P(kcSmpB), P(kcChord), P(kcChordType), P(kcFall), P(kcFilter), P(kcFilterRes), P(kcLevel), P(kcTape), P(kcFxComp), P(kcSuperDetune), P(kcSuperMix));
                      if (rms < quiet) { quiet = rms; worst = std::string(k < 24 ? "craft " : "chaos ") + std::to_string(k); } loud = std::max(loud, rms);
                  }
                  check("36 new sounds (24 CRAFT, 12 CHAOS), each played: none silent, none broken", silent == 0 && broken == 0, [NSString stringWithFormat:@"%d silent, %d broken; quietest %.1f dB (%s), loudest %.1f dB", silent, broken, 20 * std::log10(std::max(quiet, 1e-9f)), worst.c_str(), 20 * std::log10(std::max(loud, 1e-9f))]);
                  check("and none goes over full scale", clipped == 0, [NSString stringWithFormat:@"%d over", clipped]); }
                press(@"icon:HISTORY"); check("HISTORY lists them", [d browse] == 3 && [d historyCount] >= 20, [NSString stringWithFormat:@"%d", [d historyCount]]);
                dshot("history");
                press(@"hist:0"); check("click the first: back to it", [d historyAt] == 0); press(@"close");
                { press(@"tab:CHORDS"); ink(); NSView *v2 = frost::hostcheck::openWindow(u); NSView *d2 = [v2 valueForKey:@"_desk"];   // FL makes a new window each time it is opened
                  check("close the window and open it again: the history, where PREV is in it and the tab are as they were", d2 && [d2 historyCount] == [d historyCount] && [d2 historyAt] == 0 && [d2 tab] == 4,
                        [NSString stringWithFormat:@"%d sounds at %d, tab %d (first window %d at %d)", d2 ? [d2 historyCount] : -1, d2 ? [d2 historyAt] : -1, d2 ? [d2 tab] : -1, [d historyCount], [d historyAt]]);
                  [v2.window orderOut:nil]; v2.window.contentView = [NSView new]; press(@"tab:SAMPLER"); }
                // SAVE: a sound kept in a folder of its own (never his Music folder here), listed under MY SOUNDS, loaded back
                { NSString *dir = [[[NSFileManager defaultManager] currentDirectoryPath] stringByAppendingPathComponent:[pre stringByAppendingString:@"-my-sounds"]];
                  [[NSFileManager defaultManager] removeItemAtPath:dir error:nil]; setenv("FROSTCHIP_SOUNDS_DIR", dir.UTF8String, 1);
                  press(@"craft"); auto mine = values(); BOOL saved = [d saveSoundNamed:@"desk test lead"];
                  NSDictionary *pl = [NSDictionary dictionaryWithContentsOfFile:[dir stringByAppendingPathComponent:@"DESK TEST LEAD.frostchip"]];
                  check("SAVE: the sound is written to the sounds folder, named, every control in it", saved && [pl[@"name"] isEqual:@"DESK TEST LEAD"] && [pl[@"values"] count] == (NSUInteger)kcNumParams,
                        [NSString stringWithFormat:@"saved %d, %lu values", saved, (unsigned long)[pl[@"values"] count]]);
                  press(@"craft"); press(@"icon:PRESETS"); for (int k = 0; k < 9 && dv("_page") != 1; k++) press(@"page+"); dshot("my-sounds");
                  check("and MY SOUNDS lists it, alone", !NSIsEmptyRect([d hotRect:@"mine:0"]) && NSIsEmptyRect([d hotRect:@"mine:1"]));
                  press(@"mine:0"); { auto back = values(); int off = 0; for (int p = 0; p < kcNumParams; p++) off += !chipKeptOnLoad(p) && std::fabs(back[p] - mine[p]) > 1e-3f;
                    check("click it in MY SOUNDS: exactly the saved sound again", off == 0, [NSString stringWithFormat:@"%d controls differ", off]); }
                  press(@"close"); unsetenv("FROSTCHIP_SOUNDS_DIR"); }
                // a sound dropped on slot B
                { NSString *wp = [[[NSFileManager defaultManager] currentDirectoryPath] stringByAppendingPathComponent:[pre stringByAppendingString:@"-desk-drop.wav"]];
                  std::vector<float> tone(30000); for (size_t i = 0; i < tone.size(); i++) tone[i] = 0.4f * (float)std::sin(2 * M_PI * 330 * i / 44100.0) * (float)std::exp(-(double)i / 12000);
                  frost::wav::writeMono24(wp.UTF8String, tone, 44100);
                  NSPasteboard *pb = [NSPasteboard pasteboardWithUniqueName]; [pb clearContents]; [pb writeObjects:@[[NSURL fileURLWithPath:wp]]];
                  ChipFakeDrag *fd = [ChipFakeDrag new]; fd.draggingPasteboard = pb; press(@"tab:SAMPLER"); NSPoint sb = at(@"slot:1"); fd.draggingLocation = [d convertPoint:NSMakePoint(sb.x, sb.y + 60) toView:nil];
                  NSDragOperation op = [(id)d draggingEntered:(id<NSDraggingInfo>)fd]; const int over = dv("_dropSlot"); dshot("drop-over-b");
                  BOOL took = [(id)d performDragOperation:(id<NSDraggingInfo>)fd];
                  ChipSlotInfo si; memset(&si, 0, sizeof si); for (int w = 0; w < 60; w++) { pump(2); [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]]; UInt32 sz = sizeof si; AudioUnitGetProperty(u, kChipProperty_SlotInfo, kAudioUnitScope_Global, 1, &si, &sz); if (si.choice == kChipSlotFile && si.frames) break; }
                  check("drop a WAV on slot B: the desk says slot B, takes it, slot B is that file", op == NSDragOperationCopy && over == 1 && took && P(kcSmpB) == kChipSlotFile && si.frames == tone.size(),
                        [NSString stringWithFormat:@"op %lu, over %d, taken %d, slot B %g, %u frames", (unsigned long)op, over, took, P(kcSmpB), si.frames]);
                  [d performSelector:@selector(tick)]; dshot("slot-b-file");
                  // MY SOUNDS keeps the dropped sound itself: save, drop a different one, load the saved sound: slot B is the first again
                  NSString *dir = [[[NSFileManager defaultManager] currentDirectoryPath] stringByAppendingPathComponent:[pre stringByAppendingString:@"-my-sounds-2"]];
                  [[NSFileManager defaultManager] removeItemAtPath:dir error:nil]; setenv("FROSTCHIP_SOUNDS_DIR", dir.UTF8String, 1);
                  BOOL kept = [d saveSoundNamed:@"slot file lead"];
                  NSString *wp2 = [[[NSFileManager defaultManager] currentDirectoryPath] stringByAppendingPathComponent:[pre stringByAppendingString:@"-desk-drop-2.wav"]];
                  std::vector<float> tone2(12000, 0.f); for (size_t i = 0; i < tone2.size(); i++) tone2[i] = 0.3f * (float)std::sin(2 * M_PI * 220 * i / 44100.0);
                  frost::wav::writeMono24(wp2.UTF8String, tone2, 44100); [pb clearContents]; [pb writeObjects:@[[NSURL fileURLWithPath:wp2]]];
                  [(id)d draggingEntered:(id<NSDraggingInfo>)fd]; [(id)d performDragOperation:(id<NSDraggingInfo>)fd];
                  auto slotB = [&](size_t want) { ChipSlotInfo q; memset(&q, 0, sizeof q); for (int w = 0; w < 60; w++) { pump(2); [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]]; UInt32 sz = sizeof q; AudioUnitGetProperty(u, kChipProperty_SlotInfo, kAudioUnitScope_Global, 1, &q, &sz); if (q.frames == want) break; } return q.frames; };
                  const unsigned mid = slotB(tone2.size());
                  press(@"icon:PRESETS"); for (int k = 0; k < 9 && dv("_page") != 1; k++) press(@"page+"); press(@"mine:0"); const unsigned back = slotB(tone.size()); press(@"close");
                  check("MY SOUNDS keeps a dropped sound: save, drop another on B, load it: slot B is the first sound again", kept && mid == tone2.size() && back == tone.size() && P(kcSmpB) == kChipSlotFile,
                        [NSString stringWithFormat:@"saved %d; B held %u, then %u (first %zu, other %zu)", kept, mid, back, tone.size(), tone2.size()]);
                  unsetenv("FROSTCHIP_SOUNDS_DIR"); }
                // every word on every face of the desk drawn above: 13 pt or more, none cut, none on another
                { const float room = P(kcFxReverbRoom), dt = P(kcFxDelayTime), lv = P(kcLevel), vo = P(kcVolume); S(kcFxReverbRoom, 3); S(kcFxDelayTime, 4); S(kcLevel, 100); S(kcVolume, 200); press(@"oct+"); press(@"oct+"); press(@"oct+"); press(@"oct+");
                  int bad0 = (int)badFaces.size(); face("the longest words: CATHEDRAL, 1/4 DOTTED, C7 TO C10, 100%");
                  check("control: the longest words fit too (CATHEDRAL, 1/4 DOTTED, C7 TO C10)", (int)badFaces.size() == bad0, bad0 < (int)badFaces.size() ? @(badFaces.back().c_str()) : @"");
                  for (int k = 0; k < 4; k++) press(@"oct-"); S(kcFxReverbRoom, room); S(kcFxDelayTime, dt); S(kcLevel, lv); S(kcVolume, vo); }
                for (auto &b : badFaces) printf("  word trouble on %s\n", b.c_str());
                check("every face of the desk: no word under 13 pt, none cut short, none on another", badFaces.empty() && faces >= 20, [NSString stringWithFormat:@"%d faces, %zu with trouble", faces, badFaces.size()]);
                // the doors: to the cloud and back
                press(@"tab:OSC"); press(@"door:THE CLOUD"); check("the THE CLOUD icon: the cloud screen, the desk put away", ivar0("_menu") == 0 && d.hidden, [NSString stringWithFormat:@"menu %d", ivar0("_menu")]);
                hit(@"door:desk"); check("the cloud's LEAD DESK button: the desk again", ivar0("_menu") == 4 && !d.hidden);
                press(@"tab:OSC"); press(@"door:THE CLOUD");
                if (![v auditionOn]) [v setAuditionOn:YES];
                AudioUnitReset(u, kAudioUnitScope_Global, 0); pump(10);
                for (int p = 0; p < kcNumParams; p++) if (!chipKeptOnLoad(p)) S(p, kChipParams[p].def);
            }
            check("the cloud, as the older tests below begin", ivar0("_menu") == 0, [NSString stringWithFormat:@"menu %d", ivar0("_menu")]);
            AudioUnitReset(u, kAudioUnitScope_Global, 0); { std::vector<float> q; render(u, 512, q); }
            hit(@"shape:2");
            check("click SQUARE on the board: the SHAPES wave (8), shape 200", P(kcWave) == 8 && P(kcShape) == 200, [NSString stringWithFormat:@"wave %g shape %g", P(kcWave), P(kcShape)]);
            { float pk = peakAfter(); check("and it plays a note", pk > 0.03f, [NSString stringWithFormat:@"peak %.3f", pk]); }
            settle(); auto sq = grab(cloudR); shot(v, [pre stringByAppendingString:@"-main-square.png"]);
            hit(@"shape:0"); settle();
            check("click SINE: shape 0", P(kcShape) == 0 && P(kcWave) == 8);
            auto si = grab(cloudR), si2 = grab(cloudR); shot(v, [pre stringByAppendingString:@"-main-sine.png"]);
            size_t dShape = differ(sq, si), dSame = differ(si, si2);
            check("the cloud's picture follows the shape (sine against square)", dShape > 20000, [NSString stringWithFormat:@"%zu pixels differ", dShape]);
            check("control: the same picture taken twice is the same", dSame == 0, [NSString stringWithFormat:@"%zu pixels differ", dSame]);
            { NSRect cr = spot(@"picture"); check("the cloud's picture is where the old tests press it (693, 250)", NSPointInRect(NSMakePoint(693, 250), cr) && NSContainsRect(cr, cloudR), NSStringFromRect(cr)); }
            [v mouseDown:ev(NSEventTypeLeftMouseDown, 693, 250, 1)];
            for (int k = 1; k <= 10; k++) [v mouseDragged:ev(NSEventTypeLeftMouseDragged, 693 + 15 * k, 250 - 6 * k, 1)];
            [v mouseUp:ev(NSEventTypeLeftMouseUp, 843, 190, 1)];
            check("drag the cloud 150 right and 60 up: shape 50 (sine melting to triangle), bend +30", std::fabs(P(kcShape) - 50) < 0.6f && std::fabs(P(kcShapeBend) - 30) < 0.6f, [NSString stringWithFormat:@"shape %g bend %g", P(kcShape), P(kcShapeBend)]);
            click(30, 700, 1); check("control: a click on the village below changes nothing", std::fabs(P(kcShape) - 50) < 0.6f && std::fabs(P(kcShapeBend) - 30) < 0.6f);
            { CGEventRef ce = CGEventCreateScrollWheelEvent(nullptr, kCGScrollEventUnitLine, 1, 10);           // a wheel turn with the pointer on the cloud
              NSPoint sp = [win convertPointToScreen:[v convertPoint:NSMakePoint(693, 250) toView:nil]]; CGEventSetLocation(ce, CGPointMake(sp.x, NSMaxY(NSScreen.screens[0].frame) - sp.y));
              NSEvent *se = [NSEvent eventWithCGEvent:ce]; CFRelease(ce);
              NSPoint at = [v convertPoint:se.locationInWindow fromView:nil]; printf("  (the wheel event lands at %.0f, %.0f in the window)\n", at.x, at.y);
              [v scrollWheel:se]; }
            check("scroll on the cloud: SYNC goes up", P(kcShapeSync) > 0, [NSString stringWithFormat:@"sync %g", P(kcShapeSync)]);
            settle(); shot(v, [pre stringByAppendingString:@"-main-bent.png"]);
            click(693, 250, 2); check("double-click the cloud: straight again (bend 0, sync 0), the shape kept", P(kcShapeBend) == 0 && P(kcShapeSync) == 0 && std::fabs(P(kcShape) - 50) < 0.6f);
            along(NM(@"bar:%d", kcShape), 0.75); check("click three quarters along the SHAPE bar: shape 225", std::fabs(P(kcShape) - 225) < 6, [NSString stringWithFormat:@"shape %g", P(kcShape)]);
            float crunch = P(kcCrunch); hit(NM(@"toggle:%d", kcCrunch)); check("click CHIP STEPS: it flips", P(kcCrunch) != crunch, [NSString stringWithFormat:@"%g -> %g", crunch, P(kcCrunch)]);
            S(kcScene, 1); settle(); shot(v, [pre stringByAppendingString:@"-main-fireside.png"]); S(kcScene, 2); settle(); shot(v, [pre stringByAppendingString:@"-main-old-map.png"]); S(kcScene, 0);
            S(kcWave, 0); settle(); shot(v, [pre stringByAppendingString:@"-main-pulse.png"]);
            check("on another wave (PULSE) the cloud draws that wave: it differs from the sine", differ(grab(cloudR), si) > 20000);
            hit(@"door:knobs"); check("click SOUNDS + KNOBS: the sounds and knobs screen", ivar0("_menu") == 1 && ivar0("_hands") == 0, [NSString stringWithFormat:@"menu %d hands %d", ivar0("_menu"), ivar0("_hands")]);
            hit(@"door:desk"); check("the knobs screen's LEAD DESK button: the desk", ivar0("_menu") == 4);
            { NSView *dk = [v valueForKey:@"_desk"]; [dk setNeedsDisplay:YES]; frost::hostcheck::cachedSnapshot(dk); NSRect tr = [dk hotRect:@"tab:OSC"]; frost::hostcheck::click(dk, NSMakePoint(NSMidX(tr), NSMidY(tr)));
              frost::hostcheck::cachedSnapshot(dk); NSRect kr = [dk hotRect:@"door:ALL KNOBS"]; frost::hostcheck::click(dk, NSMakePoint(NSMidX(kr), NSMidY(kr))); }
            check("and its ALL KNOBS door: the knobs screen again", ivar0("_menu") == 1 && ivar0("_hands") == 0, [NSString stringWithFormat:@"menu %d hands %d", ivar0("_menu"), ivar0("_hands")]);
            hit(@"door:back"); check("click BACK TO THE CLOUD: the main screen again", ivar0("_menu") == 0);
            hit(@"door:hands"); check("click 3D HANDS: the 3D HANDS face", ivar0("_menu") == 1 && ivar0("_hands") == 1);
            // ---------------- the DRUMS screen: 12 pads, the sounds in six family columns, BUILT-IN, EVERY DRUM BUILT-IN, the switches
            // (each pressed by name: rectFor:)
            {
                auto padC = [&](int d) { return at(NM(@"pad:%d", d)); };
                auto sndC = [&](int c) { return at(NM(@"sound:%d", c)); };
                auto choiceOf = [](const char *n) { for (int c = 0; c < kNumKitSounds; c++) if (!strcmp(kChipKitSounds[c].name, n)) return c + 1; return 0; };
                auto swapped = [&]() { int n = 0; for (int d = 0; d < 12; d++) n += P(kcKitSound + d) != 0; return n; };
                int kitP = -1; for (int i = 0; i < kNumChipPresets; i++) if (!strcmp(kChipPresets[i].name, "DRUM KIT")) kitP = i;
                hit(@"door:back");                                                     // BACK from 3D HANDS
                hit(@"door:drums");
                check("click DRUMS on the main screen: the DRUMS screen", ivar0("_menu") == 2, [NSString stringWithFormat:@"menu %d", ivar0("_menu")]);
                AUPreset kq{kitP, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &kq, sizeof kq);
                check("every drum starts on its BUILT-IN sound", swapped() == 0, [NSString stringWithFormat:@"%d swapped", swapped()]);
                [v setNeedsDisplay:YES]; settle(); const NSRect panels = NSMakeRect(0, 196, 1386, 578);
                auto before = grab(panels), before2 = grab(panels); shot(v, [pre stringByAppendingString:@"-drums-built-in.png"]);
                AudioUnitReset(u, kAudioUnitScope_Global, 0); { std::vector<float> q; render(u, 512, q); }
                NSPoint pc = padC(2); click(pc.x, pc.y, 1);
                check("click the SNARE pad: it is the picked pad", ivar0("_drumSel") == 2, [NSString stringWithFormat:@"picked %d", ivar0("_drumSel")]);
                { float pk = peakAfter(); check("and the snare plays", pk > 0.03f, [NSString stringWithFormat:@"peak %.3f", pk]); }
                const int cs = choiceOf("CASTLE SNARE"); NSPoint sc = sndC(cs); click(sc.x, sc.y, 1);
                check("click CASTLE SNARE: the snare plays CASTLE SNARE, no other drum changed", P(kcKitSound + 2) == cs && swapped() == 1, [NSString stringWithFormat:@"snare %g, %d swapped", P(kcKitSound + 2), swapped()]);
                settle(); auto after = grab(panels); shot(v, [pre stringByAppendingString:@"-drums-castle-snare.png"]);
                check("the screen shows the swap (pad and list redrawn)", differ(before, after) > 500, [NSString stringWithFormat:@"%zu pixels differ", differ(before, after)]);
                check("control: the screen photographed twice is the same", differ(before, before2) == 0);
                // the plugin's swapped snare is the offline engine's, sample for sample
                auto viaKit = [&](int key) { AudioUnitReset(u, kAudioUnitScope_Global, 0); std::vector<float> L; int hold = 7200, total = hold + 48000, done = 0; bool off = false;
                    MusicDeviceMIDIEvent(u, 0x90, key, 110, 0);
                    while (done < total) { UInt32 n = std::min(208, total - done); if (!off && hold < done + (int)n) { MusicDeviceMIDIEvent(u, 0x80, key, 0, hold - done); off = true; } render(u, n, L); done += n; }
                    return L; };
                auto offKit = [&](int key, int snareChoice) { chip::Engine e; e.prepare(48000); chipPresetValues(kitP, e.p.v); for (int d = 0; d < 12; d++) e.p.v[kcKitSound + d] = P(kcKitSound + d);
                    e.p.v[kcKitSound + 2] = (float)snareChoice; std::vector<float> x; e.noteOn(key, 110); auto mid = [&]() { double l = e.process(); return (float)(0.5 * (l + e.lastR)); };
                    for (int i = 0; i < 7200; i++) x.push_back(mid()); e.noteOff(key); for (int i = 0; i < 48000; i++) x.push_back(mid()); return x; };
                auto heardK = viaKit(38);
                check("the swapped snare through the plugin = the offline engine (within a millionth)", diff(heardK, offKit(38, cs)) < 1e-6, [NSString stringWithFormat:@"largest difference %g", diff(heardK, offKit(38, cs))]);
                check("control: it is NOT the built-in snare", diff(heardK, offKit(38, 0)) > 0.01, [NSString stringWithFormat:@"largest difference %g", diff(heardK, offKit(38, 0))]);
                AUPreset cq{coin, nullptr}; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &cq, sizeof cq);
                check("loading another sound (COIN) keeps the drum choices", P(kcKitSound + 2) == cs, [NSString stringWithFormat:@"snare %g", P(kcKitSound + 2)]);
                AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &kq, sizeof kq);
                hit(@"builtin"); check("click BUILT-IN SNARE: the snare is built-in again", P(kcKitSound + 2) == 0, [NSString stringWithFormat:@"snare %g", P(kcKitSound + 2)]);
                pc = padC(0); click(pc.x, pc.y, 1); sc = sndC(choiceOf("JUNGLE KICK")); click(sc.x, sc.y, 1);
                pc = padC(11); click(pc.x, pc.y, 1); sc = sndC(choiceOf("TAMBOURINE")); click(sc.x, sc.y, 1);
                check("swap the KICK to JUNGLE KICK and the CRASH to TAMBOURINE", P(kcKitSound) == choiceOf("JUNGLE KICK") && P(kcKitSound + 11) == choiceOf("TAMBOURINE") && swapped() == 2, [NSString stringWithFormat:@"%d swapped", swapped()]);
                settle(); shot(v, [pre stringByAppendingString:@"-drums-two-swapped.png"]);
                S(kcScene, 1); settle(); shot(v, [pre stringByAppendingString:@"-drums-fireside.png"]); S(kcScene, 2); settle(); shot(v, [pre stringByAppendingString:@"-drums-old-map.png"]); S(kcScene, 0);
                hit(@"allbuiltin"); check("click EVERY DRUM BUILT-IN: all 12 built-in", swapped() == 0, [NSString stringWithFormat:@"%d swapped", swapped()]);
                hit(@"kit"); check("click the KIT switch: the drum kit goes off", P(kcKit) == 0); hit(@"kit"); check("and on again", P(kcKit) == 1);
                float outs = P(kcKitOuts); hit(@"outs"); check("click the DRUM OUTS switch: it flips", P(kcKitOuts) != outs); S(kcKitOuts, outs);
                hit(@"door:side"); check("click SOUNDS + KNOBS beside BACK: the knobs screen", ivar0("_menu") == 1 && ivar0("_hands") == 0, [NSString stringWithFormat:@"menu %d hands %d", ivar0("_menu"), ivar0("_hands")]);
                hit(@"door:side"); check("and DRUMS beside BACK there: the DRUMS screen again", ivar0("_menu") == 2);
                hit(@"door:back"); check("BACK TO THE CLOUD from DRUMS: the main screen", ivar0("_menu") == 0);
                // ---------------- YOUR SOUND: a recording dropped on the window plays on the keys, 8-bitified
                {
                    auto pkOf = [](const std::vector<float> &x) { float m = 0; for (float q : x) m = std::max(m, std::fabs(q)); return m; };
                    auto your = [&](AudioUnit w) { ChipYourSoundInfo i{}; UInt32 s2 = sizeof i; AudioUnitGetProperty(w, kChipProperty_YourSoundInfo, kAudioUnitScope_Global, 0, &i, &s2); return i; };
                    auto waitBuilt = [&](AudioUnit w, unsigned after) { std::vector<float> q; for (int k = 0; k < 60; k++) { [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.03]]; render(w, 256, q); if (your(w).version > after) { render(w, 256, q); return true; } } return false; };
                    // a 16-bit mono WAV at 44.1 kHz: a shot-like burst over a low tone, 0.6 s
                    const double RR = 44100; const size_t NF = (size_t)(0.6 * RR); std::vector<int16_t> pcm(NF); uint32_t rs = 4242;
                    for (size_t i = 0; i < NF; i++) { rs = rs * 1664525u + 1013904223u; double x = 0.5 * ((rs >> 8) / 8388608.0 - 1.0) * std::exp(-(double)i / (0.08 * RR)) + 0.25 * std::sin(i * 0.031) * std::exp(-(double)i / (0.3 * RR)); pcm[i] = (int16_t)std::lround(std::max(-1.0, std::min(1.0, x)) * 32767); }
                    NSString *absPre = [[[NSFileManager defaultManager] currentDirectoryPath] stringByAppendingPathComponent:pre];   // a drag carries a full path (a relative one never reaches a pasteboard)
                    NSString *wavPath = [absPre stringByAppendingString:@"-drop-test.wav"];
                    { FILE *f = fopen(wavPath.UTF8String, "wb"); uint32_t dl = (uint32_t)(NF * 2), rl = 36 + dl, sr = 44100, br = 88200; uint16_t one = 1, ba = 2, bits = 16; uint32_t fl = 16;
                      fwrite("RIFF", 1, 4, f); fwrite(&rl, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fl, 4, 1, f); fwrite(&one, 2, 1, f); fwrite(&one, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
                      fwrite("data", 1, 4, f); fwrite(&dl, 4, 1, f); fwrite(pcm.data(), 2, NF, f); fclose(f); }
                    std::vector<float> rec(NF); for (size_t i = 0; i < NF; i++) rec[i] = pcm[i] / 32768.0f;
                    NSURL *wavURL = [NSURL fileURLWithPath:wavPath];
                    hit(@"door:your");
                    check("click YOUR SOUND on the main screen: the YOUR SOUND screen", ivar0("_menu") == 3, [NSString stringWithFormat:@"menu %d", ivar0("_menu")]);
                    settle(); auto emptyShot = grab(NSMakeRect(0, 200, 1386, 574)); shot(v, [pre stringByAppendingString:@"-your-empty.png"]);
                    // the words on it: 13 pt or more, inside the window, none on another, every button's word inside its button
                    Sweep e1 = sweepWords(0, "YOUR SOUND, empty", true); int nw = e1.words; CGFloat sm = e1.smallest;
                    check("YOUR SOUND, empty: every word 13 pt or more, inside the window, none overlapping", e1.bad == 0 && nw >= 6, NM(@"%d words, smallest %.1f pt; %d bad %s", nw, sm, e1.bad, e1.first.c_str()));
                    // control: the same sweep, with the window planting a 10 pt word, two words on each other and one too long for its box
                    { Sweep pc = sweepWords(9, "planted", true);
                      check("control: the sweep flags the planted words (10 pt, on each other, too long for its box)", pc.small >= 1 && pc.over >= 1 && pc.cut >= 1,
                            NM(@"%d small, %d on another, %d too long; first %s", pc.small, pc.over, pc.cut, pc.first.c_str()));
                      Sweep after = sweepWords(0, "YOUR SOUND, after the plant", true); check("and the plant is gone the next time it is drawn", after.bad == 0 && after.words == nw, NM(@"%d words, %d bad", after.words, after.bad)); }
                    // a fake drag: a pasteboard holding the WAV, as Finder hands it over
                    NSPasteboard *pb = [NSPasteboard pasteboardWithUniqueName]; [pb clearContents]; [pb writeObjects:@[wavURL]];
                    NSPasteboard *pbTxt = [NSPasteboard pasteboardWithUniqueName]; [pbTxt clearContents]; [pbTxt writeObjects:@[[NSURL fileURLWithPath:[absPre stringByAppendingString:@"-notes.txt"]]]];
                    check("the test's drags really carry their files", [pb.types containsObject:NSPasteboardTypeFileURL] && [pbTxt.types containsObject:NSPasteboardTypeFileURL]);
                    ChipFakeDrag *fd = [ChipFakeDrag new]; fd.draggingPasteboard = pb; ChipFakeDrag *ft = [ChipFakeDrag new]; ft.draggingPasteboard = pbTxt;
                    NSDragOperation op = [(id)v draggingEntered:(id<NSDraggingInfo>)fd];
                    check("drag a WAV over the window: it offers to take it, and says so", op == NSDragOperationCopy && ivar0("_dropHover") == 1, [NSString stringWithFormat:@"operation %lu, hover %d", (unsigned long)op, ivar0("_dropHover")]);
                    shot(v, [pre stringByAppendingString:@"-your-drop-hover.png"]);
                    { Sweep eh = sweepWords(0, "drop overlay", false); check("the drop overlay's words: 13 pt or more, inside the window, none overlapping", eh.bad == 0 && eh.words >= 2, NM(@"%d words, smallest %.1f pt; %d bad %s", eh.words, eh.smallest, eh.bad, eh.first.c_str())); }
                    [(id)v draggingExited:(id<NSDraggingInfo>)fd];
                    NSDragOperation opT = [(id)v draggingEntered:(id<NSDraggingInfo>)ft]; [(id)v draggingExited:(id<NSDraggingInfo>)ft];
                    check("control: a text file dragged over is refused", opT == NSDragOperationNone && ivar0("_dropHover") == 0, [NSString stringWithFormat:@"operation %lu", (unsigned long)opT]);
                    unsigned v0 = your(u).version; S(kcDropNoise, 50); S(kcDropRate, 11025); S(kcDropMetal, 0);
                    BOOL took = [(id)v performDragOperation:(id<NSDraggingInfo>)fd];
                    bool built = waitBuilt(u, v0); ChipYourSoundInfo yi = your(u);
                    check("drop it: taken, the keys switch to it, the plugin builds it", took && P(kcDrop) == 1 && built && yi.frames == NF && std::fabs(yi.rate - 44100) < 0.5f && ivar0("_menu") == 3,
                          [NSString stringWithFormat:@"taken %d, keys %g, %u frames at %.0f, name %s", took, P(kcDrop), yi.frames, yi.rate, yi.name]);
                    check("and it is named after the file", !strcmp(yi.name, wavPath.lastPathComponent.stringByDeletingPathExtension.UTF8String), @(yi.name));
                    // the keys: C4 through the plugin = the offline engine given the same recording (bitify.hpp yourSound)
                    auto heardYour = [&](AudioUnit w, int key) { AudioUnitReset(w, kAudioUnitScope_Global, 0); std::vector<float> q; MusicDeviceMIDIEvent(w, 0x90, key, 100, 0); for (int k = 0; k < 64; k++) render(w, 512, q); MusicDeviceMIDIEvent(w, 0x80, key, 0, 0); return q; };
                    auto offYour = [&](int key) { chip::Engine y; y.prepare(48000); for (int i = 0; i < kcNumParams; i++) y.p.v[i] = P(i);
                        std::vector<float> b = chip::yourSound(rec, RR, 48000, chip::yourSettings(y.p.v)); y.setYourSound(b.data(), b.size()); y.noteOn(key, 100);
                        std::vector<float> q(64 * 512); for (auto &x : q) { double L = y.process(); x = (float)(0.5 * (L + y.lastR)); } return q; };
                    auto hc4 = heardYour(u, 60);
                    check("C4 plays YOUR SOUND through the plugin = the offline engine (within a millionth)", diff(hc4, offYour(60)) < 1e-6 && pkOf(hc4) > 0.03f, [NSString stringWithFormat:@"largest difference %g, peak %.3f", diff(hc4, offYour(60)), pkOf(hc4)]);
                    S(kcDrop, 0); auto chipC4 = heardYour(u, 60); S(kcDrop, 1);
                    check("control: with THE KEYS PLAY IT off, C4 is the chip's note, not YOUR SOUND", diff(hc4, chipC4) > 0.01 && pkOf(chipC4) > 0.01f, [NSString stringWithFormat:@"difference %g", diff(hc4, chipC4)]);
                    auto hc5 = heardYour(u, 72);
                    check("C5 plays it an octave up through the plugin = the offline engine", diff(hc5, offYour(72)) < 1e-6 && diff(hc5, hc4) > 0.01, [NSString stringWithFormat:@"largest difference %g", diff(hc5, offYour(72))]);
                    unsigned v1 = your(u).version; S(kcDropNoise, 90); bool rebuilt = waitBuilt(u, v1); auto hn = heardYour(u, 60);
                    check("move CHIP NOISE to 90: it is rebuilt and sounds different", rebuilt && diff(hn, hc4) > 0.01 && diff(hn, offYour(60)) < 1e-6, [NSString stringWithFormat:@"rebuilt %d, difference from before %g, from offline %g", rebuilt, diff(hn, hc4), diff(hn, offYour(60))]);
                    unsigned v2 = your(u).version; S(kcDropNoise, 50); waitBuilt(u, v2);
                    // saved with the project: a new copy given the saved state plays the same
                    CFPropertyListRef st = nullptr; UInt32 ssz = sizeof st; AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, &ssz);
                    AudioUnit u2 = open(c, 48000, 1); AudioUnitSetProperty(u2, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st, sizeof st); if (st) CFRelease(st);
                    waitBuilt(u2, 0); AudioUnitParameterValue d2 = 0; AudioUnitGetParameter(u2, kcDrop, kAudioUnitScope_Global, 0, &d2);
                    auto h2 = heardYour(u2, 60), h1 = heardYour(u, 60);
                    check("a saved project brings YOUR SOUND back: a new copy plays it the same", d2 == 1 && your(u2).frames == NF && diff(h2, h1) < 1e-6, [NSString stringWithFormat:@"keys %g, %u frames, largest difference %g", d2, your(u2).frames, diff(h2, h1)]);
                    AudioUnit u3 = open(c, 48000, 1); AudioUnitSetParameter(u3, kcDrop, kAudioUnitScope_Global, 0, 1, 0); auto h3 = heardYour(u3, 60);
                    check("control: a copy with the keys switched to YOUR SOUND but nothing dropped plays the chip", diff(h3, h1) > 0.01 && pkOf(h3) > 0.01f, [NSString stringWithFormat:@"difference %g", diff(h3, h1)]);
                    AudioComponentInstanceDispose(u2); AudioComponentInstanceDispose(u3);
                    // the screen with it loaded
                    settle(); [v setNeedsDisplay:YES]; auto loadedShot = grab(NSMakeRect(0, 200, 1386, 574)); shot(v, [pre stringByAppendingString:@"-your-loaded.png"]);
                    check("the screen draws it (both waves, its name)", differ(emptyShot, loadedShot) > 20000, [NSString stringWithFormat:@"%zu pixels differ from empty", differ(emptyShot, loadedShot)]);
                    { Sweep e2 = sweepWords(0, "YOUR SOUND, loaded", true); check("YOUR SOUND, loaded: every word 13 pt or more, inside the window, none overlapping", e2.bad == 0 && e2.words >= 12, NM(@"%d words, smallest %.1f pt; %d bad %s", e2.words, e2.smallest, e2.bad, e2.first.c_str())); }
                    hit(NM(@"toggle:%d", kcDrop)); check("click THE KEYS PLAY IT: off", P(kcDrop) == 0); hit(NM(@"toggle:%d", kcDrop)); check("and on again", P(kcDrop) == 1);
                    float mt = P(kcDropMetal); hit(NM(@"toggle:%d", kcDropMetal)); check("click METAL BUZZ: it flips", P(kcDropMetal) != mt); S(kcDropMetal, mt);
                    along(NM(@"bar:%d", kcDropNoise), 0.25); check("click a quarter along CHIP NOISE: 25%", std::fabs(P(kcDropNoise) - 25) < 1, [NSString stringWithFormat:@"%g", P(kcDropNoise)]);
                    along(NM(@"bar:%d", kcDropRate), 0.75); check("click three quarters along STEP RATE: 12500 Hz", std::fabs(P(kcDropRate) - 12500) < 150, [NSString stringWithFormat:@"%g", P(kcDropRate)]);
                    S(kcDropNoise, 50); S(kcDropRate, 11025);
                    hit(@"door:back"); settle(); shot(v, [pre stringByAppendingString:@"-main-your-sound.png"]);
                    check("BACK: the main screen, which says the keys play YOUR SOUND", ivar0("_menu") == 0);
                    hit(@"door:your"); unsigned v3 = your(u).version; hit(@"forget"); waitBuilt(u, v3);
                    check("FORGET IT: the sound is gone and the keys play the chip again", your(u).frames == 0 && P(kcDrop) == 0, [NSString stringWithFormat:@"%u frames, keys %g", your(u).frames, P(kcDrop)]);
                    hit(@"door:back"); check("BACK TO THE CLOUD from YOUR SOUND", ivar0("_menu") == 0);
                }
                hit(@"door:knobs");                                                    // on to the knobs screen for the checks below
            }
            [v setValue:@0 forKey:@"_hands"]; S(kcCrunch, 1); [v setNeedsDisplay:YES];      // the checks below are for the sounds and knobs screen
            settle();
        }
        pr.presetNumber = 0; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
        shot(v, [pre stringByAppendingString:@"-square-lead.png"]);
        auto preset = [&]() { AUPreset q{-1, nullptr}; UInt32 s2 = sizeof q; AudioUnitGetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &q, &s2); if (q.presetName) CFRelease(q.presetName); return (int)q.presetNumber; };
        // the sounds: song layers in 150 x 22 cells from (18, 240), the page's sounds from (18, 338) (a press at x 60 / 210 / 360,
        // 10 into a row, is the first / second / third column); everything else is pressed by name (rectFor:)
        AudioUnitReset(u, kAudioUnitScope_Global, 0); { std::vector<float> q; render(u, 512, q); }
        click(20 + 150 + 40, 338 + 10, 1);                       // first SOUND EFFECT cell = COIN
        check("click COIN in the sounds grid loads COIN", preset() == coin, [NSString stringWithFormat:@"sound %d", preset()]);
        { std::vector<float> q; for (int k = 0; k < 20; k++) render(u, 512, q); float pk = 0; for (float x : q) pk = std::max(pk, std::fabs(x)); check("and plays it (the click sends its key)", pk > 0.03f, [NSString stringWithFormat:@"peak %.3f", pk]); }
        shot(v, [pre stringByAppendingString:@"-coin.png"]);
        hit(@"audition");                                        // CLICK A SOUND TO HEAR IT -> off
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.6]];
        { std::vector<float> q; for (int k = 0; k < 400; k++) render(u, 512, q); q.clear(); click(20 + 40, 338 + 10, 1); for (int k = 0; k < 20; k++) render(u, 512, q); float pk = 0; for (float x : q) pk = std::max(pk, std::fabs(x));
          check("control: with CLICK TO HEAR off, clicking a sound loads it silently", preset() == 0 && pk < 0.001f, [NSString stringWithFormat:@"sound %d, peak %.4f", preset(), pk]); }
        hit(NM(@"seg:%d:3", kcWave)); check("click NOISE in the WAVE row", P(kcWave) == 3, [NSString stringWithFormat:@"wave %g", P(kcWave)]);
        hit(NM(@"seg:%d:0", kcWave)); check("click PULSE", P(kcWave) == 0);
        hit(NM(@"seg:%d:1", kcDuty)); check("click 25% in PULSE WIDTH", P(kcDuty) == 1, [NSString stringWithFormat:@"width %g", P(kcDuty)]);
        const NSRect sus = spot(NM(@"bar:%d", kcSustain)); const CGFloat sy = NSMidY(sus), sx = sus.origin.x, sw = sus.size.width;   // SUSTAIN's bar
        [v mouseDown:ev(NSEventTypeLeftMouseDown, sx + sw * 0.25, sy, 1)]; check("press a quarter of the way along SUSTAIN: 25%", std::fabs(P(kcSustain) - 25) < 1, [NSString stringWithFormat:@"%g", P(kcSustain)]);
        [v mouseDragged:ev(NSEventTypeLeftMouseDragged, sx + sw * 0.75, sy, 1)]; [v mouseUp:ev(NSEventTypeLeftMouseUp, sx + sw * 0.75, sy, 1)];
        check("drag to three quarters: 75%", std::fabs(P(kcSustain) - 75) < 1, [NSString stringWithFormat:@"%g", P(kcSustain)]);
        click(sx + sw * 0.5, sy, 2); check("double-click SUSTAIN goes back to its default 70", P(kcSustain) == 70);
        float a0 = P(kcArp); hit(NM(@"step+:%d", kcArp)); check("click the ARP pattern's right arrow: the next pattern", P(kcArp) == a0 + 1, [NSString stringWithFormat:@"%g -> %g", a0, P(kcArp)]);
        hit(NM(@"step-:%d", kcArp)); hit(NM(@"step-:%d", kcArp)); check("left arrow twice from there wraps round to the last pattern", P(kcArp) == (a0 == 0 ? kNumArps - 1 : a0 - 1), [NSString stringWithFormat:@"%g", P(kcArp)]);
        float l0 = P(kcArpLoop); hit(NM(@"toggle:%d", kcArpLoop)); check("click the LOOP switch toggles it", P(kcArpLoop) != l0);
        float before[kcNumParams]; for (int k = 0; k < kcNumParams; k++) before[k] = P(k); int p0 = preset();
        click(400, 30, 1); click(484, 330, 1); click(1380, 570, 1); click(700, 226, 1); click(900, 120, 1);
        same = preset() == p0; for (int k = 0; k < kcNumParams; k++) same &= before[k] == P(k);
        check("control: clicks on empty panel, a section name and the scene change nothing", same);
        // ---- MATCH BPM: its stepper, and the arp taking its speed from the host's tempo
        hit(NM(@"step+:%d", kcArpSync)); check("click MATCH BPM's right arrow: FREE becomes 1/8", P(kcArpSync) == 1, [NSString stringWithFormat:@"%g", P(kcArpSync)]);
        {
            static double hostBpm = 90;
            HostCallbackInfo hc{}; hc.beatAndTempoProc = [](void *, Float64 *beat, Float64 *tempo) -> OSStatus { if (beat) *beat = 0; if (tempo) *tempo = hostBpm; return noErr; };
            bool set = AudioUnitSetProperty(u, kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, 0, &hc, sizeof hc) == noErr;
            auto firstStep = [&](int sync) {            // a square, the FANFARE arp once through, top C held: when does the pitch first change?
                pr.presetNumber = 0; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
                S(kcVibDepth, 0); S(kcArp, 8); S(kcArpLoop, 0); S(kcArpSpeed, 20); S(kcArpSync, (float)sync); S(kcSustain, 100);
                AudioUnitReset(u, kAudioUnitScope_Global, 0); std::vector<float> x; MusicDeviceMIDIEvent(u, 0x90, 84, 110, 0);
                for (int k = 0; k < 60; k++) render(u, 500, x); MusicDeviceMIDIEvent(u, 0x80, 84, 0, 0); for (int k = 0; k < 20; k++) render(u, 500, x);
                std::vector<double> z; for (size_t i = 100; i < x.size(); i++) if (x[i - 1] < 0 && x[i] >= 0) z.push_back(i - 1 + (-x[i - 1]) / (x[i] - x[i - 1]));
                for (size_t k = 2; k < z.size(); k++) if (std::fabs((z[k] - z[k - 1]) - (z[1] - z[0])) > 0.04 * (z[1] - z[0])) return z[k - 1] / 48000.0;
                return -1.0; };
            hostBpm = 90; double a = firstStep(3); hostBpm = 150; double b = firstStep(3); double c = firstStep(0);
            check("the host says 90 BPM, MATCH BPM 1/16: the arp steps after a sixth of a second", set && std::fabs(a - 1.0 / 6) < 0.003, [NSString stringWithFormat:@"%.4f s", a]);
            check("the host says 150: a tenth of a second", std::fabs(b - 0.1) < 0.003, [NSString stringWithFormat:@"%.4f s", b]);
            check("control: on FREE the host's tempo is ignored (20 a second)", c > 0.045 && c < 0.07, [NSString stringWithFormat:@"%.4f s", c]);
            pr.presetNumber = 0; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr); AudioUnitReset(u, kAudioUnitScope_Global, 0);
        }
        // ---- the song layers
        int melody = -1, kitp = -1, chords = -1; for (int i = 0; i < kNumChipPresets; i++) { if (!strcmp(kChipPresets[i].name, "MELODY")) melody = i; if (!strcmp(kChipPresets[i].name, "DRUM KIT")) kitp = i; if (!strcmp(kChipPresets[i].name, "CHORDS")) chords = i; }
        click(20 + 40, 240 + 10, 1); check("click MELODY, the first song layer", preset() == melody && P(kcMono) == 1, [NSString stringWithFormat:@"sound %d", preset()]);
        click(20 + 300 + 40, 240 + 22 + 10, 1); check("click DRUM KIT, the last song layer: the kit switch is on", preset() == kitp && P(kcKit) == 1, [NSString stringWithFormat:@"sound %d, kit %g", preset(), P(kcKit)]);
        shot(v, [pre stringByAppendingString:@"-drum-kit.png"]);
        click(20 + 40, 338 + 10, 1); check("loading an instrument after it turns the kit off again", P(kcKit) == 0);
        click(20 + 40, 240 + 22 + 10, 1); check("click CHORDS: the arp is HELD KEYS", preset() == chords && P(kcArp) == kArpHeld, [NSString stringWithFormat:@"sound %d, arp %g", preset(), P(kcArp)]);
        shot(v, [pre stringByAppendingString:@"-chords.png"]);
        click(20 + 40, 338 + 10, 1);
        // ---- the five pages of sounds: PAGE buttons 81 wide from x 62, at y 301
        auto named = [&](const char *n) { int q = preset(); return q >= 0 && !strcmp(kChipPresets[q].name, n); };
        hit(@"page:1"); click(20 + 40, 338 + 10, 1); check("click CASTLE MUSIC, then the first lead: WHIP LEAD", named("WHIP LEAD"), [NSString stringWithFormat:@"sound %d", preset()]);
        click(20 + 150 + 40, 338 + 10, 1); check("the first of the keys and chords: CRYPT ORGAN", named("CRYPT ORGAN"), [NSString stringWithFormat:@"sound %d", preset()]);
        click(20 + 300 + 40, 338 + 10, 1); check("the first of the bass and drums: PICKED BASS", named("PICKED BASS"), [NSString stringWithFormat:@"sound %d", preset()]);
        shot(v, [pre stringByAppendingString:@"-castle-music.png"]);
        hit(@"page:2"); click(20 + 40, 338 + 10, 1); check("click CASTLE SOUNDS, then the first cell: WHIP CRACK", named("WHIP CRACK"), [NSString stringWithFormat:@"sound %d", preset()]);
        shot(v, [pre stringByAppendingString:@"-castle-sounds.png"]);
        click(20 + 40, 240 + 10, 1); check("the song layers are on that page too (MELODY)", named("MELODY"));
        hit(@"page:4"); click(20 + 40, 338 + 10, 1); check("click GAME BOY, then the first lead: POCKET LEAD (wave 5)", named("POCKET LEAD") && P(kcWave) == 5, [NSString stringWithFormat:@"sound %d", preset()]);
        click(20 + 300 + 40, 338 + 10, 1); check("its first bass and drum: WAVE BASS", named("WAVE BASS"));
        shot(v, [pre stringByAppendingString:@"-game-boy.png"]);
        hit(@"page:3"); click(20 + 40, 338 + 10, 1); check("click GENESIS, then the first lead: FM BRASS (wave 4)", named("FM BRASS") && P(kcWave) == 4, [NSString stringWithFormat:@"sound %d", preset()]);
        click(20 + 150 + 40, 338 + 10, 1); check("its first keys: E PIANO", named("E PIANO"));
        shot(v, [pre stringByAppendingString:@"-genesis.png"]);
        hit(@"page:5"); click(20 + 40, 338 + 10, 1); check("click JUNGLE, then the first lead: PAN PIPES", named("PAN PIPES"), [NSString stringWithFormat:@"sound %d", preset()]);
        click(20 + 150 + 40, 338 + 10, 1); check("its first pad or key: WOOD MARIMBA, with SPREAD on", named("WOOD MARIMBA") && P(kcSpread) == 25, [NSString stringWithFormat:@"spread %g", P(kcSpread)]);
        click(20 + 150 + 40, 338 + 10 + 2 * 22, 1); check("two down: TEMPLE PAD, SHIMMER 55", named("TEMPLE PAD") && P(kcShimmer) == 55, [NSString stringWithFormat:@"shimmer %g", P(kcShimmer)]);
        click(20 + 300 + 40, 338 + 10, 1); check("its first bass and drum: HOP BASS", named("HOP BASS"));
        shot(v, [pre stringByAppendingString:@"-jungle.png"]);
        hit(@"page:0"); click(20 + 40, 338 + 10, 1); check("control: back on ADVENTURE the same cell is SQUARE LEAD", named("SQUARE LEAD"), [NSString stringWithFormat:@"sound %d", preset()]);
        { int seen = 0; for (int i = 0; i < kNumChipPresets; i++) seen += (kChipPresets[i].group >= 0 && kChipPresets[i].group <= cgJungleLow) || (kChipPresets[i].group >= cgLeadLead && kChipPresets[i].group <= cgLeadPads); check("every sound belongs to a page (the FROST LEAD ones to the desk's)", seen == kNumChipPresets, [NSString stringWithFormat:@"%d of %d", seen, kNumChipPresets]); }
        // ---- the scene: its own control, kept when a sound is loaded, and the land moves with the sound
        hit(NM(@"seg:%d:1", kcScene)); check("click FIRESIDE in the SCENE row", P(kcScene) == 1, [NSString stringWithFormat:@"scene %g", P(kcScene)]);
        click(20 + 40, 338 + 10 + 22, 1); check("loading a sound keeps the scene", P(kcScene) == 1 && preset() == 1, [NSString stringWithFormat:@"scene %g, sound %d", P(kcScene), preset()]);
        auto band = [&]() {                                 // the scene band as pixels (1x)
            NSBitmapImageRep *rep = frost::hostcheck::cachedSnapshot(v, [v rectFor:@"picture"]);
            return [NSData dataWithBytes:rep.bitmapData length:rep.bytesPerRow * rep.pixelsHigh];
        };
        auto differ = [](NSData *a, NSData *b) { const uint8_t *p = (const uint8_t *)a.bytes, *q = (const uint8_t *)b.bytes; long n = 0; for (NSUInteger i = 0; i < std::min(a.length, b.length); i += 4) n += p[i] != q[i] || p[i + 1] != q[i + 1] || p[i + 2] != q[i + 2]; return n; };
        auto tick = [&]() { [v performSelector:@selector(tick)]; };
        auto run = [&](int ticks, int note) {              // sound for that many rows of ground (12 a second), a key held if note >= 0
            if (note >= 0) MusicDeviceMIDIEvent(u, 0x90, note, 110, 0);
            for (int t = 0; t < ticks; t++) { std::vector<float> q; for (int k = 0; k < 8; k++) render(u, 500, q); tick(); }
            if (note >= 0) MusicDeviceMIDIEvent(u, 0x80, note, 0, 0);
        };
        S(kcScene, 0);        // meadow; click-to-hear back on is not needed, leave sounds silent
        AudioUnitReset(u, kAudioUnitScope_Global, 0); run(40, -1); NSData *quiet = band();
        run(4, -1); NSData *quiet2 = band();
        run(20, 60); NSData *loud = band();
        long moved = differ(quiet, loud), still = differ(quiet, quiet2);
        check("a held note reshapes the land (pixels changed in the scene)", moved > 20000, [NSString stringWithFormat:@"%ld pixels", moved]);
        check("control: in silence only clouds, birds and smoke move", still < moved / 8, [NSString stringWithFormat:@"%ld pixels", still]);
        std::vector<float> q0; for (int k = 0; k < 400; k++) render(u, 500, q0);
        for (int t = 0; t < 20; t++) tick();                // the host stops asking for sound: the count stands still
        check("when the host stops asking for sound the land settles back", differ(quiet, band()) < moved / 8, [NSString stringWithFormat:@"%ld pixels", differ(quiet, band())]);
        // ---- the chips: the SOUND CHIP row is the Wave control seen as four chips, sized to their names (NES 0-34, GENESIS
        // 34-84, GAME BOY 84-140, 3D 140-172)
        hit(@"chip:1"); check("click GENESIS in the SOUND CHIP row: wave 4", P(kcWave) == 4, [NSString stringWithFormat:@"wave %g", P(kcWave)]);
        hit(@"chip:2"); check("click GAME BOY: wave 5", P(kcWave) == 5);
        hit(@"chip:0"); check("click NES: back to the pulse", P(kcWave) == 0);
        S(kcWave, 2); hit(@"chip:0"); check("control: NES clicked while already on the saw keeps the saw", P(kcWave) == 2);
        float al0 = P(kcFmAlgo); hit(NM(@"step+:%d", kcFmAlgo)); check("the HOOK-UP stepper's right arrow: the next algorithm", P(kcFmAlgo) == std::fmod(al0 + 1, 8), [NSString stringWithFormat:@"%g -> %g", al0, P(kcFmAlgo)]);
        float r0 = P(kcFmRatioB); hit(NM(@"step+:%d", kcFmRatioB)); check("OP 2 PITCH's right arrow: the next ratio", P(kcFmRatioB) == r0 + 1, [NSString stringWithFormat:@"%g -> %g", r0, P(kcFmRatioB)]);
        hit(NM(@"seg:%d:6", kcFmFeedback)); check("click 6 in the FEEDBACK row", P(kcFmFeedback) == 6, [NSString stringWithFormat:@"%g", P(kcFmFeedback)]);
        S(kcWave, 4); shot(v, [pre stringByAppendingString:@"-fm-controls.png"]);
        // ---- drawing your own wave: drag across the box; it becomes YOUR OWN, the chip becomes GAME BOY, and the sound follows
        const NSRect dbox = spot(@"drawbox"); const CGFloat dx0 = dbox.origin.x, dyTop = dbox.origin.y;      // the box: 32 columns 8 wide, 16 levels 4 high
        S(kcWave, 0); S(kcWaveShape, 0);
        ChipUserWave w0; UInt32 wsz = sizeof w0; AudioUnitGetProperty(u, kChipProperty_UserWave, kAudioUnitScope_Global, 0, &w0, &wsz);
        [v mouseDown:ev(NSEventTypeLeftMouseDown, dx0 + 4, dyTop + 2, 1)];
        for (int k = 1; k <= 15; k++) [v mouseDragged:ev(NSEventTypeLeftMouseDragged, dx0 + 4 + k * 8, dyTop + 2, 1)];       // the first half at the top
        [v mouseDragged:ev(NSEventTypeLeftMouseDragged, dx0 + 4 + 16 * 8, dyTop + 62, 1)];
        [v mouseDragged:ev(NSEventTypeLeftMouseDragged, dx0 + 4 + 31 * 8, dyTop + 62, 1)];                                  // a fast jump: the skipped columns fill in
        [v mouseUp:ev(NSEventTypeLeftMouseUp, dx0 + 4 + 31 * 8, dyTop + 62, 1)];
        ChipUserWave w1; wsz = sizeof w1; AudioUnitGetProperty(u, kChipProperty_UserWave, kAudioUnitScope_Global, 0, &w1, &wsz);
        bool square = true; for (int k = 0; k < 32; k++) square &= w1.v[k] == (k < 16 ? 15 : 0);
        NSMutableString *got = [NSMutableString string]; for (int k = 0; k < 32; k++) [got appendFormat:@"%x", w1.v[k]];
        check("drag a square across the wave box: the wave you drew is that square", square, got);
        check("and drawing switched the chip to GAME BOY and the shape to YOUR OWN", P(kcWave) == 5 && P(kcWaveShape) == kChipWaveOwn, [NSString stringWithFormat:@"wave %g shape %g", P(kcWave), P(kcWaveShape)]);
        { auto through = [&]() { AudioUnitReset(u, kAudioUnitScope_Global, 0); std::vector<float> L; MusicDeviceMIDIEvent(u, 0x90, 57, 110, 0); for (int k = 0; k < 100; k++) render(u, 480, L); MusicDeviceMIDIEvent(u, 0x80, 57, 0, 0); for (int k = 0; k < 20; k++) render(u, 480, L); return L; };
          auto mine = through(); S(kcWaveShape, 4); auto sq = through(); S(kcWaveShape, 0); auto sine = through(); S(kcWaveShape, kChipWaveOwn);
          double d1 = 0, d2 = 0; for (size_t i = 0; i < mine.size(); i++) { d1 = std::max(d1, (double)std::fabs(mine[i] - sq[i])); d2 = std::max(d2, (double)std::fabs(mine[i] - sine[i])); }
          check("it sounds exactly like the built-in SQUARE", d1 < 1e-6, [NSString stringWithFormat:@"largest difference %g", d1]);
          check("control: and not like the soft sine it started as", d2 > 0.02, [NSString stringWithFormat:@"largest difference %g", d2]); }
        shot(v, [pre stringByAppendingString:@"-your-own-wave.png"]);
        { CFPropertyListRef st2 = nullptr; UInt32 s2 = sizeof st2; AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st2, &s2);
          AudioUnit u2 = open(c, 48000, 1); ChipUserWave fresh; UInt32 fz = sizeof fresh; AudioUnitGetProperty(u2, kChipProperty_UserWave, kAudioUnitScope_Global, 0, &fresh, &fz);
          bool freshSine = true; { unsigned char si[32]; chipWaveShape(0, si); freshSine = !memcmp(si, fresh.v, 32); }
          AudioUnitSetProperty(u2, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st2, sizeof st2); CFRelease(st2);
          ChipUserWave back; fz = sizeof back; AudioUnitGetProperty(u2, kChipProperty_UserWave, kAudioUnitScope_Global, 0, &back, &fz);
          check("a saved project brings the drawn wave back in a new copy of the plugin", !memcmp(back.v, w1.v, 32), @"");
          check("control: a new copy that loads nothing starts on the soft sine, not the square", freshSine && memcmp(fresh.v, w1.v, 32), @"");
          AudioComponentInstanceDispose(u2); }
        // ---- the 3D VIEW stepper: five views, kept when a sound is loaded
        S(kcView, 0); hit(NM(@"step+:%d", kcView)); check("the 3D VIEW stepper's right arrow: TUNNEL RIDE", P(kcView) == 1, [NSString stringWithFormat:@"%g", P(kcView)]);
        click(20 + 40, 338 + 10, 1); check("loading a sound keeps the view", P(kcView) == 1);
        { S(kcScene, 0); S(kcView, 0); AudioUnitReset(u, kAudioUnitScope_Global, 0);
          auto tickV = [&]() { [v performSelector:@selector(tick)]; };
          auto runV = [&](int ticks, int note) { if (note >= 0) MusicDeviceMIDIEvent(u, 0x90, note, 110, 0); for (int t = 0; t < ticks; t++) { std::vector<float> q; for (int k = 0; k < 8; k++) render(u, 500, q); tickV(); } if (note >= 0) MusicDeviceMIDIEvent(u, 0x80, note, 0, 0); };
          auto bandV = [&]() { NSBitmapImageRep *rep = frost::hostcheck::cachedSnapshot(v, [v rectFor:@"picture"]); return [NSData dataWithBytes:rep.bitmapData length:rep.bytesPerRow * rep.pixelsHigh]; };
          auto differV = [](NSData *a, NSData *b) { const uint8_t *p = (const uint8_t *)a.bytes, *q = (const uint8_t *)b.bytes; long n = 0; for (NSUInteger i = 0; i < std::min(a.length, b.length); i += 4) n += p[i] != q[i] || p[i + 1] != q[i + 1] || p[i + 2] != q[i + 2]; return n; };
          runV(30, 60); NSData *views[5]; for (int vw = 0; vw < 5; vw++) { S(kcView, vw); views[vw] = bandV(); }
          long least = 1L << 40; for (int a2 = 0; a2 < 5; a2++) for (int b2 = a2 + 1; b2 < 5; b2++) least = std::min(least, differV(views[a2], views[b2]));
          check("the five views draw five different pictures of the same sound", least > 20000, [NSString stringWithFormat:@"the two most alike differ in %ld pixels", least]);
          S(kcView, 2); NSData *c1 = bandV(); S(kcView, 2); NSData *c2 = bandV();
          check("control: the same view twice with no new sound is the same picture", differV(c1, c2) == 0, [NSString stringWithFormat:@"%ld pixels", differV(c1, c2)]); }
        S(kcView, 0);

        // ---- 3D HANDS: the right side's other face. Its three stages (272 x 222) found by name (stage:room / land / sculpt)
        {
            auto ivar = [&](const char *n) { return [[v valueForKey:@(n)] intValue]; };
            auto stagePt = [&](int col, CGFloat fx, CGFloat fy) { NSRect q = spot(col == 0 ? @"stage:room" : col == 1 ? @"stage:land" : @"stage:sculpt"); return NSMakePoint(q.origin.x + fx * q.size.width, q.origin.y + fy * q.size.height); };
            auto drag = [&](NSPoint a, NSPoint b2, int steps) {
                [v mouseDown:ev(NSEventTypeLeftMouseDown, a.x, a.y, 1)];
                for (int k = 1; k <= steps; k++) [v mouseDragged:ev(NSEventTypeLeftMouseDragged, a.x + (b2.x - a.x) * k / steps, a.y + (b2.y - a.y) * k / steps, 1)];
                [v mouseUp:ev(NSEventTypeLeftMouseUp, b2.x, b2.y, 1)];
            };
            pr.presetNumber = 0; AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
            S(kcScene, 0); S(kcView, 0);
            check("control: the window starts on the knobs", ivar("_hands") == 0);
            hit(@"chip:3"); check("click 3D in the SOUND CHIP row: wave 6 (WAVE LAND) and the 3D HANDS face", P(kcWave) == 6 && ivar("_hands") == 1, [NSString stringWithFormat:@"wave %g, hands %d", P(kcWave), ivar("_hands")]);
            hit(@"mode:0"); check("click KNOBS at the bottom left: back to the knobs, the wave kept", ivar("_hands") == 0 && P(kcWave) == 6);
            hit(@"mode:1"); check("click 3D HANDS: the 3D face again", ivar("_hands") == 1);
            // ROOM: drag the ball round your head
            S(kcRoomX, 0); S(kcRoomFront, 50); S(kcRoomHeight, 0);
            float lx0 = P(kcLandPlace), ly0 = P(kcLandTilt);
            drag(stagePt(0, 0.5, 0.45), stagePt(0, 0.92, 0.45), 8);
            check("ROOM: drag the ball to the right: LEFT RIGHT goes right", P(kcRoomX) > 40, [NSString stringWithFormat:@"left right %g, front back %g", P(kcRoomX), P(kcRoomFront)]);
            float fr0 = P(kcRoomFront), rightX = P(kcRoomX), rightZ = P(kcRoomFront);
            drag(stagePt(0, 0.92, 0.45), stagePt(0, 0.92, 0.97), 8);
            check("ROOM: drag it down the picture: it comes round behind you (FRONT BACK falls)", P(kcRoomFront) < fr0 - 30, [NSString stringWithFormat:@"%g -> %g", fr0, P(kcRoomFront)]);
            check("control: dragging in the room moved nothing on the land", P(kcLandPlace) == lx0 && P(kcLandTilt) == ly0);
            {   // the ears, through a stereo copy of the plugin with the room the mouse left
                AudioUnit u3 = open(c, 48000, 2);
                auto ears = [&](float x, float z) {
                    AudioUnitSetParameter(u3, kcRoomX, kAudioUnitScope_Global, 0, x, 0); AudioUnitSetParameter(u3, kcRoomFront, kAudioUnitScope_Global, 0, z, 0);
                    AudioUnitReset(u3, kAudioUnitScope_Global, 0); std::vector<float> L, R; MusicDeviceMIDIEvent(u3, 0x90, 60, 110, 0);
                    for (int k = 0; k < 60; k++) render(u3, 480, L, &R); MusicDeviceMIDIEvent(u3, 0x80, 60, 0, 0);
                    double l = 0, r = 0; for (size_t i = 0; i < L.size(); i++) { l += L[i] * L[i]; r += R[i] * R[i]; } return 10 * std::log10((r + 1e-20) / (l + 1e-20)); };
                double moved = ears(rightX, rightZ), back = ears(P(kcRoomX), P(kcRoomFront)), rest = ears(0, 50);
                check("and where the first drag left it (right of you) the plugin plays it in the right ear", moved > 10, [NSString stringWithFormat:@"right minus left %.1f dB", moved]);
                check("behind and right, far off in the corner: still the right ear, through more of the room", back > 3, [NSString stringWithFormat:@"%.1f dB", back]);
                check("control: put back in the middle, both ears the same", std::fabs(rest) < 0.01, [NSString stringWithFormat:@"%.3f dB", rest]);
                AudioComponentInstanceDispose(u3);
            }
            {   // scroll on the room: height (a real scroll event, placed over the stage)
                NSPoint wp = [v convertPoint:stagePt(0, 0.5, 0.5) toView:nil]; NSPoint sp = [win convertPointToScreen:wp];
                CGEventRef ce = CGEventCreateScrollWheelEvent(nullptr, kCGScrollEventUnitLine, 1, 5);
                CGEventSetLocation(ce, CGPointMake(sp.x, NSMaxY(NSScreen.screens[0].frame) - sp.y));
                NSEvent *se = [NSEvent eventWithCGEvent:ce]; CFRelease(ce); float h0 = P(kcRoomHeight); [v scrollWheel:se];
                check("ROOM: scroll up on it: the ball goes up (HEIGHT)", P(kcRoomHeight) > h0, [NSString stringWithFormat:@"%g -> %g", h0, P(kcRoomHeight)]);
            }
            S(kcRoomX, 60); S(kcRoomFront, -40); S(kcRoomHeight, 20);
            // FAR away the room is the reverb: a far-away ball through the plugin rings after the key is up
            // WAVE LAND: drag up and down to move the path, sideways to tilt it
            S(kcWave, 0); S(kcLandPlace, 50); S(kcLandTilt, 0);
            float rx0 = P(kcRoomX);
            [v mouseDown:ev(NSEventTypeLeftMouseDown, stagePt(1, 0.5, 0.92).x, stagePt(1, 0.5, 0.92).y, 1)];
            float nearPlace = P(kcLandPlace);
            check("WAVE LAND: press near the front: the path jumps to the near (soft) waves and the land plays", nearPlace < 15 && P(kcWave) == 6, [NSString stringWithFormat:@"place %g, wave %g", nearPlace, P(kcWave)]);
            for (int k = 1; k <= 8; k++) [v mouseDragged:ev(NSEventTypeLeftMouseDragged, stagePt(1, 0.5, 0.92).x + k * 8, stagePt(1, 0.5, 0.92).y - k * 15, 1)];
            [v mouseUp:ev(NSEventTypeLeftMouseUp, stagePt(1, 0.5, 0.92).x + 64, stagePt(1, 0.5, 0.92).y - 120, 1)];
            check("drag up the picture: the path goes farther back (PLACE rises)", P(kcLandPlace) > nearPlace + 30, [NSString stringWithFormat:@"%g -> %g", nearPlace, P(kcLandPlace)]);
            check("and sideways: the path tilts (TILT +38)", std::fabs(P(kcLandTilt) - 38.4) < 1, [NSString stringWithFormat:@"tilt %g", P(kcLandTilt)]);
            check("control: the land moved nothing in the room", P(kcRoomX) == rx0);
            S(kcLandPlace, 40); S(kcLandTilt, 30);
            // SCULPT: column C rows under the stage: PLAY IT (y 482), HAND (510), START (538)
            ChipSculpt h0; UInt32 hs = sizeof h0; AudioUnitGetProperty(u, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &h0, &hs);
            hit(@"start:1");
            ChipSculpt h1; hs = sizeof h1; AudioUnitGetProperty(u, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &h1, &hs);
            ChipSculpt spikes; chipSculptStart(1, spikes);
            check("SCULPT: START SPIKES makes the spiky ball and plays the ball (wave 7)", !memcmp(&h1, &spikes, sizeof h1) && P(kcWave) == 7, [NSString stringWithFormat:@"wave %g", P(kcWave)]);
            hit(@"start:0"); ChipSculpt ball; chipSculptStart(0, ball); hs = sizeof h1; AudioUnitGetProperty(u, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &h1, &hs);
            check("START BALL: smooth again", !memcmp(&h1, &ball, sizeof h1));
            hit(@"tool:0"); check("HAND: SHAPE", ivar("_tool") == 0);
            NSPoint bc = stagePt(2, 0, 0); bc.x += 68 * 2; bc.y += 46 * 2;           // the ball's middle; a smooth ball is 50 across in the window... 50 is its radius
            drag(NSMakePoint(bc.x + 50, bc.y), NSMakePoint(bc.x + 72, bc.y), 6);
            hs = sizeof h1; AudioUnitGetProperty(u, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &h1, &hs);
            int pulled = -200, far = -200; for (int i = 0; i < 16; i++) for (int j = 0; j < 32; j++) { if (j <= 1 || j >= 31) pulled = std::max(pulled, (int)h1.h[i][j]); if (j >= 12 && j <= 20) far = std::max(far, (int)h1.h[i][j]); }
            check("drag out from the ball's right edge: the ball bulges there", pulled > 50, [NSString stringWithFormat:@"dent %d", pulled]);
            check("control: the far side (behind it) is untouched", far == 0, [NSString stringWithFormat:@"dent %d", far]);
            {   // and the sound follows: the bulged ball is no longer a pure tone through the plugin
                auto through = [&]() { AudioUnitReset(u, kAudioUnitScope_Global, 0); std::vector<float> L; MusicDeviceMIDIEvent(u, 0x90, 57, 110, 0); for (int k = 0; k < 60; k++) render(u, 480, L); MusicDeviceMIDIEvent(u, 0x80, 57, 0, 0); return L; };
                auto bulged = through(); AudioUnitSetProperty(u, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &ball, sizeof ball); auto smooth = through(); AudioUnitSetProperty(u, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &h1, sizeof h1);
                double d = 0; for (size_t i = 0; i < bulged.size(); i++) d = std::max(d, (double)std::fabs(bulged[i] - smooth[i]));
                check("and the plugin's sound changes with it", d > 0.02, [NSString stringWithFormat:@"largest difference %g", d]);
            }
            hit(@"tool:1"); check("HAND: SMOOTH", ivar("_tool") == 1);
            for (int r = 0; r < 4; r++) drag(NSMakePoint(bc.x + 60, bc.y - 10), NSMakePoint(bc.x + 60, bc.y + 10), 6);
            ChipSculpt h2; hs = sizeof h2; AudioUnitGetProperty(u, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &h2, &hs);
            int after = -200; for (int i = 0; i < 16; i++) for (int j : {0, 1, 31}) after = std::max(after, (int)h2.h[i][j]);
            check("SMOOTH: rubbing the bulge lowers it", after < pulled, [NSString stringWithFormat:@"%d -> %d", pulled, after]);
            hit(@"tool:2"); check("HAND: TURN", ivar("_tool") == 2);
            S(kcSculptSpin, 0); S(kcSculptTilt, 0); drag(bc, NSMakePoint(bc.x + 50, bc.y - 25), 5);
            check("TURN: drag right 50 and up 25: TURN +60, TIP +20", std::fabs(P(kcSculptSpin) - 60) < 1 && std::fabs(P(kcSculptTilt) - 20) < 1, [NSString stringWithFormat:@"turn %g, tip %g", P(kcSculptSpin), P(kcSculptTilt)]);
            {   // a saved project keeps the sculpted ball
                CFPropertyListRef st2 = nullptr; UInt32 s2 = sizeof st2; AudioUnitGetProperty(u, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st2, &s2);
                AudioUnit u2 = open(c, 48000, 1); ChipSculpt fresh; UInt32 fz = sizeof fresh; AudioUnitGetProperty(u2, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &fresh, &fz);
                AudioUnitSetProperty(u2, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &st2, sizeof st2); CFRelease(st2);
                ChipSculpt back; fz = sizeof back; AudioUnitGetProperty(u2, kChipProperty_Sculpt, kAudioUnitScope_Global, 0, &back, &fz);
                check("a saved project brings the sculpted ball back in a new copy of the plugin", !memcmp(&back, &h2, sizeof back));
                check("control: a new copy that loads nothing does not have it", memcmp(&fresh, &h2, sizeof fresh) != 0);
                AudioComponentInstanceDispose(u2);
            }
            // GRAB THE PICTURE: on either face. The host hears every move as automation (a listener outside the window counts them)
            static int heard = 0; AUEventListenerRef lis = nullptr;
            AUEventListenerCreate([](void *, void *, const AudioUnitEvent *, UInt64, AudioUnitParameterValue) { heard++; }, nullptr, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode, 0, 0, &lis);
            for (int id : {kcGrabTone, kcGrabBright}) for (AudioUnitEventType t : {kAudioUnitEvent_ParameterValueChange, kAudioUnitEvent_BeginParameterChangeGesture, kAudioUnitEvent_EndParameterChangeGesture}) {
                AudioUnitEvent e{}; e.mEventType = t; e.mArgument.mParameter = {u, (AudioUnitParameterID)id, kAudioUnitScope_Global, 0}; AUEventListenerAddEventType(lis, nullptr, &e); }
            S(kcGrabTone, 0); S(kcGrabBright, 0); S(kcGrabSpace, 0);
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]]; heard = 0;
            drag(NSMakePoint(693, 96), NSMakePoint(693 + 120, 96 - 30), 6);
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
            check("GRAB: drag the picture right and up: grittier (TONE) and brighter (BRIGHT)", P(kcGrabTone) > 15 && P(kcGrabBright) > 40, [NSString stringWithFormat:@"tone %g, bright %g", P(kcGrabTone), P(kcGrabBright)]);
            check("and the host is told every move, with a start and an end (what FL records)", heard >= 8, [NSString stringWithFormat:@"%d events", heard]);
            int heard1 = heard; click(484, 330, 1); [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
            check("control: a click on bare panel tells the host nothing", heard == heard1, [NSString stringWithFormat:@"%d", heard - heard1]);
            AUListenerDispose(lis);
            click(693, 96, 2); check("double-click the picture: the grab lets go (all three back to rest)", P(kcGrabTone) == 0 && P(kcGrabBright) == 0 && P(kcGrabSpace) == 0);
            // photographs: the 3D face in each scene with a tune through it, then a grab held in the meadow
            const char *hn[3] = {"meadow", "fireside", "old-map"};
            for (int sc = 0; sc < 3; sc++) {
                S(kcScene, sc); S(kcWave, 6); AudioUnitReset(u, kAudioUnitScope_Global, 0);
                static const int tn[] = {0, 7, 12, 7, 4, 7, 12, 16};
                for (int t = 0; t < 16; t++) run(2, 60 + tn[t % 8]);
                shot(v, [pre stringByAppendingFormat:@"-hands-%s.png", hn[sc]]);
            }
            S(kcScene, 0); S(kcRoomOrbit, 3); S(kcLandTravel, 4); S(kcWave, 7);
            for (int t = 0; t < 10; t++) run(2, 60);
            shot(v, [pre stringByAppendingString:@"-hands-moving.png"]);
            S(kcRoomOrbit, 0); S(kcLandTravel, 0);
            hit(@"mode:0");
            S(kcGrabTone, 40); S(kcGrabBright, 35); S(kcGrabSpace, 50); S(kcWave, 0); AudioUnitReset(u, kAudioUnitScope_Global, 0);
            for (int t = 0; t < 16; t++) run(2, 60 + (t % 4) * 3);
            shot(v, [pre stringByAppendingString:@"-grab.png"]);
            for (int id = kcGrabTone; id <= kcSculptSpin; id++) S(id, kChipParams[id].def);           // back to rest for the photographs after
        }

        // ---- the three scenes, each photographed while a tune plays through the plugin
        const char *names[3] = {"meadow", "fireside", "old-map"}, *sounds[3] = {"HERO LEAD", "WHISTLE", "FOUNTAIN HARP"};
        static const int tune[] = {0, 0, 7, 7, 12, 12, 16, 12, 7, 7, 4, 4, 0, -5, 0, 0, 4, 7, 12, 19, 24, 19, 12, 7};
        for (int sc = 0; sc < 3; sc++) {
            for (int i = 0; i < kNumChipPresets; i++) if (!strcmp(kChipPresets[i].name, sounds[sc])) pr.presetNumber = i;
            AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
            S(kcScene, sc); AudioUnitReset(u, kAudioUnitScope_Global, 0);
            for (int t = 0; t < 22; t++) run(2, kChipPresets[pr.presetNumber].note - 12 + tune[t % 24]);
            shot(v, [pre stringByAppendingFormat:@"-%s.png", names[sc]]);
        }
        {   // every 3D view, in its scene, with a chord-ish tune (a held bass under the melody) through the plugin
            const char *vnames[5] = {"hills", "tunnel", "city", "mountains", "orb"}, *vsounds[5] = {"FM BRASS", "SPEED LEAD", "E PIANO", "POCKET LEAD", "VOICE LEAD"};
            for (int vw = 1; vw < 5; vw++) for (int sc = 0; sc < 3; sc++) {
                for (int i = 0; i < kNumChipPresets; i++) if (!strcmp(kChipPresets[i].name, vsounds[vw])) pr.presetNumber = i;
                AudioUnitSetProperty(u, kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global, 0, &pr, sizeof pr);
                S(kcScene, sc); S(kcView, vw); S(kcMono, 0); AudioUnitReset(u, kAudioUnitScope_Global, 0);
                int root = kChipPresets[pr.presetNumber].note - 12;
                MusicDeviceMIDIEvent(u, 0x90, root - 12, 90, 0);
                for (int t = 0; t < 22; t++) run(2, root + tune[t % 24]);
                MusicDeviceMIDIEvent(u, 0x80, root - 12, 0, 0);
                shot(v, [pre stringByAppendingFormat:@"-%s-%s.png", vnames[vw], names[sc]]);
            }
            S(kcView, 0);
        }
        S(kcScene, 0); AudioUnitReset(u, kAudioUnitScope_Global, 0); run(40, -1);
        shot(v, [pre stringByAppendingString:@"-meadow-silent.png"]);
        for (auto &b : badShots) printf("  word trouble on %s\n", b.c_str());
        check("every screen of the window photographed above: no word under 13 pt, none cut short, none on another", badShots.empty() && sweptShots >= 40,
              NM(@"%d screens, %d words, %zu with trouble", sweptShots, sweptWords, badShots.size()));
        win.contentView = nil; v = nil;
        AudioComponentInstanceDispose(u);
        printf("\n%s\n", fails ? "FAILED" : "all checks pass");
        return fails ? 1 : 0;
    }
}
