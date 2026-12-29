# Copyright (C) Bas Blokzijl - All rights reserved.
"""Run with desktop Python and Pillow. Use --sheet <run directory> to recompose without Unreal."""
import argparse
import json
import math
import os
import time
import subprocess
from datetime import datetime
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont, ImageStat

import move_recipe as art

EDITOR = "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe"
TILE, GAP, LEFT, TOP = 380, 14, 190, 155
PAIR = 2 * TILE + 2
PAPER, INK, MARK = "#15191d", "#f0eee6", "#e7b770"


def brightness(frame):
	return ImageStat.Stat(frame.convert("L")).mean[0]


def compensation(mean):
	if 100 <= mean <= 140:
		return 0
	return max(-3, min(3, 2 * math.log2(120 / max(mean, 1))))


def respond(out, last):
	request = out / "meter.json"
	if not request.exists():
		return last
	serial, frames = json.loads(request.read_text(encoding="ascii"))
	if serial == last:
		return last
	values = {}
	for name in frames:
		with Image.open(out / name) as frame:
			mean = brightness(frame)
		values[name] = (mean, compensation(mean))
	temp = out / "ev.tmp"
	temp.write_text(json.dumps(values), encoding="ascii")
	temp.replace(out / f"ev_{serial}.json")
	return serial


def capture(faults):
	out = art.SAVED / datetime.now().strftime("%Y%m%d_%H%M%S")
	out.mkdir(parents=True)
	log = out / "editor.log"
	command = [
		os.environ.get("UE_GUI", EDITOR), str(art.PROJECT / "RTS_Survival.uproject"),
		"-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Entry",
		"-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:GameInstanceClass=/Script/Engine.GameInstance",
		"-ini:Engine:[/Script/Engine.Engine]:bUseFixedFrameRate=True",
		"-ini:Engine:[/Script/Engine.Engine]:FixedFrameRate=60",
		"-UseFixedTimeStep", "-FPS=60", "-unattended", "-nosplash", "-nosound", "-NoLiveCoding",
		"-DisablePlugins=Fab,BpGeneratorUltimate", "-abslog=" + log.as_posix(),
		"-ExecCmds=py " + (art.HERE / "capture.py").as_posix(),
	]
	print("Capturing in a disposable editor. Log", log, flush=True)
	(out / "keys.txt").write_text(" ".join(art.targets()), encoding="ascii")
	deadline = time.monotonic() + 160
	try:
		with subprocess.Popen(command, env=dict(os.environ, MOVE_SMOKE_CAPTURE=str(out))) as proc:
			serial = 0
			while proc.poll() is None:
				if time.monotonic() > deadline:
					faults.append("160 s editor timeout, assembling available frames")
					proc.kill()
					break
				try:
					serial = respond(out, serial)
				except (OSError, ValueError) as exc:
					message = f"Meter unavailable {exc}"
					if message not in faults:
						faults.append(message)
				time.sleep(.04)
			if proc.wait():
				faults.append(f"Editor exit {proc.returncode}, see {log}")
	except OSError as exc:
		faults.append(f"Editor launch failed {exc}")
	return out


def font(size):
	return ImageFont.truetype("C:/Windows/Fonts/arialbd.ttf", size)


def read(out, key, row, stamp, vehicle, faults):
	path = out / f"{key}_{row}_{stamp:03d}_{vehicle}.png"
	try:
		with Image.open(path) as frame:
			if frame.size != (720, 720):
				raise ValueError(f"size {frame.size}")
			rgb = frame.convert("RGB")
	except (OSError, ValueError) as exc:
		faults.append(f"{path.name} missing or unreadable ({exc})")
		return None
	if stamp == 0:
		mean = brightness(rgb)
		if not 90 <= mean <= 150:
			faults.append(f"{path.name} clean mean {mean:.1f} outside 90 to 150")
	return rgb


def change(base, frame):
	# Average over 4x4 blocks so isolated one-pixel highlights do not count as a puff.
	diff = ImageChops.difference(frame, base).convert("L").resize((180, 180), Image.Resampling.BOX)
	return sum(diff.filter(ImageFilter.MinFilter(3)).histogram()[3:])


