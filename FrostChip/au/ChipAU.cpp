// Audio Unit (v2) INSTRUMENT for FL Studio: FROST CHIP (src/chip.hpp), an old games console's sound chip.
// Keys in (MIDI), sound out in stereo: the same in both ears, as the console was mono, until the ROOM or the SPACE moves
// it (left/right, behind you, round your head, a stone room). No latency.
// Its own bundle (FrostChip.component, aumu FrCh FrML).
// Notes can arrive from two threads -- the host's audio thread and the window (clicking a sound's name plays it) --
// so they go through a small locked queue and are only ever acted on inside Render, at their sample.
#include "AudioUnitSDK.h"
#include <AudioUnitSDK/MusicDeviceBase.h>
#include "../../FrostSuite/kit/instrument_au.hpp"   // frost::InstrumentAU, NoteQueue, fillParamInfo (SUITE.md rule 1)
#include "../src/chip.hpp"
#include "../src/bitify.hpp"
#include "../src/lead.hpp"
#include "../src/oneshots.h"
#include "../../FrostSuite/kit/wav.hpp"     // frost::wav::readMono, the one WAV reader (the factory one-shots)
#include <map>
#include <dlfcn.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <thread>
#include <vector>
#include <functional>
#include <mutex>
// FL can free the plugin while it still holds the window (it crashed FL switching songs, 2026-11-20; FrostTrap's
// tools/close_check.mm): the suite's one guard, frost::live (born/gone here, with/onGone in ChipView.mm).
#include "../../FrostSuite/kit/live_au.hpp"
#include <memory>
// 2026-12-07, his ask: "Frost Chip for all instruments". Every other Frost instrument is a PAGE of Frost Chip: the
// installed plugin itself, played inside this one (FrostSuite/kit/nest_au.hpp), its own window under the strip
// (kit/nest_view.h, au/ChipNest.mm). Page 0 is Frost Chip as it always was: the same knobs, ids and saved state.
#include "../../FrostSuite/kit/nest_au.hpp"
void *chipOwnView(AudioUnit au);   // au/ChipNest.mm: Frost Chip's own window (+1), for page 0

namespace {

using Event = frost::NoteEvent;          // the kit's key events: On, Off, Bend (a = lsb, b = msb), Mod (the wheel), AllOff
enum { evOn = Event::On, evOff = Event::Off, evBend = Event::Bend, evWheel = Event::Mod, evAllOff = Event::AllOff };

struct ChipPage { const char *label; OSType code; };
// the pages after Frost Chip itself, each the installed instrument (aumu <code> FrML); only ever APPEND (the saved page
// is a number)
constexpr ChipPage kChipPages[] = {
    {"Frost Piano", 'FPno'}, {"LOOK AT ME", 'LkMe'}, {"Frost Trap", 'FrTr'}, {"Frost Strings", 'FStr'},
    {"Frost Synth Bass", 'FSyB'}, {"Frost Funk Bass", 'FFnk'}, {"Frost Acoustic", 'FAco'}, {"Frost Acoustic Bass", 'FABs'},
    {"Frost Water Harp", 'FWHp'}, {"Frost Sampler", 'FSmp'},
};
constexpr int kChipPageCount = 1 + (int)std::size(kChipPages);   // with Frost Chip itself, page 0

class ChipAU : public frost::InstrumentAU<>, public frost::nest::Host {
public:
    explicit ChipAU(AudioComponentInstance au) : InstrumentAU(au, 1 + chip::Engine::kKitOuts, 10.0, true) {
        CreateElements();
        Output(0).SetName(CFSTR("MAIN"));                    // then each kit drum's own (DRUM OUTS), named as FL lists them
        for (int d = 0; d < chip::Engine::kKitOuts; d++) { CFStringRef s = CFStringCreateWithCString(nullptr, kChipKit[d].name, kCFStringEncodingUTF8); Output(1 + d).SetName(s); CFRelease(s); }
        Globals()->UseIndexedParameters(kcNumParams);
        float v[kcNumParams]; chipPresetValues(0, v);
        for (int i = 0; i < kcNumParams; i++) Globals()->SetParameter(i, v[i]);
        presets.make([](int i) { return kChipPresets[i].name; });
        SetAFactoryPresetAsCurrent(presets[0]);
        for (auto &pg : kChipPages) pages.push_back(std::make_unique<frost::nest::Piece>(pg.label, kAudioUnitType_MusicDevice, pg.code));
        frost::live::born(au);                               // pins this binary, then counts the copy alive
        yourWorker = std::thread([this] { yourLoop(); });
        leadWorker = std::thread([this] { leadLoop(); });
    }
    ~ChipAU() override {
        void *me = GetComponentInstance();
        frost::live::gone(me);                               // waits for a window call in flight, then stops the windows
        { std::lock_guard<std::mutex> lk(yourIn); yourQuit = true; }
        yourWake.notify_all(); if (yourWorker.joinable()) yourWorker.join();
        leadQuit = true; if (leadWorker.joinable()) leadWorker.join();
        for (auto &p : pages) p->close();
    }

