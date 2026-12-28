"""Read only: how intro films, camo tables and anim Blueprints use the old chassis meshes."""
import re
import unreal
EAL = unreal.EditorAssetLibrary
AR = unreal.AssetRegistryHelpers.get_asset_registry()
CH = re.compile(r"(Tracks?|TrackMesh|Chasis)$")


def find(name):
    for a in AR.get_assets(unreal.ARFilter(package_paths=["/Game"], recursive_paths=True, class_paths=[unreal.TopLevelAssetPath("/Script/LevelSequence", "LevelSequence")])):
        if re.match(name, str(a.asset_name)):
            yield str(a.package_name)


def tracks_of(b):
    rows = []
    for t in b.get_tracks():
        for s in t.get_sections():
            anim = None
            try:
                anim = s.get_editor_property("params").get_editor_property("animation")
            except Exception:
                pass
            rows.append(type(t).__name__.replace("MovieScene", "") + (":" + anim.get_name() if anim else ""))
    return sorted(set(rows))


for p in sorted(find(r"LS_Intro_(2_4[bc]|6_[123]|9_[56])$")):
    seq = unreal.load_asset(p)
    print("ZZ SEQ", p.split("/")[-1], len(seq.get_bindings()))
    for b in seq.get_bindings():
        o = b.get_object_template()
        meshes = []
        if isinstance(o, unreal.Actor):
            for c in o.get_components_by_class(unreal.SkeletalMeshComponent):
                m = c.get_editor_property("skeletal_mesh_asset")
                a = c.get_editor_property("anim_class")
                meshes.append((c.get_name(), m.get_name() if m else None, str(c.get_editor_property("animation_mode")).split(".")[-1][:22], a.get_name() if a else None))
        text = str((str(b.get_display_name()), o.get_class().get_name() if o else None, meshes, tracks_of(b)))
        if re.search("Track|T34|KV|Panth|Vehicle", text):
            print("ZZ   ", text)
