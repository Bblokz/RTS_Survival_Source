"""Infantry veterancy camo tool: puts the PepelZvezda camo (pepelzvezda.py) on a squad unit's suit from a spec.

One spec per suit texture (specs/<Suit>.json): the meshes that sample it (parts), the stock texture, the design
values, the stock materials that switch at the camo level and the meshes they switch on, the squads to test.

Steps (each writes under Saved/InfantryVetCamo; Unreal runs are headless and wait while a quiet SP baseline runs):
  python infcamo.py inventory <Suit...>   Unreal: meshes (OBJ), slot materials, base colour textures, every
                                          Blueprint using the suit's meshes/materials -> inventory/<tag>.json
  python infcamo.py bake <Suit...>        twcamo bake of each part (or a copy of another part's bake)
  python infcamo.py paint <Suit...>       paint + preview sheet -> <Suit>/<Suit>_PepelZvezda.png, previews/<Suit>.jpg
  python infcamo.py import <Suit...> [--final]
                                          Unreal: texture + material copy with the base colour swapped, and a test
                                          data asset with these suits' entries (prototype folder unless --final)
  python infcamo.py vct <Suit...> [--live]
                                          game: VeterancyCamoTest on the spec's squads (test DA, or the live DA)
  python infcamo.py capture <Suit...> [--live]
                                          game: portrait capture of the spec's squad units, stock and veteran, and a
                                          sheet -> Saved/InfantryVetCamo/sheets/<tag>.jpg
  python infcamo.py live <Suit...> --handoff-done
                                          Unreal: merge the suits' entries into the live DA_VeterancyCamo (adds mesh
                                          keys to an existing entry, never drops one) under the shared asset lock;
                                          only after the camo sessions said "go" (see README.md)
  python infcamo.py regress               the live Mosin and hazmat textures repainted from their bakes, compared
"""
import json
import os
import subprocess
import sys
import time

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import camolib as lib  # noqa: E402

tw = lib.twcamo
PROJECT = lib.PROJECT
WORK = lib.WORK
UPROJECT = PROJECT + "/RTS_Survival.uproject"
ENGINE = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/"
LIVE_DA = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo/DA_VeterancyCamo"
PROTO = "/Game/RTS_Survival/_Prototypes/InfVetCamo"
LOCK = PROJECT + "/Saved/AgentLocks/fieldkit_shared_assets.lockdir"
TEST_MAP = "/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall"
CAPTURE_MAP = "/Game/RTS_Survival/Maps/AA_StartGameTutorial/RTS_GameStartTutorial"
INV = WORK + "/inventory"


def spec(name):
    return json.load(open(os.path.join(HERE, "specs", name + ".json")))


# --- Unreal processes ------------------------------------------------------------------------------------------------------
def unreal_processes():
    ps = ("Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | "
          "ForEach-Object { $_.ProcessId.ToString() + ' ' + $_.CommandLine }")
    out = subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True, text=True).stdout
    return [line for line in out.splitlines() if line.strip()]


def wait_for_quiet_baseline():
    """Another session's quiet SP baseline must run alone: wait until none runs."""
    while True:
        quiet = [p for p in unreal_processes() if "-RTSSpBaseline" in p and "quiet" in p.lower()]
        if not quiet:
            return
        print("waiting: a quiet SP baseline is running", flush=True)
        time.sleep(60)


def wait_for_no_unreal(seconds=20):
    """For the live DA save: any running game holds the DA file open, so wait for a gap with no Unreal process."""
    clear = 0
    while clear < seconds:
        clear = clear + 5 if not unreal_processes() else 0
        time.sleep(5)


def run_python(script, args, log):
    wait_for_quiet_baseline()
    cmd = [ENGINE + "UnrealEditor-Cmd.exe", UPROJECT, "-run=pythonscript",
           "-script=%s %s" % (os.path.join(HERE, script).replace("\\", "/"), " ".join(args)),
           "-unattended", "-nullrhi", "-nosplash", "-nop4", "-DisablePlugins=Fab,BpGeneratorUltimate", "-abslog=" + log]
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=1800)


def run_game(map_path, args, log, editor="UnrealEditor.exe"):
    wait_for_quiet_baseline()
    cmd = [ENGINE + editor, UPROJECT, map_path, "-game", "-unattended", "-nop4", "-nosound", "-RenderOffscreen",
           "-windowed", "-ResX=1280", "-ResY=720", "-DisablePlugins=Fab", "-benchmark", "-fps=30"] + args + \
          ["-abslog=" + log]
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=1800)


