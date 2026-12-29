"""The eight Paris landmarks must never die in a match: a dead one stays on the host, but a guest that comes back gets it hidden and without collision.
Health and the share of the face that holes may take rise by the same factor, so one shell opens the same hole as before; only zero is out of reach.
apply() changes the Blueprints in memory, apply(save=True) also saves them (backup in Saved/Paris/living2/before_landmarks/). Safe to repeat: absolute values.
The builders (arcinvalides/pai_ue_build.py, landmarks/landmarks_build.py) carry the same numbers."""
import os, shutil, sys
import unreal
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit")
import ruin_blueprints_build as rb      # noqa: E402
ROOT = "D:/UE5Projects/RTS_Survival/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/"
#        folder, name: old health, old share, new health, new share
TABLE = {("ArcInvalides", "BP_Paris_ArcDeTriomphe"): (40000, 0.65, 4000000, 65), ("ArcInvalides", "BP_Paris_InvalidesDome"): (40000, 0.65, 4000000, 65),
         ("ArcInvalides", "BP_Paris_InvalidesWing_W"): (18000, 0.65, 1800000, 65), ("ArcInvalides", "BP_Paris_InvalidesWing_E"): (18000, 0.65, 1800000, 65),
         ("Landmarks", "BP_ParisLmk_Palais"): (100000, 60, 2000000, 1200), ("Landmarks", "BP_ParisLmk_Orsay"): (100000, 60, 2000000, 1200),
         ("Landmarks", "BP_ParisLmk_Chaillot"): (100000, 60, 2000000, 1200), ("Landmarks", "BP_ParisLmk_Ecole"): (100000, 60, 2000000, 1200)}


def path(key):
    found = [str(a.package_name) for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(HOME[:-1], True) if str(a.asset_name) == key[1]]
    if len(found) != 1:
        raise RuntimeError("%s: %s" % (key[1], found))
    return found[0]


def holes(bp):
    return [t for n, (h, t) in rb._named(bp).items() if isinstance(t, unreal.WallHoleDamageComponent)]


def read(bp):
    return unreal.get_default_object(bp.generated_class()).get_editor_property("Health"), sorted({round(c.get_editor_property("HoleSettings").get_editor_property("max_hidden_share_while_alive"), 4) for c in holes(bp)}), len(holes(bp))


def apply(save=False, say=unreal.log):
    for key, (old_h, old_s, health, share) in TABLE.items():
        p = path(key); bp = unreal.load_asset(p); before = read(bp)
        if before[0] not in (old_h, health) or any(abs(s - old_s) > 1e-3 and abs(s - share) > 1e-3 for s in before[1]):
            raise RuntimeError("%s has unknown values %s, nothing changed" % (key[1], before))
    for key, (old_h, old_s, health, share) in TABLE.items():
        p = path(key); bp = unreal.load_asset(p); before = read(bp)
        for c in holes(bp):
            s = c.get_editor_property("HoleSettings"); s.set_editor_property("max_hidden_share_while_alive", float(share)); c.set_editor_property("HoleSettings", s)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        unreal.get_default_object(bp.generated_class()).set_editor_property("Health", float(health))
        after = read(bp)
        if after[0] != health or after[1] != [share]:
            raise RuntimeError("%s did not take the values: %s" % (key[1], after))
        done = ""
        if save:
            f = ROOT + "Content/" + p[6:] + ".uasset"; b = ROOT + "Saved/Paris/living2/before_landmarks/"; os.makedirs(b, exist_ok=True)
            if not os.path.exists(b + key[1] + ".uasset"):
                shutil.copy2(f, b)
            done = " saved %s" % unreal.EditorAssetLibrary.save_asset(p, False)
        say("LANDMARK %s %s -> %s%s" % (key[1], before, after, done))
