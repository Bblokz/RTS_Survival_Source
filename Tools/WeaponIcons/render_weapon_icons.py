"""Renders cut-out side views for the weapon UI icons (compose_weapon_icons.py turns them into 198 x 90 icons).

Run in a rendering editor (not -nullrhi), headless:
    UnrealEditor-Win64-DebugGame.exe RTS_Survival.uproject -RenderOffscreen
        "-ExecCmds=py <copy of this file> <jobs.json>"
jobs.json: [{"name": "<EWeaponName>", "asset": "/Game/...", "kind": "vehicle" | "infantry", "hide": [...],
             "azimuth": 70, "elevation": 12, "yaw": 0}]
Writes Saved/WeaponIcons/renders/<name>_color.png + <name>_mask.png. Captures every job twice on editor post-ticks
(the first capture after a load can show unstreamed grey textures); the second pass overwrites the first.
"""
import json
import sys

import unreal

exec(open("D:/UE5Projects/RTS_Survival/Saved/ClaudeExports/TechIcons/ue_render_unit.py").read())  # noqa: S102

RENDER_DIR = "D:/UE5Projects/RTS_Survival/Saved/WeaponIcons/renders"
JOBS_FILE = sys.argv[-1] if sys.argv[-1].endswith(".json") else "D:/UE5Projects/RTS_Survival/Saved/WeaponIcons/jobs.json"
# The camera sits on the actor's right (+Y) so the gun (+X) points to the right of the picture, a little in front of
# it so the muzzle reads.
DEFAULT_AZIMUTH_DEG = 70.0
DEFAULT_ELEVATION_DEG = 12.0
WARMUP_SECONDS = 20.0
SECONDS_BETWEEN_PASSES = 2.0
_state = {"elapsed": 0.0, "index": 0, "pass": 0, "next_at": WARMUP_SECONDS, "handle": None, "failed": []}


def load_jobs():
    """A jobs file is a list of jobs, or {"jobs": [...], "fix_default_textures": {material: texture}, "pass_gap_seconds": s}."""
    with open(JOBS_FILE) as handle:
        data = json.load(handle)
    return data if isinstance(data, list) else data["jobs"], ({} if isinstance(data, list) else data)


MATERIAL_OUTPUTS = ("MP_BASE_COLOR", "MP_METALLIC", "MP_SPECULAR", "MP_ROUGHNESS", "MP_EMISSIVE_COLOR",
                    "MP_NORMAL", "MP_AMBIENT_OCCLUSION", "MP_OPACITY", "MP_OPACITY_MASK")


def material_texture_samplers(material):
    """Every texture sample node wired (directly or through other nodes) into the material's outputs."""
    library = unreal.MaterialEditingLibrary
    pending = [library.get_material_property_input_node(material, getattr(unreal.MaterialProperty, output))
               for output in MATERIAL_OUTPUTS if hasattr(unreal.MaterialProperty, output)]
    seen, samplers = set(), []
    while pending:
        node = pending.pop()
        if node is None or node.get_path_name() in seen:
            continue
        seen.add(node.get_path_name())
        if isinstance(node, unreal.MaterialExpressionTextureSample):
            samplers.append(node)
        pending.extend(library.get_inputs_for_material_expression(material, node))
    return samplers


def fix_default_textures(material_path, replacement_path):
    """In memory only (never saved): a texture parameter whose default texture does not suit its sampler type makes
    the whole material fail to compile and draw as the default grey. Swap such defaults for a suitable texture."""
    material = unreal.load_asset(material_path)
    replacement = unreal.load_asset(replacement_path)
    masks = unreal.TextureCompressionSettings.TC_MASKS
    fixed = 0
    for node in material_texture_samplers(material):
        texture = node.get_editor_property("texture")
        wants_masks = node.get_editor_property("sampler_type") == unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
        if texture is None or not wants_masks or texture.get_editor_property("compression_settings") == masks:
            continue
        node.set_editor_property("texture", replacement)
        fixed += 1
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.log("WEAPON_ICON_RENDER swapped %d default texture(s) in %s (not saved)" % (fixed, material_path))


JOBS, OPTIONS = load_jobs()
for _material_path, _texture_path in OPTIONS.get("fix_default_textures", {}).items():
    fix_default_textures(_material_path, _texture_path)
SECONDS_BETWEEN_PASSES = OPTIONS.get("pass_gap_seconds", SECONDS_BETWEEN_PASSES)


# Crew (gunners, loaders) stand around team weapons, pits and roof guns; the icon shows only the weapon.
CREW_BONES = ("head", "Head", "neck_01", "spine_01")


def is_crew(component):
    """A skeletal mesh with a human skeleton, or anything attached to one (the gunner's rifle, helmet)."""
    while component is not None:
        if isinstance(component, unreal.SkeletalMeshComponent) and any(
                component.get_bone_index(bone) >= 0 for bone in CREW_BONES):
            return True
        component = component.get_attach_parent()
    return False


def hide_crew(comps):
    kept = []
    for component in comps:
        if is_crew(component):
            component.set_visibility(False, False)
            continue
        kept.append(component)
    return kept


def render_job(job):
    hide = tuple(job.get("hide", ())) + ("Selection", "Collision", "Decal", "Preview", "Healthbar", "Widget")
    parts = [dict(asset=job["asset"], yaw=job.get("yaw", 0.0), hide=hide,
                  pitch=job.get("pitch", 0.0), roll=job.get("roll", 0.0))]
    spawned = []
    try:
        actors, comps = _stage_parts(parts, spawned)
        if not job.get("keep_crew", False):
            comps = hide_crew(comps)
        if not comps:
            raise RuntimeError("nothing visible to render")
        _capture_staged(job["name"], actors, comps, spawned, res=job.get("res", 1024),
                        azimuth=job.get("azimuth", DEFAULT_AZIMUTH_DEG),
                        elevation=job.get("elevation", DEFAULT_ELEVATION_DEG), fov=job.get("fov", 18.0),
                        padding=job.get("padding", 1.02), debug=job.get("debug", False))
    finally:
        _destroy(spawned)


def run_next():
    job = JOBS[_state["index"]]
    try:
        render_job(job)
    except Exception as error:  # noqa: BLE001
        _state["failed"].append(job["name"])
        unreal.log_error("WEAPON_ICON_RENDER FAILED %s %s" % (job["name"], error))
    _state["index"] += 1
    if _state["index"] >= len(JOBS):
        _state["index"] = 0
        _state["pass"] += 1
        unreal.log("WEAPON_ICON_RENDER pass %d done (%d jobs)" % (_state["pass"], len(JOBS)))


def on_tick(delta_seconds):
    _state["elapsed"] += delta_seconds
    if _state["elapsed"] < _state["next_at"]:
        return
    if _state["pass"] >= 2:
        unreal.log("WEAPON_ICON_RENDER finished; failed: %s" % sorted(set(_state["failed"])))
        unreal.unregister_slate_post_tick_callback(_state["handle"])
        unreal.SystemLibrary.quit_editor()
        return
    run_next()
    _state["next_at"] = _state["elapsed"] + (SECONDS_BETWEEN_PASSES if _state["index"] == 0 else 0.0)


_state["handle"] = unreal.register_slate_post_tick_callback(on_tick)
