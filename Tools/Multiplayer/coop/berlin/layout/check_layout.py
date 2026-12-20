"""Offline Berlin plan. Run python check_layout.py [--write] with Pillow and numpy."""
import heapq
import itertools
import json
import math
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parents[4]
INV = SOURCE.parent / 'Saved/Multiplayer/codex/berlin/inv'
actors = json.loads((INV / 'actors.json').read_text('utf-8-sig'))
labels = {a['label']: a for a in actors}
names = {a['name']: a for a in actors}
LIMITS = [-26600, -50600, 26600, 53420]
CLEARANCE = 300
STEP = 100
HQ_HALF = 1000
HOME = [6900, -21300, 20100, -12600]


def rect(x, y, w, h=None):
	h = w if h is None else h
	return [x-w, y-h, x+w, y+h]


def overlaps(a, b):
	return all(a[k] <= b[k+2] and b[k] <= a[k+2] for k in (0, 1))


def contains(a, b):
	return all(a[k] <= b[k] <= b[k+2] <= a[k+2] for k in (0, 1))


def bounds(a):
	x, y, z = a['bo']
	w, h, height = a['be']
	px, py = a['loc'][:2]
	# Some child components were exported at world zero. Keep the local outer span.
	if max(w, h) > 900 and (abs(abs(x)-w) < 2 or abs(abs(y)-h) < 2) and min(w,h)>50:
		margin = 120 if 'Pole' in a['label'] else 250
		return rect(px, py, max(margin, 2*w-abs(px) if abs(abs(x)-w)<2 else w),
					max(margin, 2*h-abs(py) if abs(abs(y)-h)<2 else h))
	return rect(x, y, w, h)


def blocking(a):
	kind = a['cls'].split('.')[-1]
	if kind in ('Actor', 'Note', 'PlayerStart', 'RTS_PLayerStart_C', 'Landscape', 'NavMeshBoundsVolume',
				'PostProcessVolume', 'RecastNavMesh', 'RuntimeVirtualTextureVolume', 'BP_RoadSpline_C',
				'MissionDivisionEntryPoint', 'BerlinReichstagPatrolRoute', 'BerlinForgeStation'):
		return False
	if re.search('DecalActor|Niagara|Sound|Light$|^Enemy|Controller|Manager|SkySphere|FogOfWar', kind):
		return False
	if re.search('^FOL_|^SKIRT_|^AMB_Litter|^BER_Power_Slab|^SND_|^ATM_|^RT_Banner', a['label']):
		return False
	return max(a['be'][:2]) > 0 and ('Resource_' in kind or a['bo'][2]+a['be'][2] > -60)


def marker(x, y, yaw=-90):
	return dict(x=x, y=y, yaw=yaw)


def start(x, y, area, entries, alternate):
	result = dict(Camera=marker(x, y), HQ=marker(x, y), Alternate=marker(*alternate),
				  hq_footprint=rect(x, y, HQ_HALF), build_area=area, map_z='ground')
	for lane, entry, offset in zip(('Centre', 'North', 'South'), entries, (0, 2700, -2700)):
		target = x+offset, y-2950
		result[lane+'Line'] = marker(*target)
		result[lane] = marker(*entry, round(math.degrees(math.atan2(target[1]-entry[1], target[0]-entry[0])), 3))
	return result


first = start(13542, 44444, [9970, 37300, 15970, 43300],
			  [(17300, 49600), (19400, 49500), (13400, 49500)], (12800, 44900))
second = start(2300, 42900, [3650, 38700, 9650, 44700],
			   [(-3300, 49300), (-1200, 49300), (-5400, 49300)], (1850, 42500))
home = dict(volume=HOME, map_z='ground', z_half_extent=2000, HQ=marker(14900, -16100, 90),
			Building=marker(14400, -19200, 90), Metal=marker(17700, -19600, 0),
			Radixite=marker(18100, -14500, 0), TrainerExit=marker(14900, -14200, 90),
			Defence=marker(13400, -13000, 90), hq_footprint=rect(14900, -16100, HQ_HALF))
moves = {'Resource_Metal_Ore_Glaskopf_Small': (13000, 48000), 'BP_CaptureGerBunker_Flak88': (8880, 37700), 'BP_CaptureGerBunker_Flakvierling': (16600, 38800),
		 'BP_CaptureGerBunker_Flakvierling2': (850, 39300)}


