"""Build Ger_UralShieldWall from the mission layout and prepare_terrain output in the editor."""
import array
import json
import math
import sys
from functools import lru_cache
from pathlib import Path

import unreal as ue
import ural_material

ROOT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
sys.path.insert(0,str(ROOT / "Source/Tools/OreMountainsMap"))
import ore_map_build as common

DATA = ROOT / "Saved/UralShieldWall"
MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_UralShieldWall"
LAYOUT = json.loads((ROOT/"MapDesigner/maps/ural_shield_wall.layout.json").read_text(encoding="utf8"))
META = json.loads((DATA/"terrain.json").read_text())
CAT = json.loads((ROOT/"MapDesigner/catalog/catalog.json").read_text(encoding="utf8"))
REGIONS = {r["id"]:r for r in LAYOUT["regions"]}
FEATURES = {f["id"]:f for f in LAYOUT["features"]}
HEIGHT = array.array("H",(DATA/"height.r16").read_bytes())
ACTORS = ue.get_editor_subsystem(ue.EditorActorSubsystem)
V = ue.Vector
R = ue.Rotator
WALL = "/Game/RTS_Survival/Cinematics/Intro1976/UralShield/SM_UralShield_"
TRACK = "/Game/RTS_Survival/Meshes/Civilian/Rails/SM_RTS_Railway_Track_01"
CUBE = "/Engine/BasicShapes/Cube"
CONCRETE = "/Game/RTS_Survival/WorldCampaign/MapObjects/Missions/Story/Shared/M_WorldPiece_Concrete"
def copy_template():
    """Save a new mission copy of the open RTS_ToCopyMap. Open the result before initialize()."""
    if ue.EditorAssetLibrary.does_asset_exist(MAP):
        return MAP
    template="/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap"
    current=ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    assert current.get_path_name().split(".")[0]==template
    assert not ue.EditorLoadingAndSavingUtils.get_dirty_map_packages()
    assert ue.EditorLoadingAndSavingUtils.save_map(current,MAP)
    return MAP

def world():
    w = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().split(".")[0] == MAP, w.get_path_name()
    return w

def save():
    assert ue.EditorLoadingAndSavingUtils.save_packages([world().get_outermost()], False)

def terrain_z(x,y):
    nx,ny = [n*63+1 for n in META["components"]]
    fx,fy = [min(max((p-c)/s,0),n-1.000001) for p,c,s,n in zip((x,y),META["corner"],META["scale"],(nx,ny))]
    i,j = int(fx),int(fy)
    u,v = fx-i,fy-j
    def h(a,b): return (HEIGHT[b*nx+a]-32768)/1.28
    return (1-v)*((1-u)*h(i,j)+u*h(i+1,j))+v*((1-u)*h(i,j+1)+u*h(i+1,j+1))

