"""Generates the Berlin soundscape loops with ElevenLabs sound effects (loop mode) and prepares them for import.

Usage: python sc_gen_sounds.py <out_dir> [--takes N] [--only A,B]

Per concept and take: raw/<id>_t<n>.wav (ElevenLabs, loop=True, wav: an mp3 pads its ends and breaks the seam), then wav/<id>_t<n>.wav: mono 44.1 kHz 16 bit,
loudness-matched to the concept's target LUFS. No silence trim and no fade: the loop seam must stay intact.
takes.json lists duration, loudness and the seam jump (RMS of the last 20 ms vs the first 20 ms, and the sample step
across the seam) per take, so sc_pick_sounds.py can choose. Keep <out_dir> outside the repo (the outer repo
auto-commits new files). The key comes from ELEVENLABS_API_KEY or the project .env.local (never printed).
"""
import argparse
import json
import os
import struct
import subprocess
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
ENV_FILE = os.path.join(PROJECT_DIR, ".env.local")

DRY = "no music, no speech, no voices, ambient field recording, seamless loop"

# id: (prompt, seconds, target LUFS). Quieter targets for beds that sit under the battle, louder for sparse events.
CONCEPTS = {
    "RubbleTrickle": (
        "loose bricks and gravel sliding and trickling down a bombed ruin wall, small stones clattering onto a rubble "
        "heap, plaster dust hissing, a single brick thud now and then, quiet gaps between falls, " + DRY, 24.0, -24.0),
    "GirderGroan": (
        "a damaged steel girder of a bombed building slowly groaning and creaking under strain in the wind, deep metal "
        "stress moans, faint rattle of loose sheet metal, wind, " + DRY, 24.0, -25.0),
    "WaterMain": (
        "a burst water main gushing water from a broken pipe into a flooded bomb crater, steady splashing and "
        "bubbling, " + DRY, 16.0, -24.0),
    "PowerLineArc": (
        "a downed high voltage power cable lying on wet rubble, buzzing electric hum with irregular crackling arcs and "
        "sharp spark pops, " + DRY, 18.0, -24.0),
    "SteamLeak": (
        "steam hissing from a ruptured pipe of a damaged locomotive, steady hiss with soft sputtering surges and metal "
        "ticking as it cools, " + DRY, 16.0, -26.0),
    "CemeteryCrows": (
        "a few crows cawing in a quiet war-torn cemetery, occasional wing flaps, distant answering caws, light wind "
        "in bare trees, long quiet gaps, " + DRY, 28.0, -26.0),
    "HarbourLap": (
        "slow water lapping against a stone harbour quay, the hollow knock of a moored wooden barge hull, mooring rope "
        "creaking, gentle, " + DRY, 24.0, -25.0),
    "RadioStatic": (
        "an abandoned military field radio left on in a concrete bunker, crackling shortwave static, faint morse code "
        "beeps fading in and out, tuning whistles, " + DRY, 22.0, -27.0),
    "CrystalHum": (
        "an eerie alien crystal humming with low resonant tones, soft glassy chimes and shimmering harmonics, slow "
        "pulsing, otherworldly drone, " + DRY, 22.0, -26.0),
    "BellSway": (
        "a cracked church bell hanging in a ruined bell tower swaying in the wind, faint irregular dull metal clangs "
        "and wooden beam creaks, wind whistling through broken windows, " + DRY, 26.0, -26.0),
    "FuselageRattle": (
        "wind gusting through the torn fuselage of a crashed transport plane, loose corrugated aluminium skin panels "
        "rattling and flapping, a hollow metal bang now and then, cable ticking against metal, " + DRY, 24.0, -26.0),
    "WreckFire": (
        "a burnt-out bus wreck still burning, crackling fire, upholstery and wood popping, small metal pings as it heats, "
        "low roar of flames, " + DRY, 18.0, -25.0),
    # Round 2 (owner picks 2026-12-12).
    "SwitchTower": (
        "an abandoned railway signal box in a bombed rail yard, a small electric signal bell ringing a short pattern "
        "now and then, a taut signal wire twanging and creaking in the wind, steel rails ticking as they cool, long "
        "quiet gaps, " + DRY, 26.0, -26.0),
    "RadixTreeWhisper": (
        "a strange poisonous tree with glassy crystal leaves rustling and hissing softly in the wind, faint tinkling "
        "glass chimes, small ember crackles and pops from smouldering bark, eerie and quiet, " + DRY, 22.0, -28.0),
    "GateWind": (
        "wind howling low through the tall stone columns of a ruined monumental city gate, hollow moaning gusts "
        "rising and falling, loose damaged sheet metal of a broken statue clanking and creaking now and then, "
        + DRY, 26.0, -26.0),
    "TowerChatter": (
        "muffled military radio chatter in Russian heard through a concrete wall, two radio operators talking briefly "
        "over crackling static, a teletype machine rattling in bursts, radio squelch beeps, indistinct, "
        "no music, ambient field recording, seamless loop", 24.0, -27.0),
    "GardenYard": (
        "a quiet abandoned back garden in a ruined city, a hand water pump slowly dripping into a metal bucket, an old "
        "rusty swing creaking gently in the breeze, laundry flapping softly on a line, distant light wind, "
        + DRY, 24.0, -28.0),
}


