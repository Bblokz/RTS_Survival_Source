"""Step 4: a sky for the menu copy (open map). Re-runnable.

Ger_Berlin has no sky: its mission camera looks down at the city and never sees the horizon, so the low menu shots
showed a black sky. Adds an overcast, ash-grey sky atmosphere lit by the map's sun (its aerial perspective also hazes
the far city). No engine height fog: the owner's rule for Berlin (2026-11-13). The sky light keeps the map's cubemap,
so the city is lit as in the mission. Also moves the player start to look at the Reichstag (seen for a moment before
the director's camera takes over)."""
import unreal

SUBSYSTEM = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LABEL = "MenuSky_Atmosphere"

for actor in SUBSYSTEM.get_all_level_actors():
    if actor.get_actor_label() == LABEL:
        SUBSYSTEM.destroy_actor(actor)
sky = SUBSYSTEM.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
sky.set_actor_label(LABEL)
comp = sky.get_component_by_class(unreal.SkyAtmosphereComponent)
# Overcast war sky: little blue (Rayleigh scaled down and greyed), much grey haze (Mie), a grey ground.
comp.set_editor_property("rayleigh_scattering_scale", 0.012)
comp.set_editor_property("rayleigh_scattering", unreal.LinearColor(0.30, 0.38, 0.52, 1.0))
comp.set_editor_property("mie_scattering_scale", 0.012)
comp.set_editor_property("mie_absorption_scale", 0.003)
comp.set_editor_property("mie_anisotropy", 0.7)
comp.set_editor_property("mie_scattering", unreal.LinearColor(0.75, 0.74, 0.72, 1.0))
comp.set_editor_property("ground_albedo", unreal.Color(r=90, g=88, b=84, a=255))
comp.set_editor_property("aerial_pespective_view_distance_scale", 2.0)
comp.set_editor_property("sky_luminance_factor", unreal.LinearColor(0.9, 0.9, 0.92, 1.0))
print("sky atmosphere", sky.get_actor_label())

for actor in SUBSYSTEM.get_all_level_actors():
    name = actor.get_class().get_name()
    if name == "DirectionalLight":
        light = actor.light_component
        light.set_editor_property("atmosphere_sun_light", True)
        print("sun", actor.get_actor_rotation(), light.get_editor_property("intensity"))
    if name == "PlayerStart":
        # Over the forecourt, looking north-east at the Reichstag's portico.
        actor.set_actor_location_and_rotation(unreal.Vector(-6500, -24000, 2600),
                                              unreal.Rotator(roll=0.0, pitch=-12.0, yaw=55.0), False, False)
        print("player start", actor.get_actor_label(), actor.get_actor_location())
