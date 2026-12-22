"""Round 3 (owner feedback 2026-12-21).

GerWheeled: more IKV pull-aways like the picks 01 (src 0.3 s) + 04 (src 35.7 s). No double rev / gear change: only
            source moments whose level rises once and whose brightness never drops >7 % (a shift drops it).
GerLight:   more own-loop revs close to picks 01 + 02: small glide (x1.26-1.36), pitch 0..+0.4 st, real-engine feel.
SovLight:   a new set: tank engines (not car-like), tracks prominent and building as the tank gets moving.
Previous picks are re-rendered from round2 into the page, pre-ticked.
Output: Saved/EngineStartSounds/round3/{new,picked}/*.wav + index.html.  Run: python es_round3.py
"""
import html, json, os, shutil
import numpy as np
import soundfile as sf
import es_build as B
import es_round2 as R2

OUT = os.path.join(B.OUT, "round3")
R2NEW = os.path.join(B.OUT, "round2", "new")
TT = B.TD + "TankTrack/"

# GerWheeled: (start s, semitones, track rel dB, track offset s, length s)
GER_WHEELED = [(15.20, 4.0, -10, 3.0, 2.2), (71.40, 4.0, -10, 6.0, 2.2), (63.70, 4.0, -11, 9.0, 2.1),
               (0.35, 3.7, -9, 12.0, 2.3), (0.25, 4.4, -11, 15.0, 2.1), (35.55, 3.7, -10, 18.0, 2.2),
               (35.80, 4.4, -9, 4.5, 2.1), (35.10, 4.0, -12, 7.5, 2.3)]

# GerLight own-loop: (idle offset, drive offset, glide, semi, delay, rise, thump, length)
GER_LIGHT = [(2.3, 2.4, 1.30, 0.0, 0.08, 0.45, 0.5, 2.3), (3.0, 3.1, 1.34, 0.2, 0.06, 0.40, 0.4, 2.2),
             (3.7, 3.8, 1.28, 0.0, 0.10, 0.48, 0.6, 2.4), (4.4, 4.5, 1.32, 0.4, 0.05, 0.36, 0.4, 2.2),
             (5.1, 5.2, 1.36, 0.0, 0.07, 0.42, 0.5, 2.3), (5.8, 5.9, 1.27, 0.3, 0.09, 0.50, 0.6, 2.3),
             (6.5, 6.6, 1.33, 0.1, 0.06, 0.38, 0.3, 2.2), (7.2, 7.3, 1.30, 0.4, 0.08, 0.44, 0.5, 2.4)]

