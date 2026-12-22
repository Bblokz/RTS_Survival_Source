"""Run with desktop Python to generate the report, then Unreal Python to import it."""
import sys
from pathlib import Path

NAME = "SW_DShK_Emplacement"
WAV = Path(__file__).resolve().parents[3] / "Saved" / "BulletStream" / (NAME + ".wav")


def synthesize():
    import wave
    import numpy as np
    from scipy.signal import butter, sosfilt

    rate = 48000
    rng = np.random.default_rng(1938)
    t = np.arange(round(rate * .46)) / rate

    def noise(low, high):
        x = sosfilt(butter(3, (low, high), fs=rate, btype="bandpass", output="sos"),
                    rng.standard_normal(t.size))
        return x / x.std()

    def hit(start, decay):
        age = np.maximum(0, t - start)
        return (1 - np.exp(-age * 11000)) * np.exp(-age / decay)

    # Supersonic crack above a falling pressure wave and the lower midrange bark.
    pressure = np.sin(2 * np.pi * (68 * t + 1.65 * (1 - np.exp(-t * 118))))
    direct = .73 * noise(1900, 13200) * hit(0, .006)
    direct += (.98 * pressure + .48 * noise(90, 470)) * hit(.001, .031)
    direct += .48 * noise(480, 2050) * hit(.0005, .017)
    # Early wall returns and a diffuse, darker tail. Keep the mechanism audible between rounds.
    shot = direct.copy()
    for delay, level in ((.009, -.26), (.016, .21), (.041, .115), (.073, .06)):
        offset = round(delay * rate)
        shot[offset:] += level * direct[:-offset]
    shot += .18 * noise(130, 1200) * hit(.022, .087)
    shot += .08 * noise(1000, 4200) * hit(.028, .055)
    bolt = noise(2200, 8200) + .42 * np.sin(2 * np.pi * 2340 * t)
    shot += bolt * (.23 * hit(.034, .004) + .14 * hit(.065, .005))
    shot = sosfilt(butter(2, 42, fs=rate, btype="highpass", output="sos"), shot)
    shot = .91 * np.tanh(1.48 * shot) * np.clip((t[-1] - t) / .04, 0, 1)
    WAV.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(WAV), "wb") as out:
        out.setparams((1, 2, rate, len(t), "NONE", "NONE"))
        out.writeframes((shot * 32767).astype("<i2").tobytes())


def import_round():
    import unreal as ue

    root = "/Game/RTS_Survival/SpecialEffects/BulletStream"
    task = ue.AssetImportTask()
    task.set_editor_property("filename", str(WAV))
    task.set_editor_property("destination_path", root)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sound = ue.EditorAssetLibrary.load_asset(root + "/" + NAME)
    sound.set_editor_property("looping", False)
    assert ue.EditorAssetLibrary.save_loaded_asset(sound, False)
    ue.log("DSHK_ROUND_IMPORTED " + sound.get_path_name())


if "unreal" in sys.modules:
    import_round()
else:
    synthesize()
