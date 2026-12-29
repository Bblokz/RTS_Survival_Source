# Copyright (C) Bas Blokzijl - All rights reserved.
"""Assemble an existing -game run with python -B match_sheet.py gpu|lan|null <run-directory>."""
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
ENGINE = Path("D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64")
FRAMES = (2, 7, 14, 24, 36)
FPS = 20
VARIANTS = "ABC"
SCENES = ("Off_20", "Off_8", *(f"{v}_{s}" for v in VARIANTS for s in ("20", "8", "grass", "snow")), "Slope", "Group")
TIMEOUT = 170


def launch(folder, mode):
    args = [ENGINE / "UnrealEditor-Win64-DebugGame.exe", ROOT / "RTS_Survival.uproject",
            "/Game/RTS_Survival/Maps/UnitTests/UT_RunningGear", "-game", "-unattended", "-nosound",
            "-nop4", "-nosplash", "-NoLiveCoding", "-DisablePlugins=Fab,BpGeneratorUltimate",
            "-RTSMoveStartSmokeTest", "-benchmark", f"-fps={FPS}", "-FixedSeed", "-NoVSync",
            "-dpcvars=t.MaxFPS=0,r.VSync=0,r.ScreenPercentage=100,r.DynamicRes.OperationMode=0",
            f"-SmokeOut={folder.as_posix()}", f"-abslog={(folder / 'game.log').as_posix()}"]
    if mode == "gpu":
        args += ["-RenderOffscreen", "-windowed", "-ResX=1280", "-ResY=720", "-ForceRes"]
    else:
        args += ["-nullrhi"]
    try:
        # The timeout applies only to our child, after the scheduler has acquired the slot.
        return subprocess.run(args, cwd=ROOT, timeout=TIMEOUT, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT).returncode
    except subprocess.TimeoutExpired:
        print(f"FAIL game exceeded {TIMEOUT}s, see {folder / 'game.log'}")
        return 124


def read_log(path):
    return path.read_text(encoding="utf-8-sig", errors="replace") if path.is_file() else ""


def lan(folder, notes):
    # Both processes use Windows' performance counter. Do not shift all subsequent pairings after a lost one-shot.
    pattern = re.compile(r"MOVE_SMOKE_LAN side=(host|guest) id=(\d+) time=([\d.]+) owner=(-?\d+) (not shown|shown)")
    host = pattern.findall(read_log(folder / "host.log"))
    guest = pattern.findall(read_log(folder / "client.log"))
    matches = visible = differences = 0
    notes.append("NullRHI local visibility decisions. Co-op allies share sight. A fresh guest copy can still await its first sample.")
    for _, key, when, owner, shown in host:
        if int(key) <= 1:
            continue
        choices = [(abs(float(t) - float(when)), i) for i, (_, other, t, _, _) in enumerate(guest)
                   if other == key and -0.05 <= float(t) - float(when) < 3.0]
        if not choices:
            continue
        lag, index = min(choices)
        _, _, _, guest_owner, other_shown = guest.pop(index)
        matches += 1
        visible += shown == other_shown == "shown"
        differences += shown != other_shown
        notes.append(f"N:{key} t={when} delay={lag:.3f}s owner={owner}/{guest_owner}  host {shown}  guest {other_shown}")
    notes.append(f"Paired {matches}  both shown {visible}  differing decisions {differences}  "
                 f"unpaired host {len(host)-matches}  unpaired guest {len(guest)}")
    notes.append("Pairing uses the vehicle NetGUID and nearest start time on this PC. Raw lines remain in both logs.")
    # The host orders one enemy tank between the players' tanks and one far out in the fog.
    text = read_log(folder / "host.log")
    enemies = dict(re.findall(r"MOVE_SMOKE_LAN_ENEMY (near|far) id=(\d+)", text))
    seen = {}
    for name, key in enemies.items():
        for side, file in (("host", "host.log"), ("guest", "client.log")):
            answers = [shown for _, other, _, _, shown in pattern.findall(read_log(folder / file)) if other == key]
            seen[name, side] = answers
            notes.append(f"Enemy {name} on the {side}: {answers.count('shown')} shown, {answers.count('not shown')} not shown")
    hidden = all(seen.get(("far", side)) and "shown" not in seen["far", side] for side in ("host", "guest"))
    revealed = all("shown" in seen.get(("near", side), ()) for side in ("host", "guest"))
    notes.append(f"Enemy in the fog hidden on both: {hidden}   enemy in sight shown on both: {revealed}")
    return visible > 0 and hidden and revealed


