"""tank_sheet.py <show folder> <out.jpg>: one picture sheet of a wall that a real tank shot down (CASE=Tank with -RTSRuinFallPictures).
Steps: before, the last shot, crack, 0.3 s and 0.8 s after the wall starts to move, impact, after."""
import re, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont


def first_falls(log):
    """Frame and number of shots of the first wall that broke loose, and of the first that landed."""
    fall = {}
    for what, frame, shots in re.findall(r'RTS_RUINTANK FALL (\w+) section=\d+ t=\S+ frame=(\d+) shots=(\d+)', log):
        fall.setdefault(what, (int(frame), int(shots)))
    return fall


def shells_until_fall(log):
    """Shells that landed until the first wall broke loose. The probe's own shot count watches the magazine and misses some;
    the line of the shell that did it comes up to 3 frames after the fall."""
    count, fell = 0, None
    for line in log.splitlines():
        frame = re.match(r'\[[^\]]*\]\[ *(\d+)\]', line)
        if 'RTS_RUINTANK SHELL' in line and (fell is None or (int(frame[1]) - fell) % 1000 <= 3):
            count += 1
        elif 'RTS_RUINTANK FALL loosened' in line and fell is None:
            fell = int(frame[1])
    return count


def main():
    folder, out = Path(sys.argv[1]), sys.argv[2]
    log = (folder / 'game.log').read_text(encoding='utf-8', errors='replace')
    fall, shells = first_falls(log), shells_until_fall(log)
    pics = {int(p.name[2:7]): p for p in sorted(folder.glob('f_*.png'))}
    (crack, _), land = fall['loosened'], fall['landed'][0]
    near = lambda f: min(pics, key=lambda k: abs(k - f))
    stage = 27  # the crack stage lasts 0.9 s at 30 pictures a second
    shot = [f for f, p in pics.items() if 'shot' in p.name and f < crack]
    steps = [('before', min(pics)), ('a shot before', max(shot) if shot else near(crack)), ('shell %d: crack' % shells, near(crack + 8)), ('0.3 s', near(crack + stage + 9)),
             ('0.8 s', near(crack + stage + 24)), ('impact', near(land + 2)), ('1 s later', near(land + 32)), ('after', max(pics))]
    w, h = 960, 540
    font = ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf', 30)
    sheet = Image.new('RGB', (w * 2 + 10, (h + 10) * 4 - 10), 'black')
    for i, (name, frame) in enumerate(steps):
        im = Image.open(pics[frame]).convert('RGB').resize((w, h), Image.LANCZOS)
        ImageDraw.Draw(im).text((14, 10), name, font=font, fill='white', stroke_width=3, stroke_fill='black')
        sheet.paste(im, ((i % 2) * (w + 10), (i // 2) * (h + 10)))
        print(name, pics[frame].name)
    sheet.save(out, quality=90)
    print(out, sheet.size, 'crack at', crack, 'landed at', land, 'shells', shells)


if __name__ == '__main__':
    main()
