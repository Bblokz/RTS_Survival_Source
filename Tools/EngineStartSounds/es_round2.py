"""Round 2 (owner picks 2026-12-21): 8 variants per group, heavies unchanged.

Groups and recipes (owner's words in quotes):
  GerWheeled   "A. IKV 103 pull-away pitched up 4 semitones + light track clatter", NOT too much bass
  GerLight     "B. Light tank idle loop gliding into the small-tank mid-rev drive loop"
  GerMedium    "B. Medium idle loop gliding into the medium driving loop"
  SovWheeled   "A. Unimog truck: idle, throttle stab, rev", NOT too much bass
  SovLight     "B. Unimog idle gliding into its 2400 rpm exhaust"
  SovMedium    "B. Soviet diesel idle loop (pitched up a little) gliding into its low-rev loop"

Variants differ in source moment / loop offsets, pitch, glide height, throttle timing, thump and track level.
Output: Saved/EngineStartSounds/round2/{orig,new}/*.wav + index.html.  Run: python es_round2.py
"""
import base64, html, json, os, subprocess
import numpy as np
import soundfile as sf
import es_build as B

OUT = os.path.join(B.OUT, "round2")
LIGHT_TRACK = B.TD + "TankTrack/S_TankTracks_Light_Slow.wav"

# (start s, semitones, track rel dB, length s)
GER_WHEELED = [(0.30, 4.0, -10, 2.2), (14.90, 4.5, -11, 2.2), (20.20, 3.5, -9, 2.3), (35.70, 4.0, -12, 2.1),
               (46.50, 4.2, -10, 2.2), (58.30, 3.8, -9, 2.3), (74.80, 4.5, -11, 2.0), (101.70, 4.0, -10, 2.2)]
# (start s, semitones, length s)
SOV_WHEELED = [(13.90, 0.0, 2.2), (14.10, 1.5, 2.1), (14.30, -0.8, 2.3), (36.90, 0.0, 2.2),
               (37.10, 1.5, 2.1), (37.30, 0.7, 2.2), (14.00, 2.5, 2.0), (37.00, -1.5, 2.3)]


def b_params(base_idle, base_drive, semi_base, glide_base, lengths, drive_step=0.7):
    """8 own-loop variants: offsets walk through the loops, glide / timing / thump / pitch vary."""
    out = []
    glides = [0.00, 0.06, -0.05, 0.10, 0.03, -0.08, 0.13, 0.08]
    delays = [0.08, 0.05, 0.12, 0.07, 0.15, 0.06, 0.10, 0.04]
    rises = [0.45, 0.35, 0.55, 0.40, 0.60, 0.30, 0.50, 0.38]
    thumps = [0.6, 0.4, 0.8, 0.3, 0.7, 0.5, 0.9, 0.2]
    semis = [0.0, 0.5, -0.5, 1.0, 0.0, -1.0, 0.7, 0.3]
    for i in range(8):
        out.append(dict(idle=(base_idle[0], base_idle[1] + 0.9 * i), drive=(base_drive[0], base_drive[1] + drive_step * i),
                        glide=glide_base + glides[i], thump=thumps[i], delay=delays[i], rise=rises[i],
                        semi=semi_base + semis[i], len=lengths[i % len(lengths)]))
    return out


