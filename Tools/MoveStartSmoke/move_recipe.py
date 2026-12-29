# Copyright (C) Bas Blokzijl - All rights reserved.
"""Move-start art settings, in cm and seconds. Also importable outside Unreal."""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parents[2]
SAVED = PROJECT / "Saved/MoveStartSmoke/look"
sys.path.insert(0, str(HERE.parent / "ImpactVfx"))
import make_recipe as mr

PICK = "B"  # Empty builds the three trials. Set to A, B or C to create ONLY the final asset.
HOME = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/TrackSmoke/MoveStart"
SYSTEM = HOME + "/NS_MoveStartSmoke"
MATERIAL = HOME + "/M_MoveStartSmoke"
FLIPBOOK = "/Game/RTS_Survival/SpecialEffects/Dependencies/Explosions/Textures/Smoke2b_2K"
BOUNDS = "(Min=(X=-245,Y=-145,Z=-130),Max=(X=265,Y=220,Z=195),IsValid=True)"
POOL_SIZE = 30 * 2
PRIME_SIZE = 2
LABELS = {"A": "Light", "B": "Medium", "C": "Strong"}
# Luminance, peak opacity target, veil density, outer wisp density. Keep the edges translucent even on C.
STRENGTH = {"A": (0.23, 0.72, 0.400, 0.520), "B": (0.28, 0.76, 0.430, 0.560), "C": (0.33, 0.80, 0.470, 0.600)}
TIMES = (10, 35, 70, 120, 180)  # hundredths
ROWS = ("Sand", "Grass", "Snow", "Sand detail")


def targets():
	if PICK and PICK not in LABELS:
		raise ValueError("PICK must be empty or A, B, C")
	return {PICK: SYSTEM} if PICK else {key: SYSTEM + "_" + key for key in LABELS}


def layer(name, bursts, life, size, offset, box, slow, fast, drag, spin, key, alpha, grow, start_frame):
	level, _, centre, outer = STRENGTH[key]
	density = centre if name == "Veil" else outer
	low, high = (level,) * 3 + (0.92,), (level,) * 3 + (1.0,)
	alpha = [(time, value * density) for time, value in alpha]
	end = life[1] + bursts[-1][0] + 0.12
	# Use the developed part of the track-dust animation, with different phases on adjacent layers.
	entry = mr.stateless_layer(name, mr.material("M_MoveStartSmoke", HOME), (8, 8), 64, bursts, life, size, low, high,
		("point", 0, 0, 0), drag, grow, alpha, rotation=(-180, 180), shadows=False, sort=False)
	entry["sprite_scale_parameter"] = "SizeScale"
	entry["emitter_properties"] = {
		"bDeterministic": "False", "FixedBounds": BOUNDS, "SpawnInfos": mr.bursts(*bursts),
		"EmitterState": "(InactiveResponse=Complete,LoopBehavior=Once,LoopCount=1,LoopDurationMode=Fixed,"
						"bLoopDelayEnabled=False,bEnableDistanceCulling=False,LoopDuration=" + mr.float_range(end) + ")",
	}
	modules = entry["modules"]
	init = modules["InitializeParticle"]
	init["MassDistribution"] = mr.float_range(0.94, 1.06)
	# Position uses Values, unlike the range-only velocity distribution.
	channels = ",".join(map(mr.num, offset))
	init["InitialPositionDistribution"] = f"(Mode=NonUniformConstant,ChannelConstantsAndRanges=({channels}))"
	modules["ShapeLocation"] = {"ShapePrimitive": "Box", "BoxSize": mr.vec3(box), "bBoxSurfaceOnly": "False"}
	channels = ",".join(map(mr.num, slow + fast))
	velocity = f"(Mode=NonUniformRange,ChannelConstantsAndRanges=({channels}),Min={mr.vec3(slow)},Max={mr.vec3(fast)})"
	modules["AddVelocity"] = {"VelocityType": "Linear", "CoordinateSpace": "Local", "LinearVelocityDistribution": velocity}
	modules["SpriteRotationRate"] = {"RotationRateDistribution": mr.float_range(*spin)}
	modules["SubUVAnimation"] = {
		"NumFrames": "64", "AnimationMode": "Linear",
		"bStartFrameRangeOverride_Enabled": "True", "StartFrameRangeOverride": str(start_frame),
		# UE 5.5 multiplies normalized frame by 64 after dividing these endpoints by 63. Keep both samples inside the sheet.
		"bEndFrameRangeOverride_Enabled": "True", "EndFrameRangeOverride": "61",
	}
	for key in ("AccelerationForce", "CurlNoiseForce", "GravityForce"):
		modules[key] = {"bModuleEnabled": "False"}
	for key, values in modules.items():
		values.setdefault("bModuleEnabled", "True")
	return entry


def layers(key):
	# Same birth bands, opposing roll and axle wisp at every strength. Use the late part of the track flipbook.
	rear = layer("Bite", [(0, 4, 4), (0.065, 2, 2)], (1.32, 1.61), (94, 122),
		(-42, 2, 12), (74, 14, 7), (-54, 172, 57), (20, 237, 96),
		4.10, (-132, -62), key,
		[(0, 0), (0.075, 0.12), (0.20, 0.205), (0.42, 0.18), (0.60, 0.115), (0.80, 0.04), (1, 0)],
		[(0, 0.55), (0.21, 0.98), (0.54, 1.25), (1, 1.50)], 31)
	front = layer("Wash", [(0.025, 3, 3), (0.115, 2, 2)], (1.57, 1.96), (100, 126),
		(45, 4, 18), (84, 16, 8), (-31, 119, 58), (20, 161, 84),
		2.90, (51, 105), key,
		[(0, 0), (0.075, 0.14), (0.18, 0.20), (0.43, 0.19), (0.58, 0.135), (0.78, 0.055), (1, 0)],
		[(0, 0.55), (0.18, 0.97), (0.51, 1.25), (1, 1.50)], 35)
	veil = layer("Veil", [(0.048, 3, 3), (0.093, 2, 2)], (1.42, 1.83), (68, 83),
		(6, 3, 11), (62, 11, 6), (-44, 132, 50), (26, 196, 86),
		3.30, (-45, 42), key,
		[(0, 0), (0.09, 0.21), (0.145, 0.535), (0.36, 0.47), (0.52, 0.29), (0.72, 0.09), (1, 0)],
		[(0, 0.54), (0.18, 0.99), (0.55, 1.32), (1, 1.65)], 42)
	return [rear, front, veil]


def recipe():
	return {"systems": [{"target": path, "base": mr.FOUNTAIN.split(".")[0], "disable": ["Fountain"],
						 "max_pool_size": POOL_SIZE, "pool_prime_size": PRIME_SIZE, "stateless": layers(key)} for key, path in targets().items()]}
