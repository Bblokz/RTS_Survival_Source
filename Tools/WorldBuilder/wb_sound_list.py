# Copyright (C) Bas Blokzijl - All rights reserved.

"""Author DA_WorldBuilderSounds in the editor. Call audit() to preview or build() to save it."""
import hashlib
import json
import re
from collections import Counter, defaultdict
from dataclasses import dataclass

import unreal


GAME = "/Game/RTS_Survival"
SOUNDS = GAME + "/Sounds/"
ROOT = GAME + "/WorldBuilder"
ASSET_NAME = "DA_WorldBuilderSounds"
ANNOUNCER = "VoiceLines/GerFaction/Anouncer/"
CAMPAIGN = SOUNDS + ANNOUNCER + "AAAGerMissions/"
PROPAGANDA = "VoiceLines/RusFaction/Propaganda/"
INTRO = GAME + "/Cinematics/Intro1976"
TRANSCRIPTS = (SOUNDS + "VoiceLines/DT_CinematicTranscripts", INTRO + "/Data/DT_IntroTranscripts")
SIREN = "Blueprints/Buildings/BuildingExpansions/RusBuildings/Megaphone/Sound"
TRAIN_ENGINES = "/Game/IndustrialAmbientSound/Cues/Engines"
RAILWAY = "/Game/WARFARE_SOUNDS/Ambiences/Urban_Tones_Backgrounds/Cues"
EXTERNAL_SOUND_FOLDERS = (TRAIN_ENGINES, RAILWAY)
SOUND_CLASSES = ("SoundWave", "SoundCue", "MetaSoundSource")
MIN_ROWS = 300
MAX_ROWS = 500
MAX_ID = 80
HASH_CHARS = 12
LABEL_LIMIT = 40
MAX_CINEMATIC_TAKES = 3
MAX_REPORT_TAKES = 2

# These sizes use the corresponding impacts referenced by RTS_BP_GameState's explosion setup.
EXPLOSIONS = (
	"ImpactSfxVfx/1SmallCalibre/Metal/NS_SmallCaliber_MetalImpact",
	"ImpactSfxVfx/2MediumCalibre/Air_Default/NS_MediumCaliber_ImpactDefault",
	"ImpactSfxVfx/3HeavyCalibre/Stone/NS_HeavyCaliber_StoneImpact",
	"ImpactSfxVfx/4SuperHeavyCalibre/Stone/NS_RTSDebrisExplosion_Huge",
)
# Small, medium and large: the same as FireSettingsByType in DefaultGame.ini, which Python cannot read.
FIRES = (
	"SpecialEffects/Fire/N_RTS_FIre01_DitherAA",
	"SpecialEffects/Fire/N_RTS_Fire05_DitherAA",
	"SpecialEffects/Fire/N_RTS_Fire08_DitherAA",
)

MUSIC_GROUPS = {
	"CnChorror": "Horror",
	"CNCTension": "Tension",
	"CombatOrchestra": "Combat orchestra",
	"Desert": "Desert music",
	"Orchestra": "Orchestra",
	"PostApoOrchestra": "Post-apocalyptic orchestra",
	"TopSecret_WW2Music": "Top Secret",
	"Yurri": "Yurii Radko",
}
MUSIC_NAMES = {
	"RR_CombatOrchestra_1": "Combat orchestra",
	"RR_DesertTune_1": "Desert theme 1",
	"RR_DesertTune_2": "Desert theme 2",
	"RR_DesertTune_3": "Desert theme 3",
	"PostApoOrchestra_LastofUs_Wav": "Last of us",
	"Yurii_Radko_-_Before_the_Storm_v3": "Before the storm",
}
MUSIC_DUPLICATES = {
	"Music/Orchestra/CombatOrchestra_BBM_04_Red_Zone",
	"Music/Orchestra/CombatOrchestra_BBM_08_Battleground",
}

