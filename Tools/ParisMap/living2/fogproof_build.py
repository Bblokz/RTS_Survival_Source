"""Own Paris copies of the two shared effects of the first living set that shone through never-seen ground: street litter and barrel fire.

    bash run_headless.sh <this file> fogproof

The fog of war is drawn in the pass "After DOF". A see-through material with that same pass is drawn on top of it. The copies use "Before DOF", like the
smoke of paris-atmosphere. The shared Berlin systems and materials are only read. living2_place.py puts the copies on the PAR_LIVING_ actors."""
import sys
import traceback
import unreal
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/living2")
import litter_colour      # the dark Paris paper, see there
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Living2"
SYSTEMS = {HOME + "/NS_PAR_LIV2_StreetLitter": "/Game/RTS_Survival/Blueprints/Environment/Berlin/Ambient/Litter/NS_BerlinStreetLitter_B",
           HOME + "/NS_PAR_LIV2_BarrelFire": "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain/NS_Paris_BarrelFire"}      # terrain's fire without the smoke column, which stands on the map
ASSETS, MEL, REG = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetRegistryHelpers.get_asset_registry()
BEFORE = unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF; SOLID = (unreal.BlendMode.BLEND_OPAQUE, unreal.BlendMode.BLEND_MASKED); ERRORS = []


def log(*a): unreal.log("PARLIV2 " + " ".join(str(x) for x in a))


def error(*a): ERRORS.append(a); log("ERROR", *a)


def save(path):
    if not ASSETS.save_asset(path, False): error("not saved", path)


def copy(source, path):
    if not path.startswith(HOME + "/"): raise RuntimeError("outside our folder: " + path)
    if ASSETS.does_asset_exist(path): ASSETS.delete_asset(path)
    return ASSETS.duplicate_asset(source, path)


def under_fog(m, done={}):
    """The material itself if it is solid or already drawn before the fog of war, otherwise our repaired copy."""
    b = m.get_base_material(); p = b.get_editor_property("translucency_pass"); log("  material", m.get_name(), "of", b.get_name(), b.get_editor_property("blend_mode"), p)
    if b.get_editor_property("blend_mode") in SOLID or p == BEFORE: return m
    if m.get_path_name() in done: return done[m.get_path_name()]
    name = lambda a: HOME + "/Materials/" + ("M" if isinstance(a, unreal.Material) else "MI") + "_PAR_LIV2_Fog_" + a.get_name().removeprefix("M_").removeprefix("MI_")
    n = copy(b.get_path_name().split(".")[0], name(b)); n.set_editor_property("translucency_pass", BEFORE); MEL.recompile_material(n); save(name(b)); out = n
    if m != b:
        out = copy(m.get_path_name().split(".")[0], name(m)); MEL.set_material_instance_parent(out, n); MEL.update_material_instance(out); save(name(m))
    log("  repaired copy", out.get_path_name(), n.get_editor_property("translucency_pass")); done[m.get_path_name()] = out; return out


def renderers(path): return [r for r in unreal.ObjectIterator(unreal.NiagaraRendererProperties) if r.get_path_name().startswith(path + ".")]


def main():
    for path, source in SYSTEMS.items():
        s = copy(source, path); rs = renderers(path); log("system", path, "from", source, "renderers", len(rs))
        if not rs: error("no renderers found", path)
        for r in rs:
            try: m = r.get_editor_property("material")
            except Exception as e: log("  no material slot", r.get_class().get_name(), e); continue      # noqa: BLE001
            if m is None or not m.get_path_name().startswith("/Game/"): log("  left alone (switched-off template emitter)", r.get_path_name()[-60:], m and m.get_name()); continue
            n = under_fog(m)
            if n != m: r.modify(); r.set_editor_property("material", n)
        if path == litter_colour.PARIS: litter_colour.colour(path)
        save(path)
        for r in renderers(path):
            try: m = r.get_editor_property("material")
            except Exception: continue      # noqa: BLE001
            if m and m.get_path_name().startswith("/Game/") and m.get_base_material().get_editor_property("blend_mode") not in SOLID and m.get_base_material().get_editor_property("translucency_pass") != BEFORE: error("still over the fog", r.get_path_name())
        log("  effect type", s.get_editor_property("effect_type"), "uses", [str(d) for d in REG.get_dependencies(path, unreal.AssetRegistryDependencyOptions()) or [] if "/Game/" in str(d)])
    old = HOME + "/Materials/M_PAR_LIV2_Fog_BerlinAtmo_EastColumn"      # our own first try, no longer used
    if ASSETS.does_asset_exist(old): ASSETS.delete_asset(old); log("deleted", old)


try: main()
except Exception: error(traceback.format_exc())      # noqa: BLE001
log("DONE errors:", len(ERRORS))
