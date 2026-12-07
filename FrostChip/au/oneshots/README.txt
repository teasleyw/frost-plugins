FROST CHIP FACTORY ONE-SHOTS (the sampler's two slots)
=======================================================

Every file is ONE note of one of William's own Frost instruments, rendered offline by its own engine (included by
path from its plugin folder), or one of his own Hagstrom guitar recordings played through Frost Acoustic's engine.
No third-party samples: Frost Piano's rows that play the FreePats Kawai upright (Ghost Town, Living Room Upright,
Boomer) are left out. Banjo and resonator are not here: they are not recorded yet (Frost Acoustic has one body, the
Hagstrom; its README says banjo and resonator come from his own recordings once he makes them).

Format: 48000 Hz, mono, 16-bit WAV, at most 4.0 s; DC removed; front trimmed to 1 ms before the note with a 1 ms
fade-in; tail cut where it falls 60 dB under the peak with a 10 ms fade (one still ringing at 4.0 s is faded over
its last 0.5 s); peak -1 dBFS. ROOT = the MIDI note it sounds at as recorded (C4 = 60).

ORDER IS FOREVER: a saved project keeps the index. New one-shots are added at the END of kSpecs in the tool.

REBUILD (from ~/RiderProjects/FrostChip):
  clang++ -std=c++17 -O2 -arch arm64 tools/make_oneshots.cpp -framework Accelerate -o build/make_oneshots
  build/make_oneshots              # renders au/oneshots/*.wav, writes src/oneshots.h and this file, runs the check
  build/make_oneshots --library    # the same, then copies them into FL: Packs > Samples > 4 Bass, Synth & Drones >
                                   # Frost Chip One-Shots > <n Family>/NN Name (note).wav
  build/make_oneshots --check [D]  # checks the WAVs (au/oneshots, or folder D), the header, and that no stray WAV is in the folder
  build/make_oneshots --control D  # plants bad copies in scratch folder D and proves the check catches each

