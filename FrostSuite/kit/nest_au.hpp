#pragma once
// FROST SUITE KIT: a Frost plugin played INSIDE another Frost plugin (SUITE.md rule 1 and 2).
// His ask, 2026-12-07: fewer, bigger plugins -- FROST CHIP holds every instrument, FROST CAB every guitar effect, FROST
// VOICE every vocal effect (with the amps and distortion pedals) -- while every old plugin stays installed, because he
// doubts a saved FL project can be re-pointed. So a merged plugin does not carry a second build of a piece: it OPENS the
// installed piece (AudioComponentInstanceNew on its type/subtype/FrML) and plays it inside itself. The sound is the
// piece's own by construction (the very same binary), its window is its own window, and a fix to the piece reaches every
// merged plugin that holds it on the next load. Nothing is copied or retyped.
//
//   frost::nest::Piece p{"EQ", 'aufx', 'FrEQ'};
//   p.open();                                    // main thread: false when the piece is not installed
//   p.prepare(sr, maxFrames, outer);             // after the outer's Initialize: formats, max frames, host callbacks
//   p.process(L, R, n, ts);                      // an effect, in place (render thread)
//   p.midi(status, d1, d2, offset); p.render(L, R, n, ts);   // an instrument: its MIDI first, then its sound
//   CFPropertyListRef s = p.copyState(); p.setState(s);      // the piece's own ClassInfo, inside the outer's
//   p.latency(); p.tail(); p.close();
//
// HOST CALLBACKS: a piece asks its host for the tempo and the transport (Frost Vocals' echo follows FL's tempo). The
// outer passes itself to prepare(); the piece's questions go to the outer's own host through frost::nest::forward<>.
//
// A merged plugin that holds pieces must be loaded where they are installed; a piece that is missing plays nothing and
// its page says so (the window, kit/nest_view.h). Build: AudioToolbox, CoreFoundation; the AUSDK for forward<>.
#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include "AudioUnitSDK.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace frost::nest {

inline constexpr OSType kManufacturer = 'FrML';

namespace detail {
// the AUBase's own host-callback callers are protected; this opens them to the kit (never instantiated, never a copy)
struct HostAccess : ausdk::AUBase {
    using ausdk::AUBase::CallHostBeatAndTempo;
    using ausdk::AUBase::CallHostMusicalTimeLocation;
    using ausdk::AUBase::CallHostTransportState;
};
inline OSStatus beat(void *u, Float64 *b, Float64 *t) {
    auto *a = static_cast<ausdk::AUBase *>(u);
    return (a->*(&HostAccess::CallHostBeatAndTempo))(b, t);
}
inline OSStatus musical(void *u, UInt32 *off, Float32 *num, UInt32 *den, Float64 *down) {
    auto *a = static_cast<ausdk::AUBase *>(u);
    return (a->*(&HostAccess::CallHostMusicalTimeLocation))(off, num, den, down);
}
inline OSStatus transport(void *u, Boolean *playing, Boolean *changed, Float64 *at, Boolean *cycling, Float64 *start, Float64 *end) {
    auto *a = static_cast<ausdk::AUBase *>(u);
    return (a->*(&HostAccess::CallHostTransportState))(playing, changed, at, cycling, start, end);
}
}  // namespace detail

// One installed Frost plugin, played inside another.
struct Piece {
    const char *label;          // its word on the merged window's strip
    OSType type, subtype;       // 'aufx' / 'aumu', its four-letter code
    AudioUnit unit = nullptr;
    std::atomic<bool> ready{false};   // opened and initialized: the render thread plays it only then
    UInt32 inCh = 0, outCh = 2;

    Piece(const char *l, OSType t, OSType s) : label(l), type(t), subtype(s) {}
    Piece(const Piece &) = delete;
    Piece &operator=(const Piece &) = delete;
    ~Piece() { close(); }

    bool instrument() const { return type == kAudioUnitType_MusicDevice; }
    AudioComponentDescription desc() const { return {type, subtype, kManufacturer, 0, 0}; }
    bool installed() const { AudioComponentDescription d = desc(); return AudioComponentFindNext(nullptr, &d) != nullptr; }
    bool isOpen() const { return unit != nullptr; }

    // main thread. False when the piece is not installed or will not open.
    bool open() {
        if (unit) return true;
        AudioComponentDescription d = desc();
        AudioComponent c = AudioComponentFindNext(nullptr, &d);
        if (!c || AudioComponentInstanceNew(c, &unit) != noErr) { unit = nullptr; return false; }
        return true;
    }

