"""Does the growth follow the soldier in the engine? His mesh plays real moments of his clips, the three growths hang on it with a leader pose, and every bone is compared.
Changes nothing: the actor stands in an unsaved level. Run by run_ue.sh."""
import json
import sys

import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/PurpleDeathUnits/models")
from unit_common import ROOT, asset, record

bad = []
soldier, poses = json.load(open(ROOT + "Hosts/Soldier.json")), json.load(open(ROOT + "Hosts/SoldierPoses.json"))
names = [b["name"] for b in soldier["bones"]]
world = unreal.RelativeTransformSpace.RTS_WORLD
sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
spawn = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class


def part(top, kind):
    handle, why = sub.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=top, new_class=kind))
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    return lib.get_object(lib.get_data(handle))


found = {str(a.asset_name): a for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path("/Game/RTS_Survival/Blueprints/Squads", True) if str(a.asset_class_path.asset_name) == "AnimSequence" and "TeamWeaponAnims" not in str(a.package_name)}
for form in "ABC":
    for clip, k in (("Anim_SquadUnit_Jog", 1), ("Base_Fire_Rifle_Ironsights", 0), ("Prone_Fire_1", 0), ("Death_1", 4)):
        top = sub.k2_gather_subobject_data_for_instance(spawn(unreal.Actor, unreal.Vector(0, 0, 0)))[0]      # a new man per moment: without ticks he takes only his first pose
        man, growth = part(top, unreal.SkeletalMeshComponent), part(top, unreal.SkeletalMeshComponent)
        man.set_skinned_asset_and_update(unreal.load_asset(record("HuskSquad_A")["leader"]))
        growth.set_skinned_asset_and_update(unreal.load_asset(asset("HuskSquad_" + form, "SK")))
        man.override_animation_data(found[clip].get_asset(), False, False, poses[clip][k]["time"], 1.0)
        growth.set_leader_pose_component(man, True)
        off = moved = 0.0
        far = max((man.get_socket_transform(b["name"], world).translation - unreal.Vector(*b["world"][:3])).length() for b in soldier["bones"])
        for n, row in zip(names, poses[clip][k]["bones"]):
            a, b = man.get_socket_transform(n, world), growth.get_socket_transform(n, world)
            off = max(off, (a.translation - b.translation).length(), 100 * (1 - abs(sum(getattr(a.rotation, q) * getattr(b.rotation, q) for q in "xyzw"))))
            if not n.startswith("ik_"):
                moved = max(moved, (b.translation - unreal.Vector(*row[:3])).length())
        origin, extent, _r = unreal.SystemLibrary.get_component_bounds(growth)
        print("PDU follow", form, clip, "off the soldier %.4f" % off, "off my pose %.3f cm" % moved, "away from rest %.0f cm" % far, "bounds", [round(q) for q in (origin - extent).to_tuple()], [round(q) for q in (origin + extent).to_tuple()])
        if off > .05 or moved > .5 or far < 20:
            bad.append("%s %s" % (form, clip))
print("PDU_DONE bad=%d %s" % (len(bad), bad))
