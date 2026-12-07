# ensbias.py: what the SECTION (six singers, spread and vibrato, through Frost Strings) reads on harms.py's instrument,
# against what a single sawtooth through the same vowel reads (fitheld.py's model): the ensemble's reading bias per harmonic
import sys, glob, numpy as np, soundfile as sf
sys.argv = [sys.argv[0]] + sys.argv[1:]
exec(open(sys.argv[0].rsplit('/', 1)[0] + '/fitheld.py').read().split('lo = [')[0])   # the model only
F0 = 415.3; N = 8192
def harms(path, a, b):
    y, sr = sf.read(path); m = y.mean(1); x = m[int(a*sr):int(b*sr)]
    P = np.mean([np.abs(np.fft.rfft(x[i:i+N]*np.hanning(N)))**2 for i in range(0, max(1, len(x)-N+1), N//4)], 0)
    hs = np.array([10*np.log10(P[int(round(h*F0*N/sr))-3:int(round(h*F0*N/sr))+4].max()+1e-20) for h in range(1, 11)])
    return hs - hs[1]
rows = [harms(p, a, b) for p in sorted(glob.glob(sys.argv[1])) for a, b in [(0.8, 1.8), (1.8, 2.9)]]
ens = np.median(rows, 0)
v = [float(t) for t in sys.argv[2].split(',')]   # low,top,topq, then hz,q,db x5 (the kit's vowel)
p = np.array(v); hk = np.arange(1, 11) * F0; m = sung(p, hk, F0); m = m - m[1]
print('ensemble  ', ' '.join('%+5.1f' % x for x in ens))
print('one saw   ', ' '.join('%+5.1f' % x for x in m))
print('bias      ', ' '.join('%+5.1f' % x for x in ens - m))
print('record    ', ' '.join('%+5.1f' % x for x in H))
np.save('ensbias.npy', ens - m)
