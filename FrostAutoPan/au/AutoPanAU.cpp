// Audio Unit (v2) effect for FL Studio: FROST: AUTO PAN (src/autopan.hpp), its own bundle FrostAutoPan.component
// (aufx FAPn FrML). Name, knobs, ranges and presets all come from autopan::kInfo / kParams / kPresets: nothing is
// retyped here. Its own AU class (not kit/pedal_au.hpp's one-line adapter) for two things that adapter cannot do yet:
// it reads FL's tempo, beat position and bar (CallHostBeatAndTempo / CallHostMusicalTimeLocation) before every block,
// and it lists factory presets. Built from the kit's shared pieces (au_effect.hpp, live_au.hpp, health.hpp).
// Window: AutoPanView.mm, in this bundle. Build: au/build.sh. Health log: ~/Library/Logs/FrostPedals/AutoPan.log.
#include "AudioUnitSDK.h"
#include "../src/autopan.hpp"
#include "ap_look.h"
#include "../../FrostSuite/kit/au_effect.hpp"
#include "../../FrostSuite/kit/live_au.hpp"
#include "../../FrostSuite/kit/health.hpp"
#include "../../FrostSuite/kit/pedal_au.hpp"   // frost::auUnit (the one Unit -> AU unit table)
#include <atomic>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

using autopan::kInfo;
// stereo out only (a panner): mono or stereo in
constexpr AUChannelInfo kIO[] = {{1, 2}, {2, 2}};

class AutoPanAU : public ausdk::AUEffectBase {
public:
    explicit AutoPanAU(AudioComponentInstance au) : ausdk::AUEffectBase(au, false) {
        CreateElements();
        Globals()->UseIndexedParameters((UInt32)kInfo.paramCount);
        for (UInt32 i = 0; i < kInfo.paramCount; i++) SetParameter(i, kInfo.params[i].def);
        frost::live::born(GetComponentInstance());
    }
    ~AutoPanAU() override { frost::live::gone(GetComponentInstance()); }

    OSStatus Initialize() override {
        OSStatus r = AUEffectBase::Initialize();
        if (r != noErr) return r;
        engine = std::make_unique<autopan::Engine>();
        engine->prepare(GetSampleRate(), (int)GetMaxFramesPerSlice());
        L.assign(GetMaxFramesPerSlice(), 0.f); R.assign(GetMaxFramesPerSlice(), 0.f);
        health.start(GetSampleRate(), GetMaxFramesPerSlice());
        return noErr;
    }
    void Cleanup() override { health.stop(); engine.reset(); AUEffectBase::Cleanup(); }
    OSStatus Reset(AudioUnitScope s, AudioUnitElement e) override { if (engine) engine->reset(); return AUEffectBase::Reset(s, e); }
    Float64 GetLatency() override { return engine ? engine->latency() / GetSampleRate() : 0.003; }
    bool SupportsTail() override { return true; }
    Float64 GetTailTime() override { return engine ? engine->tail() : 0.003; }
    UInt32 SupportedNumChannels(const AUChannelInfo **out) override { return frost::au::channelTable(kIO, out); }

    OSStatus GetParameterInfo(AudioUnitScope scope, AudioUnitParameterID id, AudioUnitParameterInfo &info) override {
        if (scope != kAudioUnitScope_Global) return kAudioUnitErr_InvalidScope;
        if (id >= kInfo.paramCount) return kAudioUnitErr_InvalidParameter;
        const frost::Param &p = kInfo.params[id];
        frost::fillParamInfo(info, p.name, p.min, p.max, p.def, frost::auUnit(p.unit));
        return noErr;
    }
    OSStatus GetParameterValueStrings(AudioUnitScope scope, AudioUnitParameterID id, CFArrayRef *out) override {
        if (scope != kAudioUnitScope_Global || id >= kInfo.paramCount || !kInfo.params[id].choices) return kAudioUnitErr_InvalidProperty;
        if (!out) return noErr;
        const frost::Param &p = kInfo.params[id];
        const int n = (int)(p.max - p.min + 1);
        CFMutableArrayRef a = CFArrayCreateMutable(nullptr, n, &kCFTypeArrayCallBacks);
        for (int i = 0; i < n; i++) { CFStringRef s = CFStringCreateWithCString(nullptr, p.choices[i], kCFStringEncodingUTF8); CFArrayAppendValue(a, s); CFRelease(s); }
        *out = a;
        return noErr;
    }

