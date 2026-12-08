# Frost: Auto Pan

Moves a sound between your ears, in time with the song. Made for hi-hats (William, 2026-12-07: "make a plugin that
does some kind of automated panning so i can make the hi hats go back in forth in ears"). Put it on the hi-hat's
mixer insert in FL Studio; it shows in FL as **Frost: Auto Pan** (aufx `FAPn` `FrML`, bundle `FrostAutoPan.component`).

## What it does

- **Synced to the song.** With SYNCED on, the place in the swing is worked out from FL's beat position, so the hat is
  in the same ear at the same beat on every playback and every export, whatever bar you press play from. No tempo
  from the host (or SYNCED off, the button then reads FREE): it runs at FREE HZ instead.
- **Rate** = one whole trip, left to right and back. At 1/8, 16th-note hats land left, right, left, right.
  2 bars, 1 bar, 1/2, 1/4, 1/8, 1/16, 1/32, plus dotted (`.`) and triplet (`T`) 1/4, 1/8, 1/16.
- **Shapes:** Sine, Triangle, Square (flat sides, rounded edges so it never clicks), Random (one new place per rate
  step, from a fixed seed: the same "random" on every export), and **Ping-Pong**: it listens for each new hit and moves
  the sound one step: STEPS 2 is left, right, left, right on every hit; STEPS 8 walks a hat roll across your head, left
  to right and back. Synced, the walk starts again on the left at every bar line, so every bar lands the same way.
- **Equal-power pan:** the hat never gets louder or softer as it moves, and nothing is ever louder than what went in.
  That means it sits 3 dB under the dry hat in the middle (each side at 0.707); add 3 dB on the mixer if you want it
  level with bypass. A stereo hat is panned side by side (left channel x left gain, right x right gain): fully left
  you hear only its left channel.
- A fixed **3 ms look-ahead** (told to FL, which lines it up): Ping-Pong hears a hit 3 ms before it plays, so the
  sound is already in its new ear when the hit comes out.

## Knobs (in parameter order; saved projects keep them by number, so new ones only go on the end)

| # | Name | Range | What it does |
|---|------|-------|--------------|
| 0 | Sync | on/off | follow the song's beat (SYNCED) or FREE HZ |
| 1 | Rate | 13 lengths | one trip there and back |
| 2 | Free Rate | 0.05-20 Hz | the speed when not synced |
| 3 | Shape | 5 | Sine, Triangle, Square, Random steps, Hit ping-pong |
| 4 | Steps | 2-16 | Ping-Pong: how many places across the head |
| 5 | Width | 0-100% | how far it swings each way (0 = stays put) |
| 6 | Center | L100-R100 | shifts the whole swing to one side |
| 7 | Phase | 0-360 deg | where in the trip it starts (Ping-Pong: 180 starts on the right) |
| 8 | Smooth | 0-200 ms | glide from one place to the next |
| 9 | Mix | 0-100% | panned vs. untouched |
| 10 | Hit Sense | 0-100% | Ping-Pong: how quiet a hit still counts |

## Presets (factory)

| Preset | Settings |
|--------|----------|
| Hat Sway 1/8 | Sine, 1/8, width 70%, smooth 5 ms |
| Hat Ping-Pong | every hit to the other ear (2 steps), width 100%, smooth 1 ms |
| Roll Sweep 1/32 | Ping-Pong with 8 steps: a 1/32 roll walks L to R and back |
| Slow Wide 1 Bar | Sine, one trip per bar, width 100%, smooth 20 ms |
| Triplet Bounce 1/8T | Square on 1/8 triplets, width 80%: against 16th hats, half the hits land hard L or R, half in the middle |

## The window

A head seen from above (nose at the top, marked FRONT), the two ears with a big **L** and **R** beside them, and a
white dot with a dark ring that moves between the ears live, with a fading trail. Two ticks on its path show how far
Width lets it swing, and the line under the head says where it is in words (LEFT 70%, MIDDLE, RIGHT 35%). Nothing is
told by colour: the chosen button is light with dark letters and a thick frame, a knob the chosen shape does not use
is dim and reads "not used", and sync is written as SYNCED / FREE. Resizable from the grip in the bottom-right corner
(the suite's `kit/window_size.h`); double-click the grip for full size.

## Files

- `src/autopan.hpp` the engine (pedal shape plus `transport()`), its knobs, presets
- `au/AutoPanAU.cpp` the AU: reads FL's tempo / beat / bar each block, lists the presets. Its own AU class, not
  `kit/pedal_au.hpp`'s one-line adapter, because that adapter has no way to hand an engine the host's clock or list
  presets (a hook for both there would let this become one line; that is a FrostSuite change)
- `au/AutoPanView.mm` the window; `au/ap_look.h` what the window reads; `au/Info.plist`; `au/build.sh`
- `tools/pantest.cpp` offline engine test + renders; `tools/hosttest.mm` the built plugin as a host opens it

## Build and check

    au/build.sh                       # build + install (refuses while FL Studio is open); NOINSTALL=1 only builds
    clang++ -std=c++17 -O2 tools/pantest.cpp -o tools/pantest && tools/pantest renders
    clang++ -std=c++17 -fobjc-arc -arch arm64 tools/hosttest.mm -framework AudioToolbox -framework AudioUnit \
      -framework AppKit -framework CoreAudio -framework QuartzCore -o tools/hosttest
    tools/hosttest au/build/FrostAutoPan.component shots
    # overlap control: must FAIL "no word is printed on top of another" (RATE / RATE)
    OUT=build-control/FrostAutoPan.component EXTRA=-DAP_TEXT_CONTROL NOINSTALL=1 au/build.sh
    tools/hosttest au/build-control/FrostAutoPan.component /tmp/ctl
    node ../FrostSuite/tools/suite-check.mjs --only FrostAutoPan

Nothing is ever played aloud: every check reads numbers from offline renders.

## Test results (2026-12-07)

`tools/pantest` **37 ok, 0 failed** (hat train: 16th notes at 87 BPM, 48 kHz, 64 hits; latency 144 samples = 3 ms):
- every hit's L/R balance matches the shape's place for its beat, Sine/Triangle/Square at 1/8, 1/2, 1/8T, 1 bar
  (worst error 0.043, most under 0.01)
- Square 1/8: 100% of neighbouring hats flip ears; control Width 0: 0%. Control Sine 1/4 does not flip every 16th
- sync: started from bar 3 (and bar 3 + a 16th) at 1/4 dotted, every sample from a beat later is identical to the
  render from bar 1 (difference 0); controls Sync off (0.65) and "told beat 0" (0.66) differ
- Ping-Pong synced: bars 3-4 played from bar 3 land in the same ears as from bar 1 (difference 0)
- reset() then re-render is bit-identical for all 5 shapes, synced and free (controls: without reset, differs)
- no output sample louder than its input sample over 5 shapes x 3 mixes x 4 centres, stereo input (worst excess 0);
  a tone swept L to R keeps its total power within 0.0000001 dB; control linear law swings 3.0 dB
- Ping-Pong: every 16th hat in the opposite ear (64 of 64 hits heard, weakest balance 0.997); control Width 0 never
  flips; control steady tone counts as 1 hit. Steps 8 on a 1/32 roll: -1.00 -0.90 -0.63 -0.23 +0.21 +0.62 +0.90 +1.00

`tools/hosttest` **22 ok, 0 failed**: the built plugin on a host clock is sample-for-sample the offline engine (Hat
Sway, Hat Ping-Pong); latency 0.003 s reported; 5 presets listed, choosing one sets every knob; no-tempo host runs
free (control); window 980 x 430, the dot on the other side one 16th later; clicks on Ping-Pong, 1/16, SYNCED, the
WIDTH drag and double-click; every word 13 pt+ and none overlapping in 120 states (control build fails: RATE / RATE);
shrinks to 60% keeping its drawing space; the close checks.

Renders (`renders/`, 24-bit, 4 bars: 3.5 bars of 16ths then a 1/32 roll), RMS L / R over the file:

| File | L | R | per-hit |
|------|---|---|---------|
| 00-dry-hats-87bpm.wav | -27.2 dB | -27.2 dB | dry |
| 01-hat-sway-1-8.wav | -30.2 | -30.3 | 32 hits left, 32 right, 8 between |
| 02-hat-ping-pong.wav | -30.2 | -30.3 | 36 left, 36 right, 0 between |
| 03-roll-sweep-1-32.wav | -30.0 | -30.5 | 29 left, 25 right, 18 between (the walk) |
| 04-slow-wide-1-bar.wav | -30.2 | -30.2 | 31 left, 32 right, 9 between |
| 05-triplet-bounce-1-8t.wav | -30.3 | -30.2 | 20 left, 20 right, 32 between |

The whole-file levels are even because the hat spends equal time in each ear; the 3 dB under dry is the equal-power
middle. Nobody has listened to it yet.
