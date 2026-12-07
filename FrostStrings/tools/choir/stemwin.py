# stemwin.py DIR t0 t1 [t0 t1 ...]: each stem's rms (dBFS) in each window, and the full mix's, side by side
import sys, os, numpy as np, soundfile as sf
d = sys.argv[1]; w = list(zip(map(float, sys.argv[2::2]), map(float, sys.argv[3::2])))
names = sorted(f[:-4] for f in os.listdir(d) if f.endswith('.wav'))
print(f'{"window":>14}' + ''.join(f'{n:>9}' for n in names))
data = {n: sf.read(os.path.join(d, n + '.wav')) for n in names}
for a, b in w:
    row = []
    for n in names:
        x, sr = data[n]; x = x[int(a*sr):int(b*sr)]; row.append(10*np.log10(np.mean(x**2) + 1e-12))
    print(f'{a:6.1f}-{b:6.1f}' + ''.join(f'{v:9.1f}' for v in row))