    // after the outer is initialized (its rate and block size are known). An effect takes stereo in, or mono if that is
    // all it takes; every piece gives stereo out (mono out is spread to both sides).
    bool prepare(double sampleRate, UInt32 maxFrames, ausdk::AUBase *outer) {
        ready.store(false);
        if (!unit) return false;
        AudioUnitUninitialize(unit);
        UInt32 mf = maxFrames;
        AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &mf, sizeof mf);
        if (outer) {
            HostCallbackInfo cb{};
            cb.hostUserData = outer;
            cb.beatAndTempoProc = detail::beat;
            cb.musicalTimeLocationProc = detail::musical;
            cb.transportStateProc = detail::transport;
            AudioUnitSetProperty(unit, kAudioUnitProperty_HostCallbacks, kAudioUnitScope_Global, 0, &cb, sizeof cb);
        }
        L.assign(maxFrames, 0.f); R.assign(maxFrames, 0.f);
        auto fmt = [&](UInt32 ch) {
            AudioStreamBasicDescription f{};
            f.mSampleRate = sampleRate; f.mFormatID = kAudioFormatLinearPCM;
            f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved;
            f.mBytesPerPacket = f.mBytesPerFrame = 4; f.mFramesPerPacket = 1; f.mChannelsPerFrame = ch; f.mBitsPerChannel = 32;
            return f;
        };
        const UInt32 ins[] = {2, 1}, outs[] = {2, 1};
        for (UInt32 i : instrument() ? std::vector<UInt32>{0} : std::vector<UInt32>(std::begin(ins), std::end(ins)))
            for (UInt32 o : outs) {
                AudioStreamBasicDescription fo = fmt(o);
                if (AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &fo, sizeof fo) != noErr) continue;
                if (i) {
                    AudioStreamBasicDescription fi = fmt(i);
                    if (AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &fi, sizeof fi) != noErr) continue;
                    AURenderCallbackStruct rc{feedProc, this};
                    AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &rc, sizeof rc);
                }
                if (AudioUnitInitialize(unit) == noErr) { inCh = i; outCh = o; ready.store(true); return true; }
            }
        return false;
    }
    void reset() { if (unit) AudioUnitReset(unit, kAudioUnitScope_Global, 0); }

    // render thread: an effect in place on L/R (R may equal L for mono)
    OSStatus process(float *ioL, float *ioR, UInt32 n, const AudioTimeStamp &ts) {
        if (!ready.load(std::memory_order_acquire) || n > L.size()) return kAudioUnitErr_Uninitialized;
        feed[0] = ioL; feed[1] = ioR;
        OSStatus e = pull(n, ts);
        if (e == noErr) {
            std::memcpy(ioL, L.data(), n * sizeof(float));
            if (ioR != ioL) std::memcpy(ioR, outCh > 1 ? R.data() : L.data(), n * sizeof(float));
        }
        return e;
    }
    // render thread: an instrument, its sound ADDED to L/R (its MIDI handed to midi() first)
    OSStatus render(float *outL, float *outR, UInt32 n, const AudioTimeStamp &ts) {
        if (!ready.load(std::memory_order_acquire) || n > L.size()) return kAudioUnitErr_Uninitialized;
        OSStatus e = pull(n, ts);
        if (e == noErr) {
            const float *r = outCh > 1 ? R.data() : L.data();
            for (UInt32 i = 0; i < n; i++) { outL[i] += L[i]; outR[i] += r[i]; }
        }
        return e;
    }
    void midi(UInt32 status, UInt32 d1, UInt32 d2, UInt32 offset) {
        if (ready.load(std::memory_order_acquire)) MusicDeviceMIDIEvent(unit, status, d1, d2, offset);
    }

    Float64 latency() const { return get64(kAudioUnitProperty_Latency); }
    Float64 tail() const { return get64(kAudioUnitProperty_TailTime); }

    // its own saved state (+1, or nullptr); the outer keeps it inside its own
    CFPropertyListRef copyState() const {
        if (!unit) return nullptr;
        CFPropertyListRef s = nullptr; UInt32 sz = sizeof s;
        if (AudioUnitGetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &s, &sz) != noErr) return nullptr;
        return s;
    }
    bool setState(CFPropertyListRef s) {
        if (!unit || !s) return false;
        if (AudioUnitSetProperty(unit, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0, &s, sizeof s) != noErr) return false;
        AudioUnitParameter all{unit, kAUParameterListener_AnyParameter, kAudioUnitScope_Global, 0};
        AUParameterListenerNotify(nullptr, nullptr, &all);   // its own window reads every knob again
        return true;
    }

    // its parameters (global scope), for a merged plugin that offers them to the host for automation
    std::vector<AudioUnitParameterID> parameterIds() const {
        std::vector<AudioUnitParameterID> ids;
        if (!unit) return ids;
        UInt32 sz = 0;
        if (AudioUnitGetPropertyInfo(unit, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &sz, nullptr) != noErr || !sz) return ids;
        ids.resize(sz / sizeof(AudioUnitParameterID));
        if (AudioUnitGetProperty(unit, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &sz) != noErr) ids.clear();
        return ids;
    }

    void close() {
        ready.store(false);
        if (!unit) return;
        AudioUnitUninitialize(unit);
        AudioComponentInstanceDispose(unit);
        unit = nullptr;
    }

