# Guitar 808's renders measured, never played: loudness (ITU-R BS.1770-4 integrated LUFS, K-weighted, gated), peak,
# clipped samples, and the 808 against the guitar that played it.
# Run with ~/.local/share/flstudio-mcp/.venv/bin/python (numpy, scipy, soundfile):
#   guitar808_levels.py dry.wav out.wav [dry2.wav out2.wav ...]
import math
import sys
import numpy as np
import soundfile as sf
from scipy.signal import lfilter


def kweight(x, fs):
    # BS.1770-4's two filters, from their analogue prototypes at any rate (the 48 kHz table is one case of them)
    f0, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    K = math.tan(math.pi * f0 / fs); Vh = 10 ** (G / 20); Vb = Vh ** 0.4996667741545416
    a0 = 1 + K / Q + K * K
    b = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0]
    a = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
    y = lfilter(b, a, x)
    f0, Q = 38.13547087602444, 0.5003270373238773
    K = math.tan(math.pi * f0 / fs)
    a0 = 1 + K / Q + K * K
    return lfilter([1, -2, 1], [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0], y)


def lufs(path):
    x, fs = sf.read(path, dtype="float64", always_2d=True)
    chans = [kweight(x[:, c], fs) for c in range(x.shape[1])]
    n, hop = int(0.4 * fs), int(0.1 * fs)
    if len(chans[0]) < n:
        return -200.0, x
    z = np.array([sum(np.mean(c[i:i + n] ** 2) for c in chans) for i in range(0, len(chans[0]) - n + 1, hop)])
    z = z[(-0.691 + 10 * np.log10(z + 1e-30)) > -70]
    if len(z) == 0:
        return -200.0, x
    rel = -0.691 + 10 * np.log10(z.mean()) - 10
    z = z[(-0.691 + 10 * np.log10(z)) > rel]
    return -0.691 + 10 * np.log10(z.mean()), x


if __name__ == "__main__":
    args = sys.argv[1:]
    print(f"{'file':58} {'dry LUFS':>9} {'out LUFS':>9} {'out-dry':>8} {'out peak':>9} {'clipped':>8}")
    for d, o in zip(args[0::2], args[1::2]):
        ld, _ = lufs(d)
        lo, x = lufs(o)
        pk = 20 * np.log10(np.max(np.abs(x)) + 1e-12)
        clip = int(np.sum(np.abs(x) >= 0.999))
        print(f"{o.split('/')[-1][:58]:58} {ld:9.1f} {lo:9.1f} {lo - ld:+8.1f} {pk:9.1f} {clip:8d}")
