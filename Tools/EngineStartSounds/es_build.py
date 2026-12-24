"""Builds new move-start ("gas") engine sounds for the 5 short tracked/wheeled cues and a listening page.

Three versions per cue:
  A  Real pull-away: a cut from a real vehicle recording (IKV 103 assault gun, CV90, Unimog truck), pitched to the
     vehicle class, with a track layer for tanks.
  B  Own-loop rev: the class's own in-game style idle loop glides up and crossfades into its driving loop, with an
     exhaust thump; matches the engine loop the unit already plays.
  C  New ElevenLabs take (es_gen_eleven.py), cleaned: lead-in trimmed, low cut, fade, level matched.

Output: Saved/EngineStartSounds/{orig,new}/*.wav (mono 48 kHz 16 bit) + index.html. Run: python es_build.py
"""
import json, os
import numpy as np
import soundfile as sf
from scipy.signal import butter, sosfilt, resample_poly

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
OUT = os.path.join(ROOT, "Saved", "EngineStartSounds")
SR = 48000
TD = "D:/Blender/BlenderProjects/BlenderTanks/Sounds/TankDriving/"
GDC = "D:/UE_Assets/Sounds/Cars_GDC/"
IKV = GDC + "Pole Position Production - Assault Gun IKV 103/Infanterikanonvagn 103 - t4 - ONBRD - GEARSHIFTS - Drive Stop - EXHAUST - Mix.wav"
CV90 = GDC + "CombatVehicle/Stridsfordon 90 - t7 - ONBRD - SLOW - Drive Various - ENGINE - Intake - DPA4062.wav"
UNI = TD + "Dramatic Cat - Mercedes-Benz Unimog - 437. U2450 4x4/"
UNI_REV = UNI + "VEHTruck_Unimog ONBOARD Turn On Start Ramp Rev Up And Down X2 Stop Shutoff MIX_DRCA_UNIM_Mix.wav"
UNI_STEADY = UNI + "VEHTruck_Unimog ONBOARD Steady 2400 rpm EXHAUST_DRCA_UNIM_MKH8040.wav"
GAS = TD + "Gas/"

