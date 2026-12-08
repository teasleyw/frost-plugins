# match.py: tune a modelled pedal to the owner's own real one, iteration by iteration.
# The owner, 2026-12-08: "if its specifically tryign to be a boss pedal ... we should be making iterations to see if we can
# get an exact match of the pedal". One probe file goes through the real pedal (recorded) and through the model
# (rendered); this lines the two up and says, part by part, how far apart they are, in numbers the next change to the
# model can act on: its tone (third-octave bands of a quiet sweep), its drive (how loud each step of a sine gets, at
# three pitches), its harmonics, a guitar-like phrase, and its noise. README "Matching the real pedals" is the procedure.
#
#   python3 tools/match.py probe probe.wav
#       the probe: 48 kHz, 24-bit, mono, about 40 s (a click, a quiet sweep, stepped sines, plucked notes)
#   python3 tools/match.py compare probe.wav real.wav model.wav [--loop loopback.wav]
#       one recording of the real pedal against one render of the model at the same knobs
#   python3 tools/match.py batch probe.wav takes/ --render "CMD {in} {out} dist={dist} ..." [--loop loopback.wav] [--json out.json]
#       every take in a folder: its knobs come from its file name (ds1_dist50_tone0_level50.wav: dist=0.5 tone=0 level=0.5;
#       a knob's name is letters only), the model is rendered for each with --render ({dist} is 0.5, {dist_pct} 50), and
#       each is compared; one line each and a total
#   python3 tools/match.py fit probe.wav real.wav --render "CMD ... vfs={x}" --x 1,2,4,8 [--loop loopback.wav]
#       the same take against renders across one setting (the interface's volts at full scale, a pot's taper): which fits
#
# A real pedal: its own recording from the interface's input, the probe played from the interface's output into it.
# The loopback (the interface's output cabled straight to its input, same gain, the probe recorded) takes the
# interface's own latency, level and frequency response out of the comparison; without it they count against the pedal.
# The model render must not be peak-normalised (DS-1: ds1test render ... vfs=V, V = the interface's volts at full scale).
#
# Only numpy (any Blender's own Python has it, as does ~/.local/share/flstudio-mcp/.venv); WAV read and written here.
import json, math, os, re, shlex, struct, subprocess, sys, tempfile
import numpy as np

SR = 48000

# ------------------------------------------------------------------------------------------------ the probe, part by part
# Every part's place is fixed by this table, so compare finds each part in any recording by the click alone.
STEP_FREQS = (110.0, 440.0, 1760.0)                  # low E's octave, A, and a lead note's harmonics
STEP_LEVELS = tuple(range(-48, -5, 6))               # dBFS, -48 .. -6
STEP_LEN, STEP_GAP = 0.5, 0.1                        # seconds
SWEEP_LEN, SWEEP_DB = 8.0, -36.0
PLUCKS = [(82.41, 0.7), (110.0, 0.7), (146.83, 0.7), (196.0, 0.7), (246.94, 0.7), (329.63, 0.7), ("chord", 2.4)]


def layout():
    """[(name, start, length)] in samples"""
    parts, t = [], 0
    def put(name, secs):
        nonlocal t
        parts.append((name, t, int(round(secs * SR)))); t += int(round(secs * SR))
    put("noise", 0.5); put("click", 0.5); put("sweep", SWEEP_LEN); put("rest", 1.0)
    for f in STEP_FREQS:
        for db in STEP_LEVELS:
            put(f"step {f:g} {db}", STEP_LEN); put("gap", STEP_GAP)
    for k, (f, secs) in enumerate(PLUCKS):
        put(f"pluck {k}", secs)
    put("tail", 1.0)
    return parts


def part(name):
    for n, s, l in layout():
        if n == name: return s, l
    raise KeyError(name)


