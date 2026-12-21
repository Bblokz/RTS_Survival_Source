"""Run with desktop Python to synthesize, then with Unreal's Python commandlet to import."""
from pathlib import Path
import sys

NAME = "SW_DShK_Stream_Round"
WAV = Path(__file__).resolve().parents[3] / "Saved" / "BulletStream" / (NAME + ".wav")


def synthesize():
    import wave
    import numpy as np
    from scipy.signal import butter, sosfilt

    rate = 48000
    rng = np.random.default_rng(127)
    t = np.arange(round(rate * .32)) / rate

    def band(low, high):
        filtered = sosfilt(butter(2, (low, high), fs=rate, btype="bandpass", output="sos"),
                           rng.standard_normal(t.size))
        return filtered / filtered.std()

    # Fast gas crack and falling pressure thump, then the bolt and a diffuse outdoor reflection.
    thump = np.sin(2 * np.pi * (79 * t + 1.18 * (1 - np.exp(-t * 165))))
    shot = .84 * band(1500, 11500) * np.exp(-t * 150)
    shot += (.84 * thump + .6 * band(105, 720)) * np.exp(-t * 44)
    shot += .4 * band(470, 3400) * np.exp(-t * 69)
    shot += .19 * band(1600, 6600) * np.exp(-np.abs(t - .037) * 310)
    shot += .17 * band(95, 2200) * np.exp(-np.abs(t - .055) * 18)
    shot = .9 * np.tanh(shot * 1.45) * np.clip((.32 - t) / .025, 0, 1)
    WAV.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(WAV), "wb") as audio:
        audio.setparams((1, 2, rate, len(t), "NONE", "NONE"))
        audio.writeframes((shot * 32767).astype("<i2").tobytes())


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