def initialize():
    world()
    mat = ural_material.build()
    # Use the template's gameplay actor whitelist and its existing landscape collision profile.
    if any(a.get_actor_label()=="Ural_Landscape" for a in ACTORS.get_all_level_actors()):
        raise RuntimeError("The Ural terrain is already built")
    original_map = common.MAP_PATH
    try:
        common.MAP_PATH = MAP
        common.step_strip()
    finally:
        common.MAP_PATH = original_map
    old = next(a for a in ACTORS.get_all_level_actors() if isinstance(a,ue.Landscape))
    body,phys = old.get_editor_property("body_instance"),old.get_editor_property("default_phys_material")
    layers = ["GrassCastle","SlateScree","DarkEarth","GraySand"]
    infos = [ue.load_asset(common.LAYER_INFOS[name]) for name in layers]
    assert all(infos)
    ACTORS.destroy_actor(old)
    cx,cy = META["corner"]
    dx,dy = META["scale"]
    ls = ue.RTSShortsLandscapeLibrary.create_painted_landscape(world(),V(cx,cy,0),V(dx,dy,100),
            *META["components"],63,mat,str(DATA/"height.r16"),infos,[str(DATA/(n+".r8")) for n in layers],"Ural_Landscape")
    assert ls
    ls.set_editor_property("body_instance",body)
    if phys: ls.set_editor_property("default_phys_material",phys)
    ls.set_actor_label("Ural_Landscape")
    ls.set_folder_path("Ural/Terrain")
    # Fit the inherited boundary blockers and navigation bounds in world coordinates.
    (x,y),(hx,hy) = LAYOUT["bounds"]["centre"],LAYOUT["bounds"]["half_size"]
    start = FEATURES["hq"]["at"]
    borders = []
    for a in ACTORS.get_all_level_actors():
        name = a.get_class().get_name()
        if name == "NavMeshBoundsVolume":
            common._set_box(a,x,y,2200,hx+200,hy+200,5500)
            ue.NavigationSystemV1.get_navigation_system(world()).on_navigation_bounds_updated(a)
        elif name == "BlockingVolume": borders.append(a)
        elif name in ("PlayerStart","RTS_PLayerStart_C"):
            a.set_actor_location(V(*start,terrain_z(*start)+100),False,False)
        elif name == "BP_FogOfWar_Manager_C":
            a.set_actor_location(V(x,y,100),False,False)
            a.set_editor_property("map_extent",max(hx,hy))
    for a,(bx,by,ex,ey) in zip(sorted(borders,key=lambda a:a.get_actor_label()),[
            (x+hx+600,y,600,hy+1200),(x-hx-600,y,600,hy+1200),
            (x,y+hy+600,hx+1200,600),(x,y-hy-600,hx+1200,600)]):
        common._set_box(a,bx,by,3500,ex,ey,8000)
    rvts = []
    for asset in ("RVT_Environment","RVT_Height"):
        tex = ue.load_asset(common.RVT_ROOT+asset)
        vol = ACTORS.spawn_actor_from_class(ue.RuntimeVirtualTextureVolume,V(cx,cy,-2000))
        vol.set_actor_scale3d(V(hx*2,hy*2,9000))
        vol.set_actor_label("Ural_"+asset)
        vol.set_folder_path("Ural/Terrain")
        comp=vol.get_component_by_class(ue.RuntimeVirtualTextureComponent)
        comp.set_editor_property("virtual_texture",tex)
        comp.set_editor_property("bounds_align_actor",ls)
        rvts.append(tex)
    ls.set_editor_property("runtime_virtual_textures",rvts)
    ls.set_editor_property("virtual_texture_render_pass_type",ue.RuntimeVirtualTextureMainPassType.ALWAYS)
    save()
    print("Landscape",ls.get_actor_bounds(False),ls.get_target_layer_names())

def named(actor,label,folder):
    assert actor, label
    actor.set_actor_label(label)
    actor.set_folder_path("Ural/"+folder)
    return actor

def clear(folder):
    world()
    prefix="Ural/"+folder
    for a in ACTORS.get_all_level_actors():
        f=str(a.get_folder_path())
        if f==prefix or f.startswith(prefix+"/"): ACTORS.destroy_actor(a)

def prop(path,label,xy,z,yaw,folder):
    obj = ue.load_asset(path)
    if not obj: raise ValueError(path)
    return named(ACTORS.spawn_actor_from_object(obj,V(*xy,z),R(0,0,yaw)),label,folder)

def slab(label,xy,z,size,yaw,folder):
    a=prop(CUBE,label,xy,z+size[2]/2,yaw,folder)
    a.set_actor_scale3d(V(*(v/100 for v in size)))
    a.static_mesh_component.set_material(0,ue.load_asset(CONCRETE))
    return a

def offset(xy,base,yaw):
    c,s=math.cos(math.radians(yaw)),math.sin(math.radians(yaw))
    return [base[0]+c*xy[0]-s*xy[1],base[1]+s*xy[0]+c*xy[1]]

def fit_transform(mesh,xy,z,yaw,length,width,height):
    box=mesh.get_bounding_box()
    size=box.max-box.min
    mid=(box.min+box.max)*.5
    sx,sy=length/size.x,width/size.y
    if size.y>size.x:
        yaw-=90
        sx,sy=width/size.x,length/size.y
    sz=height/size.z
    px,py=offset([-mid.x*sx,-mid.y*sy],xy,yaw)
    return ue.Transform(location=V(px,py,z-box.min.z*sz),rotation=R(0,0,yaw),scale=V(sx,sy,sz))