CAMPAIGN_TOPICS = {
	"Berlin": "Berlin",
	"DugInContact": "Dug-in contact",
	"EnemyAircraft": "Enemy aircraft",
	"Factions": "Factions",
	"FirstMission": "First mission",
	"IntroMission": "Opening mission",
	"MarderStug": "Marder and StuG",
	"OderWarthe": "Oder-Warthe",
	"OreMountains": "Ore Mountains",
	"SupplyPoints": "Supply points",
	"Trains": "Railway operation",
	"Tutorial": "Commander briefing",
}
INSTRUCTION_FOLDERS = ("Tutorial/MechanicsTut/", "Tutorial/ExplainBase/")
INSTRUCTION_LINES = re.compile(
	r"IntroMission/IntroMission_(?:BuildConverter|ConversionToggle|ConvertHQ|ExpandGamma|IS1Priority|TrainGamma|TrainRefinery)"
	r"|Tutorial/(?:DirectionArrowExplained|StartTutorialSection/MakeSureCommandingVehicleSurvives)"
	r"|OreMountains/(?:Mission/OreMountains_(?:Convoy[1-6]_Start|Lookout_\w+)|OreMountains_Intercept_(?:BaseA|Checkpoint)_B)"
)
NUMBERED_REPORT = re.compile(r"(?:SupplyPoints/Supply(?:Point|Truck)_\w+|EnemyAircraft/EnemyAir_\w+)_\d+")
GAMEPLAY_NAMES = {
	"AirDrop": "Air drop",
	"CaptureObjectiveWithSquad": "Capture with infantry",
	"CannotBuildThere": "Cannot build there",
	"CannotStackBuildingAbilities": "Building ability already active",
	"ClickedActorCannotBeTowed": "Target cannot be towed",
	"ClickedActorCannotTOw": "Target cannot tow",
	"CreateDefensiveBxp": "Build a defensive expansion",
	"CreateEcoBxp": "Build an economic expansion",
	"CreateTechBxp": "Build a technology expansion",
	"LostArmoredCar": "Armoured car lost",
	"NotEnoughSqToCapture": "Too few squads to capture",
	"PrimarySelectedCannotTowRightNow": "Cannot tow right now",
	"SelectTargetNomadic": "Select a target for the command truck",
	"TrainingVls": "Training status",
}
PROPAGANDA_NAMES = {
	"CrystalsForbidden": "Crystals are forbidden",
	"DisciplineIsLife": "Discipline is life",
	"GuardChange": "Changing of the guard",
	"OrderIsSurvival": "Order is survival",
	"Rations": "Ration announcement",
	"RiverWater": "River water warning",
	"SectorCalm": "Sector report",
	"SuitCheck": "Protective suit check",
	"WestSilent": "The west is silent",
	"FuelRationCut": "Fuel ration cut",
	"S_SovietPropaganda_1": "Soviet propaganda broadcast",
	"S_SovietPropaganda_Radioed": "Soviet propaganda over radio",
}

# Group, folder, and selected names, with optional take limits and search words.
AMBIENCE = (
	("Ambience", "Ambience/Desert", {
		"RTS_Ambient_Dark_Desert_Temple": "Desert temple",
		"RTS_Ambient_Desert_Wind": "Desert wind",
	}),
	("Ambience", "Ambience/Horror", {
		"Horror_Ambient_Long": "Ominous ruins",
		"Church_Bells": "Church bells",
		"S_DOM_RoofDrip_Loop": "Water dripping from a roof",
		"S_DOM_WindBreach_Loop": "Wind through ruined walls",
		r"WINDDsgn_.*": "Strong gale",
	}),
	("Ambience", "Ambience/Night", {
		"Desert_Night_Crossing": "Desert at night",
	}),
	("Ambience", "Ambience/Greenhouse", {
		"S_GH_Hothouse_Bed_Loop": "Greenhouse ambience",
		"S_GH_Hothouse_Insects_Loop": "Greenhouse insects",
		"S_GH_SteamPipe_Loop": "Hissing steam pipe",
	}),
	("Ambience spots", "Ambience/Berlin/Spots", {
		"S_BerlinSpot_BellSway": "Distant swinging bell",
		"S_BerlinSpot_BusFire": "Burning wreck",
		"S_BerlinSpot_Crows": "Crows over the city",
		"S_BerlinSpot_CrystalHum": "Radixite hum",
		"S_BerlinSpot_GateWind": "Wind through a gate",
		"S_BerlinSpot_GirderGroan": "Creaking girder",
		"S_BerlinSpot_HarbourLap": "Harbour water",
		"S_BerlinSpot_RubbleTrickle": "Trickling rubble",
		"S_BerlinSpot_TowerChatter": "Tower radio chatter",
	}),
	("Ambience spots", "Environment/Animals", {
		r"Crow[12]": "Crow call",
		"Bird": "Bird call",
	}),
	("Ambience spots", "Environment", {
		"River_Cue": "Flowing river",
		"WaterFall_Cue": "Waterfall",
	}),
	("Ambience spots", "Cloth", {"Cue_Flag_wind": "Flag in the wind"}),
)