private:
    std::vector<float> L, R;
    const float *feed[2] = {nullptr, nullptr};

    Float64 get64(AudioUnitPropertyID id) const {
        Float64 v = 0; UInt32 sz = sizeof v;
        if (unit) AudioUnitGetProperty(unit, id, kAudioUnitScope_Global, 0, &v, &sz);
        return v;
    }
    OSStatus pull(UInt32 n, const AudioTimeStamp &ts) {
        struct { AudioBufferList list; AudioBuffer second; } b{};
        b.list.mNumberBuffers = outCh;
        b.list.mBuffers[0] = {1, n * (UInt32)sizeof(float), L.data()};
        if (outCh > 1) b.list.mBuffers[1] = {1, n * (UInt32)sizeof(float), R.data()};
        AudioUnitRenderActionFlags flags = 0;
        return AudioUnitRender(unit, &flags, &ts, 0, n, &b.list);
    }
    // the piece pulls its input: the outer's sound, mono pieces get the two sides averaged
    static OSStatus feedProc(void *ref, AudioUnitRenderActionFlags *, const AudioTimeStamp *, UInt32, UInt32 n, AudioBufferList *io) {
        auto *p = static_cast<Piece *>(ref);
        if (!p->feed[0]) return kAudioUnitErr_NoConnection;
        for (UInt32 c = 0; c < io->mNumberBuffers; c++) {
            auto *d = static_cast<float *>(io->mBuffers[c].mData);
            if (io->mNumberBuffers == 1 && p->feed[1] && p->feed[1] != p->feed[0]) {
                if (!d) { io->mBuffers[c].mData = d = p->L.data(); }   // never happens with the SDK's own buffers
                for (UInt32 i = 0; i < n; i++) d[i] = 0.5f * (p->feed[0][i] + p->feed[1][i]);
            } else {
                const float *s = p->feed[std::min<UInt32>(c, 1)];
                if (!d) io->mBuffers[c].mData = const_cast<float *>(s);
                else std::memcpy(d, s, n * sizeof(float));
            }
            io->mBuffers[c].mDataByteSize = n * sizeof(float);
        }
        return noErr;
    }
};

// ---- a merged plugin's saved state: its own (the SDK's) plus each piece's, under "frost-pieces" keyed by code

inline CFStringRef codeString(OSType c) {
    char s[5] = {(char)(c >> 24), (char)(c >> 16), (char)(c >> 8), (char)c, 0};
    return CFStringCreateWithCString(nullptr, s, kCFStringEncodingASCII);
}
inline const CFStringRef kPiecesKey = CFSTR("frost-pieces");

// adds every open piece's state to the outer's (a mutable copy of `own`, which is released). Returns the new state (+1).
template <class Pieces>
inline CFPropertyListRef saveWithPieces(CFPropertyListRef own, Pieces &pieces) {
    if (!own || CFGetTypeID(own) != CFDictionaryGetTypeID()) return own;
    CFMutableDictionaryRef d = CFDictionaryCreateMutableCopy(nullptr, 0, (CFDictionaryRef)own);
    CFRelease(own);
    CFMutableDictionaryRef ps = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    for (auto &p : pieces) {
        CFPropertyListRef s = p->copyState();
        if (!s) continue;
        CFStringRef k = codeString(p->subtype);
        CFDictionarySetValue(ps, k, s);
        CFRelease(k); CFRelease(s);
    }
    CFDictionarySetValue(d, kPiecesKey, ps);
    CFRelease(ps);
    return d;
}
// the pieces' states inside a saved outer state (not retained; nullptr if none)
inline CFDictionaryRef piecesIn(CFPropertyListRef own) {
    if (!own || CFGetTypeID(own) != CFDictionaryGetTypeID()) return nullptr;
    CFTypeRef v = CFDictionaryGetValue((CFDictionaryRef)own, kPiecesKey);
    return v && CFGetTypeID(v) == CFDictionaryGetTypeID() ? (CFDictionaryRef)v : nullptr;
}
inline CFPropertyListRef stateFor(CFDictionaryRef pieces, OSType code) {
    if (!pieces) return nullptr;
    CFStringRef k = codeString(code);
    CFPropertyListRef s = CFDictionaryGetValue(pieces, k);
    CFRelease(k);
    return s;
}

// ---- what the merged window (kit/nest_view.h) asks of its plugin; every call on the main thread
struct Host {
    virtual ~Host() {}
    virtual const char *title() const = 0;
    virtual int count() const = 0;
    virtual const char *label(int i) const = 0;
    virtual bool switchable(int i) const = 0;   // has its own on/off lamp on the strip
    virtual bool isOn(int i) const = 0;
    virtual void setOn(int i, bool on) = 0;
    virtual int selected() const = 0;
    virtual void select(int i) = 0;             // its page is shown (and, in an instrument, it is the one that plays)
    virtual bool installed(int i) const = 0;
    virtual AudioUnit unitFor(int i) = 0;       // its open unit, opened now if need be; nullptr: the host's own page, or missing
    virtual void *ownView(int i) { (void)i; return nullptr; }   // the host's own page (a retained NSView, CFBridgingRetain), or nullptr
};
inline constexpr AudioUnitPropertyID kHostProperty = 64990;   // the window asks for the Host* (a pointer, global scope)

}  // namespace frost::nest