def segments(points):
    for a,b in zip(points,points[1:]):
        dx,dy=b[0]-a[0],b[1]-a[1]
        length=math.hypot(dx,dy)
        if length>1: yield a,b,length,math.degrees(math.atan2(dy,dx))

def along(a,b,t):
    return [a[i]+t*(b[i]-a[i]) for i in range(2)]

def rails():
    clear("Railways")
    mesh=ue.load_asset(TRACK)
    box=mesh.get_bounding_box()
    size=box.max-box.min
    natural=max(size.x,size.y)
    for p in LAYOUT["paths"]:
        if p["kind"]!="rail": continue
        groups=[]
        for a,b,length,yaw in segments(META["paths"][p["id"]]):
            n=max(1,round(length/natural))
            for i in range(n):
                xy=along(a,b,(i+.5)/n)
                groups.append(fit_transform(mesh,xy,terrain_z(*xy)+box.min.z,yaw,length/n,min(size.x,size.y),size.z))
        common._instance_actor("Ural_"+p["id"],"Ural/Railways",mesh,groups,False)
    stop=FEATURES["battery_rail_stop"]["at"]
    z=terrain_z(*stop)+box.max.z
    for side in (-1,1):
        slab("Artillery buffer pedestal", [stop[0]+side*95,stop[1]],z,[55,170,100],0,"Railways")
    slab("Artillery siding buffer beam",stop,z+90,[300,48,38],0,"Railways")
    f=FEATURES["railway_artillery"]
    named(ACTORS.spawn_actor_from_class(ue.TargetPoint,V(*f["at"],terrain_z(*f["at"])+50)),f["label"]+" berth","Railways")
    save()

CROWN = 1800
GATE_BP = "/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/Gates/BP_RusWallGateC"

def shield():
    clear("Shield")
    path=META["paths"]["shield"]
    mesh=ue.load_asset(WALL+"Segment")
    gates=[f for f in FEATURES.values() if f["kind"]=="gate"]
    spans=list(segments(path))
    openings={}
    for f in gates:
        gx,gy=f["at"]
        candidates=[]
        for i,(a,b,length,yaw) in enumerate(spans):
            t=min(1,max(0,((gx-a[0])*(b[0]-a[0])+(gy-a[1])*(b[1]-a[1]))/length**2))
            candidates.append((math.dist(along(a,b,t),(gx,gy)),i,t))
        _,i,t=min(candidates)
        openings[i]=(f,t)
    pieces=[]
    for i,(a,b,length,yaw) in enumerate(spans):
        intervals=[(0,1)]
        if i in openings:
            gate,t=openings[i]
            width=gate["width"]
            intervals=[(0,t-width/(2*length)),(t+width/(2*length),1)]
            at=along(a,b,t)
            z=terrain_z(*at)
            g=prop(GATE_BP,gate["label"],at,z,yaw,"Shield/Gates")
            # Align the gate span to the gap using the actual local blueprint bounds.
            g.set_actor_rotation(R(0,0,0),False)
            origin,extent=g.get_actor_bounds(False)
            gate_yaw=yaw if extent.x>=extent.y else yaw-90
            sf=width/(2*max(extent.x,extent.y))
            g.set_actor_scale3d(V(sf,sf,min(sf,(CROWN-75)/(2*max(1,extent.z)))))
            g.set_actor_rotation(R(0,0,gate_yaw),False)
            slab(gate["label"]+" crown crossing",at,z+CROWN-80,[width+100,640,80],yaw,"Shield/Gates")
        for lo,hi in intervals:
            if hi<=lo: continue
            run=(hi-lo)*length
            n=max(1,math.ceil(run/3000))
            for j in range(n):
                xy=along(a,b,lo+(hi-lo)*(j+.5)/n)
                pieces.append(fit_transform(mesh,xy,terrain_z(*xy)-30,yaw,run/n+16,2001,CROWN+30))
    common._instance_actor("Ural Shield curtain","Ural/Shield",mesh,pieces,True)
    save()

