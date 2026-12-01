"""Destructible Victory column (2026-12-01): BP_BLV_VictoryColumn, a child of BP_BerlinRuin_Base (the ruin kit's sink
death), with shell holes on the granite and sandstone slots.

    exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/boulevard/boulevard_column_bp.py").read()); run()

- holes:  Boulevard/Holes/MI_BLV_Sandstone_WallHoles (copy of MI_BG_Sandstone under the existing masked master
          M_BG_Sandstone_Procedural_WallHoles, NoGrid, two-sided, grid values from the column mesh) and
          MI_BLV_Granite_WallHoles (copy of MI_BLV_Granite, reparented onto it, so the grey tint stays).
          The Brandenburg Gate's own holes instances are not touched.
- debris: the Gate's sandstone chunks (Landmarks/BrandenburgGate/Debris/SM_BG_Gate_Debris_0..7).
- death:  the base graph's sink (BerlinRuinKit.md "Death") with the hero row's dust, but straight down: SinkDeltaZ 350,
          no tilt, no yaw, LeaveRemnant true (the column stays 350 cm lower). Every NavBlock box is tagged RemnantNav,
          because 41.7 m of column still stands after the sink.
Saves only packages in the Boulevard folder.
"""
import importlib
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit")
import ruin_blueprints_build as rb  # noqa: E402

importlib.reload(rb)
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/make_wall_holes_material.py").read())

HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Boulevard"
HOLES = HOME + "/Holes"
BG = "/Game/RTS_Survival/Blueprints/Environment/Landmarks/BrandenburgGate/"
MESH = HOME + "/SM_BLV_VictoryColumn"
BP_NAME = "BP_BLV_VictoryColumn"
SUFFIX_FOR_DEATH = "E1_VictoryColumn"     # E1 -> the hero death row (dust, sound, time)
HEALTH = 10000.0
DAMAGE_REDUCTION = 20.0
SINK_CM = 350.0
DEBRIS_COUNT = 8
EAL_ = unreal.EditorAssetLibrary


def holes():
    mesh = unreal.load_asset(MESH)
    sandstone = make_holes_instance(BG + "MI_BG_Sandstone", HOLES, mesh, grid_axis=None, two_sided=True,
                                    name="MI_BLV_Sandstone_WallHoles")
    target = HOLES + "/MI_BLV_Granite_WallHoles"
    granite = unreal.load_asset(target) if EAL_.does_asset_exist(target) else \
        EAL_.duplicate_asset(HOME + "/MI_BLV_Granite", target)
    MEL.set_material_instance_parent(granite, sandstone)
    overrides = granite.get_editor_property("base_property_overrides")
    overrides.set_editor_property("override_two_sided", True)
    overrides.set_editor_property("two_sided", True)
    granite.set_editor_property("base_property_overrides", overrides)
    MEL.update_material_instance(granite)
    assert EAL_.save_loaded_asset(granite, False), "save failed " + target
    print("COLUMN_HOLES", sandstone.get_path_name(), granite.get_path_name(),
          "parent", sandstone.get_editor_property("parent").get_name())
    return granite, sandstone


def blueprint(granite, sandstone):
    mesh = unreal.load_asset(MESH)
    slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
    assert slots == ["M_BLV_Granite", "M_BLV_Sandstone", "M_BLV_Gilt", "M_BLV_Iron"], slots
    rb.BLUEPRINTS = HOME            # get_or_create_blueprint reads this global at call time
    base = unreal.load_asset(rb.ROOT + "Blueprints/" + rb.BASE_NAME)
    assert base is not None, "BP_BerlinRuin_Base missing"
    assert rb.base_death_ready(base), "BP_BerlinRuin_Base has no death graph variables"
    hulls = rb.hull_boxes(mesh)
    boxes = rb.nav_boxes(hulls)
    bp, created = rb.get_or_create_blueprint(BP_NAME, base)
    named = rb.ensure_components(bp, len(boxes))
    rb.setup_mesh_template(named["StaticMesh"][1], mesh)
    pieces = [unreal.load_asset("%sDebris/SM_BG_Gate_Debris_%d" % (BG, i)) for i in range(DEBRIS_COUNT)]
    assert all(pieces), "gate debris missing"
    comp = named["WallHoleDamage"][1]
    rb.setup_holes_template(comp, "hero", False, pieces, True, SUFFIX_FOR_DEATH)
    # slots: 0 granite, 1 sandstone, 2 gilt (no holes), 3 iron (no holes)
    comp.set_editor_property("DamagedMaterials", [granite, sandstone, None, None])
    for index, box in enumerate(boxes):
        rb.setup_nav_box(named["NavBlock_%02d" % index][1], box, True)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("health", HEALTH)
    cdo.set_editor_property("damage_reduction", DAMAGE_REDUCTION)
    cdo.set_editor_property("aim_offset_points", rb.aim_points(hulls, 5))
    values, info = rb.death_defaults(SUFFIX_FOR_DEATH, mesh)
    values.update(SinkDeltaZ=SINK_CM, LeaveRemnant=True, SinkOnDeath=True,
                  SinkMinTilt=0.0, SinkMaxTilt=0.0, SinkMinYaw=0.0, SinkMaxYaw=0.0)
    for key, value in values.items():
        cdo.set_editor_property(key, value)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert EAL_.save_loaded_asset(bp, False), "save failed " + BP_NAME
    report = dict(created=created, hulls=len(hulls), nav_boxes=[[round(v) for v in b] for b in boxes],
                  aims=len(cdo.get_editor_property("aim_offset_points")), sink=SINK_CM,
                  dust=info["fx"], sink_s=info["sink_s"], heaps=info["heaps"])
    print("COLUMN_BP", bp.get_path_name(), report)
    return bp


def verify():
    """Static check of the saved Blueprint: parent, death values, holes, mesh collision."""
    bp = unreal.load_asset(HOME + "/" + BP_NAME)
    base = unreal.load_asset(rb.ROOT + "Blueprints/" + rb.BASE_NAME)
    cdo = unreal.get_default_object(bp.generated_class())
    out = {"child_of_base": unreal.MathLibrary.class_is_child_of(bp.generated_class(), base.generated_class())}
    for key in ("SinkOnDeath", "LeaveRemnant", "SinkDeltaZ", "SinkMinTilt", "SinkMaxTilt", "SinkMinYaw", "SinkMaxYaw",
                "SinkTime", "health", "damage_reduction"):
        out[key] = cdo.get_editor_property(key)
    named = rb._named(bp)
    mesh_comp = named["StaticMesh"][1]
    out["mesh"] = mesh_comp.get_editor_property("static_mesh").get_name()
    out["blocks_projectile"] = str(mesh_comp.get_collision_response_to_channel(unreal.CollisionChannel.ECC_PROJECTILE))
    holes_comp = named["WallHoleDamage"][1]
    out["damaged_materials"] = [m.get_name() if m else None for m in holes_comp.get_editor_property("DamagedMaterials")]
    out["chunks_on_death"] = holes_comp.get_editor_property("CollapseSettings").get_editor_property(
        "collapse_into_chunks_on_death")
    navs = [n for n in named if n.startswith("NavBlock_")]
    out["nav_boxes_remnant"] = "%d/%d" % (sum(1 for n in navs if rb.REMNANT_NAV_TAG in
                                              [str(t) for t in named[n][1].get_editor_property("component_tags")]),
                                         len(navs))
    print("COLUMN_VERIFY", out)
    return out


def run():
    granite, sandstone = holes()
    blueprint(granite, sandstone)
    return verify()
