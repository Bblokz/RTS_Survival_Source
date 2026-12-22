"""Offline NumPy lab. Run before nw_master.py. No dependency on editor or external DSP."""
import json
import os
from pathlib import Path
import re
import struct
import wave
import zlib

for var in ('OPENBLAS_NUM_THREADS', 'OMP_NUM_THREADS', 'MKL_NUM_THREADS'):
    os.environ[var] = '1'
import numpy as np

SAVED = Path(__file__).resolve().parents[3] / 'Saved'
OUT = SAVED / 'NebelwerferSound'
IMPORT = OUT / 'import'
SR = 48000
TARGET = -6.5
BANDS = [20, 150, 400, 1500, 4000, 6000, 20000]
# Name, description, length, pitch knots (Hz), jet level, howl level, attack colour
DESIGNS = {
    'A': ('Hollow steel', 'A deep tube cough opens into a slow, double-throated moan.',
          2.85, [185, 287, 389, 461, 433, 334, 231], .68, 1.15, 310),
    'B': ('Ripsaw', 'A fast climbing rasp splits into two high, fraying screams.',
          2.45, [370, 635, 902, 1130, 980, 710, 580], .93, 1.12, 980),
    'C': ('Furnace', 'A heavy rolling jet carries a hooked midrange wail through the exhaust.',
          2.75, [238, 407, 595, 751, 664, 571, 359], 1.22, 1.26, 540),
    'D': ('Chatter', 'Uneven pulses break up a narrow whistle that dips and surges again.',
          2.6, [330, 498, 800, 678, 899, 625, 411], .72, 1.03, 740),
}
PICK = 'C'
OFFSETS = [.25, -1.95, 1.96, -.8, 1.26, -1.4, .77, -.25]


def inventory():
    roots = [p for p in SAVED.glob('*Sound') if p != OUT]
    roots += [SAVED / p / 'src' for p in ('E75FireSfx', 'LongRangeAudio/rollout', 'ImpactLayers',
                                          'LongRangeAudio/rollout_impacts', 'LongRangeAudio')]
    return sorted(str(p.relative_to(SAVED)) for root in roots for p in root.rglob('*.wav')
                  if re.search('rocket|whoo?sh|swoo?sh|whist|scream|flame|gas_|jet|fly.?by|siren|howl|missile|'
                               'katy|nebel|sturmti|bomblau|werfer|shrek|panzersch|woosh|wail', p.stem, re.I))


def read(path):
    with wave.open(str(path)) as w:
        assert w.getsampwidth() == 2
        x = np.frombuffer(w.readframes(w.getnframes()), '<i2').reshape(-1, w.getnchannels())
        return x / 32768., w.getframerate()


def write(path, x):
    if not np.isfinite(x).all() or abs(x).max() >= .99998:
        raise ValueError(f'Unsafe output {path}')
    with wave.open(str(path), 'wb') as w:
        w.setparams((1 if x.ndim == 1 else x.shape[1], 2, SR, 0, 'NONE', ''))
        w.writeframes(np.rint(x * 32768).astype('<i2').tobytes())
    return read(path)[0]


def db(x):
    return float(20*np.log10(x+1e-14))


def rms(x):
    return np.sqrt(np.mean(x*x)+1e-20)


def spectrum(x):
    n = 1 << (len(x)+4095).bit_length()
    return np.fft.rfft(x, n, axis=0), np.fft.rfftfreq(n, 1/SR)


def band(x, lo, hi, order=3):
    sp, f = spectrum(x)
    h = ((1+(lo/np.maximum(f, .01))**(2*order))*(1+(f/hi)**(2*order)))**-.5
    return np.fft.irfft(sp*h)[:len(x)]


def shot(x):
    # bb_master.shot_level_db biquads at 48 kHz, evaluated on a zero-padded FFT grid.
    sp, f = spectrum(x)
    z = np.exp(-2j*np.pi*f/SR)
    h = ((1.53512485958697-2.69169618940638*z+1.19839281085285*z*z) /
         (1-1.69065929318241*z+.73248077421585*z*z) *
         (1-z)**2 / (1-1.99004745483398*z+.99007225036621*z*z))
    y = np.fft.irfft(sp*h[:, None], axis=0)[:len(x)]
    c = np.r_[0, np.cumsum((y*y).sum(axis=1))]
    return float(-.691+10*np.log10((c[2400:]-c[:-2400]).max()/2400))


def shares(x):
    sp, f = spectrum(x)
    energy = np.histogram(f, BANDS, weights=abs(sp)**2)[0]
    return np.round(100*energy/energy.sum(), 2).tolist()


