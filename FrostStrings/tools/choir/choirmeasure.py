"""choirmeasure.py WHAT STEM.wav t0 t1 [...]  -- read one quality of a choir stretch. Nothing is played aloud.
  env     the vowel: every harmonic of the tracked fundamental, pooled over the stretch, as dB per 1/6 octave (median)
  width   side against mid, and left/right correlation, whole and per octave
  spread  how far the singers sit from each other: energy-weighted spread (cents) round harmonics 2..8 of a HELD note
  vib     the vibrato on a held note: the strongest harmonic's pitch line, its sway rate and depth
  level   the stretch's level every 20 ms (dB), with the 10-90% rise of the first entry and the fall rate of the last stop
  control synthetic checks: a known detune spread and a known vibrato read back by the same code
"""
import sys, numpy as np, soundfile as sf
SR = 44100
def load(p, t0, t1):
    y, sr = sf.read(p); assert sr == SR, sr
    if y.ndim == 1: y = np.stack([y, y], 1)
    return y[int(t0*sr):int(t1*sr)]
def f0_track(m, N=8192, hop=1024):
    win = np.hanning(N); cands = 110*2**(np.arange(0, 36*8)/96)
    out = []
    for i in range(0, len(m)-N, hop):
        A = np.abs(np.fft.rfft(m[i:i+N]*win)); logA = np.log(A+1e-9)
        idx = np.clip(np.round(np.outer(np.arange(1, 7), cands)*N/SR).astype(int), 0, len(A)-1)
        sc = logA[idx].mean(0); out.append((i, cands[np.argmax(sc)], A, 20*np.log10(np.sqrt(np.mean(m[i:i+N]**2))+1e-9)))
    return out
def env(m, below=15):
    N = 8192; pts = []; tr = f0_track(m); top_lv = max(t[3] for t in tr)
    for i, f0, A, lv in tr:
        if lv < top_lv - below: continue
        for k in range(1, 40):
            hz = k*f0
            if hz > 8000: break
            b = int(round(hz*N/SR)); a = A[max(0,b-3):b+4].max()
            pts.append((hz, 20*np.log10(a+1e-12)))
    pts = np.array(pts); edges = 150*2**(np.arange(0, 34)/6)
    rows = []
    for lo, hi in zip(edges[:-1], edges[1:]):
        sel = pts[(pts[:,0] >= lo) & (pts[:,0] < hi), 1]
        if len(sel) >= 5: rows.append((np.sqrt(lo*hi), np.median(sel), len(sel)))
    top = max(r[1] for r in rows)
    return [(c, d-top, n) for c, d, n in rows]
def width(x):
    m = 0.5*(x[:,0]+x[:,1]); s = 0.5*(x[:,0]-x[:,1])
    r = np.corrcoef(x[:,0], x[:,1])[0,1]
    out = [('all', 10*np.log10(np.mean(s**2)/np.mean(m**2)), r)]
    M, Sd = np.fft.rfft(m), np.fft.rfft(s); L, R = np.fft.rfft(x[:,0]), np.fft.rfft(x[:,1]); f = np.fft.rfftfreq(len(m), 1/SR)
    for lo in [125, 250, 500, 1000, 2000, 4000]:
        sel = (f >= lo) & (f < 2*lo)
        cr = np.real(np.sum(L[sel]*np.conj(R[sel])))/np.sqrt(np.sum(abs(L[sel])**2)*np.sum(abs(R[sel])**2))
        out.append((f'{lo}-{2*lo}', 10*np.log10(np.sum(abs(Sd[sel])**2)/np.sum(abs(M[sel])**2)), cr))
    return out