RADIO_AND_PICTURE = (
	("Radio", "Cinematics/RadioEffects", {r"TurnOnRadio_\d+": ("Radio switching on", 2)}),
	("Radio", "OderWarthe", {
		"Cue_OW_Burst_AttackOrder": "Morse attack order",
		"Cue_OW_Burst_Reply": "Morse reply",
		"Cue_OW_Burst_Routine": "Morse routine traffic",
		"Cue_OW_Static_Routine": "Radio static burst",
		"Cue_OW_StationLockOn": "Radio station tuning in",
	}),
	("Radio", "OderWarthe/Jammer", {"OW_JammerBed_Loop": "Radio jamming"}),
	("Sirens", GAME + "/" + SIREN, {
		"S_SirenStart": "Air raid siren starting",
		"Cue_SirenLoop": "Air raid siren",
	}),
	("Picture", "UI/CinematicWoosh", {
		r"CinematicMoveCam_\d+": ("Camera whoosh", 3),
		"WooshWithPanel": "Title card whoosh",
	}),
	("Picture", "UI/TextAnimations", {
		"Mission_Text_OneSecond": "Short text typing",
		"Mission_Title_Fast_OnGoing_3Sec": "Fast text typing",
		"Mission_Title_Slowt_OnGoing_5Sec": "Slow text typing",
	}),
)

# Prefer a complete cue when the game's sound layers are already arranged in it.
EXPLOSION_SOUNDS = (
	("Explosions", "Explosions/General_Small", {"Cue_Explosion_GeneralSmall": "Small explosion"}),
	("Explosions", "Explosions/General_Medium", {"Cue_Explosion_GeneralMedium": "Medium explosion"}),
	("Explosions", "Explosions/General_Large", {"Cue_Explosion_GeneralLarge": "Large explosion"}),
	("Explosions", "Explosions/ViolentExplosion", {"Cue_ViolentExplosion": "Huge explosion"}),
	("Explosions", "Explosions/General_Gas", {"Cue_Explosion_GeneralGas": "Gas explosion"}),
	("Explosions", "Explosions/TankExplosion", {"Cue_TankExplosionLarge": "Tank explosion"}),
	("Explosions", "Explosions/TankExplosion/SecondaryExpl", {"Cue_SecondaryTankExplosion": "Ammunition cook-off"}),
	("Explosions", "Explosions/Grenades/SmallGrenade", {"Cue_Grenade_small": "Grenade explosion"}),
	("Explosions", "Explosions/Bombs/MedBomb/Stone", {"Cue_MediumBomb_StoneImpact": "Bomb hitting masonry"}),
	("Explosions", "WeaponSounds/MediumCaliber/DistantSounds", {r"Explosion_VeryDistant\d+": "Distant explosion"}),
	("Collapses", "Explosions/BuildingCollapse/MediumBuildingCollapse", {"Cue_MediumBuilding_Collapse": "Building collapse"}),
	("Collapses", "Explosions/BuildingCollapse/LargeBuildingCollapse", {"Cue_LargeBuilding_Collapse": "Large building collapse"}),
	("Collapses", "Explosions/Debris/CityLarge", {"Cue_RTSDebris_HugeExplosion": "City block collapsing"}),
)

