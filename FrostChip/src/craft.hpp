// CRAFT and CHAOS, the LEAD DESK's big buttons (au/ChipDesk.mm): a new sound made from the parts. CRAFT picks parts that
// go together -- a one-shot, a chip wave or both, a playable shape, sometimes a chord or the waterfall, a little of the
// rack; CHAOS takes every part anywhere in its range. Both keep what a sound load keeps (the picture, the 3D view, the
// drum kit: chipKeptOnLoad) and, with LOCK on, the whole FX rack. Kept apart from the window so tools/lead_test.cpp can
// play hundreds of them through the real engine and prove none is silent, none goes over full scale, and they sit at
// the loudness of the factory sounds.
#pragma once
#include "chip_params.h"
#include "oneshots.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace chip {

// VOLUME's first guess for a crafted sound (src/craft_measure.hpp then plays the sound and sets VOLUME from what it
// measured; this guess is what it starts from): so it comes out at the loudness of the factory sounds: the parts that pile notes up (a
// chord, the waterfall, a second slot, the squeeze) come down, the thin ones (a slot alone, a band pass) come up.
// Fitted 2026-11-30 to 600 crafted sounds played through the real engine (lead_test craftprobe): before it, CRAFT spread
// from -28 to -15 dB with a chord on the waterfall the loudest; after it, on 300 seeds it was not fitted on, CRAFT's
// middle 80% is -26.6..-17.3 dB against the older instruments' -27.6..-17.9 and no peak passes 0.9. VOLUME is the last
// gain in the chain, so a dB here is a dB out. tools/lead_test.cpp section 12 holds it (with its control).
inline float craftVolume(const float *v) {
    double db = 0;
    if (v[kcChord] >= 0.5f) db -= 3;
    if (v[kcFall] >= 0.5f) db -= 2.5;
    // the slot alone: a one-shot sits lower than the chip -- but not under a chord or the waterfall, which already pile it up
    if (v[kcBlend] >= 100 && v[kcChord] < 0.5f && v[kcFall] < 0.5f) db += 2.5;
    const int f = (int)std::lround(v[kcFilter]);
    if (f == 3) db += 8; else if (f == 2) db += 2;                      // BAND PASS keeps one band, HIGH PASS loses the note
    // ...and RESONANCE gives it back as a ringing peak: 3000 crafted sounds (2026-11-30) had all five that passed full
    // scale on a high-resonance band or high pass (BAND PASS 63 % at +8 dB peaked 1.40)
    if (f == 3) db -= std::min(7.0, 0.12 * v[kcFilterRes]); else if (f == 2) db -= std::min(6.0, 0.1 * v[kcFilterRes]);
    if (v[kcFxComp] >= 0.5f) db -= 1.5;
    if ((int)std::lround(v[kcWave]) == 3 && v[kcBlend] < 100) db -= 3;  // NOISE
    if (v[kcSmpB] >= kChipSlotFirstShot) db -= 2;                       // two one-shots add their peaks
    return (float)std::min(200.0, 100 * std::pow(10.0, db / 20));
}