def fade(x, ms=10):
    n = min(len(x) // 2, int(SR * ms / 1000)); w = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, n))
    x[:n] *= w; x[len(x) - n:] *= w[::-1]; return x


def pluck(f, secs, rng):
    """a plucked string (Karplus-Strong): a guitar's shape without anybody's recording"""
    n = int(round(secs * SR)); d = SR / f; L = int(d); frac = d - L
    buf = list(rng.uniform(-1, 1, L)); y = np.zeros(n); prev = 0.0
    for i in range(n):
        v = buf[i % L]
        y[i] = v
        nv = 0.996 * (0.5 * (v + buf[(i + 1) % L]) * (1 - frac) + frac * prev)
        prev = v; buf[i % L] = nv
    return y


_PROBE = None
def make_probe():
    """the probe, made once (the plucks take a few seconds in plain Python)"""
    global _PROBE
    if _PROBE is None: _PROBE = _make_probe()
    return _PROBE


def _make_probe():
    rng = np.random.default_rng(20261208)
    x = np.zeros(sum(l for _, _, l in layout()))
    s, _ = part("click"); x[s] = 0.5                                     # one sample at -6 dBFS
    s, l = part("sweep"); t = np.arange(l) / SR; f0, f1 = 20.0, 20000.0; k = math.log(f1 / f0)
    x[s:s + l] = fade(10 ** (SWEEP_DB / 20) * np.sin(2 * np.pi * f0 * SWEEP_LEN / k * (np.exp(t / SWEEP_LEN * k) - 1)), 20)
    for f in STEP_FREQS:
        for db in STEP_LEVELS:
            s, l = part(f"step {f:g} {db}"); t = np.arange(l) / SR
            x[s:s + l] = fade(10 ** (db / 20) * np.sin(2 * np.pi * f * t))
    for k, (f, secs) in enumerate(PLUCKS):
        s, l = part(f"pluck {k}")
        y = (pluck(82.41, secs, rng) + pluck(123.47, secs, rng) + pluck(164.81, secs, rng)) if f == "chord" else pluck(f, secs, rng)
        x[s:s + l] = fade(y / np.max(np.abs(y)) * 10 ** (-12 / 20), 3)
    return x


# ------------------------------------------------------------------------------------------------ WAV, numpy only
def read_wav(path):
    b = open(path, "rb").read()
    if b[:4] != b"RIFF" or b[8:12] != b"WAVE": raise SystemExit(f"{path}: not a WAV file")
    i, fmt, data = 12, None, None
    while i + 8 <= len(b):
        cid, n = b[i:i + 4], struct.unpack("<I", b[i + 4:i + 8])[0]
        if cid == b"fmt ": fmt = b[i + 8:i + 8 + n]
        elif cid == b"data": data = b[i + 8:i + 8 + n]
        i += 8 + n + (n & 1)
    tag, ch, sr = struct.unpack("<HHI", fmt[:8]); bits = struct.unpack("<H", fmt[14:16])[0]
    if tag == 0xFFFE: tag = struct.unpack("<H", fmt[24:26])[0]
    data = data[:len(data) // (bits // 8 * ch) * (bits // 8 * ch)]
    if tag == 3: x = np.frombuffer(data, "<f4" if bits == 32 else "<f8").astype(np.float64)
    elif bits == 16: x = np.frombuffer(data, "<i2") / 32768.0
    elif bits == 24:
        a = np.frombuffer(data, np.uint8).reshape(-1, 3).astype(np.int32)
        v = a[:, 0] | (a[:, 1] << 8) | (a[:, 2] << 16); x = ((v ^ 0x800000) - 0x800000) / 8388608.0
    elif bits == 32: x = np.frombuffer(data, "<i4") / 2147483648.0
    else: raise SystemExit(f"{path}: {bits}-bit WAV not read")
    x = x.reshape(-1, ch)
    c = int(np.argmax((x ** 2).sum(axis=0)))   # an interface records two channels with one silent: the one with the signal
    return resample(x[:, c], sr), ch, c


def resample(x, sr):
    if sr == SR: return x
    n = int(round(len(x) * SR / sr)); X = np.fft.rfft(x); m = n // 2 + 1
    Y = np.zeros(m, complex); k = min(m, len(X)); Y[:k] = X[:k]
    return np.fft.irfft(Y, n) * (n / len(x))


def write_wav(path, x):
    v = np.clip(np.round(x * 8388607), -8388608, 8388607).astype(np.int32)
    b = np.stack([v & 255, (v >> 8) & 255, (v >> 16) & 255], axis=1).astype(np.uint8).tobytes()
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(b)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, SR, SR * 3, 3, 24))
        f.write(b"data" + struct.pack("<I", len(b)) + b)