def spread(m, f0=None):
    N = 1 << min(16, int(np.log2(len(m)))); win = np.hanning(N); f = np.fft.rfftfreq(N, 1/SR)
    P = np.mean([np.abs(np.fft.rfft(m[i:i+N]*win))**2 for i in range(0, max(1, len(m)-N+1), N//4)], 0)
    if f0 is None: f0 = f0_track(m)[len(f0_track(m))//2][1]
    res = []
    for k in range(2, 9):
        c = 1200*np.log2(np.maximum(f, 1)/(k*f0)); sel = abs(c) < 70
        w = P[sel]; mu = np.sum(w*c[sel])/np.sum(w); sd = np.sqrt(np.sum(w*(c[sel]-mu)**2)/np.sum(w))
        res.append((k, k*f0, sd, 10*np.log10(np.sum(w)+1e-20)))
    return f0, res
def vib(m, f0=None):
    N = 4096; hop = 256; win = np.hanning(N)
    if f0 is None: f0 = f0_track(m)[len(f0_track(m))//2][1]
    mw = m[:N*4]; mw = np.concatenate([mw, np.zeros(N*4 - len(mw))]) if len(mw) < N*4 else mw   # a short passage: zero-padded
    Pm = np.abs(np.fft.rfft(mw*np.hanning(N*4)))
    ks = range(1, 9); best = max(ks, key=lambda k: Pm[int(round(k*f0*N*4/SR))])
    hz0 = best*f0; line = []
    for i in range(0, len(m)-N, hop):
        A = np.abs(np.fft.rfft(m[i:i+N]*win)); b0 = int(round(hz0*N/SR)); w = int(np.ceil(hz0*0.04*N/SR))+1
        b = b0-w+np.argmax(A[b0-w:b0+w+1]); a, bb, c = np.log(A[b-1:b+2]+1e-12); d = 0.5*(a-c)/(a-2*bb+c)
        line.append(1200*np.log2((b+d)*SR/N/hz0))
    line = np.array(line); t = np.arange(len(line))*hop/SR
    line = line - np.polyval(np.polyfit(t, line, 2), t)
    F = np.abs(np.fft.rfft(line*np.hanning(len(line)), 8192)); fr = np.fft.rfftfreq(8192, hop/SR)
    sel = (fr > 2) & (fr < 9); rate = fr[sel][np.argmax(F[sel])]
    # depth: band-pass the line round the rate and read its swing (half peak-to-peak, median over cycles = sqrt2*rms)
    L = np.fft.rfft(line); fl = np.fft.rfftfreq(len(line), hop/SR); L[(fl < rate*0.6) | (fl > rate*1.5)] = 0
    bp = np.fft.irfft(L, len(line))
    return best, hz0, rate, np.sqrt(2)*np.std(bp), np.std(line)
def level(x, step=0.02):
    m = x.mean(1); n = int(step*SR)
    return np.array([20*np.log10(np.sqrt(np.mean(m[i:i+n]**2))+1e-9) for i in range(0, len(m)-n, n)])
if __name__ == '__main__':
    what = sys.argv[1]
    if what == 'control':
        t = np.arange(int(4*SR))/SR; rng = np.random.default_rng(1)
        for sd_true in [0, 10, 25]:
            det = rng.normal(0, sd_true, 12) if sd_true else np.zeros(12)
            y = sum(sum(np.sin(2*np.pi*k*220*2**(d/1200)*t + rng.uniform(0, 6.28))/k for k in range(1, 9)) for d in det)
            f0, res = spread(y, 220.0); print(f'control spread: voices sd {np.std(det):5.1f} c -> read', ' '.join(f'h{k}:{sd:.1f}' for k, _, sd, _ in res))
        for dep in [0, 20, 50]:
            ph = 2*np.pi*np.cumsum(220*2**(dep*np.sin(2*np.pi*5.5*t)/1200))/SR
            y = sum(np.sin(k*ph)/k for k in range(1, 9))
            k, hz, rate, d, sd = vib(y, 220.0); print(f'control vibrato: 5.5 Hz +-{dep} c -> read {rate:.2f} Hz +-{d:.1f} c (h{k})')
        sys.exit()
    p, t0, t1 = sys.argv[2], float(sys.argv[3]), float(sys.argv[4]); x = load(p, t0, t1); m = x.mean(1)
    if what == 'env':
        for c, d, n in env(m): print(f'{c:7.0f} Hz {d:6.1f} dB  ({n} harmonics)')
    elif what == 'width':
        for name, sm, r in width(x): print(f'{name:>10}: side {sm:6.1f} dB against mid, L/R correlation {r:5.2f}')
    elif what == 'spread':
        f0, res = spread(m, float(sys.argv[5]) if len(sys.argv) > 5 else None); print(f'note {f0:.1f} Hz')
        for k, hz, sd, lv in res: print(f'  h{k} {hz:7.1f} Hz: spread {sd:5.1f} c  ({lv:.1f} dB)')
    elif what == 'vib':
        k, hz, rate, d, sd = vib(m, float(sys.argv[5]) if len(sys.argv) > 5 else None); print(f'harmonic {k} ({hz:.0f} Hz): sway {rate:.2f} Hz, +-{d:.1f} c (line sd {sd:.1f} c)')
    elif what == 'level':
        L = level(x); pk = L.max()
        for i in range(0, len(L), 5): print(f'{t0+i*0.02:7.2f} {L[i]:6.1f}')
        a = np.argmax(L > pk-30); b10 = np.argmax(L[a:] > pk-20)+a; b90 = np.argmax(L[a:] > pk-3)+a
        print(f'entry: -20 dB at {t0+b10*0.02:.2f}, -3 dB at {t0+b90*0.02:.2f}: rise {1000*(b90-b10)*0.02:.0f} ms (peak {pk:.1f})')