def performance(log, notes, rendered):
    fields = {}
    for case, values in re.findall(r"MOVE_SMOKE PERF (\w+) (.*)", log):
        fields[case] = {k: float(v) for k, v in re.findall(r"(\w+)=([\d.]+)", values)}
    if not all(name in fields for name in ("Baseline", "Cost")):
        notes.append("FAIL missing 30-vehicle comparison")
        return False
    if not rendered:
        notes.append("NullRHI exercises events, eligibility, placement traces and the budget. Rendering and pool checks are skipped.")
        return True
    off, on = fields["Baseline"], fields["Cost"]
    notes.append("30 orders with B minus the same orders disabled. Frame averages include other game activity.")
    for key in ("orders_ms", "frame_draws", "game_ms", "gpu_ms"):
        if key not in on or key not in off:
            return False
        if key == "gpu_ms" and min(off[key], on[key]) <= 0:
            notes.append("GPU counters unavailable")
            continue
        notes.append(f"{key}  off {off[key]:.4f}  on {on[key]:.4f}  delta {on[key]-off[key]:+.4f}")
    timing = re.search(r"MOVE_SMOKE START_COST Cost peak_ms=([\d.]+) total_ms=([\d.]+) peak_vehicles=(\d+)", log)
    if not timing:
        notes.append("FAIL missing per-frame smoke timing")
        return False
    peak, total, vehicles = timing.groups()
    notes.append(f"Smoke game thread for 30 orders including enqueue and dispatch. Worst frame {peak} ms, "
                 f"total {total} ms, busiest batch {vehicles} vehicles. Frame draws are whole-view RHI calls.")
    if float(peak) >= 0.8:
        notes.append("Above the 0.8 ms target. Check START_COST Cost.")
    return (on.get("systems") == 60 and off.get("systems") == 0 and on.get("samples", 0) > 0
            and 0 < int(vehicles) <= 8 and 0 < float(peak) <= float(total))


def font(size, bold=False):
    from PIL import ImageFont
    face = "segoeuib.ttf" if bold else "segoeui.ttf"
    try:
        return ImageFont.truetype("C:/Windows/Fonts/" + face, size)
    except OSError:
        return ImageFont.load_default()


def path_for(folder, name, frame):
    return folder / f"{name}_{frame:02d}.png"


