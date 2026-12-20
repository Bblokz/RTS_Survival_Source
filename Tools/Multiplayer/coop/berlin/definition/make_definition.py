"""Build UE property text from the Berlin export, layout and local package inventory."""
import argparse
import json
from pathlib import Path
import re
import struct

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parents[4]
CONTENT = SOURCE.parent / 'Content'
GAME = SOURCE / 'RTS_Survival'
COOP = GAME / 'Game/Coop'
INV = SOURCE.parent / 'Saved/Multiplayer/codex/berlin/inv'
LAYOUT = HERE.parent / 'layout/layout.json'
LEVELS = ('NewToRTS', 'Normal', 'Hard', 'Brutal', 'Ironman')
STRONGPOINTS = dict(RailYard='RY_Strongpoint', Church='CHU_Strongpoint',
	Harbour='HBR_Strongpoint', Boulevard='BLV_Strongpoint')
UNITS = {
	'HQ': ('Nomadic_GerHq', 'Ger_HQ_Truck'),
	'IIIJ': ('Tank_PzIII_J', 'Ger_Vehicle_PanzerIII_J'),
	'IIICommander': ('Tank_PzIII_J_Commander', 'Ger_Vehicle_PanzerIII_J_Commander'),
	'Wespe': ('Tank_Wespe', 'Ger_Vehicle_Wespe'),
	'IVF1': ('Tank_PzIV_F1', 'Ger_Vehicle_PanzerIV_F1'),
	'IVCommander': ('Tank_PzIV_F1_Commander', 'Ger_Vehicle_PanzerIV_Commander'),
	'Harvester': ('Tank_PzI_Harvester', 'Ger_Harvester_Panzer1'),
	'Scavengers': ('Squad_Ger_Scavengers', 'Squad_Ger_Scavengers'),
	'PaK38': ('Squad_Ger_PaK38', 'Ger_SquadTW_Pak38'),
	'Mortar': ('Tank_Sdkfz251_Mortar', 'Ger_ArmoredCar_251_MortarTW'),
	'Siege': ('Tank_PzIV_70', 'Ger_Vehicle_JagdPanzerIV70_Siege'),
}


def read(path):
	return path.read_text(encoding='utf-8-sig')


def require(condition, message):
	if not condition:
		raise ValueError(message)


def prop(value, source):
	for token in ('/GerCampaign/', '/GerMissions/', '/Missions/Berlin/'):
		require(token not in value, 'Forbidden package ' + token)
	return dict(value=value, source=source)


def array(items):
	return '(' + ','.join(items) + ')'


def pairs(items):
	return array('(' + key + ',' + str(value) + ')' for key, value in items)


def package(path):
	require(path.startswith('/Game/'), path)
	file = CONTENT / (path[6:].split('.')[0] + '.uasset')
	require(file.is_file(), f'Missing {file}')
	return file


def class_index():
	wanted = {name for _, name in UNITS.values()} | {'BP_CoopMissionManager', 'BP_DOM_SkirmishAI'}
	paths = {}
	for file in (CONTENT / 'RTS_Survival').rglob('*.uasset'):
		if file.stem not in wanted:
			continue
		require(file.stem not in paths, f'Ambiguous {file}')
		paths[file.stem] = '/Game/' + file.relative_to(CONTENT).with_suffix('').as_posix() + '.' + file.stem + '_C'
	require(set(paths) == wanted, f'Missing {wanted - paths.keys()}')
	return paths


def subtype_present(path, option):
	data = package(path).read_bytes()
	if path.endswith('_Siege_C'):
		parent = path.replace('_Siege', '')
		require(('Default__' + parent.split('.')[1]).encode() in data, 'Review Siege parent')
		data = package(parent).read_bytes()
	return option.encode() + b'\0' in data


