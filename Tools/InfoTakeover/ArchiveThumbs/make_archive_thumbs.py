"""Builds the square archive pictures of the field manuals (the takeovers that are not unit intel).

The archive item shows a 128 x 128 picture. The takeovers' own pictures are 16:9 renders, flipbook atlases or animated
widgets, so each entry gets a square crop of one representative frame instead of a squashed copy.

Run with any Python that has Pillow:
    python make_archive_thumbs.py
Writes Saved/InfoTakeover/ArchiveThumbs/T_ArchiveThumb_<Kind>.png and contact_sheet.png. Import them with
import_archive_thumbs.py.

Sources are what the takeover tools already saved under Saved/: the clip atlases, the preview renders and, for the
animated illustrations, the validator screenshots.
"""
import os

from PIL import Image, ImageDraw, ImageFont

PROJECT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
SAVED = os.path.join(PROJECT, 'Saved')
OUT_DIR = os.path.join(SAVED, 'InfoTakeover', 'ArchiveThumbs')
THUMB_SIZE = 256
ATLAS_COLUMNS = 8
ATLAS_FRAME = (480, 270)

# Kind -> (atlas under Saved/, frame index, crop x, crop y, crop size) in frame pixels. The crops stay clear of the
# section tags burned into the top left of the labelled clips.
ATLAS_THUMBS = {
    'VulturesAt': ('InfoTakeover/VulturesAt/T_VulturesAt_ClipAtlas.png', 24, 85, 0, 270),
    'RattleFeed': ('InfoTakeover/RattleFeed/T_RattleFeed_ClipAtlas.png', 54, 5, 40, 195),
    'WespeBarrage': ('InfoTakeover/WespeBarrage/T_WespeBarrage_ClipAtlas.png', 4, 85, 68, 195),
    'DigIn': ('InfoTakeover/DigIn/T_DigIn_ClipAtlas.png', 28, 45, 28, 242),
    'CapturableBunkers': ('InfoTakeover/CapturableBunkers/T_CapturableBunkers_ClipAtlas.png', 28, 170, 31, 215),
    'WallBreach': ('InfoTakeover/WallBreach/T_WallBreach_ClipAtlas.png', 36, 130, 10, 250),
    'AdrenalineShot': ('InfoTakeover/AdrenalineShot/T_AdrenalineShot_ClipAtlas.png', 51, 30, 35, 210),
    'DirectionFinding': ('DirectionFindingClip/T_DirectionFinding_ClipAtlas.png', 68, 121, 27, 236),
    # The two squads at work around the Panther, its health bar full.
    'Repair': ('InfoTakeover/Repair/T_Repair_ClipAtlas.png', 78, 258, 40, 220),
}

# Kind -> (image under Saved/, crop x, crop y, crop size) in image pixels.
IMAGE_THUMBS = {
    'SpacedArmour': ('InfoTakeover/SpacedArmour/Previews/T_SpacedArmour_PlateShotOff.png', 500, 120, 600),
    'Cover': ('InfoTakeover/Cover/Previews/T_CoverPreview_Green.png', 66, 0, 186),
    # The minimap with the camera frame, from the arrow keys card.
    'CameraControls': ('InfoTakeover/CameraControls/2160p/CameraControls_frame_5.png', 1146, 840, 290),
    # The truck arriving on its placement footprint.
    'NomadicConversion': ('InfoTakeover/NomadicConversion/1080p/NomadicConversion_frame_4.png', 664, 414, 216),
    # The HQ with its attached radar and a free-standing flak gun.
    'BxpPackUp': ('InfoTakeover/BxpPackUp/1080p/BxpPackUp_beat_00.4s.png', 424, 315, 222),
    # The squad inside the capture ring of a truck counting down.
    'CapturingTrucks': ('InfoTakeover/OreTakeovers/720p/CapturingTrucks_diagram_surrendered.png', 395, 257, 237),
}


def crop_square(image, x, y, size):
    return image.crop((x, y, x + size, y + size)).resize((THUMB_SIZE, THUMB_SIZE), Image.LANCZOS)


