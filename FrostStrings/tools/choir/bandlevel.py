# bandlevel.py STEM t0 t1 [lo hi] : 400-1500 Hz level every 50 ms (the choir's own band, less drum leak); rise 10-90% and fall slope
import sys, numpy as np, soundfile as sf
y, sr = sf.read(sys.argv[1]); m = y.mean(1); t0, t1 = float(sys.argv[2]), float(sys.argv[3])
lo, hi = (float(sys.argv[4]), float(sys.argv[5])) if len(sys.argv) > 5 else (400, 1500)
x = m[int(t0*sr):int(t1*sr)]; X = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1/sr); X[(f < lo) | (f > hi)] = 0; x = np.fft.irfft(X, len(x))
n = int(0.05*sr); L = np.array([20*np.log10(np.sqrt(np.mean(x[i:i+n]**2))+1e-9) for i in range(0, len(x)-n, n)]); T = t0 + np.arange(len(L))*0.05
print(' '.join(f'{t:.2f}:{l:.0f}' for t, l in zip(T, L)))
pk = L.max(); i10 = np.argmax(L > pk-20); i90 = np.argmax(L > pk-1.0)
print(f'peak {pk:.1f} dB at {T[np.argmax(L)]:.2f}; first -20 dB {T[i10]:.2f}, first -1 dB {T[i90]:.2f}')
