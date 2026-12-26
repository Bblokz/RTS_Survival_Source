"""Paths and small helpers of the catacomb package (editor side)."""
import hashlib
import json
import time
import os
import sys

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
SOURCE = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisCatacombs/"
OUT = ROOT + "Saved/Paris/catacombs/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Catacombs"
TEXTURES, MATERIALS, MESHES = HOME + "/Textures", HOME + "/Materials", HOME + "/Meshes"
MASTER, HARVEST, STONE = "M_ParisCatacombs", "MI_ParisCata_Harvest", "MI_ParisCata_Stone"
SLOTS = {"M_ParisCata_Harvest": HARVEST, "M_ParisCata_Stone": STONE}
SHA_TAG = "ParisCataSha1"
RUNNING_SLOT = 0              # custom primitive data index of "Running"

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()

for folder in ("SkirmishMaps/Kursk/Destructibles", "BerlinMap/ruinkit"):
    folder = ROOT + "Source/Tools/" + folder
    if folder not in sys.path:
        sys.path.insert(0, folder)


def log(text):
    unreal.log_warning("PARIS_CATA " + str(text))


def table(name):
    with open(SOURCE + name, encoding="utf-8") as handle:
        return json.load(handle)


def sha1(path):
    with open(path, "rb") as handle:
        return hashlib.sha1(handle.read()).hexdigest()


def tag(asset):
    return str(EAL.get_metadata_tag(asset, SHA_TAG) or "")


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError("missing asset " + path)
    return asset


def save(asset):
    """Tries for two minutes: another editor that has the asset loaded holds its file for a while."""
    for _ in range(13):
        if EAL.save_loaded_asset(asset, False):
            return
        time.sleep(10)
    raise RuntimeError("save failed: " + asset.get_path_name())


def write(name, data):
    os.makedirs(OUT, exist_ok=True)
    with open(OUT + name, "w", encoding="utf-8") as handle:
        json.dump(data, handle, indent=1, default=str)