def sheet(folder, title, rows, output, detail=False):
    from PIL import Image, ImageDraw, ImageOps
    width, height, side, top, gap = 480, 270, 178, 116, 6
    canvas = Image.new("RGB", (side + len(FRAMES)*(width+gap), top + len(rows)*(height+gap) + 52), "#14191e")
    draw = ImageDraw.Draw(canvas)
    ink, sand, pale = "#f4f4ef", "#ebbd74", "#b3c2c7"
    draw.text((20, 12), title, font=font(32, True), fill=ink)
    draw.text((canvas.width-20, 20), "UT_RunningGear     /     50° down     /     20 fps", anchor="ra", font=font(22), fill=pale)
    for col, frame in enumerate(FRAMES):
        x = side + col*(width+gap)
        draw.text((x+width//2, 69), f"{frame/FPS:g} s", anchor="ma", fill=sand, font=font(24, True))
        for row, (name, label, subtitle) in enumerate(rows):
            y = top + row*(height+gap)
            if col == 0:
                draw.text((18, y+94), label, font=font(25, True), fill=ink)
                draw.text((18, y+132), subtitle, font=font(18), fill=sand)
            try:
                with Image.open(path_for(folder, name, frame)) as photo:
                    image = photo.convert("RGB")
                if detail:
                    image = image.crop((240, 150, 1040, 600))
                canvas.paste(ImageOps.fit(image, (width, height), method=Image.Resampling.LANCZOS), (x, y))
            except OSError:
                draw.text((x+32, y+110), "Missing frame", fill="#ff9578", font=font(22))
    draw.text((18, canvas.height-40), "Panzer IV G on left     /     Opel Blitz on right     /     Grass and snow change smoke tint only",
              fill=pale, font=font(19))
    canvas.save(folder / (output + ".jpg"), quality=95, subsampling=0)


def pictures(folder, log, notes):
    from PIL import Image, ImageChops, ImageStat
    valid = True
    count = 0
    for name in SCENES:
        for frame in FRAMES:
            path = path_for(folder, name, frame)
            try:
                with Image.open(path) as image:
                    if image.size != (1280, 720) or max(ImageStat.Stat(image.convert("RGB")).stddev) < 2:
                        raise ValueError(f"blank or wrong resolution {image.size}")
                    count += 1
            except (OSError, ValueError) as error:
                notes.append(f"FAIL {path.name} {error}")
                valid = False
    notes.append(f"Frames {count}/{len(SCENES)*len(FRAMES)}. Grass and snow are test tints on the same sand.")
    for metres in (20, 8):
        rows = [(f"{v}_{metres}", v, f"{metres} m") for v in ("Off", *VARIANTS)]
        sheet(folder, f"Track bite     /     {metres} m", rows, f"compare_{metres}m", detail=metres == 20)
    for variant in VARIANTS:
        rows = [(f"{variant}_20", "Sand", "20 m"), (f"{variant}_grass", "Grass", "Tint only"),
                (f"{variant}_snow", "Snow", "Tint only"), (f"{variant}_8", "Detail", "8 m")]
        sheet(folder, f"Track bite     /     {variant}", rows, f"trial_{variant}", detail=False)
    sheet(folder, "Track bite     /     B", [("Slope", "Slope", "20 m"), ("Group", "12 vehicles", "35 m")], "field")
    if not valid:
        return False
    # Compare outside the chassis at the projected world contacts. Differences can include TAA and moving shadows.
    notes.append("Mean absolute RGB change against off at 0.35 s, outward from each contact. Inspect the originals to judge smoke.")
    for variant in VARIANTS:
        for metres in (20, 8):
            name = f"{variant}_{metres}"
            points = re.findall(rf"MOVE_SMOKE PIXEL {name} ([-\d.]+) ([-\d.]+)", log)
            with Image.open(path_for(folder, name, 7)) as on, Image.open(path_for(folder, f"Off_{metres}", 7)) as off:
                difference = ImageChops.difference(on.convert("RGB"), off.convert("RGB"))
            radius = 30 if metres == 20 else 55
            values = []
            for index, (px, py) in enumerate(points):
                x, y = round(float(px)), round(float(py))
                if not 0 <= x < 1280 or not 0 <= y < 720:
                    continue
                x += radius if index % 2 else -radius
                patch = difference.crop((x-radius, y-radius, x+radius, y+radius))
                values.append(sum(ImageStat.Stat(patch).mean) / 3)
            notes.append(name + "   " + "   ".join(f"{n:.2f}" for n in values))
            if len(values) != 4 or max(values) == 0:
                notes.append(f"FAIL {name} missing contacts or identical to off")
                valid = False
    return valid


def review(folder, mode):
    notes = []
    if mode == "lan":
        ok = lan(folder, notes)
    else:
        log = read_log(folder / "game.log")
        notes.extend(line[line.index("MOVE_SMOKE "):] for line in log.splitlines() if "MOVE_SMOKE " in line and "MOVE_SMOKE FRAME " not in line)
        ok = "MOVE_SMOKE RESULT PASS" in log and "MOVE_SMOKE FAIL" not in log
        ok &= performance(log, notes, mode == "gpu")
        if mode == "gpu":
            ok &= pictures(folder, log, notes)
    notes.append(("PASS" if ok else "FAIL") + " move-start smoke " + mode)
    result = "\n".join(notes) + "\n"
    if folder.is_dir():
        (folder / "smoke_report.txt").write_text(result, encoding="utf-8")
    print(result, folder)
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "launch" and sys.argv[3] in ("gpu", "null"):
        sys.exit(launch(Path(sys.argv[2]), sys.argv[3]))
    if len(sys.argv) != 3 or sys.argv[1] not in ("gpu", "null", "lan"):
        sys.exit("Usage: match_sheet.py gpu|null|lan <existing run folder>")
    sys.exit(review(Path(sys.argv[2]), sys.argv[1]))
