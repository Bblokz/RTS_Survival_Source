"""Run once via UnrealEditor-Cmd -ExecutePythonScript after terrain.py."""
import math
import sys
from pathlib import Path
import unreal as u

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
sys.path.insert(0,str(root/'Source/Tools/BerlinMap'))
import berlin_map_build as b

b.MAP_PATH = '/Game/RTS_Survival/Maps/GerMissions/Ger_FrankfurtOder'
b.LAYOUT_FILE = str(root/'Saved/TramMap/layout.json')
b.LANDSCAPE_LABEL = 'FO_Landscape'
d = b.load_layout()
if u.EditorAssetLibrary.does_asset_exist(b.MAP_PATH):
    raise RuntimeError('Refusing to overwrite an existing mission')
target = b.MAP_PATH
# Work in an isolated editor. Save As only after replacing the template landscape.
b.MAP_PATH = b.TEMPLATE_MAP
u.EditorLoadingAndSavingUtils.load_map(b.TEMPLATE_MAP)
b.require_map()
b.step_strip()
b.step_landscape()
b.step_fit_level_actors()
b.step_lighting()
V,R = u.Vector,u.Rotator
spawn = b.actors_sub().spawn_actor_from_class
for actor in b.all_actors():
    if actor.get_class().get_name()=='RTS_PLayerStart_C':
        actor.set_actor_rotation(R(0,0,90),False)
    if str(actor.get_folder_path())=='Berlin/Terrain':
        actor.set_folder_path('Frankfurt/Terrain')

def tag(a,folder,label):
    a.set_actor_label('FO_'+label)
    a.set_folder_path('Frankfurt/'+folder)
    return a

def mesh(path,label,folder,x,y,z,yaw,length,width,height=None,collision=True,material=None):
    asset = u.load_asset(path)
    box = asset.get_bounding_box()
    size = box.max-box.min
    scale = V(length/size.x,width/size.y,height/size.z if height else 1)
    center = (box.min+box.max)*.5
    offset = complex(center.x*scale.x,center.y*scale.y)*complex(math.cos(yaw),math.sin(yaw))
    a = tag(spawn(u.StaticMeshActor,V(x-offset.real,y-offset.imag,z-box.min.z*scale.z),
                  R(0,0,math.degrees(yaw))),folder,label)
    c = a.static_mesh_component
    c.set_static_mesh(asset)
    a.set_actor_scale3d(scale)
    if material:
        c.set_material(0,u.load_asset(material))
    if not collision:
        c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        c.set_editor_property('can_ever_affect_navigation',False)
    return a

water = mesh('/Engine/BasicShapes/Plane','Oder','Terrain',0,33800,-185,0,100800,9000,
             collision=False,material=b.WATER_MATERIAL)
water.static_mesh_component.set_editor_property('cast_shadow',False)
angle = math.atan2(7800,500)
def concrete(name,s,t,z,l,w,h):
    x,y = 8808+s*math.cos(angle)-t*math.sin(angle),33800+s*math.sin(angle)+t*math.cos(angle)
    mesh('/Engine/BasicShapes/Cube',name,'Bridge',x,y,z,angle,l,w,h,False,
         '/Game/MilitaryBaseCamp/Materials/MI_Concrete')
concrete('OderDeck',0,0,-160,6600,1440,164)
for side in [-1,1]:
    concrete('Parapet'+str(side),0,side*700,4,6500,40,95)
    concrete('Pier'+str(side),side*1350,0,-740,230,1380,590)

env = '/Game/RTS_Survival/Blueprints/Environment/Berlin/'
for i,r in enumerate(d['regions']):
    k = r['look']
    if k not in ('ruin','ruin_hard','rubble') or r['id']=='dammvorstadt':
        continue
    if 'polygon' in r:
        pts = [complex(*p) for p in r['polygon']]
        mid = sum(pts)/4
        axis = pts[1]-pts[0]
        x,y,l,w,yaw = mid.real,mid.imag,abs(axis),abs(pts[2]-pts[1]),math.atan2(axis.imag,axis.real)
    elif 'rect' in r:
        a = r['rect']
        x,y = a['at']
        l,w = a['size']
        yaw = math.radians(a['yaw'])
    else:
        continue
    kit = ('E7_HalfHouse_A','E5_Shell1St_B','E4_StubRing_A','E7_HalfHouse_B')[i%4]
    if k=='ruin_hard':
        kit = ('E1_CornerTower','E3_CoreRow','E2_Courtyard')[i%3]
    if k=='rubble':
        kit = 'E6_HeapFin_A'
    mesh(env+'RuinKit/Meshes/SM_BerlinRuin_'+kit,r['id'],'Blocks',x,y,b.ground_z(x,y)-45,
         yaw,l*.85,w*.82,330 if k=='rubble' else (1700 if k=='ruin_hard' else 750+i%5*135),k!='rubble')
