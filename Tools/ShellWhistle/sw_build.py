"""Incoming-shell descent sounds: 12 directions to replace the arcade whistles (S_Artillery_Descent_1..3).

Every direction is a function (rng, w) -> mono float array at SR that ENDS at the moment of impact (the game schedules
the wave so its last sample lands on impact: Projectile.cpp ScheduleDescentSound). w is the calibre weight:
0 = light (LeFH 105), 0.5 = the current shared medium set, 1 = heaviest (B-4 203). Only w = 0.5 is rendered now; the
light/heavy follow-up is a re-render of the picked direction with w = 0 / 1.

Most synthetic directions are emitted in the SHELL's own time and passed through fly(): a straight descending
trajectory, 1/r gain, air absorption and the propagation delay, so the doppler pitch fall and the crescendo are physical
rather than drawn by hand (a hand-drawn tone glide is exactly what makes the current whistles sound arcadey).

Output: Saved/ShellWhistle/{orig,dirs,ctx}/*.wav + report.json (sw_page.py builds the page).
"""
import json, os, glob
import numpy as np
import soundfile as sf
from scipy import signal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
OUT = os.path.join(ROOT, "Saved", "ShellWhistle")
SR = 48000
LIB = "D:/UE_Assets/Sounds"
IMPACTS = sorted(glob.glob(os.path.join(OUT, "..", "ImpactLayers", "src", "Explosion_City_Slow_Small_Modern-0*.wav")))


# ----------------------------------------------------------------------------------------------------------- helpers
def db(x):
    return 10 ** (x / 20)


def load(path, sr=SR):
    x, s = sf.read(path, always_2d=True)
    x = x.mean(1)
    if s != sr:
        x = signal.resample_poly(x, sr, s)
    return x


def speed(x, rate):
    """Play x at rate (0.5 = half speed, octave down) with a polyphase resampler (scipy resample() is O(n^2) on prime lengths)."""
    from fractions import Fraction
    fr = Fraction(1 / rate).limit_denominator(64)
    return signal.resample_poly(x, fr.numerator, fr.denominator)


def lp(x, f, sr=SR, order=2):
    return signal.sosfilt(signal.butter(order, min(f, sr * 0.45), "low", fs=sr, output="sos"), x)


def hp(x, f, sr=SR, order=2):
    return signal.sosfilt(signal.butter(order, f, "high", fs=sr, output="sos"), x)


def bp(x, f0, f1, sr=SR, order=2):
    return signal.sosfilt(signal.butter(order, [f0, min(f1, sr * 0.45)], "band", fs=sr, output="sos"), x)


def smooth_noise(rng, n, rate, sr=SR):
    """Band-limited random control signal (~rate Hz), unit std."""
    k = max(4, int(n * rate / sr) + 4)
    pts = rng.standard_normal(k)
    y = np.interp(np.linspace(0, k - 1, n), np.arange(k), pts)
    y = lp(y, rate * 1.5, sr, 1)
    return y / (y.std() + 1e-9)


