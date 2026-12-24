"""Builds the Ho 229's jet sounds from the library recordings in Saved/Horten229Upgrade/snd_src (ue_export_sources.py).

Mono 44.1 kHz waves go to Saved/Horten229Upgrade/snd_out; ue_import_sounds.py puts them on the aircraft. Every wave is
set to the A-weighted level of the Me 410 sound it replaces, so the aircraft sits in the mix as before.
"""
import json
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy import signal

ROOT = Path(__file__).resolve().parents[3] / 'Saved/Horten229Upgrade'
SRC, OUT = ROOT / 'snd_src', ROOT / 'snd_out'
OUT.mkdir(exist_ok=True)
SR = 44100
JET = 'Sus4_'


def load(name, start=0.0, seconds=None):
    data, rate = sf.read(SRC / f'{name}.wav', always_2d=True)
    assert rate == SR, (name, rate)
    a = int(start * SR)
    b = len(data) if seconds is None else a + int(seconds * SR)
    # One channel: summing the spaced stereo pair combs the roar.
    return data[a:b, 0].copy()


def a_level(x):
    """A-weighted RMS in dB of the loudest three seconds."""
    spectrum = np.fft.rfft(x)
    f = np.maximum(np.fft.rfftfreq(len(x), 1 / SR), 1.0)
    weight = (12194 ** 2 * f ** 4) / ((f ** 2 + 20.6 ** 2) * np.sqrt((f ** 2 + 107.7 ** 2) * (f ** 2 + 737.9 ** 2))
                                      * (f ** 2 + 12194 ** 2)) * 1.2589
    weighted = np.fft.irfft(spectrum * weight, len(x)) ** 2
    window = min(3 * SR, len(x))
    sums = np.cumsum(np.concatenate([[0], weighted]))
    return 10 * np.log10(((sums[window:] - sums[:-window]) / window).max() + 1e-12)


def band(x, low=None, high=None, order=2):
    if low:
        x = signal.sosfilt(signal.butter(order, low, 'highpass', fs=SR, output='sos'), x)
    if high:
        x = signal.sosfilt(signal.butter(order, high, 'lowpass', fs=SR, output='sos'), x)
    return x


def unit(x):
    return x / (np.sqrt((x ** 2).mean()) + 1e-9)


def level_ride(x, seconds=1.5):
    """Evens out slow level drift, so a loop has no audible swell."""
    size = int(seconds * SR)
    envelope = np.sqrt(signal.oaconvolve(np.pad(x ** 2, size, mode='reflect'), np.ones(size) / size, 'same')[size:-size])
    return x * (envelope.mean() / np.maximum(envelope, 1e-6))


def loop(x, seconds, fade=2.0):
    """Equal-power crossfade of the tail into the head: seamless at any point."""
    n, f = int(seconds * SR), int(fade * SR)
    assert len(x) >= n + f
    ramp = np.linspace(0, np.pi / 2, f)
    y = x[:n].copy()
    y[:f] = x[:f] * np.sin(ramp) + x[n:n + f] * np.cos(ramp)
    return y


def varispeed(x, rate_curve, seconds):
    """Plays x at a changing speed (1 = as recorded): the turbine spooling."""
    n = int(seconds * SR)
    rate = np.interp(np.linspace(0, 1, n), *zip(*rate_curve))
    position = np.cumsum(rate)
    assert position[-1] < len(x) - 1, (position[-1] / SR, len(x) / SR)
    return np.interp(position, np.arange(len(x)), x)


def curve(points, seconds):
    n = int(seconds * SR)
    return 10 ** (np.interp(np.linspace(0, seconds, n), *zip(*points)) / 20)


def fades(x, fade_in, fade_out):
    x = x.copy()
    a, b = int(fade_in * SR), int(fade_out * SR)
    if a:
        x[:a] *= np.sin(np.linspace(0, np.pi / 2, a)) ** 2
    if b:
        x[-b:] *= np.cos(np.linspace(0, np.pi / 2, b)) ** 2
    return x