GROUPS = [
    dict(id="GerWheeled", label="German armoured cars + trucks", method="A. Real pull-away",
         recipe="IKV 103 pull-away pitched up ~4 semitones + light track clatter, bass cut",
         target_from="LightGas", orig_cue="Gas/S_LightGas", lowcut=170,
         variants=[dict(kind="A", src=B.IKV, start=s, semi=p, track=(LIGHT_TRACK, t), len=l) for s, p, t, l in GER_WHEELED]),
    dict(id="GerLight", label="German light tanks", method="B. Own-loop rev",
         recipe="Light tank idle loop gliding into the small-tank mid-rev drive loop",
         target_from="GasMedium3", orig_cue="Gas/S_GasMedium3", lowcut=35,
         variants=[dict(kind="B", **p) for p in b_params(
             (B.TD + "TankEngine/S_Light_TankEngine_Idle.wav", 0.5),
             (B.TD + "Combined_Driving/S_SmallTankEngineTrackMidRev.wav", 1.0), 0.0, 1.3, [2.3, 2.2, 2.4])]),
    dict(id="GerMedium", label="German medium tanks", method="B. Own-loop rev",
         recipe="Medium idle loop gliding into the medium driving loop",
         target_from="MediumGas2", orig_cue="Gas/S_MediumGas2", lowcut=35,
         variants=[dict(kind="B", **p) for p in b_params(
             (B.TD + "TankEngine/MediumTank/MediumIdle.wav", 1.0),
             (B.TD + "Combined_Driving/Medium/S_Medium_Tank_Driving_Medium.wav", 2.0), 0.0, 1.25, [2.6, 2.5, 2.7])]),
    dict(id="SovWheeled", label="Soviet armoured cars + trucks", method="A. Real pull-away",
         recipe="Unimog truck: idle, throttle stab, rev, bass cut",
         target_from="LightGas", orig_cue="Gas/S_LightGas", lowcut=110, lowcut_order=2,
         variants=[dict(kind="A", src=B.UNI_REV, start=s, semi=p, track=None, len=l) for s, p, l in SOV_WHEELED]),
    dict(id="SovLight", label="Soviet light tanks", method="B. Own-loop rev",
         recipe="Unimog idle gliding into its 2400 rpm exhaust",
         target_from="LightGas", orig_cue="Gas/S_LightGas", lowcut=35,
         variants=[dict(kind="B", **p) for p in b_params(
             (B.UNI_REV, 4.0), (B.UNI_STEADY, 0.1), 0.0, 1.35, [2.2, 2.3, 2.1], drive_step=0.12)]),
    dict(id="SovMedium", label="Soviet medium tanks", method="B. Own-loop rev",
         recipe="Soviet diesel idle loop (pitched up a little) gliding into its low-rev loop",
         target_from="SovietMediumGas", orig_cue="Gas/Soviet/S_MediumGas", lowcut=35,
         variants=[dict(kind="B", **p) for p in b_params(
             (B.TD + "RusHeavy/S_Engine_RusHeavyIdle.wav", 0.5),
             (B.TD + "RusHeavy/S_Engine_RusHeavyLowRev.wav", 0.5), 2.0, 1.3, [2.6, 2.5, 2.7])]),
]


def make_a(v):
    c = {"len": v["len"], "A": dict(src=v["src"], start=v["start"], semi=v["semi"], track=v["track"])}
    return B.version_a(c)


def make_b(v, seed):
    """Same build as es_build.version_b, with the throttle delay / rise time exposed."""
    idle = B.pitch(B.load(*v["idle"], 6.5), v["semi"])
    drive = B.pitch(B.load(*v["drive"], 8.0), v["semi"] * 0.5)
    n = int((v["len"] + 0.3) * B.SR)
    t = np.arange(n) / B.SR
    d, r = v["delay"], v["rise"]
    up = np.clip((t - d) / r, 0, 1)
    up = up * up * (3 - 2 * up)
    settle = np.exp(-np.clip(t - (d + r + 0.05), 0, None) / 0.5)
    a = B.varispeed(idle, 1 + (v["glide"] - 1) * up)
    b = B.varispeed(drive, 1 + 0.12 * settle * (t > d + r * 0.8))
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


def low_share(x):
    S = np.abs(np.fft.rfft(x))
    f = np.fft.rfftfreq(len(x), 1 / B.SR)
    return float(S[f < 150].sum() / S.sum())


def data_uri(path):
    mp3 = path[:-4] + ".mp3"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", path, "-b:a", "192k", mp3], check=True)
    data = base64.b64encode(open(mp3, "rb").read()).decode()
    os.remove(mp3)
    return "data:audio/mpeg;base64," + data


def main():
    r1 = {c["id"]: c for c in B.CUES}
    for sub in ("orig", "new"):
        os.makedirs(os.path.join(OUT, sub), exist_ok=True)
    report = []
    for g in GROUPS:
        cue = r1[g["target_from"]]
        origs, levels, lows = [], [], []
        for o in cue["orig"]:
            x = B.load(B.GAS + o + ".wav")
            name = o.split("/")[-1]
            path = os.path.join(OUT, "orig", name + ".wav")
            sf.write(path, x, B.SR, subtype="PCM_16")
            origs.append({"name": name, "path": path, "dur": round(len(x) / B.SR, 2)})
            levels.append(B.loud_db(B.trim_lead(x)[:int(1.2 * B.SR)]))
            lows.append(low_share(x))
        target = float(np.mean(levels))
        news = []
        for i, v in enumerate(g["variants"], 1):
            x = make_a(v) if v["kind"] == "A" else make_b(v, 100 * i + len(g["id"]))
            assert len(x) > (v["len"] + 0.2) * B.SR, (g["id"], i, len(x) / B.SR)
            if g["lowcut"] > 40:
                x = B.hp(x, g["lowcut"], g.get("lowcut_order", 4))
            y = B.finish(np.array(x, dtype=np.float64), v["len"], target)
            name = "S_Engine_%s_%02d" % (g["id"], i)
            path = os.path.join(OUT, "new", name + ".wav")
            sf.write(path, y, B.SR, subtype="PCM_16")
            if v["kind"] == "A":
                sub = "source %.1f s, %+.1f st" % (v["start"], v["semi"])
            else:
                sub = "glide x%.2f, throttle at %.2f s over %.2f s, thump %.1f, %+.1f st" % (
                    v["glide"], v["delay"], v["rise"], v["thump"], v["semi"])
            news.append({"name": name, "path": path, "dur": round(len(y) / B.SR, 2), "sub": sub,
                         "onset_ms": round(B.onset_ms(y), 1), "loud_db": round(B.loud_db(y[:int(1.2 * B.SR)]), 1),
                         "peak_db": round(20 * np.log10(np.max(np.abs(y))), 1), "low": round(low_share(y), 3)})
        report.append({"id": g["id"], "label": g["label"], "method": g["method"], "recipe": g["recipe"],
                       "orig_cue": g["orig_cue"], "target_db": round(target, 1),
                       "orig_low": round(float(np.mean(lows)), 3), "orig": origs, "new": news})
    json.dump(report, open(os.path.join(OUT, "report.json"), "w"), indent=1)
    for r in report:
        print(r["id"], "target", r["target_db"], "orig low", r["orig_low"])
        for n in r["new"]:
            print("   %s %.2fs onset %.1fms loud %.1f peak %.1f low %.3f" % (
                n["name"], n["dur"], n["onset_ms"], n["loud_db"], n["peak_db"], n["low"]))
    write_page(report)