def render(key, i, paths):
    _, _, length, knots, thrust, cry, colour = DESIGNS[key]
    rng = np.random.default_rng(41150+ord(key)*100+i)
    rand = rng.uniform
    t = np.arange(round(length*SR))/SR
    picks = []

    def env(*pairs):
        return np.interp(t, *zip(*pairs))

    def grain(rate):
        return np.interp(t, np.arange(0, length+1/rate, 1/rate),
                         rng.standard_normal(len(np.arange(0, length+1/rate, 1/rate))))

    def noise(lo, hi):
        s = band(rng.standard_normal(len(t)), lo, hi)
        return s/rms(s)

    def sample(name, pitch, lo, hi, offset=0):
        x, sr = read(SAVED / paths[name])
        x = x.mean(axis=1)
        onset = np.argmax(abs(x) > .09*abs(x).max())
        y = np.interp(t*sr*pitch+onset+sr*offset, np.arange(len(x)), x, right=0)
        y = band(y, lo, hi)
        picks.append(dict(wave=name, speed=round(pitch, 4), offset_s=round(offset, 4)))
        return y/max(rms(y[:12000]), .08*abs(y).max(), 1e-6)

    flame = sample(f'gas_large_flame_ignite_0{1+i%2}', rand(.49, .78), 70, 1650)
    blast = sample('rocket_tank_fireball_blast_projectile'+str([1, 3, 5][i%3]), rand(.65, .95), 120, 4200)
    hiss = sample(['gas_leak_long_burst_01', 'gas_leak_med_burst_01', 'gas_leak_med_burst_02'][i%3],
                  rand(.45, .8), 650, 6150)
    flight = sample('SturmTigerRocketFlight', rand(.64, 1.04), 130, 2600, rand(.1, 1.5))
    # Short pressure front, followed by a much less dense travelling sound.
    start = env((0, 0), (.002, 1), (.061, 1), (.105, .52), (.22, .08), (.39, 0))
    puff = (.85*flame+.64*blast+.85*noise(87, colour)+.58*noise(700, 6350)*np.exp(-22*t))
    puff += .58*np.sin(2*np.pi*(93*t+.96*(1-np.exp(-87*t))))*np.exp(-12*t)
    jet = (.54*flight+.42*hiss+.63*noise(140, colour*1.6)+.42*noise(930, 4900))
    jet *= np.clip(1+.26*grain(65)+.17*grain(210), .25, 1.85)
    jet *= env((0, 0), (.027, .61), (.14, .52), (.31, .33), (.6, .16), (1.1, .06), (length, 0))
    # Correlated frequency drift, roughness and a second moving mode instead of locked harmonics.
    times = [0, .13, rand(.25, .37), rand(.44, .68), rand(.81, 1.04), 1.52, length]
    freq = np.interp(t, times, knots*rand(.955, 1.045, 7))*2**(OFFSETS[i]/12)
    freq *= 1+.017*grain(12)+.009*grain(86)
    howl = np.zeros_like(t)
    for ratio, amp, spread in [(1, 1, .007), (rand(1.035, 1.094), .45, .019),
                               (dict(A=1.94, B=1.61, C=1.87, D=2.1)[key], .39, .03),
                               (2.91, .21, .044)]:
        phase = np.cumsum(freq*ratio*(1+spread*grain(48)))*(2*np.pi/SR)
        howl += amp*(np.sin(phase+rand(0, 6))*(.77+.34*grain(39))+.31*grain(114)*np.cos(phase))
    howl *= env((0, 0), (.034, 0), (.113, .32), (.21, .46), (.39, .38), (.67, .27),
                (1, .165), (1.48, .083), (length-.4, .023), (length, 0))
    if key == 'D':
        pulse = np.clip(.77+.54*np.sin(np.cumsum(2*np.pi*(26-7*t+grain(8)*3)/SR)), .23, 1)
        howl *= pulse
        jet *= pulse
    dry = puff*start+jet*thrust+howl*cry
    # Sparse outdoor returns decorrelate the sides. Keep the pressure front centred.
    channels = []
    reflection = band(dry, 115, 2100)
    for side in (-1, 1):
        y = dry.copy()
        for delay, gain in [(.071, .14), (.136, .11), (.253, .068), (.413, .039)]:
            lag = int(SR*(delay+side*rand(.002, .013)))
            y[lag:] += gain*reflection[:-lag]
        channels.append(y)
    bus = np.column_stack(channels)
    # Continuous peak budget leaves space for five preceding tails, even at 1.05 node gain.
    ceiling = env((0, .68), (.15, .68), (.43, .258), (.87, .115), (1.31, .057),
                  (1.74, .031), (2.18, .016), (length, .005))[:, None]
    fade = env((0, 0), (.001, 1), (length-.37, 1), (length, 0))[:, None]
    gain = .31
    for _ in range(6):
        x = ceiling*np.tanh(bus*gain/ceiling)*fade
        gain *= 10**((TARGET-shot(x))*1.36/20)
    return x, freq, picks


def frames(x, step=480):
    return abs(np.fft.rfft(np.lib.stride_tricks.sliding_window_view(x, 2400)[::step]*np.hanning(2400),
                           n=4096, axis=1))[:, :513]


