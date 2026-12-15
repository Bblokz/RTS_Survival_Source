"""Batch scenery using project meshes and their assigned materials."""
from collections import defaultdict
import math
import random
import unreal as u

V, R = u.Vector, u.Rotator
game = '/Game/RTS_Survival/'
env = game+'Blueprints/Environment/'
berlin = env+'Berlin/'
trees = game+'Meshes/Nature/Trees/DeadTrees/'
camp = '/Game/MilitaryBaseCamp/Meshes/SM_'
brick = '/Game/DBK/Models/Rubble/Brick/DBK_Brick_Rubble_'
wire = berlin+'Ambient/Dressing/SM_BerlinAmb_WireSpan_B'


def place(b):
    b.require_map()
    b.clear_prefix('FO_Detail_')
    rng = random.Random(1948)
    rand = rng.uniform
    batches = defaultdict(list)
    assets = {}

    def add(key,p,yaw=0,height=None,sink=0,width=None):
        if key not in assets:
            assets[key] = u.load_asset(key)
            if not assets[key]:
                raise RuntimeError(key)
        box = assets[key].get_bounding_box()
        size = box.max-box.min
        factor = height/max(1,size.z) if height else width/max(size.x,size.y)
        center = (box.min+box.max)*.5
        pos = p-complex(center.x,center.y)*factor*complex(math.cos(yaw),math.sin(yaw))
        z = b.ground_z(p.real,p.imag)-sink-box.min.z*factor
        batches[key].append(u.Transform(V(pos.real,pos.imag,z),R(0,0,math.degrees(yaw)),V(factor,factor,factor)))

    def cable(a,z,c,h):
        diff = c-a
        rot = R(math.degrees(math.atan2(h-z,abs(diff))),0,math.degrees(math.atan2(diff.imag,diff.real))+90)
        batches[wire].append(u.Transform(V(a.real,a.imag,z),rot,V(1,math.hypot(abs(diff),h-z)/1000,1)))

    # Cross suspension at each change of direction and every 20 m along the line.
    pts = [complex(*v) for v in b.path('tram_line')['points']]
    last = None
    for i,(a,c) in enumerate(zip(pts,pts[1:])):
        tangent = (c-a)/abs(c-a)
        n = math.ceil(abs(c-a)/2000)
        for j in range(n+int(c==pts[-1])):
            mid = a+(c-a)*j/n
            z = b.ground_z(mid.real,mid.imag)+620
            if last:
                cable(*last,mid,z)
            last = (mid,z)
            ends = []
            for side in (-1,1):
                p = mid+side*1j*tangent*(655 if mid.imag>30000 else 865)
                foot = b.ground_z(p.real,p.imag)
                add(berlin+'LeitturmRelay/SM_LTR_PhonePole',p,math.atan2(tangent.imag,tangent.real),z-foot+115,35)
                ends.extend((p,z+42))
            cable(*ends)

    for r in b.LAYOUT['regions']:
        if r['id'].startswith('blk_') and 'polygon' in r:
            poly = [complex(*q) for q in r['polygon']]
            mid = sum(poly)/4
            for a,c in zip(poly,poly[1:]+poly[:1]):
                for _ in range(3):
                    anchor = a+(c-a)*rand(.1,.9)
                    anchor += (mid-anchor)*rand(.03,.16)
                    for _ in range(rng.randint(3,8)):
                        p = anchor+complex(rand(-175,175),rand(-175,175))
                        add(brick+rng.choice('ABCD'),p,rand(0,6.28),sink=5,width=rand(65,260))
                if rng.random()<.42:
                    add(trees+'SM_RTS_DeadTree_'+rng.choice('123'),(a+c)/2,rand(0,6.28),rand(380,890),48)
        if r['look']=='crater':
            for j in range(22):
                t = rand(0,6.28)
                p = complex(*r['blob']['at'])+complex(math.cos(t),math.sin(t))*r['blob']['r']*rand(.75,1.2)
                add(brick+rng.choice('ABCD'),p,t,sink=8,width=rand(90,230))

    # Willow groups mark the river bends. Keep the bridge approaches clear.
    line = b.region('oder')['line']
    for (x,y),(xx,yy) in zip(line,line[1:]):
        for _ in range(12):
            t = rand(0,1)
            bank = complex(x+(xx-x)*t,y+(yy-y)*t)
            if abs(bank.real-9000)<2300:
                continue
            side = rng.choice([-1,1])
            for j in range(rng.randint(2,5)):
                p = bank+complex(rand(-550,550),side*rand(2990,3540))
                add(trees+'DeadWillows/SM_DeadWillow_'+rng.choice('12345'),p,rand(0,6.28),rand(330,1030),45)
    for x,y in b.feature('forge_pads')['points']:
        add(env+'IntroMission/LandingField/SM_LandingPad_Soviet',complex(x,y),width=2100,sink=-4)
    add(berlin+'Boulevard/SM_BLV_WindSock',complex(-11200,27700),1.1,510,10)
    for x,y in [(-18100,-13700),(-11800,-15100),(-13900,-10900),(-19400,23000),
                (-10800,24000),(13500,-37100),(10400,29900),(7200,29700),(-6200,800)]:
        for i in range(4):
            for j in range(rng.randint(2,4)):
                key = rng.choice(['CrateSmall','CrateBig','WoodPallet','Barrel'])
                add(camp+key,complex(x+i*170,y+j*165),rand(-.18,.18),width=82 if key=='Barrel' else 148)
    for idx,(key,items) in enumerate(batches.items()):
        asset = assets.get(key) or u.load_asset(key)
        b._instance_actor('FO_Detail_'+asset.get_name(),'Frankfurt/Detail',asset,items,collision=False)
    u.log_warning('TRAM scenery %d instances in %d groups'%(sum(map(len,batches.values())),len(batches)))
