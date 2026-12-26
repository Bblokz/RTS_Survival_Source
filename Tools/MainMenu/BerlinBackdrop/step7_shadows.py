"""Step 7: far sun shadows for the menu copy (open map). Re-runnable; does not save.

Ger_Berlin's sun stops drawing shadows at 70 m, which is enough for its mission camera close above the ground. The
menu's landmark moves film from 50 to 200 m, so whole shots had no shadow at all and looked flat. Virtual shadow maps
are off in this project, so the cascades must reach that far themselves: six of them, each about twice as long as the
one before, keep the shadows of the units near the battle camera sharp."""
import unreal

SHADOW_DISTANCE = 60000.0
CASCADES = 6
CASCADE_EXPONENT = 2.2

SUBSYSTEM = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
SUNS = [actor for actor in SUBSYSTEM.get_all_level_actors() if isinstance(actor, unreal.DirectionalLight)]
if len(SUNS) != 1:
    raise RuntimeError("expected one sun, found %d" % len(SUNS))
SUNS[0].modify()
light = SUNS[0].light_component
light.modify()
light.set_editor_property("dynamic_shadow_distance_movable_light", SHADOW_DISTANCE)
light.set_editor_property("dynamic_shadow_cascades", CASCADES)
light.set_editor_property("cascade_distribution_exponent", CASCADE_EXPONENT)
light.set_editor_property("cascade_transition_fraction", 0.1)
print("sun shadows reach", light.get_editor_property("dynamic_shadow_distance_movable_light"), "cascades",
      light.get_editor_property("dynamic_shadow_cascades"))
