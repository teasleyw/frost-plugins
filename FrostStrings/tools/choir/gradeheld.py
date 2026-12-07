# gradeheld.py WAV t0 t1 [f0] : one held choir note, read the same way on the record and on a render:
#   swell (first -40 dB under its peak -> -3 dB), hold (time at >= -3 dB), fall (hold end -> -40 dB), the harmonics' levels
#   against the loudest (h1..h8), spread round h2..h4 (cents sd), L/R correlation held and in the fall, sway
import sys, numpy as np, soundfile as sf
sys.path.insert(0, sys.argv[0].rsplit('/', 1)[0]); from choirmeasure import spread, vib
SR = 44100
y, sr = sf.read(sys.argv[1]); assert sr == SR
t0, t1 = float(sys.argv[2]), float(sys.argv[3]); f0 = float(sys.argv[4]) if len(sys.argv) > 4 else 416.7
x = y[int(t0*SR):int(t1*SR)]; m = x.mean(1)
X = np.fft.rfft(m); f = np.fft.rfftfreq(len(m), 1/SR); X[(f < 300) | (f > 4000)] = 0; b = np.fft.irfft(X, len(m))
n = int(0.01*SR); Lp = np.array([np.mean(b[i:i+n]**2) for i in range(0, len(b)-n, n)])
k = int(0.1/0.01); Ls = 10*np.log10(np.convolve(Lp, np.ones(k)/k, 'same')+1e-20); pk = Ls.max(); T = np.arange(len(Ls))*0.01  # (smoothed as power: dB padded with 0 read the edges as loud)
on = np.argmax(Ls > pk-40); up = np.argmax(Ls > pk-3); hold_end = len(Ls)-1-np.argmax(Ls[::-1] > pk-3)
down = hold_end + np.argmax(Ls[hold_end:] < pk-40) if (Ls[hold_end:] < pk-40).any() else len(Ls)-1
held = x[int(T[up]*SR):int(T[hold_end]*SR)]; fall = x[int(T[hold_end]*SR):int(T[down]*SR)]
cor = lambda z: np.corrcoef(z[:, 0], z[:, 1])[0, 1] if len(z) > 100 else float('nan')
N = 8192; mm = held.mean(1); P = np.mean([np.abs(np.fft.rfft(mm[i:i+N]*np.hanning(N)))**2 for i in range(0, max(1, len(mm)-N+1), N//2)], 0)
hs = []
for h in range(1, 9):
    c = int(round(h*f0*N/SR)); hs.append(10*np.log10(P[c-3:c+4].max()+1e-20))
hs = np.array(hs) - max(hs)
_, sp = spread(mm, f0); r_, hz_, rate, depth, _ = vib(mm, f0)
print(f'swell {T[up]-T[on]:.2f} s | hold {T[hold_end]-T[up]:.2f} s | fall to -40 dB {T[down]-T[hold_end]:.2f} s | L/R corr held {cor(held):+.2f} fall {cor(fall):+.2f}')
print('harmonics h1..h8 dB: ' + ' '.join(f'{v:+.0f}' for v in hs))
print('spread h2..h4 (c): ' + ' '.join(f'{s[2]:.1f}' for s in sp[:3]) + f' | sway {rate:.1f} Hz +-{depth:.1f} c (h{r_})')