def moved(a):
	x, y = moves[a['label']]
	return [v + (x, y)[k%2] - a['loc'][k%2] for k, v in enumerate(bounds(a))]


def describe(a):
	return dict(name=a['name'], label=a['label'])


def copy_group(group, offset, prefix):
	return dict(offset=offset, yaw=0, map_z='ground', actors=[
		dict(**describe(a), new_name=prefix+a['name'], loc=[round(v+d, 1) for v, d in zip(a['loc'], offset)])
		for a in group])


crater = copy_group([a for a in actors if a['label'].startswith(('RES_Start_Radixite', 'RES_Start_CraterDecal'))
					 or a['label']=='CRATER_Rim'], [-20600, -1100], 'P2_')
metal = [a for a in actors if a['label'].startswith('RES_Start_Metal')]
crater['metal'] = copy_group(metal, [-6800, -2600], 'P2_')
home['fields'] = [
	copy_group(metal, [5700, -69000], 'AI_'),
	copy_group([labels['RES_Start_Radixite_'+key] for key in ('Crater', 'Large', 'Crystal_1', 'Crystal_2', 'Point')],
			   [800, -61800], 'AI_')]
home['existing_fields'] = []
crater['excluded_ground_zero'] = [describe(a) for a in actors if a['label'].startswith(('GZC_', 'SND_CrystalHum'))]
crater['placement'] = ('Use ground at each destination. Seat the rim at grade, raise the buried dish until its lip '
	'meets grade, trace each crystal base onto the visible surface and project the seven decals from above. '
	'Keep MainMesh, Core and Niagara Smoke on the crater actor. GZC and CrystalHum belong at (-2167,-3000), outside the start.')


def group_bounds(group):
	for item in group['actors']:
		a = names[item['name']]
		if blocking(a):
			yield item['new_name'], [v+group['offset'][j%2] for j, v in enumerate(bounds(a))]


def pads(site):
	for key in ('HQ', 'Alternate'):
		yield rect(site[key]['x'], site[key]['y'], HQ_HALF)
	yield site['build_area']
	for key in ('Centre', 'North', 'South'):
		yield rect(site[key]['x'], site[key]['y'], 600)
		line = site[key+'Line']
		yield rect(line['x'], line['y'], 600, 1100)


def removals():
	zones = [rect(-13600,40920,400), *pads(first), *pads(second), moved(labels['BP_CaptureGerBunker_Flakvierling2']),
			 rect(-3300, 45500, 2800, 2550), rect(5300, 46900, 950, 800),
			 rect(2250, 41500, 1850, 1800)]
	soviet = [home['hq_footprint'], rect(14400,-19200,1100), rect(14900,-14200,600), rect(13400,-13000,400)]
	result = {}
	for a in actors:
		if not blocking(a) or a['label'] in moves or a['label']=='CRATER_Rim':
			continue
		if any(overlaps(bounds(a), zone) for zone in zones):
			result[a['name']] = 'Clear shared truck bay' if a['loc'][0]<-10000 else 'Clear deployment, construction, bunker or field footprint'
		if any(overlaps(bounds(a), zone) for zone in soviet):
			result[a['name']] = 'Clear Soviet construction and trainer access'
	hosts = [names[n] for n in result]
	for a in actors:
		if not re.search('Rubble|furndebris|debris|furn_scene|car_soot|Smoulder|Litter|rt_heapfoot|Footprint', a['folder']):
			continue
		if any(overlaps(rect(*a['loc'][:2], 220), bounds(b)) for b in hosts):
			result.setdefault(a['name'], 'Dressing of removed obstruction')
	return [dict(**describe(names[n]), reason=r) for n, r in result.items()]


def obstacles(plan):
	deleted = {a['name'] for a in plan['remove']}
	for a in actors:
		if a['name'] in deleted or not blocking(a):
			continue
		yield a['label'], moved(a) if a['label'] in moves else bounds(a)
	for group in [crater, crater['metal'], *home['fields']]:
		yield from group_bounds(group)
	for index, site in enumerate((first, second, home)):
		yield 'HQ'+str(index+1), site['hq_footprint']


def inflate(boxes, distance):
	return np.asarray(boxes) + np.array([-1, -1, 1, 1])*distance


