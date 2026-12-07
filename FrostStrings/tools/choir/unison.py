# unison.py STEM t0 t1 : every 0.5 s, how much of the choir band's peak energy (150-1600 Hz, peaks within 25 dB of the
# frame's top) sits on ONE note's harmonics (the tracked fundamental, or an octave under it). Low = other notes = a chord.
# Control: --control mixes an A3 note with a C#4+E4 chord and reads both.
import sys, numpy as np, soundfile as sf
sys.path.insert(0, sys.argv[0].rsplit('/', 1)[0]); from choirmeasure import f0_track
SR = 44100; names = 'C C# D D# E F F# G G# A A# B'.split()
def frac(m):
    out = []
    for i, f0, A, lv in f0_track(m, 8192, 11025):
        N = 8192; f = np.fft.rfftfreq(N, 1/SR); P = A**2; db = 10*np.log10(P+1e-20)
        pk = [k for k in range(2, len(P)-2) if 150 < f[k] < 1600 and P[k] == P[k-2:k+3].max()]
        top = max(db[k] for k in pk); pk = [k for k in pk if db[k] > top-25]
        on = off = 0; others = []
        for k in pk:
            r = f[k]/(f0/2); c = 1200*np.log2(r/max(1, round(r)))
            if abs(c) < 40: on += P[k]
            else: off += P[k]; others.append(f[k])
        mm = 69+12*np.log2(f0/440); n = int(round(mm))
        out.append((i/SR, f'{names[n%12]}{n//12-1}', on/(on+off), lv, others))
    return out
if sys.argv[1] == '--control':
    t = np.arange(3*SR)/SR; tone = lambda hz: sum(np.sin(2*np.pi*k*hz*t)/k for k in range(1, 8))
    for name, y in [('A3 alone', tone(220)), ('A3 + C#4 + E4', tone(220)+tone(277.2)+tone(329.6))]:
        r = frac(y); print(f'control {name}: on one note {np.mean([x[2] for x in r]):.2f}')
    sys.exit()
y, sr = sf.read(sys.argv[1]); t0, t1 = float(sys.argv[2]), float(sys.argv[3]); m = y.mean(1)[int(t0*sr):int(t1*sr)]
r = frac(m)
for t, n, fr, lv, oth in r: print(f'{t0+t:6.2f} {n:4} on one note {fr:4.2f}  ({lv:5.1f} dB) others: {" ".join(f"{h:.0f}" for h in oth[:5])}')
loud = [x[2] for x in r if x[3] > max(z[3] for z in r) - 15]; print(f'median over loud frames: {np.median(loud):.2f}; frames under 0.6: {sum(1 for v in loud if v < 0.6)}/{len(loud)}')