def write_page(report):
    import es_page as P
    css = P.CSS + ".row{grid-template-columns:28px 300px 1fr 64px}.selbtns{margin-left:auto;display:flex;gap:8px}"
    js = P.JS + ("function selAll(s,on){document.querySelectorAll('#'+s+' .news input').forEach(i=>i.checked=on);upd()}")
    js = js.replace("esPicks", "esPicksR2")

    def row(gid, kind, name, uri, title, sub, dur):
        tag = '<span class="tag old">in game</span>' if kind == "old" else '<span class="tag new">new</span>'
        return ('<div class="row %s"><input type="checkbox" id="%s__%s" value="%s" title="Pick">'
                '<div class="name">%s%s<small>%s</small></div><div><button class="play" onclick="play(this)">&#9654;'
                '<span class="bar"><i></i></span></button><audio preload="auto" src="%s"></audio></div>'
                '<div class="dur">%.1f s</div></div>' % (kind, gid, name, html.escape(name), tag, html.escape(title),
                                                       html.escape(sub), uri, dur))
    parts = []
    for r in report:
        gid = r["id"]
        olds = "".join(row(gid, "old", o["name"], data_uri(o["path"]), o["name"], "current wave in " + r["orig_cue"],
                           o["dur"]) for o in r["orig"])
        news = "".join(row(gid, "new", n["name"], data_uri(n["path"]), n["name"], n["sub"], n["dur"]) for n in r["new"])
        parts.append(
            '<section id="s_%s" data-cue="%s"><h2>%s</h2><div class="cue">%s: %s</div>'
            '<div class="ab"><button onclick="playAll(\'s_%s\',\'.news\')">&#9654; Play all 8 new</button>'
            '<button onclick="playAll(\'s_%s\',\'.olds\')">&#9654; Play current</button>'
            '<span class="selbtns"><button onclick="selAll(\'s_%s\',true)">Select all new</button>'
            '<button onclick="selAll(\'s_%s\',false)">Clear new</button></span></div>'
            '<div class="group">New versions: tick every one you want</div><div class="news">%s</div>'
            '<details><summary class="group" style="cursor:pointer">Current in-game sounds for comparison (%s)</summary>'
            '<div class="olds">%s</div></details></section>'
            % (gid, html.escape(r["label"]), html.escape(r["label"]), html.escape(r["method"]), html.escape(r["recipe"]),
               gid, gid, gid, gid, news, html.escape(r["orig_cue"]), olds))
    doc = ("<!DOCTYPE html><html lang=en><head><meta charset=utf-8><title>Engine move-start sounds: round 2</title>"
           "<meta name=viewport content='width=device-width,initial-scale=1'><style>%s</style></head><body><main>"
           "<h1>Engine move-start sounds: round 2</h1>"
           "<p class=lede>Eight variants per group, built from the method you picked. Tick every variant you want in "
           "the game; each group becomes its own cue that picks between your ticks at random. Heavy tanks keep their "
           "current sounds. When done, press Copy picks and paste the summary back.</p>"
           "<div class=legend><span>Wheeled groups have the bass cut (German at 170 Hz, Soviet at 110 Hz) as asked.</span>"
           "<label class=vol>Volume <input id=vol type=range min=0 max=1 step=0.05 value=0.8></label></div>"
           "%s</main><div id=picks><div class=in><textarea id=out readonly></textarea>"
           "<button onclick='copyPicks()'>Copy picks</button></div></div><script>%s</script></body></html>"
           % (css, "".join(parts), js))
    path = os.path.join(OUT, "index.html")
    open(path, "w", encoding="utf-8").write(doc)
    print(path)


if __name__ == "__main__":
    main()
