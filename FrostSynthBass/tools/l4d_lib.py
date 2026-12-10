# The Left 4 Dead 2 row ("Dead Easy"): the record's notes, its note-by-note table, and the distance between two tables.
# The record: Valve's L4D2 safe-room theme for The Parish (sound/music/stmusic/DeadEasy.wav, 44.1 kHz stereo), the
# bass Demucs (htdemucs) splits out of it. From 60.28 s a synth bass holds A1 (55.2 Hz, the cue sits about 6 cents
# sharp) for 31 s, broken three times by a falling run C#2 C2 A#1 back to A1, and ends on A#1 C2 at 91.6 s.
# The owner highlighted 57.2-76.2 s of it (bars 21.25-28 of his FL project at 85 BPM, the clip starting at 0 s with
# no cut): that is the FIT part. 76.2-91.6 s is HELD OUT (two more runs and the ending), which the search never sees.
# Steps read by a harmonic-sum pitch reader on 90 ms frames (README "Dead Easy" has the table and the tool).
import numpy as np, soundfile as sf

ORIGIN = 60.0        # renders start here (seconds of the record)
SPLIT = 76.24        # the end of his highlight: fit before it, held out after
CENTS = 6.0          # the record's tuning against A440 (the held A1 reads 55.18-55.19 Hz on its 4th harmonic)
CENTRES = [50 * 2 ** (i / 3) for i in range(18)]   # third-octave bands, 50 Hz .. 2.5 kHz

# (start s, end s, key) as the record plays them; the synth plays every one joined to the next (legato)
NOTES = [
    (60.28, 65.93, 33),                                            # A1 comes in after the cue's 0.25 s stop
    (65.93, 66.16, 37), (66.16, 66.42, 36), (66.42, 66.60, 34),    # run 1: C#2 C2 A#1
    (66.60, 81.31, 33),
    (81.31, 81.55, 37), (81.55, 81.77, 36), (81.77, 81.97, 34),    # run 2
    (81.97, 85.12, 33),
    (85.12, 85.32, 37), (85.32, 85.60, 36), (85.60, 85.82, 34),    # run 3
    (85.82, 90.85, 33),
    (90.85, 91.36, 34), (91.36, 91.60, 36),                         # the ending: A#1 C2, then it stops
]


def read_mono(path):
    x, sr = sf.read(path, always_2d=True)
    return x.mean(axis=1), sr


def write_notes(path, notes=NOTES, shift=0.0, vel=100, join=0.012):
    """the notes as tools/render reads them, from ORIGIN; each held `join` s past the next start so they play legato"""
    with open(path, 'w') as f:
        for i, (s, e, k) in enumerate(notes):
            end = e + (join if i + 1 < len(notes) and abs(notes[i + 1][0] - e) < 1e-6 else 0)
            f.write(f'{s - ORIGIN + shift:.4f},{end - ORIGIN + shift:.4f},{k},{vel}\n')


def cells_of(notes=NOTES, lo=None, hi=None):
    """the stretches the table reads: every run note whole (from 20 ms in), and a held note in growing pieces (the
    first quarter second, the next, then half a second, then whole seconds), clipped to [lo, hi)"""
    out = []
    for s, e, k in notes:
        if e - s < 0.5:
            pieces = [(s + 0.02, e)]
        else:
            edges = [s + 0.02, s + 0.25, s + 0.5, s + 1.0]
            t = s + 2.0
            while t < e - 0.3: edges.append(t); t += 1.0
            edges.append(e)
            pieces = list(zip(edges[:-1], edges[1:]))
        for a, b in pieces:
            if lo is not None: a = max(a, lo)
            if hi is not None: b = min(b, hi)
            if b - a >= 0.12: out.append((a, b, k, e - s < 0.5))
    return out


def table(x, sr, cells, origin=0.0):
    """band levels (dB) of x in each cell; x starts at `origin` seconds of the record"""
    rows = []
    for a, b, _, _ in cells:
        seg = x[int((a - origin) * sr):int((b - origin) * sr)]
        X = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 16)) ** 2 / len(seg); f = np.fft.rfftfreq(1 << 16, 1 / sr)
        rows.append([10 * np.log10(X[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].sum() + 1e-30) for c in CENTRES])
    return np.array(rows)


def distance(rec, other, reach=30.0, match=True):
    """mean |dB| over the (cell, band) places the record has within `reach` dB of its loudest; `other` is brought to
    the record's level ONCE over all of them (match=False: as it stands). Returns (score, other's offset in dB)."""
    keep = rec > rec.max() - reach
    off = np.mean((rec - other)[keep]) if match else 0.0
    return float(np.mean(np.abs(other + off - rec)[keep])), float(off)
