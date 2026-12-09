# Frost Voice

Every Frost vocal effect in one plugin (aufx `FVce` FrML, "Frost: Frost Voice"), the amps and pedals too. Started
2026-12-07 on his ask for fewer, bigger plugins.

Each block IS the installed plugin, played inside Frost Voice (`FrostSuite/kit/nest_au.hpp`; the plugin's whole body is
`FrostSuite/kit/nest_rack.hpp` since 2026-12-08, shared with Frost Booth, so `au/VoiceAU.mm` is only its list of blocks): the same binary, its own
sound, its own window under the strip (`FrostSuite/kit/nest_view.h`). Nothing is copied, so a fix to Frost EQ reaches
Frost Voice's EQ on the next load. The old plugins must stay installed: a block whose plugin is missing plays nothing and
its page says so.

A fresh Frost Voice starts with **Tune, Booth Echo and Booth Reverb on** (2026-12-08, his "the effects ... dont really do
anything": with every lamp off it changed nothing at all). Measured on his ROCKSTAR dry vocal, offline: hard tune (24.8 ->
12.6 cents off the note, median), an eighth-note echo and a room (what follows the last word: -23.4 dB of the vocal),
+0.8 LU. A saved song keeps its own lamps.

Signal, each block only while its lamp is on (all off = the voice untouched):
Tune > Deep Voice > Frost EQ > Frost Compressor > Frost Distortion > Frost Cab (the amps and every pedal) > Frost Room >
Vocal Double > Booth Chorus > Booth Echo > Booth Reverb > Vocals (the whole Travis rack).

The strip: click a block's name to show its window, click its lamp (or double-click the name) to switch it. ON is a white
disc, OFF a dark ring with an x. FL sees every block's own knobs for automation, named "<block>: <knob>" (ids
10000 x (block + 1) + the block's own id; 0-11 are the lamps). A saved song keeps each block's own state.

## Build, check, install

```bash
cd FrostVoice
NOINSTALL=1 au/build.sh        # au/build.sh installs; it refuses while FL Studio runs
clang++ -std=c++20 -O2 -arch arm64 -fobjc-arc -I../FrostSuite/third_party/AudioUnitSDK -I../FrostSuite/third_party \
  tools/voice_check.mm -framework AudioToolbox -framework AppKit -framework CoreAudio -framework QuartzCore -o build/voice_check
build/voice_check build/FrostVoice.component [dry-vocal.wav] [photo-folder]
auval -v aufx FVce FrML
```

voice_check (2026-12-07, 33/33): all off = the input bit for bit; each block alone = its own plugin alone, sample for
sample, at its defaults and with every knob moved to 30% through Frost Voice's ids (Booth Reverb builds its room on a timer
and is not repeatable against a second copy of itself either: Voice stays inside that spread); EQ then Cab = the two
chained; knob names, a knob's words, a saved song's knobs and lamps and sound.

2026-12-08 (evening): voice_check 35/35 (two new checks: a fresh Frost Voice's lamps are Tune, Booth Echo, Booth Reverb,
and it changes the voice; every other check switches the lamps off first). Installed with FL closed; auval passes.

2026-12-08: the body moved to `FrostSuite/kit/nest_rack.hpp` (Frost Booth is the second plugin on it); voice_check 33/33 on
the build after the move. Installed 2026-12-08 with FL closed; `auval -v aufx FVce FrML` passes.
