"""Run with desktop Python before build.py. Unreal coordinates are cm, rows run east."""
import json
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter

root = Path(__file__).resolve().parents[3]
out = root / 'Saved/TramMap'
out.mkdir(parents=True, exist_ok=True)
d = json.loads((root/'MapDesigner/FrankfurtOder/tram_city_B.layout.json').read_text(encoding='utf8'))
features = {f['id']: f for f in d['features']}
hx, hy = d['bounds']['half_size']
d['bounds'] = dict(xmin=-hx, xmax=hx, ymin=-hy, ymax=hy)
d['features'].append(dict(id='start', points=[features['hq']['at']]))
d['landscape'] = dict(components_x=16, components_y=16, quads_per_component=63,
                      quad_cm=100, corner=[-50400]*2, size_x=100800, size_y=100800,
                      verts_x=1009, verts_y=1009)
y,x = np.mgrid[-50400:50401:100,-50400:50401:100].astype(float)
clip = lambda a: np.clip(a,0,1)
h = 1800*clip((-20300-y)/4000)
paint = Image.new('L', h.shape, 0)
draw = ImageDraw.Draw(paint)
def uv(p):
    return tuple(round(v/100)+504 for v in p)

for r in d['regions']:
    k = r['look']
    ink = dict(meadow=3,scrub=3,airfield=3,crater=4,cobble=2,depot=2,shelf=1,
               hillside=3,mud_bank=4,water=4).get(k,0)
    if 'polygon' in r:
        draw.polygon(list(map(uv,r['polygon'])),ink)
    elif 'rect' in r:
        a = r['rect']
        c = complex(*a['at'])
        rot = np.exp(1j*np.deg2rad(a['yaw']))
        pts = [c+rot*complex(i*a['size'][0],j*a['size'][1])/2
               for i,j in [(-1,-1),(1,-1),(1,1),(-1,1)]]
        draw.polygon([uv((p.real,p.imag)) for p in pts],ink)
    elif 'blob' in r:
        a,b = r['blob']['at']
        radius = r['blob']['r']
        draw.ellipse([uv((a-radius,b-radius)),uv((a+radius,b+radius))],ink)
        if k=='crater':
            h -= 125*clip(1-((x-a)**2+(y-b)**2)/radius**2)**2
    else:
        draw.line(list(map(uv,r['line'])),ink,round(r['width']/100))
        if k=='water':
            river = np.abs(y-np.interp(x,*zip(*r['line'])))

for f in (features['tram_ramp'], features['lane_ramp_f']):
    pts = np.array(f['path'])
    ds = np.linalg.norm(np.diff(pts,axis=0),axis=1)
    best = np.full_like(h,np.inf)
    along = np.zeros_like(h)
    for i,((a,b),(u,v),length) in enumerate(zip(pts,np.diff(pts,axis=0),ds)):
        t = clip(((x-a)*u+(y-b)*v)/length**2)
        dist = np.hypot(x-a-u*t,y-b-v*t)
        along = np.where(dist<best,ds[:i].sum()+length*t,along)
        best = np.minimum(best,dist)
    h += (1800*(1-along/ds.sum())-h)*clip((f['width']/2+1300-best)/1200)
    draw.line(list(map(uv,pts)),2,round(f['width']/100))
for p in d['paths']:
    if p['kind']!='rail':
        draw.line(list(map(uv,p['points'])),2 if p['kind']=='road' else 1,round(p['width']/100),joint='curve')
# The continuous landscape supplies the bridge driving surface.
bridge = abs(x-(8500+(y-29000)*500/7800))
h -= 750*clip((2950-river)/550)*clip((bridge-700)/400)
h = gaussian_filter(h,0.65)
layers = ['BerlinRubble','BerlinAsh','BerlinCobble','BerlinScrub','BerlinMud']
weights = np.stack([gaussian_filter((np.asarray(paint)==i).astype(float),1.25) for i in range(5)])
noise = gaussian_filter(np.random.default_rng(4).random(h.shape),3)
weights *= .82
weights[1] += .3*noise
weights[0] += .18-.3*noise
weights = np.diff(np.rint(weights.cumsum(axis=0)*255),axis=0,prepend=0).astype('uint8')
assert (weights.sum(axis=0)==255).all()
def raw(name,data):
    path = out/name
    data.tofile(path)
    return str(path)
d['layers'] = layers
d['files'] = dict(height=raw('terrain.r16',np.rint(32768+h*1.28).astype('<u2')),
                  layers={n:raw(n+'.r8',w) for n,w in zip(layers,weights)})
(out/'layout.json').write_text(json.dumps(d))
print(out,h.min(),h.max())