def atlas_frame(atlas, index):
    frame_w, frame_h = ATLAS_FRAME
    left = (index % ATLAS_COLUMNS) * frame_w
    top = (index // ATLAS_COLUMNS) * frame_h
    return atlas.crop((left, top, left + frame_w, top + frame_h))


def load_font(size):
    for name in ('arialbd.ttf', 'arial.ttf'):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default()


def make_document_thumb():
    """A captured sheet with no readable text, so one picture fits every document (the Lore entries)."""
    supersample = 4
    size = THUMB_SIZE * supersample
    thumb = Image.new('RGB', (size, size), (22, 23, 25))
    sheet = Image.new('RGBA', (int(size * 0.66), int(size * 0.84)), (223, 214, 196, 255))
    draw = ImageDraw.Draw(sheet)
    sheet_w, sheet_h = sheet.size
    margin = int(sheet_w * 0.10)
    ink = (96, 90, 80, 255)
    faint = (150, 142, 128, 255)
    # Heading, subheading and a rule, as on the takeover's sheet.
    draw.rectangle((margin, int(sheet_h * 0.08), int(sheet_w * 0.58), int(sheet_h * 0.115)), fill=ink)
    draw.rectangle((margin, int(sheet_h * 0.14), int(sheet_w * 0.46), int(sheet_h * 0.155)), fill=faint)
    draw.rectangle((margin, int(sheet_h * 0.19), sheet_w - margin, int(sheet_h * 0.195)), fill=faint)
    line_widths = (0.72, 0.80, 0.64, 0.78, 0.70, 0.58, 0.76, 0.66, 0.74)
    for index, width in enumerate(line_widths):
        top = int(sheet_h * (0.25 + index * 0.068))
        colour = (190, 80, 62, 255) if index == 4 else ink
        draw.rectangle((margin, top, margin + int((sheet_w - 2 * margin) * width), top + int(sheet_h * 0.018)),
                       fill=colour)
    draw.rectangle((margin, int(sheet_h * 0.90), int(sheet_w * 0.50), int(sheet_h * 0.912)), fill=faint)
    # The red rubber stamp across the top right corner.
    stamp = Image.new('RGBA', (int(sheet_w * 0.46), int(sheet_h * 0.13)), (0, 0, 0, 0))
    stamp_draw = ImageDraw.Draw(stamp)
    stamp_colour = (200, 78, 60, 235)
    border = max(2, stamp.size[1] // 12)
    stamp_draw.rectangle((0, 0, stamp.size[0] - 1, stamp.size[1] - 1), outline=stamp_colour, width=border)
    stamp_draw.rectangle((border * 3, int(stamp.size[1] * 0.36), stamp.size[0] - border * 3,
                          int(stamp.size[1] * 0.64)), fill=stamp_colour)
    stamp = stamp.rotate(8, expand=True, resample=Image.BICUBIC)
    sheet.alpha_composite(stamp, (int(sheet_w * 0.50), int(sheet_h * 0.03)))
    sheet = sheet.rotate(-4, expand=True, resample=Image.BICUBIC)
    shadow = Image.new('RGBA', sheet.size, (0, 0, 0, 0))
    shadow.paste((0, 0, 0, 140), mask=sheet.split()[3])
    offset = ((size - sheet.size[0]) // 2, (size - sheet.size[1]) // 2)
    thumb.paste(shadow, (offset[0] + size // 50, offset[1] + size // 50), shadow)
    thumb.paste(sheet, offset, sheet)
    return thumb.resize((THUMB_SIZE, THUMB_SIZE), Image.LANCZOS)


def make_contact_sheet(thumbs):
    columns = 5
    label_h = 26
    rows = (len(thumbs) + columns - 1) // columns
    sheet = Image.new('RGB', (columns * THUMB_SIZE, rows * (THUMB_SIZE + label_h)), (16, 16, 18))
    draw = ImageDraw.Draw(sheet)
    font = load_font(17)
    for index, (kind, thumb) in enumerate(thumbs.items()):
        left = (index % columns) * THUMB_SIZE
        top = (index // columns) * (THUMB_SIZE + label_h)
        sheet.paste(thumb, (left, top))
        draw.text((left + 6, top + THUMB_SIZE + 3), kind, fill=(235, 230, 215), font=font)
    return sheet


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    thumbs = {}
    for kind, (path, frame, x, y, size) in ATLAS_THUMBS.items():
        atlas = Image.open(os.path.join(SAVED, path)).convert('RGB')
        thumbs[kind] = crop_square(atlas_frame(atlas, frame), x, y, size)
    for kind, (path, x, y, size) in IMAGE_THUMBS.items():
        thumbs[kind] = crop_square(Image.open(os.path.join(SAVED, path)).convert('RGB'), x, y, size)
    thumbs['Document'] = make_document_thumb()
    for kind, thumb in thumbs.items():
        thumb.save(os.path.join(OUT_DIR, 'T_ArchiveThumb_%s.png' % kind))
    make_contact_sheet(thumbs).save(os.path.join(OUT_DIR, 'contact_sheet.png'))
    print('Wrote %d archive pictures to %s' % (len(thumbs), OUT_DIR))


if __name__ == '__main__':
    main()