for part,x,length,h in [('Nave',-6100,4100,1750),('Tower',-3450,1150,3350)]:
    mesh(env+'Church/SM_Church_'+part,'Marienkirche_'+part,'Town',x,7200,-40,0,length,1300,h)
shed = '/Game/RTS_Survival/Meshes/Buildings/Hangars/SM_Post_Hangar_Shed1'
for i in range(3):
    mesh(shed,'DepotBay'+str(i),'Depot',-17000+i*1450,-16500,-20,math.radians(100),3100,1300,810)

track = u.load_asset(b.RAIL_MESH)
box = track.get_bounding_box()
size = box.max-box.min
center = (box.min+box.max)*.5
along_x = size.x>size.y
for p in d['paths']:
    if p['kind']!='rail':
        continue
    panels = []
    for a,c in zip(p['points'],p['points'][1:]):
        delta = complex(*c)-complex(*a)
        n = math.ceil(abs(delta)/min(800,max(size.x,size.y)))
        step = delta/n
        yaw = math.atan2(delta.imag,delta.real)
        for j in range(n):
            start = complex(*a)+j*step
            end = start+step
            mid = (start+end)*.5
            z0,z1 = [b.ground_z(v.real,v.imag) for v in (start,end)]
            pitch = math.degrees(math.atan2(z1-z0,abs(step)))
            scale = math.hypot(abs(step),z1-z0)/max(size.x,size.y)*1.012
            rot = R(0,pitch,math.degrees(yaw)) if along_x else R(-pitch,0,math.degrees(yaw)-90)
            sc = V(scale,1,1) if along_x else V(1,scale,1)
            longitudinal = (center.x if along_x else center.y)*scale
            lateral = center.y if along_x else -center.x
            shift = complex(longitudinal*math.cos(math.radians(pitch)),lateral)*step/abs(step)
            offset = V(shift.real,shift.imag,longitudinal*math.sin(math.radians(pitch)))
            panels.append(u.Transform(V(mid.real,mid.imag,(z0+z1)/2-33)-offset,rot,sc))
    b._instance_actor('FO_'+p['id'],'Frankfurt/Rail',track,panels,collision=False)
    u.log_warning('TRAM panels %s %s %s'%(p['id'],len(panels),size))

for f in d['features']:
    if f['id']=='start':
        continue
    points = f.get('points') or f.get('path') or [f.get('at') or f['circle']['at']]
    for i,(x,y) in enumerate(points):
        note = tag(spawn(u.Note,V(x,y,b.ground_z(x,y)+250)),'Layout/'+f['kind'],f['id']+'_'+str(i))
        note.set_editor_property('text',f.get('label',f['id']))
for fid,resource in [('res_radix','Radixite/Resource_Radixite_Crystal_LargeWithGrowth'),
                     ('res_metal','Metal/Resource_Metal_Rails')]:
    x,y = b.feature(fid)['at']
    cls = u.EditorAssetLibrary.load_blueprint_class('/Game/RTS_Survival/Blueprints/Resources/ChildBps/'+resource)
    tag(spawn(cls,V(x,y,b.ground_z(x,y))),'Resources',fid)
sys.path.insert(0,str(root/'Source/Tools/TramMap'))
import detail
detail.place(b)
import gardens
gardens.place(b)
import ruin_decals
ruin_decals.place(b)
u.SystemLibrary.execute_console_command(b.world(),'RebuildNavigation')
if u.EditorAssetLibrary.does_asset_exist(target) or not u.EditorLoadingAndSavingUtils.save_map(b.world(),target):
    raise RuntimeError('save failed')
u.log_warning('TRAM SAVED '+str(len(b.all_actors())))
