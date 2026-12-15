"""Build the original mono, seamless attack loop before running author.py in Unreal."""
from pathlib import Path
import wave
import numpy as np
from scipy.signal import butter, sosfilt

folder = Path(__file__).resolve().parents[3] / "Saved/BulletStream"
folder.mkdir(parents=True, exist_ok=True)
rng = np.random.default_rng(42)
rate = 48000
interval = 0.048
samples = np.zeros(round(16 * interval * rate))
t = np.arange(round(rate * .28)) / rate


def noise(band):
    return sosfilt(butter(2, band, fs=rate, btype="bandpass", output="sos"), rng.normal(size=t.size))


for i in range(16):
    crack = noise((1300, 9600)) * np.exp(-t * 128)
    body = noise((85, 880)) * np.exp(-t * 40)
    knock = np.sin(2 * np.pi * (rng.uniform(95, 120) * t + 1.7 * (1 - np.exp(-t * 210))))
    hit = .65 * crack + 3.8 * body + knock * np.exp(-t * 79) + .42 * noise((230, 5100)) * np.exp(-t * 16)
    hit += np.roll(noise((2350, 6100)) * np.exp(-t * 390), 930) * .5
    start = round(rate * (i * interval + rng.uniform(-.001, .001)))
    samples[(start + np.arange(t.size)) % samples.size] += hit * rng.uniform(.72, 1.1)

samples = .82 * np.tanh(samples * 1.35)
with wave.open(str(folder / "SW_BulletStream_Loop.wav"), "wb") as out:
    out.setparams((1, 2, rate, samples.size, "NONE", "NONE"))
    out.writeframes((samples * 32767).astype("<i2").tobytes())