RUS_IDLE, RUS_LOW = B.TD + "RusHeavy/S_Engine_RusHeavyIdle.wav", B.TD + "RusHeavy/S_Engine_RusHeavyLowRev.wav"
TE_IDLE, TE_LOW = B.TD + "TankEngine/S_TankEngine_Idle_1.wav", B.TD + "TankEngine/S_TankEngine_LowRev_2.wav"
LT_IDLE, LT_LOW = B.TD + "TankEngine/S_Light_TankEngine_Idle.wav", B.TD + "Combined_Driving/S_SmallTankEngineTrackLowRev.wav"
# SovLight: engine recipe + track layers (track file, rel dB at full speed, offset)
SOV_LIGHT = [
    dict(kind="B", idle=(RUS_IDLE, 0.5), drive=(RUS_LOW, 0.5), semi=4.0, glide=1.28, delay=0.08, rise=0.45, thump=0.6,
         len=2.5, tracks=[(TT + "S_TankTracks_Light_Slow.wav", -4, 2.0), (TT + "S_TankTracks_Light_Med.wav", -9, 1.0)],
         sub="Soviet diesel idle (+4 st, smaller engine) into its low rev, light tracks"),
    dict(kind="B", idle=(RUS_IDLE, 3.0), drive=(RUS_LOW, 2.5), semi=3.5, glide=1.25, delay=0.06, rise=0.5, thump=0.7,
         len=2.6, tracks=[(TT + "MediumTank/S_Medium_TankTrack_Slow.wav", -5, 1.0, 3.0), (TT + "S_TankTracks_Light_Slow.wav", -9, 6.0)],
         sub="Soviet diesel idle (+3.5 st) into low rev, squeaky track links (medium tracks pitched up)"),
    dict(kind="B", idle=(RUS_IDLE, 6.0), drive=(RUS_LOW, 4.5), semi=4.5, glide=1.3, delay=0.1, rise=0.4, thump=0.5,
         len=2.4, tracks=[(TT + "S_TankTracks_Light_Med.wav", -3, 4.0)],
         sub="Soviet diesel idle (+4.5 st) into low rev, tracks loud"),
    dict(kind="B", idle=(TE_IDLE, 4.0), drive=(TE_LOW, 0.3), semi=1.0, glide=1.25, delay=0.08, rise=0.45, thump=0.6,
         len=2.5, tracks=[(TT + "S_TankTracks_Light_Slow.wav", -4, 9.0)],
         sub="Tank engine idle into low rev, light tracks"),
    dict(kind="B", idle=(TE_IDLE, 20.0), drive=(TE_LOW, 0.8), semi=2.0, glide=1.3, delay=0.05, rise=0.4, thump=0.8,
         len=2.4, tracks=[(TT + "S_TankTracks_Light_Med.wav", -5, 8.0), (TT + "MediumTank/S_Medium_TankTrack_Slow.wav", -10, 4.0, 3.0)],
         sub="Tank engine idle (+2 st) into low rev, clattering tracks + squeaks"),
    dict(kind="B", idle=(LT_IDLE, 3.0), drive=(LT_LOW, 2.0), semi=-1.0, glide=1.25, delay=0.08, rise=0.5, thump=0.6,
         len=2.5, tracks=[(TT + "S_TankTracks_Light_Slow.wav", -6, 12.0)],
         sub="Light tank idle (-1 st) into its tracked low-rev loop, extra tracks"),
    dict(kind="A", src=B.IKV, start=15.20, semi=2.5, len=2.4,
         tracks=[(TT + "S_TankTracks_Light_Slow.wav", -4, 14.0)],
         sub="Real IKV 103 pull-away (+2.5 st), loud light tracks"),
    dict(kind="A", src=B.IKV, start=71.40, semi=2.0, len=2.4,
         tracks=[(TT + "S_TankTracks_Light_Med.wav", -4, 10.0), (TT + "MediumTank/S_Medium_TankTrack_Slow.wav", -10, 6.0, 3.0)],
         sub="Real IKV 103 pull-away (+2 st), tracks + squeaks"),
]


def add_tracks(x, tracks, start_at):
    """Tracks start as the tank moves: fade in from start_at, still building at the end."""
    t = np.arange(len(x)) / B.SR
    out = x.copy()
    ref = B.rms_db(x[int(0.8 * B.SR):int(1.8 * B.SR)])
    for tr in tracks:
        path, rel, off = tr[:3]
        semi = tr[3] if len(tr) > 3 else 0.0
        y = B.pitch(B.load(path, off, len(x) / B.SR * 1.3 + 0.2), semi)[:len(x)]
        y = np.pad(y, (0, len(x) - len(y)))
        y = B.hp(y, 90)
        ramp = np.clip((t - start_at) / 1.1, 0, 1) ** 1.3
        y *= 10 ** ((ref + rel - B.rms_db(y[int(B.SR):int(2 * B.SR)])) / 20)
        out += y * ramp
    return out