def clear(boxes, p, q):
	# Slab test for the full closed segment, including corners.
	low, high = 0., 1.
	valid = np.ones(len(boxes), dtype=bool)
	for axis in (0, 1):
		delta = q[axis]-p[axis]
		if delta == 0:
			valid &= (boxes[:,axis] <= p[axis]) & (boxes[:,axis+2] >= p[axis])
			continue
		enter = (boxes[:,axis]-p[axis])/delta
		leave = (boxes[:,axis+2]-p[axis])/delta
		low = np.maximum(low, np.minimum(enter, leave))
		high = np.minimum(high, np.maximum(enter, leave))
	return not (valid & (low <= high)).any()


def gliders(boxes, site):
	x, y = site['HQ']['x'], site['HQ']['y']-2500
	padded = inflate(boxes, 250)
	for delta in (80, *range(181)):
		for yaw in (-90-delta, -90+delta):
			angle = math.radians(yaw)
			entry = [round(x+7000*math.cos(angle)), round(y+7000*math.sin(angle))]
			if clear(padded, entry, [x, y]):
				return dict(from_yaw=yaw, entry=entry, stop=[x, y], width=500)
	raise ValueError('No glider strip')


def grid(boxes):
	cells = np.zeros((533,1042), dtype=bool)
	for left, top, right, bottom in inflate(boxes, CLEARANCE+STEP/2):
		x, y = math.ceil((left-LIMITS[0])/STEP), math.ceil((top-LIMITS[1])/STEP)
		u, v = math.floor((right-LIMITS[0])/STEP), math.floor((bottom-LIMITS[1])/STEP)
		if u >= 0 and v >= 0:
			cells[max(0,x):u+1,max(0,y):v+1] = True
	return cells


def cell(p):
	return tuple(round((p[k]-LIMITS[k])/STEP) for k in (0, 1))


def world(p):
	return [LIMITS[k]+p[k]*STEP for k in (0, 1)]


def astar(cells, origin, goal):
	end = cell(goal)
	start_cell = cell(origin)
	assert not cells[start_cell] and not cells[end], (origin, goal)
	cost = {start_cell:0}
	parent = {}
	queue = [(0, 0, start_cell)]
	while queue:
		_, distance, current = heapq.heappop(queue)
		if current == end:
			path = [world(current)]
			while current in parent:
				current = parent[current]
				path.append(world(current))
			return path[::-1]
		if distance > cost[current]:
			continue
		x, y = current
		for dx, dy in itertools.product((-1, 0, 1), repeat=2):
			point = x+dx, y+dy
			if not (0 <= point[0] < cells.shape[0] and 0 <= point[1] < cells.shape[1]):
				continue
			d = distance + math.hypot(dx, dy)
			if cells[point] or cost.get(point, math.inf) <= d:
				continue
			cost[point], parent[point] = d, current
			heapq.heappush(queue, (d+math.dist(point,end), d, point))
	raise ValueError((origin, goal))


def simplify(path, boxes):
	padded = inflate(boxes, CLEARANCE)
	result = [path[0]]
	index = 0
	while index < len(path)-1:
		last = min(index + 22, len(path)-1)
		while last > index and not clear(padded, path[index], path[last]):
			last -= 1
		assert last > index
		result.append(path[last])
		index = last
	return result


origins = dict(Centre=[11000,30000], North=[18000,27000], South=[-5400,28500],
			   Rail=[6600,29300], Truck=[-11200,40900])


def required():
	code = (SOURCE/'RTS_Survival/Game/Coop/Map/CoopBerlinBindings.cpp').read_text('utf-8-sig')
	body = code.split('FCoopMapValidator::Required()', 1)[1].split('};', 1)[0]
	return re.findall(r'TEXT\("([^"]+)"\)', body)


