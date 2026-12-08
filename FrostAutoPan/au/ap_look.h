#pragma once
// FROST: AUTO PAN -- what the window asks the plugin for (one custom property), and the window's class names.
#include <cstdint>

enum : uint32_t { kApLookProperty = 70100 };   // global scope, read-only: an ApLook
struct ApLook {
    float pan;        // -1 left .. +1 right: where the sound is right now
    float bpm;        // the song's tempo as FL gives it (0: none)
    int32_t synced;   // 1 when the pan follows the song's beat
    int32_t hits;     // hits heard so far (ping-pong), for the window's step count
    int32_t step;     // the walk's step now (ping-pong)
};

#define kApViewFactoryClass "FrostAutoPanViewFactory_1"
#define kApBundleId "com.frostmilano.autopan"
