#!/bin/bash
# The Dead Easy (Left 4 Dead 2) listening reel, exactly as it was made (tools/reel.py does the work; nothing is played aloud).
#   tools/make_reel_l4d.sh [scratch folder]
# The record: Valve's DeadEasy.wav (The Parish's safe-room theme), as filed in his library, and the four stems Demucs
# (htdemucs) split from it, in reference/l4d2-deadeasy/ (THIRD-PARTY working copies, never committed or shipped). Every
# clip is his highlight in FL: 57.18-76.24 s of the cue (bars 21.25-28 at 85 BPM; the clip starts at bar 1, no cut).
set -e
cd "$(dirname "$0")/.."
T="${1:-$(mktemp -d)}"; REF=reference/l4d2-deadeasy; A=57.18; B=76.24; S="0-$(python3 -c "print($B-$A)")"
mkdir -p "$T"
RUN="uv run -q --python 3.11 --with numpy<2 --with scipy --with soundfile --with pyloudnorm python"
# the notes from the start of the highlight (l4d_lib.NOTES are written from 60.0 s: shift them by 60 - 57.18)
(cd tools && $RUN -c "import l4d_lib as L; L.write_notes('$T/notes.csv', shift=L.ORIGIN - $A)")
tools/render "$T/notes.csv" "$T/deadeasy.wav" --sound deadeasy --set tune=6 >/dev/null
tools/render "$T/notes.csv" "$T/holyghost.wav" --sound holyghost --set tune=6 >/dev/null
# clip 4 puts the synth where the record's bass was: brought to the bass stem's own loudness over the highlight
G=$($RUN -c "
import soundfile as sf, numpy as np, pyloudnorm as pyln
def loud(p, a, b):
    x, r = sf.read(p, always_2d=True); x = x[int(a*r):int(b*r)]; return pyln.Meter(r).integrated_loudness(x if x.shape[1] == 2 else np.repeat(x, 2, 1))
print(round(loud('$REF/stem-htdemucs-bass.wav', $A, $B) - loud('$T/deadeasy.wav', 0, $B - $A), 2))")
echo "the synth set to the record's bass loudness in clip 4: $G dB"
$RUN tools/reel.py "$T/reel.wav" \
 "One. The record. Left 4 Dead 2, the Parish safe room theme, the part you highlighted.|$REF/record-full.wav@$A-$B" \
 "Two. The record's bass alone, split out of it.|$REF/stem-htdemucs-bass.wav@$A-$B" \
 "Three. Frost Synth Bass, the Dead Easy sound, playing the same notes.|$T/deadeasy.wav@$S" \
 "Four. The record with Frost Synth Bass in place of its bass.|$REF/stem-htdemucs-drums.wav@$A-$B+$REF/stem-htdemucs-other.wav@$A-$B+$REF/stem-htdemucs-vocals.wav@$A-$B+$T/deadeasy.wav@$S*$G" \
 "Five. The record again.|$REF/record-full.wav@$A-$B" \
 "Six. For comparison, a wrong sound. The Holy Ghost sound on the same notes.|$T/holyghost.wav@$S"
OUT="renders/4 Dead Easy (Left 4 Dead 2) - the record, then Frost Synth Bass on the same notes (spoken labels).m4a"
mkdir -p renders && afconvert -f m4af -d aac -b 192000 "$T/reel.wav" "$OUT" && echo "wrote $OUT (from $T/reel.wav)"