def links():
	rows = {}
	for key, kind, xy in [
		('Coop.Bindings', '/Script/RTS_Survival.CoopBerlinBindings', [0,0]),
		('Coop.Manager', 'BP_CoopMissionManager_C', [16042,44744]),
		('Coop.Start.1', '/Script/Engine.TargetPoint', [13542,44444]),
		('Coop.Start.2', '/Script/Engine.TargetPoint', [2300,42900]),
		('Coop.Field.1', '/Script/Engine.TargetPoint', [17300,47300]),
		('Coop.Field.2', '/Script/Engine.TargetPoint', [-3300,46200]),
		('Coop.SovietHome', '/Script/Engine.TargetPoint', [13100,-16950]),
		('Coop.Forecourt', '/Script/Engine.TriggerSphere', [2600,-15994])]:
		rows[key] = dict(name=key.replace('.','_'), cls=kind, create=True, xy=xy, tags=[key], owner=-1)
	mapping = {'BerlinReichstagAlarm':'RT_Alarm_Megaphone','BerlinRelayRoofGun':'LTR_RoofDShK',
		'BerlinFieldHospital':'FH_Hospital','BP_Berlin_RelayFlag':'LTR_RelayFlag',
		'Coop.POI.CellarPeople':'BP_Berlin_BreweryHall','Coop.POI.DemeterPod':'POI_DemeterPod',
		'Coop.POI.Ju52Crash':'SPOI_Ju52_Hull','Coop.POI.ZooApproach':'POI_FlakTower_Zoo',
		'Coop.POI.InfantryBunker':'POI_ZooRadioBunker','Coop.POI.Reichstag':'POI_ReichstagRuin',
		'Coop.Forge.Drill':'FORGE_Target_Rig','Coop.Forge.Cooling':'FORGE_Target_CryoBlock',
		'Coop.Forge.Bunker':'FORGE_Target_CommandBunker','Coop.Forge.Site':'FORGE_Station',
		'ForgeStation':'FORGE_Strongpoint','RailYard':'RY_Strongpoint','Church':'CHU_Strongpoint',
		'Harbour':'HBR_Strongpoint','Boulevard':'BLV_Strongpoint'}
	for key in required():
		if key not in rows:
			mapping.setdefault(key,key)
	for key, label in mapping.items():
		rows[key] = link(key, labels[label])
	used = {row['name'] for row in rows.values()}
	for a in actors:
		if a['name'] in used or not (a.get('owner')==2 or a['label'].startswith(('AIRPAD_Pad_', 'RT_PatrolRoute_'))):
			continue
		key = a['label']
		rows[key] = link(key, a)
	for field, group in zip(('Metal','Radixite'), home['fields']):
		for item in group['actors']:
			if item['label'].endswith('_Crater'):
				continue
			key = 'Coop.SovietField.'+field+'.'+item['name']
			rows[key] = dict(name=item['new_name'], cls=names[item['name']]['cls'], create=True, tags=[key], owner=-1)
	for key, prop in [('RT_HeavyTankBattalion','MusterId'), ('BLV_SturmovikSorties','SortieId')]:
		rows[key]['set'] = {prop:key}
	return rows


def link(key, a):
	tags = [key]
	kind = a['cls'].split('.')[-1]
	owner = 3 if a.get('owner')==2 or kind.startswith('Enemy') else -1
	if owner == 3 and re.search('Squad|Solo_Rus|Vehicle|ArmoredCar', kind):
		tags.append('Coop.Guard' if re.search('Vehicle|ArmoredCar', kind) else 'Coop.Post')
	if re.search('Pit|GuardTower|BXP_Bofors', kind):
		tags.append('Coop.Mount')
	return dict(**describe(a), cls=a['cls'], create=False, tags=tags, owner=owner)


def routes(boxes):
	cells = grid(boxes)
	result = {}
	for lane, origin in origins.items():
		for index, goal in enumerate(([13500,42600],[2300,41100]),1):
			path = astar(cells,origin,goal)
			if lane=='South':
				via = [-4800,39500]
				path = astar(cells,origin,via)[:-1]+astar(cells,via,goal)
			points = simplify(path,boxes)
			if lane=='Rail':
				points = points[1:]  # Schedule.Approach already ends at (6600,29300).
			if lane=='Truck':
				points = points[::-1]+[[-12155,40920],[-13555,40920]]
			result[lane+str(index)] = points
	return result


