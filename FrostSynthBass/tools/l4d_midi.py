# The Dead Easy bass line as a MIDI file, timed from the START OF THE CUE at 85 BPM: dropped at bar 1 under the cue in his
# L4D2 Music Director project (the clip starts at bar 1 with no cut), every note lands on the record's.
#   l4d_midi.py <out.mid>
import sys, mido, l4d_lib as L
BPM, PPQ = 85, 960
mid = mido.MidiFile(ticks_per_beat=PPQ); tr = mido.MidiTrack(); mid.tracks.append(tr)
tr.append(mido.MetaMessage('set_tempo', tempo=mido.bpm2tempo(BPM)))
tr.append(mido.MetaMessage('track_name', name='Frost Synth Bass - Dead Easy'))
tick = lambda s: round(s * BPM / 60 * PPQ)
ev = []
for i, (s, e, k) in enumerate(L.NOTES):
    end = e + (0.012 if i + 1 < len(L.NOTES) and abs(L.NOTES[i + 1][0] - e) < 1e-6 else 0)   # joined to the next: it slides
    ev += [(tick(s), 1, k), (tick(end), 0, k)]
ev.sort(key=lambda v: (v[0], v[1]))
now = 0
for t, on, k in ev:
    tr.append(mido.Message('note_on', note=k, velocity=100 if on else 0, time=t - now)); now = t
mid.save(sys.argv[1]); print('wrote', sys.argv[1], len(L.NOTES), 'notes')