def base_positions():
    clear("Bases")
    for base in LAYOUT["bases"]:
        name=base["id"]
        folder="Bases/"+name
        origin=base["at"]
        yaw=base.get("yaw",0)
        z=terrain_z(*origin)
        top=None
        if "wall_garrison" in base:
            poly=REGIONS[base["wall_garrison"]["deck"]]["polygon"]
            center=[sum(p[i] for p in poly)/len(poly) for i in (0,1)]
            slab(name+" tower",center,z,[4200,4400,CROWN],yaw,folder)
            top=z+CROWN
        if "wall_pillar" in base:
            pillar=base["wall_pillar"]
            h=CROWN-pillar["deck_below_crown_cm"]
            slab(name+" pier",origin,z,[pillar["depth_cm"]*.68,pillar["frontage_cm"]*.65,h-100],yaw,folder)
            slab(name+" deck",origin,z+h-100,[pillar["depth_cm"],pillar["frontage_cm"],100],yaw,folder)
            top=z+h
            foot=pillar["ladder"]["foot_local_cm"]
            end=pillar["ladder"]["top_local_cm"]
            dy=pillar["deck_below_crown_cm"]
            for side in (-1,1):
                xy=offset([foot[0],foot[1]+side*32],origin,yaw)
                slab(name+" ladder stile",xy,top,[8,8,dy+60],yaw,folder)
            for step in range(1,11):
                xy=offset(foot,origin,yaw)
                slab(name+" rung",xy,top+step*dy/10,[10,68,6],yaw,folder)
            slab(name+" landing",offset(along(foot,end,.5),origin,yaw),top+dy-10,[abs(end[0]-foot[0])+30,85,10],yaw,folder)
            for i,unit in enumerate(pillar["crew"]):
                path=find_package(unit["actor"])
                xy=offset(unit["at"],origin,yaw)
                prop(path,name+" crew "+str(i+1),xy,top+92,yaw,folder)
        for i,item in enumerate(base["objects"]):
            xy=offset(item["at"],origin,yaw)
            label=name+" "+item["asset"]+" "+str(i+1)
            prop(CAT[item["asset"]]["path"],label,xy,terrain_z(*xy) if top is None else top,yaw+item.get("yaw",0),folder)
    save()

@lru_cache()
def find_package(name):
    if name in CAT: return CAT[name]["path"]
    hits=list((ROOT/"Content/RTS_Survival").rglob(name+".uasset"))
    if len(hits)!=1: raise ValueError((name,hits))
    return "/Game/"+hits[0].relative_to(ROOT/"Content").with_suffix("").as_posix()

def airfield():
    clear("Airfield")
    for f in FEATURES.values():
        if "landing_pad" not in f: continue
        pad=f["landing_pad"]
        xy=REGIONS[f["at"]]["rect"]["at"]
        a=prop(pad["mesh"],"Landing pad "+pad["station"],xy,terrain_z(*xy)+2,pad["yaw"],"Airfield")
        for i,material in enumerate(a.static_mesh_component.get_materials()):
            slot=material.get_name() if material else ""
            if "LandingPad" in slot and "Glass" not in slot and "Lamp" not in slot:
                a.static_mesh_component.set_material(i,ue.load_asset(pad["surface_material"]))
    p=next(p for p in LAYOUT["paths"] if p["id"]=="transport_perimeter")
    cls=ue.EditorAssetLibrary.load_blueprint_class(p["asset"])
    probe=ACTORS.spawn_actor_from_class(cls,V(0,0,-10000))
    try:
        c=next(c for c in probe.get_components_by_class(ue.StaticMeshComponent) if c.static_mesh)
        box=c.static_mesh.get_bounding_box()
        loc=c.get_editor_property("relative_location")
        x0,x1=box.min.x+loc.x,box.max.x+loc.x
    finally: ACTORS.destroy_actor(probe)
    for a,b,length,yaw in segments(META["paths"][p["id"]]):
        n=max(1,round(length/(x1-x0)))
        scale=length/(n*(x1-x0))
        for j in range(n):
            xy=along(a,b,j/n-x0*scale/length)
            actor=named(ACTORS.spawn_actor_from_class(cls,V(*xy,terrain_z(*xy)),R(0,0,yaw)),"Airfield wire fence","Airfield")
            actor.set_actor_scale3d(V(scale,1,1))
    save()