CUES = [
    {
        "id": "LightGas", "cue": "Gas/S_LightGas", "label": "Trucks + armoured cars (wheeled)",
        "used": "All German/Soviet trucks and armoured cars (Puma, Sd.Kfz. 231/234/250/251, Kübel, Kettenkrad, "
                "BA-11/14, ZIS/ZIL/GAZ, BTR-152, BM-13), base trucks, BT-7",
        "orig": ["LightGas/S_Engine_LightGas_2", "MediumGas/S_Engine_MediumGas4", "MediumGas/SovietMedGas/S_SovietMidGas_1",
                 "MediumGas/SovietMedGas/S_SovietMidGas_2", "MediumGas/SovietMedGas/S_SovietMidGas_3"],
        "len": 2.2,
        "A": dict(src=UNI_REV, start=13.7, semi=1.0, track=None, note="Unimog truck: idle, throttle stab, rev"),
        "B": dict(idle=(UNI_REV, 5.0), drive=(UNI_STEADY, 0.5), glide=1.35, thump=0.5,
                  note="Unimog idle gliding into its 2400 rpm exhaust"),
    },
    {
        "id": "GasMedium3", "cue": "Gas/S_GasMedium3", "label": "German light tanks + light AFVs",
        "used": "Panzer 38(t), Panzer II F/Luchs, Panzer I, Sd.Kfz. 140, Hetzer, Marder, Wespe, Panzerjäger I, "
                "Sd.Kfz. 7/9 halftracks, Panzerwerfer",
        "orig": ["MediumGas/S_Engine_3MediumGas_1", "LightGas/S_Engine_LightGas_2", "MediumGas/S_Engine_MediumGas3",
                 "MediumGas/S_Engine_MediumGas4", "MediumGas/S_Engine_MediumGas5"],
        "len": 2.3,
        "A": dict(src=IKV, start=0.45, semi=4.0, track=(TD + "TankTrack/S_TankTracks_Light_Slow.wav", -9.0),
                  note="IKV 103 pull-away pitched up 4 semitones + light track clatter"),
        "B": dict(idle=(TD + "TankEngine/S_Light_TankEngine_Idle.wav", 1.0),
                  drive=(TD + "Combined_Driving/S_SmallTankEngineTrackMidRev.wav", 2.0), glide=1.3, thump=0.6,
                  note="Light tank idle loop gliding into the small-tank mid-rev drive loop"),
    },
    {
        "id": "MediumGas2", "cue": "Gas/S_MediumGas2", "label": "German medium tanks",
        "used": "Panzer III (all), Panzer IV (all), StuG III, Brummbär, Jagdpanzer IV/70, Jaguar, E-25",
        "orig": ["MediumGas/S_Engine_2MediumGas_1", "MediumGas/S_Engine_2MediumGas_2", "HeavyGas/S_Engine_GasHeavy_1",
                 "MediumGas/S_Engine_MediumGas4", "MediumGas/S_Engine_MediumGas5", "MediumGas/S_Engine_MediumGas6"],
        "len": 2.6,
        "A": dict(src=IKV, start=35.65, semi=1.0, track=(TD + "TankTrack/MediumTank/S_Medium_TankTrack_Slow.wav", -10.0),
                  note="IKV 103 second pull-away + medium track grind"),
        "B": dict(idle=(TD + "TankEngine/MediumTank/MediumIdle.wav", 2.0),
                  drive=(TD + "Combined_Driving/Medium/S_Medium_Tank_Driving_Medium.wav", 3.0), glide=1.25, thump=0.7,
                  note="Medium idle loop gliding into the medium driving loop"),
    },
    {
        "id": "SovietMediumGas", "cue": "Gas/Soviet/S_MediumGas", "label": "Soviet medium tanks + SPGs",
        "used": "T-34 (all), T-44, T-28, T-35, SU-76/85/100/122, ISU-130/152, T-34 harvester, Pz IV harvester",
        "orig": ["MediumGas/S_Engine_MediumGas", "MediumGas/S_Engine_MediumGas2", "MediumGas/SovietMedGas/S_SovietMidGas_1",
                 "MediumGas/SovietMedGas/S_SovietMidGas_2", "MediumGas/SovietMedGas/S_SovietMidGas_3",
                 "MediumGas/SovietMedGas/S_SovietMidGas_4"],
        "len": 2.6,
        "A": dict(src=CV90, start=111.2, semi=-1.5, track=(TD + "TankTrack/MediumTank/S_Medium_TankTrack_Slow.wav", -10.0),
                  note="CV90 diesel intake pull-away, pitched down + medium track grind"),
        "B": dict(idle=(TD + "RusHeavy/S_Engine_RusHeavyIdle.wav", 1.0),
                  drive=(TD + "RusHeavy/S_Engine_RusHeavyLowRev.wav", 1.0), glide=1.3, thump=0.7, semi=2.0,
                  note="Soviet diesel idle loop (pitched up a little) gliding into its low-rev loop"),
    },
    {
        "id": "HeavyGas", "cue": "Gas/S_HeavyGas", "label": "Soviet heavy tanks",
        "used": "KV-1 (all), KV-2, KV-3, KV-5, IS-1, IS-3, IS-6, KV-IS, SMK",
        "orig": ["HeavyGas/S_Engine_GasHeavy_1", "HeavyGas/S_Engine_GasHeavy_2", "HeavyGas/S_Engine_GasHeavy_3",
                 "HeavyGas/S_Engine_GasHeavy_4", "HeavyGas/S_Engine_GasHeavy_5"],
        "len": 3.0,
        "A": dict(src=IKV, start=15.45, semi=-4.0, track=(TD + "TankTrack/S_TankTracks_Heavy_Medium.wav", -9.0),
                  note="IKV 103 pull-away pitched down 4 semitones + heavy track creak"),
        "B": dict(idle=(TD + "RusHeavy/IS-2/S_TankEngine_IS-2_Idle.wav", 2.0),
                  drive=(TD + "RusHeavy/IS-2/S_TankEngine_IS-2_Mid.wav", 2.0), glide=1.22, thump=0.9,
                  note="IS-2 idle loop gliding into the IS-2 mid loop"),
    },
]
EL_NOTE = "Fresh ElevenLabs v2 take with a vehicle-specific prompt, cleaned and level matched"


