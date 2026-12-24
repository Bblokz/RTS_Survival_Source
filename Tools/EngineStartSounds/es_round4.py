"""Round 4 (owner 2026-12-21): German light tanks only. Different engines and different tracks, a bit heavier.
Kept close to a real engine: small glide (x1.18-1.28) and idle + drive loops pitched together (no warp between them).
Earlier picks (round2 GerLight 01, 02; round3 GerLight R3_07) are on the page pre-ticked.
Output: Saved/EngineStartSounds/round4/{new,picked}/*.wav + index.html.  Run: python es_round4.py
"""
import json, os, shutil
import numpy as np
import soundfile as sf
import es_build as B
import es_round2 as R2
import es_round3 as R3

OUT = os.path.join(B.OUT, "round4")
TD, TT = B.TD, B.TD + "TankTrack/"
TE_IDLE = TD + "TankEngine/S_TankEngine_Idle_1.wav"
MED_IDLE, MED_SLOW = TD + "TankEngine/MediumTank/MediumIdle.wav", TD + "Combined_Driving/Medium/S_Medium_Tank_Driving_Slow.wav"
PAN_IDLE, PAN_SLOW = TD + "Combined_Driving/Panther/S_Panther_Idle.wav", TD + "Combined_Driving/Panther/S_Panther_Driving_SLow.wav"
MED_TRACK, HEAVY_TRACK = TT + "MediumTank/S_Medium_TankTrack_Slow.wav", TT + "S_TankTracks_Heavy_Medium.wav"

VARIANTS = [
    dict(kind="B", idle=(TE_IDLE, 6.0), drive=(TD + "TankEngine/S_TankEngine_LowRev_2.wav", 0.5), semi=0.0, glide=1.22,
         delay=0.08, rise=0.5, thump=0.6, len=2.4, tracks=[(MED_TRACK, -6, 2.0)],
         sub="Tank engine idle into its low rev; medium tracks"),
    dict(kind="B", idle=(TE_IDLE, 15.0), drive=(TD + "TankEngine/S_TankEngine_MidRev_2.wav", 0.2), semi=-0.5, glide=1.25,
         delay=0.06, rise=0.45, thump=0.7, len=2.4, tracks=[(TT + "S_TankTracks_Light_Med.wav", -8, 5.0), (HEAVY_TRACK, -8, 3.0, 3.0)],
         sub="Tank engine idle into its mid rev (-0.5 st); light + heavier track grind"),
    dict(kind="B", idle=(MED_IDLE, 3.0), drive=(MED_SLOW, 2.0), semi=1.5, glide=1.2, delay=0.08, rise=0.5, thump=0.6,
         len=2.5, tracks=[(MED_TRACK, -8, 5.0)],
         sub="Medium tank idle into its slow drive (+1.5 st, a size down); medium tracks"),
    dict(kind="B", idle=(MED_IDLE, 8.0), drive=(MED_SLOW, 6.0), semi=2.5, glide=1.22, delay=0.07, rise=0.45, thump=0.5,
         len=2.4, tracks=[(TT + "S_TankTracks_Light_Slow.wav", -7, 8.0), (MED_TRACK, -10, 1.0, 2.0)],
         sub="Medium tank idle into its slow drive (+2.5 st); light tracks + medium links"),
    dict(kind="B", idle=(PAN_IDLE, 2.0), drive=(PAN_SLOW, 2.0), semi=3.0, glide=1.2, delay=0.08, rise=0.5, thump=0.6,
         len=2.5, tracks=[(MED_TRACK, -8, 7.0)],
         sub="Panther Maybach idle into its slow drive (+3 st, smaller Maybach); medium tracks"),
    dict(kind="A", src=B.IKV, start=15.20, semi=2.0, len=2.4, tracks=[(MED_TRACK, -6, 3.0)],
         sub="Real IKV 103 pull-away (+2 st, heavier than the +4 st wheeled ones); medium tracks"),
    dict(kind="A", src=B.IKV, start=71.40, semi=2.5, len=2.4, tracks=[(HEAVY_TRACK, -6, 6.0, 3.0)],
         sub="Real IKV 103 pull-away (+2.5 st); heavy tracks pitched up"),
    dict(kind="B", idle=(TD + "TankEngine/S_Light_TankEngine_Idle.wav", 3.0),
         drive=(TD + "Combined_Driving/S_SmallTankEngineTrackLowRev.wav", 2.0), semi=-1.5, glide=1.25, delay=0.08,
         rise=0.5, thump=0.8, len=2.4, tracks=[(HEAVY_TRACK, -7, 8.0, 2.0)],
         sub="Your picked light engine, a bit lower (-1.5 st) into its low rev; heavy tracks pitched up"),
]
PICKED = [("round2", "S_Engine_GerLight_01"), ("round2", "S_Engine_GerLight_02"), ("round3", "S_Engine_GerLight_R3_07")]


