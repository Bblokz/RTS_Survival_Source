"""Step 5: ground past the Berlin landscape's edge (open map). Re-runnable.

The landscape ends at +-598.5 m on its 4.23 m rim; the low menu shots saw the sky atmosphere's dark planet ground past
it, a black band under the horizon. Four flat ash-grey strips (15 km out, no collision, no shadows) continue the ground
at rim height, and the sky atmosphere's aerial perspective fades them into the haze."""
import unreal

SUBSYSTEM = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
PREFIX = "MenuHorizon_"
EDGE = 59800.0
OUTER = 1500000.0
RIM_Z = 418.0
MESH = "/Engine/BasicShapes/Plane"
MATERIAL = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_Rubble"

for actor in SUBSYSTEM.get_all_level_actors():
    if actor.get_actor_label().startswith(PREFIX):
        SUBSYSTEM.destroy_actor(actor)

mesh = unreal.load_asset(MESH)
material = unreal.load_asset(MATERIAL)
half = (OUTER + EDGE) * 0.5
depth = OUTER - EDGE
# name: centre (x, y), size (x, y) in cm; the east and west strips run the full length and cover the corners.
STRIPS = {
    "East": ((0.0, half), (2 * OUTER, depth)),
    "West": ((0.0, -half), (2 * OUTER, depth)),
    "North": ((half, 0.0), (depth, 2 * EDGE)),
    "South": ((-half, 0.0), (depth, 2 * EDGE)),
}
for name, ((x, y), (sx, sy)) in STRIPS.items():
    actor = SUBSYSTEM.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, RIM_Z), unreal.Rotator(0, 0, 0))
    actor.set_actor_label(PREFIX + name)
    actor.set_actor_scale3d(unreal.Vector(sx / 100.0, sy / 100.0, 1.0))
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh)
    comp.set_material(0, material)
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("cast_shadow", False)
    comp.set_editor_property("can_ever_affect_navigation", False)
    print("horizon strip", name, x, y, sx, sy)