def load(path, start=0.0, dur=None):
    info = sf.info(path)
    a = int(start * info.samplerate)
    b = None if dur is None else a + int(dur * info.samplerate)
    x, sr = sf.read(path, start=a, stop=b, always_2d=True)
    x = x.mean(1)
    if sr != SR:
        g = np.gcd(sr, SR)
        x = resample_poly(x, SR // g, sr // g)
    return x


def pitch(x, semi):
    """Resample pitch shift (changes length like a real engine would)."""
    if abs(semi) < 1e-3:
        return x
    r = 2 ** (semi / 12.0)
    n = int(len(x) / r)
    return np.interp(np.arange(n) * r, np.arange(len(x)), x)


def varispeed(x, rate):
    """rate: per-output-sample playback speed array; reads x at the cumulative position."""
    pos = np.cumsum(rate)
    pos = pos[pos < len(x) - 1]
    return np.interp(pos, np.arange(len(x)), x)


def hp(x, f, order=2):
    return sosfilt(butter(order, f, "hp", fs=SR, output="sos"), x)


def lp(x, f, order=2):
    return sosfilt(butter(order, f, "lp", fs=SR, output="sos"), x)


def rms_db(x):
    return 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-12)


def loud_db(x):
    """Rough perceived level: RMS above 120 Hz (the in-game ear hears little of the sub band at range)."""
    return rms_db(hp(x, 120))


def trim_lead(x, thresh_db=-32):
    hop = int(SR * 0.005)
    ref = np.max(np.abs(x)) + 1e-12
    for i in range(0, len(x) - hop, hop):
        if 20 * np.log10(np.max(np.abs(x[i:i + hop])) / ref + 1e-12) > thresh_db:
            return x[max(0, i - hop):]
    return x


def finish(x, length, target_db):
    x = hp(x, 35)
    x = trim_lead(x)
    x = x[:int(length * SR)]
    n_in, n_out = int(0.006 * SR), int(min(0.6, length * 0.3) * SR)
    x[:n_in] *= np.linspace(0, 1, n_in)
    x[-n_out:] *= 0.5 * (1 + np.cos(np.linspace(0, np.pi, n_out)))
    # level: match the loudness of the first 1.2 s to the originals' (same window), soft-limited under -1 dBFS
    src = x.copy()
    gain = 0.0
    for _ in range(6):
        y = 0.89 * np.tanh(src * 10 ** (gain / 20) / 0.89)
        gain += target_db - loud_db(y[:int(1.2 * SR)])
    return 0.89 * np.tanh(src * 10 ** (gain / 20) / 0.89)


def version_a(c):
    p = c["A"]
    x = pitch(load(p["src"], p["start"] - 0.05, c["len"] * 1.6 + 1), p["semi"])
    if p["track"]:
        tpath, rel = p["track"]
        t = hp(load(tpath, 1.0, len(x) / SR + 0.1)[:len(x)], 120)
        ramp = np.clip((np.arange(len(t)) / SR - 0.35) / 0.9, 0, 1) ** 1.5
        t = t * ramp
        t *= 10 ** ((rms_db(x) + rel - rms_db(t[int(SR):int(2 * SR)])) / 20)
        x = x[:len(t)] + t
    return x