def make_plan():
	removed = removals()
	home['remove'] = [row for row in removed if names[row['name']]['loc'][1]<0]
	home['existing_buildings'] = [a['name'] for a in actors if a['label'].startswith('RT_Base_')]
	home['note'] = 'No existing harvest nodes in the volume. Trace both copied fields to grade. StartId 0.'
	plan = dict(units='cm, world XY, degrees. Boxes [xmin,ymin,xmax,ymax]. Ground trace all placements.',
		limits=LIMITS, map_z='ground', start1=first, start2=second, remove=removed,
		move=[dict(**describe(labels[k]),loc=xy,yaw=labels[k]['rot'][1],map_z='ground',
				props='Keep attached components in local space') for k,xy in moves.items()],
		crater2=crater, soviet_home=home, links=links(), forecourt=dict(trigger=2,radius=2000),
		owner2_to_3=[a['name'] for a in actors if a.get('owner')==2],
		enemy_player_3=[a['name'] for a in actors if a['cls'].split('.')[-1].startswith('Enemy')
						and a['label']!='SPR_Crane'],
		solo_delete=[describe(labels[k]) for k in ('RTS_BP_EnemyController','BP_MissionManager','SPR_Crane',
						'DIV_Entry_Reichstag','DIV_Entry_RailEast','RTS_PLayerStart')],
		solo_note='No standalone profile, arrival, solo trigger or Soviet HQ instance found. Strip inherited logic.',
		truck_bay=dict(approach=[-12155,40920],park=[-13555,40920],exit=[-14300,40920],yaw=180),
		clearance=CLEARANCE, grid_cm=STEP,
		model='Static XY only. Ignore aggregate ISM, splines, FX, decals, floor slabs and nonphysical helpers. '
			'Use local end extents for origin-spanning bounds. HQ half width 1000 assumed. Verify collision in editor.')
	boxes = [box for _,box in obstacles(plan)]
	for seat, site in enumerate((first, second), 1):
		site['glider'] = gliders(boxes,site)
		site['player_start'] = dict(name=labels['PlayerStart']['name'] if seat==1 else 'PlayerStart_Coop2',
			create=seat==2, PlayerStartTag=str(seat), at='Camera')
		site['field'] = dict(Resource=plan['links']['Coop.Field.'+str(seat)]['xy'])
		for index, suffix in enumerate(('Large', 'Point'),1):
			source = labels['RES_Start_Radixite_'+suffix]['name']
			site['field']['Harvest'+str(index)] = source if seat==1 else 'P2_'+source
		site['field']['instruction'] = 'Replace the indicated two actors with ChildActorComponents. Preserve transforms.'
	plan['rail_approach_end'] = origins['Rail']
	plan['routes'] = routes(boxes)
	home['harvest_access'] = dict(Metal=[[14900,-14200],[16300,-14800],[16300,-17000],[16200,-19000]],
								  Radixite=[[14900,-14200],[16400,-14500]])
	return plan


def check_links(plan):
	rows = plan['links']
	assert set(required()).issubset(rows)
	assert len({v['name'] for v in rows.values()}) == len(rows)
	assert set(plan['owner2_to_3']) == {a['name'] for a in actors if a.get('owner')==2}
	assert set(plan['owner2_to_3']+plan['enemy_player_3']) <= {r['name'] for r in rows.values() if r['owner']==3}
	deleted = {a['name'] for a in plan['remove']+plan['solo_delete']}
	assert len(deleted)==len(plan['remove'])+len(plan['solo_delete'])
	for name in deleted:
		assert name in names and not re.search('Wall|Boundary|Fence',names[name]['label'])
	for key,row in rows.items():
		assert key in row['tags'] and row['name'] not in deleted and row['owner']!=2
		if not row['create']:
			assert names[row['name']]['cls']==row['cls']
		assert not re.search('/GerCampaign/|/GerMissions/',row['cls'])
	for key in ('RT_HeavyTankBattalion','BLV_SturmovikSorties'):
		assert key in rows[key]['set'].values()
	assert len({s['field'][k] for s in (first,second) for k in ('Harvest1','Harvest2')})==4


def check_starts(boxes):
	assert math.dist([13542,44444],[second['HQ']['x'],second['HQ']['y']])>=8000
	assert not overlaps(first['build_area'],second['build_area'])
	for site in first,second:
		area = site['build_area']
		assert min(area[k+2]-area[k] for k in (0,1))>=6000
		assert contains(LIMITS,area) and not any(overlaps(area,b) for b in boxes.values())
		for key in ('Camera','HQ','Alternate','Centre','North','South','CentreLine','NorthLine','SouthLine'):
			pt = site[key]
			assert contains(LIMITS,rect(pt['x'],pt['y'],0)) and math.isfinite(pt['yaw'])
		for r in list(pads(site))[:2]:
			assert not [k for k,v in boxes.items() if not k.startswith('HQ') and overlaps(r,v)]
		for lane in ('Centre','North','South'):
			entry, line = site[lane], site[lane+'Line']
			yaw = math.radians(entry['yaw'])
			for side in (-1,1):
				x = entry['x']-side*350*math.sin(yaw)
				y = entry['y']+side*350*math.cos(yaw)
				assert not any(overlaps(rect(x,y,200),v) for v in boxes.values()), (lane,x,y)
				for row in (0,1):
					p = rect(line['x']+450*side,line['y']+row*900,200)
					assert not any(overlaps(p,v) for v in boxes.values()), (lane,p)
		g = site['glider']
		assert abs(math.dist(g['entry'],g['stop'])-7000)<1
		assert clear(inflate(list(boxes.values()),250),g['entry'],g['stop'])


