# letgo.py SCRATCH LEADSTEM [offMs ...] [-- render options]: the choir row's let-go against the record, run from
# FrostStrings/. Renders demo-held.csv on four seatings for each let-go (0 = the row as it is) and reads, after the note,
# the G#5 and G#6 bands in 0.25 s steps against the note's peak (both held notes of the record, averaged) and
# gradeheld's fall to -40 dB. Anything after "--" goes to tools/render as it is: "-- --set shimmer=0.5" tries a knob.
import sys, subprocess, itertools, numpy as np, soundfile as sf
from scipy.signal import butter, sosfilt
S, L = sys.argv[1], sys.argv[2]; rest = sys.argv[3:]; EXTRA = rest[rest.index('--') + 1:] if '--' in rest else []
OFFS = [float(a) for a in (rest[:rest.index('--')] if '--' in rest else rest)] or [0]
def prof(m, sr, on, off):
    b = lambda lo, hi: sosfilt(butter(4, [lo, hi], 'band', fs=sr, output='sos'), m)
    lv = lambda h, t: 10 * np.log10((h[int(t * sr):int((t + 0.25) * sr)] ** 2).mean() + 1e-20)
    g5, g6 = b(760, 900), b(1580, 1750)
    pk = max(lv(g5, t) for t in np.arange(on, off, 0.125)); ts = off + 0.25 * np.arange(7)
    return np.array([lv(g5, t) - pk for t in ts]), np.array([lv(g6, t) - pk for t in ts])
def fall(m, sr):   # gradeheld's: 300-4000 Hz, 10 ms power, 100 ms smoothing, last -3 dB -> -40 dB
    X = np.fft.rfft(m); f = np.fft.rfftfreq(len(m), 1 / sr); X[(f < 300) | (f > 4000)] = 0; b = np.fft.irfft(X, len(m))
    n = int(0.01 * sr); Lp = np.array([np.mean(b[i:i + n] ** 2) for i in range(0, len(b) - n, n)])
    Ls = 10 * np.log10(np.convolve(Lp, np.ones(10) / 10, 'same') + 1e-20); pk = Ls.max()
    he = len(Ls) - 1 - np.argmax(Ls[::-1] > pk - 3); d = np.argmax(Ls[he:] < pk - 40)
    return d * 0.01 if (Ls[he:] < pk - 40).any() else float('nan')
x, sr = sf.read(L); m = x.mean(1)
r = [prof(m, sr, 27.1, 28.6), prof(m, sr, 70.95, 72.3)]; R5 = (r[0][0] + r[1][0]) / 2; R6 = (r[0][1] + r[1][1]) / 2
print('record falls: %.2f %.2f' % (fall(m[int(26.9 * sr):int(31.0 * sr)], sr), fall(m[int(70.7 * sr):int(74.5 * sr)], sr)))
rows = []
for off, seed in itertools.product(OFFS, [1, 2, 3, 4]):
    out = f'{S}/shim/g.wav'
    subprocess.run(['tools/render', 'tools/choir/demo-held.csv', out, '--sound', 'skin-choir', '--tail', '3', '--rate', '44100', '--seed', str(seed), ] + (['--row', f'offMs={off},offShortMs={off}'] if off else []) + EXTRA, check=True, capture_output=True)
    y, s2 = sf.read(out); ym = y.mean(1); p5, p6 = prof(ym, s2, 0, 1.45)
    e = np.sqrt(np.mean(np.r_[p5 - R5, p6 - R6] ** 2)); fl = fall(ym, s2)
    rows.append((off, seed, e, fl, p5[:3]))
for off in OFFS:
    z = [r for r in rows if r[0] == off]
    print(f'off {off}: bands err', ' '.join('%.1f' % r[2] for r in z), '| fall', ' '.join('%.2f' % r[3] for r in z), '| G#5 first 3 blocks', ' / '.join(' '.join('%.0f' % a for a in r[4]) for r in z))