def arrival(t3d, paths, spawner):
	solo = read(t3d / 'B_DA_Berlin_ArrivalForce.t3d')
	native = read(COOP / 'Players/Arrival/CoopArrivalDirector.cpp')
	rows = []
	for key, (option, name) in UNITS.items():
		path = paths[name]
		require(key == 'HQ' or option in solo, option)
		require(subtype_present(path, option), f'Missing subtype {option}')
		if key == 'Siege':
			require(path in solo and path in native, 'Siege override differs')
		else:
			require((name + '_C').encode() in spawner, f'Absent from spawner {name}')
		rows.append((key, json.dumps(path)))
	source = 'CoopArrivalDirector.cpp:85-123 Reviewed and Ready. Order and duplicate harvesters are significant.'
	return {
		'Classes': prop(pairs(rows), 'B_DA_Berlin_ArrivalForce.t3d + RTS_BP_RTSAsyncSpawner class names, '
			'Coop_EditorSteps_Multiplayer.md:92. ' + ', '.join(k + '=' + v[0] for k, v in UNITS.items())),
		'Strike': prop('(IIIJ,IIICommander,Wespe,Harvester,Harvester,Scavengers,PaK38,Mortar)', source),
		'Other': prop('(IVF1,IVCommander,Harvester,Harvester,Scavengers,PaK38,Siege)', source),
	}


def fallback(t3d):
	bp = read(t3d / 'B_Mission_Berlin_StayUndetected.t3d')
	manager = read(t3d / 'A_BP_MissionManager_C_1.t3d')
	instance = manager.split('Begin Object Name="Mission_Berlin_StayUndetected_C_0"')[1].split('\n   End Object')[0]
	require('VarName="FallbackSettings"' in bp and 'FallbackSettings=' not in instance, 'Review fallback override')
	rallies = set()
	for level in LEVELS[:-1]:
		data = read(t3d / f'B_DA_BerlinForces_{level}.t3d')
		rallies.add(re.search(r'Fallback=\(RallyLocation=(\([^)]+\))\)', data)[1])
	require(len(rallies) == 1, 'Per-difficulty rally change')
	rally = rallies.pop()
	# The graph export omits the generated CDO. Cross-check its serialized UE 5.5 vector and scalar tags.
	asset = next((CONTENT / 'RTS_Survival/Blueprints/Missions').rglob('Mission_Berlin_StayUndetected.uasset'))
	data = asset.read_bytes()
	vector = struct.pack('<ddd', *map(float, re.findall(r'=([-\d.]+)', rally)))
	require(data.count(vector) == 1, 'Review StayUndetected CDO rally')
	offset = data.index(vector) + len(vector)
	fields = ['OwningPlayerToWatch', 'CheckIntervalSeconds', 'MinCombatSeconds',
		'LossFractionToFallBack', 'MinSquadSizeToWatch', 'StayAndFightRadius']
	values = []
	for kind in 'ifffif':
		require(struct.unpack_from('<IB', data, offset + 20) == (4, 0), 'Unexpected UE property tag')
		values.append(struct.unpack_from('<' + kind, data, offset + 25)[0])
		offset += 29
	require(values == [2, 1, 20, .5, 2, 4000], f'Review CDO values {values}')
	values[0] = 3
	return prop(array(['RallyLocation=' + rally] + [f'{k}={v}' for k, v in zip(fields, values)]),
		'B_Mission_Berlin_StayUndetected.t3d:1739 + serialized BP defaults, EnemyFallbackSubsystem.h:22-45. '
		'A_BP_MissionManager_C_1.t3d:164-169 has no settings override. All four B_DA_BerlinForces agree. '
		'CoopDiscovery.cpp:70 changes owner 2 to 3.')


def alarm(t3d):
	header = read(GAME / 'Missions/Berlin/Alarm/Mission_BerlinStayUndetected.h')
	for file in [*t3d.glob('B_DA_BerlinForces_*'), *t3d.glob('B_*ResponseForce*'), t3d / 'A_BP_MissionManager_C_1.t3d']:
		require(not re.search(r'AirAlarm\w+=|RoofGunsPerDifficulty=', read(file)), f'Review {file}')
	centre = re.search(r'AirAlarmCraterCentre = FVector2D\((-?\d+)\.f, (-?\d+)\.f', header)
	radius = re.search(r'AirAlarmCraterRadius = (\d+)\.f', header)[1]
	north = re.search(r'AirAlarmNorthOfY = (-?\d+)\.f', header)[1]
	area = f'(Centre=(X={centre[1]},Y={centre[2]}),Radius={radius},North={north},Aircraft=())'
	return prop(pairs((level, area) for level in LEVELS), 'Mission_BerlinStayUndetected.h:221-245 and .cpp:637-642. '
		'No force or ResponseForce override. Empty Aircraft activates CoopBerlinAlarm.cpp:10-45 native classes.')