# --- steps -----------------------------------------------------------------------------------------------------------------
def inventory(names, tag="inventory"):
    os.makedirs(INV, exist_ok=True)
    units, users_of = {}, []
    for n in names:
        s = spec(n)
        units.update(s.get("units", {}))
        users_of += s.get("users_of", [])
    request = {"out": INV, "units": units, "users_of": users_of}
    path = INV + "/request_%s.json" % tag
    json.dump(request, open(path, "w"), indent=1)
    run_python("ue_inventory.py", ["--request=" + path], INV + "/%s.log" % tag)
    os.replace(INV + "/inventory.json", INV + "/%s.json" % tag)
    report = json.load(open(INV + "/%s.json" % tag))
    if report.get("error"):
        raise SystemExit(report["error"])
    print_inventory(report)
    return report


def print_inventory(report):
    for unit, v in sorted(report["units"].items()):
        for comp in v["components"]:
            if "SkeletalMesh" in comp["mesh"] or "/SK_" in comp["mesh"]:
                print("%-34s %-26s %s" % (unit, comp["mesh"].split(".")[-1],
                                          [s.split(".")[-1] if s else None for s in comp["slots"]]))
    for path, e in sorted(report["materials"].items()):
        print("  material %-40s base %s (%s) %s" % (path.split(".")[-1], (e["base_colour"] or "-").split(".")[-1],
                                                    e.get("base_param"), e.get("base_size")))


def setup_part(part, mesh, slots, texture_png, bake_from=None):
    folder = tw.folder(part)
    os.makedirs(folder, exist_ok=True)
    cfg = {"mesh_obj": INV + "/meshes/%s.obj" % mesh, "camo_slots": slots, "texture_png": texture_png,
           "uv_region": [0, 0, 1, 1], "uv_scale": [1, 1], "material": part, "mesh": mesh, "siblings": []}
    json.dump(cfg, open(os.path.join(folder, "weapon.json"), "w"), indent=1)
    if bake_from:
        import shutil
        for f in ("maps.npz", "tris.npz", "other.npz"):
            src = os.path.join(tw.folder(bake_from), f)
            if os.path.exists(src):
                shutil.copy(src, os.path.join(folder, f))
        print(part, "bake copied from", bake_from)
        return
    tw.prepare(part)
    path = os.path.join(folder, "tris.npz")
    tris = dict(np.load(path))
    cen = tris["positions"].mean(1)
    # the dumped normals can point inwards: per height slice, outward = away from the slice's centre
    out = []
    zr = np.round(cen[:, 2], 1)
    for z in np.unique(zr):
        s = zr == z
        mid = np.median(cen[s], 0)
        out.append(((cen[s] - mid)[:, :2] * tris["normals"][s][:, :2]).sum(1) > 0)
    frac = float(np.concatenate(out).mean())
    if frac < 0.5:
        tris["normals"] = -tris["normals"]
        np.savez_compressed(path, **tris)
    P = tris["positions"].reshape(-1, 3)
    print(part, "outward %.2f%s" % (frac, " -> flipped" if frac < 0.5 else ""), "bbox", P.min(0).round(2),
          P.max(0).round(2))
    tw.bake(part)


def texture_path(s):
    return INV + "/textures/" + s["texture_png"]


def bake(names):
    for n in names:
        s = spec(n)
        for p in s["parts"]:
            tex = INV + "/textures/" + p["texture_png"] if p.get("texture_png") else texture_path(s)
            setup_part(p["part"], p["mesh"], p.get("slots", [0]), tex, p.get("bake_from"))


def paint(names):
    import pepelzvezda as pz
    out = {}
    for n in names:
        s = spec(n)
        # parts baked from another part still read this suit's texture
        for p in s["parts"]:
            cfg_path = os.path.join(tw.folder(p["part"]), "weapon.json")
            cfg = json.load(open(cfg_path))
            if cfg["texture_png"] != texture_path(s):
                cfg["texture_png"] = texture_path(s)
                json.dump(cfg, open(cfg_path, "w"), indent=1)
        if s["design"].get("mode") == "tiles":
            out[n] = pz.paint_tiles(s["suit"], texture_path(s), s["design"])
        else:
            out[n] = pz.paint_suit(s["suit"], [p["part"] for p in s["parts"] if not p.get("preview_only")],
                                   s["design"])
        print(n, "->", out[n])
        preview(n, out[n])
    return out