WEAPONS = (
	("Artillery", "Artillery/Descent/Light", {"Cue_ShellDescent_Light": "Incoming light shell"}),
	("Artillery", "Artillery/Descent/Heavy", {"Cue_ShellDescent_Heavy": "Incoming heavy shell"}),
	("Artillery", "Artillery/Mortars", {"Cue_MortarLaunch": "Mortar firing"}),
	("Artillery", "Artillery/Mortars/120mmMortar", {"Cue_120MM_Mortar": "120 mm mortar firing"}),
	("Artillery", "Artillery/OffMap", {"s_OffMapArty_1": "Distant artillery barrage"}),
	("Artillery", "Artillery/OffMap/OffMapHeavy", {"Cue_OffMapArty_Heavy": "Distant heavy gun"}),
	("Artillery", "Artillery/RailWay", {"Cue_RailWayArtillery": "Railway gun firing"}),
	("Artillery", "Artillery/Soviet/M20", {"Cue_M20_Fire": "Soviet M-20 howitzer"}),
	("Rockets", "Rockets/IncendiaryRocket_320mm", {"Cue_Fire_IncendiaryRocket_320mm": "320 mm incendiary rocket launch"}),
	("Rockets", "Rockets/Nebelwerfer150mm", {r"S_NbW_Launch_\d+": ("150 mm Nebelwerfer launch", 2)}),
	("Rockets", "Rockets/PanzerwerferSmall", {"Cue_Fire_Panzerwerfer_Small": "Panzerwerfer rocket launch"}),
	("Rockets", "Rockets/SmallRocketLaunch", {"Cue_SmallRocketLaunch": "Small rocket launch"}),
	("Rockets", "HeavyCaliber/SturmTiger", {"SturmTigerFIre_Cue": "Sturmtiger rocket launch"}),
	("Tank guns", "MediumCaliber/45mmT26", {"45mmGunNormal": "45 mm T-26 gun"}),
	("Tank guns", "MediumCaliber/50MM_KwK42_PzIIIJ", {"Cue_PzIII_J_KwK42_L60": "50 mm Panzer III gun"}),
	("Tank guns", "MediumCaliber/75MM_KwK40_PzIVG", {"Cue_PzIV_G_KwK40_L48": "75 mm Panzer IV gun"}),
	("Tank guns", "MediumCaliber/76MM_L11_KV1", {"Cue_KV1_L11_76mm": "76 mm KV-1 gun"}),
	("Tank guns", "HeavyCaliber/Rus85mm", {r"85_\d+": ("85 mm Soviet tank gun", 2)}),
	("Tank guns", "HeavyCaliber/SuperHeavy_KWK43", {r"SuperHeavy_\d+": ("88 mm KwK 43 tank gun", 2)}),
	("Tank guns", "HeavyCaliber/DT100mm/T34_100", {"Cue_T34_100_Fire": "100 mm T-34 gun"}),
	("Tank guns", "HeavyCaliber/D-25T_122MM", {r"DT_122mm_\d+": ("122 mm IS-2 gun", 2)}),
	("Tank guns", "HeavyCaliber/Kwk44_128MM", {r"SuperHeavy_128mm_\d+": "128 mm KwK 44 tank gun"}),
	("Machine guns", "SmallArms/MachineGuns/MG34", {"Cue_MG34_GerTank_6Burst": "MG 34 burst"}),
	("Machine guns", "SmallArms/MachineGuns/MG42_Tank_AJ", {"Cue_MG42_GerTankMG_LongBurst": "MG 42 long burst"}),
	("Machine guns", "SmallArms/MachineGuns/Dshk", {r"Dshk_\d+": ("DShK heavy machine gun", 2)}),
)