def roof(t3d, actors):
	guns = [a['label'] for a in actors if 'BerlinRelayRoofGun' in a['tags']]
	require(guns == ['LTR_RoofDShK'], f'Review guns {guns}')
	require('RoofGunsPerDifficulty' in read(t3d / 'B_Mission_Berlin_ReachLeitturm.t3d'), 'Review roof graph')
	writer = read(SOURCE / 'Tools/BerlinMap/poi/leitturm_relay_mission_bps.py')
	require('DEFAULT_GUNS = {"NEW_TO_RTS": 0}' in writer and 'DEFAULT_GUNS.get(name, 1)' in writer, 'Review gun defaults')
	return prop(pairs((level, int(level != 'NewToRTS')) for level in LEVELS),
		'ReachLeitturm SetUpRelayDefences, leitturm_relay_mission_bps.py DEFAULT_GUNS and lines 186-196. '
		'actors.json has only LTR_RoofDShK. Values count retained guns.')


def strikes():
	settings = read(GAME / 'Enemy/Skirmish/Abilities/SkirmishAbilityLoadoutSettings.cpp')
	candidates = set(re.findall(r'Candidate\(EGlobalAbility::GA_(\w+)', settings))
	groups = {
		'GA_ReconFlight': (12, 'SovietReconFlight'),
		'GA_AircraftStrafing': (80, '2xPE2Strafing 2xIl2Strafing 2xYak3Strafing 4xPE2Strafing '
			'2xMiG21RocketStrike 2xSu2Bombing 2xSu2TankBusters'),
		'GA_AircraftBombing': (40, 'HeavyCarpet_PE8_500Gr HeavyCarpet_PE8_1000Gr HeavyCarpet_PE8_3000Gr'),
		'GA_Barrage': (12, 'SovietSmallBarrage SovietLargeBarrage SovietLargeBarrageVariation'),
		'GA_RadixiteNuke': (40, 'SovietRadixiteNuke'),
	}
	covered = {name for _, names in groups.values() for name in names.split()}
	require(candidates == covered, f'Review loadout {candidates ^ covered}')
	templates = package('/Game/RTS_Survival/Blueprints/GlobalAbilitySystem/DA_GlobalAbilitySystem').read_bytes()
	require(all(key.encode() + b'\0' in templates for key in groups), 'Review native classes')
	return prop(pairs([(key, value) for key, (value, _) in groups.items()] + [('ColdMortar', 12)]),
		'EnemyStrategicAIComponent.cpp:2604 GetClass()->GetFName(), SkirmishColdMortarComponent.cpp:192. '
		'Coop_Numbers_Proposal_Multiplayer.md:62-65. Shared strafe class uses peak 4x20. '
		'Recon, barrage, nuke and cold mortar are analogies, see README.md. ' +
		' / '.join(key + '=' + names for key, (_, names) in groups.items()))


def controller(paths):
	path = paths['BP_DOM_SkirmishAI']
	require(b'Default__SkirmishEnemyController' in package(path).read_bytes(), 'Review skirmish parent')
	require(path in read(COOP / 'Contracts/CoopLoadDrive.cpp'), 'Co-op probe changed controller')
	return prop(path, 'SK_Domruine.umap placed BP_DOM_SkirmishAI, CoopLoadDrive.cpp:327, '
		'SkirmishMatchSubsystem.cpp:224-237 and CoopEnemyPolicy.cpp:75-96. Requires ASkirmishEnemyController.')


def dependencies(t3d, spawner, catalogues):
	response = read(t3d / 'B_DA_Berlin_ResponseForce.t3d')
	rewards = read(COOP / 'Berlin/Effects/CoopBerlinRewards.cpp')
	paths = re.findall(r'Class = TEXT\("(/Game/[^"]+_C)"\)', rewards)
	require(len(paths) == 2, 'Review relief overrides')
	result = []
	for path in paths:
		package(path)
		require(path in response, path)
		if path.split('.')[1].encode() not in spawner:
			result.append(path)
	hud = read(COOP / 'Berlin/Hud/CoopHudObjectives.cpp')
	timer = re.search(r'TimerPath = TEXT\("([^"]+)"', hud)[1]
	package(timer)
	require(timer in response, timer)
	result.append(timer)
	for path in catalogues:
		require('/Missions/COOP/Coop_Berlin/' in path and path.count('.') == 1, path)
		require(package(path).stem == path.split('.')[1], path)
		result.append(path)
	for name in ('DA_CoopBerlin_Arrival', 'DA_CoopBerlin_Films', 'DA_CoopBerlin_Cues'):
		for file in (CONTENT / 'RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin').rglob(name + '.uasset'):
			path = '/Game/' + file.relative_to(CONTENT).with_suffix('').as_posix() + '.' + name
			if path not in result:
				result.append(path)
	require(len(result) == len(set(result)), 'Duplicate dependency')
	return prop(array(map(json.dumps, result)), 'CoopHudObjectives.cpp:113 timer, CoopBerlinRewards.cpp:46-60 overrides vs RTS_BP_RTSAsyncSpawner. '
		'CoopConvert.cpp:514-550 covers train, cargo, boss and aircraft picks. CoopBerlinGate.cpp:30-52,127-141 '
		'scans nested soft references. CoopBerlin.cpp:19-33,88-96 requires exactly one arrival, film and cue '
		'catalogue directly in Dependencies. Append missing generated assets before validation.')