def write(name, x, target, report):
    x = x * 10 ** ((target - a_level(x)) / 20)
    # Soft limit: crackle peaks of a jet are short and may round off, the body stays untouched.
    limit = 0.92
    over = np.abs(x) > 0.7
    x[over] = np.sign(x[over]) * (0.7 + (limit - 0.7) * np.tanh((np.abs(x[over]) - 0.7) / (limit - 0.7)))
    sf.write(OUT / f'{name}.wav', x, SR, subtype='PCM_16')
    report[name] = dict(seconds=round(len(x) / SR, 2), level=round(float(a_level(x)), 1), target=round(target, 1),
                        peak=round(float(np.abs(x).max()), 2), limited=round(float(over.mean()) * 100, 2))


def reference(*names):
    return float(np.mean([a_level(load(name)) for name in names]))


def main():
    report = {}
    # The body of the roar with the crackle of a jet at power, and the whine of a turbine.
    roar = level_ride(load(JET + 'Jet_Idle_2', 32, 80))
    whine = band(level_ride(load(JET + 'Jet_A10Engine_4')), low=900)
    low_whine = level_ride(load(JET + 'Jet_A10Engine_5'))

    cruise = unit(roar[:32 * SR]) * 1.0 + unit(whine[:32 * SR]) * .34
    fast = unit(band(roar[36 * SR:68 * SR], low=70)) + unit(varispeed(whine, [(0, 1.09), (1, 1.09)], 32)) * .4
    write('S_Ho229_Flying1', loop(cruise, 28), reference('S_ME410_Flying1'), report)
    write('S_Ho229_Flying2', loop(fast, 28), reference('S_ME410_Flying2'), report)

    # The controller starts each clip so that it ends with its flight phase: what matters is how it ends. It reads the
    # landing clip's start off the length of the landed clip, so those two are equally long.
    lift = 26.0
    # Shut down after landing: the turbines run down from idle and fall silent.
    rundown = unit(varispeed(low_whine, [(0, .8), (.15, .72), (.6, .22), (1, .12)], lift)) * curve(
        [(0, 0), (4, -4), (12, -20), (17, -46), (26, -80)], lift)
    write('S_Ho229_Landed', fades(rundown, .3, 1), reference('S_Aircraft_IdleLanded'), report)
    prep = 6.0
    spool = unit(varispeed(whine, [(0, .42), (.35, .55), (1, .97)], prep)) * curve([(0, -16), (2.3, -9), (6, 0)], prep)
    build = unit(roar[4 * SR:int((4 + prep) * SR)]) * curve([(0, -34), (3.5, -16), (6, -2)], prep)
    write('S_Ho229_PrepVTO', fades(spool * .6 + build, .15, .05), reference('S_Me410_PrepVTO'), report)

    thrust = unit(roar[20 * SR:int((20 + lift) * SR)]) * curve([(0, -3), (5, 0), (20, 1), (26, 0)], lift)
    scream = unit(varispeed(whine, [(0, .97), (.3, 1.05), (.8, 1.05), (1, 1)], lift)) * curve([(0, -7), (26, -9)], lift)
    # 3 dB below the propeller clip: a roar fills every gap a propeller leaves, and clipped at that level.
    write('S_Ho229_VTO', fades(thrust + scream, .05, .05), reference('S_ME410_VTO') - 3, report)
    down = unit(roar[44 * SR:int((44 + lift) * SR)]) * curve([(0, 0), (17, -1), (23, -9), (26, -20)], lift)
    fall = unit(varispeed(whine, [(0, 1), (.65, .95), (1, .8)], lift)) * curve([(0, -9), (20, -7), (26, -9)], lift)
    write('S_Ho229_Landing', fades(down + fall, .05, .2), reference('S_ME410_Landing'), report)

    prop_level = reference('S_RandomPropFlyBy_1', 'S_RandomPropFlyBy_2', 'S_RandomPropFlyBy_3')
    for index, name in enumerate(('Jet_Fly_By_1', 'Jet_Fly_By_2', 'F18Fly_By_Fast_1', 'F16Fly_By_1', 'Jet_Pass_By_8',
                                  'Jet_Pass_By_14'), 1):
        x = load(JET + name)
        # Up to 9 s around the pass: a longer clip still thunders when the aircraft is far gone.
        power = signal.oaconvolve(x ** 2, np.ones(SR) / SR, 'same')
        a = max(int(power.argmax()) - int(3.5 * SR), 0)
        write(f'S_Ho229_FlyBy_{index}', fades(x[a:a + 9 * SR], .8, 2.5), prop_level, report)

    (OUT / 'report.json').write_text(json.dumps(report, indent=1))
    for name, values in report.items():
        print(name, values)


main()