    OSStatus Initialize() override {
        if (OSStatus e = monoOrStereoOutputs(Outputs().GetNumberOfElements())) return e;      // the console was mono: one or two speakers, the same in both
        OSStatus r = MusicDeviceBase::Initialize();
        if (r != noErr) return r;
        std::lock_guard<std::mutex> life(leadLife);
        lead.reset(); engine = std::make_unique<chip::Engine>();
        knobs(); engine->prepare(Output(0).GetStreamFormat().mSampleRate);
        lead = std::make_unique<chip::Lead>(*engine); lead->prepare(Output(0).GetStreamFormat().mSampleRate);
        { const UInt32 mf = std::max<UInt32>(4096, GetMaxFramesPerSlice()); bufL.assign(mf, 0.f); bufR.assign(mf, 0.f); }
        slotsDirty = true;
        engine->setUserWave(userWave.v); engine->setSculpt(sculpt);
        notes.clear();
        engineRate.store(Output(0).GetStreamFormat().mSampleRate);
        { std::lock_guard<std::mutex> lk(yourIn); yourForce = true; } yourWake.notify_all();     // YOUR SOUND rebuilt at this rate
        for (auto &p : pages) if (p->isOpen()) p->prepare(Output(0).GetStreamFormat().mSampleRate, GetMaxFramesPerSlice(), this);
        return noErr;
    }
    void Cleanup() override { for (auto &p : pages) p->ready.store(false); { std::lock_guard<std::mutex> life(leadLife); lead.reset(); engine.reset(); } MusicDeviceBase::Cleanup(); }
    Float64 GetLatency() override { int pg = page.load(); return pg > 0 ? pages[pg - 1]->latency() : 0; }
    // the keys go to the page that plays (page 0: Frost Chip's own handlers, as always)
    OSStatus HandleMIDIEvent(UInt8 status, UInt8 channel, UInt8 d1, UInt8 d2, UInt32 offset) override {
        int pg = page.load(std::memory_order_acquire);
        if (pg > 0) { pages[pg - 1]->midi((UInt32)(status | channel), d1, d2, offset); return noErr; }
        return InstrumentAU::HandleMIDIEvent(status, channel, d1, d2, offset);
    }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { if (engine) engine->clear(); if (lead) lead->clear(); notes.clear(); return MusicDeviceBase::Reset(s, e); }