VEHICLES = (
	("Aircraft", "Aircraft/PropFlyBy", {r"S_RandomPropFlyBy_[1-9]\d*": ("Propeller aircraft fly-by", 2)}),
	("Aircraft", "Aircraft/GerHo229", {r"S_Ho229_FlyBy_\d+": "Ho 229 jet fly-by"}),
	("Aircraft", "Aircraft/GerJu87", {
		"S_Ju87_StartVTO": "Ju 87 engine starting",
		"Ju87_Flying": ("Ju 87 in flight", 1, "Stuka dive bomber engine"),
	}),
	("Aircraft", "Aircraft/Ju390B", {"JU390B_Flying": "Heavy propeller aircraft in flight"}),
	("Aircraft", "Explosions/Bombs/Launch", {"Cue_BombLaunch": ("Aircraft bomb release", 1, "dive bombing")}),
	("Engines", "EngineSounds/Gas/MoveStart", {
		r"SW_MoveStart_GerWheeled_\d+": ("Wheeled vehicle pulling away", 2),
		r"SW_MoveStart_SovWheeled_\d+": ("Soviet truck pulling away", 2),
		r"SW_MoveStart_GerLight_\d+": ("Light tank pulling away", 2),
	}),
	("Engines", "EngineSounds/MediumTank", {
		"S_Medium_Tank_Driving_Slow": "Tank rolling slowly",
		"S_Medium_Tank_Driving_Fast": "Tank driving fast",
		r"S_TankEngine_MediumIdle_\d+": ("Tank engine idling", 2),
	}),
	("Engines", "EngineSounds/PantherSounds", {
		"S_Panther_Idle": "Panther engine idling",
		"S_Panther_Driving_Fast": "Panther driving fast",
	}),
	("Trains", TRAIN_ENGINES, {"Train_Engine_Loop_1_Dry_Cue": "Train engine"}),
	("Trains", RAILWAY, {"train_tracks_loop_01_Cue": "Train wheels on rails", "train_horn_01_Cue": "Train horn"}),
)

SOUND_RULES = AMBIENCE + RADIO_AND_PICTURE + EXPLOSION_SOUNDS + tuple(
	(group, "WeaponSounds/" + folder, picks) for group, folder, picks in WEAPONS
) + VEHICLES


@dataclass
class Entry:
	path: str
	name: str
	group: str
	kind: str = "SOUND"
	words: str = ""

	@property
	def id(self):
		relative = self.path.removeprefix(SOUNDS) if self.path.startswith(SOUNDS) else self.path.removeprefix("/Game/")
		key = relative.lower()
		if len(key) <= MAX_ID:
			return key
		digest = hashlib.sha1(key.encode("utf-8")).hexdigest()[:HASH_CHARS]
		return key[:MAX_ID - HASH_CHARS - 1] + "_" + digest


def _asset_index():
	registry = unreal.AssetRegistryHelpers.get_asset_registry()
	paths = (SOUNDS.rstrip("/"), INTRO + "/Audio/VO", GAME + "/" + SIREN,
	         GAME + "/Blueprints/Environment/ScavengeObjects/Radixite/Sounds", *EXTERNAL_SOUND_FOLDERS)
	return {
		str(data.package_name): str(data.asset_class_path.asset_name)
		for folder in paths for data in registry.get_assets_by_path(folder, recursive=True)
		if str(data.asset_class_path.asset_name) in SOUND_CLASSES
	}


def _numeric_order(text):
	return [int(part) if part.isdecimal() else part.casefold() for part in re.split(r"(\d+)", text)]


def _friendly(text):
	text = re.sub(r"(?<=[a-z])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])", " ", text)
	text = re.sub(r"_+|(?<=[a-z])(?=\d)", " ", text).strip()
	if not text:
		return text
	return text[0].upper() + text[1:]


def _pick_sounds(index, problems):
	entries = []
	paths_by_folder = defaultdict(list)
	for path in index:
		paths_by_folder[path.rsplit("/", 1)[0]].append(path)
	for group, folder, picks in SOUND_RULES:
		folder_path = folder if folder.startswith("/Game/") else SOUNDS + folder
		paths = paths_by_folder[folder_path]
		for pattern, pick in picks.items():
			name, limit, *keywords = (pick, 1) if isinstance(pick, str) else pick
			matches = [path for path in paths if re.fullmatch(pattern, path.rsplit("/", 1)[-1], re.IGNORECASE)]
			chosen = sorted(matches, key=_numeric_order)[:limit]
			if not chosen:
				problems.append(f"{group}: {folder}/{pattern} found no sound")
			for variant, path in enumerate(chosen, 1):
				label = f"{name} {variant}" if len(chosen) > 1 else name
				entries.append(Entry(path, label, group, words=" ".join(keywords)))
	return entries


