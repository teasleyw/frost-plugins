# notecheck.py WAV NOTES.csv FROM_S: per note, the median sung pitch over its middle half (harmonic sum, 1/8-semitone
# candidates) against the note's key, in cents; also the same read on a control that is the WAV shifted by one semitone
import sys, numpy as np, soundfile as sf
y, sr = sf.read(sys.argv[1]); y = y.mean(1) if y.ndim > 1 else y; t0 = float(sys.argv[3])
notes = [tuple(map(float, l.split(','))) for l in open(sys.argv[2]) if l[0].isdigit()]
N = 8192; win = np.hanning(N); cands = 55 * 2 ** (np.arange(0, 48 * 8) / 96)
def pitch(x):
    A = np.log(np.abs(np.fft.rfft(x * win)) + 1e-9)
    sc = [np.mean([A[int(round(h * c * N / sr))] for h in range(1, 7) if h * c < sr / 2]) for c in cands]
    return cands[int(np.argmax(sc))]
def read(y):
    out = []
    for s, e, k, v in notes:
        a, b = s - t0 + 0.25 * (e - s), s - t0 + 0.75 * (e - s)
        fs = [pitch(y[int(t*sr) - N//2: int(t*sr) + N//2]) for t in np.arange(a, b, 0.05) if int(t*sr) - N//2 >= 0]
        if not fs: fs = [pitch(y[max(0, int((a+b)/2*sr) - N//2):][:N])]
        out.append(1200 * np.log2(np.median(fs) / (440 * 2 ** ((k - 69) / 12))))
    return np.array(out)
c = read(y)
for (s, e, k, v), d in zip(notes, c): print(f'  {s:6.2f}-{e:6.2f} key {int(k)}  {d:+6.0f} cents')
# control: resample up one semitone (plays faster too, so its notes drift off their windows; we only need it to read wrong)
r = 2 ** (1 / 12); ctl = np.interp(np.arange(0, len(y), r), np.arange(len(y)), y)
cc = read(np.concatenate([ctl, np.zeros(len(y) - len(ctl))]))
print(f'notes within 50 cents: {np.sum(np.abs(c) < 50)}/{len(c)}, worst {np.max(np.abs(c)):.0f} cents; control (a semitone up) within 50: {np.sum(np.abs(cc) < 50)}/{len(cc)}')