def stations():
    clear("Stations")
    gantry="/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/AssemblyYard/Cranes/GantryRear/SK_AssemblyYard_GantryRear"
    for f in FEATURES.values():
        if "station" in f:
            st=f["station"]
            rect=REGIONS[st["platform"]]["rect"]
            xy=rect["at"]
            slab(st["name"]+" loading platform",xy,terrain_z(*xy),[*rect["size"],100],0,"Stations")
        if "freight_gantry" in f:
            a,b=f["freight_gantry"]["span_ends"]
            xy=along(a,b,.5)
            g=prop(gantry,f["label"],xy,terrain_z(*xy),0,"Stations")
            origin,ext=g.get_actor_bounds(False)
            length=math.dist(a,b)
            scale=length/(2*max(ext.x,ext.y))
            yaw=0 if ext.x>ext.y else 90
            offset_xy=offset([-(origin.x-xy[0])*scale,-(origin.y-xy[1])*scale],xy,yaw)
            g.set_actor_rotation(R(0,0,yaw),False)
            g.set_actor_scale3d(V(scale,scale,scale))
            g.set_actor_location(V(*offset_xy,terrain_z(*xy)-(origin.z-ext.z-terrain_z(*xy))*scale),False,False)
    save()

def landmarks():
    clear("Landmarks")
    for f in FEATURES.values():
        if f["kind"]=="resource":
            bp="Resource_Metal_Ore_Glaskopf" if f["resource"]=="metal" else "Resource_Radixite_Crystal_Large"
            prop(find_package(bp),f["label"],f["at"],terrain_z(*f["at"]),0,"Landmarks")
        elif f.get("asset")=="Rus_AnitTank_LightMineField":
            bp=find_package(f["asset"])
            for i,xy in enumerate(f["points"]):
                prop(bp,f["label"]+" "+str(i+1),xy,terrain_z(*xy),0,"Landmarks")
        elif f["kind"] in ("landmark","trigger","capture","enemy_base","wreck") and isinstance(f.get("at"),list) and not any(k in f for k in ("station","freight_gantry","berth")):
            xy=f["at"]
            named(ACTORS.spawn_actor_from_class(ue.TargetPoint,V(*xy,terrain_z(*xy)+80)),f["label"],"Landmarks")
    xy=FEATURES["railhead"]["at"]
    slab("Gustav firing platform",xy,terrain_z(*xy),[3000,5500,90],0,"Landmarks")
    save()

def scenery():
    clear("Scenery")
    for i,suffix in enumerate("ABCD"):
        mesh=ue.load_asset("/Game/RTS_Survival/Blueprints/Environment/FrozenLake/WinterLarch/Meshes/SM_FrozenLake_WinterLarch_"+suffix)
        trees=[ue.Transform(location=V(x,y,terrain_z(x,y)),rotation=R(0,0,yaw),scale=V(s,s,s))
               for x,y,yaw,s in META["trees"][i::4]]
        if trees: common._instance_actor("Ural larch "+suffix,"Ural/Scenery",mesh,trees,True)
    pool=REGIONS["tundra_pool"]["blob"]
    xy=pool["at"]
    water=prop("/Engine/BasicShapes/Plane","Tundra pool",xy,-115,0,"Scenery")
    side=2*pool["r"]*1.3
    water.set_actor_scale3d(V(side/100,side/100,1))
    water.static_mesh_component.set_material(0,ue.load_asset("/Game/RTS_Survival/StarterContent/Materials/M_Water_Lake"))
    water.static_mesh_component.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)
    runway=FEATURES["strip"]
    a,b=runway["ends"]
    meshdir="/Game/RTS_Survival/Meshes/PresetRegion_PlayerStart/AirfieldGround/"
    for i,suffix in enumerate(("2_Threshold","3_AimPoint","4_Center","4_Center","4_Center","4_Center","3_AimPoint","2_Threshold")):
        xy=along(a,b,(i+.5)/8)
        actor=prop(meshdir+"SM_Runway_"+suffix,"Polar runway "+str(i+1),xy,terrain_z(*xy)+2,0,"Scenery")
        mesh=actor.static_mesh_component.static_mesh
        h=max(1,mesh.get_bounding_box().max.z-mesh.get_bounding_box().min.z)
        transform=fit_transform(mesh,xy,terrain_z(*xy)+3,90 if i<4 else -90,math.dist(a,b)/8,runway["width"],h)
        actor.set_actor_transform(transform,False,True)
    cabin="/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/PostApo/Meshes/SM_Scorch_Cabin"
    for i,(dx,dy,yaw) in enumerate(((-950,-680,15),(520,1150,-78),(1050,-730,150))):
        xy=offset([dx,dy],FEATURES["miners"]["at"],0)
        prop(cabin,"Free Miners quarters "+str(i+1),xy,terrain_z(*xy),yaw,"Scenery")
    for i,key in enumerate(("raid_one","raid_two","raid_three")):
        xy=FEATURES[key]["at"]
        wreck="/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Meshes/SM_Destroyed_T34Hull_1"
        if key=="raid_two":
            wreck="/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/SovietTanker/Meshes/SM_Destroyed_SovietTanker"
        prop(wreck,FEATURES[key]["label"]+" wreckage",xy,terrain_z(*xy),28+i*71,"Scenery")
    save()