# ------------------------------------------------------------------------------------------------ measuring
def db(v): return 20 * math.log10(max(float(v), 1e-12))


def noise_of(y):
    """the recording's own floor (RMS) before the click: skipping its first 0.1 s, where a pedal or a model settles"""
    ns, nl = part("noise"); seg = y[ns + int(0.1 * SR):ns + nl - int(0.02 * SR)]
    return float(np.sqrt(np.mean(seg ** 2))) if len(seg) else 0.0


def onset(y):
    """where the click comes out of y (samples after the probe's click): the first sample over 5 % of its answer"""
    cs, _ = part("click"); win = y[cs:cs + int(0.25 * SR)]
    if not len(win): return 0
    hit = np.nonzero(np.abs(win) > max(20 * noise_of(y), 0.05 * np.max(np.abs(win))))[0]
    return int(hit[0]) if len(hit) else 0


def xlag(a, b, maxlag=SR // 2):
    """the lag (samples, either way) at which a follows b over b's quiet sweep, and the sign of that likeness:
    a[t + lag] ~ sign * b[t]. Two outputs of a pedal for the same input are alike enough, clipped or not."""
    s, l = part("sweep"); l += SR // 2
    B = np.zeros(s + l); B[s:s + l] = b[s:s + l]
    A = a[:s + l + maxlag]
    n = 1 << int(math.ceil(math.log2(len(A) + len(B))))
    C = np.fft.irfft(np.fft.rfft(A, n) * np.conj(np.fft.rfft(B, n)), n)
    lags = np.r_[np.arange(0, maxlag + 1), np.arange(-maxlag, 0)]; vals = np.r_[C[:maxlag + 1], C[n - maxlag:]]
    k = int(np.argmax(np.abs(vals))); return int(lags[k]), (1 if vals[k] >= 0 else -1)


def shift(y, lag, n):
    """y from sample lag on (zeros before its start, after its end), n samples"""
    z = y[lag:] if lag >= 0 else np.r_[np.zeros(-lag), y]
    return np.pad(z, (0, max(0, n - len(z))))[:n]


def bands(x):
    """third-octave band levels (dB) of x, 31.5 Hz .. 16 kHz"""
    X = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2; f = np.fft.rfftfreq(len(x), 1 / SR)
    centres = [1000 * 2 ** (k / 3) for k in range(-15, 13)]
    return centres, [10 * math.log10(max(X[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].sum(), 1e-24)) for c in centres]


def lockin(x, f, k):
    """amplitude of the k-th harmonic of f in x (its middle 60 %, Hann-windowed)"""
    n = len(x); a, b = int(n * 0.2), int(n * 0.8); seg = x[a:b]; w = np.hanning(len(seg)); t = (np.arange(a, b)) / SR
    return 2 * abs(np.sum(seg * w * np.exp(-2j * np.pi * k * f * t))) / np.sum(w)


def measure(y):
    """every number compare grades, for one aligned signal"""
    m = {}
    s, l = part("sweep"); m["sweep"] = bands(y[s:s + l + int(0.5 * SR)])
    m["steps"] = {}
    for f in STEP_FREQS:
        for d in STEP_LEVELS:
            s, l = part(f"step {f:g} {d}"); seg = y[s:s + l]
            h = [lockin(seg, f, k) for k in range(1, 6)]
            m["steps"][(f, d)] = {"rms": db(np.sqrt(np.mean(seg[int(l * .2):int(l * .8)] ** 2))), "h": [db(v) for v in h]}
    s0, _ = part("pluck 0"); s1, l1 = part(f"pluck {len(PLUCKS) - 1}"); ph = y[s0:s1 + l1]
    m["phrase"] = bands(ph)
    hop = int(0.02 * SR); m["phraseEnv"] = np.array([np.sqrt(np.mean(ph[i:i + hop] ** 2)) for i in range(0, len(ph) - hop, hop)])
    ns, nl = part("noise"); m["noise"] = db(np.sqrt(np.mean(y[ns + 2400:ns + nl] ** 2)))
    return m


def compare(probe, real, model, loop=None, quiet=False):
    """real vs model, both already read; loop: the interface on its own. Returns the grades and prints a report."""
    n = len(probe)
    mlag = onset(model); m = shift(model, mlag, n)
    rel, sign = xlag(real, m); rlag = rel; r = sign * shift(real, rlag, n); flipped = sign < 0
    lp, llag = None, 0
    if loop is not None:
        llag, lsign = xlag(loop, probe); lp = lsign * shift(loop, llag, n)
    rnoise = noise_of(real)
    R, M = measure(r), measure(m); P = measure(probe) if lp is not None else None; LP = measure(lp) if lp is not None else None
    R["noise"] = db(rnoise)   # measured on the raw recording, before the click
    s, l = part("sweep")
    # the level offset: the median step difference where both stand clear of the real noise
    diffs = [R["steps"][k]["rms"] - M["steps"][k]["rms"] for k in M["steps"] if R["steps"][k]["rms"] > R["noise"] + 20]
    off = float(np.median(diffs)) if diffs else 0.0
    # the interface's own share, from the loopback: its gain and its band response (probe -> loopback)
    ig, iband = 0.0, None
    if LP is not None:
        ig = float(np.median([LP["steps"][k]["rms"] - P["steps"][k]["rms"] for k in P["steps"]]))
        iband = [lb - pb for lb, pb in zip(LP["sweep"][1], P["sweep"][1])]
    # tone: sweep bands, 40 Hz .. 12 kHz, where the real one stands 15 dB over its noise
    c, rb = R["sweep"]; _, mb = M["sweep"]
    noise_band = R["noise"] + 10 * math.log10(len(r[s:s + l]) / 2)   # a white floor's share per band, roughly
    tone = []
    for i, f in enumerate(c):
        if 40 <= f <= 12500 and rb[i] > noise_band - 25:
            d = rb[i] - mb[i] - off - (iband[i] - ig if iband else 0.0)
            tone.append((f, d))
    tone_rms = math.sqrt(np.mean([d * d for _, d in tone])) if tone else float("nan")
    worst = max(tone, key=lambda t: abs(t[1])) if tone else (0, 0)
    # drive: each step's level, after the offset; harmonics: H2..H5 relative to the fundamental, where the real one has them
    drive = {k: R["steps"][k]["rms"] - M["steps"][k]["rms"] - off for k in M["steps"] if R["steps"][k]["rms"] > R["noise"] + 20}
    drive_rms = math.sqrt(np.mean([v * v for v in drive.values()])) if drive else float("nan")
    harm = []
    # the interface's response at a frequency (dB, from the loopback's bands, read between them on a log scale)
    iat = (lambda f: float(np.interp(math.log(f), [math.log(x) for x in c], iband)) - ig) if iband else (lambda f: 0.0)
    for k in M["steps"]:
        rh, mh = R["steps"][k]["h"], M["steps"][k]["h"]
        for j in range(1, 5):
            rr, mm = rh[j] - rh[0] - (iat(k[0] * (j + 1)) - iat(k[0])), mh[j] - mh[0]
            if rh[j] > R["noise"] + 15 and max(rr, mm) > -60: harm.append((k, j + 1, rr - mm))
    harm_rms = math.sqrt(np.mean([h[2] ** 2 for h in harm])) if harm else float("nan")
    # the phrase: its bands, and how its loudness moves (correlation of the 20 ms envelopes, in dB)
    _, prb = R["phrase"]; _, pmb = M["phrase"]
    phrase = [prb[i] - pmb[i] - off - (iband[i] - ig if iband else 0.0) for i, f in enumerate(c) if 60 <= f <= 8000 and prb[i] > noise_band - 25]
    phrase_rms = math.sqrt(np.mean([d * d for d in phrase])) if phrase else float("nan")
    er, em = 20 * np.log10(R["phraseEnv"] + 1e-6), 20 * np.log10(M["phraseEnv"] + 1e-6)
    env_r = float(np.corrcoef(er, em)[0, 1])
    score = math.sqrt(np.nanmean([tone_rms ** 2, drive_rms ** 2, (0.5 * harm_rms) ** 2, phrase_rms ** 2]))
    g = {"score": score, "tone": tone_rms, "drive": drive_rms, "harmonics": harm_rms, "phrase": phrase_rms, "envelope r": env_r,
         "offset": off - ig, "interface gain": ig, "latency": rlag - llag, "inverted": flipped,
         "real noise": R["noise"] - ig, "worst band": worst, "tone bands": tone, "drive steps": drive, "harm": harm}
    if not quiet:
        print(f"  lined up: real {rlag} samples after the probe{f' (the interface alone {llag}: the pedal itself {rlag - llag})' if lp is not None else ''}, "
              f"model {mlag}; real is {'INVERTED against' if flipped else 'the same polarity as'} the model")
        print(f"  level: real {g['offset']:+.2f} dB against the model{' (the interface taken out)' if lp is not None else ' (interface included: record a loopback)'}")
        print(f"  noise floor of the real one: {g['real noise']:.1f} dBFS")
        print(f"  TONE   (quiet sweep, third octaves 40 Hz-12.5 kHz): {tone_rms:.2f} dB RMS apart; worst {worst[1]:+.2f} dB at {worst[0]:.0f} Hz (+ = real louder there)")
        print("         " + "  ".join(f"{f:.0f}:{d:+.1f}" for f, d in tone))
        print(f"  DRIVE  (stepped sines {STEP_LEVELS[0]}..{STEP_LEVELS[-1]} dBFS): {drive_rms:.2f} dB RMS apart")
        for f in STEP_FREQS:
            print(f"         {f:6.0f} Hz: " + "  ".join(f"{d}:{drive[(f, d)]:+.1f}" if (f, d) in drive else f"{d}:  -  " for d in STEP_LEVELS))
        print(f"  HARMONICS (H2..H5 against the fundamental): {harm_rms:.2f} dB RMS apart over {len(harm)}")
        for f in STEP_FREQS:
            hs = [h for h in harm if h[0][0] == f]
            if hs:
                big = max(hs, key=lambda h: abs(h[2])); print(f"         {f:6.0f} Hz: worst H{big[1]} at {big[0][1]} dBFS, {big[2]:+.1f} dB")
        print(f"  PHRASE (plucked notes, bands 60 Hz-8 kHz): {phrase_rms:.2f} dB RMS apart; loudness envelope r = {env_r:.3f}")
        print(f"  SCORE  {score:.2f} dB  (0 = the same pedal; tone, drive, half the harmonics and the phrase, RMS)")
    return g


def knobs_of(name):
    """ds1_dist50_tone0_level50.wav -> {'dist': 0.5, 'tone': 0.0, 'level': 0.5}"""
    return {k: int(v) / 100 for k, v in re.findall(r"([a-z]+)(\d+)", os.path.splitext(os.path.basename(name))[0].lower()) if k not in ("ds",)}


def render(template, probe_path, keys):
    out = tempfile.NamedTemporaryFile(suffix=".wav", delete=False).name
    q = lambda path: shlex.quote(path.replace(os.sep, "/"))   # a path with spaces (or Windows' backslashes) stays one word
    vals = {**{k: f"{v:g}" for k, v in keys.items()}, **{k + "_pct": f"{v * 100:g}" for k, v in keys.items()}}   # {dist} 0.5, {dist_pct} 50
    cmd = template.format(**{"in": q(probe_path), "out": q(out), **vals})
    p = subprocess.run(shlex.split(cmd), capture_output=True, text=True)
    if p.returncode != 0 or not os.path.exists(out) or os.path.getsize(out) < 100:
        raise SystemExit(f"render failed: {cmd}\n{p.stdout}{p.stderr}")
    y = read_wav(out)[0]; os.unlink(out); return y


def main(a):
    if len(a) >= 2 and a[0] == "probe":
        x = make_probe(); write_wav(a[1], x)
        print(f"wrote {a[1]}: {len(x) / SR:.1f} s, 48 kHz, 24-bit mono, peak {db(np.max(np.abs(x))):.1f} dBFS"); return 0
    opts, pos = {}, []
    i = 0
    while i < len(a):
        if a[i].startswith("--"): opts[a[i][2:]] = a[i + 1]; i += 2
        else: pos.append(a[i]); i += 1
    if not pos: print(__doc__ or open(__file__).read().split("\nimport")[0]); return 2
    mode = pos[0]
    probe = read_wav(pos[1])[0]
    ref = make_probe()
    if len(probe) != len(ref) or np.max(np.abs(probe - ref)) > 1e-4: raise SystemExit("that is not this tool's probe (run: match.py probe probe.wav)")
    loop = read_wav(opts["loop"])[0] if "loop" in opts else None
    if mode == "compare" and len(pos) == 4:
        compare(probe, read_wav(pos[2])[0], read_wav(pos[3])[0], loop); return 0
    if mode == "batch" and len(pos) == 3 and "render" in opts:
        rows = []
        takes = sorted(f for f in os.listdir(pos[2]) if f.lower().endswith(".wav") and "loop" not in f.lower() and "probe" not in f.lower())
        for f in takes:
            k = knobs_of(f); print(f"\n{f}  {k}")
            g = compare(probe, read_wav(os.path.join(pos[2], f))[0], render(opts["render"], pos[1], k), loop)
            rows.append((f, g))
        print("\n%-34s %7s %7s %7s %7s %7s" % ("take", "score", "tone", "drive", "harm", "phrase"))
        for f, g in rows: print("%-34s %7.2f %7.2f %7.2f %7.2f %7.2f" % (f[:34], g["score"], g["tone"], g["drive"], g["harmonics"], g["phrase"]))
        tot = math.sqrt(np.mean([g["score"] ** 2 for _, g in rows])) if rows else float("nan")
        print(f"ALL {len(rows)} takes: {tot:.2f} dB")
        if "json" in opts:
            json.dump({f: {k: v for k, v in g.items() if k in ("score", "tone", "drive", "harmonics", "phrase", "offset", "latency", "inverted")}
                       for f, g in rows} | {"all": tot}, open(opts["json"], "w"), indent=1)
        return 0
    if mode == "fit" and len(pos) == 3 and "render" in opts and "x" in opts:
        real = read_wav(pos[2])[0]; k = knobs_of(pos[2]); res = []
        for x in [float(v) for v in opts["x"].split(",")]:
            g = compare(probe, real, render(opts["render"], pos[1], {**k, "x": x}), loop, quiet=True); res.append((x, g))
            print(f"  x = {x:g}: score {g['score']:.2f}  tone {g['tone']:.2f}  drive {g['drive']:.2f}  harm {g['harmonics']:.2f}  phrase {g['phrase']:.2f}")
        best = min(res, key=lambda t: t[1]["score"]); print(f"best x = {best[0]:g} (score {best[1]['score']:.2f} dB)")
        return 0
    print(open(__file__).read().split("\nimport")[0]); return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
