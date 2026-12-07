# fitvowel.py env1.txt env2.txt : fit the choir.hpp vowel model to the mean of two measured envelopes:
# saw source (1/k) -> one-pole tilt -> 2nd-order low cut -> 5 peak formants (RBJ peak, cascade) -> 3-stage top cut (6th order).
# Several starting points; prints the best numbers and the error per band.
import sys, numpy as np
from scipy.optimize import least_squares
SR = 48000
def rd(p): return {round(float(l.split()[0])): float(l.split()[2]) for l in open(p)}
a, b = rd(sys.argv[1]), rd(sys.argv[2]); keys = sorted(set(a) & set(b)); f = np.array(keys, float)
tgt = np.array([(a[k]+b[k])/2 for k in keys])
def resp(B, A, f):
    z = np.exp(-1j*2*np.pi*f/SR); return np.abs((B[0]+B[1]*z+B[2]*z*z)/(A[0]+A[1]*z+A[2]*z*z))
def peakmag(f, f0, q, db):
    w = 2*np.pi*f0/SR; A = 10**(db/40); al = np.sin(w)/(2*q); c = np.cos(w)
    return resp([1+al*A, -2*c, 1-al*A], [1+al/A, -2*c, 1-al/A], f)
def lpmag(f, f0, q):
    w = 2*np.pi*f0/SR; al = np.sin(w)/(2*q); c = np.cos(w); return resp([(1-c)/2, 1-c, (1-c)/2], [1+al, -2*c, 1-al], f)
def hpmag(f, f0, q):
    w = 2*np.pi*f0/SR; al = np.sin(w)/(2*q); c = np.cos(w); return resp([(1+c)/2, -(1+c), (1+c)/2], [1+al, -2*c, 1-al], f)
NAMES = ['tilt', 'top', 'topq', 'low']
def model(p, f):
    tilt, top, topq, low = p[:4]; fm = p[4:]
    h = 20*np.log10(260/f) - 10*np.log10(1+(f/tilt)**2) + 20*np.log10(hpmag(f, low, 0.7071)) + 60*np.log10(lpmag(f, top, topq))
    for i in range(5): h += 20*np.log10(peakmag(f, fm[3*i], fm[3*i+1], fm[3*i+2]))
    return h
def res(p): m = model(p, f); return (m - m.max()) - tgt
lo = [100, 1100, 0.5, 60,   400, 0.7, -6,  750, 0.7, -6, 1050, 0.7, -6, 1600, 0.5, -40, 2700, 0.5, -12]
hi = [6000, 4000, 2.5, 500, 750, 12, 40,  1100, 12, 40, 1500, 12, 40, 2600, 6, 6, 4500, 6, 30]
best = None
for top in [1500, 2200, 3500]:
    for tilt in [300, 1000, 4000]:
        p0 = [tilt, top, 1.0, 250, 580, 3, 12, 910, 4, 12, 1260, 6, 10, 2100, 1.0, -20, 3800, 1.5, 10]
        r = least_squares(res, p0, bounds=(lo, hi))
        if best is None or r.cost < best.cost: best = r
p = best.x; m = model(p, f); m -= m.max()
print('tilt %.0f Hz, top cut %.0f Hz q %.2f (6th order), low cut %.0f Hz' % tuple(p[:4]))
for i in range(5): print(f'formant {i+1}: {p[4+3*i]:6.0f} Hz  q {p[5+3*i]:5.2f}  {p[6+3*i]:+5.1f} dB')
for k, t, mm in zip(keys, tgt, m): print(f'{k:6d} Hz  record {t:6.1f}  model {mm:6.1f}  {mm-t:+5.1f}')
print('rms error %.2f dB (bands %d-%d)' % (np.sqrt(np.mean((m-tgt)**2)), keys[0], keys[-1]))
np.save(sys.argv[3] if len(sys.argv) > 3 else 'vowel_fit.npy', p)