def main():
    for sub in ("new", "picked"):
        os.makedirs(os.path.join(OUT, sub), exist_ok=True)
    r1 = {c["id"]: c for c in B.CUES}

    def target_of(cue_id):
        return float(np.mean([B.loud_db(B.trim_lead(B.load(B.GAS + o + ".wav"))[:int(1.2 * B.SR)])
                              for o in r1[cue_id]["orig"]]))

    groups = []
    # GerWheeled
    tgt = target_of("LightGas")
    items = []
    for i, (s, p, rel, toff, ln) in enumerate(GER_WHEELED, 1):
        x = B.version_a({"len": ln, "A": dict(src=B.IKV, start=s, semi=p, track=None)})
        x = add_tracks(x, [(R2.LIGHT_TRACK, rel, toff)], 0.35)
        x = B.hp(x, 170, 4)
        items.append(("S_Engine_GerWheeled_R3_%02d" % i, B.finish(x, ln, tgt), "source %.2f s, %+.1f st, one rev" % (s, p)))
    groups.append(dict(id="GerWheeled", label="German armoured cars + trucks",
                       recipe="IKV 103 pull-away ~+4 st + light track clatter, bass cut; single rev only (no gear change)",
                       picked=["S_Engine_GerWheeled_01", "S_Engine_GerWheeled_04"], items=items))
    # GerLight
    tgt = target_of("GasMedium3")
    items = []
    for i, (io, do, gl, se, de, ri, th, ln) in enumerate(GER_LIGHT, 1):
        v = dict(idle=(B.TD + "TankEngine/S_Light_TankEngine_Idle.wav", io),
                 drive=(B.TD + "Combined_Driving/S_SmallTankEngineTrackMidRev.wav", do),
                 glide=gl, semi=se, delay=de, rise=ri, thump=th, len=ln)
        x = R2.make_b(v, 300 + i)
        items.append(("S_Engine_GerLight_R3_%02d" % i, B.finish(x, ln, tgt),
                      "glide x%.2f, %+.1f st, throttle %.2f s over %.2f s" % (gl, se, de, ri)))
    groups.append(dict(id="GerLight", label="German light tanks",
                       recipe="Light tank idle gliding into the small-tank mid-rev loop; kept close to the real engine "
                              "(small glide, pitch 0 to +0.4 st)",
                       picked=["S_Engine_GerLight_01", "S_Engine_GerLight_02"], items=items))
    # SovLight
    tgt = target_of("LightGas")
    items = []
    for i, v in enumerate(SOV_LIGHT, 1):
        if v["kind"] == "A":
            x = B.version_a({"len": v["len"], "A": dict(src=v["src"], start=v["start"], semi=v["semi"], track=None)})
            start_at = 0.35
        else:
            vb = dict(v)
            x = R2.make_b(vb, 500 + i)
            start_at = v["delay"] + v["rise"] * 0.6
        x = add_tracks(x, v["tracks"], start_at)
        items.append(("S_Engine_SovLight_R3_%02d" % i, B.finish(x, v["len"], tgt), v["sub"]))
    groups.append(dict(id="SovLight", label="Soviet light tanks (new set)",
                       recipe="Tank engines (not car-like) with tracks that build as the tank gets moving",
                       picked=[], items=items))

    report = []
    for g in groups:
        news = []
        for name, y, sub in g["items"]:
            path = os.path.join(OUT, "new", name + ".wav")
            sf.write(path, y, B.SR, subtype="PCM_16")
            news.append({"name": name, "path": path, "dur": round(len(y) / B.SR, 2), "sub": sub,
                         "onset_ms": round(B.onset_ms(y), 1), "loud_db": round(B.loud_db(y[:int(1.2 * B.SR)]), 1),
                         "peak_db": round(20 * np.log10(np.max(np.abs(y))), 1), "low": round(R2.low_share(y), 3)})
        picks = []
        for p in g["picked"]:
            dst = os.path.join(OUT, "picked", p + ".wav")
            shutil.copy(os.path.join(R2NEW, p + ".wav"), dst)
            picks.append({"name": p, "path": dst, "dur": round(sf.info(dst).duration, 2)})
        report.append({"id": g["id"], "label": g["label"], "recipe": g["recipe"], "picked": picks, "new": news})
    json.dump(report, open(os.path.join(OUT, "report.json"), "w"), indent=1)
    for r in report:
        print(r["id"])
        for n in r["new"]:
            print("   %s %.2fs onset %.1fms loud %.1f peak %.1f low %.3f" % (
                n["name"], n["dur"], n["onset_ms"], n["loud_db"], n["peak_db"], n["low"]))
    write_page(report)


