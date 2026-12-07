# ready.py IN OUT: a sample ready to drop in: front silence (under -60 dBFS) trimmed, the tail cut 0.1 s after it falls
# under -60, peak set to -1 dBFS, 5 ms fade in and 30 ms fade out, 24-bit WAV at the source's rate
import sys, numpy as np, soundfile as sf
x, sr = sf.read(sys.argv[1]); x = x if x.ndim > 1 else x[:, None]
loud = np.where(np.abs(x).max(1) > 10 ** (-60 / 20))[0]
a, b = loud[0], min(len(x), loud[-1] + int(0.1 * sr)); x = x[a:b].copy()
x *= 10 ** (-1 / 20) / np.abs(x).max()
fi, fo = int(0.005 * sr), int(0.03 * sr)
x[:fi] *= np.linspace(0, 1, fi)[:, None]; x[-fo:] *= np.linspace(1, 0, fo)[:, None]
sf.write(sys.argv[2], x, sr, subtype='PCM_24')
