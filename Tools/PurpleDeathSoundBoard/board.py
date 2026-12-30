"""python board.py   ->  Saved/PurpleFaction/sounds/PurpleDeathSoundBoard.html : one file with every sound inside.
Every option of a slot, also today's, gets the same loudness, so character is compared and not volume."""
from kit import *
import base64, subprocess, glob, html
import pd_danger
from concurrent.futures import ThreadPoolExecutor, ProcessPoolExecutor
OUT = HOME + "PurpleDeathSoundBoard.html"; TMP = HOME + "mp3/"; LEAD = 0.12; BASE = -19.0
MP3 = sys.argv[sys.argv.index("--kbps") + 1] if "--kbps" in sys.argv else "64"


def level_to(x, target):
    lim = 10 ** (-1 / 20)
    for _ in range(4):
        x = x * 10 ** ((target - pd_danger.loudest(x)) / 20); a = np.abs(x); kn = .55 * lim
        x = np.where(a > kn, np.sign(x) * (kn + (lim - kn) * np.tanh((a - kn) / (lim - kn))), x)
    return x


def encode(job):
    """Made again only when the sound, its level or the bit rate changed."""
    src, dst, target, loop = job
    st = os.stat(src); key = [st.st_mtime_ns, st.st_size, target, loop, MP3]; note = dst + ".json"
    if os.path.exists(dst) and os.path.exists(note):
        old = json.load(open(note))
        if old["key"] == key: return dst, old["sec"], old["wave"]
    x, sr = sf.read(src); x = x if x.ndim == 1 else x.mean(1); assert sr == SR
    x = level_to(x, target); n = len(x); h = 56
    e = np.array([np.abs(c).max() for c in np.array_split(x, h)]); e = np.sqrt(e / (e.max() + 1e-9)); wave = "".join("0123456789"[int(min(9, v * 9.99))] for v in e)
    if loop: m = int(LEAD * 2 * SR); x = np.concatenate([x[-m:], x, x[:m]])               # the player loops inside, so the padding of mp3 does not matter
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "f32le", "-ar", str(SR), "-ac", "1", "-i", "-", "-c:a", "libmp3lame", "-b:a", MP3 + "k", dst], input=x.astype("<f4").tobytes(), check=True)
    json.dump(dict(key=key, sec=round(n / SR, 4), wave=wave), open(note, "w"))
    return dst, round(n / SR, 4), wave


def battle():
    """A quiet bed of battle to judge a sound in: tank, wind, far guns."""
    rng = np.random.default_rng(5); n = 14.0; s = buf(n)
    k.ring_lay(s, k.seamless(k.raw("S_Medium_Tank_Driving_Slow"), n), 0, -13); k.ring_lay(s, k.seamless(k.raw("wind_cold_howling_haunted_loop_01"), n), 0, -22)
    for at in (1.1, 3.0, 4.2, 7.6, 9.9, 12.0): k.ring_lay(s, pd.band(k.pick(rng, "thunder_*")[: 3 * SR] if at in (3.0, 9.9) else k.raw("explosion_deep_low_1"), 40, 900), at, rng.uniform(-9, -4))
    for at in rng.uniform(0, 13, 26): k.ring_lay(s, pd.band(k.pick(rng, "bullet_impact_rock_*"), 300, 2200), at, rng.uniform(-24, -15))
    return s / np.abs(s).max() * .8


def main():
    os.makedirs(TMP, exist_ok=True); meta = {}
    for p in glob.glob(HOME + "meta/dir_[1-4].json"): meta.update(json.load(open(p, encoding="utf8")))
    jobs, where = [], []
    for s, r in catalog.S.items():
        for slot in r["slots"]:
            for f in "TABCDE":
                src = HOME + ("orig/%s.wav" % slot["orig"] if f == "T" else "new/%s/%s_%s.wav" % (s, f, slot["id"]))
                if f == "T" and not slot["orig"]: continue
                if f != "T" and f not in meta.get(s, {}): continue
                if not os.path.exists(src): print("missing", src); continue
                jobs.append((src, TMP + "%s_%s_%s.mp3" % (s, f, slot["id"]), BASE + slot["level"], slot["loop"])); where.append((s, f, slot["id"]))
    if not os.path.exists(HOME + "battle.wav"): sf.write(HOME + "battle.wav", battle(), SR, subtype="PCM_16")
    jobs.append((HOME + "battle.wav", TMP + "battle.mp3", BASE - 8, True)); where.append(("battle", "T", "bed"))
    with ThreadPoolExecutor(8) as ex: done = list(ex.map(encode, jobs))
    audio, info = {}, {}
    for (s, f, i), (dst, sec, wave) in zip(where, done):
        audio.setdefault(s, {})[f + i] = base64.b64encode(open(dst, "rb").read()).decode(); info.setdefault(s, {})[f + i] = [sec, wave]
    rows = [dict(id=s, group=r["group"], title=r["title"], about=r["about"], new=r["new"], chain=r["chain"], slots=[{a: x[a] for a in ("id", "label", "loop", "borrowed", "orig")} for x in r["slots"]],
                 dirs={f: {a: meta[s][f][a] for a in ("name", "line", "made")} for f in "ABCDE" if f in meta.get(s, {})}, info=info.get(s, {})) for s, r in catalog.S.items()]
    page = open(os.path.dirname(os.path.abspath(__file__)) + "/board.html", encoding="utf8").read()
    dump = lambda o: json.dumps(o, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
    page = page.replace("/*ROWS*/", dump(rows)).replace("/*FAM*/", dump(catalog.FAMILIES)).replace("/*BED*/", dump(info["battle"]["Tbed"]))
    page = page.replace("<!--AUDIO-->", "\n".join('<script type="application/json" id="au_%s">%s</script>' % (s, dump(a)) for s, a in audio.items()))
    open(OUT, "w", encoding="utf8").write(page); print(len(jobs), "sounds", round(sum(d[1] for d in done)), "seconds", round(os.path.getsize(OUT) / 1e6, 1), "MB")


if __name__ == "__main__": main()
