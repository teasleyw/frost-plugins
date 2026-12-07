# Frost Chip

An Audio Unit instrument (aumu FrCh FrML, "Frost Chip" from "Frost" in FL Studio) that makes old game console
sounds: pulse (4 widths), the 32-step triangle, saw and shift-register noise, with the tricks old game sounds are
built from (16-step volume, slides, sweeps, vibrato, fast arpeggios). 133 factory sounds on three pages of the window: ADVENTURE (18 instruments, 30 effects), CASTLE MUSIC (50 instruments:
leads, keys and chords, bass and drums), CASTLE SOUNDS (29 effects), plus six song layers on every page.

- `src/chip_params.h`  the controls, the arpeggio patterns and the factory sounds (one table for everything)
- `src/chip.hpp`       the sound engine (no aliasing: each wave's exact average per slice at 8x, then filtered down)
- `au/ChipAU.cpp`      the Audio Unit; `au/ChipView.mm` its drawn window; `au/build.sh` builds and installs
- `tools/chiptool.cpp` `./chiptool test` (engine checks with controls), `reel <out.wav> [from to]`, `one <name> <out.wav>`, `reels <out.wav> <group>...` (stereo; slow pads as held chords; prints each sound's peak)
- `au/ChipScene.hpp`   the picture across the top of the window: the live sound drawn as land (each moment of sound is a row of
  ground, newest at your feet, rolling away to the horizon), as a 360 x 64 pixel picture shown 3x, in three scenes:
  MEADOW, FIRESIDE, OLD MAP (the Scene control, kept when a sound is loaded). The plugin hands the window its newest
  output through a private property (kChipProperty_Scope); the window adds a row 12 times a second.
- `tools/scene_preview.cpp` the scenes alone from engine sound; `tools/scene_movie.mm` films the built plugin's window at
  real speed with its own sound: `./scene_movie au/build/FrostChip.component out.mp4 stills-prefix`
- `tools/au_check.mm`  `./au_check au/build/FrostChip.component renders/window` opens the BUILT plugin in-process:
  lifecycle, plugin output = offline engine, window photographs and real clicks on its controls

Build the tools:

    clang++ -std=c++17 -O2 -arch arm64 tools/chiptool.cpp -o chiptool
    clang++ -std=c++17 -O1 -g -fobjc-arc -arch arm64 -x objective-c++ tools/au_check.mm -framework Cocoa -framework AudioToolbox -framework AudioUnit -framework CoreAudio -o au_check

- `tools/au_state.mm`  a factory sound's saved state as a host stores it (binary plist), and `--verify` loads one back
- `fl/add_layers.py`  adds the six layer channels to a project he is already working on (muted starter clips on free rows, free
  mixer tracks) and proves it: `--verify <his save> <out>` takes them back out and what is left must be his save
- `fl/make_layers_project.py`  builds the FL project "Frost Chip Layers": six Frost Chip channels (Drum Kit, Bass, Melody,
  Harmony, Echo, Chords) from FL's own save of one, each opening on its layer sound, with an original starter loop;
  `./chiptool song <score.txt> <prefix>` renders the same notes offline, one WAV a layer and the mix

Song layers (in the window's SONG LAYERS row): MELODY, HARMONY, ECHO, CHORDS, BASS, DRUM KIT. DRUM KIT (the Drum kit
control) makes each key its own drum, any octave, like a standard drum map (kChipKit). CHORDS uses the arp pattern
HELD KEYS: one voice runs round whichever keys are down, the way a chip played a chord.
 The kit also has a TUNED HAT strip: keys 60 to 84 are all the closed hat
a semitone apart (84 = the normal hat), so a roll stepped along them slides in pitch; `fl/slide_rolls.py` does that to every
roll of a pattern in his project and `fl/add_pattern.py` adds a pattern with clips to one of his arrangements.
 The arp can take its speed from the host tempo ("Arp match BPM": a note
length instead of notes a second; steps land on the exact sample).

Rules: new controls go at the END of the enum (saved FL projects keep their values). Bump the `_1` suffix of the
window classes when the window changes. Never reinstall while FL has the plugin loaded. After the first install FL
needs a restart and Options > Manage plugins > Find installed plugins before it lists the synth.
No factory sound copies a melody from a real game; keep it that way.

## JUNGLE page and MAGIC (2026-11-20)
His asks: "it doesnt feel magical enough can you add a pads and other stuff that would be in games", then "add a crash
bandicoot like section". In that spirit only; no game's tune, sound or name is copied.
- Two controls appended (53 params): SHIMMER (kcShimmer: an 8-path hall, RT60 about 4 s, whose tail climbs an octave
  through a 50 ms two-head shifter in its feedback; only 190 Hz..2.7 kHz climbs, so nothing low feeds itself) and
  SPREAD (kcSpread: a slow 4-tap stereo chorus). Both are part of the sound (saved in factory sounds), both skip
  themselves at 0: the 189 older sounds render byte-identical to the build before (575 s compared).
  Since 2026-12-02 the SHIMMER hall is the suite's one, `FrostSuite/kit/shimmer.hpp` (frost::Shimmer), shared with the
  Choir Lead pedal (PedalCircuits); Frost Chip's renders were compared byte for byte before and after the move.
- 40 sounds, groups 13-15 (cgJungleLead, cgJungleKeys, cgJungleLow), page JUNGLE (sixth button; page buttons 68 wide).
- Engine::clear() now starts the song clock over (beatPos = 0), so a reset plugin plays a WAVE LAND travel the same as
  a fresh engine.
- au_check compares the mono render with BOTH ears mixed (it was left only, fine while every sound was centred), and
  names each sound that differs.
- Window classes are _10. The listen file: renders/jungle-page.wav (+ .txt cue list).

## Window safety fixes (2026-11-20, from Frost Trap)
- Crash: FL can free the plugin while keeping its window. `ChipAU` now keeps a list of its live copies (`chipWithLiveAU`), its
  destructor stops the windows (`chipViewsAUGone`, in ChipView.mm), and it pins its own binary. Frost Trap's close test, run
  against Frost Chip: 4 ok on the new build, and the kept-window case fails on the old one.
- Full screen: `au/host_window.h` (copied from FrostTrap) keeps the window and FL's bar with the ✕ on FL's full-screen desktop.
- `./au_check` in this folder was stale and segfaulted on old and new builds alike. Rebuild it with the command above.
- Installed 15:10 with FL closed; auval passes.

## DRUM OUTS: each kit drum on its own output (2026-11-20)
His ask: "make it so the drum kit sends to diff channels so i can manage the sounds all individually".
- The plugin has 13 stereo outputs: MAIN, then KICK RIM SNARE CLAP TIGHT SNARE LOW TOM CLOSED HAT MID TOM PEDAL HAT HIGH TOM
  OPEN HAT CRASH (kChipKit's order). The DRUM OUTS switch (param `kcKitOuts`, last in the table, kept when a sound is
  picked, in the PICTURE column under 3D VIEW) sends each kit drum to its own output instead of MAIN. Off (the default),
  everything is on MAIN exactly as before.
- A split drum comes out dry and centred at the same LEVEL: down to rate and offset filter like the main mix, but none of
  the main mix's GRAB, ECHO, ROOM, SPACE or MAGIC (put those on its FL track).
- Checks: chiptool test 16 (the 12 outputs added up = the old MAIN within 1.5e-8; control: leave the SNARE out and they
  don't add up; each drum on its own output only); au_check (13 named outputs, a snare pulled SNARE-first lands only on
  SNARE, equal to the offline engine; control: switch off, it's on MAIN); render_all of all 229 sounds byte-identical to
  the build before (control: one planted byte is caught); auval lists the 13 buses.
- In FL: plugin wrapper > gear tab > Processing > Connections lists the outputs by name. The box beside each is an OFFSET
  from the channel's own mixer track, not a track number (FL's hint says "Mixer track offset"); "Auto map outputs" puts
  them on the next tracks along, which in his project are other channels' tracks. His Frost Chip.flp: Chip Drum Kit is on
  track 13, its drums on 49-60 (offsets 36-47), each a copy of track 13 (Soundgoodizer, fader, reverb/delay sends, yellow).

## SHAPES and the cloud main screen (2026-11-21)
His ask: "a few simple shapes ... moving all the complicated and extra stuff to sub menus and have the whole plugin main
screen be a 3d cloud that is the shape of the wave above the village".
- Wave 8 is SHAPES: SINE, TRIANGLE, SQUARE and SAW, smooth (not stepped). Three controls go at the end of the table
  (57 params). SHAPE (`kcShape`, 0..300) slides from one shape into the next. BEND (`kcShapeBend`, -100..100) squeezes the
  wave towards its start or its end. SYNC (`kcShapeSync`, 0..100) runs the shape 1 to 8 times in a cycle, windowed so the
  note keeps its pitch. `chipShapeAt` in chip_params.h is the one formula: the engine builds its 1024-point table from it
  (`chipShapeTable` in chip.hpp, rebuilt in worldTick only when a shape control moves), and the cloud draws the same wave.
- The window opens on the cloud (`au/ChipCloud.hpp`): one cycle of whatever wave is playing, built of puffs three deep
  above the village strip. It sways slowly, swells and rains while a note plays, and comes in meadow, fireside and old-map
  looks. On the cloud: drag sideways = SHAPE, drag up/down = BEND, scroll = SYNC, double-click = straight again. Under it
  are four shape buttons (the chosen one is a pale block with a ▶), SHAPE / BEND / SYNC bars, CHIP STEPS and A CLICK
  PLAYS A NOTE. Every other control is behind the two buttons top right: SOUND (the old knobs screen) and 3D HANDS. Each
  has a BACK button. Window classes are now _12 (kChipViewFactoryClass).
- Checks: chiptool test 17. The sine has no 2nd/3rd harmonic (-147 dB); the control triangle has its 3rd at -19 dB. The
  square has odd harmonics only and the saw has its 2nd. The morph lies between its neighbours. Bend and sync add overtones.
  Full sync keeps the pitch. A4 = 440. Aliasing on high notes stays under -60 dB, except a full-sync saw or square on note
  96, which is held to -50 dB (measured -54.7). au_check covers the cloud screen: clicks, drag, scroll, double-click, bars,
  menus and BACK, each with a control. render_all of all 229 factory sounds is byte-identical to the build before (control:
  one planted byte is caught). Pictures: renders/window-v12/, renders/cloud/.
- Backup of the tree before this change: ~/RiderProjects/FrostChip-backup-2026-11-21-before-cloud.
- Installed 15:33 (FL restarted on his say-so); auval passes.

## DRUMS: swap each kit drum's sound (2026-11-23)
His ask: "how do i change the drum kit and its channels" then "Yes, add it" (a picker to swap each drum's sound).
- 12 controls appended (69 params): `kcKitSound`..`kcKitSoundLast`, FL names "Kit kick sound" .. "Kit crash sound", one a drum in
  kChipKit's order. 0 = BUILT-IN (the drum as before), 1.. = `kChipKitSounds` in chip_params.h: 29 factory drum sounds in six
  families (KICKS, SNARES, HATS + CYMBALS, TOMS, HAND DRUMS, CLICKS), each NAMED, so the factory sound owns it (change the
  sound, the drum follows), with the level it sits at in the kit. Only append to that list: a project saves a choice's number.
- `chipKitDrum()` builds a drum's settings, level and pitch; the engine re-reads a drum's choice on each kit note
  (`kitRefresh`), so a swap takes from the next hit. A swapped drum keeps its key, its DRUM OUT, the hat choke, and the TUNED
  HAT strip (C7 = the new hat's own pitch). Per-voice settings come from the factory sound; the whole-sound ones (echo, room,
  shimmer, level) are the channel's, as for every kit drum. The choices are kept when a sound is loaded (chipKeptOnLoad).
- Window: a third door on the cloud screen, DRUMS, and a DRUMS / SOUNDS + KNOBS button beside BACK on both screens (view
  classes _13). Left: the 12 pads (a drawing of each drum, its key, its name, what it plays now); click = pick it and hear it.
  Right: BUILT-IN <drum> and the 29 sounds in family columns; EVERY DRUM BUILT-IN bottom right; KIT and DRUM OUTS switches.
  All words on it are 13 pt; picked = a sunken navy block, white bold words and a ▶ (the Windows 95 look, 2026-11-30).
- Checks: chiptool test section 18 (9 checks: names resolve, a swapped kick IS its factory sound sample for sample, the other
  11 drums unchanged, all 348 drum x sound pairs heard and silent after, tuned hat follows, swap mid-song, DRUM OUTS);
  mutation control: with `kitRefresh` cut out, 4 of them go red. au_check (136 ok) clicks the screen, swaps, proves the
  plugin's swapped snare = the offline engine, loading COIN keeps the choice, photos renders/window-v13/ (w-drums-*.png).
  Default kit and render_all of all 229 sounds byte-identical to the build before (control: a swapped kick differs).
- Backup of the tree before: ~/RiderProjects/FrostChip-backup-2026-11-23-before-drum-picker.

## YOUR SOUND: drag any sound in to 8-bitify it (2026-11-23)

Owner: "you should be able to drag a sound into frost chip to 8 bitify it", then "Yes, build it here".

- Drop a WAV, AIFF, MP3, M4A or FLAC (from Finder or FL Studio's browser) anywhere on the window, or press
  YOUR SOUND > LOAD A SOUND.... The first 20 seconds are kept, mixed to mono. The window shows a frame and
  "LET GO: FROST CHIP WILL 8-BITIFY IT" while a sound is held over it; a non-sound file is refused.
- The keys then play it, 8-bitified by `src/bitify.hpp` (the same code `chiptool bitify` uses): C4 as recorded,
  higher keys faster and higher, one shot per key, up to 8 at once, at the chip's own loudness (kYourLevel 0.3).
- Controls appended at the end (73 params): 69 `Your sound` (the keys play it), 70 `Your sound noise` (0-100 %),
  71 `Your sound step rate` (2000-16000 Hz, lower = grittier), 72 `Your sound metal`. None is kept on load, so
  picking a factory sound switches the keys back to the chip.
- Properties: 64004 sets the recording (ChipYourSoundHead + float frames), 64005 reads ChipYourSoundInfo
  (name, length, before/after wave columns for the screen). A worker thread rebuilds the 8-bit sound when a
  control or the rate changes; the audio thread only swaps a pointer.
- Saved with the project: state key `frostchip-your-sound` (head + 16-bit samples).
- Screen: the cloud main screen's first door YOUR SOUND; window classes `_14`.
- Checks: chiptool YOUR SOUND section (length kept across rates, C4 step for step, C5 twice as fast, off = the chip,
  mutations caught), au_check YOUR SOUND section (drag carries files, hover, .txt refused, drop built, C4/C5 =
  offline exactly, saved state returns it, word sweeps at 13 pt+ and off the pillar), render_all 229 factory sounds
  byte-identical.
- Backup before it: ~/RiderProjects/FrostChip-backup-2026-11-23-before-your-sound.
- Installed 2026-11-23 16:27 with FL closed; auval passes (73 params).
- Not tested: a real drag out of FL Studio's browser (only a Finder-style drag was simulated). Nobody has listened.

## LEAD DESK: Frost Chip as a lead instrument (2026-11-30)

Owner, pointing at the LEADR plugin: "this should basically be what frost chip is". His picks: a whole new main screen,
both sounds (the chip AND a sampler of one-shots), in Frost's own retro desktop look; every older screen one click away.

- `au/ChipDesk.mm` / `.h`  the LEAD DESK, the screen the window opens on (`_menu = 4`). Icons down the side: PRESETS,
  ONE-SHOTS, then doors to the older screens (THE CLOUD, 3D HANDS, DRUMS), SAVE, HISTORY. The picture (below), PREV /
  CRAFT / NEXT / CHAOS on its monitor, the preset strip, the FX RACK of six PLACES (drawn in
  the order the sound goes through them; LOCK, BYPASS), six tabs (SAMPLER, OSC, FX, TEXTURE, CHORDS, WATERFALL) over a
  green scope, SYNTH <-> SAMPLE, MASTER (VOLUME, EQ, TAPE, FILTER, the keys' OCTAVE, A CLICK PLAYS IT) and three octaves
  of keys lit by every sounding note. The FX tab is the place editor: each place's arrows choose its unit and swap it
  with the place that held it, so the six units always have a place. OSC keeps ALL KNOBS and YOUR SOUND; every older
  screen has a LEAD DESK button back. The history, where PREV stands, the tab and the PRESETS page are kept per plugin
  (closing and reopening the window keeps them; the plugin going forgets them: chipDeskAUGone).
- The LEAD DESK is drawn as a Windows 95 window (owner, 2026-11-30: "make the window look like windows 95"): grey
  #c0c0c0 face, white/grey/black bevels (raised buttons, sunken fields, etched groups), a navy title bar with the chip
  icon, a teal desktop behind the icons, Tahoma Bold / Microsoft Sans Serif (both ship with macOS), checkboxes for the
  ON/OFF switches, spin boxes for the steppers, a sunken channel and raised thumb for every bar, CRAFT as the default
  button (black ring). What is ON shows by shape and lightness, never by hue: a sunken navy block with white bold text
  and a pointer, against raised grey with black regular text. Every other screen wears the same look since the same day
  (below, "Every screen in Windows 95").
- `au/desk_picture.h`  the picture: a beige Windows 95 PC whose screen is a 95 desktop (MY PC and FROST icons, the
  taskbar with Start, the FROST CHIP task and this Mac's clock) over a Frutiger Aero wallpaper (owner, 2026-11-30: "i
  meant the little picture ... add some frutiger aero type aesthetics", his pick "Aero world in a 95 PC"): blue sky, the
  sun's glow and glint, drifting clouds, glossy hills, a glittering lake, the glass ice castle (its windows go from dark
  glass to white with the sound), glossy bubbles that rise (more when loud), a line of white light with an aqua glow
  whose shape is the sound's wave, the 95 pointer wandering the hills; a power light in a dark socket on the plastic
  goes from dark green to white-hot. Loudness is read in dB (-45 dB nothing, -15 dB all), so a sound at the factory
  level (-21 dB) drives it most of the way. 177 x 203 pixels drawn 2x; the screen's words are text
  (13 pt, weighed by the word checks), placed by aero::wordAt(). No Windows logo: Start wears an Aero orb.
  `tools/picture_preview.mm` draws quiet, playing and loud frames of it without the plugin, and `video <f32> <dir>` the
  frames of a sound (lead_test `playpreset <name> <out>` renders one: renders/lead-desk-picture-snow-super-lead.mp4); lead_test 13 holds that it answers
  the sound (with a same-frame control).
- `src/lead.hpp`  the LEAD engine round the chip: CHORD LOCK (same chord / in key / progression, STRUM), WATERFALL,
  the two-slot SAMPLER, TEXTURE, FILTER, EQ, TAPE, the rack (the suite's own Booth Echo/Reverb/Chorus, Frost
  Compressor, PH-3, included by path), and VOLUME, the very last gain (kcVolume: CHIP LEVEL only scales the chip).
  BAND PASS is two unity-peak sections made from the suite biquad's all-pass (half of x minus allpass(x)). The rack's
  order is kcRack1..kcRack6 (chipRackOrder, shared with the desk: a unit named twice runs once, one in no place runs last).
- `src/oneshots.h`, `au/oneshots/` (48 one-shots recorded from Frost plugins by `tools/make_oneshots.cpp`; the same
  files are in FL's Packs > Samples > 4 Bass, Synth & Drones > Frost Chip One-Shots), `src/slots.h`.
- `src/craft.hpp`  CRAFT and CHAOS: a new sound from the parts, keeping the picture, view and drums (and the rack with
  LOCK). craftVolume() sets VOLUME so a crafted sound lands at the factory loudness; fitted on 600 sounds played through
  the engine (`lead_test craftprobe <csv> [n]`), then on 3000 (2026-11-30). That is now only the first guess:
  `src/craft_measure.hpp` (craftMeasured) PLAYS each new sound on a scratch engine (C4, a second) and sets VOLUME from
  what it measured, to -21 dB (the FROST LEAD loudness) and never past 0.85 peak; a sound still near silent at full
  VOLUME is made again (up to 8 times). Rules alone kept missing: 8 CHAOS sounds in 1000 came out under -45 dB (a band
  or notch filter that missed every harmonic of the note), and no rule on the controls can see where a note's
  harmonics fall. The desk and lead_test call the same function.
- 24 FROST LEAD factory sounds (first page of PRESETS), each set by its VOLUME to -21 dB (+-2; lead_test 11 holds it,
  with a 6 dB-hot control). MY SOUNDS = your saved sounds, binary plist `*.frostchip` files in ~/Music/Frost Chip/Sounds
  (env FROSTCHIP_SOUNDS_DIR moves it for tests): every control, plus the dropped slot sounds (16-bit, as a project keeps
  them), YOUR OWN's wave and the SCULPT ball; SAVE asks before replacing a name already there. Version-1 files (values
  only) still load. HISTORY keeps the last 40 sounds with edits.
- A clicked sound that uses a one-shot or a reverb room is played only once those are loaded (they load on a helper
  thread; a note started before is silent), at most half a second later.
- `tools/lead_test.cpp`  `./build/lead_test` (98 checks: rest = the chip sample for sample, chords, waterfall, sampler,
  filter, rack and its places (7j-7l), textures, CPU, every FROST LEAD sound's loudness, and section 12: 1000 crafted sounds (500 CHAOS) on unseen seeds,
  none silent, none past 0.9, CRAFT's middle 80% at the factory loudness, with its control; 13: the picture answers the sound), `renderall <f32>`.
  Build: `clang++ -std=c++17 -O2 -arch arm64 -DROOT=\"$PWD\" tools/lead_test.cpp -framework Accelerate -o build/lead_test`.
- au_check's desk section drives every tab, bar, stepper, browser, the keys, CRAFT/PREV/NEXT/LOCK/CHAOS, the rack's
  places, HISTORY (and a second window on the same plugin), SAVE and MY SOUNDS (a dropped WAV kept in a saved sound), a
  dropped WAV on slot B, the doors, and weighs the words of every face (13 pt+, none cut, none overlapping; a factory
  name is never shortened with "...", and a control made too narrow must read as cut).
- Section 10's CPU budget (8% of a core) reads the machine as well as the code: it fails when peers load the Mac.
- Window classes `_15`; 148 params (kcRack1..6 the newest); version 1.1.0. render_all of the 229 older sounds is byte-identical through the
  new path. Backup before it: ~/RiderProjects/FrostChip-backup-2026-11-30-before-lead.
- Installed 2026-11-30 19:50 with FL closed (the Windows 95 desk, the Aero PC picture, measured CRAFT): auval passes (148 params), the installed binary's md5 is the build's. Nobody has listened: levels, peaks and silence are measured (lead_test 11 and 12), not heard.

## Every screen in Windows 95 (2026-11-30)

His pick, asked whether the other screens should follow the desk: "Windows 95 too", every word 13 pt or more.
- `au/win95.h`  the one kit both windows draw with (palette, bevels raised / sunken / etched, the title bar's chip icon,
  the drawn ▶ and arrow marks, checkbox ticks). The desk was moved onto it unchanged: every desk photograph is the same
  pixels as before outside its moving picture (control: the desk opened unmasked differs by 349 px).
- `au/ChipView.mm` (THE CLOUD, SOUNDS + KNOBS, 3D HANDS, DRUMS, YOUR SOUND, the drop dialog): a navy title bar
  "FROST CHIP - <SCREEN>" in Tahoma Bold with the doors as raised buttons in it (◀ back, ▶ on); a grey face, two raised
  panels with bold group titles and etched lines; the picture and the 3D stages framed sunken, drawn as before. Chosen =
  sunken navy, white bold words and a drawn ▶ (where the block is too narrow for the ▶: sunken navy and white words, so it
  is still told by lightness and shape); not chosen = raised grey, black words. Bars are a sunken channel with a navy
  fill and a raised thumb, ON/OFF switches are checkboxes (ticked + "ON" in bold), steppers are spin boxes, page tabs are
  95 tabs (the open one grey, taller, joined to its page, its name bold), the cloud's hints a status bar, the drop dialog
  a 95 dialog (on YOUR SOUND it stands over the drop zone, whose words hide while a sound is dragged over). Every word
  13 pt or more, in the desk's faces from win95.h (Microsoft Sans Serif, Tahoma Bold); the picture's captions sit above
  the OLD MAP's border with a full black outline, and the map's empty name plate is gone (the name is in the title bar).
  A row's name before a trackbar, spin box or checkbox has that control's start as its room, so the word sweep catches a
  name running into it. The dress bake and the torches are gone. The window stays 1386 x 774; the
  scene still changes the pictures.
- au_check presses every control on these screens by NAME (`rectFor:`, the window's own layout), and weighs the words of
  every photograph it takes of them (13 pt+, inside the window, inside their box, off the pillar between the panels,
  none on another; the drop dialog's words among themselves). Control: the window plants a 10 pt word, two words on each
  other and one too long for its box (startWords: 9) and the sweep must flag all three. 2026-11-30: 234 ok, 0 failed;
  47 photographs, 13003 words, none in trouble; the desk's 27 faces too.
- Sound unchanged: lead_test 98 ok; `lead_test renderall` byte-identical to the render before the restyle.
- Backups: ~/RiderProjects/FrostChip-backup-2026-11-30-before-win95-screens-au and -tools.