def paste(image, point, frame):
	if frame is None:
		x, y = point
		ImageDraw.Draw(image).text((x + TILE // 2, y + TILE // 2), "MISSING", anchor="mm", fill="#ff907c", font=font(24))
	else:
		image.paste(frame.resize((TILE, TILE), Image.Resampling.LANCZOS), point)


def control(out, faults):
	image = Image.new("RGB", (LEFT + 2 * (PAIR + GAP), 100 + 2 * (TILE + GAP)), PAPER)
	draw = ImageDraw.Draw(image)
	for col, title in enumerate(("Clean sand", "NS_ExhaustTank    /    0.7 s")):
		x = LEFT + col * (PAIR + GAP)
		draw.text((x, 14), title, font=font(32), fill=MARK)
		for index, name in enumerate(("PANZER IV G", "OPEL BLITZ")):
			draw.text((x + index * (TILE + 2), 64), name, font=font(20), fill=INK)
	for i, row in enumerate((0, 3)):
		y = 100 + i * (TILE + GAP)
		draw.text((20, y + TILE // 2), art.ROWS[row], anchor="lm", fill=INK, font=font(24))
		for vehicle in range(2):
			base, shot = (read(out, "Exhaust", row, stamp, vehicle, faults) for stamp in (0, 70))
			x = LEFT + vehicle * (TILE + 2)
			paste(image, (x, y), base)
			paste(image, (x + PAIR + GAP, y), shot)
			if base and shot and change(base, shot) < 4:
				faults.append(f"NS_ExhaustTank {art.ROWS[row]} vehicle {vehicle} control has almost no visible change")
	return image


def sheet(out, key, faults):
	image = Image.new("RGB", (LEFT + 5 * (PAIR + GAP), TOP + 4 * (TILE + GAP)), PAPER)
	draw = ImageDraw.Draw(image)
	draw.text((20, 14), f"TRACK BITE    /    {key}    {art.LABELS[key]}", font=font(39), fill=INK)
	draw.text((LEFT + PAIR + GAP, 26), "50° down    /    20 m    /    both sides    /    real vehicle scale", font=font(24), fill=MARK)
	for col, stamp in enumerate(art.TIMES):
		x = LEFT + col * (PAIR + GAP)
		draw.text((x + PAIR // 2, 87), f"{stamp / 100:g} s", anchor="mm", font=font(33), fill=MARK)
		for index, name in enumerate(("PANZER IV G", "OPEL BLITZ")):
			draw.text((x + TILE // 2 + index * (TILE + 2), 130), name, anchor="mm", font=font(20), fill=INK)
	for row, ground in enumerate(art.ROWS):
		y = TOP + row * (TILE + GAP)
		draw.text((20, y + TILE // 2 - 16), ground, anchor="lm", fill=INK, font=font(26))
		note = ("20 m", "20 m", "preview tint", "8 m")[row]
		draw.text((20, y + TILE // 2 + 19), note, anchor="lm", fill=MARK, font=font(20))
		for vehicle in range(2):
			base = read(out, key, row, 0, vehicle, faults)
			changes = []
			for col, stamp in enumerate(art.TIMES):
				tile = read(out, key, row, stamp, vehicle, faults)
				if stamp <= 35 and tile and base:
					changes.append(change(base, tile))
				x = LEFT + col * (PAIR + GAP) + vehicle * (TILE + 2)
				paste(image, (x, y), tile)
			if changes and max(changes) < 4:
				faults.append(f"{key} {ground} vehicle {vehicle} has almost no visible change at 0.1 and 0.35 s")
	return image


def assemble(out, faults):
	if not (out / "complete.txt").is_file():
		faults.append("Worker did not finish. Check MOVE_SMOKE in editor.log")
	if (out / "faults.txt").exists():
		faults.extend((out / "faults.txt").read_text(encoding="utf-8").splitlines())
	manifest = out / "keys.txt"
	keys = manifest.read_text(encoding="ascii").split() if manifest.exists() else list(art.targets())
	for key in ["Control", *keys]:
		try:
			image = control(out, faults) if key == "Control" else sheet(out, key, faults)
			path = out / f"MoveStartSmoke_{key}.png"
			image.save(path, compress_level=2)
			print(path)
		except Exception as exc:
			faults.append(f"{key} sheet failed {exc}")
	checks = out / "checks.txt"
	report = checks.read_text(encoding="utf-8") if checks.exists() else ""
	report += "\n".join(faults) if faults else "OK"
	(out / "report.txt").write_text(report + "\n", encoding="utf-8")
	print(report)
	return int(bool(faults))


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("--sheet", type=Path)
	args = parser.parse_args()
	faults = []
	out = args.sheet or capture(faults)
	if not out.is_dir():
		parser.error(f"Missing directory {out}")
	return assemble(out, faults)


if __name__ == "__main__":
	raise SystemExit(main())