def components(key, path, owner):
	if key.startswith('Coop.Field.'):
		return ['/Script/Engine.ChildActorComponent']
	if key == 'Coop.SovietHome':
		return ['/Script/Engine.BoxComponent']
	if key.startswith('Coop.SovietField.'):
		return ['/Script/RTS_Survival.ResourceComponent']
	if key.startswith('Coop.Start.'):
		return ['/Script/Engine.SceneComponent']
	if owner != 3 or path.startswith('/Script/RTS_Survival.Enemy'):
		return []
	result = ['/Script/RTS_Survival.RTSComponent']
	if key.startswith('RT_Base_Rus_Building_Factory_'):
		result.append('/Script/RTS_Survival.EnemyBuildingTrainerComponent')
	return result


def rules(layout, actors, paths):
	links = layout['links']
	originals = {actor['name']: actor for actor in actors}
	rows = {}
	for old, link in links.items():
		key = STRONGPOINTS.get(old, old)
		path = paths['BP_CoopMissionManager'] if key == 'Coop.Manager' else link['cls']
		if path.startswith('/Game/'):
			package(path)
		else:
			require(path.startswith('/Script/'), path)
		if not link.get('create'):
			require(originals[link['name']]['cls'] == path, key)
		owner = link['owner']
		require(owner in (-1, 3) and key not in rows, key)
		types = array(map(json.dumps, components(key, path, owner)))
		name = json.dumps(key)
		rows[key] = (f'(Key={name},ActorClass="{path}",Components={types},'
			f'ExpectedOwner={owner},Tag={name},Children=())')
	cpp = read(COOP / 'Map/CoopBerlinBindings.cpp')
	block = cpp.split('FCoopMapValidator::Required()', 1)[1].split('}', 1)[0]
	required = set(re.findall(r'TEXT\("([^"]+)"\)', block)) | set(STRONGPOINTS.values())
	require(required <= rows.keys(), f'Missing {required - rows.keys()}')
	return prop(array(rows.values()), 'layout.json links and actors.json classes. CoopBerlinBindings.cpp:65-77,'
		'236-303,407-438. Tag every actor with its exact key. Rename RailYard, Church, Harbour, Boulevard '
		'to RY_Strongpoint, CHU_Strongpoint, HBR_Strongpoint, BLV_Strongpoint on links and tags. '
		'Preserve auxiliary tags. Validator appends mandatory child tags automatically.')


def build(inv=INV, layout=LAYOUT, catalogues=()):
	t3d = inv / 't3d'
	actors = json.loads(read(inv / 'actors.json'))
	paths = class_index()
	spawner = package('/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner').read_bytes()
	return {
		'Map': {
			'SovietController': controller(paths),
			'Fallback': fallback(t3d),
			'AlarmAreas': alarm(t3d),
			'RoofGuns': roof(t3d, actors),
			'StrikeValues': strikes(),
			'Dependencies': dependencies(t3d, spawner, catalogues),
			'Rules': rules(json.loads(read(layout)), actors, paths),
		},
		'Arrival': arrival(t3d, paths, spawner),
	}


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--inv', type=Path, default=INV)
	parser.add_argument('--layout', type=Path, default=LAYOUT)
	parser.add_argument('--catalogue', action='append', default=[], help='Existing co-op asset object path')
	args = parser.parse_args()
	output = json.dumps(build(args.inv, args.layout, args.catalogue), indent='\t', ensure_ascii=False)
	(HERE / 'definition.json').write_bytes((output + '\n').replace('\n', '\r\n').encode('utf-8'))

