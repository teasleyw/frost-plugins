# Frost Strings

A string-section synth for FL Studio (Audio Unit instrument, `aumu FStr FrML`, FL's name for it: **Frost Strings**).
His ask, 2026-11-25, through the piano-and-strings session: *"start a diff session working on making the strings a synth
too"*, about the Jamiroquai record (*"you know this boogie is for real song"*). That record is **Canned Heat** (1999),
my reading of his words, which he then confirmed ("Yes, Canned Heat"). Read `~/RiderProjects/FrostSuite/SUITE.md`
before changing anything here.

What it is: every key is played by a section, several players at once. Each player is the suite's band-limited sawtooth
(`FrostSuite/kit/saw.hpp`, a bowed string's wave), with its own tuning, wander and vibrato. Each player also has its own
start, scoop up to pitch and bow noise. The section goes through a low-pass that opens with how hard the key is played,
the body's ten tone bands, a low cut, the width across the room, and the booth reverb (`FrostBoothFX/src/boothfx.hpp`, by
path). Three desks per key: the note, the octave up (off until the Octave knob brings it in), and the octave under (no
cellos in this sound). A stab lets go short and a held note lets go slowly. Up to 16 keys at once.

## The choir: Skin on Our Teeth (2026-12-02)

His ask, relayed by a session, 2026-12-02: *"on the skin of our teeth song there is a choir like sound that plays ...
another session should give frost chip or frost synth or whatever we have the sound by itself"*. The song is Left 4
Dead's finale theme. **The choir is the held note**: in the L4D2 version it is sung 27.1-28.6 s and 70.95-72.3 s (about 1.45 s each)
and has died away by 30.1 and 74.5 s; one note,
415 Hz, a sung "aah" whose second harmonic is its loudest. It is one row at the bottom of SOUNDS, **Skin Choir**
("Left 4 Dead's held choir"). Play **key 68 for the record's note: G#5 in FL's piano roll** (FL names every key an
octave higher, and since 2026-12-02 this plugin's keyboard does too; concert naming calls it G#4). The key is the pitch
you hear.

**The sliding line is not the choir.** The line A3 C4 C#4 D4 D#4 E4 with slides (L4D1 11.5-27.6 s, L4D2 33.3-46 s) is
the lead: he said the L4D2 version "has a slide guitar" and L4D1 does it "with violin". The 6-stem Demucs split agrees
where it was read (L4D2 33-46 s: vocals -42.7 dB against guitar -19.9; L4D1 11.5-15 s: vocals -52.9 against other
-13.9). After 15.5 s the L4D1 violin spills into the vocals stem (15.5-20 s vocals -30.8 against guitar -28.9; 20-27.2 s
vocals -22.9 against -26.2), so there the split alone does not settle it; his words do. An earlier build of today had a "Skin Choir Melody" row
singing it; it is gone, with the slide (`glideMs`) it needed.

**One voice, the suite's.** Each key on a choir row is sung by `frost::choir::Section` from
`FrostSuite/kit/choir.hpp` (SUITE.md rule 6), the same code the choir pedal sings with; its octave-up desk by a second
Section. This engine's players are not used there: the knobs become the Section's `Shape` (`Engine::choirShape`), and
this engine's low-pass, room and volume come after it. Canned Heat renders byte for byte as before the choir, apart
from its trim, 2.5 dB down (2026-12-02: `tools/render --row trimDb=-22` against `attic/2026-12-02-before-choir/tools/render`,
`cmp` identical; at its new -24.5 it differs, the control).

What the knobs mean on a choir row (the window says it in a choir's words):
- **Section** counts singers: 1 at 0, **6** at its start, 8 at the top.
- **Breath** (Bow on strings): the air under the voice.
- **Vowel** (Body on strings): 0 "oo", **1 the record's "aah"**, 2 "ee". 33 steps designed when the sound is chosen,
  never on the audio thread, copied into every Section without a click.
- **Width**: 0 one point, 1 the row's own (1.45), 2 wall to wall (2.0). It stops there: past 2.0 the sides go out of
  phase (4.0 read L/R -0.47) and a mono speaker would lose the choir.
- **Release** reads 330 ms on the choir: refit 2026-12-02 to the record's first 0.25 s after the note (`letgo.py`, below).
- STARTING POINTS on a choir row: As the record, Far off, Ooh, Eeh, Three voices, Dry up close. Each sets Shimmer to 50%
  (his pick: "As the record" turns the shimmer on), Far off to 80%, Dry up close to none.

**The Shimmer knob** (2026-12-02, his yes, then his picks): the suite's ONE shimmer, `FrostSuite/kit/shimmer.hpp` (the
hall Frost Chip's MAGIC and the Choir Lead pedal use), beside the room, fed the section. It sits under Room and starts at
**none**; on the choir, **"As the record" sets it to 50%** (his pick, after being told the vocals stem argues against
it). It is on every sound, Canned Heat too (no Canned Heat starting point turns it on). At full it is the hall at 0.30 of
the section; its tail is the kit's 4.2 s, Frost Chip's length (his pick: the pedal starts at 2.5 s, and at 2.5 s the
hall died under this plugin's room). The level glides over about 20 ms, so turning it never steps the tail.
- Against the record's vocals stem (`letgo.py ... -- --set shimmer=X`, four seatings): 0 reads 7.0-7.9 dB from the
  record's tail, 50% 8.0-10.3. The stem argues for little or none; a separated vocal tends to leave a wash in the other
  stems, and the full mix after the note is too busy to read it, so his ear decides (demos 4 and 5).
- After a held note, 50% lifts the tail 1-4 dB over none, full 3-7 dB (demo phrase, 0.5-2 s after its last note).
- The octave climb is there and quiet: a 0.3 s 415 Hz burst into the hall leaves its octave 16-23 dB under the note in
  the tail (0.5-3 s); with the climb off, 96 dB under (the control).

The window: the stage says THE CHOIR and draws singers (filled seats with a mouth, no bows); circles are the note,
squares the octave up, told apart by shape. The groups read SINGERS, THE VOICE, VOWEL, ROOM AND OUT.

### The readings, the record against the plugin

Offline, on Demucs stems and the library's lead stem, the same tool reading the record and the render. Tools in
`tools/choir/`, nothing plays aloud.

| | Record | Plugin (key 68, four seatings) |
|---|---|---|
| Swell, -40 to -3 dB (gradeheld) | 0.40 s (6-stem, 71 s); 0.56 s (library stem, 27 s) | 0.56-0.61 s on three seatings; the fourth reads 2.33 s because its loudest beat comes at 2.3 s |
| First 0.25-1.75 s after the note, G#5 and G#6 bands (letgo.py) | the two held notes averaged | 7.0-7.9 dB rms from it with Shimmer none, 8.0-10.3 at 50% ("As the record"); the 955 ms let-go: 10.5-11.0 |
| Fall to -40 dB | 1.82 s (27 s), 1.73 s (71 s) | 1.72-2.43 s over four seatings (the 955 ms let-go: 1.75-2.59) |
| L/R correlation, held | +0.06 (27 s), +0.54 (71 s) | +0.31 to +0.51 (row width 1.45, with its room) |
| Spread round h2-h4 | 8.8-10.2 cents | 7.5-10.8 cents |
| h1..h8 against h2 (harms.py, medians) | -13.5 0 -11.5 -19 -28 -23 -27.5 -22 | -14.0 0 -10.6 -19.2 -27.6 -24.9 -25.0 -25.4 |
| h9, h10 | -44.5, -31.5 | -36.8, -36.5 |

- **The vowel** ("Skin held", `fitheld2.py`) is fitted to the record's h1..h10 and top bands, less what an ensemble's
  spread takes off each harmonic on the same instrument (`ensbias.py`: six singers read 2.7 dB under one sawtooth at h4,
  5.8 at h9-h10). Fitted to one sawtooth instead, the first fit sang 3.5-6.5 dB dull at h4-h8. Now h1..h5 are within
  0.9 dB and h6..h8 within 3.4.
- **Unison, not chords.** The held notes score 0.98-1.00 on `unison.py`; a three-note chord control scores 0.78.
- **Keys.** One key at a time, key 48 to 84 at velocity 100: the worst step between neighbours is 3.1-3.2 dB on the
  18:14 build (later builds change a stolen key, the let-go, and the trim, every key alike, so the steps between keys stand), depending on the window read (0.8-2.0 s: key 80 to 81; 1.2-2.5 s: key 77 to 78). The keys rise 12.8 dB from key 48 to key 79, where the note itself meets the "aah"'s first formant
  (about 785 Hz): key 79 is 6 dB louder than the record's key 68.
- **Level.** Trim -10 dB (it was -9: with Shimmer at full the hardest chord went over). Keys 60 64 ... 88 at velocity
  127 held 4 s, ten seatings, at the start, Shimmer full, Room 2 with Shimmer full: worst -0.14 dBFS at 44.1, 48 and
  96 kHz (`tools/stringstest`'s check holds it at 48 kHz).
- **Cost.** A six-key chord 4.1% of one core; sixteen keys with full desks and the octave 9.1%.

- **A stolen key fades, it is not cut.** A choir key let go keeps singing its fall for about 1.8 s, so a chord change
  can run out of the 16 keys and steal one still sounding. The stolen key's singers are handed to one of four fade
  slots that bring them down over a few milliseconds while the new key starts (a strings row cuts as before). Measured
  on the reviewer's eight-chord run (Release at 3, so keys still ring when they are taken): the worst burst above 12 kHz
  is 4.3 dB over its neighbours, against 9.2 dB cut, and 3.7 on the strings row.

Checks: `tools/stringstest --sound skin-choir` (23 ok: a let-go check, 0.25-0.5 s after a held key 68 at least 15 dB
down, as the record, reads 15.5 (the record about 27; its control, the old 955 ms, 8.9); the hardest chord under full
scale on ten seatings in four states; its die-away check waits for the row's own let-go and its room's
tail and has a control, a chord still held; a steal-click check runs eight chords 0.95 s apart with a long release; the
Shimmer knob leaves a tail, is silenced by reset() and keeps eight loud keys under full scale; two let-go checks written
for strings' quick release say why they are skipped; `tools/stringstest` on the strings row: 24 ok), `FrostSuite/tests/choir_test.cpp` (21 ok, 9 red with `-DCHOIR_CONTROL`), `tools/hosttest` (32 ok, the 14 knobs
dragged where the window draws them, the choir row's singing seats and its own starting points included).

Tools (`tools/choir/`, run with `uv run -q --python 3.11 --with 'numpy<2' --with soundfile --with scipy python -I`):
- `gradeheld.py WAV t0 t1 [f0]`: one held note, record or render: swell, fall, harmonics, spread, L/R. 44.1 kHz only.
- `harms.py WAV f0 t0:t1 ...`: h1..h10 against h2, the instrument the record's medians were read with.
- `fitheld.py`: the vowel against one sawtooth; `ensbias.py "renders/*.wav" <vowel>`: the ensemble's bias, saved as
  `ensbias.npy`; `fitheld2.py`: the fit with it (run them in one folder).
- `choirmeasure.py`, `stemwin.py`, `unison.py`, `f0line.py`, `bandlevel.py`, `peaks.py`, `lv.py`: the other readings.
- `make_ab.py OUT PLUGIN FULLSONG LEADSTEM`: the A-B file below. `ready.py`: a render made ready for the library.
- `letgo.py SCRATCH LEADSTEM [offMs ...]`: the let-go against the record's tail (G#5 and G#6 bands after the note, four
  seatings, and gradeheld's fall); anything after `--` goes to `tools/render`, so `-- --set shimmer=0.5` tries a knob.
- `fitvowel.py`, `notecheck.py`, `melody.csv` and the two `record-envelope-*.txt`: the sliding lead line's readings,
  kept for whoever makes THAT sound (kit/choir.hpp keeps its vowel "Skin" and `kMelody`, labelled as the lead).

**Demos** in his library, **Packs > Samples > 5 Vocals > Choir > Skin Choir - Frost Strings (L4D Skin On Our Teeth)**:
1. the held note, key 68 (G#5 in FL), held 1.45 s as the record sings it, then let go (`demo-held.csv`);
2. a held G#m chord, keys 56 59 63 68 (G#4 B4 D#5 G#5 in FL), to play with (the record never sings a chord);
3. **the record, then Frost Strings (A-B)**: the full song at 70.7 s, the lead stem at 70.7 s, the lead stem at 26.9 s,
   then the plugin on the same note, 1 s apart, each part at the same rms;
4. a phrase in G# minor, keys 68 71 73 75 71 68 (G#5 B5 C#6 D#6 B5 G#5 in FL), to play with (`demo-phrase.csv`);
5. the same phrase with **Shimmer at full** (demos 1-4 are "As the record", Shimmer 50%).

Each is 24-bit 48 kHz, peaks -1.00 dBFS, no clipped samples, rendered from the 20:12 build (the 20:25 install changed only the window, not the sound).

### Open for the choir

1. **Nobody has listened to it.** Every claim above is a measurement; the A-B file (demo 3) is there for his ears.
2. **"As the record" sets Shimmer 50%, his pick; the vocals stem reads it 1-2 dB further from the record than none**
   (above). Whether the record's wash is in the voice or the mix is for his ear: demo 4 is 50%, demo 5 full.
3. **The held note's vibrato is not graded.** The record sways 5.6 Hz ±8 cents (27 s), 3.5 Hz ±7 (71 s); a sway reading
   on the plugin swings 2-9 Hz between seatings at one setting, so it cannot tell the shapes apart.
4. **The first moment after the note is still softer than the record's.** The record drops about 20 dB in its first
   0.25 s (28.5 to 28.75 s, 72.05 to 72.3 s). Read in the G#5 band against the note's peak, four seatings, with the
   let-go refit to 330 ms: the first 0.25 s after the note -6 to -10 dB (record -16; the old 955 ms -3 to -5), the next
   0.25 s -17 to -23 (record -27; old -8 to -13). A 250 ms let-go scores almost the same (6.7-7.6 against 7.0-7.9), so
   what is left is the Section's own gate smoothing, in the shared kit; not changed here.
5. **Low keys lead with a higher partial, as a sung "aah" does.** The vowel's first formant sits near 785 Hz, so on keys
   55-57 the strongest partial is h4 and on keys 59-61 h3 (by 5-10 dB); from key 64 up it is h2. Ears hear the key's
   pitch from the whole series. A pitch reader that takes the loudest partial hears a fifth on keys 59-61 (the choir
   pedal session's finding, measured again here). The record only sings key 68, so nothing below it is graded.
6. **h9 reads 7.7 dB over the record, h10 5 dB under**: a five-peak vowel with broad peaks (kept broad so the keys stay
   even) cannot follow both.
7. **Canned Heat is 2.5 dB quieter (trim -24.5, his pick, 2026-12-02)**, so his Canned Heat FL project plays 2.5 dB
   down. Keys 60 64 ... 88 at velocity 127 held 4 s, ten seatings, at the start, Shimmer full, Room 2 with Shimmer full
   and Slow and wide: worst -0.42 dBFS at 44.1, 48 and 96 kHz (at -23 the worst was +0.83 at 48 kHz; a first 1 dB trim
   was read on a 2 s hold at 44.1 kHz and missed it).

## Open (2026-11-25 16:55)

1. **Nobody has listened to it.** Every claim below is read from files. The listening file plays without FL:
   `~/Music/FL Samples/7 Songs/Jamiroquai - Canned Heat (strings)/8 Record vs plugin - listening reel, hook, run and outro (spoken labels).m4a`
   (fifteen clips, each with a spoken label, remade 13:50). **The reel is MONO**: `FrostSynthBass/tools/reel.py` (one
   owner, not this plugin's to change) writes the same signal in both channels, so the strings' width is not in it.
   The stereo side by side is takes `1`-`6` in the same folder.
2. **It sounds steadier than the record**, and no fix was found. On `tools/fit.py`'s floor (one held piece of a note
   against the next) the record moves 5.77 dB on the run and 4.28 dB on the outro; the synth 1.45-1.71. A per-player
   level and brightness wander was built (`swellDb`, `swellHz`, `shadeOct`, `shadeHz` in `src/sounds.hpp`) and tried:
   strong enough to reach the record's movement, it made the outro's and hook's match worse; the mildest that cost
   nothing broke the let-go. The row ships with all four at 0 (see "Steadier than the record"). The record's movement
   may be partly the horns and keys left in its stem: not proved.
3. **He has not seen the stone window in FL.** He asked for "a creed music video theme", then said which: *"the aint so
   far down 6 ft from the edge song and mainly the engine it used for animation"*, the video for "One Last Breath" (2002,
   Dave Meyers; green screen and computer-made surreal stone worlds, Dali its inspiration; Digital Domain in the effects
   credits; the software is named nowhere I read: Wikipedia and IMDb's credits read, the Fandom and Broward Palm Beach
   pages not, a local hook blocked them). Frames of the video, studied muted: grey eroded stone pillars, cracked dry
   ground, a giant stone staircase and statues, a dark streaked sky, silver with a faint sepia.
   `concepts/4 One Last Breath look - stone world.png` (9 credits, from words) is that look, and he said "Yes, rebuild
   it" to it. The window is now that look (rebuilt 2026-11-25 afternoon, see "The window"): carved grey slabs, the
   concept's own stone world between them (its middle, cut free of the concept's slabs and greyed: `au/res/vista.png`).
   What differs from the concept: the world shows only between the slabs and fades into a drawn sky at its edges (the
   concept has no clean full-window backdrop; asked 2026-11-25 16:56 whether to make one, he answered "Keep it as it is"); the section is the
   window's own seat picture (one seat a player, filled and bowed while it sounds), in a shallow well of the same light
   stone, not the concept's five fixed rings; Volume sits under Room, as in the concept; each reading sits in a light inset beside its knob, as in the
   concept. `concepts/1-3` (27 credits) were a general Creed mood before he said which video, and are not what he meant.
   Every word is 13 pt or more and none is printed on another (the host check's sweeps, 49 settings); no two states are
   told apart by hue alone: a chosen sound or starting point is a pale plate raised off the stone with a thick ink
   frame, a filled ink square and dark words (as in the concept), an unchosen one bare stone with an empty square cut in
   ink; a bowing player is filled with its bow
   across it, a silent one an empty ring.
4. **FL has never opened the project, and the plugin has never been seen in FL's window.** Asked 2026-11-25 16:56 whether I may open FL to photograph it, he answered "No, I'll look myself". FL's own scan found it at
   03:23 (`Installed/Generators/AudioUnit/Frost Strings.fst`), copied (`cp -n`, identical) into the browser's
   `Generators/Frost`. The record's audio channel in the project was copied from another project's audio channel
   (`Baseball Mix/Build/cal.flp`, 120 BPM): nothing offline proves FL plays the record unstretched. FL was not running
   at 14:08.
5. **Fixed 2026-11-25 16:00: the outro now sits where the record plays it.** The record is played, not clicked: by the
   outro its beat is about 18 ms later than in the hook and the run (see "The record's beat drifts"). The FL project's
   outro clip now starts 4 ticks (19.5 ms at PPQ 96, FL's nearest to 18) after its bar, and the .mid's 30 outro notes 37 ticks (18.1 ms)
   after their sixteenths; the hook and the run stay on the grid. `fl_project.py --check`: every start within 3 ms of
   the record's own time (furthest 2.0 ms); its control, the outro left on the grid, is 20.0 ms off. Nobody has heard it
   over the record in FL. A tempo map that follows the record's whole drift is not made.
6. **Guesses, not readings:** players a desk (5); drift; vibrato depth, delay and rise (no tool here reads the delay:
   the attempt failed its control); the scoop, scratch and hiss; the low-pass; the low cut. Each one is marked G in
   `src/sounds.hpp`.
7. **The record's width changes from passage to passage** (on the "other" stem: the run -11.2 dB of side, the hook
   -9.8, the long chord -7.1). The row's one width (the render reads -9.7) is a compromise for all three.
8. **The intro (0-6 s) is not in.** Its chords (F-A-C-E, D, Bb-D-F, Eb-G-Bb, C4 to A#4) read 16-26 cents wide on
   `tools/section.py`, like a section, but one window was too short to read, and they may be keys.
   Searched: `tools/section.py` and `tools/chord.py` on the "other" stem at 0-6 s; the piano stem there (-36 dB).
   Not searched: the guitar and vocals stems there; any listening.
   Therefore: whether the intro's chords are strings is unsettled, so they are not in the lists.
9. The building session's own choices, none of them his: a new plugin, not a sound in another plugin; its own row in
   the suite register and its own kit file (`kit/saw.hpp`); the stone window's layout (his pick was the look, not where each
   thing sits: sounds left, world middle, section and knobs right, keys along the bottom, as the concept has them); the short let-go
   for stabs (an engine change, made from the readings under "Let-go"); snapping the hook and the run's G# to the
   sixteenths; leaving the F6 out of the run (both under "The record"); all three passages in, the outro among them
   (his words, "you know this boogie is for real", are sung there, 198-199 s, and it is where the strings are most
   exposed).

## Where everything is

| What | Where |
| --- | --- |
| The plugin, installed | `~/Library/Audio/Plug-Ins/Components/FrostStrings.component` (16:54, from `au/build/`, sha256 66cb1dc2482a; the stone window after three rounds of review: light plates and well, Volume under Room, straight cracks in the open stone) |
| In FL | plugin browser > Generators > Frost > **Frost Strings** |
| The FL project | `~/Documents/Image-Line/FL Studio/Projects/Canned Heat - strings (Frost Strings)/Canned Heat - strings.flp`: the record as one audio clip from bar 1, and the hook, run and outro as three patterns, every note on a sixteenth of its pattern; the hook and run clips at their bars, the outro clip 4 ticks (19.5 ms) after its bar, where the record plays it |
| The song folder (his FL library) | Packs > Samples > 7 Songs > `Jamiroquai - Canned Heat (strings)` |
| ... the record | `Full song/1 Canned Heat (Remastered 2006).wav`, and `Full song/2 Canned Heat - from beat 1 (the first 14 ms cut off, for the grid).wav` (the one in the FL project: its beat 1 at 0 s, so bar 1 of FL's grid is the record's) |
| ... its six Demucs stems | `Stems/1 Other - the strings are here, with the horns and keys (Demucs stem).wav`, then 2-6 |
| ... the record and the plugin, side by side | takes `1`-`6`: run, hook, outro, stereo (every take at -19 LUFS, true peaks -3.2 dBTP or under, 5 ms fades; the outro at the record's own time, see "The record's beat drifts") |
| ... the line as MIDI | `7 Canned Heat strings line (read off the strings, horns and keys stem) - hook, run, outro at their place, 128.1 BPM.mid` (73 notes counted from the record's beat 1: the hook's and run's 43 on the sixteenths, the outro's 30 each 37 ticks (18.1 ms) after one, where the record plays them; drop it at bar 1 over the record from beat 1) |
| ... the listening reel | `8 Record vs plugin - listening reel, hook, run and outro (spoken labels).m4a` (mono) |
| The window's photographs | `renders/window/*.png` (1200x588, drawn at 2x) |

The record and its stems are for his own music in FL only. They never ship anywhere public.

## The record

Canned Heat (Remastered 2006), 3:48. The strings are exposed enough to read in three stretches:

- **The hook**, 48.2-52.0 s (the last beat of bar 26 to bar 28): the first chorus's stabs and the chord they land on.
  Here the "other" stem still has the horns and keys in it, so which of these tones are the strings alone cannot be
  read. `reference/hook-notes.csv` is on the sixteenths; `reference/hook-notes-as-read.csv` keeps the first reading,
  where four of the seven chords sat 23-53 ms off them. One chord read at 49.725 s went to 49.661, not 49.778: it passes
  `tools/notes_vs_record.py` there and reads 2-7 dB louder, with a drum hit at 49.64; at 49.778 it fails.
- **The run and the held chord**, 137.2-141.4 s (bars 74-76): eighth notes up in octaves (D E F G G# A), a step back
  to F, then the held chord D F A, twice over. `reference/run-and-held-chord-notes.csv`. Its G#5/G#6 pair was read at
  138.170 s, 12 ms before the sixteenth at 138.182; it is on the sixteenth now (`tools/notes_vs_record.py` 15/15 after
  the move; control `--up 1`, every key a semitone up, fails 15/15).
- **The outro line**, 194.3-209.8 s (bars 104-112), under the last choruses. Here the "other" stem is at its most
  exposed in the song (`tools/where.py`: 1.9-6.7 dB under the loudest other stem, against about 9 dB in the run), and its
  held tones read like a section (`tools/section.py`: 18-25 cents wide, churning 4.4-5.6 dB about 9-11 times a second;
  one steady player reads 4.2 wide). Horns may double it. `reference/outro-line-notes.csv`.

How the notes were read: from the split-out "other" stem (Demucs 6-way), by eye on a spectrogram, with `tools/chord.py`
and `tools/lines.py` (the line on the sixteenth grid), then every key checked with `tools/notes_vs_record.py`: the hook
28/28, the run 15/15, the outro 30/30.

### The record's beat drifts

The lists are on one grid (128.105 BPM, beat 1 at 0.014 s), but the record was played by a band, not to a click.
`tools/drift.py` reads every drum hit within 40 ms of a sixteenth in each stretch and gives the median, against what the
same reading gives on a click placed exactly on the grid (its CONTROL: -1.0 to -1.1 ms in every stretch; a first
version of the tool read +12 to +19 there, because it took its 88-sample step for 2 ms, and was fixed before any number
below was kept):

| | Hook (44-56 s) | Run (132-144 s) | Outro (192-212 s) |
| --- | --- | --- | --- |
| The drums stem against the grid | -14.3 ms | -14.5 ms | +1.2 ms |
| The whole record | -13.8 ms | -15.7 ms | +6.8 ms |

So from the hook and the run to the outro, the record's beat moves 16-22 ms later. The reviewer's own reading of the
strings' rises, record against synth, agreed: -4 ms in the hook and the run, +18 in the outro. The hook's and run's lists
sit with the strings there, so `tools/render_takes.sh` renders only the outro 18 ms later, for the takes and the reel
(checked: the render's first sound moves from 269.5 to 287.6 ms). A direct reading of the strings' onsets against the
synth's was tried and dropped: sliding the synth by a known 20 ms moved its answer by 0 or 56 ms (its control failed).

### The octaves

Which keys of a stack sound is read with `tools/octave.py`, even-over-odd (dB) on the lower key, against a sawtooth: over
+12 dB the lower key is only a ghost of the upper and is left out; under +3 the upper key is only that note's own
harmonic and is left out; between, both play. On the run:

| Note | 137.245 D | 137.714 F | 138.170 G# | 138.416 A | 138.650 F | 139.400 D held |
| --- | --- | --- | --- | --- | --- | --- |
| The record | +5.1 | -4.3 | +3.9 | -1.1 | -3.3 | -1.4 |
| The render (the list as it stands, no octave desk) | +4.9 | -0.3 | +5.5 | -2.4 | -1.3 | +0.7 |
| Control: the octave desk on every key | +10.9 | +10.6 | +10.1 | +6.5 | +4.8 | +4.5 |

The record changes note by note, so its octaves are notes in the part, written into the list (D6 and G#6 are there).
They are not a desk doubling every key. The F6 that stood on the first F (137.714 s) is out: the record reads -4.3 there,
under the +3 line, and the render with it read +7.1. `tools/fit.py` leaned the other way, weakly (7.08 dB from the record
with it, 7.40 without, on an earlier row), and the octave reading is the check made for this question.

## The readings

Every reading has its tool and a control showing the tool can fail. In `src/sounds.hpp`, M means measured here and G a
guess.

| Reading | Value | Tool | Control |
| --- | --- | --- | --- |
| Tempo, bar 1 | 128.105 BPM, a beat at 0.014 s | `tools/grid.py` on the drums stem | +0.3 BPM collects 32.1, against 165.1 |
| Tuning | concert pitch: the record reads +6.6 cents on the run, -0.9 on the hook; the render +0.9 | `tools/tuning.py` | the render with Tune +50 reads +49.0 |
| Spread (how far out of tune the players sit) | 24 cents: held D5, D6 and F6 on the record read 18.7 to 28.6 cents wide, the outro 18-25; the sound 20-21 | `tools/section.py` (wide) | one player, no vibrato: 4.2 wide; the Spread knob from 0 to 3 reads 10.7 up to 28.5 (on an earlier row) |
| Vibrato rate | 5.8 Hz (the record's sway: 4.1 to 6.0 Hz) | `tools/section.py` (sway) | one player, no vibrato: 0.0 cents of sway |
| The octave up | none in the sound itself: the record's octaves are written notes | `tools/octave.py` | the Octave desk at 0 dB on every key reads +4.5 to +10.9 |
| Bow-on, the record | 10-90%: the chord 70 ms, the stabs 14-152 ms | `tools/bow.py on` | (it locks onto the second note of a render, so renders are read by the next row's tool) |
| Bow-on, the render | one player (Section 0, Spread 0, Vibrato 0, Room 0), ten notes each: hard (velocity 112) 10-90% 38 ms (36-44), soft (64) 75 ms (72-80), against the row's 36 / 260 ms blended by velocity; the full section, three seatings: 10-50% hard 21-28 ms against soft 47-59 (its 10-90% swings 28-504 ms with the players' beating, so it is not used) | `tools/bow_on_render.py` on `reference/test-ten-stabs-velocity-112.csv` / `-64.csv` | hard and soft read apart on every seating (the tool can tell a fast bow from a slow one); one hard player's 38 ms is inside the record's stabs, 14-152 |
| Let-go | a held note 110 ms, a stab 25 ms (see below) | `tools/bow.py off` | the old single 60 ms reads 435 on the stab, 312 on the chord |
| Touch (soft against hard) | 30 dB: the run plays about 7 dB over the held chord | `tools/fit.py` sweep | touch 0 leaves the run 7.0 dB under the record, 30 leaves 2.0 |
| Tone bands | `{0, 0, 7.2, 1.7, -1.3, 4.7, 10.0, 2.0, -6.5, -1.7}` dB at 200 Hz ... 12.5 kHz | `tools/fit.py --bands` | see "How close it is" |
| Width | the render's sides -9.7 dB against their sum; the record's -11.2 / -9.8 / -7.1 (Open 7), all on the "other" stem | `tools/bow.py wide` | Width 0 reads -21.7 |
| Room | 0.25: 0.5 s after the chord cuts, the render is 33 dB down; the record, after its cut at 161.9 s, 39 dB | `tools/bow.py off` | Room 2 is only 27 dB down |
| Level | trim -24.5 dB since 2026-12-02 (was -22): keys 60-88 at full velocity, ten seatings held 4 s, every state up to Room 2 with Shimmer full, peak under full scale at 44.1/48/96 kHz | `tools/stringstest` | |

### Let-go

On the record, how fast the strings fall after they stop (`tools/bow.py off`, dB a second over the first 20 dB, on the
"other" stem) depends on the note. The stabs in the hook (held about 0.2 s) cut off at 769-833 dB/s. The hook's last
chord (held 0.79 s) falls at 182, and the cut at 161.9 s at 179. So the engine lets a note go in `offShortMs` if it was
held 0.25 s or less, in `offMs` if held 0.8 s or more, and blends between the two. A short stroke stops the bow on the
string; a held note lifts off.

| | Stab (0.93 s into the hook) | The hook's last chord | The run's held chord |
| --- | --- | --- | --- |
| The record | 769-833 | 182 | (another sound keeps playing there; 179 at 161.9 s) |
| The row (110 ms held, 25 ms short) | 833 | 227 | 156-244 |
| Control: one let-go of 60 ms | 435 | 312 | 312-385 |

The held chord's reading moves with where the players are seated. Seating is random: 156 for the chord alone, 179 with
the notes before it, 244 in the whole run. `tools/stringstest` holds it: a 0.2 s stab falls 20 dB at least three times
faster than a note held 1 s (21 ms against 78). Its control, built with `-DFS_LETGO_CONTROL` (every note lets go as a
held one), fails that check (76 against 78).

### How close it is

`tools/fit.py` scores the render against the "other" stem note by note. It reads the level of each note's own harmonics
(dB, root-mean-square, one level match for the whole stretch). Today's numbers, for the row and the lists as they stand:

| | Outro | Run and held chord | Hook |
| --- | --- | --- | --- |
| **The row** | **5.85 dB** (440 harmonics) | **7.31 dB** (228) | **8.23 dB** (277) |
| The record against itself (one held piece against the next) | 4.28 dB | 5.77 dB | (no held note long enough) |
| Control: a fifth sharp | 15.75 | 16.12 | 16.88 |
| Control: no body | 6.71 | 9.34 | 9.64 |
| Control: dark (Bright -2) | 11.23 | 9.15 | 10.16 |

On the outro, the row is 1.6 dB further from the record than the record is from itself; on the run, 1.5 dB. By octave
on the outro (synth minus record): 400-800 Hz +3.8, 800-1600 +1.8, 1600-3200 +0.7, 3200-6400 -0.8, 6400-10500 -4.1. So
the synth is a little heavy low and dull at the very top there, while on the run every band from 400 Hz to 10.5 kHz was
within 1.2 dB (the bands were fitted on the run and the hook, before the outro was read). On the hook, the horns and keys
left in that stem play in the same bands.

### Steadier than the record

The record's held notes move: on `tools/fit.py`'s floor (one 0.6 s piece of a held note against the next, the same way
the synth is scored) the run moves 5.77 dB and the outro 4.28; the synth 1.45-1.71. To try to close that, the engine got
a bow arm: each player's level wanders (`swellDb` either way, new targets `swellHz` times a second) and each key's
low-pass wanders (`shadeOct` octaves, `shadeHz`). All four at 0 skip it and render byte for byte as before (the engine
draws no random numbers for them then). Scored over five seatings each (`tools/render --seed N`, through `fit.py --seed`):

| Row | Outro | Run | Hook | The synth's own floor, outro |
| --- | --- | --- | --- | --- |
| **No wander (the row)** | **5.86** | **7.46** | **8.02** | 1.57 |
| Level 6 dB and brightness 1 octave, both 1.5 Hz | 6.31 | 7.41 | 8.40 | 3.44 |
| Brightness 0.4 octave, 1.5 Hz | 5.87 | 7.41 | 8.02 | 1.99 |

The strong wander brings the synth's own movement near the record's and moves it further from the record on the outro
and the hook. The mild one costs nothing on the match, but `tools/stringstest`'s let-go check failed with it: a held note
let go in 50 ms, not 78 (it needs the stab three times faster: 21 against 50 is not). So none ships. The numbers here
are five-seating averages; "How close it is" gives seating 0, the plugin's own.

## The sound's knobs

14 knobs, in the window's groups.
- **PLAYERS:** Section (one player a desk ... the sound's own ... full desks of 8), Spread, Vibrato, and Octave (the desk
  an octave up: -36 dB is none, 0 dB is as loud as the note).
- **THE BOW:** Attack, Release (it scales both let-go times; the window shows the held one), Bow (its noise), Bright.
- **BODY, ROOM AND OUT:** Body, Width (over 1 the sides are lifted too), Room, Tune, Shimmer (none on a strings row's
  starts; the suite's shimmer beside the room, see "The Shimmer knob"), Volume. Clicking a DIFFERENT sound's card lands on that
  sound's own "As the record" (Skin Choir: Shimmer 50%, the plate lit); clicking the card already chosen keeps the knobs.

The mod wheel adds vibrato. Starting points: As the record, Stabs, Slow and wide, One violin, String
machine (the octave desk in at -6 dB), Dry, up close.

The keyboard names each C the way FL's piano roll does (2026-12-02, his pick): key 60 is C5, an octave over concert C4.

The window's section picture draws one seat a player of the loudest key (the knobs say how many seats); a seat is filled,
with its bow across it, only while the engine has that player sounding (`FsLook.desk`). Turning Octave up during a held
note adds empty squares, because a desk is seated when a key goes down. It prints no count. A seat is at most 0.55 of
the way to the next and a bow reaches at most 0.42, so at full desks the seats stay apart and the bows stay one a
player. Every seat and bow stays inside the section's sunk well: the host test measures the box they were drawn in at
the longest bows (the sound's own section, the octave desk in, widest) and at full desks; with the seats' old margin
(the well's half-width less 30, not 52) it fails, 595 against the well's 610. The octave-up desk's key ("an octave
up") is dimmed while that desk is off.

## The window

His pick, 2026-11-25: the stone world of Creed's "One Last Breath" video (`concepts/4`, "Yes, rebuild it"). Drawn in
code (`au/StringsView.mm`) over stone baked once (`au/stone.h`: value-noise grey stone, never sepia or brown, with
chipped edges, a side face 7 pt deep, a bevel lit from the top left, a drop shadow, and two or three cracks a slab,
as in the concept: jagged straight hairlines across the open stone, starting where there is 10 pt clear and tapering to both tips, forking once at most, turning away from (or ending before) any word, square, plate, knob, reading or the keys; an overcast cloud sky; THE SECTION's well a shallow
sink in the same light stone, darkened 0.12, with an inner shadow; the chosen sound and starting point on pale raised
plates; BODY, ROOM AND OUT on the same row lines as the slabs beside it, Volume under Room on the fourth). The host test proves the cracks keep clear: it bakes the stone with and
without them and counts crack pixels inside everything kept clear, 0; built with `-DFS_CRACK_CONTROL` (the cracks
told nothing to keep clear, built from the same source at 16:52) the same count is 11734. The world between the slabs is
`au/res/vista.png`: the concept's middle (its pixels 282-740 across, 5-592 down), greyed, sharpened, with its edges
faded into the sky over 34 pt; `au/build.sh` copies it into the bundle and the host test fails if the window lost it.
Words on bare stone are cut in: dark ink with a light lip under them, made with a shadow, never by drawing the word
twice (the overlap sweep would count that as words on words). White keys are a neutral pale grey, never cream. 1200 x
588 points, drawn at 2x, resizable through the kit's `window_size.h`. Readings say "cents", never the cent sign; one too wide for its knob at 13 pt
(Tune at +100 or -100) goes on two lines, the number over "cents" (`renders/window/window-tune-up-100.png`).

## Build and check

```bash
au/build.sh                     # build, sign, install (it refuses while FL has Frost Strings open)
NOINSTALL=1 au/build.sh         # build only
clang++ -std=c++17 -O2 -arch arm64 -framework Accelerate tools/stringstest.cpp -o tools/stringstest && tools/stringstest
tools/stringstest --sound skin-choir   # the same checks on the choir row (23 ok; two strings-only let-go checks skipped, saying why)
                                # the strings row: 24 ok. Failing controls, built from the same file, red on:
                                #   -DFS_STALE_RESET_CONTROL  both rows, 3 each (the Shimmer's reset too)
                                #   -DFS_SNAP_CONTROL         both rows (strings 4, choir 3: the click and knob checks)
                                #   -DFS_LETGO_CONTROL        strings only, 1 (the stab; the choir has no stab)
                                #   -DFS_STEAL_CONTROL        choir only, 1 (a stolen key cut, not faded: 9.2 dB against 4.3)
                                #   -DFS_SHIMMER_CONTROL      both rows, 2 (the Shimmer knob turns, nothing is heard)
                                #   -DFS_CHOIR_LETGO_CONTROL  choir only, 1 (kHeld's own 955 ms let-go: 8.9 dB down, not 15)
clang++ -std=c++17 -fobjc-arc -arch arm64 tools/hosttest.mm -framework AudioToolbox -framework AudioUnit -framework AppKit \
  -framework CoreAudio -framework QuartzCore -framework Accelerate -o tools/hosttest   # rebuild after ANY engine change
tools/hosttest au/build/FrostStrings.component renders/window   # the plugin in a host, and its window: 32 ok (2026-12-02:
                                # the choir row sung, every seat inside the well; its own starting points)
                                # (its knob, card and starting-point clicks use its own copy of the window's layout)
EXTRA=-DFS_TEXT_CONTROL OUT=/tmp/x/FrostStrings.component NOINSTALL=1 au/build.sh && tools/hosttest /tmp/x/FrostStrings.component /tmp/x/shots
                                # failing control: "no word is printed on top of another" FAILS (1 pair)
EXTRA=-DFS_CARD_START_CONTROL OUT=/tmp/z/FrostStrings.component NOINSTALL=1 au/build.sh && tools/hosttest /tmp/z/FrostStrings.component /tmp/z/shots
                                # failing control: a card click that keeps the old knobs; the two "lands on its As the record" checks FAIL (30 ok, 2 failed)
EXTRA=-DFS_CRACK_CONTROL OUT=/tmp/y/FrostStrings.component NOINSTALL=1 au/build.sh && tools/hosttest /tmp/y/FrostStrings.component /tmp/y/shots
                                # failing control: the cracks told nothing to keep clear, "no crack ... runs through" FAILS
tools/hosttest <bundle> <dir> --fresh-state reference/fresh-state.plist   # a fresh instance's state, for the FL project
auval -v aumu FStr FrML         # AU VALIDATION SUCCEEDED
node ~/RiderProjects/FrostSuite/tools/suite-check.mjs FrostStrings
clang++ -std=c++17 -O2 ~/RiderProjects/FrostSuite/tests/saw_test.cpp -o /tmp/saw_test && /tmp/saw_test
                                # kit/saw.hpp: 3 ok; -DSAW_NAIVE_CONTROL (a plain ramp) fails
clang++ -std=c++17 -O2 -arch arm64 -framework Accelerate tools/render.cpp -o tools/render   # the offline renderer
tools/render_takes.sh <dir>     # the three renders the takes and the reel use (the outro 18 ms later: "The record's beat drifts")
uv run -q --python 3.11 --with "numpy<2" --with soundfile python tools/drift.py "<song folder>/Stems/3 Drums (Demucs stem).wav"
                                # how far the record's beat sits off the grid in each stretch, with its click control
tools/make_reel.sh              # the listening reel (nothing is played). Re-measure its three gains if the sound changes
uv run -q --python 3.11 --with "numpy<2" --with scipy --with soundfile --with pyloudnorm python tools/takes.py \
  "<song folder>" "<song folder>/Stems/1 Other ... .wav" <dir with run-and-held-chord-notes.wav, hook-notes.wav,
  outro-line-notes.wav, each rendered with --from at its stretch's start: 137.0, 48.0, 194.0>
PY=~/.local/share/flstudio-mcp/.venv/bin/python
P="$HOME/Documents/Image-Line/FL Studio/Projects/Canned Heat - strings (Frost Strings)/Canned Heat - strings.flp"
$PY tools/fl_project.py "$P"           # the FL project (never over a copy FL has open)
$PY tools/fl_project.py --check "$P"   # 9 ok: every note on a sixteenth of its clip (control: 3 ticks late is off), the 73 notes
                                       # within 3 ms of the record (furthest 2.0; control: the outro not moved is 20 ms off; one note a sixteenth late fails),
                                       # the plugin named, colours, tempo, the record one clip from bar 1
tools/render <csv> <out.wav> --seed N  # another seating of the players (fit.py passes --seed through)
uv run -q --python 3.11 --with "numpy<2" --with soundfile python tools/bow_on_render.py <renders of reference/test-ten-stabs-*.csv>
```

The python tools run the same way (`uv run -q --python 3.11 --with "numpy<2" --with scipy --with soundfile python
tools/<tool>.py`); each one's first lines say what it reads. `tools/where.py` finds each stem by its kind in the file
name (other, bass, drums, guitar, piano, vocals); `tools/lines.py` reads a stretch from the song's start without running
off its front. Cost: a 6-key chord takes 2.2-2.6% of one core; 16 keys with full desks and the octave desk, 4.9%.

## Installing in FL (SUITE.md)

Check FL's process id and its open files first (`pgrep -x OsxFL`, then `lsof -p <pid> | grep FrostStrings`). Never
replace a copy FL has open. Never hand-write FL's plugin list. It is "in FL" only once FL's own scan lists it
(`Installed/Generators/AudioUnit/Frost Strings.fst`); then copy that (`cp -n`) into `Generators/Frost`. Both are done
(03:23 and 04:03); the 13:56, 15:42, 16:12, 16:28 and 16:54 reinstalls were made with FL not running.
