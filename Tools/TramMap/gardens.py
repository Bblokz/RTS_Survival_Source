"""Frankfurt courtyard pass. Run with -run=pythonscript on the saved mission."""
import math
import random
import sys
from collections import defaultdict
from pathlib import Path
import unreal as u

# Host polygon, edge, width and depth in 4 m wall modules.
LOTS = [
    ('front_1', 1, 5, 4), ('front_3', 2, 4, 3), ('front_5', 3, 5, 4),
    ('front_7', 1, 4, 3), ('front_9', 1, 5, 4), ('front_10', 3, 5, 4),
    ('front_11', 0, 4, 3), ('front_13', 3, 5, 4), ('blk_11', 3, 5, 4),
    ('blk_20', 2, 5, 4), ('blk_38', 2, 5, 4), ('blk_45', 0, 4, 3),
    ('blk_62', 2, 4, 3), ('blk_65', 2, 5, 4)]
ENV = '/Game/RTS_Survival/Blueprints/Environment/'
PREFIX = 'FO_Garden_'
FOLDER = 'Frankfurt/Gardens'
V, R = u.Vector, u.Rotator


def place(b):
    b.require_map()
    b.clear_prefix(PREFIX)
    rng = random.Random(1945)
    groups = defaultdict(list)
    meshes, classes = {}, {}
    labels = {a.get_actor_label() for a in b.all_actors()}

    def foot(p):
        return b.ground_z(p.real, p.imag)

    def prop(path, p, width, angle):
        if path not in meshes:
            meshes[path] = u.load_asset(path)
        bounds = meshes[path].get_bounding_box()
        size = bounds.max - bounds.min
        s = width / max(size.x, size.y)
        center = (bounds.min + bounds.max) * .5
        q = p - complex(center.x, center.y)*s*complex(math.cos(angle), math.sin(angle))
        groups[path].append(u.Transform(V(q.real, q.imag, foot(p)-bounds.min.z*s-2),
                                        R(0, 0, math.degrees(angle)), V(s, s, s)))

    for index, (host, edge, w, h) in enumerate(LOTS):
        assert 'FO_'+host in labels, host
        poly = [complex(*v) for v in b.region(host)['polygon']]
        a, c = poly[edge], poly[(edge+1)%4]
        t = (c-a)/abs(c-a)
        mid = (a+c)/2
        n = t*1j
        if abs(mid+n-sum(poly)/4) < abs(mid-n-sum(poly)/4):
            n = -n
        origin = mid - t*w*200 + n*200
        yaw = math.atan2(t.imag, t.real)

        def at(x, y):
            return origin+t*x+n*y

        def spawn(cls, name, p, angle):
            actor = b.actors_sub().spawn_actor_from_class(
                cls, V(p.real, p.imag, foot(p)), R(0, 0, math.degrees(angle)))
            actor.set_actor_label(PREFIX+host+'_'+name)
            actor.set_folder_path(FOLDER+'/'+host)
            return actor

        def run(side, start, direction, length, height):
            while length:
                step = min(2, length)
                key = height + ('Long_A' if step == 2 else rng.choice(['_A','_B']))
                if key not in classes:
                    classes[key] = u.EditorAssetLibrary.load_blueprint_class(
                        ENV+'Berlin/GardenWalls/BP_BerlinGarden_'+key)
                p = start + direction*200*step
                assert abs(foot(start)-foot(start+direction*400*step)) < 22, host
                wall = spawn(classes[key], 'Wall_'+side+str(length), p,
                             math.atan2(direction.imag, direction.real))
                shade = rng.uniform(.62, .78)
                for comp in wall.get_components_by_class(u.StaticMeshComponent):
                    comp.set_default_custom_primitive_data_vector4(0, u.Vector4(shade+.03, shade, shade-.03, 1))
                length -= step
                start += direction*400*step

        # Open to the house. Leave a 4 m or 8 m entrance opposite it.
        width, depth = w*400, h*400
        run('Left', at(0, depth), -n, h-(index%3==0), 'Low')
        run('Right', at(width, depth), -n, h-(index%3==1), 'Med' if index%2 else 'Low')
        rear = 'Med' if index%3 else 'Low'
        run('BackL', at(0, depth), t, 2 if w==5 or index%2 else 1, rear)
        run('BackR', at(width, depth), -t, 2 if w==5 else 1, rear)

        for side, x in enumerate((300, width-300)):
            center = at(x, depth*.47)
            bed = spawn(u.DecalActor, 'Soil'+str(side), center, yaw)
            bed.set_actor_rotation(R(0, -90, math.degrees(yaw)), True)
            bed.decal.set_decal_material(u.load_asset(
                '/Game/RTS_Survival/Materials/Decals/DirtTracks/MI_Decal_Dirt_0%d' % (1+(index+side)%4)))
            bed.decal.set_editor_property('decal_size', V(80, depth*.36, 228))
            bed.decal.set_fade_screen_size(.003)
            flower = ['Poppy','Cornflower','Chamomile'][(index+side)%3]
            for row in range(3):
                for y in range(220, depth-250, 105):
                    p = at(x+(row-1)*112+rng.uniform(-18,18), y+rng.uniform(-22,22))
                    kind = 'GreenGround_A' if row==1 else rng.choice(['GreenTuft_B','Flower_'+flower])
                    prop(ENV+'GroundFoliage/Meshes/SM_GF_'+kind, p, rng.uniform(86,145), rng.uniform(0,6.28))
        prop('/Game/Windmills/Meshes/SM_GardenBench', at(360 if index%2 else width-360, depth-150),
             194, yaw if n == t*1j else yaw+math.pi)
    for path, items in groups.items():
        asset = meshes[path]
        b._instance_actor(PREFIX+asset.get_name(), FOLDER, asset, items, collision=False)
    u.log_warning('TRAM gardens %d lots %d instances' % (len(LOTS), sum(map(len, groups.values()))))


if __name__ == '__main__':
    root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
    sys.path.insert(0, str(root/'Source/Tools/BerlinMap'))
    import berlin_map_build as b
    b.MAP_PATH = '/Game/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder'
    b.LAYOUT_FILE = str(root/'Saved/TramMap/layout.json')
    b.LANDSCAPE_LABEL = 'FO_Landscape'
    b.load_layout()
    u.EditorLoadingAndSavingUtils.load_map(b.MAP_PATH)
    place(b)
    u.SystemLibrary.execute_console_command(b.world(), 'RebuildNavigation')
    if not u.EditorLoadingAndSavingUtils.save_map(b.world(), b.MAP_PATH):
        raise RuntimeError('Frankfurt save failed')
    u.log_warning('TRAM gardens saved')