def write_page(report):
    import es_page as P
    css = P.CSS + ".row{grid-template-columns:28px 340px 1fr 64px}.selbtns{margin-left:auto;display:flex;gap:8px}"
    js = P.JS.replace("esPicks", "esPicksR3")
    js += "function selAll(s,on){document.querySelectorAll('#'+s+' .news input').forEach(i=>i.checked=on);upd()}"
    # pre-tick the round-2 picks on first visit (before any saved state)
    js = js.replace("try{JSON.parse(localStorage.getItem('esPicksR3')||'[]')",
                    "try{JSON.parse(localStorage.getItem('esPicksR3')||JSON.stringify(PRE))")
    pre = []

    def row(gid, kind, name, uri, sub, dur):
        tag = '<span class="tag old">picked</span>' if kind == "old" else '<span class="tag new">new</span>'
        return ('<div class="row %s"><input type="checkbox" id="%s__%s" value="%s" title="Pick">'
                '<div class="name">%s%s<small>%s</small></div><div><button class="play" onclick="play(this)">&#9654;'
                '<span class="bar"><i></i></span></button><audio preload="auto" src="%s"></audio></div>'
                '<div class="dur">%.1f s</div></div>' % (kind, gid, name, html.escape(name), tag, html.escape(name),
                                                       html.escape(sub), uri, dur))
    parts = []
    for r in report:
        gid = r["id"]
        pk = "".join(row(gid, "old", p["name"], R2.data_uri(p["path"]), "your earlier pick", p["dur"]) for p in r["picked"])
        pre += ["%s__%s" % (gid, p["name"]) for p in r["picked"]]
        nw = "".join(row(gid, "new", n["name"], R2.data_uri(n["path"]), n["sub"], n["dur"]) for n in r["new"])
        picked_block = ('<div class="group">Your earlier picks (still ticked; untick to drop)</div><div class="olds">%s</div>'
                        % pk) if pk else ""
        parts.append(
            '<section id="s_%s" data-cue="%s"><h2>%s</h2><div class="cue">%s</div>'
            '<div class="ab"><button onclick="playAll(\'s_%s\',\'.news\')">&#9654; Play all new</button>%s'
            '<span class="selbtns"><button onclick="selAll(\'s_%s\',true)">Select all new</button>'
            '<button onclick="selAll(\'s_%s\',false)">Clear new</button></span></div>'
            '%s<div class="group">New versions: tick every one you want</div><div class="news">%s</div></section>'
            % (gid, html.escape(r["label"]), html.escape(r["label"]), html.escape(r["recipe"]), gid,
               ('<button onclick="playAll(\'s_%s\',\'.olds\')">&#9654; Play picks</button>' % gid) if pk else "",
               gid, gid, picked_block, nw))
    doc = ("<!DOCTYPE html><html lang=en><head><meta charset=utf-8><title>Engine move-start sounds: round 3</title>"
           "<meta name=viewport content='width=device-width,initial-scale=1'><style>%s</style></head><body><main>"
           "<h1>Engine move-start sounds: round 3</h1>"
           "<p class=lede>German medium, Soviet armoured cars and Soviet medium are done (round 2 picks kept). Here: "
           "more German armoured-car and German light-tank options next to your earlier picks, and a new Soviet "
           "light-tank set. Tick everything you want, then Copy picks.</p>"
           "<div class=legend><label class=vol>Volume <input id=vol type=range min=0 max=1 step=0.05 value=0.8></label></div>"
           "%s</main><div id=picks><div class=in><textarea id=out readonly></textarea>"
           "<button onclick='copyPicks()'>Copy picks</button></div></div><script>const PRE=%s;%s</script></body></html>"
           % (css, "".join(parts), json.dumps(pre), js))
    path = os.path.join(OUT, "index.html")
    open(path, "w", encoding="utf-8").write(doc)
    print(path)


if __name__ == "__main__":
    main()