def shape(noise, sr, fn, nper=1024):
    """Time-varying spectral shaping: fn(tt, ff) -> magnitude (frames x bins). tt in seconds of the source."""
    f, t, Z = signal.stft(noise, sr, nperseg=nper, noverlap=nper * 3 // 4)
    T, F = np.meshgrid(t, f, indexing="xy")  # F,T shapes (bins, frames)
    Z = Z * fn(T, F)
    _, y = signal.istft(Z, sr, nperseg=nper, noverlap=nper * 3 // 4)
    return y[:len(noise)] if len(y) >= len(noise) else np.pad(y, (0, len(noise) - len(y)))


def logbell(F, fc, octs):
    return np.exp(-0.5 * (np.log2(np.maximum(F, 1) / fc) / octs) ** 2)


def resonator(x, f, q, sr=SR):
    """Time-varying 2-pole resonator (f may be an array). Noise in -> whistle-ish band with natural jitter."""
    f = np.broadcast_to(np.asarray(f, float), x.shape)
    y = np.zeros_like(x)
    y1 = y2 = 0.0
    r_all = np.exp(-np.pi * f / (q * sr))
    c_all = 2 * r_all * np.cos(2 * np.pi * f / sr)
    g_all = (1 - r_all)
    for i in range(len(x)):
        v = g_all[i] * x[i] + c_all[i] * y1 - r_all[i] * r_all[i] * y2
        y2, y1 = y1, v
        y[i] = v
    return y


def fade_tail(x, ms=6):
    n = int(SR * ms / 1000)
    x = x.copy()
    x[-n:] *= np.linspace(1, 0, n) ** 2
    n0 = int(SR * 0.03)
    x[:n0] *= np.linspace(0, 1, n0)
    return x


def loud(x, win=0.3):
    """Loudness = RMS of the loudest 300 ms window."""
    n = int(SR * win)
    if len(x) <= n:
        return np.sqrt((x ** 2).mean())
    return np.sqrt(movavg(x ** 2, n).max())


def movavg(x, n):
    c = np.concatenate([[0.0], np.cumsum(x)])
    v = (c[n:] - c[:-n]) / n
    return np.pad(v, (n // 2, len(x) - len(v) - n // 2), mode="edge")


# -------------------------------------------------------------------------------------------------- trajectory render
def fly(src_fn, L, rng, v=165.0, elev=55.0, D=40.0, H=30.0, k=1.0, air=1.0, rmin=12.0, over=2):
    """Render a sound emitted by a falling shell to a listener at height H, D metres from the impact point.
    src_fn(tau) -> source signal at SR*over over shell time tau (<= 0, impact at 0). Returns L seconds ending at impact."""
    c = 343.0
    a = np.radians(elev)
    az = np.radians(rng.uniform(-70, 70))  # shell comes in from beyond the impact point: loudest AT impact, mild doppler
    u = np.array([np.cos(az), np.sin(az)])
    I = np.array([D, 0.0, 0.0])
    Lp = np.array([0.0, 0.0, H])
    srs = SR * over

    def pos(tau):
        d = -tau * v
        return I[None, :] + np.stack([d * np.cos(a) * u[0], d * np.cos(a) * u[1], d * np.sin(a)], 1)

    # emission window long enough to cover L seconds of arrival time
    tmax = L * 2.5 + 0.5
    tau = np.arange(-int(tmax * srs), 1) / srs
    r = np.linalg.norm(pos(tau) - Lp[None, :], axis=1)
    arr = tau + r / c
    t_end = arr[-1]
    t_out = t_end - L + np.arange(int(L * SR)) / SR
    tau_out = np.interp(t_out, arr, tau)
    i0 = max(0, np.searchsorted(tau, tau_out[0]) - 8)
    tau_src = tau[i0:]
    src = src_fn(tau_src)
    if air > 0:  # air absorption: far = dull
        r_src = r[i0:]
        dull = lp(src, 1800, srs, 2)
        h = np.exp(-np.maximum(r_src - rmin, 0) / (260.0 / air))
        src = dull + (src - dull) * h
    y = np.interp(tau_out, tau_src, src)
    rr = np.maximum(np.interp(tau_out, tau_src, r[i0:]), rmin)
    g = (rmin / rr) ** k
    return y * g


# ------------------------------------------------------------------------------------------------------- directions
def calib(w):
    """Frequency multiplier for calibre weight w (heavier = lower)."""
    return 0.8 * 2 ** (-(w - 0.5) * 1.3)


def dir_A(rng, w, L):
    """Torn canvas: broadband rush with a coarse, crackling tear (the WW1 'tearing silk')."""
    fm = calib(w)

    def src(tau):
        n = len(tau); srs = SR * 2
        x = rng.standard_normal(n)
        tear = np.abs(smooth_noise(rng, n, 70 * fm, srs)) ** 1.6
        tear = tear / tear.mean()
        body = shape(x, srs, lambda T, F: logbell(F, 1400 * fm, 1.3) + 0.25 * logbell(F, 350 * fm, 1.0))
        return body * (0.35 + 0.65 * tear)
    return fly(src, L, rng, v=175, k=1.1)


def dir_B(rng, w, L):
    """Freight train: low, rolling roar of torn air (synth rush + slowed prop-plane pass-by)."""
    fm = calib(w)
    pb = load(os.path.join(LIB, "Aircraft/Cesn/PropPassBy/Sus4_Prop_Plane_Pass_By_%d.WAV" % rng.integers(1, 14)))
    pb = signal.resample_poly(pb, 5, 3)  # 0.6x speed: pitch down ~9 st
    pk = int(np.argmax(np.abs(lp(pb, 400))))

    def src(tau):
        n = len(tau); srs = SR * 2
        x = rng.standard_normal(n)
        roll = 1 + 0.45 * smooth_noise(rng, n, 7 * fm, srs)
        rush = shape(x, srs, lambda T, F: logbell(F, 260 * fm, 1.4) + 0.35 * logbell(F, 900 * fm, 1.0))
        return rush * np.clip(roll, 0.2, None)
    y = fly(src, L, rng, v=150, elev=50, k=0.9)
    seg = pb[max(0, pk - len(y)):pk]
    seg = np.pad(seg, (len(y) - len(seg), 0))
    seg = lp(hp(seg, 60), 1400 * fm)
    return y / (loud(y) + 1e-9) + 0.45 * seg / (loud(seg) + 1e-9) * np.linspace(0.2, 1, len(y)) ** 2


def dir_C(rng, w, L):
    """Air rush (recorded): real cinematic whoosh recordings cut to end on their crest, pitched by calibre."""
    picks = rng.choice([11, 12, 16, 17, 9, 13], 2, replace=False)
    out = np.zeros(int(L * SR))
    for j, p in enumerate(picks):
        x = load(os.path.join(LIB, "Cinematics/CinematicWooshes/Woosh Effect %d.wav" % p))
        rate = 0.85 * calib(w) ** 0.6
        x = speed(x, rate)
        e = movavg(x ** 2, 2400)
        pk = int(np.argmax(e))
        seg = x[max(0, pk - len(out)):pk]
        seg = np.pad(seg, (len(out) - len(seg), 0))
        out += seg / (loud(seg) + 1e-9) * (1.0 if j == 0 else 0.6)
    return hp(out, 50)


def dir_D(rng, w, L):
    """Supersonic crack + rustle: the ballistic crack of the shell outrunning its sound, then the rush catches up."""
    fm = calib(w)
    n = int(L * SR)
    t = np.arange(n) / SR
    fb = load(os.path.join(LIB, "Bullets/FlyBy/bullet_flyby_%d.wav" % rng.integers(1, 8)))
    fb = speed(fb, fm ** 0.5 / 5.5)  # slowed ~5.5x: a supersonic rustle, shell sized
    fb = np.pad(fb, (max(0, n - len(fb)), 0))[-n:]
    # rush build
    x = rng.standard_normal(n)
    rush = shape(x, SR, lambda T, F: logbell(F, 1100 * fm, 1.4)) * (t / L) ** 3
    # N-wave crack at ~35-50 % of the way
    tc = rng.uniform(0.35, 0.5) * L
    nw = int(0.006 * SR / fm)
    crack = np.zeros(n)
    i = int(tc * SR)
    crack[i:i + nw] = np.linspace(1, -1, nw)
    crack = hp(crack, 300) + 0.4 * signal.lfilter([1], [1, -0.995], crack) * 0.02
    crack += 0.25 * np.roll(hp(crack, 1500), int(0.05 * SR)) + 0.12 * np.roll(hp(crack, 2500), int(0.12 * SR))
    return 0.9 * rush / (loud(rush) + 1e-9) + 0.6 * fb / (loud(fb) + 1e-9) * (t / L) ** 1.5 \
        + 1.3 * crack / (np.abs(crack).max() + 1e-9) * 0.5


def dir_E(rng, w, L):
    """Tumbling wobble: hollow low moan that wobbles as the shell yaws in flight."""
    fm = calib(w)

    def src(tau):
        n = len(tau); srs = SR * 2
        x = rng.standard_normal(n)
        wob = rng.uniform(8, 12) * fm ** 0.5
        ph = 2 * np.pi * wob * tau
        am = 0.6 + 0.4 * np.sin(ph) ** 2
        fc = 330 * fm * (1 + 0.06 * np.sin(ph + 1))
        moan = resonator(x[::4], fc[::4], 9, srs / 4)
        moan = np.interp(np.arange(n) / 4, np.arange(len(moan)), moan)
        air = shape(x, srs, lambda T, F: logbell(F, 900 * fm, 1.2))
        return moan / (moan.std() + 1e-9) * am + 0.35 * air / (air.std() + 1e-9)
    return fly(src, L, rng, v=140, elev=60, k=1.0)


def dir_F(rng, w, L):
    """Grounded whistle: keeps a pitch, but as a breathy, unsteady noise band inside the rush (real shell 'song')."""
    fm = calib(w)

    def src(tau):
        n = len(tau); srs = SR * 2
        x = rng.standard_normal(n)
        jit = 1 + 0.015 * smooth_noise(rng, n, 6, srs)
        f0 = 560 * fm * jit
        d = 8
        song = resonator(x[::d] * 1.0, f0[::d], 45, srs / d)
        song = np.interp(np.arange(n) / d, np.arange(len(song)), song)
        song2 = resonator(x[1::d][:len(f0[::d])], (f0 * 2.01)[::d][:len(x[1::d])], 30, srs / d)
        song2 = np.interp(np.arange(n) / d, np.arange(len(song2)), song2)
        rush = shape(x, srs, lambda T, F: logbell(F, 1300 * fm, 1.5))
        s = song / (song.std() + 1e-9) + 0.3 * song2 / (song2.std() + 1e-9)
        return 0.55 * s * (1 + 0.3 * smooth_noise(rng, n, 15, srs)) + rush / (rush.std() + 1e-9)
    return fly(src, L, rng, v=165, elev=58, k=1.05)


def dir_G(rng, w, L):
    """Shriek: harsh, saturated tearing scream; frightening rather than musical."""
    fm = calib(w)

    def src(tau):
        n = len(tau); srs = SR * 2
        x = rng.standard_normal(n)
        rough = np.abs(smooth_noise(rng, n, 45, srs))
        b = shape(x, srs, lambda T, F: logbell(F, 1500 * fm, 0.35) + 0.8 * logbell(F, 1050 * fm, 0.3)
                  + 0.3 * logbell(F, 3000 * fm, 0.7))
        b = b / (b.std() + 1e-9) * (0.5 + rough)
        return np.tanh(1.8 * b)
    return fly(src, L, rng, v=180, elev=62, k=1.15)


def dir_H(rng, w, L):
    """Band flutter: a whirring flutter from the spinning shell and its driving band."""
    fm = calib(w)

    def src(tau):
        n = len(tau); srs = SR * 2
        x = rng.standard_normal(n)
        rate = rng.uniform(34, 46) * fm ** 0.7
        ph = 2 * np.pi * rate * tau + 0.6 * np.cumsum(smooth_noise(rng, n, 3, srs)) / srs * 2 * np.pi
        flut = (0.5 + 0.5 * np.cos(ph)) ** 3
        band = shape(x, srs, lambda T, F: logbell(F, 700 * fm, 1.1))
        air = shape(x, srs, lambda T, F: logbell(F, 2500 * fm, 1.0))
        return band / (band.std() + 1e-9) * (0.25 + flut) + 0.25 * air / (air.std() + 1e-9)
    return fly(src, L, rng, v=150, elev=55, k=1.0)


def dir_I(rng, w, L):
    """Sub pressure: mostly felt, a dark pressure swell and low air with very little top end."""
    fm = calib(w)
    n = int(L * SR)
    t = np.arange(n) / SR
    p = t / L
    x = rng.standard_normal(n)
    low = shape(x, SR, lambda T, F: logbell(F, 160 * fm, 1.3) * (0.3 + 0.7 * (T / L)) + 0.15 * logbell(F, 1600, 1.0) * (T / L) ** 3)
    f_sub = 52 * fm * (1 - 0.25 * p)
    sub = np.sin(2 * np.pi * np.cumsum(f_sub) / SR) * (1 + 0.2 * smooth_noise(rng, n, 4))
    env = p ** 2.4
    return (low / (low.std() + 1e-9) * 0.8 + 0.9 * sub) * env


def dir_J(rng, w, L):
    """Slowed fly-by (recorded): real bullet fly-bys slowed 8-12x, layered, cut on their peak."""
    fm = calib(w)
    n = int(L * SR)
    out = np.zeros(n)
    for j, k in enumerate(rng.choice(np.arange(1, 8), 3, replace=False)):
        x = load(os.path.join(LIB, "Bullets/FlyBy/bullet_flyby_%d.wav" % k))
        slow = rng.uniform(8, 12) / fm ** 0.6
        x = speed(x, 1 / slow)
        e = movavg(x ** 2, 4800)
        pk = int(np.argmax(e))
        seg = x[max(0, pk - n):pk]
        seg = np.pad(seg, (n - len(seg), 0))
        out += seg / (loud(seg) + 1e-9) * [1, 0.6, 0.4][j]
    return hp(out, 45)


def dir_K(rng, w, L):
    """Cinematic hybrid: air rush + faint real-shell whistle + sub swell, with a short pre-impact 'suck' of air."""
    fm = calib(w)
    a = dir_A(rng, w, L)
    f = dir_F(rng, w, L)
    s = dir_I(rng, w, L)
    y = a / (loud(a) + 1e-9) + 0.35 * f / (loud(f) + 1e-9) + 0.7 * s / (loud(s) + 1e-9)
    n = len(y)
    t = np.arange(n) / SR
    dip = 1 - 0.75 * np.exp(-0.5 * ((t - (L - 0.07)) / 0.035) ** 2)  # air sucked away just before the hit
    rev = hp(rng.standard_normal(int(0.08 * SR)), 300) * np.linspace(0, 1, int(0.08 * SR)) ** 3
    y = y * dip
    y[-len(rev):] += 0.8 * rev * loud(y) / (loud(rev) + 1e-9)
    return y


def dir_L(rng, w, L, take=[0]):
    """ElevenLabs field-recording style takes, cut to end on their loudest moment."""
    fs = [f for f in sorted(glob.glob(os.path.join(OUT, "el_raw", "*.wav"))) if "Rush_t3" not in f]  # t3: near silent
    if not fs:
        return None
    f = fs[take[0] % len(fs)]
    take[0] += 1
    x = load(f)[::-1]  # the takes start loud and decay; reversed they build into the hit
    rate = (calib(w) / 0.8) ** 0.5
    x = speed(x, rate)
    e = movavg(x ** 2, 2400)
    pk = int(np.argmax(e))
    n = int(L * SR)
    seg = x[max(0, pk - n):pk + int(0.01 * SR)]
    return hp(np.pad(seg, (max(0, n - len(seg)), 0)), 45), os.path.basename(f)


DIRS = [
    ("A", "Torn canvas", "synth (shell flight)", dir_A,
     "Broadband rush with a coarse crackling tear, like the 'tearing silk' WWI soldiers described. No pitch at all."),
    ("B", "Freight train", "hybrid (synth + slowed prop-plane pass-by)", dir_B,
     "Low rolling roar of torn air; heavy and dark. The classic 'freight train' of big shells."),
    ("C", "Air rush", "recorded (cinematic whooshes)", dir_C,
     "Real whoosh recordings cut so their crest lands on impact. Clean, cinematic, no tone."),
    ("D", "Supersonic crack", "hybrid (synth crack + slowed bullet fly-by)", dir_D,
     "A sharp ballistic crack mid-way (the shell outruns its own sound), then the rustling rush catches up."),
    ("E", "Tumbling wobble", "synth (shell flight)", dir_E,
     "Hollow low moan that wobbles as the shell yaws. Ominous, a bit unstable."),
    ("F", "Grounded whistle", "synth (shell flight)", dir_F,
     "Keeps a pitch, but as a breathy, jittery noise band inside the rush; the pitch fall comes from real doppler."),
    ("G", "Shriek", "synth (shell flight)", dir_G,
     "Harsh, saturated tearing scream. Scary and aggressive, not musical."),
    ("H", "Band flutter", "synth (shell flight)", dir_H,
     "Whirring flutter from the spinning shell and driving band, over a soft rush."),
    ("I", "Sub pressure", "synth", dir_I,
     "Mostly felt: a dark pressure swell and low air with very little top end. Subtle on laptop speakers."),
    ("J", "Slowed fly-by", "recorded (bullet fly-bys slowed 8-12x)", dir_J,
     "Real supersonic bullet fly-bys slowed way down and layered. Gritty, organic rustle."),
    ("K", "Cinematic hybrid", "hybrid (A + F + I)", dir_K,
     "Rush + faint grounded whistle + sub swell, with a short 'suck' of air just before the hit."),
    ("L", "AI field recording", "ElevenLabs takes, reversed so the roar builds, cut on their peak", dir_L,
     "Generated incoming-shell roars, played backwards so they swell into the hit. Organic, least controllable."),
]

LENGTHS = [1.6, 2.1, 2.6]


def main():
    os.makedirs(os.path.join(OUT, "dirs"), exist_ok=True)
    os.makedirs(os.path.join(OUT, "ctx"), exist_ok=True)
    # reference level = the current waves (loudest 300 ms RMS), so old and new compare fairly
    origs = sorted(glob.glob(os.path.join(OUT, "orig", "S_Artillery_Descent_*.wav")))
    ref = np.mean([loud(load(f)) for f in origs])
    rep = {"orig": [], "dirs": []}
    for f in origs:
        x = load(f)
        rep["orig"].append({"name": os.path.basename(f)[:-4], "file": "orig/" + os.path.basename(f), "dur": len(x) / SR})
    imps = [load(f) for f in IMPACTS]
    imps = [i / (loud(i) + 1e-9) * ref * db(4) for i in imps]
    for key, title, kind, fn, note in DIRS:
        rng = np.random.default_rng(1000 + ord(key))
        d = {"key": key, "title": title, "kind": kind, "note": note, "vars": []}
        waves = []
        for vi, L in enumerate(LENGTHS):
            r = fn(rng, 0.5, L)
            extra = ""
            if r is None:
                continue
            if isinstance(r, tuple):
                r, extra = r
            r = np.nan_to_num(r)
            on = np.nonzero(np.abs(r) > np.abs(r).max() * db(-55))[0]
            r = r[max(0, on[0] - int(0.02 * SR)):] if len(on) else r  # recordings: drop dead air in front
            y = fade_tail(r)
            y = y / (loud(y) + 1e-9) * ref * db(-2)
            y = 0.95 * np.tanh(y / 0.95)  # soft peak limit (noise has a far higher crest than the old tones)
            name = "SW_%s_%d" % (key, vi + 1)
            sf.write(os.path.join(OUT, "dirs", name + ".wav"), y, SR, subtype="PCM_16")
            waves.append(y)
            d["vars"].append({"name": name, "file": "dirs/%s.wav" % name, "dur": len(y) / SR, "src": extra})
        if not waves:
            continue
        # context 1: wave + impact butted on its last sample
        imp = imps[0]
        ctx = np.concatenate([waves[1], np.zeros(0)])
        ctx = np.concatenate([ctx, imp[:int(2.5 * SR)]])
        sf.write(os.path.join(OUT, "ctx", "SW_%s_impact.wav" % key), np.clip(ctx, -1, 1), SR, subtype="PCM_16")
        # context 2: salvo of 5 shells (random variants, staggered), each with its impact
        crng = np.random.default_rng(7 + ord(key))
        T = 7.0
        mix = np.zeros(int(T * SR))
        tt = 2.8
        for s in range(5):
            wv = waves[crng.integers(len(waves))] * db(crng.uniform(-5, 0))
            ip = imps[crng.integers(len(imps))] * db(crng.uniform(-4, 0))
            i_hit = int(tt * SR)
            a0 = i_hit - len(wv)
            if a0 >= 0:
                mix[a0:i_hit] += wv
            else:
                mix[:i_hit] += wv[-i_hit:]
            seg = ip[:len(mix) - i_hit]
            mix[i_hit:i_hit + len(seg)] += seg
            tt += crng.uniform(0.45, 0.85)
        mix *= 0.9 / max(1e-9, np.abs(mix).max()) if np.abs(mix).max() > 0.9 else 1
        sf.write(os.path.join(OUT, "ctx", "SW_%s_salvo.wav" % key), mix, SR, subtype="PCM_16")
        d["impact"] = "ctx/SW_%s_impact.wav" % key
        d["salvo"] = "ctx/SW_%s_salvo.wav" % key
        rep["dirs"].append(d)
        print(key, title, [round(v["dur"], 2) for v in d["vars"]], flush=True)
    # current set in the same contexts
    ow = [load(f) for f in origs]
    ow = [o / (loud(o) + 1e-9) * ref for o in ow]
    sf.write(os.path.join(OUT, "ctx", "ORIG_impact.wav"), np.clip(np.concatenate([ow[0], imps[0][:int(2.5 * SR)]]), -1, 1), SR, subtype="PCM_16")
    crng = np.random.default_rng(99)
    mix = np.zeros(int(7.0 * SR)); tt = 2.8
    for s in range(5):
        wv = ow[crng.integers(len(ow))] * db(crng.uniform(-5, 0)); ip = imps[crng.integers(len(imps))] * db(crng.uniform(-4, 0))
        i_hit = int(tt * SR); mix[i_hit - len(wv):i_hit] += wv
        seg = ip[:len(mix) - i_hit]; mix[i_hit:i_hit + len(seg)] += seg
        tt += crng.uniform(0.45, 0.85)
    if np.abs(mix).max() > 0.9:
        mix *= 0.9 / np.abs(mix).max()
    sf.write(os.path.join(OUT, "ctx", "ORIG_salvo.wav"), mix, SR, subtype="PCM_16")
    rep["orig_impact"] = "ctx/ORIG_impact.wav"
    rep["orig_salvo"] = "ctx/ORIG_salvo.wav"
    json.dump(rep, open(os.path.join(OUT, "report.json"), "w"), indent=1)


if __name__ == "__main__":
    main()
