"""Prints the landmark actors' positions and bounds on the open map, the landscape bounds and the player start."""
import unreal

SUBSYSTEM = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LABELS = ("POI_ReichstagRuin", "POI_BrandenburgGateRuin", "POI_FlakTower_Friedrichshain", "POI_FlakTower_Zoo",
          "BLV_VictoryColumn", "CHU_Tower", "CHU_Nave", "PlayerStart", "Berlin_Landscape", "BERW_Spree_Water",
          "CRATER_Rim", "BP_Berlin_BreweryHall", "FH_Hospital", "BER_Power_SwitchHall", "HBR_Crane_0", "BP_FogOfWar_Manager")
for actor in SUBSYSTEM.get_all_level_actors():
    label = actor.get_actor_label()
    if label in LABELS:
        origin, extent = actor.get_actor_bounds(False)
        loc = actor.get_actor_location()
        print("%-30s loc (%.0f, %.0f, %.0f) yaw %.0f  bounds origin (%.0f, %.0f, %.0f) extent (%.0f, %.0f, %.0f)" % (
            label, loc.x, loc.y, loc.z, actor.get_actor_rotation().yaw, origin.x, origin.y, origin.z,
            extent.x, extent.y, extent.z))
# Ruin density per 50 m cell around the map: where the open ground is.
import collections
cells = collections.Counter()
trees = collections.Counter()
for actor in SUBSYSTEM.get_all_level_actors():
    name = actor.get_class().get_name()
    loc = actor.get_actor_location()
    key = (int(loc.x // 5000), int(loc.y // 5000))
    if name.startswith("BP_BerlinRuin"):
        cells[key] += 1
    if "Tree" in name or "Log" in name:
        trees[key] += 1
print("ruins per 50 m cell (x rows north+ , y cols east+):")
for cx in range(5, -7, -1):
    print("%4d " % (cx * 50) + " ".join("%2d" % cells.get((cx, cy), 0) for cy in range(-12, 12)))
print("trees per cell:")
for cx in range(5, -7, -1):
    print("%4d " % (cx * 50) + " ".join("%2d" % trees.get((cx, cy), 0) for cy in range(-12, 12)))