def _music_title(stem):
	if stem in MUSIC_NAMES:
		return MUSIC_NAMES[stem]
	stem = re.sub(r"^(?:HorrorCNC_OA_WAV_|(?:CNCTension|CombatOrchestra|TensionOrchestra)_BBMP?_(?:\d+_)?|PostApo_?Orchestra_)",
				  "", stem, flags=re.IGNORECASE)
	stem = re.sub(r"(?:_wav|_cue|_loop|_full_version)$", "", stem, flags=re.IGNORECASE)
	return _friendly(re.sub(r"_Version_(\d+)$", r" (version \1)", stem, flags=re.IGNORECASE))


def _music(index):
	candidates = defaultdict(list)
	for path, sound_class in index.items():
		relative = path.removeprefix(SOUNDS)
		if not relative.startswith("Music/") or relative in MUSIC_DUPLICATES:
			continue
		_, album, *folders, stem = relative.split("/")
		is_loop = "Loops" in folders or re.search(r"_Loop(?:_Cue)?$", stem, re.IGNORECASE) is not None
		track = re.sub(r"(?:_Loop)?_Cue$|_Loop$", "", stem, flags=re.IGNORECASE)
		# Themes take precedence over loop edits of the same track. For loop-only tracks prefer the looping cue.
		prefer_wave = not is_loop
		score = (is_loop, (sound_class == "SoundWave") != prefer_wave, path)
		candidates[(album, track.casefold())].append((score, path, track, is_loop))
	rows = []
	for options in candidates.values():
		_, path, track, is_loop = min(options)
		album = path.removeprefix(SOUNDS + "Music/").split("/", 1)[0]
		name = _music_title(track) + (" (loop)" if is_loop else "")
		rows.append(Entry(path, name, MUSIC_GROUPS.get(album, _friendly(album)), "MUSIC"))
	return sorted(rows, key=lambda row: (row.group.casefold(), row.name.casefold(), row.path))


def _field(row, name, default):
	return next((value for key, value in row.items() if re.sub(r"[\s_]+", "", key).casefold() == name), default)


def _display_text(value):
	if not isinstance(value, str):
		return ""
	if re.match(r"^(?:NSLOCTEXT|LOCTEXT|INVTEXT)\(", value):
		quoted = re.findall(r'"(?:\\.|[^"\\])*"', value)
		return json.loads(quoted[-1]) if quoted else ""
	return value


def _voice_topic(path, table):
	if table == TRANSCRIPTS[1]:
		return "1976 introduction"
	if path.startswith(CAMPAIGN):
		topic = path.removeprefix(CAMPAIGN).split("/", 1)[0]
		return CAMPAIGN_TOPICS.get(topic, _friendly(topic))
	return "Campaign voices"


def _sentence_words(sentence):
	# The engine writes the structs inside an array as text: (Words=((Text="It",StartSeconds=1.0,EndSeconds=1.2),...))
	quoted = re.findall(r'\bText="((?:\\.|[^"\\])*)"', sentence)
	return [re.sub(r"\\(.)", r"\1", word) for word in quoted]


def _transcript_entry(row, table, index, problems):
	voice = _field(row, "voiceline", "")
	match = re.search(r"/Game/[A-Za-z0-9_/-]+", str(voice))
	if not match or match[0] not in index:
		problems.append(f"{table}: missing sound for {_field(row, 'name', voice)} ({voice})")
		return None
	path = match[0]
	sentences = _field(row, "sentences", [])
	words = " ".join(word for sentence in sentences for word in _sentence_words(sentence))
	words = " ".join(words.split())
	if not words:
		problems.append(f"{table}: no transcript text for {path}")
		return None
	lead = words[:LABEL_LIMIT - 3].rsplit(" ", 1)[0] if " " in words[:LABEL_LIMIT - 3] else words[:LABEL_LIMIT - 3]
	name = words if len(words) <= LABEL_LIMIT else lead.rstrip(" ,;:") + "..."
	speaker = _display_text(_field(row, "speakeroverride", "")).strip()
	topic = _voice_topic(path, table)
	return Entry(path, name, speaker or topic, "VOICE", words)