// `now`: every control's value as it is; `v` (kcNumParams): the new sound
inline void craftValues(std::mt19937 &rng, const float *now, bool chaos, float *v) {
    auto rnd = [&](float a, float b) { return a + (b - a) * std::uniform_real_distribution<float>(0, 1)(rng); };
    auto coin = [&](float p) { return std::uniform_real_distribution<float>(0, 1)(rng) < p; };
    auto pick = [&](int n) { return std::uniform_int_distribution<int>(0, std::max(1, n) - 1)(rng); };
    const bool lockFx = now[kcFxLock] >= 0.5f;
    for (int p = 0; p < kcNumParams; p++) v[p] = chipKeptOnLoad(p) || (lockFx && chipRackParam(p)) ? now[p] : kChipParams[p].def;

    static const int synthWaves[6] = {0, 1, 2, 4, 5, 9};      // PULSE, TRIANGLE, SAW, GENESIS FM, GAME BOY, SUPER
    const bool sampled = coin(chaos ? 0.6f : 0.65f);
    v[kcWave] = chaos ? pick(10) : synthWaves[pick(6)];
    v[kcCrunch] = coin(chaos ? 0.5f : 0.25f) ? 1 : 0; v[kcDuty] = pick(4);
    v[kcSuperDetune] = rnd(15, chaos ? 100 : 55); v[kcSuperMix] = rnd(30, 85);
    v[kcFmAlgo] = pick(8); v[kcFmRatioA] = pick(chaos ? 12 : 6); v[kcFmRatioB] = 1 + pick(4); v[kcFmRatioC] = 1 + pick(6); v[kcFmDepth] = rnd(10, chaos ? 90 : 50); v[kcFmFall] = rnd(0, 1500);
    v[kcWaveShape] = pick(8);
    v[kcAttack] = chaos ? rnd(0, 800) : (coin(0.7f) ? rnd(1, 30) : rnd(80, 500));
    v[kcDecay] = rnd(150, chaos ? 4000 : 2000); v[kcSustain] = rnd(chaos ? 0 : 35, 100); v[kcRelease] = rnd(80, chaos ? 3000 : 1400);
    v[kcVibDepth] = coin(0.5f) ? rnd(5, chaos ? 80 : 25) : 0; v[kcVibDelay] = rnd(100, 500); v[kcDetune] = coin(0.4f) ? rnd(3, 15) : 0;
    if (sampled) {                                           // a one-shot leads: keys, plucks and pads most, bass less
        static const int famWeights[5] = {3, 3, 1, 3, 3}; int tot = 0; for (int w : famWeights) tot += w;
        int k = pick(tot), fam = 0; while (k >= famWeights[fam]) k -= famWeights[fam++];
        std::vector<int> in; for (int i = 0; i < (int)kNumOneShots; i++) if (kChipOneShots[i].family == fam) in.push_back(i);
        v[kcSmpA] = kChipSlotFirstShot + in[pick((int)in.size())];
        v[kcBlend] = coin(0.5f) ? 100 : rnd(55, 90);
        if (coin(chaos ? 0.5f : 0.25f)) { v[kcSmpB] = kChipSlotFirstShot + pick((int)kNumOneShots); v[kcSmpBOct] = coin(0.5f) ? 1 : -1; v[kcSmpBLevel] = rnd(40, 80); }
        v[kcSmpDecay] = rnd(600, 3000); v[kcSmpSustain] = rnd(0, 70); v[kcSmpRelease] = rnd(200, 1200); v[kcSmpAttack] = coin(0.2f) ? rnd(50, 400) : 2;
        v[kcSmpALoop] = kChipOneShots[(int)v[kcSmpA] - kChipSlotFirstShot].family == 3 ? 1 : 0;      // a pad holds
        // a reversed one-shot that dies away opens on its own silent tail: only a pad, which holds, is played backwards
        if (chaos) { v[kcSmpARev] = v[kcSmpALoop] >= 0.5f && coin(0.4f) ? 1 : 0; v[kcSmpATune] = coin(0.3f) ? (float)(pick(3) * 12 - 12) : 0; }
    } else if (coin(0.3f)) { v[kcSmpA] = kChipSlotFirstShot + pick((int)kNumOneShots); v[kcBlend] = rnd(20, 50); }  // the chip leads, a one-shot under it
    else v[kcBlend] = 0;
    if (coin(chaos ? 0.5f : 0.3f)) {
        static const int good[7] = {0, 1, 3, 4, 5, 7, 8};      // MAJOR, MINOR, MAJOR 7, MINOR 7, SUS 2, ADD 9, MINOR 9
        v[kcChord] = 1; v[kcChordType] = chaos ? pick(12) : good[pick(7)]; v[kcChordMode] = chaos ? pick(3) : (coin(0.7f) ? 0 : 1);
        v[kcChordVoicing] = pick(4); v[kcChordProg] = pick((int)kNumProgs); v[kcStrum] = coin(0.4f) ? 1 : 0; v[kcStrumTime] = rnd(10, 80);
    }
    if (coin(chaos ? 0.45f : 0.2f)) { v[kcFall] = 1; v[kcFallRate] = 1 + pick(4); v[kcFallDir] = pick(5); v[kcFallOct] = 1 + pick(3); v[kcFallRing] = 2 + pick(8); }
    if (coin(chaos ? 0.5f : 0.35f)) {                       // a HIGH PASS or BAND PASS stays where the notes are, or it keeps nothing
        v[kcFilter] = chaos ? 1 + pick(4) : 1; const int f = (int)v[kcFilter];
        // (HIGH PASS 150 Hz..1 kHz: above that a sine or a triangle on middle C has nothing left -- au_check met one at -78 dB)
        const float lo = f == 3 ? 300.f : f == 2 ? 150.f : 800.f, hi = f == 3 ? 3000.f : f == 2 ? 1000.f : 12000.f;
        v[kcFilterCut] = std::exp(rnd(std::log(lo), std::log(hi))); v[kcFilterRes] = rnd(0, chaos ? 80 : 35);
    }
    if (coin(0.3f)) v[kcTape] = rnd(10, chaos ? 90 : 45);
    if (coin(chaos ? 0.4f : 0.18f)) { v[kcTexture] = 1 + pick(7); v[kcTextureLevel] = rnd(20, 45); }
    if (!lockFx) {
        if (coin(chaos ? 0.6f : 0.45f)) { v[kcFxDelay] = 1; v[kcFxDelayTime] = pick(chaos ? 7 : 5); v[kcFxDelayMix] = rnd(12, chaos ? 60 : 32); v[kcFxDelayFeedback] = rnd(15, chaos ? 85 : 50); v[kcFxDelayPing] = coin(0.4f) ? 1 : 0; }
        if (coin(chaos ? 0.7f : 0.65f)) { v[kcFxReverb] = 1; v[kcFxReverbRoom] = pick(4); v[kcFxReverbMix] = rnd(12, chaos ? 70 : 38); }
        if (coin(chaos ? 0.5f : 0.3f)) { v[kcFxChorus] = 1; v[kcFxChorusMix] = rnd(20, 60); v[kcFxChorusDepth] = rnd(15, 70); }
        if (coin(chaos ? 0.4f : 0.12f)) { v[kcFxPhaser] = 1; v[kcFxPhaserRate] = rnd(5, 70); v[kcFxPhaserDepth] = rnd(40, 100); }
        if (coin(chaos ? 0.4f : 0.2f)) { v[kcFxComp] = 1; v[kcFxCompSqueeze] = rnd(20, 70); }
        if (coin(chaos ? 0.4f : 0.25f)) { v[kcFxWide] = 1; v[kcFxWideWidth] = rnd(120, 200); }
    }
    if (chaos) {
        v[kcSlideFrom] = coin(0.3f) ? (float)(pick(25) - 12) : 0; v[kcSlideTime] = rnd(20, 300); v[kcSweep] = coin(0.15f) ? rnd(-12, 12) : 0;
        v[kcEqLow] = rnd(-6, 6); v[kcEqMid] = rnd(-6, 6); v[kcEqHigh] = rnd(-6, 6); v[kcShimmer] = coin(0.3f) ? rnd(10, 60) : 0; v[kcSpread] = coin(0.3f) ? rnd(10, 70) : 0;
    }
    v[kcLevel] = rnd(58, 72);
    v[kcVolume] = craftVolume(v);
    for (int p = 0; p < kcNumParams; p++) { const ChipParamSpec &s = kChipParams[p]; v[p] = std::max(s.min, std::min(s.max, v[p])); if (s.kind != ckKnob) v[p] = std::round(v[p]); }
}

}  // namespace chip