    // ---- controls
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= (AudioUnitParameterID)kcNumParams) return kAudioUnitErr_InvalidParameter;
        const ChipParamSpec &p = kChipParams[id];
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def, p.kind == ckToggle ? kAudioUnitParameterUnit_Boolean : (p.kind == ckChoice ? kAudioUnitParameterUnit_Indexed : kAudioUnitParameterUnit_Generic));
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || id >= (AudioUnitParameterID)kcNumParams || kChipParams[id].kind != ckChoice) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i <= (int)kChipParams[id].max; i++) {
            CFStringRef s = CFStringCreateWithCString(nullptr, (id == kcSmpA || id == kcSmpB) ? chipSlotName(i) : kChipParams[id].choices[i], kCFStringEncodingUTF8);
            CFArrayAppendValue(a, s); CFRelease(s);
        }
        *out = a;
        return noErr;
    }

    // ---- the factory sounds
    OSStatus GetPresets(CFArrayRef *out) const override { return presets.list(out); }
    OSStatus NewFactoryPresetSet(const AUPreset &preset) override {
        SInt32 n = preset.presetNumber;
        if (n < 0 || n >= kNumChipPresets) return kAudioUnitErr_InvalidPropertyValue;
        float v[kcNumParams]; chipPresetValues(n, v);
        for (int i = 0; i < kcNumParams; i++) if (!chipKeptOnLoad(i) && !(Globals()->GetParameter(kcFxLock) >= 0.5f && chipRackParam(i))) Globals()->SetParameter(i, v[i]);      // the picture, the grab and the room are where you hold a sound, not the sound
        SetAFactoryPresetAsCurrent(presets[n]);
        return noErr;
    }

    // ---- the drawn window lives in this same bundle (au/ChipView.mm)
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
        if (id == frost::nest::kHostProperty && scope == kAudioUnitScope_Global) { size = sizeof(frost::nest::Host *); writable = false; return noErr; }
        if (id == kChipProperty_Scope && scope == kAudioUnitScope_Global) { size = sizeof(ChipScope); writable = false; return noErr; }
        if (id == kChipProperty_UserWave && scope == kAudioUnitScope_Global) { size = sizeof(ChipUserWave); writable = true; return noErr; }
        if (id == kChipProperty_Sculpt && scope == kAudioUnitScope_Global) { size = sizeof(ChipSculpt); writable = true; return noErr; }
        if (id == kChipProperty_YourSound && scope == kAudioUnitScope_Global) { size = sizeof(ChipYourSoundHead); writable = true; return noErr; }
        if (id == kChipProperty_YourSoundInfo && scope == kAudioUnitScope_Global) { size = sizeof(ChipYourSoundInfo); writable = false; return noErr; }
        if (id == kChipProperty_SlotFile && scope == kAudioUnitScope_Global) { size = sizeof(ChipSlotFileHead); writable = true; return noErr; }
        if (id == kChipProperty_SlotInfo && scope == kAudioUnitScope_Global) { size = sizeof(ChipSlotInfo); writable = false; return noErr; }
        if (id == kChipProperty_Lead && scope == kAudioUnitScope_Global) { size = sizeof(ChipLeadInfo); writable = false; return noErr; }
        return MusicDeviceBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (id == kChipProperty_Scope && scope == kAudioUnitScope_Global) {      // read by the window's timer; a sample torn mid-copy only costs one pixel for one frame
            auto *s = static_cast<ChipScope *>(data);
            uint32_t w = ringW.load(std::memory_order_relaxed);
            for (int i = 0; i < kChipScopeN; i++) s->samples[i] = ring[(w + i) & (kChipScopeN - 1)];
            s->hz = ringHz.load(std::memory_order_relaxed); s->count = w; s->sampleRate = (float)Output(0).GetStreamFormat().mSampleRate;
            for (int i = 0; i < 8; i++) { s->notes[i] = vNote[i].load(std::memory_order_relaxed); s->gains[i] = vGain[i].load(std::memory_order_relaxed); }
            s->landPos = landPos.load(std::memory_order_relaxed); s->orbit = orbit.load(std::memory_order_relaxed);
            s->roomX = roomX.load(std::memory_order_relaxed); s->roomZ = roomZ.load(std::memory_order_relaxed);
            return noErr;
        }
        if (id == kChipProperty_UserWave && scope == kAudioUnitScope_Global) { *static_cast<ChipUserWave *>(data) = userWave; return noErr; }
        if (id == kChipProperty_Sculpt && scope == kAudioUnitScope_Global) { *static_cast<ChipSculpt *>(data) = sculpt; return noErr; }
        if (id == kChipProperty_YourSoundInfo && scope == kAudioUnitScope_Global) { std::lock_guard<std::mutex> lk(yourOut); *static_cast<ChipYourSoundInfo *>(data) = yourInfo; return noErr; }
        if (id == kChipProperty_SlotInfo && scope == kAudioUnitScope_Global) { std::lock_guard<std::mutex> lk(slotLock); *static_cast<ChipSlotInfo *>(data) = slotInfo[el & 1]; return noErr; }
        if (id == kChipProperty_Lead && scope == kAudioUnitScope_Global) { std::lock_guard<std::mutex> lk(leadInfoLock); *static_cast<ChipLeadInfo *>(data) = leadInfo; return noErr; }
        if (id == kChipProperty_YourSound && scope == kAudioUnitScope_Global) {
            auto *h = static_cast<ChipYourSoundHead *>(data); std::lock_guard<std::mutex> lk(yourIn);
            h->frames = (unsigned)yourRec.size(); h->rate = yourRate; memcpy(h->name, yourName, sizeof h->name); return noErr;
        }
        if (id == kAudioUnitProperty_CocoaUI && scope == kAudioUnitScope_Global) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR("com.frostmilano.frostchip"));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, "FrostChipNestFactory_1", kCFStringEncodingUTF8);   // the strip, Chip's own window as page 0
            return noErr;
        }
        if (id == frost::nest::kHostProperty && scope == kAudioUnitScope_Global) { *static_cast<frost::nest::Host **>(data) = this; return noErr; }
        return MusicDeviceBase::GetProperty(id, scope, el, data);
    }

    OSStatus SetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, const void *data, UInt32 size) override {
        if (id == kChipProperty_UserWave && scope == kAudioUnitScope_Global) {
            if (size < sizeof(ChipUserWave)) return kAudioUnitErr_InvalidPropertyValue;
            userWave = *static_cast<const ChipUserWave *>(data);
            for (auto &x : userWave.v) x = std::min<unsigned char>(15, x);
            if (engine) engine->setUserWave(userWave.v);
            PropertyChanged(kChipProperty_UserWave, kAudioUnitScope_Global, 0);
            return noErr;
        }
        if (id == kChipProperty_Sculpt && scope == kAudioUnitScope_Global) {
            if (size < sizeof(ChipSculpt)) return kAudioUnitErr_InvalidPropertyValue;
            sculpt = *static_cast<const ChipSculpt *>(data);
            for (auto &row : sculpt.h) for (auto &x : row) x = (signed char)std::max(-100, std::min(100, (int)x));
            if (engine) engine->setSculpt(sculpt);
            PropertyChanged(kChipProperty_Sculpt, kAudioUnitScope_Global, 0);
            return noErr;
        }
        if (id == kChipProperty_YourSound && scope == kAudioUnitScope_Global) {      // a dropped recording (frames 0: forget it)
            if (size < sizeof(ChipYourSoundHead)) return kAudioUnitErr_InvalidPropertyValue;
            const auto *h = static_cast<const ChipYourSoundHead *>(data);
            if (h->frames && !(h->rate >= 1000 && h->rate <= 400000)) return kAudioUnitErr_InvalidPropertyValue;
            size_t n = std::min<size_t>({(size_t)h->frames, (size - sizeof *h) / sizeof(float), (size_t)(kChipYourMaxSeconds * h->rate)});
            std::vector<float> x(n); memcpy(x.data(), static_cast<const char *>(data) + sizeof *h, n * sizeof(float));
            setYour(std::move(x), h->rate, h->name);
            return noErr;
        }
        if (id == kChipProperty_SlotFile && scope == kAudioUnitScope_Global) {       // a sound dropped on slot A or B (frames 0: forget it)
            if (size < sizeof(ChipSlotFileHead)) return kAudioUnitErr_InvalidPropertyValue;
            const auto *h = static_cast<const ChipSlotFileHead *>(data);
            if (h->frames && !(h->rate >= 1000 && h->rate <= 400000)) return kAudioUnitErr_InvalidPropertyValue;
            size_t n = std::min<size_t>({(size_t)h->frames, (size - sizeof *h) / sizeof(float), (size_t)(kChipSlotMaxSeconds * h->rate)});
            std::vector<float> x(n); memcpy(x.data(), static_cast<const char *>(data) + sizeof *h, n * sizeof(float));
            setSlotFile(h->slot & 1, std::move(x), h->rate, h->name);
            if (n) { Globals()->SetParameter(kcSmpA + (h->slot & 1), (float)kChipSlotFile); PropertyChanged(kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0); }
            return noErr;
        }
        return MusicDeviceBase::SetProperty(id, scope, el, data, size);
    }
    // the wave you draw is saved with the project, beside the controls
    OSStatus SaveState(CFPropertyListRef *out) override {
        OSStatus r = MusicDeviceBase::SaveState(out);
        if (r != noErr || !out || !*out || CFGetTypeID(*out) != CFDictionaryGetTypeID()) return r;
        CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)*out);
        CFDataRef w = CFDataCreate(nullptr, userWave.v, sizeof userWave.v);
        CFDictionarySetValue(d, CFSTR("frostchip-your-own-wave"), w); CFRelease(w);
        CFDataRef sc = CFDataCreate(nullptr, (const UInt8 *)&sculpt, sizeof sculpt);
        CFDictionarySetValue(d, CFSTR("frostchip-sculpt"), sc); CFRelease(sc);
        {   // YOUR SOUND, as recorded: its head then 16-bit samples (a 16-bit recording comes back exactly)
            std::lock_guard<std::mutex> lk(yourIn);
            if (!yourRec.empty()) {
                ChipYourSoundHead h{(unsigned)yourRec.size(), yourRate, {}}; memcpy(h.name, yourName, sizeof h.name);
                std::vector<UInt8> b(sizeof h + yourRec.size() * 2); memcpy(b.data(), &h, sizeof h);
                for (size_t i = 0; i < yourRec.size(); i++) { int16_t q = (int16_t)std::max(-32768L, std::min(32767L, std::lround(yourRec[i] * 32768.0))); memcpy(&b[sizeof h + 2 * i], &q, 2); }
                CFDataRef ys = CFDataCreate(nullptr, b.data(), (CFIndex)b.size());
                CFDictionarySetValue(d, CFSTR("frostchip-your-sound"), ys); CFRelease(ys);
            }
        }
        {   // the sampler's dropped sounds, the same way: head then 16-bit samples
            std::lock_guard<std::mutex> lk(slotLock);
            for (int s = 0; s < 2; s++) {
                if (!slotFile[s] || slotFile[s]->x.empty()) continue;
                const chip::Clip &c = *slotFile[s];
                ChipSlotFileHead h{(unsigned)s, (unsigned)c.x.size(), (float)c.rate, {}}; memcpy(h.name, slotName[s], sizeof h.name);
                std::vector<UInt8> b(sizeof h + c.x.size() * 2); memcpy(b.data(), &h, sizeof h);
                for (size_t i = 0; i < c.x.size(); i++) { int16_t q = (int16_t)std::max(-32768L, std::min(32767L, std::lround(c.x[i] * 32768.0))); memcpy(&b[sizeof h + 2 * i], &q, 2); }
                CFDataRef sd = CFDataCreate(nullptr, b.data(), (CFIndex)b.size());
                CFDictionarySetValue(d, s ? CFSTR("frostchip-slot-b") : CFSTR("frostchip-slot-a"), sd); CFRelease(sd);
            }
        }
        CFRelease(*out); *out = d;
        *out = frost::nest::saveWithPieces(*out, pages);       // each opened page's own saved state, and the page that plays
        if (CFGetTypeID(*out) == CFDictionaryGetTypeID()) {
            int pg = page.load();
            CFNumberRef n = CFNumberCreate(nullptr, kCFNumberIntType, &pg);
            CFDictionarySetValue((CFMutableDictionaryRef)*out, CFSTR("frost-page"), n); CFRelease(n);
        }
        return noErr;
    }
    OSStatus RestoreState(CFPropertyListRef plist) override {
        OSStatus r = MusicDeviceBase::RestoreState(plist);
        if (r == noErr && plist && CFGetTypeID(plist) == CFDictionaryGetTypeID()) {
            CFDataRef w = (CFDataRef)CFDictionaryGetValue((CFDictionaryRef)plist, CFSTR("frostchip-your-own-wave"));
            if (w && CFGetTypeID(w) == CFDataGetTypeID() && CFDataGetLength(w) == (CFIndex)sizeof userWave.v) {
                CFDataGetBytes(w, CFRangeMake(0, sizeof userWave.v), userWave.v);
                for (auto &x : userWave.v) x = std::min<unsigned char>(15, x);
                if (engine) engine->setUserWave(userWave.v);
                PropertyChanged(kChipProperty_UserWave, kAudioUnitScope_Global, 0);
            }
            CFDataRef sc = (CFDataRef)CFDictionaryGetValue((CFDictionaryRef)plist, CFSTR("frostchip-sculpt"));
            if (sc && CFGetTypeID(sc) == CFDataGetTypeID() && CFDataGetLength(sc) == (CFIndex)sizeof sculpt) {
                CFDataGetBytes(sc, CFRangeMake(0, sizeof sculpt), (UInt8 *)&sculpt);
                for (auto &row : sculpt.h) for (auto &x : row) x = (signed char)std::max(-100, std::min(100, (int)x));
                if (engine) engine->setSculpt(sculpt);
                PropertyChanged(kChipProperty_Sculpt, kAudioUnitScope_Global, 0);
            }
            CFDataRef ys = (CFDataRef)CFDictionaryGetValue((CFDictionaryRef)plist, CFSTR("frostchip-your-sound"));      // none: the project has no sound dropped
            std::vector<float> x; float rate = 0; char name[64] = {};
            if (ys && CFGetTypeID(ys) == CFDataGetTypeID() && CFDataGetLength(ys) >= (CFIndex)sizeof(ChipYourSoundHead)) {
                const UInt8 *b = CFDataGetBytePtr(ys); ChipYourSoundHead h; memcpy(&h, b, sizeof h);
                size_t n = std::min<size_t>(h.frames, (size_t)(CFDataGetLength(ys) - sizeof h) / 2);
                x.resize(n); for (size_t i = 0; i < n; i++) { int16_t q; memcpy(&q, b + sizeof h + 2 * i, 2); x[i] = q / 32768.0f; }
                rate = h.rate; memcpy(name, h.name, sizeof name);
            }
            setYour(std::move(x), rate, name);
            for (int s = 0; s < 2; s++) {                     // the sampler's dropped sounds (none: the slot has no file)
                CFDataRef sd = (CFDataRef)CFDictionaryGetValue((CFDictionaryRef)plist, s ? CFSTR("frostchip-slot-b") : CFSTR("frostchip-slot-a"));
                std::vector<float> y; float yr = 0; char nm[64] = {};
                if (sd && CFGetTypeID(sd) == CFDataGetTypeID() && CFDataGetLength(sd) >= (CFIndex)sizeof(ChipSlotFileHead)) {
                    const UInt8 *b = CFDataGetBytePtr(sd); ChipSlotFileHead h; memcpy(&h, b, sizeof h);
                    size_t n = std::min<size_t>(h.frames, (size_t)(CFDataGetLength(sd) - sizeof h) / 2);
                    y.resize(n); for (size_t i = 0; i < n; i++) { int16_t q; memcpy(&q, b + sizeof h + 2 * i, 2); y[i] = q / 32768.0f; }
                    yr = h.rate; memcpy(nm, h.name, sizeof nm);
                }
                setSlotFile(s, std::move(y), yr, nm);
            }
            CFDictionaryRef ps = frost::nest::piecesIn(plist);   // the pages: each opened and given its own state back
            for (int i = 0; i < (int)pages.size(); i++)
                if (CFPropertyListRef st = frost::nest::stateFor(ps, kChipPages[i].code)) { openPage(i + 1); pages[i]->setState(st); }
            int pg = 0;
            if (CFTypeRef n = CFDictionaryGetValue((CFDictionaryRef)plist, CFSTR("frost-page")); n && CFGetTypeID(n) == CFNumberGetTypeID())
                CFNumberGetValue((CFNumberRef)n, kCFNumberIntType, &pg);
            select(pg);
        }
        return r;
    }

    // ---- keys

    OSStatus RenderBus(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &ts, UInt32 bus, UInt32 n) override {
        renderingBus = bus;                                   // the one output the host has already set up for this pull
        return MusicDeviceBase::RenderBus(flags, ts, bus, n);
    }
    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &ts, UInt32 n) override {
        if (!engine) return kAudioUnitErr_Uninitialized;
        if (int pg = page.load(std::memory_order_acquire); pg > 0) return renderPage(*pages[pg - 1], flags, ts, n);
        // every output's buffer: the host may pull any of them first, and this one Render fills them all. The bus being
        // pulled is already set up; the others get their own memory, unless the host has said it brings its own (then
        // that drum's output is skipped; the main one must have somewhere to go).
        const UInt32 nOut = Outputs().GetNumberOfElements();
        auto busList = [&](UInt32 o) -> AudioBufferList * {
            if (o == renderingBus) return &Output(o).GetBufferList();
            return Output(o).WillAllocateBuffer() ? &Output(o).PrepareBuffer(n) : nullptr;
        };
        AudioBufferList *mainList = busList(0);
        float *kit[chip::Engine::kKitOuts][2] = {};
        for (int d = 0; d < chip::Engine::kKitOuts && 1 + d < (int)nOut; d++) {
            AudioBufferList *kb = busList(1 + d);
            if (!kb) continue;
            kit[d][0] = static_cast<float *>(kb->mBuffers[0].mData); kit[d][1] = kb->mNumberBuffers > 1 ? static_cast<float *>(kb->mBuffers[1].mData) : nullptr;
        }
        if (!mainList) return kAudioUnitErr_InvalidPropertyValue;
        AudioBufferList &bl = *mainList;
        knobs();
        Float64 beat = 0, bpm = 0;                            // the host's tempo, for an arp matched to it
        if (CallHostBeatAndTempo(&beat, &bpm) == noErr && bpm > 20 && bpm < 999) engine->tempo = bpm;
        { Boolean playing = false, changed = false, cyc = false; Float64 at = 0, c0 = 0, c1 = 0; if (CallHostTransportState(&playing, &changed, &at, &cyc, &c0, &c1) == noErr) engine->syncBeat(beat, playing); }
        if (yourReady.load(std::memory_order_acquire) && yourOut.try_lock()) {     // the worker's newest YOUR SOUND: a swap, never a free, here
            yourLive.swap(yourFresh); yourReady.store(false, std::memory_order_relaxed);
            engine->setYourSound(yourLive.data(), yourLive.size()); yourOut.unlock();
        }
        Event ev[kMaxEvents]; int ne = notes.drain(ev);
        float *out0 = static_cast<float *>(bl.mBuffers[0].mData);
        float *out1 = bl.mNumberBuffers > 1 ? static_cast<float *>(bl.mBuffers[1].mData) : nullptr;
        uint32_t w = ringW.load(std::memory_order_relaxed);
        int next = 0;
        if (n > bufL.size()) n = (UInt32)bufL.size();          // never: the buffers are the host's largest slice
        float *L0 = bufL.data(), *R0 = bufR.data();
        for (UInt32 i = 0; i < n; i++) {
            while (next < ne && ev[next].frame <= i) {
                const Event &e = ev[next++];
                switch (e.kind) {
                    case evOn: lead->keyOn(e.a, e.b); break;
                    case evOff: lead->keyOff(e.a); break;
                    case evBend: engine->bend = 2.0 * ((((int)e.b << 7) | e.a) - 8192) / 8192.0; break;
                    case evWheel: engine->wheel = e.a / 127.0; break;
                    default: lead->allOff(); break;
                }
            }
            double L, R; lead->sample(L, R);
            L0[i] = (float)L; R0[i] = (float)R;
            for (int d = 0; d < chip::Engine::kKitOuts; d++) if (kit[d][0]) { kit[d][0][i] = engine->kitOut[d]; if (kit[d][1]) kit[d][1][i] = engine->kitOut[d]; }
        }
        lead->post(L0, R0, (int)n);                           // FILTER, EQ, TAPE and the FX RACK (nothing at all while they rest)
        for (UInt32 i = 0; i < n; i++) {
            if (out1) { out0[i] = L0[i]; out1[i] = R0[i]; } else out0[i] = (float)(0.5 * ((double)L0[i] + R0[i]));
            ring[w & (kChipScopeN - 1)] = (float)(0.5 * ((double)L0[i] + R0[i])); w++;
        }
        { ChipLeadInfo li{}; for (int k = 0; k < 128; k++) li.lit[k] = lead->sounding(k); li.tempo = (float)engine->tempo; li.roomReady = lead->roomReady(); if (leadInfoLock.try_lock()) { leadInfo = li; leadInfoLock.unlock(); } }
        ringW.store(w, std::memory_order_relaxed); ringHz.store((float)engine->scopeHz, std::memory_order_relaxed);
        for (int i = 0; i < 8; i++) { vNote[i].store(engine->voiceNote[i], std::memory_order_relaxed); vGain[i].store(engine->voiceGain[i], std::memory_order_relaxed); }
        landPos.store((float)engine->landPos, std::memory_order_relaxed); orbit.store((float)engine->roomAng, std::memory_order_relaxed);
        roomX.store((float)engine->roomXNow, std::memory_order_relaxed); roomZ.store((float)engine->roomZNow, std::memory_order_relaxed);
        while (next < ne) {                                   // an event stamped past this buffer: act on it now, not never
            const Event &e = ev[next++];
            if (e.kind == evOn) lead->keyOn(e.a, e.b); else if (e.kind == evOff) lead->keyOff(e.a); else if (e.kind == evAllOff) lead->allOff();
        }
        for (UInt32 c = 2; c < bl.mNumberBuffers; c++) memcpy(bl.mBuffers[c].mData, out0, n * sizeof(float));
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

    // ---- frost::nest::Host: the strip over the window (kit/nest_view.h), main thread
    const char *title() const override { return "FROST CHIP"; }
    int count() const override { return kChipPageCount; }
    const char *label(int i) const override { return i == 0 ? "Frost Chip" : kChipPages[i - 1].label; }
    bool switchable(int) const override { return false; }
    bool isOn(int i) const override { return i == page.load(); }
    void setOn(int, bool) override {}
    int selected() const override { return page.load(); }
    // the page that is shown is the one that plays; the one before lets go of its keys
    void select(int i) override {
        i = std::clamp(i, 0, kChipPageCount - 1);
        int was = page.load();
        if (i == was) return;
        if (i > 0 && !openPage(i)) return;
        page.store(i, std::memory_order_release);
        if (was > 0) for (UInt32 ch = 0; ch < 16; ch++) pages[was - 1]->midi(0xB0 | ch, 123, 0, 0);
        else notes.push({0, (UInt8)evAllOff, 0, 0});
        PropertyChanged(kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0);
    }
    bool installed(int i) const override { return i == 0 || pages[i - 1]->installed(); }
    AudioUnit unitFor(int i) override { return i > 0 && openPage(i) ? pages[i - 1]->unit : nullptr; }
    void *ownView(int i) override { return i == 0 ? chipOwnView(GetComponentInstance()) : nullptr; }

private:
    std::vector<std::unique_ptr<frost::nest::Piece>> pages;   // pages[i - 1] is page i
    std::atomic<int> page{0};
    bool openPage(int i) {
        frost::nest::Piece &p = *pages[i - 1];
        if (p.isOpen()) return true;
        if (!p.open()) return false;
        if (IsInitialized()) p.prepare(Output(0).GetStreamFormat().mSampleRate, GetMaxFramesPerSlice(), this);
        return true;
    }
    // a page plays: its sound on MAIN, the drum outputs silent, the window's keys (Frost Chip's own) let go
    OSStatus renderPage(frost::nest::Piece &p, AudioUnitRenderActionFlags &flags, const AudioTimeStamp &ts, UInt32 n) {
        Event ev[kMaxEvents]; notes.drain(ev);
        const UInt32 nOut = Outputs().GetNumberOfElements();
        AudioBufferList *mainList = nullptr;
        for (UInt32 o = 0; o < nOut; o++) {
            AudioBufferList *bl = o == renderingBus ? &Output(o).GetBufferList() : Output(o).WillAllocateBuffer() ? &Output(o).PrepareBuffer(n) : nullptr;
            if (!bl) continue;
            for (UInt32 c = 0; c < bl->mNumberBuffers; c++) memset(bl->mBuffers[c].mData, 0, n * sizeof(float));
            if (o == 0) mainList = bl;
        }
        if (!mainList) return kAudioUnitErr_InvalidPropertyValue;
        float *l = static_cast<float *>(mainList->mBuffers[0].mData);
        float *r = mainList->mNumberBuffers > 1 ? static_cast<float *>(mainList->mBuffers[1].mData) : nullptr;
        if (r) p.render(l, r, n, ts);
        else { if (bufR.size() < n) return noErr; std::fill_n(bufR.data(), n, 0.f); p.render(l, bufR.data(), n, ts); for (UInt32 i = 0; i < n; i++) l[i] = 0.5f * (l[i] + bufR[i]); }
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }
    // ---- YOUR SOUND: the recording as dropped, kept and saved; the worker 8-bitifies it for the keys whenever it, the rate or
    // the YOUR SOUND controls change (checked 20 times a second), and leaves the result for Render to swap in
    void setYour(std::vector<float> x, float rate, const char *name) {
        double pk = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v));
        if (pk > 1) for (float &v : x) v = (float)(v / pk);                // kept inside -1..1 (the 8-bit sound is brought to full level anyway)
        { std::lock_guard<std::mutex> lk(yourIn); yourRec = std::move(x); yourRate = yourRec.empty() ? 0 : rate; memset(yourName, 0, sizeof yourName);
          if (!yourRec.empty() && name) strncpy(yourName, name, sizeof yourName - 1); yourRecVersion++; }
        yourWake.notify_all();
    }
    void yourLoop() {
        unsigned builtVer = ~0u; double builtFs = -1; chip::BitifySettings builtS; unsigned published = 0;
        std::unique_lock<std::mutex> lk(yourIn);
        while (!yourQuit) {
            yourWake.wait_for(lk, std::chrono::milliseconds(50));
            if (yourQuit) break;
            float v[kcNumParams]; for (int i = 0; i < kcNumParams; i++) v[i] = Globals()->GetParameter(i);
            const chip::BitifySettings st = chip::yourSettings(v); const double fs = engineRate.load();
            const bool same = builtVer == yourRecVersion && builtFs == fs && st.noise == builtS.noise && st.rate == builtS.rate && st.metal == builtS.metal;
            if (fs <= 0 || (same && !yourForce)) continue;
            yourForce = false;
            const std::vector<float> rec = yourRec; const float rate = yourRate; const unsigned ver = yourRecVersion; char name[64]; memcpy(name, yourName, sizeof name);
            lk.unlock();
            std::vector<float> out = chip::yourSound(rec, rate, fs, st);
            ChipYourSoundInfo info{}; info.version = ++published; info.frames = (unsigned)rec.size(); info.rate = rate; info.seconds = rate > 0 ? (float)(rec.size() / rate) : 0; memcpy(info.name, name, sizeof name);
            double pk = 0; for (float x : rec) pk = std::max(pk, (double)std::fabs(x));
            for (int c = 0; c < kChipYourCols && pk > 0; c++) {
                size_t a = rec.size() * c / kChipYourCols, b = std::max(a + 1, rec.size() * (c + 1) / kChipYourCols);
                for (size_t i = a; i < b && i < rec.size(); i++) info.before[c] = std::max(info.before[c], (float)(std::fabs(rec[i]) / pk));
                size_t a2 = out.size() * c / kChipYourCols, b2 = std::max(a2 + 1, out.size() * (c + 1) / kChipYourCols);
                for (size_t i = a2; i < b2 && i < out.size(); i++) info.after[c] = std::max(info.after[c], std::fabs(out[i]));
            }
            { std::lock_guard<std::mutex> o(yourOut); yourFresh = std::move(out); yourInfo = info; yourReady.store(true, std::memory_order_release); }
            lk.lock(); builtVer = ver; builtFs = fs; builtS = st;
        }
    }
    // ---- LEAD's chores off the audio thread, 20 times a second: load the sound each sampler slot is set to (a factory
    // one-shot from the bundle, or the file dropped on it), and build the reverb room the rack asks for. Every sound and
    // room loaded is kept until the plugin goes (a voice may still be playing an old one), so the audio thread never
    // waits and never sees anything freed.
    void setSlotFile(int s, std::vector<float> x, float rate, const char *name) {
        double pk = 0; for (float v : x) pk = std::max(pk, (double)std::fabs(v));
        if (pk > 1) for (float &v : x) v = (float)(v / pk);
        std::unique_ptr<chip::Clip> c;
        if (!x.empty() && rate > 0) { c = std::make_unique<chip::Clip>(); c->x = std::move(x); c->rate = rate; c->root = chip::clipRoot(c->x, rate); c->peak = (float)std::max(1e-4, std::min(1.0, pk)); }
        std::lock_guard<std::mutex> lk(slotLock);
        if (slotFile[s]) kept.push_back(std::move(slotFile[s]));
        slotFile[s] = std::move(c); memset(slotName[s], 0, sizeof slotName[s]); if (slotFile[s] && name) strncpy(slotName[s], name, sizeof slotName[s] - 1);
        slotsDirty = true;
    }
    const chip::Clip *factoryClip(int i) {                    // i = index into kChipOneShots, loaded once
        auto it = shots.find(i); if (it != shots.end()) return it->second.get();
        const chip::Clip *none = nullptr;
        if (i < 0 || i >= (int)kNumOneShots) { shots[i] = nullptr; return none; }
        // the bundle THIS code was loaded from (its binary is Contents/MacOS/FrostChip), never one found by its identifier:
        // a test copy and the installed copy share the identifier
        Dl_info di{}; std::string dir;
        if (dladdr((const void *)&kChipOneShots, &di) && di.dli_fname) { dir = di.dli_fname; for (int up = 0; up < 2; up++) dir = dir.substr(0, dir.rfind('/')); dir += "/Resources"; }
        if (dir.empty()) { shots[i] = nullptr; return none; }
        auto c = std::make_unique<chip::Clip>(); double rate = 0;
        if (!frost::wav::readMono(dir + "/oneshots/" + kChipOneShots[i].file, c->x, rate) || c->x.size() < 16) { shots[i] = nullptr; return none; }
        c->rate = rate; c->root = kChipOneShots[i].root; float pk = 0; for (float v : c->x) pk = std::max(pk, std::fabs(v)); c->peak = std::max(1e-4f, pk);
        const chip::Clip *p = c.get(); shots[i] = std::move(c); return p;
    }
    void leadLoop() {
        int had[2] = {-1, -1};
        while (!leadQuit.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            std::lock_guard<std::mutex> life(leadLife);
            chip::Lead *ld = lead.get(); const double fs = engineRate.load();
            if (!ld || fs <= 0) continue;
            for (int s = 0; s < 2; s++) {
                const int choice = (int)std::lround(Globals()->GetParameter(kcSmpA + s));
                if (choice == had[s] && !slotsDirty) continue;
                const chip::Clip *c = nullptr; ChipSlotInfo info{}; info.choice = choice;
                if (choice == kChipSlotFile) { std::lock_guard<std::mutex> lk(slotLock); c = slotFile[s].get(); if (c) memcpy(info.name, slotName[s], sizeof info.name); }
                else if (choice >= kChipSlotFirstShot) { c = factoryClip(choice - kChipSlotFirstShot); if (c) strncpy(info.name, kChipOneShots[choice - kChipSlotFirstShot].name, sizeof info.name - 1); }
                ld->setClip(s, c); had[s] = choice;
                if (c) {
                    info.frames = (unsigned)c->x.size(); info.rate = (float)c->rate; info.seconds = (float)(c->x.size() / c->rate); info.root = c->root;
                    for (int k = 0; k < kChipSlotCols; k++) { size_t a = c->x.size() * k / kChipSlotCols, b2 = std::max(a + 1, c->x.size() * (k + 1) / kChipSlotCols); float m = 0; for (size_t i = a; i < b2 && i < c->x.size(); i++) m = std::max(m, std::fabs(c->x[i])); info.wave[k] = m / std::max(1e-4f, c->peak); }
                }
                { std::lock_guard<std::mutex> lk(slotLock); info.version = slotInfo[s].version + 1; slotInfo[s] = info; }
            }
            slotsDirty = false;
            ld->buildRooms(fs);
        }
    }
    std::mutex slotLock; std::unique_ptr<chip::Clip> slotFile[2]; char slotName[2][64] = {}; std::vector<std::unique_ptr<chip::Clip>> kept;
    std::map<int, std::unique_ptr<chip::Clip>> shots; ChipSlotInfo slotInfo[2] = {}; std::atomic<bool> slotsDirty{true};
    std::mutex leadInfoLock; ChipLeadInfo leadInfo{};
    std::vector<float> bufL, bufR;
    std::unique_ptr<chip::Lead> lead;
    std::mutex leadLife;               // the helper never works on a Lead that Initialize or Cleanup is replacing
    std::atomic<bool> leadQuit{false}; std::thread leadWorker;

    std::mutex yourIn; std::condition_variable yourWake; bool yourQuit = false, yourForce = false;
    std::vector<float> yourRec; float yourRate = 0; char yourName[64] = {}; unsigned yourRecVersion = 0;
    std::mutex yourOut; std::vector<float> yourFresh, yourLive; std::atomic<bool> yourReady{false}; ChipYourSoundInfo yourInfo{};
    std::atomic<double> engineRate{0};
    std::thread yourWorker;          // last: started once everything above it exists

    void knobs() { for (int i = 0; i < kcNumParams; i++) engine->p.v[i] = Globals()->GetParameter(i); }

    std::unique_ptr<chip::Engine> engine;
    UInt32 renderingBus = 0;
    frost::au::PresetList<kNumChipPresets> presets;
    float ring[kChipScopeN] = {}; std::atomic<uint32_t> ringW{0}; std::atomic<float> ringHz{0};
    std::atomic<float> vNote[8] = {}, vGain[8] = {};
    std::atomic<float> landPos{0}, orbit{0}, roomX{0}, roomZ{0.5f};
    ChipSculpt sculpt = {};          // a smooth ball until you dent it
    ChipUserWave userWave = [] { ChipUserWave w; chipWaveShape(0, w.v); return w; }();
};
} // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUMusicDeviceFactory, ChipAU)