def preview(name, png):
    s = spec(name)
    views = [(70, -62), (-90, -8), (90, -8)]
    # rows: each part alone, or (preview_together) all parts in one render, each with its own texture
    together = s.get("preview_together", False)
    rows = [[p for p in s["parts"]]] if together else [[p] for p in s["parts"] if not p.get("preview_only")]
    sheet = Image.new("RGB", (len(views) * 420 * 2 + 140, len(rows) * 420), (60, 60, 60))

    def textures(row, camo_too):
        out = []
        for p in row:
            if p.get("texture_png"):
                stock_png = INV + "/textures/" + p["texture_png"]
                camo_png = p.get("camo_png", stock_png)
            else:
                stock_png, camo_png = texture_path(s), png
            out.append(tw.load_texture(camo_png if camo_too else stock_png))
        return out
    for i, row in enumerate(rows):
        r = tw.Renderer([p["part"] for p in row])
        sets = (textures(row, False), textures(row, True))
        part = "+".join(p["part"] for p in row)
        for j, (y, p) in enumerate(views):
            for k, tex in enumerate(sets):
                im = r.render(tex, yaw_deg=y, pitch_deg=p, size=420)
                sheet.paste(im, ((k * len(views) + j) * 420, i * 420))
                if j == 0 and k == 1:
                    t = im.resize((52, 52), Image.LANCZOS).resize((130, 130), Image.NEAREST)
                    sheet.paste(t, (len(views) * 840 + 5, i * 420 + 140))
        ImageDraw.Draw(sheet).text((8, i * 420 + 8), "%s  stock | PepelZvezda" % part, fill=(255, 255, 255))
    os.makedirs(WORK + "/previews", exist_ok=True)
    path = WORK + "/previews/%s.jpg" % name
    sheet.save(path, quality=85)
    print("preview", path)


def import_job(names, final):
    report = None
    suits, reuse = [], []
    for n in names:
        s = spec(n)
        imp = s["import"]
        # stock materials on meshes that share another suit's UVs: point them at that camo (merged as mesh keys)
        reuse += imp.get("reuse", [])
        if not imp.get("entries"):
            continue
        suits.append({"suit": s["suit"], "png": WORK + "/%s/%s_PepelZvezda.png" % (s["suit"], s["suit"]),
                      "dest": imp["final_folder"] if final else PROTO,
                      "texture": "T_SovInfVet_%s_PepelZvezda" % s["suit"],
                      "material": ("MI_" if imp.get("instance", True) else "M_") + "SovInfVet_%s_PepelZvezda" % s["suit"],
                      "template": imp["template"], "base_param": imp.get("base_param"),
                      "base_texture": imp["base_texture"], "entries": imp["entries"]})
    tag = "final" if final else "proto"
    job = {"report": WORK + "/import_%s.json" % tag, "da": PROTO + "/DA_InfVet_" + "_".join(names)[:60],
           "suits": suits, "reuse": reuse}
    return job, report


def do_import(names, final=False):
    job, _ = import_job(names, final)
    path = WORK + "/import_job.json"
    json.dump(job, open(path, "w"), indent=1)
    run_python("ue_import.py", ["--job=" + path], WORK + "/import.log")
    result = json.load(open(job["report"]))
    print(json.dumps({k: result[k] for k in ("errors", "suits", "da_entries")}, indent=1))
    return job, result


def squads(names):
    out = []
    for n in names:
        for q in spec(n).get("squads", []):
            if q not in out:
                out.append(q)
    return out


def vct(names, live=False, extra_squads=()):
    job, _ = import_job(names, False)
    classes = ";".join("%s.%s_C" % (q, q.rsplit("/", 1)[1]) for q in list(squads(names)) + list(extra_squads))
    args = ["-VeterancyCamoTest", "-VCTAt=16796,-15808", "-VCTUnits=" + classes]
    if not live:
        args.append("-ini:Game:[/Script/RTS_Survival.VeterancyFXSettings]:M_VeterancyCamoData=%s.%s" %
                    (job["da"], job["da"].rsplit("/", 1)[1]))
    log = WORK + "/vct_%s.log" % ("live" if live else "test")
    run_game(TEST_MAP, args, log)
    lines = [l.split("RTS_VCT ", 1)[1] for l in open(log, encoding="utf-8", errors="replace") if "RTS_VCT " in l]
    for line in lines:
        if "check=FAIL" in line or "RESULT" in line or "started" in line:
            print(line.rstrip())
    return lines