def check_home(boxes):
	assert contains(LIMITS,HOME) and contains(HOME,home['hq_footprint'])
	for key in ('HQ','Building','Metal','Radixite','TrainerExit','Defence'):
		m = home[key]
		r = rect(m['x'],m['y'],350)
		assert contains(HOME,r)
		assert not [k for k,v in boxes.items() if k!='HQ3' and not k.startswith('AI_') and overlaps(v,r)]
	# Local waypoints in A_EnemyBattalionMuster_0, A_EnemyRunwaySortieBase_1, A_EnemyWaveSpawner_4.
	for p,q in [([2600,-15994],[2600,-15994]), ([-2210,-30170],[-2510,737]),
				([9300,-44000],[-11349,-18888]), ([-2200,-10700],[0,-5600]),
				([5000,-8500],[6000,-5000]), ([6500,-8500],[6500,-7000])]:
		assert clear(inflate([HOME],4000),p,q), (p,q)
	for k,b in boxes.items():
		if k.startswith('AI_'):
			assert contains(HOME,b)
		if k not in moves and not k.startswith(('AI_','P2_','HQ')):
			continue
		assert contains(LIMITS,b)
		hits = [j for j,t in boxes.items() if j!=k and overlaps(b,t)
				and not (k.startswith(('AI_','P2_')) and j[:3]==k[:3])]
		assert not hits,(k,hits)


def check_routes(plan,boxes):
	padded = inflate(list(boxes.values()),CLEARANCE)
	assert set(plan['routes'])=={k+s for k in origins for s in '12'}
	for key,path in plan['routes'].items():
		assert len(path)>=2
		hq = plan['start'+key[-1]]['HQ']
		truck = key.startswith('Truck')
		assert math.dist(path[0 if truck else -1],[hq['x'],hq['y']])<=2500
		if truck:
			assert math.dist(path[-1],labels['SupplyPoint_Crane']['loc'][:2])<=2500
		else:
			if key.startswith('Rail'):
				path = [origins['Rail']]+path
			else:
				assert path[0]==origins[key[:-1]]
		for p,q in itertools.pairwise(path):
			assert contains(LIMITS,rect(*p,CLEARANCE)) and contains(LIMITS,rect(*q,CLEARANCE))
			assert 0<math.dist(p,q)<=3200 and clear(padded,p,q),(key,p,q)
	assert clear(padded,plan['truck_bay']['park'],plan['truck_bay']['exit'])
	# Regression cases for edge contact, a narrow crossing and a clear parallel leg.
	sample = inflate([rect(0,0,10)],CLEARANCE)
	assert not clear(sample,[-500,310],[500,310])
	assert not clear(sample,[0,-500],[0,500])
	assert clear(sample,[-500,311],[500,311])


def check_access(boxes):
	static = list(boxes.values())
	cells = grid(static)
	for site, prefix in ((first,''),(second,'P2_')):
		for lane in ('Centre','North','South'):
			entry, line = site[lane], site[lane+'Line']
			path = astar(cells,[entry['x'],entry['y']],[line['x'],line['y']])
			assert len(simplify(path,static))>=2
		for member in ('Harvest1','Harvest2'):
			assert site['field'][member].startswith(prefix+'Resource_Radixite_Crystal')
	building = rect(home['Building']['x'],home['Building']['y'],1000)
	assert contains(HOME,building) and not any(overlaps(building,b) for b in static)
	padded = inflate(static+[building],CLEARANCE)
	for path in home['harvest_access'].values():
		for p,q in itertools.pairwise(path):
			assert contains(HOME,rect(*q,CLEARANCE)) and clear(padded,p,q)
	for p in ([5000,-8500],[6500,-8500],[5500,-7000],[6500,-7000]):
		assert clear(inflate([HOME],4000),p,[6000,-5000])
	for p,q in itertools.pairwise([[-2210,-30170],[-2360,-14740],[-2423,-8263],[-2510,737]]):
		assert clear(inflate([HOME],4000),p,q)
	assert not clear(inflate(static,250),[13542,41944],[13542,34944])


