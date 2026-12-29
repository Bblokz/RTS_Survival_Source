"""hang_look.py: reads hang_raw.json (hang_count.py) and sections.json; which thing hangs on which section, and is it tied to that house?"""
import json, collections
R='D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/fall/'
d=json.load(open(R+'hang_raw.json')); S=json.load(open('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisHaussmann/sections.json'))
def inv(q,v):
    x,y,z,w=-q[0],-q[1],-q[2],q[3]; tx=2*(y*v[2]-z*v[1]); ty=2*(z*v[0]-x*v[2]); tz=2*(x*v[1]-y*v[0])
    return [v[0]+w*tx+y*tz-z*ty, v[1]+w*ty+z*tx-x*tz, v[2]+w*tz+x*ty-y*tx]
def boxd(b,p): return sum(max(b[i]-p[i],0,p[i]-b[i+3])**2 for i in range(3))**.5
H=[h for h in d['houses'] if h['meshes'] and h['meshes'][0].replace('SM_ParisHaus_','') in S]
for i in d.get('walls',[]): H.append(dict(i,tags=i['tags'],back=True))
kinds=collections.Counter(h['meshes'][0] for h in H); print('houses with sections',len(H),'of',len(d['houses']),'back',sum('back' in h for h in H))
skip=('MARK_','ROAD_','BELT_','END_','SKIRT_','PNAV_','FOOT_','YARD_','KERB_','RIM_','STRIP_','HAZE_','EDGE_','BACK_','RVT','Recast','RTS_','Boundary','Paris_Land','PAR_SEINEKIT','PAR_MISSION','PARIS_','PAR_LANDMARKS','Post','Sky','Sun','Player')
out=collections.defaultdict(list)
for o in d['others']:
    if o['label'].startswith(skip): continue
    best=None
    for h in H:
        if abs(h['at'][0]-o['at'][0])>2600 or abs(h['at'][1]-o['at'][1])>2600: continue
        p=inv(h['q'],[(a-b)/s for a,b,s in zip(o['at'],h['at'],h['s'])])
        for n,s in enumerate(S[h['meshes'][0].replace('SM_ParisHaus_','')]['sections']):
            dist=boxd(s['bounds'],p)
            if best is None or dist<best[0]: best=(dist,h,n,p)
    key='_'.join(o['label'].split('_')[:3]).rstrip('0123456789') if o['label'].startswith('PAR') else o['label']
    keys={t[7:] for t in o['tags'] if t.startswith('SpotOf_')}
    if best is None or best[0]>250: out[key].append(('far',None,o)); continue
    tied=any(t[9:] in keys for t in best[1]['tags'] if t.startswith('SpotHost_'))
    out[key].append(('tied' if tied else ('OTHER HOST' if keys else 'untied'),best,o))
for k,v in sorted(out.items()):
    c=collections.Counter(x[0] for x in v); print(k,dict(c))
    for s,b,o in v:
        if s in('untied','OTHER HOST') and b[3][2]>150: print('    HIGH %s %s up=%.0f cm dist=%.0f %s %s sec %d'%(o['label'],s,b[3][2],b[0],b[1]['label'],b[1]['meshes'][0][13:],b[2]))
comp=[(h['label'],s) for h in d['houses'] for s in h['spots'] if s[2]]; print('tagged components on houses',len(comp),comp[:3])