def load_key():
    from dotenv import load_dotenv
    load_dotenv(dotenv_path=ENV_FILE)
    key = os.environ.get("ELEVENLABS_API_KEY")
    if not key:
        raise SystemExit("No ElevenLabs key (ELEVENLABS_API_KEY or .env.local).")
    return key


def lufs_of(path):
    out = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", path, "-af", "ebur128", "-f", "null", "-"],
                         capture_output=True, text=True).stderr
    value = None
    for line in out.splitlines():
        line = line.strip()
        if line.startswith("I:") and "LUFS" in line:
            value = float(line.split()[1])
    return value


def to_wav(src, dst, target_lufs):
    """Mono 44.1 kHz, gain to the target loudness (linear gain only, so the seam is kept), peak kept under -1 dBFS."""
    tmp = dst + ".tmp.wav"
    subprocess.run(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-i", src, "-ac", "1", "-ar", "44100",
                    "-c:a", "pcm_s16le", tmp], check=True)
    current = lufs_of(tmp)
    gain = (target_lufs - current) if current is not None and current > -70 else 0.0
    peak_out = subprocess.run(["ffmpeg", "-hide_banner", "-i", tmp, "-af", "volumedetect", "-f", "null", "-"],
                              capture_output=True, text=True).stderr
    peak = 0.0
    for line in peak_out.splitlines():
        if "max_volume" in line:
            peak = float(line.split("max_volume:")[1].split("dB")[0])
    gain = min(gain, -1.0 - peak)
    subprocess.run(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-i", tmp, "-af", "volume=%.2fdB" % gain,
                    "-c:a", "pcm_s16le", dst], check=True)
    os.remove(tmp)


def seam(path):
    """RMS of the last and first 20 ms, and the absolute sample step across the seam (all 0..1)."""
    with wave.open(path, "rb") as handle:
        frames = handle.readframes(handle.getnframes())
        rate = handle.getframerate()
    samples = struct.unpack("<%dh" % (len(frames) // 2), frames)
    n = int(rate * 0.02)
    rms = lambda part: (sum(s * s for s in part) / max(len(part), 1)) ** 0.5 / 32768.0  # noqa: E731
    return {"tail_rms": round(rms(samples[-n:]), 4), "head_rms": round(rms(samples[:n]), 4),
            "step": round(abs(samples[-1] - samples[0]) / 32768.0, 4), "seconds": round(len(samples) / rate, 2)}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("out_dir")
    parser.add_argument("--takes", type=int, default=2)
    parser.add_argument("--only", default="")
    args = parser.parse_args()
    only = set(filter(None, args.only.split(",")))

    from elevenlabs import ElevenLabs
    client = ElevenLabs(api_key=load_key())
    raw_dir = os.path.join(args.out_dir, "raw")
    wav_dir = os.path.join(args.out_dir, "wav")
    os.makedirs(raw_dir, exist_ok=True)
    os.makedirs(wav_dir, exist_ok=True)
    report_path = os.path.join(args.out_dir, "takes.json")
    report = json.load(open(report_path)) if os.path.exists(report_path) else {}
    for concept, (prompt, seconds, target) in CONCEPTS.items():
        if only and concept not in only:
            continue
        for take in range(1, args.takes + 1):
            name = "%s_t%d" % (concept, take)
            mp3 = os.path.join(raw_dir, name + ".wav")
            if not os.path.exists(mp3):
                audio = client.text_to_sound_effects.convert(
                    text=prompt, duration_seconds=seconds, prompt_influence=0.5, loop=True,
                    model_id="eleven_text_to_sound_v2", output_format="wav_44100")
                with open(mp3, "wb") as handle:
                    for chunk in audio:
                        handle.write(chunk)
            wav = os.path.join(wav_dir, name + ".wav")
            to_wav(mp3, wav, target)
            entry = {"concept": concept, "take": take, "prompt": prompt, "lufs": lufs_of(wav)}
            entry.update(seam(wav))
            report[name] = entry
            print(name, json.dumps(entry)[:200], flush=True)
            json.dump(report, open(report_path, "w"), indent=1)


if __name__ == "__main__":
    sys.exit(main())