def make_b(v, seed):
    """es_round2.make_b with the drive loop at the same pitch as the idle loop, and a gentler settle."""
    idle = B.pitch(B.load(*v["idle"], 6.5), v["semi"])
    drive = B.pitch(B.load(*v["drive"], 8.0), v["semi"])
    n = int((v["len"] + 0.3) * B.SR)
    t = np.arange(n) / B.SR
    d, r = v["delay"], v["rise"]
    up = np.clip((t - d) / r, 0, 1)
    up = up * up * (3 - 2 * up)
    settle = np.exp(-np.clip(t - (d + r + 0.05), 0, None) / 0.5)
    a = B.varispeed(idle, 1 + (v["glide"] - 1) * up)
    b = B.varispeed(drive, 1 + 0.07 * settle * (t > d + r * 0.8))
    m = min(len(a), len(b), n)
    a, b, t, up = a[:m], b[:m], t[:m], up[:m]
    xf = np.clip((t - (d + r * 0.6)) / 0.45, 0, 1)
    a *= 10 ** ((B.rms_db(b) - B.rms_db(a)) / 20) * 0.8
    x = a * np.cos(xf * np.pi / 2) + b * np.sin(xf * np.pi / 2)
    x *= 10 ** ((-5 + 7 * up - 2 * np.clip((t - (d + r + 0.15)) / 0.8, 0, 1)) / 20)
    rng = np.random.default_rng(seed)
    burst = B.lp(B.hp(rng.standard_normal(m), 45), 260, 4)
    burst *= np.exp(-np.clip(t - d, 0, None) / 0.09) * (t > d)
    burst *= 10 ** ((B.rms_db(x[:int(0.6 * B.SR)]) - B.rms_db(burst[int(d * B.SR):int((d + 0.2) * B.SR)])) / 20) * v["thump"]
    return x + burst


def main():
    for sub in ("new", "picked"):
        os.makedirs(os.path.join(OUT, sub), exist_ok=True)
    cue = {c["id"]: c for c in B.CUES}["GasMedium3"]
    tgt = float(np.mean([B.loud_db(B.trim_lead(B.load(B.GAS + o + ".wav"))[:int(1.2 * B.SR)]) for o in cue["orig"]]))
    news = []
    for i, v in enumerate(VARIANTS, 1):
        if v["kind"] == "A":
            x = B.version_a({"len": v["len"], "A": dict(src=v["src"], start=v["start"], semi=v["semi"], track=None)})
            start_at = 0.35
        else:
            x = make_b(v, 700 + i)
            start_at = v["delay"] + v["rise"] * 0.6
        x = R3.add_tracks(x, v["tracks"], start_at)
        y = B.finish(x, v["len"], tgt)
        name = "S_Engine_GerLight_R4_%02d" % i
        path = os.path.join(OUT, "new", name + ".wav")
        sf.write(path, y, B.SR, subtype="PCM_16")
        news.append({"name": name, "path": path, "dur": round(len(y) / B.SR, 2), "sub": v["sub"],
                     "onset_ms": round(B.onset_ms(y), 1), "loud_db": round(B.loud_db(y[:int(1.2 * B.SR)]), 1),
                     "peak_db": round(20 * np.log10(np.max(np.abs(y))), 1), "low": round(R2.low_share(y), 3)})
    picks = []
    for rnd, p in PICKED:
        dst = os.path.join(OUT, "picked", p + ".wav")
        shutil.copy(os.path.join(B.OUT, rnd, "new", p + ".wav"), dst)
        picks.append({"name": p, "path": dst, "dur": round(sf.info(dst).duration, 2)})
    report = [{"id": "GerLight", "label": "German light tanks: heavier engines + tracks",
               "recipe": "Different engines and tracks, a bit heavier; loops pitched together so the engine stays natural",
               "picked": picks, "new": news}]
    json.dump(report, open(os.path.join(OUT, "report.json"), "w"), indent=1)
    for n in news:
        print("   %s %.2fs onset %.1fms loud %.1f peak %.1f low %.3f" % (
            n["name"], n["dur"], n["onset_ms"], n["loud_db"], n["peak_db"], n["low"]))
    # reuse the round-3 page writer with its own output folder and storage key
    R3.OUT = OUT
    import es_page as P
    P.JS = P.JS.replace("esPicks", "esPicksR4")
    R3.write_page(report)
    page = os.path.join(OUT, "index.html")
    s = open(page, encoding="utf-8").read()
    s = s.replace("esPicksR3R4", "esPicksR4").replace(
        "JSON.parse(localStorage.getItem('esPicksR4')||'[]')", "JSON.parse(localStorage.getItem('esPicksR4')||JSON.stringify(PRE))").replace("Engine move-start sounds: round 3", "Engine move-start sounds: round 4")
    s = s.replace("German medium, Soviet armoured cars and Soviet medium are done (round 2 picks kept). Here: "
                  "more German armoured-car and German light-tank options next to your earlier picks, and a new Soviet "
                  "light-tank set.", "Everything else is picked. Last round for the German light tanks: 8 heavier "
                  "options with different engines and tracks, next to your 3 picks so far.")
    open(page, "w", encoding="utf-8").write(s)


if __name__ == "__main__":
    main()