def daylight():
    world()
    for a in ACTORS.get_all_level_actors():
        if isinstance(a,ue.DirectionalLight):
            a.light_component.set_intensity(5.0)
            a.light_component.set_light_color(ue.LinearColor(1,.94,.84,1))
            a.light_component.set_editor_property("atmosphere_sun_light",True)
            a.set_actor_rotation(R(0,-42,-128),False)
        elif isinstance(a,ue.SkyLight):
            c=a.light_component
            c.set_editor_property("source_type",ue.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
            c.set_editor_property("cubemap",ue.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
            c.set_intensity(1.3)
            c.set_light_color(ue.LinearColor(.84,.90,1,1))
            c.recapture_sky()
        elif isinstance(a,ue.ExponentialHeightFog):
            a.component.set_fog_density(.004)
            a.component.set_fog_inscattering_color(ue.LinearColor(.51,.62,.68,1))
            a.component.set_fog_max_opacity(.24)
        elif isinstance(a,ue.PostProcessVolume):
            p=ue.PostProcessSettings()
            p.set_editor_property("override_auto_exposure_bias",True)
            p.set_editor_property("auto_exposure_bias",.5)
            a.set_editor_property("settings",p)
    if not any(isinstance(a,ue.SkyAtmosphere) for a in ACTORS.get_all_level_actors()):
        named(ACTORS.spawn_actor_from_class(ue.SkyAtmosphere,V()),"Ural sky","Terrain")
    save()

def crown():
    clear("Walkway")
    transforms=[]
    for a,b,length,yaw in segments(META["paths"]["shield"]):
        xy=along(a,b,.5)
        transforms.append(ue.Transform(location=V(*xy,terrain_z(*xy)+CROWN-10),rotation=R(0,0,yaw),
                                       scale=V((length+95)/100,6,.2)))
    deck=common._instance_actor("Shield crown patrol walkway","Ural/Walkway",ue.load_asset(CUBE),transforms,True)
    deck.get_component_by_class(ue.HierarchicalInstancedStaticMeshComponent).set_material(0,ue.load_asset(CONCRETE))
    for base in LAYOUT["bases"]:
        if "wall_pillar" not in base: continue
        p=base["wall_pillar"]
        loc=base["at"]
        z=terrain_z(*loc)+CROWN
        nav=named(ACTORS.spawn_actor_from_class(ue.NavLinkProxy,V(*loc,z),R(0,0,base["yaw"])),
                  base["id"]+" two-way ladder","Walkway")
        link=ue.NavigationLink()
        foot,top=p["ladder"]["foot_local_cm"],p["ladder"]["top_local_cm"]
        link.left=V(foot[0]+80,foot[1],-p["deck_below_crown_cm"])
        link.right=V(top[0]-75,top[1],0)
        link.direction=ue.NavLinkDirection.BOTH_WAYS
        nav.set_editor_property("point_links",[link])
    save()

def capture(name,center,width,resolution):
    rt=ue.RenderingLibrary.create_render_target2d(world(),*resolution,ue.TextureRenderTargetFormat.RTF_RGBA8)
    rt.set_editor_property("target_gamma",2.2)
    cap=ACTORS.spawn_actor_from_class(ue.SceneCapture2D,V(*center,39000),R(0,-90,0))
    try:
        c=cap.capture_component2d
        c.set_editor_property("projection_type",ue.CameraProjectionMode.ORTHOGRAPHIC)
        c.set_editor_property("ortho_width",width)
        c.set_editor_property("texture_target",rt)
        c.set_editor_property("capture_source",ue.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        c.set_editor_property("capture_every_frame",False)
        pp=c.get_editor_property("post_process_settings")
        for k,v in (("auto_exposure_bias",1.),("auto_exposure_min_brightness",.12),("auto_exposure_max_brightness",.12)):
            pp.set_editor_property("override_"+k,True)
            pp.set_editor_property(k,v)
        c.set_editor_property("post_process_settings",pp)
        c.set_editor_property("post_process_blend_weight",1.)
        c.capture_scene()
        c.capture_scene()
        ue.RenderingLibrary.export_render_target(world(),rt,str(DATA),name+".png")
    finally:
        ACTORS.destroy_actor(cap)
        ue.RenderingLibrary.release_render_target2d(rt)

def train_routes():
    clear("Train routes")
    for p in LAYOUT["paths"]:
        if p["kind"]!="rail": continue
        points=META["paths"][p["id"]]
        # The rail tops sit 59 cm above ground and the locomotive wheel bottoms 32 cm above its pivot.
        vectors=[V(x,y,terrain_z(x,y)+27) for x,y in points]
        a=named(ACTORS.spawn_actor_from_class(ue.RoadSplineActor,vectors[0]),
                "Train route "+p["id"],"Train routes")
        spline=a.get_component_by_class(ue.SplineComponent)
        spline.set_spline_points(vectors,ue.SplineCoordinateSpace.WORLD,False)
        for i in range(len(points)):
            spline.set_spline_point_type(i,ue.SplinePointType.LINEAR,False)
        spline.update_spline()
        spline.set_editor_property("spline_has_been_edited",True)
    save()


def check_artillery_berth(preview=False):
    world()
    actors=ACTORS.get_all_level_actors()
    route=next(a for a in actors if a.get_actor_label()=="Train route battery_artillery_rail")
    spline=route.get_component_by_class(ue.SplineComponent)
    paths=META["paths"]
    points=paths["battery_artillery_rail"]
    assert len(points)==spline.get_number_of_spline_points()
    for i,xy in enumerate(points):
        v=spline.get_location_at_spline_point(i,ue.SplineCoordinateSpace.WORLD)
        assert math.dist((v.x,v.y),xy)<1
    # The three straight approaches share the south border and have the same direction.
    for path in ("battery_artillery_rail","tank_works_rail","flight_supply_rail"):
        a,b=paths[path][:2]
        assert abs(a[0]-META["corner"][0])<1 and b[0]>a[0] and a[1]==b[1]
    rect=REGIONS["battery_rail_bed"]["rect"]
    bx,by=rect["at"]
    width,length=rect["size"]
    low,high=by-length/2,by+length/2
    assert math.dist(points[-1],(bx,low))<1
    assert all(abs(px-bx)<1 for px,py in points[-3:])
    assert max(abs(terrain_z(bx,low+i*1000)-terrain_z(bx,low)) for i in range(17))<1
    assert len([a for a in actors if a.get_actor_label().startswith("Central Shield battery Rus_BXP_B4")])==2
    start=FEATURES["railway_artillery"]["at"]
    path="/Game/RTS_Survival/Blueprints/GroundVehicles/Trains/Soviet/BP_Train_Soviet_Howitzer"
    train=prop(path,"Artillery berth fit check",start,terrain_z(*start)+27,-90,"Railways")
    try:
        assert train.set_assigned_road_spline(route)
        ymin,ymax=high,low
        for c in train.get_components_by_class(ue.StaticMeshComponent):
            if not c.static_mesh: continue
            o,e,_=ue.SystemLibrary.get_component_bounds(c)
            assert abs(o.x-bx)+e.x < width/2
            ymin=min(ymin,o.y-e.y)
            ymax=max(ymax,o.y+e.y)
        assert low<ymin<ymax<high
        print("Berth %.1f m, train %.2f m, buffer clearance %.2f m, rear clearance %.2f m, route %.2f m" %
              (length/100,(ymax-ymin)/100,(ymin-low)/100,(high-ymax)/100,spline.get_spline_length()/100))
        if preview: capture("artillery_fit",(-16900,17000),19600,(1500,960))
    finally:
        ACTORS.destroy_actor(train)

