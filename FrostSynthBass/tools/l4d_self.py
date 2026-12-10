# The record against itself (the floor a row can reach on l4d_fit.py's measure): its later runs and held notes read
# against its earlier ones, stretch for stretch (same notes, same time from the note's start).
#   l4d_self.py <record bass stem>
import sys, numpy as np, l4d_lib as L
x, sr = L.read_mono(sys.argv[1]); N = L.NOTES
def tab(notes): return L.table(x, sr, L.cells_of(notes))
pairs = {
    'run 2 vs run 1': (N[1:4], N[5:8]), 'run 3 vs run 1': (N[1:4], N[9:12]), 'run 3 vs run 2': (N[5:8], N[9:12]),
    # the held A1 after each run, its first 3 s (pieces at the same times after the note starts)
    'hold after run 2 vs after run 1': ([(66.60, 69.60, 33)], [(81.97, 84.97, 33)]),
    'hold after run 3 vs after run 1': ([(66.60, 69.60, 33)], [(85.82, 88.82, 33)]),
    # the long hold, later seconds against earlier ones (both well into the note)
    'A1 72-76 vs 68-72': ([(67.0, 72.0, 33)], [(71.0, 76.0, 33)]),
}
for name, (a, b) in pairs.items():
    ta, tb = tab(a), tab(b); n = min(len(ta), len(tb))
    s, off = L.distance(ta[:n], tb[:n]); s0, _ = L.distance(ta[:n], tb[:n], match=False)
    print(f'{name:34s} {s:5.2f} dB (level-matched; {s0:5.2f} as it stands, {off:+.1f} dB apart)')
