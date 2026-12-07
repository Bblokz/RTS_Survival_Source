# Builds one contact sheet per escapee of a crew demo film: 12 frames from his emerge to 1 s after his reveal,
# full frame at half size, frame number stamped. Film frame = engine frame - 157 (demo warm-up).
import re, sys, os
from PIL import Image, ImageDraw
label = sys.argv[1]
root = "D:/UE5Projects/RTS_Survival/Saved"
log = open(f"{root}/Logs/CrewEscapeDemo_{label}.log", encoding="utf-8", errors="ignore").read().splitlines()
frames_dir = f"{root}/CrewEscape/Demo/{label}"
count = len([f for f in os.listdir(frames_dir) if f.endswith(".png")])
starts, ends, order = {}, {}, []
emerges = []
for line in log:
    m = re.search(r"\]\[\s*(\d+)\].*RTS_CREW (emerge|reveal) ", line)
    if not m:
        continue
    frame = int(m.group(1)) - 157
    if m.group(2) == "emerge":
        emerges.append(frame)
    else:
        soldier = re.search(r"soldier=(\S+)", line).group(1)
        ends[soldier] = frame
        order.append(soldier)
for i, soldier in enumerate(order):
    start = emerges[i] - 3 if i < len(emerges) else ends[soldier] - 90
    end = min(ends[soldier] + 30, count - 2)
    start = max(0, min(start, end - 11))
    picks = [round(start + (end - start) * k / 11) for k in range(12)]
    sheet = Image.new("RGB", (640 * 4, 360 * 3))
    for k, f in enumerate(picks):
        im = Image.open(f"{frames_dir}/frame_{f:04d}.png").convert("RGB").resize((640, 360))
        ImageDraw.Draw(im).text((8, 8), str(f), fill=(255, 255, 0))
        sheet.paste(im, ((k % 4) * 640, (k // 4) * 360))
    out = f"{root}/CrewEscape/Sweep/{label}_{i}_{soldier}.jpg"
    sheet.save(out, quality=80)
    print("sheet", out, picks[0], picks[-1])
