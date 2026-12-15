"""Add ground details to Frankfurt's ruined buildings without changing collision."""
import math
import random
import sys
from pathlib import Path
import unreal as u

TOOLS = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Source/Tools'
sys.path.insert(0, str(TOOLS/'TramMap'))
import gardens

PREFIX = 'FO_RuinDecal_'
FOOT = '/Game/RTS_Survival/Materials/Decals/Footprint/MI_RTS_FootprintDecal_'
RUBBLE = gardens.ENV+'Berlin/RubbleDecals/MI_BerlinRubbleDecal_'


def verify(labels):
    decals = [a for name,a in labels.items() if name.startswith(PREFIX)]
    hosts = set()
    for a in decals:
        assert a.decal.get_decal_material(), a.get_actor_label()
        hosts.add(str(a.get_folder_path()).split('/')[-1])
    for part in ('Nave','Tower'):
        host = 'Marienkirche_'+part
        actor = labels['FO_'+host]
        assert actor.static_mesh_component.static_mesh.get_name() == 'SM_Church_'+part
        assert host in hosts
        u.log_warning('TRAM church %s %s' % (part,actor.get_actor_bounds(False)[0]))
    assert len(hosts) > 20
    u.log_warning('TRAM verified %d decals on %d hosts' % (len(decals),len(hosts)))


def place(b):
    b.require_map()
    b.clear_prefix(PREFIX)
    rng = random.Random(194504)
    materials = {}
    yards = {host for host, *_ in gardens.LOTS}
    labels = {a.get_actor_label():a for a in b.all_actors()}
    tracks = [complex(*v) for v in b.path('tram_line')['points']]

    def near_track(p, radius):
        for a,c in zip(tracks,tracks[1:]):
            q = a+(c-a)*min(1,max(0,((p-a)/(c-a)).real))
            if abs(q-p) < radius+320:
                return True
        return False

    def stamp(key, p, direction, length, breadth, order=3):
        path = (RUBBLE if order==3 else FOOT)+key
        if path not in materials:
            materials[path] = u.load_asset(path)
            if not materials[path]:
                raise RuntimeError(path)
        heights = []
        for i in (-.5,0,.5):
            for j in (-.5,0,.5):
                q = p+direction*complex(i*length,j*breadth)
                heights.append(b.ground_z(q.real,q.imag))
        z = (max(heights)+min(heights))/2
        depth = 65+(max(heights)-min(heights))/2
        yaw = math.degrees(math.atan2(direction.imag,direction.real))
        a = b.actors_sub().spawn_actor_from_class(u.DecalActor,u.Vector(p.real,p.imag,z))
        a.set_actor_rotation(u.Rotator(0,-90,yaw),True)
        a.set_actor_label(PREFIX+host+'_'+key)
        a.set_folder_path('Frankfurt/RuinDecals/'+host)
        d = a.decal
        d.set_decal_material(materials[path])
        d.set_editor_property('decal_size',u.Vector(depth,breadth/2,length/2))
        d.set_editor_property('sort_order',order)
        if order != 3:
            d.set_editor_property('decal_color',u.LinearColor(1,rng.uniform(.55,.95),rng.choice([0,1]),1))
        d.set_fade_screen_size(.002)

    for name,actor in sorted(labels.items()):
        host = name[3:]
        church = name.startswith('FO_Marienkirche_')
        if not church and str(actor.get_folder_path()) != 'Frankfurt/Blocks':
            continue
        if host.startswith('blk_') and host not in yards and rng.random() > .38:
            continue
        center = actor.get_actor_bounds(False)[0]
        p = complex(center.x,center.y)
        angle = math.radians(actor.get_actor_rotation().yaw)
        axis = complex(math.cos(angle),math.sin(angle))
        mesh = actor.static_mesh_component.static_mesh
        box = mesh.get_bounding_box()
        size = box.max-box.min
        scale = actor.get_actor_scale3d()
        length,width = size.x*scale.x,size.y*scale.y
        if church:
            if host.endswith('Nave'):
                stamp('14_SandstoneBlocks',p+axis*complex(-1350,670),axis,920,790)
                stamp('07_SlateShards',p+axis*complex(610,-680),axis,1150,770)
                stamp('09_AshSoot',p,axis,1490,960)
            else:
                stamp('14_SandstoneBlocks',p+axis*complex(470,500),axis,860,810)
                stamp('02_MasonryStrip',p-axis*650j,axis,980,590)
            continue
        if abs(p.imag)>28500 or near_track(p,min(length,width)*.35):
            continue
        kit = mesh.get_name()
        if 'E4_' in kit or 'E5_' in kit:
            stamp('B1_FloorPlanTrace',p,axis,length/.78,width/.78,-1)
        elif 'E6_' in kit:
            stamp('B2_BrokenBurntSlab',p,axis,length,width,-1)
        elif host in yards or host.startswith('front_'):
            stamp('A0_FoundationSlab',p,axis,(length+220)/.85,(width+220)/.85,-2)
        # Scatter at opposite wall bases, leaving planted beds and tracks clear.
        sign = rng.choice([-1,1])
        for side in (sign,-sign):
            q = p+axis*complex(length*rng.uniform(-.34,.34),side*width*.49)
            if near_track(q,540):
                continue
            if side==sign:
                key = rng.choice(['00_BrickSpillFan','01_BrickHeapSpread','06_RoofTiles','02_MasonryStrip'])
                stamp(key,q,axis*side,rng.uniform(720,1000),650)
            elif host.startswith('front_') or host in yards:
                stamp('B0_WallBaseSoot',q+axis*side*120j,axis*side,min(1700,length),620,1)
    verify({a.get_actor_label():a for a in b.all_actors()})


if __name__ == '__main__':
    sys.path.insert(0,str(TOOLS/'BerlinMap'))
    import berlin_map_build as b
    b.MAP_PATH = '/Game/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder'
    b.LAYOUT_FILE = str(TOOLS.parents[1]/'Saved/TramMap/layout.json')
    b.LANDSCAPE_LABEL = 'FO_Landscape'
    b.load_layout()
    u.EditorLoadingAndSavingUtils.load_map(b.MAP_PATH)
    place(b)
    if not u.EditorLoadingAndSavingUtils.save_map(b.world(),b.MAP_PATH):
        raise RuntimeError('Frankfurt save failed')
    u.log_warning('TRAM decals saved')
