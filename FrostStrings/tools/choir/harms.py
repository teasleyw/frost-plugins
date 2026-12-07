# harms.py WAV f0 t0:t1 [t0:t1 ...] : each window's level and its harmonics h1..h10 of f0 against the window's loudest
import sys, numpy as np, soundfile as sf
y, sr = sf.read(sys.argv[1]); m = y.mean(1) if y.ndim > 1 else y; f0 = float(sys.argv[2]); N = 8192
for w in sys.argv[3:]:
    a, b = map(float, w.split(':')); x = m[int(a*sr):int(b*sr)]
    P = np.mean([np.abs(np.fft.rfft(x[i:i+N]*np.hanning(N)))**2 for i in range(0, max(1, len(x)-N+1), N//4)], 0)
    hs = [10*np.log10(P[int(round(h*f0*N/sr))-3:int(round(h*f0*N/sr))+4].max()+1e-20) for h in range(1, 11)]
    top = max(hs); lv = 10*np.log10(np.mean(x**2)+1e-20)
    print(f'{w:>11} {lv:6.1f} dB | ' + ' '.join(f'{v-top:+4.0f}' for v in hs))
