# fitheld2.py: fitheld.py with the ENSEMBLE bias taken off the targets (ensbias.npy from ensbias.py, in this folder): the fit that ships as "Skin held"
# fitheld.py: fit the held choir's vowel (kit/choir.hpp's model: low cut, 5 broad peaks, 6th-order top cut) to the held
# note's own harmonics, a sawtooth on G#4 (415.3 Hz) as the source. Targets: the medians of h1..h10 over six windows
# (6-stem vocals 71-72, 72-73 s; library vocals stem 27.3-28.3, 28.3-29.3, 71-72, 72-73 s), and the 6-stem envelope's
# top bands (5.1, 5.7, 6.4 kHz). Peaks kept broad (Q <= 3) so a key a semitone away is not much louder or softer.
# Prints the numbers, the error per point, and the level of a sawtooth through it on every key C3..C6.
import numpy as np
from scipy.optimize import least_squares
SR = 48000; F0 = 415.3
H0 = [-13.5, 0, -11.5, -19, -28, -23, -27.5, -22, -44.5, -31.5]; H = list(np.array(H0) - np.load('ensbias.npy'))   # the record, less what the ensemble's spread takes off each harmonic on this instrument (ensbias.py)
pts = [(k * F0, H[k - 1], k) for k in range(1, 11)] + [(5085, -36.3, None), (5708, -42.0, None), (6407, -58.8, None)]
f = np.array([p[0] for p in pts]); tgt = np.array([p[1] for p in pts])
def resp(B, A, f):
    z = np.exp(-1j * 2 * np.pi * f / SR); return np.abs((B[0] + B[1] * z + B[2] * z * z) / (A[0] + A[1] * z + A[2] * z * z))
def peak(f, f0, q, db):
    w = 2 * np.pi * f0 / SR; A = 10 ** (db / 40); al = np.sin(w) / (2 * q); c = np.cos(w)
    return resp([1 + al * A, -2 * c, 1 - al * A], [1 + al / A, -2 * c, 1 - al / A], f)
def lp(f, f0, q):
    w = 2 * np.pi * f0 / SR; al = np.sin(w) / (2 * q); c = np.cos(w); return resp([(1 - c) / 2, 1 - c, (1 - c) / 2], [1 + al, -2 * c, 1 - al], f)
def hp(f, f0, q):
    w = 2 * np.pi * f0 / SR; al = np.sin(w) / (2 * q); c = np.cos(w); return resp([(1 + c) / 2, -(1 + c), (1 + c) / 2], [1 + al, -2 * c, 1 - al], f)
def vowel(p, f):
    low, top, topq = p[:3]; fm = p[3:]
    h = 20 * np.log10(hp(f, low, 0.7071)) + 60 * np.log10(lp(f, top, topq))
    for i in range(5): h += 20 * np.log10(peak(f, fm[3 * i], fm[3 * i + 1], fm[3 * i + 2]))
    return h
def sung(p, f, f0):   # a sawtooth on f0: harmonic k at 1/k
    return vowel(p, f) + 20 * np.log10(f0 / f)
def res(p):
    m = sung(p, f, F0); return (m - m[1]) - tgt   # h2 is the 0 dB point, as measured
lo = [100, 2500, 0.5,  600, 0.5, 0,   1000, 0.5, -12, 1800, 0.5, -12, 2600, 0.5, -12, 3600, 0.5, -12]
hi = [500, 9000, 1.5, 1000, 3.0, 24,  1800, 3.0, 24,  2600, 3.0, 24,  3600, 3.0, 24,  5000, 3.0, 24]
best = None
for top in [4000, 6000]:
    for low in [200, 380]:
        for g1 in [6, 14]:
            x0 = [low, top, 0.7, 830, 1.5, g1, 1300, 1.5, 3, 2200, 1.5, 0, 3200, 1.5, 0, 4200, 1.5, 0]
            r = least_squares(res, x0, bounds=(lo, hi))
            if best is None or r.cost < best.cost: best = r
p = best.x; e = res(p)
print('rms %.2f dB over %d points' % (np.sqrt(np.mean(e ** 2)), len(e)))
print('low %.0f  top %.0f q %.2f' % tuple(p[:3]))
for i in range(5): print('peak %.0f Hz q %.2f %+.1f dB' % tuple(p[3 + 3 * i: 6 + 3 * i]))
for (hz, t, k), d in zip(pts, e): print(f'  {"h%d" % k if k else "band"} {hz:6.0f} Hz  target {t:6.1f}  fit {t + d:6.1f}  ({d:+.1f})')
# a sawtooth through it on every key: its rms against the loudest key
keys = np.arange(48, 85); lv = []
for key in keys:
    f0 = 440 * 2 ** ((key - 69) / 12); hk = np.arange(1, int(16000 / f0) + 1) * f0
    lv.append(10 * np.log10(np.sum(10 ** (sung(p, hk, f0) / 10))))
lv = np.array(lv) - max(lv); steps = np.abs(np.diff(lv))
print('levels C3..C6 (dB):', ' '.join('%.0f' % v for v in lv))
print('worst step between neighbouring keys %.2f dB (at key %d)' % (steps.max(), keys[steps.argmax()]))
np.save('heldfit2.npy', p)