IDX FILE                               NAME            FAMILY ROOT  SOURCE
  0 01-keys-saloon-piano.wav           SALOON PIANO    KEYS   C4    FrostPiano/src/piano.hpp, row ghost-town, key C4 (60) vel 100 held 1.60 s
  1 02-keys-saloon-high.wav            SALOON HIGH     KEYS   C5    FrostPiano/src/piano.hpp, row ghost-town, key C5 (72) vel 100 held 1.60 s
  2 03-keys-saloon-low.wav             SALOON LOW      KEYS   C3    FrostPiano/src/piano.hpp, row ghost-town, key C3 (48) vel 100 held 1.60 s, spike limited 1 dB
  3 04-keys-onions-organ.wav           ONIONS ORGAN    KEYS   C4    FrostPiano/src/piano.hpp, row green-onions-organ, key C4 (60) vel 100 held 1.60 s, its wave repeats 12 semitones under the key by design (16' drawbar / the octave-under oscillator): root = the key
  4 05-keys-leslie-organ.wav           LESLIE ORGAN    KEYS   C4    FrostPiano/src/piano.hpp, row soul-organ, key C4 (60) vel 100 held 1.60 s, its wave repeats 12 semitones under the key by design (16' drawbar / the octave-under oscillator): root = the key
  5 06-keys-clavinet.wav               CLAVINET        KEYS   C4    FrostPiano/src/piano.hpp, row maybe-your-baby-clav, key C4 (60) vel 100 held 0.80 s
  6 07-keys-fm-e-piano.wav             FM E PIANO      KEYS   E4    FrostChip/src/chip.hpp, preset E PIANO, key E4 (64) vel 100 held 1.40 s
  7 08-keys-fm-bell.wav                FM BELL         KEYS   E5    FrostChip/src/chip.hpp, preset FM BELL, key E5 (76) vel 100 held 1.00 s
  8 09-plucks-guitar-low.wav           GUITAR LOW      PLUCKS E3    FrostAcoustic/src/acoustic.hpp playing his Hagstrom recordings (FL Samples/My Acoustic Guitar), note, key E3 (52) vel 80 held 1.80 s
  9 10-plucks-guitar.wav               GUITAR          PLUCKS E4    FrostAcoustic/src/acoustic.hpp playing his Hagstrom recordings (FL Samples/My Acoustic Guitar), note, key E4 (64) vel 80 held 1.80 s, spike limited 1 dB
 10 11-plucks-guitar-high.wav          GUITAR HIGH     PLUCKS G4    FrostAcoustic/src/acoustic.hpp playing his Hagstrom recordings (FL Samples/My Acoustic Guitar), note, key G4 (67) vel 80 held 1.80 s, spike limited 4 dB
 11 12-plucks-harmonic.wav             HARMONIC        PLUCKS B5    FrostAcoustic/src/acoustic.hpp playing his Hagstrom recordings (FL Samples/My Acoustic Guitar), harmonic B5, key F7 (101) vel 80 held 2.50 s, sounds B5, spike limited 5 dB
 12 13-plucks-guitar-soft.wav          GUITAR SOFT     PLUCKS G3    FrostAcoustic/src/acoustic.hpp playing his Hagstrom recordings (FL Samples/My Acoustic Guitar), note, soft, key G3 (55) vel 40 held 1.80 s, spike limited 1 dB
 13 14-plucks-ice-rod.wav              ICE ROD         PLUCKS G4    FrostWaterHarp/src/frost_waterharp.hpp, starting point STILL ICE, bow tapped, key G4 (67) vel 90 held 0.15 s, spike limited 3 dB
 14 15-plucks-glass-rod.wav            GLASS ROD       PLUCKS C4    FrostWaterHarp/src/frost_waterharp.hpp, starting point GLASS NIGHT, bow tapped, key C4 (60) vel 90 held 0.15 s
 15 16-bass-holy-ghost.wav             HOLY GHOST      BASS   C2    FrostSynthBass/src/synth.hpp, sound holyghost, key C2 (36) vel 100 held 1.20 s, its wave repeats 12 semitones under the key by design (16' drawbar / the octave-under oscillator): root = the key
 16 17-bass-moog-slide.wav             MOOG SLIDE      BASS   C2    FrostSynthBass/src/synth.hpp, sound maybeyourbaby, key C2 (36) vel 100 held 1.20 s, its wave repeats 12 semitones under the key by design (16' drawbar / the octave-under oscillator): root = the key
 17 18-bass-panic-buzz.wav             PANIC BUZZ      BASS   C3    FrostSynthBass/src/synth.hpp, sound panic, key C3 (48) vel 100 held 1.20 s, its wave repeats 12 semitones under the key by design (16' drawbar / the octave-under oscillator): root = the key
 18 19-bass-holy-ghost-hi.wav          HOLY GHOST HI   BASS   C3    FrostSynthBass/src/synth.hpp, sound holyghost, key C3 (48) vel 100 held 1.20 s, its wave repeats 12 semitones under the key by design (16' drawbar / the octave-under oscillator): root = the key
 19 20-bass-funk-quack.wav             FUNK QUACK      BASS   C2    FrostBass/src/bass.hpp, sound changes, key C2 (36) vel 100 held 1.20 s
 20 21-bass-funk-record.wav            FUNK RECORD     BASS   C2    FrostBass/src/bass.hpp, sound record, key C2 (36) vel 100 held 1.20 s
 21 22-bass-funk-soft.wav              FUNK SOFT       BASS   C3    FrostBass/src/bass.hpp, sound soft, key C3 (48) vel 100 held 1.20 s
 22 23-bass-upright.wav                UPRIGHT         BASS   C2    FrostAcousticBass/src/abass.hpp, sound femmes, key C2 (36) vel 100 held 1.20 s, spike limited 4 dB
 23 24-bass-upright-thumb.wav          UPRIGHT THUMB   BASS   C2    FrostAcousticBass/src/abass.hpp, sound thumb, key C2 (36) vel 100 held 1.20 s, spike limited 2 dB
 24 25-bass-upright-pick.wav           UPRIGHT PICK    BASS   C3    FrostAcousticBass/src/abass.hpp, sound pick, key C3 (48) vel 100 held 1.20 s, spike limited 7 dB
 25 26-pads-strings.wav                STRINGS         PADS   C4    FrostStrings/src/strings.hpp, sound canned-heat, starting point "As the record", key C4 (60) vel 100 held 3.00 s
 26 27-pads-low-strings.wav            LOW STRINGS     PADS   C3    FrostStrings/src/strings.hpp, sound canned-heat, starting point "String machine", key C3 (48) vel 100 held 3.00 s
 27 28-pads-slow-strings.wav           SLOW STRINGS    PADS   C4    FrostStrings/src/strings.hpp, sound canned-heat, starting point "Slow and wide", key C4 (60) vel 100 held 3.00 s
 28 29-pads-string-machine.wav         STRING MACHINE  PADS   C4    FrostStrings/src/strings.hpp, sound canned-heat, starting point "String machine", key C4 (60) vel 100 held 3.00 s
 29 30-pads-one-violin.wav             ONE VIOLIN      PADS   G4    FrostStrings/src/strings.hpp, sound canned-heat, starting point "One violin", key G4 (67) vel 100 held 3.00 s
 30 31-pads-waterphone.wav             WATERPHONE      PADS   C4    FrostWaterHarp/src/frost_waterharp.hpp, starting point THE WAIL, bowed, key C4 (60) vel 90 held 3.00 s
 31 32-pads-ice-bowed.wav              ICE BOWED       PADS   C#4   FrostWaterHarp/src/frost_waterharp.hpp, starting point STILL ICE, bowed, key C#4 (61) vel 90 held 3.00 s
 32 33-chip-music-box.wav              MUSIC BOX       CHIP   C6    FrostChip/src/chip.hpp, preset MUSIC BOX, key C6 (84) vel 100 held 0.25 s
 33 34-chip-wave-music-box.wav         WAVE MUSIC BOX  CHIP   C6    FrostChip/src/chip.hpp, preset WAVE MUSIC BOX, key C6 (84) vel 100 held 0.30 s
 34 35-chip-star-bells.wav             STAR BELLS      CHIP   G5    FrostChip/src/chip.hpp, preset STAR BELLS, key G5 (79) vel 100 held 0.50 s
 35 36-chip-chime-lead.wav             CHIME LEAD      CHIP   G5    FrostChip/src/chip.hpp, preset CHIME LEAD, key G5 (79) vel 100 held 0.60 s
 36 37-chip-kalimba.wav                KALIMBA         CHIP   E5    FrostChip/src/chip.hpp, preset KALIMBA, key E5 (76) vel 100 held 0.40 s
 37 38-chip-steel-drum.wav             STEEL DRUM      CHIP   C5    FrostChip/src/chip.hpp, preset STEEL DRUM, key C5 (72) vel 100 held 0.40 s
 38 39-chip-wood-marimba.wav           WOOD MARIMBA    CHIP   C5    FrostChip/src/chip.hpp, preset WOOD MARIMBA, key C5 (72) vel 100 held 0.30 s
 39 40-chip-fm-harp.wav                FM HARP         CHIP   C5    FrostChip/src/chip.hpp, preset FM HARP, key C5 (72) vel 100 held 0.50 s
 40 41-chip-crystal-cave.wav           CRYSTAL CAVE    CHIP   G4    FrostChip/src/chip.hpp, preset CRYSTAL CAVE, key G4 (67) vel 100 held 1.60 s
 41 42-chip-glow-pad.wav               GLOW PAD        CHIP   C4    FrostChip/src/chip.hpp, preset GLOW PAD, key C4 (60) vel 100 held 2.00 s
 42 43-chip-island-pad.wav             ISLAND PAD      CHIP   C4    FrostChip/src/chip.hpp, preset WARM ISLAND PAD, key C4 (60) vel 100 held 2.00 s
 43 44-chip-jungle-mist.wav            JUNGLE MIST     CHIP   C4    FrostChip/src/chip.hpp, preset JUNGLE MIST, key C4 (60) vel 100 held 2.00 s
 44 45-chip-moon-choir.wav             MOON CHOIR      CHIP   E4    FrostChip/src/chip.hpp, preset MOONLIGHT CHOIR, key E4 (64) vel 100 held 2.00 s
 45 46-chip-half-sine-lead.wav         HALF SINE LEAD  CHIP   E5    FrostChip/src/chip.hpp, preset HALF SINE LEAD, key E5 (76) vel 100 held 0.80 s
 46 47-chip-square-lead.wav            SQUARE LEAD     CHIP   C5    FrostChip/src/chip.hpp, preset SQUARE LEAD, key C5 (72) vel 100 held 0.80 s
 47 48-chip-fm-flute.wav               FM FLUTE        CHIP   G5    FrostChip/src/chip.hpp, preset FM FLUTE, key G5 (79) vel 100 held 0.90 s
