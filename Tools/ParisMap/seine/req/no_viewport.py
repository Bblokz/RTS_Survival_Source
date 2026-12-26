# For -nullrhi editors: spawn without the viewport, whose hit proxy crashes there. Replaces the subsystem in both helpers.
import sys
for p in ("D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/seine"):
    if p not in sys.path:
        sys.path.insert(0, p)
import paris_common as pc
import place_kit


class _Sub:
    def __init__(self):
        self.real = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    def __getattr__(self, name):
        return getattr(self.real, name)

    def spawn_actor_from_class(self, cls, at, rot=unreal.Rotator(), transient=False):
        seed = next(a for a in self.real.get_all_level_actors() if isinstance(a, unreal.StaticMeshActor))
        a = self.real.duplicate_actor(seed)
        cls = cls.static_class() if isinstance(cls, type) else cls
        if cls != unreal.StaticMeshActor.static_class():
            a = self.real.convert_actors([a], cls, "")[0]
        if a.root_component is None:                  # a converted empty Actor has no root: the first box would become it
            pc.add_component(a, unreal.SceneComponent)
        elif isinstance(a, unreal.StaticMeshActor):
            for k, v in (("cast_shadow", True), ("hidden_in_scene_capture", False)):      # the seed is a horizon plane
                a.root_component.set_editor_property(k, v)
        a.set_actor_scale3d(unreal.Vector(1, 1, 1))
        a.set_actor_location_and_rotation(at, rot, False, True)
        return a


SUB = _Sub()
pc.actors_sub = lambda: SUB
place_kit.SUB = SUB
print("spawning without a viewport")