def capture(names, live=False):
    job, _ = import_job(names, False)
    units = []
    for n in names:
        for label, path in spec(n).get("capture", {}).items():
            units.append((label, "%s.%s_C" % (path, path.rsplit("/", 1)[1])))
    tag = "_".join(names)[:60] + ("_live" if live else "")
    out = WORK + "/captures/" + tag
    os.makedirs(out, exist_ok=True)
    rows = ["Warmup=%s" % units[0][1]]
    for label, cls in units:
        rows += ["%s_stock=%s|Veterancy=0" % (label, cls), "%s_vet=%s|Veterancy=2" % (label, cls)]
    listing = out + "/list.txt"
    open(listing, "w").write("\n".join(rows) + "\n")
    args = ["-ExecCmds=r.TextureStreaming 0", "-UnitPortraitSkyFill=3", "-UnitPortraitExposureBias=2.0",
            "-UnitPortraitCapture=" + listing.replace("/", "\\"), "-UnitPortraitDir=" + out, "-UnitPortraitShots=0",
            "-UnitPortraitRtsView", "-UnitPortraitFixedExposure"]
    if not live:
        args.append("-ini:Game:[/Script/RTS_Survival.VeterancyFXSettings]:M_VeterancyCamoData=%s.%s" %
                    (job["da"], job["da"].rsplit("/", 1)[1]))
    run_game(CAPTURE_MAP, args, out + "/capture.log", editor="UnrealEditor-Cmd.exe")
    return sheet(units, out, tag)


def sheet(units, out, tag):
    W = 1536
    box = (int(W * 0.26), int(W * 0.2), int(W * 0.68), int(W * 0.68))
    cw, ch = box[2] - box[0], box[3] - box[1]
    try:
        font = ImageFont.truetype("arialbd.ttf", 30)
    except OSError:
        font = ImageFont.load_default()
    rows = [("stock", "Front", "stock, front"), ("vet", "Front", "vet 3, front"),
            ("vet", "RtsCamera", "vet 3, RTS camera"), ("vet", "RtsCamera", "RTS size")]
    s = Image.new("RGB", (cw * len(units) + 260, ch * len(rows) + 50), (30, 30, 30))
    d = ImageDraw.Draw(s)
    for j, (label, _) in enumerate(units):
        d.text((260 + j * cw + 10, 10), label, fill=(240, 220, 180), font=font)
        for i, (kind, view, row_label) in enumerate(rows):
            name = "%s_%s" % (label, kind)
            path = "%s/%s/%s_%s_idle.png" % (out, name, name, view)
            if not os.path.exists(path):
                continue
            im = Image.open(path).convert("RGB")
            t = im.crop(box) if i < 3 else \
                im.resize((150, 150), Image.LANCZOS).crop((40, 35, 110, 105)).resize((cw, ch), Image.NEAREST)
            s.paste(t, (260 + j * cw, 50 + i * ch))
            if j == 0:
                d.text((10, 50 + i * ch + ch // 2), row_label, fill=(240, 220, 180), font=font)
    s = s.resize((s.width // 2, s.height // 2), Image.LANCZOS)
    os.makedirs(WORK + "/sheets", exist_ok=True)
    path = WORK + "/sheets/%s.jpg" % tag
    s.save(path, quality=88)
    print("sheet", path)
    return path


def live(names):
    job, _ = import_job(names, True)
    path = WORK + "/live_job.json"
    job["live_da"] = LIVE_DA
    job["report"] = WORK + "/live_report.json"
    json.dump(job, open(path, "w"), indent=1)
    os.makedirs(os.path.dirname(LOCK), exist_ok=True)
    wait_for_no_unreal()
    os.mkdir(LOCK)  # fails if another session holds the lock
    try:
        open(LOCK + "/owner", "w").write("InfantryVetCamo live DA merge %s\n" % time.strftime("%H:%M"))
        run_python("ue_live_da.py", ["--job=" + path], WORK + "/live_da.log")
    finally:
        import shutil
        shutil.rmtree(LOCK, ignore_errors=True)
    result = json.load(open(job["report"]))
    print(json.dumps(result, indent=1))
    if not (result.get("saved") and result.get("file_rewritten") and result.get("others_unchanged")):
        raise SystemExit("LIVE DA NOT WRITTEN CORRECTLY: tell the camo sessions, do not send 'DA done'")
    return result


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    cmd, rest = sys.argv[1], [a for a in sys.argv[2:] if not a.startswith("--")]
    flags = {a for a in sys.argv[2:] if a.startswith("--")}
    if cmd == "inventory":
        inventory(rest)
    elif cmd == "bake":
        bake(rest)
    elif cmd == "paint":
        paint(rest)
    elif cmd == "import":
        do_import(rest, final="--final" in flags)
    elif cmd == "vct":
        vct(rest, live="--live" in flags)
    elif cmd == "capture":
        capture(rest, live="--live" in flags)
    elif cmd == "live":
        if "--handoff-done" not in flags:
            raise SystemExit("ask CamosVeterancy and Vet_PitsBunkers first; then pass --handoff-done")
        live(rest)
    elif cmd == "regress":
        subprocess.run([sys.executable, os.path.join(HERE, "regress.py")])
    else:
        raise SystemExit(__doc__)
