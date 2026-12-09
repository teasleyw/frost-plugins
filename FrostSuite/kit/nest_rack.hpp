#pragma once
// FROST SUITE KIT: a merged EFFECT -- installed Frost effects played in series inside one plugin, each with its own lamp,
// its own knobs (for FL's automation) and its own window under the strip (kit/nest_view.h). Moved here 2026-12-08 out of
// FrostVoice/au/VoiceAU.mm when Frost Booth (Voice Booth + Booth Sheet + Sampler Mic) became the second plugin made this
// way, so the two are ONE body, not a copy (SUITE.md rule 1). Frost Chip's pages are an instrument and keep their own.
//
//   #define FROST_NEST_VIEW_CLASS FrostVoiceNestView_1        // unique per bundle
//   #define FROST_NEST_FACTORY_CLASS FrostVoiceNestFactory_1
//   #include "../../FrostSuite/kit/au_effect.hpp"
//   #include "../../FrostSuite/kit/nest_view.h"
//   #include "../../FrostSuite/kit/nest_rack.hpp"
//   struct VoiceSpec {
//       static constexpr frost::nest::Block kBlocks[] = {{"Tune", 'aufx', 'FTne'}, ...};   // signal order; ONLY APPEND
//       static constexpr const char *kTitle = "FROST VOICE";
//       static constexpr const char *kViewFactory = "FrostVoiceNestFactory_1";
//       static CFStringRef bundleId() { return CFSTR("com.frostmilano.frostvoice"); }
//   };
//   class FrostVoiceAU : public frost::nest::EffectRack<VoiceSpec> { using EffectRack::EffectRack; };
//   AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, FrostVoiceAU)
//
// SIGNAL: kBlocks order, each block only while its lamp is on (all off = the input untouched).
// PARAMETER IDS: 0..count-1 the blocks' lamps; block b's own knob k is 10000*(b+1) + k (its own id).
// STATE: the lamps and the shown page, plus each block's own saved state (its ClassInfo) under "frost-pieces".
#include "au_effect.hpp"
#include "nest_au.hpp"
#include <AudioToolbox/AudioUnitUtilities.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace frost::nest {

// one block of a rack: its word on the strip (the plugin's own name), its type and four-letter code, and whether its lamp
// is on in a fresh plugin (Frost Voice: all off; Frost Booth: the two that only listen)
struct Block { const char *label; OSType type, code; bool on = false; };

template <class Spec>
class EffectRack : public ausdk::AUEffectBase, public Host {
public:
    static constexpr int kCount = (int)std::size(Spec::kBlocks);
    static constexpr AudioUnitParameterID kStride = 10000;
    static AudioUnitParameterID outerId(int b, AudioUnitParameterID own) { return kStride * (AudioUnitParameterID)(b + 1) + own; }

