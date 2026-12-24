"""Which crush cue every plant on the map plays (read-only)."""
import unreal
import ku_map_build as G
n = {}
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    b = a.get_class().get_name()[:-2]
    if b in G.CRUSH_CUE_OF:
        fx = a.get_editor_property("CrushFX")
        k = (b, fx.collapse_sfx.get_name(), fx.sfx_attenuation.get_name(), str(fx.sfx_concurrency and fx.sfx_concurrency.get_name()),
             fx.collapse_vfx.get_name())
        n[k] = n.get(k, 0) + 1
for k, v in sorted(n.items()):
    print(v, k)
