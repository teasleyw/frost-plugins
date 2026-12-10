# Each run note's pitch, read the same way on the record's bass and on a render: which key the line is on every 10 ms
# (a harmonic-sum reader over harmonics 2-8 on 90 ms frames), and how much of each run note it spends on its own key.
#   l4d_steps.py <record bass stem> <render.wav, from l4d_lib.ORIGIN> [--cents 6]
import sys, numpy as np, l4d_lib as L
def reader(path, origin):
    x, sr = L.read_mono(path); N = int(0.09 * sr); NF = 1 << 16; w = np.hanning(N); df = sr / NF
    def key_at(t):
        a = int((t - origin) * sr) - N // 2; F = np.abs(np.fft.rfft(x[a:a + N] * w, NF)); s = []
        for k in range(31, 40):
            f0 = 440 * 2 ** ((k - 69) / 12) * 2 ** (L.CENTS / 1200)
            s.append(np.mean([np.log(F[int(round(h * f0 / df))] + 1e-9) for h in range(2, 9)]))
        return 31 + int(np.argmax(s))
    return key_at
rec = reader(sys.argv[1], 0.0); ren = reader(sys.argv[2], L.ORIGIN)
tot = {'record': [], 'render': []}
for s, e, k in L.NOTES:
    if e - s > 0.5: continue
    ts = np.arange(s + 0.02, e - 0.02, 0.01)
    a = np.mean([rec(t) == k for t in ts]); b = np.mean([ren(t) == k for t in ts]); tot['record'].append(a); tot['render'].append(b)
    print(f'{s:6.2f}-{e:5.2f} key {k}: record on its key {a:4.0%}, render {b:4.0%}')
print(f"all run notes: record {np.mean(tot['record']):.0%}, render {np.mean(tot['render']):.0%}")