def _is_instruction(path):
	if not path.startswith(CAMPAIGN):
		return False
	relative = path.removeprefix(CAMPAIGN)
	return relative.startswith(INSTRUCTION_FOLDERS) or INSTRUCTION_LINES.fullmatch(relative) is not None


def _limit_cinematic_takes(entries):
	# Status reports have interchangeable takes, while numbered scenes often tell different parts of the story.
	takes = Counter()
	selected = []
	for entry in sorted(entries, key=lambda row: (row.group.casefold(), _numeric_order(row.path))):
		relative = entry.path.removeprefix(CAMPAIGN)
		if NUMBERED_REPORT.fullmatch(relative):
			key = relative.rsplit("_", 1)[0]
			limit = MAX_REPORT_TAKES
		else:
			key = (entry.group, entry.words.casefold())
			limit = MAX_CINEMATIC_TAKES
		takes[key] += 1
		if takes[key] <= limit:
			selected.append(entry)
	return selected


def _cinematic_voices(index, problems):
	entries = []
	covered = set()
	for path in TRANSCRIPTS:
		table = unreal.load_asset(path)
		if not isinstance(table, unreal.DataTable):
			problems.append(f"Missing transcript table: {path}")
			continue
		try:
			rows = json.loads(unreal.DataTableFunctionLibrary.export_data_table_to_json_string(table))
		except (TypeError, ValueError, RuntimeError) as error:
			problems.append(f"Cannot read transcript table {path}: {error}")
			continue
		for row in rows:
			entry = _transcript_entry(row, path, index, problems)
			if not entry or entry.path in covered:
				continue
			covered.add(entry.path)
			if not _is_instruction(entry.path):
				entries.append(entry)

	return _limit_cinematic_takes(entries), covered


def _announcer(index, covered):
	folders = defaultdict(list)
	covered_folders = {path.rsplit("/", 1)[0] for path in covered}
	for path, sound_class in index.items():
		if not path.startswith(SOUNDS + ANNOUNCER) or path in covered or sound_class != "SoundWave":
			continue
		if _is_instruction(path):
			continue
		folder = path.rsplit("/", 1)[0]
		# A transcript makes that scene's lines easier to find than a second folder-labelled entry.
		if folder.startswith(CAMPAIGN) and folder in covered_folders:
			continue
		folders[folder].append(path)

	rows = []
	for folder, paths in sorted(folders.items()):
		leaf = folder.rsplit("/", 1)[-1]
		name = GAMEPLAY_NAMES.get(leaf, _friendly(leaf))
		group = _voice_topic(folder + "/", TRANSCRIPTS[0]) if folder.startswith(CAMPAIGN) else "German announcer"
		rows.append(Entry(min(paths, key=_numeric_order), name, group, "VOICE"))
	return rows


def _propaganda(index):
	rows = []
	for path in sorted(index):
		if not path.startswith(SOUNDS + PROPAGANDA):
			continue
		stem = path.rsplit("/", 1)[-1].removeprefix("Megaphone_").removeprefix("Directorate_")
		rows.append(Entry(path, PROPAGANDA_NAMES.get(stem, _friendly(stem)), "Soviet propaganda", "VOICE"))
	return rows


def _select(problems):
	index = _asset_index()
	voices, covered = _cinematic_voices(index, problems)
	rows = voices + _announcer(index, covered) + _propaganda(index) + _music(index) + _pick_sounds(index, problems)
	selected = {}
	for entry in rows:
		if entry.id in selected:
			problems.append(f"Duplicate sound ID {entry.id}: {selected[entry.id].path}, {entry.path}")
			continue
		selected[entry.id] = entry
	rows = list(selected.values())
	if not MIN_ROWS <= len(rows) <= MAX_ROWS:
		problems.append(f"Selected {len(rows)} sounds; expected roughly {MIN_ROWS}-{MAX_ROWS}")
	return rows


