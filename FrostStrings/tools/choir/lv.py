# lv.py WAV...: peak, loudest 0.4 s rms, clipped samples, first sound and last sound above -60 dBFS
import sys, numpy as np, soundfile as sf
for f in sys.argv[1:]:
    x, sr = sf.read(f); x = x if x.ndim > 1 else x[:, None]
    pk = np.abs(x).max(); m = x.mean(1); w = int(0.4*sr)
    r = max(np.sqrt(np.mean(m[i:i+w]**2)) for i in range(0, len(m)-w, w//2))
    on = np.where(np.abs(x).max(1) > 10**(-60/20))[0]
    print(f'{f.split("/")[-1]:34} peak {20*np.log10(pk):6.1f} dBFS  loudest-0.4s rms {20*np.log10(r):6.1f}  clipped {(np.abs(x)>=1).sum()}  sound {on[0]/sr:.2f}-{on[-1]/sr:.2f} s of {len(x)/sr:.2f}')
