"""Targeted map pass (2026-12-01): the Victory column becomes the destructible BP_BLV_VictoryColumn, and the riders
that stand on a sinking piece are attached so they go down with it. It doesn't re-run place(): the map has owner edits
since the 12:48 build.

- BLV_VictoryColumn (StaticMeshActor) -> BP_BLV_VictoryColumn at the same transform, label and folder.
- BLV_Column_BannerBar, BLV_Column_Banner -> Movable, attached to the column (world transform kept).
- CHU_SpotterPost -> Movable, attached to CHU_Tower.
Re-run safe. Writes Saved/BerlinPOI/coord/sink_migrate.json. Doesn't save.
"""
import json

import unreal

BP_COLUMN = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Boulevard/BP_BLV_VictoryColumn"
OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/coord/sink_migrate.json"
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
RIDER_SEARCH_MARGIN = 300.0      # cm around a sinking piece's bounds for the report of unattached actors on it
RIDER_MIN_HEIGHT = 300.0         # cm above the piece's pivot: lower actors stand on the ground, not on the piece


def by_label():
    out = {}
    for a in EAS.get_all_level_actors():
        out.setdefault(a.get_actor_label(), []).append(a)
    return out


def one(labels, label):
    found = labels.get(label, [])
    if len(found) != 1:
        raise RuntimeError("%s: %d actors" % (label, len(found)))
    return found[0]


def attach_rider(rider, parent):
    for c in rider.get_components_by_class(unreal.SceneComponent):
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
    before = rider.get_actor_transform()
    rider.attach_to_actor(parent, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD,
                          unreal.AttachmentRule.KEEP_WORLD, False)
    moved = (rider.get_actor_location() - before.translation).length()
    return dict(rider=rider.get_actor_label(), parent=rider.get_attach_parent_actor().get_actor_label(),
                moved_cm=round(moved, 2))


def swap_column(labels):
    bp = unreal.load_asset(BP_COLUMN)
    assert bp is not None, BP_COLUMN
    old = one(labels, "BLV_VictoryColumn")
    if old.get_class() == bp.generated_class():
        return old, dict(swapped=False, already="BP_BLV_VictoryColumn")
    xf = old.get_actor_transform()
    folder = old.get_folder_path()
    new = EAS.spawn_actor_from_object(bp, xf.translation, xf.rotation.rotator())
    assert new is not None, "spawn failed"
    new.set_actor_scale3d(xf.scale3d)
    new.set_actor_label("BLV_VictoryColumn_new")
    new.set_folder_path(folder)
    EAS.destroy_actor(old)
    new.set_actor_label("BLV_VictoryColumn")
    d = (new.get_actor_location() - xf.translation).length()
    return new, dict(swapped=True, location=[round(v) for v in (xf.translation.x, xf.translation.y, xf.translation.z)],
                     yaw=round(xf.rotation.rotator().yaw, 2), offset_cm=round(d, 2), folder=str(folder))


def unattached_riders(piece, attached):
    """Actors whose pivot is inside the piece's bounds (plus margin) and well above its pivot: candidates that would
    float after the sink."""
    origin, extent = piece.get_actor_bounds(False)
    base_z = piece.get_actor_location().z
    out = []
    for a in EAS.get_all_level_actors():
        if a == piece or a.get_actor_label() in attached or a.get_attach_parent_actor() == piece:
            continue
        p = a.get_actor_location()
        if (abs(p.x - origin.x) <= extent.x + RIDER_SEARCH_MARGIN and abs(p.y - origin.y) <= extent.y + RIDER_SEARCH_MARGIN
                and p.z >= base_z + RIDER_MIN_HEIGHT and p.z <= origin.z + extent.z + RIDER_SEARCH_MARGIN):
            out.append([a.get_actor_label(), a.get_class().get_name(), round(p.z - base_z)])
    return out


def run():
    labels = by_label()
    column, swap = swap_column(labels)
    labels = by_label()
    report = dict(column=swap, attached=[])
    for label in ("BLV_Column_BannerBar", "BLV_Column_Banner"):
        report["attached"].append(attach_rider(one(labels, label), column))
    tower = one(labels, "CHU_Tower")
    report["attached"].append(attach_rider(one(labels, "CHU_SpotterPost"), tower))
    attached = {r["rider"] for r in report["attached"]}
    report["unattached_on_column"] = unattached_riders(column, attached)
    report["unattached_on_tower"] = unattached_riders(tower, attached)
    report["unattached_on_nave"] = unattached_riders(one(labels, "CHU_Nave"), attached)
    json.dump(report, open(OUT, "w"), indent=1)
    print("SINK_MIGRATE", json.dumps(report))
    return report


run()