def _vfx(problems):
	explosion_paths = [f"{GAME}/{path}" for path in EXPLOSIONS]
	fire_paths = [f"{GAME}/{path}" for path in FIRES]
	explosions = [unreal.load_asset(path) for path in explosion_paths]
	fires = [unreal.load_asset(path) for path in fire_paths]
	for path, effect in zip(explosion_paths + fire_paths, explosions + fires):
		if not isinstance(effect, unreal.NiagaraSystem):
			problems.append(f"Missing or invalid Niagara system: {path}")
	return explosions, fires


def _make_entry(row):
	sound = unreal.WorldBuilderSound()
	leaf = row.path.rsplit("/", 1)[-1]
	# Import the soft reference as text so the editor never loads all of the audio at once.
	sound.import_text(f'(Sound="{row.path}.{leaf}")')
	sound.set_editor_property("id", row.id)
	sound.set_editor_property("name", row.name)
	sound.set_editor_property("group", row.group)
	sound.set_editor_property("kind", getattr(unreal.WorldBuilderSoundKind, row.kind))
	sound.set_editor_property("words", row.words)
	return sound


def _summary(rows, problems):
	print(f"{ASSET_NAME}: {len(rows)} sounds, {len(problems)} problems")
	counts = Counter((row.kind, row.group) for row in rows)
	for (kind, group), count in sorted(counts.items()):
		print(f"  {kind.lower()} / {group}: {count}")
	for problem in problems:
		unreal.log_warning(problem)


def audit():
	"""Report the selected assets without measuring or writing anything."""
	problems = []
	rows = _select(problems)
	_vfx(problems)
	_summary(rows, problems)
	return problems


def _load_or_create():
	path = f"{ROOT}/{ASSET_NAME}"
	if unreal.EditorAssetLibrary.does_asset_exist(path):
		asset = unreal.load_asset(path)
	else:
		factory = unreal.DataAssetFactory()
		factory.set_editor_property("data_asset_class", unreal.WorldBuilderSoundList)
		tools = unreal.AssetToolsHelpers.get_asset_tools()
		asset = tools.create_asset(ASSET_NAME, ROOT, unreal.WorldBuilderSoundList, factory)
	if not isinstance(asset, unreal.WorldBuilderSoundList):
		raise RuntimeError(f"Could not load or create WorldBuilderSoundList at {path}")
	return asset


def _name_measured_music_loops(asset):
	sounds = asset.get_editor_property("sounds")
	updated = False
	for sound in sounds:
		if sound.get_editor_property("kind") != unreal.WorldBuilderSoundKind.MUSIC or not sound.get_editor_property("loops"):
			continue
		name = str(sound.get_editor_property("name"))
		if not name.endswith(" (loop)"):
			sound.set_editor_property("name", name + " (loop)")
			updated = True
	if updated:
		asset.set_editor_property("sounds", sounds)


def build():
	"""Replace the sound list, measure it, and save only DA_WorldBuilderSounds."""
	problems = []
	rows = _select(problems)
	explosions, fires = _vfx(problems)
	if not rows or not all(isinstance(effect, unreal.NiagaraSystem) for effect in explosions + fires):
		_summary(rows, problems)
		raise RuntimeError("The sound list needs playable sounds and all seven Niagara systems")
	asset = _load_or_create()
	asset.set_editor_property("sounds", [_make_entry(row) for row in rows])
	asset.set_editor_property("explosions", explosions)
	asset.set_editor_property("fires", fires)
	failures = set(asset.measure())
	problems.extend(f"Could not measure {row.name}: {row.path}" for row in rows if row.id in failures)
	_name_measured_music_loops(asset)
	_summary(rows, problems)
	if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
		raise RuntimeError(f"Could not save {ROOT}/{ASSET_NAME}")
	return asset