def validate(plan):
	boxes = dict(obstacles(plan))
	check_links(plan)
	check_starts(boxes)
	check_home(boxes)
	check_routes(plan, boxes)
	check_access(boxes)
	print(len(boxes),'bounds,',len(plan['links']),'links,',len(plan['remove']),'removals')
	print('Route lengths (m)', {k:round(sum(math.dist(p,q) for p,q in itertools.pairwise(v))/100)
							   for k,v in plan['routes'].items()})


INK, PAPER, GOLD, RED = '#101d27','#e6eee8','#ffce74','#ff827c'
ROUTE = dict(Centre='#61d2da', North='#b2df83', South='#c899ff', Truck=GOLD, Rail='#ff9079')


def font(size,bold):
	face = 'segoeuib.ttf' if bold else 'segoeui.ttf'
	try:
		return ImageFont.truetype(face,size)
	except OSError:
		return ImageFont.truetype('DejaVuSans.ttf',size)


def label(draw,xy,title,size=21,color=PAPER,bold=False,anchor='lm'):
	draw.text(xy,title,font=font(size,bold),fill=color,anchor=anchor,stroke_width=2,stroke_fill=INK)


def panel(plan,limits,width,zoom):
	x0,y0,x1,y1=limits
	scale = width/(x1-x0)
	image = Image.new('RGB',(width,round((y1-y0)*scale)),'#192b37')
	draw = ImageDraw.Draw(image)
	def pt(x,y):
		return round((x-x0)*scale),round((y-y0)*scale)
	def box(r):
		return pt(*r[:2]),pt(*r[2:])
	for x in range(-30000,31000,5000):
		draw.line([pt(x,y0),pt(x,y1)],'#30434b')
	for y in range(-55000,56000,5000):
		draw.line([pt(x0,y),pt(x1,y)],'#30434b')
	for key,r in obstacles(plan):
		draw.rectangle(box(r),fill='#51616a' if 'Wall' not in key else '#89969d')
	for r in (first['build_area'],second['build_area']):
		draw.rectangle(box(r),fill='#235354',outline='#8ad9bf',width=3)
	draw.rectangle(box(HOME),outline=RED,width=4)
	for key,path in plan['routes'].items():
		points=[pt(*p) for p in ([origins['Rail']]+path if key.startswith('Rail') else path)]
		color=ROUTE[key[:-1]]
		draw.line(points,fill=color,width=3 if not zoom else 5,joint='curve')
		if zoom:
			for x,y in points[1:-1]:
				draw.ellipse([x-3,y-3,x+3,y+3],color)
	for site in first,second,home:
		draw.rectangle(box(site['hq_footprint']),fill=RED if site is home else '#347990',outline=PAPER,width=2)
		if site is home:
			continue
		g=site['glider']
		draw.line([pt(*g['entry']),pt(*g['stop'])],PAPER,width=3)
		draw.ellipse(box(rect(*g['stop'],135)),PAPER)
	if zoom=='starts':
		start_detail(draw,pt,box)
	elif zoom=='home':
		home_detail(draw,pt,box)
	else:
		overview(draw,pt,box)
	return image


def start_detail(draw,pt,box):
	for n,site in enumerate((first,second),1):
		for lane in ('Centre','North','South'):
			entry,line=site[lane],site[lane+'Line']
			draw.ellipse(box(rect(entry['x'],entry['y'],150)),GOLD)
			draw.rectangle(box(rect(line['x'],line['y'],490,100)),PAPER)
		label(draw,pt(site['HQ']['x'],site['HQ']['y']),'HQ '+str(n),22,bold=True,anchor='mm')
		x,y,u,v=site['build_area']
		label(draw,pt((x+u)/2,v-470),'60 × 60 m',19,'#b4efda',True,'mm')
	for key,(x,y) in moves.items():
		if 'Bunker' in key:
			draw.ellipse(box(rect(x,y,280)),GOLD)
			label(draw,pt(x,y-590),'88' if '88' in key else 'Flak',17,GOLD,True,'mm')
	for x,y,title in [(-3300,46200,'R2'),(17300,47300,'R1'),(5200,46700,'M2'),(12000,49000,'M1'),
					  (1650,46100,'E1')]:
		label(draw,pt(x,y),title,21,GOLD,True,'mm')
	label(draw,pt(13200,34900),'Power station',20,anchor='mm')
	label(draw,pt(4300,35700),'Cemetery',20,anchor='mm')


