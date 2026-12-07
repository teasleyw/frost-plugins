# f0line.py STEM.wav t0 t1 OUT.png : harmonic-sum fundamental per 46 ms frame (100-800 Hz), printed every 0.25 s and plotted on the spectrogram
import sys, numpy as np, soundfile as sf, matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
y, sr = sf.read(sys.argv[1]); y = y.mean(1); t0, t1 = float(sys.argv[2]), float(sys.argv[3])
x = y[int(t0*sr):int(t1*sr)]; N = 8192; hop = 1024; win = np.hanning(N)
f = np.fft.rfftfreq(N, 1/sr); cands = 110*2**(np.arange(0, 36*4)/48)   # quarter-semitones A2..A5
names = 'C C# D D# E F F# G G# A A# B'.split()
T, F, L = [], [], []
for i in range(0, len(x)-N, hop):
    A = np.abs(np.fft.rfft(x[i:i+N]*win)); lv = 20*np.log10(np.sqrt(np.mean(x[i:i+N]**2))+1e-9)
    logA = np.log(A+1e-9)
    sc = [np.mean([logA[int(round(h*c*N/sr))] for h in range(1, 7)]) for c in cands]
    T.append(t0+(i+N/2)/sr); F.append(cands[int(np.argmax(sc))]); L.append(lv)
T, F, L = map(np.array, (T, F, L))
for t in np.arange(t0, t1, 0.25):
    k = np.argmin(abs(T-t)); m = 69+12*np.log2(F[k]/440); n = int(round(m))
    print(f'{t:6.2f}  {F[k]:6.1f} Hz {names[n%12]}{n//12-1} {100*(m-n):+4.0f}c  {L[k]:6.1f} dB')
S = 20*np.log10(np.abs(np.array([np.fft.rfft(x[i:i+N]*win) for i in range(0, len(x)-N, hop)])).T+1e-9)
fig, ax = plt.subplots(figsize=(16, 7)); ax.pcolormesh(T, f, S, vmin=S.max()-70, cmap='gray_r', shading='auto')
ax.plot(T, F, 'o', ms=2, color='black', mfc='white'); ax.set_yscale('log'); ax.set_ylim(100, 3000); ax.set_xticks(np.arange(int(t0), t1, 0.5)); ax.tick_params(labelsize=7)
fig.tight_layout(); fig.savefig(sys.argv[4], dpi=80)
