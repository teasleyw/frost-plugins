# peaks.py STEM.wav t0 t1 [n]: the strongest spectral peaks of a stretch (averaged), as Hz, note, dB; plus width
import sys, numpy as np, soundfile as sf
y, sr = sf.read(sys.argv[1]); t0, t1 = float(sys.argv[2]), float(sys.argv[3]); n = int(sys.argv[4]) if len(sys.argv) > 4 else 25
x = y[int(t0*sr):int(t1*sr)]
m = x.mean(1); s = 0.5*(x[:,0]-x[:,1])
N = 16384; hop = 4096; win = np.hanning(N)
P = np.mean([np.abs(np.fft.rfft(m[i:i+N]*win))**2 for i in range(0, len(m)-N, hop)], 0)
f = np.fft.rfftfreq(N, 1/sr); db = 10*np.log10(P+1e-20); db -= db.max()
names = 'C C# D D# E F F# G G# A A# B'.split()
pk = [i for i in range(2, len(P)-2) if f[i] > 70 and f[i] < 5000 and P[i] == P[i-2:i+3].max()]
pk = sorted(pk, key=lambda i: -P[i])[:n]
for i in sorted(pk):
    # parabolic interpolation
    a, b, c = db[i-1], db[i], db[i+1]; d = 0.5*(a-c)/(a-2*b+c); hz = (i+d)*sr/N
    midi = 69+12*np.log2(hz/440); k = int(round(midi))
    print(f'{hz:8.1f} Hz  {names[k%12]}{k//12-1:<2} {100*(midi-k):+5.0f}c  {b:6.1f} dB')
print(f'side vs mid: {10*np.log10(np.mean(s**2)/np.mean(m**2)):.1f} dB')