    OSStatus GetPropertyInfo(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, UInt32 &size, bool &writable) override {
        if (scope == kAudioUnitScope_Global) {
            if (id == kAudioUnitProperty_CocoaUI) { size = sizeof(AudioUnitCocoaViewInfo); writable = false; return noErr; }
            if (id == kApLookProperty) { size = sizeof(ApLook); writable = false; return noErr; }
        }
        return AUEffectBase::GetPropertyInfo(id, scope, el, size, writable);
    }
    OSStatus GetProperty(AudioUnitPropertyID id, AudioUnitScope scope, AudioUnitElement el, void *data) override {
        if (scope == kAudioUnitScope_Global && id == kAudioUnitProperty_CocoaUI) {
            CFBundleRef b = CFBundleGetBundleWithIdentifier(CFSTR(kApBundleId));
            if (!b) return kAudioUnitErr_InvalidProperty;
            auto *info = static_cast<AudioUnitCocoaViewInfo *>(data);
            info->mCocoaAUViewBundleLocation = CFBundleCopyBundleURL(b);
            info->mCocoaAUViewClass[0] = CFStringCreateWithCString(nullptr, kApViewFactoryClass, kCFStringEncodingUTF8);
            return noErr;
        }
        if (scope == kAudioUnitScope_Global && id == kApLookProperty) {
            ApLook look{pan.load(std::memory_order_relaxed), bpm.load(std::memory_order_relaxed), synced.load(std::memory_order_relaxed),
                        hits.load(std::memory_order_relaxed), step.load(std::memory_order_relaxed)};
            memcpy(data, &look, sizeof look);
            return noErr;
        }
        return AUEffectBase::GetProperty(id, scope, el, data);
    }

    OSStatus GetPresets(CFArrayRef *out) const override {
        return frost::au::factoryPresets(autopan::kPresets, autopan::kNumPresets, &autopan::Preset::name, out);
    }
    OSStatus NewFactoryPresetSet(const AUPreset &np) override {
        const int i = (int)np.presetNumber;
        if (i < 0 || i >= autopan::kNumPresets) return kAudioUnitErr_InvalidPropertyValue;
        for (UInt32 k = 0; k < kInfo.paramCount; k++) SetParameter(k, autopan::kPresets[i].v[k]);
        SetAFactoryPresetAsCurrent(np);
        PropertyChanged(kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0);
        return noErr;
    }

    OSStatus ProcessBufferLists(AudioUnitRenderActionFlags &flags, const AudioBufferList &in, AudioBufferList &out, UInt32 n) override {
        if (!engine) return kAudioUnitErr_Uninitialized;
        if (n > L.size()) return kAudioUnitErr_TooManyFramesToProcess;
        const uint64_t t0 = health.begin();
        for (UInt32 i = 0; i < kInfo.paramCount; i++) engine->set((int)i, GetParameter(i));
        // the song's clock: tempo and the beat at this block's first sample; the bar's length and where bars fall
        Float64 beat = 0, tempo = 0; bool has = CallHostBeatAndTempo(&beat, &tempo) == noErr && tempo > 1;
        UInt32 toNext = 0, den = 4; Float32 num = 4; Float64 downbeat = 0; double barBeats = 4;
        if (has && CallHostMusicalTimeLocation(&toNext, &num, &den, &downbeat) == noErr && num > 0 && den > 0) barBeats = num * 4.0 / den;
        engine->transport(has, tempo, beat, barBeats, downbeat);
        const float *ip[2]; float *op[2];
        if (!frost::au::stereoPointers(in, out, ip, op)) return noErr;
        std::copy_n(ip[0], n, L.data()); std::copy_n(ip[1], n, R.data());
        engine->process(L.data(), R.data(), (int)n);
        std::copy_n(L.data(), n, op[0]); std::copy_n(R.data(), n, op[1]);
        pan.store(engine->panNow, std::memory_order_relaxed); bpm.store(has ? (float)tempo : 0.f, std::memory_order_relaxed);
        synced.store(engine->synced() ? 1 : 0, std::memory_order_relaxed);
        hits.store((int32_t)engine->hits, std::memory_order_relaxed); step.store(engine->stepNow, std::memory_order_relaxed);
        flags &= ~kAudioUnitRenderAction_OutputIsSilence;
        health.end(t0, n);
        return noErr;
    }

private:
    std::unique_ptr<autopan::Engine> engine;
    std::vector<float> L, R;
    std::atomic<float> pan{0}, bpm{0};
    std::atomic<int32_t> synced{0}, hits{0}, step{0};
    HealthLog health{(std::string(frost::kVendor) + ": " + kInfo.name).c_str(), kInfo.shortName};
};
}  // namespace

AUSDK_COMPONENT_ENTRY(ausdk::AUBaseFactory, AutoPanAU)
