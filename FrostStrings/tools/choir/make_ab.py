# make_ab.py OUT PLUGIN_WAV FULLSONG LEADSTEM : the record's held choir, then Frost Strings' Skin Choir on the same note,
# for listening side by side (nobody here listens: it is measured). Four parts, 1 s of silence between:
#   1 the full song 70.7-75.0 s (the choir in the mix)   2 the lead (vocals) stem 70.7-75.0 s (the choir alone)
#   3 the lead stem 26.9-31.5 s (the other held note)   4 Frost Strings, key 68; every part levelled to part 2's rms
# 48 kHz 24-bit, peak -1 dBFS, 10 ms fades on each part. Prints each part's start, rms and peak.
import sys, numpy as np, soundfile as sf
from scipy.signal import resample_poly
SR = 48000
def clip(path, a=None, b=None):
    x, sr = sf.read(path); x = x if x.ndim > 1 else np.stack([x, x], 1)
    if a is not None: x = x[int(a * sr):int(b * sr)]
    if sr != SR: x = resample_poly(x, SR // 100, sr // 100, axis=0) if sr == 44100 else resample_poly(x, SR, sr, axis=0)
    f = int(0.01 * SR); r = np.ones(len(x)); r[:f] = np.linspace(0, 1, f); r[-f:] = np.linspace(1, 0, f)
    return x * r[:, None]
rms = lambda x: np.sqrt(np.mean(x ** 2))
out, plug, full, lead = sys.argv[1:5]
parts = [('the record, full song 70.7-75.0 s', clip(full, 70.7, 75.0)), ('the record, lead stem 70.7-75.0 s', clip(lead, 70.7, 75.0)),
         ('the record, lead stem 26.9-31.5 s', clip(lead, 26.9, 31.5)), ('Frost Strings, Skin Choir, key 68', clip(plug))]
parts = [(n, x * rms(parts[1][1]) / rms(x)) for n, x in parts]   # every part at the lead stem's rms: a fair A-B
gap = np.zeros((SR, 2)); y = []; at = []
for name, x in parts: at.append(sum(len(z) for z in y) / SR); y += [x, gap]
y = np.concatenate(y[:-1]); g = 10 ** (-1 / 20) / np.abs(y).max(); y *= g
for (name, x), t in zip(parts, at):
    print(f'{t:5.1f} s  {name:38s} rms {20 * np.log10(rms(x * g)):6.1f} dBFS  peak {20 * np.log10(np.abs(x * g).max()):6.1f} dBFS')
sf.write(out, y, SR, subtype='PCM_24'); print('peak %.2f dBFS, %.1f s' % (20 * np.log10(np.abs(y).max()), len(y) / SR))