def version_b(c):
    p = c["B"]
    semi = p.get("semi", 0.0)
    idle = pitch(load(*p["idle"], 4.0), semi)
    drive = pitch(load(*p["drive"], 6.0), semi * 0.5)
    n = int((c["len"] + 0.3) * SR)
    t = np.arange(n) / SR
    # throttle: idle glides up over ~0.45 s from 0.08 s, overshoots slightly then settles (engine flare)
    up = np.clip((t - 0.08) / 0.45, 0, 1)
    up = up * up * (3 - 2 * up)
    settle = np.exp(-np.clip(t - 0.6, 0, None) / 0.5)
    rate_idle = 1 + (p["glide"] - 1) * up
    a = varispeed(idle, rate_idle)
    rate_drive = 1 + 0.12 * settle * (t > 0.45)
    b = varispeed(drive, rate_drive)
    m = min(len(a), len(b), n)
    a, b, t, up = a[:m], b[:m], t[:m], up[:m]
    xf = np.clip((t - 0.35) / 0.45, 0, 1)
    a *= 10 ** ((rms_db(b) - rms_db(a)) / 20) * 0.8
    x = a * np.cos(xf * np.pi / 2) + b * np.sin(xf * np.pi / 2)
    # throttle loudness swell
    x *= 10 ** ((-5 + 7 * up - 2 * np.clip((t - 0.7) / 0.8, 0, 1)) / 20)
    # exhaust thump: low band noise burst with fast decay at the throttle stab
    rng = np.random.default_rng(len(c["id"]))
    burst = lp(hp(rng.standard_normal(m), 45), 260, 4)
    env = np.exp(-np.clip(t - 0.1, 0, None) / 0.09) * (t > 0.1)
    burst = burst * env
    burst *= 10 ** ((rms_db(x[:int(0.6 * SR)]) - rms_db(burst[int(0.1 * SR):int(0.3 * SR)])) / 20) * p["thump"]
    return x + burst


def score_el(x):
    """Prefer takes that rise (rev up) and start without dead air."""
    x = trim_lead(x)
    q = int(0.25 * SR)
    env = [rms_db(x[i:i + q]) for i in range(0, min(len(x), 8 * q) - q, q)]
    return (max(env[1:]) - env[0]) if len(env) > 2 else -99


def version_c(c):
    best, best_s, which = None, -1e9, None
    for t in (1, 2):
        path = os.path.join(OUT, "el_raw", "%s_t%d.wav" % (c["id"], t))
        if not os.path.exists(path):
            continue
        x = load(path)
        s = score_el(x)
        if s > best_s:
            best, best_s, which = x, s, t
    return best, which


def onset_ms(x):
    ref = np.max(np.abs(x))
    i = np.argmax(np.abs(x) > ref * 10 ** (-30 / 20))
    return 1000.0 * i / SR


def main():
    os.makedirs(os.path.join(OUT, "orig"), exist_ok=True)
    os.makedirs(os.path.join(OUT, "new"), exist_ok=True)
    report = []
    for c in CUES:
        origs, levels = [], []
        for o in c["orig"]:
            x = load(GAS + o + ".wav")
            name = o.split("/")[-1]
            sf.write(os.path.join(OUT, "orig", name + ".wav"), x, SR, subtype="PCM_16")
            origs.append({"name": name, "file": "orig/%s.wav" % name, "dur": round(len(x) / SR, 2)})
            levels.append(loud_db(trim_lead(x)[:int(1.2 * SR)]))
        target = float(np.mean(levels))
        el, take = version_c(c)
        versions = [("A", "Real pull-away", c["A"]["note"], version_a(c)),
                    ("B", "Own-loop rev", c["B"]["note"], version_b(c)),
                    ("C", "New ElevenLabs", EL_NOTE + " (take %s)" % take, el)]
        news = []
        for key, title, note, x in versions:
            if x is None:
                continue
            y = finish(np.array(x, dtype=np.float64), c["len"], target)
            name = "S_Engine_%s_New%s" % (c["id"], key)
            sf.write(os.path.join(OUT, "new", name + ".wav"), y, SR, subtype="PCM_16")
            info = {"key": key, "title": title, "note": note, "file": "new/%s.wav" % name, "name": name,
                    "dur": round(len(y) / SR, 2), "onset_ms": round(onset_ms(y), 1),
                    "loud_db": round(loud_db(y[:int(1.2 * SR)]), 1), "peak_db": round(20 * np.log10(np.max(np.abs(y))), 1)}
            news.append(info)
        report.append({"id": c["id"], "cue": c["cue"], "label": c["label"], "used": c["used"],
                       "target_db": round(target, 1), "orig": origs, "new": news})
    json.dump(report, open(os.path.join(OUT, "report.json"), "w"), indent=1)
    for r in report:
        print(r["id"], "target", r["target_db"])
        for n in r["new"]:
            print("   ", n["key"], n["dur"], "s onset", n["onset_ms"], "ms loud", n["loud_db"], "peak", n["peak_db"])


if __name__ == "__main__":
    main()
