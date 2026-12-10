# Find the row of Frost Synth Bass numbers whose Left 4 Dead 2 bass ("Dead Easy") reads most like the record's, note by
# note. The synth plays the record's notes (l4d_lib.NOTES, legato) through tools/render --row; both are read by
# l4d_lib.table and compared by l4d_lib.distance. The search sees ONLY his highlight (to 76.24 s); the rest is held out
# and scored after. The held note and the runs are scored apart and weigh the same (31 s of A1 would drown 12 short
# notes). Nothing is played.
#   l4d_fit.py <record bass stem> <render binary> [--rounds n] [--seed n] [--start best.json] [--out best.json]
#   l4d_fit.py <record bass stem> <render binary> --score "<row k=v,...>" [--sound id] [--shift s]   one row, every score
import sys, os, json, math, random, subprocess, tempfile, numpy as np
from concurrent.futures import ThreadPoolExecutor
import l4d_lib as L
arg = lambda k, d: type(d)(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else d
REC, RENDER = sys.argv[1], sys.argv[2]
x, sr = L.read_mono(REC)
FIT = L.cells_of(hi=L.SPLIT); HELD = L.cells_of(lo=L.SPLIT)
TF = L.table(x, sr, FIT); TH = L.table(x, sr, HELD)
TMP = tempfile.mkdtemp(); NOTES = f'{TMP}/notes.csv'; L.write_notes(NOTES)

# the fields searched and their limits (the rest stay at the row's defaults). The limits are tools/synthtest's sane row:
# follow at most 1.25, drive above 0, peak at least 0.1 and the lower oscillator at least 0 dB, so the Peak and Under knobs
# still change the sound over their first quarter
# (an earlier search with follow to 3 and peak to 0 ran to both edges and failed that test)
SPACE = {
    'saw': (0, 1), 'pulse': (0, 1), 'width': (0.1, 0.5), 'underDb': (0, 12), 'underSquare': (0, 1), 'apartCents': (0, 25),
    'startHz': (41, 2000), 'restHz': (41, 2000), 'openHz': (41, 6000), 'peak': (0.1, 0.9), 'riseMs': (1, 400), 'fallMs': (20, 3000),
    'follow': (0, 1.25), 'onMs': (1, 3000), 'drive': (0.02, 1), 'thinHz': (16, 140),
}
# glideMs 80: set apart from this search by the run's pitch (tools/l4d_steps.py: the render sits on each run note's own key 88%
# of the time at 80 ms, the record 87%; 150 ms, where an earlier search ran to its limit, blurred the steps to 70%)
BASE = {'glideMs': 80, 'offMs': 60, 'sag': 0, 'sagMs': 300, 'fresh': 0, 'touch': 0, 'trimDb': 0, 'bassLoss': 0}


def rowtext(r): return ','.join(f'{k}={v:.6g}' for k, v in {**BASE, **r}.items())


def render(r=None, sound=None, shift=0.0, tune=L.CENTS, name='r'):
    path = f'{TMP}/{name}-{os.getpid()}-{random.random():.9f}.wav'; notes = NOTES
    if shift:
        notes = f'{TMP}/notes-{shift}.csv'; L.write_notes(notes, shift=shift)
    cmd = [RENDER, notes, path, '--tail', '0.3', '--set', f'tune={tune}']
    if sound: cmd += ['--sound', sound]
    if r is not None: cmd += ['--row', rowtext(r)]
    subprocess.run(cmd, check=True, capture_output=True)
    y, ysr = L.read_mono(path); os.remove(path)
    return y, ysr


def scores(y, ysr):
    """the fit part matched to the record's level once; the held-out part at THAT gain (its level counts too)"""
    tf = L.table(y, ysr, FIT, L.ORIGIN); th = L.table(y, ysr, HELD, L.ORIGIN)
    run_f = np.array([c[3] for c in FIT]); run_h = np.array([c[3] for c in HELD])
    _, off = L.distance(TF, tf)
    def part(T, t, m): return L.distance(T[m], t[m] + off, match=False)[0] if m.any() else float('nan')
    s = {'fit_hold': part(TF, tf, ~run_f), 'fit_run': part(TF, tf, run_f), 'held_hold': part(TH, th, ~run_h), 'held_run': part(TH, th, run_h)}
    s['fit'] = (s['fit_hold'] + s['fit_run']) / 2; s['held'] = (s['held_hold'] + s['held_run']) / 2; s['gain'] = off
    return s


def score_row(r): return scores(*render(r))


def clip(r):
    r = {k: min(SPACE[k][1], max(SPACE[k][0], v)) for k, v in r.items()}
    # the filter in the order every row keeps and the window draws: a note starts at or under REST and is thrown up to OPEN
    r['startHz'], r['restHz'], r['openHz'] = sorted((r['startHz'], r['restHz'], r['openHz']))
    return r


def random_row(rng):
    r = {}
    for k, (a, b) in SPACE.items():
        r[k] = math.exp(rng.uniform(math.log(a), math.log(b))) if (k.endswith('Hz') or k.endswith('Ms')) and a > 0 else rng.uniform(a, b)
    return r


if '--score' in sys.argv:
    text = sys.argv[sys.argv.index('--score') + 1]
    r = None
    if text:
        r = {kv.split('=')[0]: float(kv.split('=')[1]) for kv in text.split(',')}
    y, ysr = render(r, sound=arg('--sound', '') or None, shift=arg('--shift', 0.0))
    s = scores(y, ysr)
    print(json.dumps({k: round(v, 3) for k, v in s.items()}))
    if '--detail' in sys.argv:   # where it is still off: the synth's level against the record's, per band (dB, + = synth louder)
        for nm, cells, T in (('fit', FIT, TF), ('held', HELD, TH)):
            t = L.table(y, ysr, cells, L.ORIGIN) + s['gain']; run = np.array([c[3] for c in cells])
            for part, m in (('held note', ~run), ('runs', run)):
                keep = T[m] > T.max() - 30; d = np.where(keep, t[m] - T[m], np.nan)
                print(f'{nm:4s} {part:9s}', ' '.join(f'{c:.0f}:{v:+.1f}' for c, v in zip(L.CENTRES, np.nanmean(d, 0)) if not np.isnan(v)))
    sys.exit(0)

rng = random.Random(arg('--seed', 1)); ROUNDS = arg('--rounds', 6)
pool = ThreadPoolExecutor(max_workers=arg('--workers', 8))
best = None
if '--start' in sys.argv:
    best = clip(json.load(open(sys.argv[sys.argv.index('--start') + 1]))['row'])
    best_s = score_row(best)['fit']
else:
    cand = [clip(random_row(rng)) for _ in range(arg('--random', 160))]
    res = list(pool.map(lambda r: (score_row(r)['fit'], r), cand))
    res.sort(key=lambda t: t[0]); best_s, best = res[0]
print('start', round(best_s, 3), flush=True)
step = 0.35
for rnd in range(ROUNDS):
    tries = []
    for _ in range(64):
        r = dict(best)
        for k in rng.sample(list(SPACE), rng.randint(1, 3)):
            a, b = SPACE[k]
            if (k.endswith('Hz') or k.endswith('Ms')) and a > 0: r[k] = r[k] * math.exp(rng.gauss(0, step * 1.2))
            else: r[k] = r[k] + rng.gauss(0, step * (b - a) * 0.3)
        tries.append(clip(r))
    res = list(pool.map(lambda r: (score_row(r)['fit'], r), tries))
    res.sort(key=lambda t: t[0])
    if res[0][0] < best_s: best_s, best = res[0]
    else: step *= 0.7
    print(f'round {rnd + 1}: {best_s:.3f} (step {step:.3f})', flush=True)
s = score_row(best)
out = {'row': best, 'base': BASE, 'scores': s}
print(json.dumps({k: round(v, 3) for k, v in s.items()}))
if '--out' in sys.argv: json.dump(out, open(sys.argv[sys.argv.index('--out') + 1], 'w'), indent=1)
