"""Raises the collision spheres of the live-track Tiger off the ground, so its springs carry it. Run it alone to redo only this."""
import unreal

PHYSICS = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/LiveTracks/Phy_TigerH1_LiveTracks"
BODY = ":SkeletalBodySetup_21"
# Height of each sphere in the space of the hull body and its radius; the ground is at -35.4.
HEIGHTS = {"L1": (41.66, 50.0), "R1": (41.66, 50.0), "L4": (39.63, 50.0), "R4": (39.63, 50.0),
           "CrushMid1": (53.0, 52.0), "CrushMid2": (53.0, 52.0), "CrushMid3": (53.0, 52.0)}
OTHERS = (39.0, 50.0)


def read(physics):
    body = unreal.load_object(None, physics.get_path_name() + BODY)
    return body, [(str(s.get_editor_property("name")), s.get_editor_property("center"), s.get_editor_property("radius"))
                  for s in body.get_editor_property("agg_geom").get_editor_property("sphere_elems")]


def raise_spheres(physics):
    body, old = read(physics)
    # Reading a list of structs gives copies: only a new list that is written back changes the asset.
    spheres = []
    for name, centre, _ in old:
        height, radius = HEIGHTS.get(name, OTHERS)
        sphere = body.get_editor_property("agg_geom").get_editor_property("sphere_elems")[len(spheres)].copy()
        sphere.set_editor_property("center", unreal.Vector(centre.x, centre.y, height))
        sphere.set_editor_property("radius", radius)
        spheres.append(sphere)
    geometry = body.get_editor_property("agg_geom").copy()
    geometry.set_editor_property("sphere_elems", spheres)
    body.set_editor_property("agg_geom", geometry)
    for name, centre, radius in read(physics)[1]:
        height, wanted_radius = HEIGHTS.get(name, OTHERS)
        if abs(centre.z - height) > 0.1 or abs(radius - wanted_radius) > 0.1:
            raise RuntimeError("sphere %s was not changed: z %.1f r %.1f" % (name, centre.z, radius))
        print("ZZ sphere", name, "z %.1f r %.1f lowest %.1f over the ground" % (centre.z, radius, centre.z - radius + 35.44))
    unreal.EditorAssetLibrary.save_loaded_asset(physics, False)


if __name__ == "__main__":
    raise_spheres(unreal.load_asset(PHYSICS))
    print("ZZ done")
