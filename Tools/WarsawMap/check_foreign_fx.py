"""Which Warsaw assets use effects or emblems of another map?   python check_foreign_fx.py

Fails (exit 1) if Berlin's or Paris' atmosphere systems or official Harvest emblems are used: their colours come from another map or
break the tone rules in WarsawBuild.md. The control count must not be zero, otherwise the search itself is broken."""
import collections
import glob
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "../../.."))
CONTENT = ROOT + "/Content/RTS_Survival/Blueprints/"
FOLDERS = ("Environment/Warsaw", "Missions/GerCampaign/Warsaw", "Squads/Pol")
EFFECT = re.compile(rb"/Game/[A-Za-z0-9_/]*?/NS_[A-Za-z0-9_]+")
EMBLEM = re.compile(rb"/Game/[A-Za-z0-9_/]*(?:MI_Emblem|SovietBanner|T_Propaganda|Directoriate_Emblem)[A-Za-z0-9_/]*")
WRONG = ("BerlinAtmo", "ParisAtmo")

own, files, bad = 0, 0, collections.defaultdict(set)
for folder in FOLDERS:
    for path in glob.glob(CONTENT + folder + "/**/*.uasset", recursive=True):
        files += 1
        with open(path, "rb") as asset:
            data = asset.read()
        for name in {m.group(0).decode() for m in EFFECT.finditer(data)}:
            own += "/Warsaw/" in name
            if any(word in name for word in WRONG):
                bad[name].add(os.path.basename(path))
        for name in {m.group(0).decode() for m in EMBLEM.finditer(data)}:
            bad[name].add(os.path.basename(path))
print(f"{files} assets, control: {own} uses of our own effects")
for name, users in sorted(bad.items()):
    print("WRONG", name.rsplit("/", 1)[-1], "in", ", ".join(sorted(users)))
if not files or not own:
    print("the search itself found nothing: broken")
sys.exit(1 if bad or not files or not own else 0)
