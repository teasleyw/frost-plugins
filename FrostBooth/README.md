# Frost Booth

The recording booth in one plugin (aufx `FBth` FrML, "Frost: Frost Booth"): **Frost Voice Booth**, **Frost Booth Sheet**
and **Frost Sampler Mic**. His ask, 2026-12-08: *"booth sheet and voice booth and sampler mic can be merged"*; the name
is his pick.

Each block IS the installed plugin, played inside Frost Booth (`FrostSuite/kit/nest_au.hpp`, with the same body as Frost
Voice, `FrostSuite/kit/nest_rack.hpp`): the same binary, its own window under the strip, its own takes and files. Nothing
is copied, so a fix to Voice Booth reaches Frost Booth's Voice Booth on the next load. The three old plugins must stay
installed: a block whose plugin is missing does nothing and its page says so.

Put it on the mic's mixer track. The sound passes through untouched; each block LISTENS while its lamp is on:

| Block | Lamp at start | What it does |
|---|---|---|
| Voice Booth | ON | the booth's page; RECORD / STOP record the track and send the take to the booth (its helper on :5201) |
| Booth Sheet | ON | the session sheet; counts takes while its page is shown |
| Sampler Mic | OFF | listens and files every good pluck in the FL sample library by itself, so it waits for its lamp |

The strip: click a block's name to show its window, click its lamp (or double-click the name) to switch it. ON is a white
disc, OFF a dark ring with an x. FL sees every block's own knobs for automation, named "<block>: <knob>" (ids
10000 x (block + 1) + the block's own id; 0-2 are the lamps). A saved song keeps each block's own state.

## Build, check, install

```bash
cd FrostBooth
NOINSTALL=1 au/build.sh        # au/build.sh installs; it never installs while FL Studio runs
clang++ -std=c++17 -O2 -arch arm64 -fobjc-arc -I../FrostSuite/third_party/AudioUnitSDK -I../FrostSuite/third_party \
  tools/booth_check.mm -framework AudioToolbox -framework AppKit -framework CoreAudio -framework QuartzCore -framework WebKit \
  -o build/booth_check
build/booth_check build/FrostBooth.component <scratch-folder> [photo-folder]
auval -v aufx FBth FrML
```

booth_check (2026-12-08, 24/24), every file it makes going to the scratch folder (never the sample library or the booth's
takes): the lamps start ON / ON / OFF; the sound passes untouched as it opens and with every lamp on; each block alone =
its own plugin alone, sample for sample; Booth Sheet counts the same 10 hits inside Frost Booth as alone; Sampler Mic hears
nothing with its lamp off (the control) and the same 10 plucks as alone with it on; Voice Booth records a take through
Frost Booth that holds exactly what was played (every frame FL sent, within 24-bit); FL's "Booth Sheet: Line" reaches the
sheet; a saved song restores the sheet's line and the three lamps; the window shows each block's own window and Voice
Booth's own booth page loads (its helper answered).

Built with the C++17 the Sampler was built with: the check reads Sampler Mic's recorder through its own header, so the
installed Sampler must be built from this source (the 2026-11-29 build was installed 2026-12-08 for this; the copy it
replaced is in `FrostSampler/attic/`).

Installed 2026-12-08 with FL closed; `auval -v aufx FBth FrML` passes. Nobody has recorded through it in FL yet.