def home_detail(draw,pt,box):
	draw.ellipse(box(rect(2600,-15994,2000)),outline=GOLD,width=3)
	for path in home['harvest_access'].values():
		draw.line([pt(*p) for p in path],GOLD,width=3)
	label(draw,pt(2600,-15994),'Rally',21,GOLD,True,'mm')
	label(draw,pt(8112,-15994),'Reichstag',23,bold=True,anchor='mm')
	for key in ('HQ','Building','TrainerExit','Metal','Radixite','Defence'):
		m=home[key]
		x,y=m['x'],m['y']
		draw.ellipse(box(rect(x,y,100)),RED)
		label(draw,pt(x,y-300),key.replace('TrainerExit','Exit'),19,PAPER,True,'mm')
	label(draw,pt(13100,-21900),'Soviet home   /   132 × 87 m',21,RED,True,'mm')
	label(draw,pt(6000,-9200),'Wave exits',18,GOLD,True,'mm')


def overview(draw,pt,box):
	for x,y,title in [(-13000,-43100,'Relay'),(7000,-15400,'Reichstag'),(-2500,-25500,'Runway'),
					  (400,1900,'Forge'),(-2500,18000,'Rail yard'),(-13900,37600,'Crane'),
					  (-17700,15500,'Air patrol'),(-15500,-5500,'Hospital'),(8300,49000,'Two starts')]:
		label(draw,pt(x,y),title,20,PAPER,True,'mm')
	for key,(x,y) in origins.items():
		draw.ellipse(box(rect(x,y,330)),ROUTE[key])
	draw.line([pt(-23000,50000),pt(-13000,50000)],PAPER,width=4)
	label(draw,pt(-18000,48500),'100 m',17,anchor='mm')


def render(plan):
	img=Image.new('RGB',(2120,1700),INK)
	d=ImageDraw.Draw(img)
	label(d,(55,63),'BERLIN   /   CO-OP',42,PAPER,True)
	label(d,(56,121),'Camera forward ↑ −Y     •     Left ← −X     •     Grid 50 m',22,'#adc0c6')
	img.paste(panel(plan,LIMITS,750,False),(55,171))
	label(d,(855,64),'01    Allied deployment',34,PAPER,True)
	label(d,(855,119),'Gold dots mark entries. White bars mark lines. White paths show 70 m glider runs.',22,'#adc0c6')
	img.paste(panel(plan,[-7000,33100,21000,51800],1210,'starts'),(855,171))
	label(d,(855,1014),'R  Radixite      M  Metal      E1  Existing crater      88 / Flak  Relocated bunkers',21,GOLD)
	label(d,(855,1080),'02    Soviet headquarters',32,PAPER,True)
	img.paste(panel(plan,[-1200,-23000,21400,-8100],790,'home'),(855,1122))
	label(d,(1700,1150),'ROUTES',21,PAPER,True)
	for j,(key,color) in enumerate(ROUTE.items()):
		y=1207+j*54
		d.line((1700,y,1750,y),color,width=6)
		label(d,(1770,y),key,23)
	for j,line in enumerate(('Both destinations shown','3 m static clearance','Grey marks actor bounds','Terrain checks pending')):
		label(d,(1700,1510+j*35),line,19,'#adc0c6')
	img.save(HERE/'layout.png')


if __name__=='__main__':
	if not __debug__:
		raise RuntimeError('Run without -O so validation is enabled')
	layout = make_plan()
	validate(layout)
	path = HERE/'layout.json'
	if '--write' in sys.argv:
		path.write_text(json.dumps(layout,indent='\t',ensure_ascii=False)+'\n',encoding='utf-8',newline='\r\n')
		render(layout)
	else:
		assert json.loads(path.read_text(encoding='utf-8'))==json.loads(json.dumps(layout)), 'Stale layout'
		Image.open(HERE/'layout.png').verify()