    explicit EffectRack(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        for (int b = 0; b < kCount; b++) {
            AUEffectBase::SetParameter((AudioUnitParameterID)b, Spec::kBlocks[b].on ? 1.f : 0.f);
            pieces.push_back(std::make_unique<Piece>(Spec::kBlocks[b].label, Spec::kBlocks[b].type, Spec::kBlocks[b].code));
            Piece &p = *pieces.back();
            have.push_back(p.open());
            if (have.back())
                for (AudioUnitParameterID id : p.parameterIds())
                    if (id < kStride) { ids.push_back(outerId(b, id)); owner[outerId(b, id)] = {b, id}; }
        }
        frost::live::born(GetComponentInstance());
    }
    ~EffectRack() override {
        frost::live::gone(GetComponentInstance());
        for (auto &p : pieces) p->close();
    }

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        for (auto &p : pieces) p->prepare(GetSampleRate(), GetMaxFramesPerSlice(), this);
        return noErr;
    }
    void Cleanup() override { for (auto &p : pieces) p->ready.store(false); AUEffectBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override {
        for (auto &p : pieces) p->reset();
        return AUEffectBase::Reset(s, e);
    }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override { return frost::au::monoStereoChannels(out); }
    Float64 GetLatency() override {
        Float64 s = 0;
        for (int b = 0; b < kCount; b++) if (on(b)) s += pieces[b]->latency();
        return s;
    }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override {
        Float64 t = 0.05;
        for (int b = 0; b < kCount; b++) if (on(b)) t = std::max(t, pieces[b]->tail());
        return t;
    }

    // ---- parameters: the lamps, then every block's own knobs
    OSStatus GetParameterList(AudioUnitScope scope, AudioUnitParameterID *list, UInt32 &n) override {
        if (scope != kAudioUnitScope_Global) { n = 0; return noErr; }
        n = (UInt32)(kCount + ids.size());
        if (list) {
            for (int b = 0; b < kCount; b++) list[b] = (AudioUnitParameterID)b;
            for (size_t i = 0; i < ids.size(); i++) list[kCount + i] = ids[i];
        }
        return noErr;
    }
    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id < (AudioUnitParameterID)kCount) {
            std::string nm = std::string(Spec::kBlocks[id].label) + ": On";
            frost::fillParamInfo(info, nm.c_str(), 0, 1, Spec::kBlocks[id].on ? 1 : 0, kAudioUnitParameterUnit_Boolean);
            return noErr;
        }
        auto it = owner.find(id);
        if (it == owner.end()) return kAudioUnitErr_InvalidParameter;
        auto [b, own] = it->second;
        UInt32 sz = sizeof info;
        OSStatus e = AudioUnitGetProperty(pieces[b]->unit, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, own, &info, &sz);
        if (e != noErr) return e;
        CFStringRef inner = (info.flags & kAudioUnitParameterFlag_HasCFNameString) ? info.cfNameString : nullptr;
        CFStringRef nm = inner ? CFStringCreateWithFormat(nullptr, nullptr, CFSTR("%s: %@"), Spec::kBlocks[b].label, inner)
                               : CFStringCreateWithFormat(nullptr, nullptr, CFSTR("%s: %s"), Spec::kBlocks[b].label, info.name);
        if (inner && (info.flags & kAudioUnitParameterFlag_CFNameRelease)) CFRelease(inner);
        info.flags &= ~(kAudioUnitParameterFlag_CFNameRelease | kAudioUnitParameterFlag_HasCFNameString);
        ausdk::AUBase::FillInParameterName(info, nm, true);
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        auto it = owner.find(id);
        if (scope != kAudioUnitScope_Global || it == owner.end()) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        UInt32 sz = sizeof(CFArrayRef);
        return AudioUnitGetProperty(pieces[it->second.first]->unit, kAudioUnitProperty_ParameterValueStrings,
                                    kAudioUnitScope_Global, it->second.second, out, &sz);
    }
    OSStatus GetParameter(AudioUnitParameterID id, AudioUnitScope scope, AudioUnitElement el, Float32 &v) override {
        auto it = owner.find(id);
        if (scope == kAudioUnitScope_Global && it != owner.end())
            return AudioUnitGetParameter(pieces[it->second.first]->unit, it->second.second, kAudioUnitScope_Global, 0, &v);
        return AUEffectBase::GetParameter(id, scope, el, v);
    }
    OSStatus SetParameter(AudioUnitParameterID id, AudioUnitScope scope, AudioUnitElement el, Float32 v, UInt32 frames) override {
        auto it = owner.find(id);
        if (scope == kAudioUnitScope_Global && it != owner.end())
            return AudioUnitSetParameter(pieces[it->second.first]->unit, it->second.second, kAudioUnitScope_Global, 0, v, frames);
        if (scope == kAudioUnitScope_Global && id >= (AudioUnitParameterID)kCount) return kAudioUnitErr_InvalidParameter;
        return AUEffectBase::SetParameter(id, scope, el, v, frames);
    }

    // ---- state: the lamps and the page, plus every block's own
    OSStatus SaveState(CFPropertyListRef *out) override {
        OSStatus e = AUEffectBase::SaveState(out);
        if (e != noErr) return e;
        *out = saveWithPieces(*out, pieces);
        if (CFGetTypeID(*out) == CFDictionaryGetTypeID()) {
            CFNumberRef pg = CFNumberCreate(nullptr, kCFNumberIntType, &page);
            CFDictionarySetValue((CFMutableDictionaryRef)*out, pageKey(), pg);
            CFRelease(pg);
        }
        return noErr;
    }
    OSStatus RestoreState(CFPropertyListRef s) override {
        OSStatus e = AUEffectBase::RestoreState(s);
        if (e != noErr) return e;
        CFDictionaryRef ps = piecesIn(s);
        for (int b = 0; b < kCount; b++)
            if (CFPropertyListRef st = stateFor(ps, Spec::kBlocks[b].code)) pieces[b]->setState(st);
        if (CFTypeRef pg = CFDictionaryGetValue((CFDictionaryRef)s, pageKey()); pg && CFGetTypeID(pg) == CFNumberGetTypeID())
            CFNumberGetValue((CFNumberRef)pg, kCFNumberIntType, &page);
        page = std::clamp(page, 0, kCount - 1);
        PropertyChanged(kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0);
        return noErr;
    }

    // ---- the window: the strip and each block's own window (kit/nest_view.h, in the rack's bundle)
    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kHostProperty) { size = sizeof(Host *); writable = false; return noErr; }
            if (id == kAudioUnitProperty_ParameterStringFromValue) { size = sizeof(AudioUnitParameterStringFromValue); writable = false; return noErr; }
            if (id == kAudioUnitProperty_ParameterValueFromString) { size = sizeof(AudioUnitParameterValueFromString); writable = false; return noErr; }
        }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef bundle = CFBundleGetBundleWithIdentifier(Spec::bundleId());
            if (!bundle) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(bundle);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, Spec::kViewFactory, kCFStringEncodingUTF8);
            return noErr;
        }
        // a block's knob that shows its value as words (Booth Reverb's, say): the block's own words, asked of the block
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_ParameterStringFromValue) {
            auto *q = static_cast<AudioUnitParameterStringFromValue *>(data);
            auto it = owner.find(q->inParamID);
            if (it == owner.end()) return AUEffectBase::GetProperty(id, scope, el, data);
            AudioUnitParameterStringFromValue inner = *q; inner.inParamID = it->second.second;
            UInt32 sz = sizeof inner;
            OSStatus e = AudioUnitGetProperty(pieces[it->second.first]->unit, id, scope, 0, &inner, &sz);
            q->outString = e == noErr ? inner.outString : nullptr;
            return e;
        }
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_ParameterValueFromString) {
            auto *q = static_cast<AudioUnitParameterValueFromString *>(data);
            auto it = owner.find(q->inParamID);
            if (it == owner.end()) return AUEffectBase::GetProperty(id, scope, el, data);
            AudioUnitParameterValueFromString inner = *q; inner.inParamID = it->second.second;
            UInt32 sz = sizeof inner;
            OSStatus e = AudioUnitGetProperty(pieces[it->second.first]->unit, id, scope, 0, &inner, &sz);
            if (e == noErr) q->outValue = inner.outValue;
            return e;
        }
        if (scope == kAudioUnitScope_Global && id == kHostProperty) {
            *static_cast<Host **>(data) = this;
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }

    // ---- sound
    OSStatus Render(AudioUnitRenderActionFlags &flags, const AudioTimeStamp &ts, UInt32 n) override {
        stamp = ts;
        return AUEffectBase::Render(flags, ts, n);
    }
    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        const float *ip[2]; float *op[2];
        if (!frost::au::stereoPointers(in, out, ip, op)) return noErr;
        for (int c = 0; c < (op[1] == op[0] ? 1 : 2); c++) if (op[c] != ip[c]) std::memcpy(op[c], ip[c], n * sizeof(float));
        for (int b = 0; b < kCount; b++)
            if (on(b)) pieces[b]->process(op[0], op[1], n, stamp);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        return noErr;
    }

    // ---- frost::nest::Host
    const char *title() const override { return Spec::kTitle; }
    int count() const override { return kCount; }
    const char *label(int i) const override { return Spec::kBlocks[i].label; }
    bool switchable(int) const override { return true; }
    bool isOn(int i) const override { return on(i); }
    void setOn(int i, bool v) override {
        AUEffectBase::SetParameter((AudioUnitParameterID)i, v ? 1.f : 0.f);
        AudioUnitEvent ev{}; ev.mEventType = kAudioUnitEvent_ParameterValueChange;
        ev.mArgument.mParameter = {GetComponentInstance(), (AudioUnitParameterID)i, kAudioUnitScope_Global, 0};
        AUEventListenerNotify(nullptr, nullptr, &ev);
        PropertyChanged(kAudioUnitProperty_Latency, kAudioUnitScope_Global, 0);
    }
    int selected() const override { return page; }
    void select(int i) override { page = std::clamp(i, 0, kCount - 1); }
    bool installed(int i) const override { return have[i]; }
    AudioUnit unitFor(int i) override { return have[i] ? pieces[i]->unit : nullptr; }

private:
    static CFStringRef pageKey() { return CFSTR("frost-page"); }
    bool on(int b) const { return const_cast<EffectRack *>(this)->Globals()->GetParameter((AudioUnitParameterID)b) >= 0.5f; }

    std::vector<std::unique_ptr<Piece>> pieces;
    std::vector<bool> have;
    std::vector<AudioUnitParameterID> ids;
    std::map<AudioUnitParameterID, std::pair<int, AudioUnitParameterID>> owner;
    AudioTimeStamp stamp{};
    int page = 0;
};

}  // namespace frost::nest