def analyse(x, freq, picks, i):
    mono = x.mean(axis=1)
    mag = frames(mono)
    bins = np.arange(mag.shape[1])*SR/4096
    track = []
    onset = None
    for j, row in enumerate(mag):
        mid = j*480+1200
        delta = abs(bins-freq[mid])
        k = np.argmax(row*(delta < max(45, freq[mid]*.11)))
        contrast = db(row[k]/(np.median(row[(delta > 80) & (delta < 240)])+1e-8))
        if mid >= 3600 and contrast >= 12 and row[k] > mag.max()*.08 and onset is None:
            onset = mid/SR
        if j%10 == 8:
            track.append([round(mid/SR, 3), round(float(bins[k]), 1), round(contrast, 1)])
    result = dict(shot_db=round(shot(x), 3), length_s=len(x)/SR, bands_pct=shares(mono),
                  attack_ms=round(float(np.argmax(abs(mono)>.1*abs(mono).max())/48), 2),
                  shriek_s=onset, pitch_track=track, semitones=OFFSETS[i], sources=picks)
    # Equal weight per time frame so the ignition cannot hide a duplicated howl.
    a = mag[8:148, :342]
    return result, (a/np.linalg.norm(a, axis=1, keepdims=True)).flatten()


def png(path, x):
    m = frames(x.mean(axis=1), 288).T[::-1]
    u = np.clip((20*np.log10(m/m.max()+1e-8)+68)/68, 0, 1)
    palette = np.array([[7, 13, 30], [31, 37, 88], [111, 44, 115], [229, 89, 72], [255, 227, 140]])
    rgb = np.stack([np.interp(u, np.linspace(0, 1, 5), c) for c in palette.T], axis=-1).astype('u1')

    def chunk(tag, data):
        return struct.pack('>I', len(data))+tag+data+struct.pack('>I', zlib.crc32(tag+data))

    header = struct.pack('>IIBBBBB', u.shape[1], u.shape[0], 8, 2, 0, 0, 0)
    raw = b''.join(b'\0'+row.tobytes() for row in rgb)
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR', header)+chunk(b'IDAT', zlib.compress(raw))+chunk(b'IEND', b''))


def salvo(takes, seed, gain=.8):
    rng = np.random.default_rng(seed)
    order = rng.permutation(len(takes))[:6]
    starts = np.r_[0, np.cumsum(rng.integers(23040, 24961, 5))]
    mix = np.zeros((starts[-1]+len(takes[0]), 2))
    for j, pos in zip(order, starts):
        mix[pos:pos+len(takes[j])] += gain*takes[j]
    return mix, dict(order=(order+1).tolist(), starts_s=(starts/SR).tolist(),
                     peak_dbfs=round(db(abs(mix).max()), 3), headroom_db=round(-db(abs(mix).max()), 3),
                     clipped_samples=int((abs(mix)>=1).sum()))


def main():
    OUT.mkdir(exist_ok=True)
    sources = inventory()
    paths = {Path(p).stem:p for p in sources}
    report = dict(target_shot_db=TARGET, cue_volume=.8, band_edges_hz=BANDS, inventory=sources, pick=PICK,
                  pitch_columns=['seconds', 'FFT Hz near generated F0', 'dB above adjacent median'],
                  shriek_test='First 50 ms frame centred >=75 ms, ridge >=12 dB above local median and >8% of max',
                  similarity='Mean cosine of 50 ms magnitude spectra, 105-1495 ms, 0-4 kHz. Reject >=0.95',
                  png='Linear 0-6 kHz, bottom to top, 6 ms per pixel, 68 dB range', candidates={})
    for key, design in DESIGNS.items():
        takes, metrics, features = [], [], []
        for i in range(8 if key == PICK else 6):
            x, freq, picks = render(key, i, paths)
            x = write(OUT/f'{key}_{i+1}.wav', x)
            row, feature = analyse(x, freq, picks, i)
            takes.append(x)
            metrics.append(row)
            features.append(feature)
        pairs = {f'{i+1}-{j+1}':round(float(np.dot(a, b)/140), 4)
                 for i, a in enumerate(features) for j, b in enumerate(features) if i<j}
        mix, stats = salvo(takes, 150+ord(key))
        print(key, stats, max(pairs.values()), [(r['shot_db'], r['shriek_s']) for r in metrics], flush=True)
        write(OUT/f'{key}_salvo.wav', mix)
        png(OUT/f'{key}_single.png', takes[0])
        png(OUT/f'{key}_salvo.png', mix)
        report['candidates'][key] = dict(name=design[0], blurb=design[1], takes=metrics, salvo=stats,
                                         pair_cosines=pairs, max_cosine=max(pairs.values()))
        assert max(pairs.values()) < .95 and all(r['attack_ms']<=30 and (r['shriek_s'] or 1)<=.25
                                                 and abs(r['shot_db']-TARGET)<.03 for r in metrics)
    ref, rate = read(SAVED/paths['Small_Missile_1'])
    assert rate == SR
    ref *= 10**((TARGET-shot(ref))/20)
    ref = .92*np.tanh(ref/.92)
    ref *= 10**((TARGET-shot(ref))/20)
    write(OUT/'reference.wav', ref)
    report['reference'] = dict(source='Small_Missile_1', shot_db=shot(ref))
    (OUT/'report.json').write_text(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
