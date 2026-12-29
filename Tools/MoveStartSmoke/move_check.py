# Copyright (C) Bas Blokzijl - All rights reserved.
"""Check ObjectExporterT3D output, including private emitter handles and the actual exposed parameter store."""
import math
import re
import struct

from move_recipe import BOUNDS

# T3D is a delta from UE 5.5 class defaults. Only restore known defaults, never copy a missing value from the recipe.
DEFAULTS = {
	"bSubImageBlend": "True", "AnimationMode": "Linear",
	"bModuleEnabled": "True", "bDeterministic": "False", "bBoxSurfaceOnly": "False", "VelocityType": "Linear",
	"CoordinateSpace": "Local", "PivotInUVSpace": "(X=0.5,Y=0.5)", "SortMode": "None", "WarmupTime": "0", "bDeterminism": "False",
	"InactiveResponse": "Complete", "LoopCount": "1", "LoopDurationMode": "Fixed", "bLoopDelayEnabled": "False",
	"bEnableDistanceCulling": "False", "Type": "Burst", "SpawnTime": "0", "bEnabled": "True", "Amount": "()",
	"Time": "0", "Value": "0", "bIsEnabled": "True",
}


def parse(value):
	"""Parse the subset of UE struct/array text used in the recipe. Keep empty curve keys and exact array lengths."""
	if not value.startswith("("):
		return value.strip('"')
	parts, depth, start = [], 0, 1
	for pos, char in enumerate(value[1:], 1):
		if depth == 0 and char in ",)":
			parts.append(value[start:pos].strip())
			start = pos + 1
		depth += (char == "(") - (char == ")")
	if parts == [""]:
		return {}
	if re.match(r"\w+=", parts[0]):
		return {key: parse(item) for key, item in (part.split("=", 1) for part in parts)}
	return [parse(part) for part in parts]


def default(path, key):
	if path.endswith(".Amount") and key in ("Min", "Max"):
		return "1"
	if key == "Mode":
		return "NonUniformConstant" if path.endswith("InitialPositionDistribution") else "UniformConstant"
	return DEFAULTS.get(key)


def compare(errors, path, want, got):
	if isinstance(want, dict) and isinstance(got, dict):
		for key, item in want.items():
			actual = got.get(key)
			if actual is None:
				value = default(path, key)
				actual = parse(value) if value is not None else None
			compare(errors, path + "." + key, item, actual)
		return
	if isinstance(want, list) and isinstance(got, list):
		compare(errors, path + ".count", len(want), len(got))
		for index, (item, actual) in enumerate(zip(want, got)):
			compare(errors, f"{path}[{index}]", item, actual)
		return
	if want == got:
		return
	try:
		if math.isclose(float(want), float(got), rel_tol=0.000002, abs_tol=0.000002):
			return
	except (ValueError, TypeError):
		pass
	errors.append(f"{path} expected {str(want)[:180]}, got {str(got)[:180]}")


def properties(body, indent):
	return dict(re.findall(r"^" + " " * indent + r"(\w+(?:\(\d+\))?)=(.*)$", body, re.M))


def check_values(errors, path, expected, actual):
	for name, value in expected.items():
		raw = actual.get(name, default(path, name))
		if name == "SpawnInfos":
			items = [parse(v) for k, v in actual.items() if k.startswith("SpawnInfos(")]
			compare(errors, path + "." + name, parse(value), items)
			continue
		if name == "Material" and raw:
			raw = raw.split("'")[1] if "'" in raw else raw
		found = parse(raw) if raw is not None else None
		target = parse(value)
		if name == "InitialPositionDistribution":
			vector = dict(zip("XYZ", target["ChannelConstantsAndRanges"]))
			target["Values"] = [vector, vector]
		compare(errors, path + "." + name, target, found)


def objects(body, depth, cls):
	prefix = " " * depth
	pattern = (rf'^{prefix}Begin Object Name="([^"]+)" ExportPath="/Script/Niagara\.{cls}\x27[^\n]*\n'
			   rf'(.*?)^{prefix}End Object')
	return re.findall(pattern, body, re.M | re.S)


def check_layer(errors, path, entry, body):
	check_values(errors, path, entry["emitter_properties"], properties(body, 6))
	renderers = objects(body, 6, "NiagaraSpriteRendererProperties")
	compare(errors, path + ".sprite renderers", 1, len(renderers))
	for _, renderer in renderers:
		check_values(errors, path + ".renderer", entry["renderer"], properties(renderer, 9))
	modules = {kind: properties(block, 9) for _, kind, block in objects(body, 6, r"NiagaraStatelessModule_(\w+)")}
	for kind, expected in entry["modules"].items():
		if kind not in modules:
			errors.append(path + " missing module " + kind)
			continue
		check_values(errors, path + "." + kind, expected, modules[kind])
	enabled = {k for k, props in modules.items() if props.get("bModuleEnabled", "True") == "True"}
	wanted = {k for k, props in entry["modules"].items() if props["bModuleEnabled"] == "True"}
	compare(errors, path + ".active modules", sorted(wanted | {"SolveVelocitiesAndForces"}), sorted(enabled))
	binding = parse(modules.get("ScaleSpriteSize", {}).get("ScaleCurveRange", "()"))
	for key in ("ResolvedParameter", "AliasedParameter"):
		compare(errors, path + "." + key, {"Name": "User." + entry["sprite_scale_parameter"]}, binding.get(key))


def check_budget(entry):
	"""Check authored extremes before creating packages. The export check then verifies those same properties."""
	errors = []
	name = entry["target"].split("/")[-1]
	compare(errors, name + ".max_pool_size", 60, entry["max_pool_size"])
	compare(errors, name + ".pool_prime_size", 2, entry["pool_prime_size"])
	count = 0
	bounds = parse(BOUNDS)
	for layer in entry["stateless"]:
		path = name + "." + layer["name"]
		props, modules = layer["emitter_properties"], layer["modules"]
		spawns = parse(props["SpawnInfos"])
		count += sum(int(s["Amount"]["Max"]) for s in spawns)
		init = modules["InitializeParticle"]
		life = float(parse(init["LifetimeDistribution"])["Max"])
		end = float(parse(props["EmitterState"])["LoopDuration"]["Max"])
		if not max(float(s["SpawnTime"]) for s in spawns) + life <= end <= 2.3:
			errors.append(f"{path} loop {end} must cover the last sprite and finish by 2.3 s")
		# With drag alone, travel never exceeds v * mass / drag. A rotating square needs half its diagonal.
		travel = float(parse(init["MassDistribution"])["Max"]) / float(parse(modules["Drag"]["DragDistribution"])["Min"])
		growth = parse(modules["ScaleSpriteSize"]["ScaleDistribution"])["ChannelCurves"][0]["Keys"]
		radius = float(parse(init["SpriteSizeDistribution"])["Max"]["X"]) * max(float(k["Value"]) for k in growth) / math.sqrt(2)
		origin = parse(init["InitialPositionDistribution"])["ChannelConstantsAndRanges"]
		box = parse(modules["ShapeLocation"]["BoxSize"])
		velocity = parse(modules["AddVelocity"]["LinearVelocityDistribution"])
		for axis, center in zip("XYZ", origin):
			half = float(box[axis]) * 0.5 + radius
			low = float(center) - half + min(0, float(velocity["Min"][axis])) * travel
			high = float(center) + half + max(0, float(velocity["Max"][axis])) * travel
			if low < float(bounds["Min"][axis]) or high > float(bounds["Max"][axis]):
				errors.append(f"{path} {axis} range {low:.2f} to {high:.2f} exceeds fixed bounds")
	if count > 16:
		errors.append(f"{name} spawns {count} sprites per side, maximum 16")
	return errors


def check_system(entry, text):
	errors = []
	path = entry["target"].split("/")[-1]
	root = properties(text, 3)
	check_values(errors, path, {"bFixedBounds": "True", "FixedBounds": BOUNDS, "WarmupTime": "0", "bDeterminism": "False"}, root)
	compare(errors, path + ".MaxPoolSize", entry["max_pool_size"], root.get("MaxPoolSize"))
	compare(errors, path + ".PoolPrimeSize", entry["pool_prime_size"], root.get("PoolPrimeSize"))
	handles = [parse(v) for k, v in root.items() if k.startswith("EmitterHandles(")]
	expected = {layer["name"]: layer for layer in entry["stateless"]}
	compare(errors, path + ".handles", sorted([*expected, *entry["disable"]]), sorted(h["Name"] for h in handles))
	emitters = dict(objects(text, 3, "NiagaraStatelessEmitter"))
	for handle in handles:
		name = handle["Name"]
		check = {"bIsEnabled": str(name in expected), "EmitterMode": "Stateless"}
		compare(errors, path + "." + name, check, handle)
		if name in expected:
			ref = handle.get("StatelessEmitter", "").rstrip("'").split("'")[-1]
			check_layer(errors, path + "." + name, expected[name], emitters.get(ref, ""))
	store = parse(root.get("ExposedParameters", "()"))
	params = [p for p in store.get("SortedParameterOffsets", []) if p.get("Name") == "User.SizeScale"]
	compare(errors, path + ".User.SizeScale count", 1, len(params))
	if params:
		offset = int(params[0].get("Offset", 0))
		raw = bytes(map(int, store.get("ParameterData", [])[offset:offset + 8]))
		compare(errors, path + ".User.SizeScale default", struct.pack("<ff", 1, 1), raw)
	return errors


def read_flipbook(np):
	"""Decode the top BC3 mip from the local Windows cook. Only the standalone desktop check needs NumPy."""
	from move_recipe import FLIPBOOK, PROJECT
	path = PROJECT / "Saved/Cooked/Windows/RTS_Survival/Content" / FLIPBOOK.removeprefix("/Game/")
	if b"PF_DXT5" not in path.with_suffix(".uasset").read_bytes():
		raise ValueError(f"{path} expected 2048 square DXT5")
	bits = np.fromfile(path.with_suffix(".ubulk"), dtype="<u8", count=2048 * 2048 // 8)
	def cells(values):
		pixels = values.reshape(512, 512, 4, 4).transpose(0, 2, 1, 3)
		return pixels.reshape(8, 256, 8, 256).transpose(0, 2, 1, 3).reshape(64, 256, 256).astype(np.float32)
	alpha, rgb = bits[::2], bits[1::2]
	a = (alpha & 255).astype(float)[:, None]
	b = ((alpha >> 8) & 255).astype(float)[:, None]
	i = ((alpha[:, None] >> np.arange(16, 64, 3, dtype=np.uint64)) & 7).astype(float)
	blend = a + (b - a) * (i - 1) / np.where(a > b, 7, 5)
	mask = np.where(i == 0, a, np.where(i == 1, b, np.where((a <= b) & (i >= 6), (i - 6) * 255, blend)))
	r0, r1 = ((rgb >> shift) & 31 for shift in (11, 27))
	weight = np.array([0, 1, 1 / 3, 2 / 3])[(rgb[:, None] >> np.arange(32, 64, 2, dtype=np.uint64)) & 3]
	red = cells((r0[:, None] * (1 - weight) + r1[:, None] * weight) / 31)
	return cells(mask / 255), np.where(red < .04045, red / 12.92, ((red + .055) / 1.055) ** 2.4)


def sample_cards(layer, rng):
	modules = layer["modules"]
	init = modules["InitializeParticle"]
	def curve(module, index):
		keys = parse(modules[module]["ScaleDistribution"])["ChannelCurves"][index]["Keys"]
		return tuple(zip(*[(float(k["Time"]), float(k["Value"])) for k in keys]))
	def draw(prop, channel=None):
		return rng.uniform(*(float(prop[k][channel] if channel else prop[k]) for k in ("Min", "Max")))
	growth, alpha = curve("ScaleSpriteSize", 0), curve("ScaleColor", 3)
	origin = parse(init["InitialPositionDistribution"])["ChannelConstantsAndRanges"]
	box = parse(modules["ShapeLocation"]["BoxSize"])
	velocity = parse(modules["AddVelocity"]["LinearVelocityDistribution"])
	spin = parse(modules["SpriteRotationRate"]["RotationRateDistribution"])
	start = int(modules["SubUVAnimation"]["StartFrameRangeOverride"])
	for spawn in parse(layer["emitter_properties"]["SpawnInfos"]):
		for _ in range(int(spawn["Amount"]["Max"])):
			point = [float(x) + rng.uniform(-.5, .5) * float(box[k]) for x, k in zip(origin, "XYZ")]
			speed = [draw(velocity, axis) for axis in "XYZ"]
			decay = draw(parse(modules["Drag"]["DragDistribution"])) / draw(parse(init["MassDistribution"]))
			yield (float(spawn["SpawnTime"]), draw(parse(init["LifetimeDistribution"])), point, speed, decay,
				   draw(parse(init["SpriteSizeDistribution"]), "X"), draw(parse(init["SpriteRotationDistribution"])), draw(spin),
				   draw(parse(init["ColorDistribution"]), "A"), growth, alpha, start)


def grid_at(np, metres, scale=1.04):
	# Same projection as UT_RunningGear at 1280x720. Undo the vehicle scale once for both positions and sizes.
	fov = 60 if metres == 20 else 72
	pixels = 640 * scale / (metres * 100 * math.tan(math.radians(fov / 2)))
	h, w = 86, 61 if metres == 20 else 44
	row, col = np.mgrid[-h:h, -w:w].astype(np.float32)
	return (col + .5) / pixels + 42, 22 - (row + .5) / pixels


def radius(np, grid):
	# 90 cm across by 230 cm along at Panzer scale. Project length from 50 degrees above the horizontal.
	return np.hypot((grid[0] - 42) * 1.04 / 45, (grid[1] - 22) * 1.04 / (115 * .766))


def optical_depth(np, atlas, grid, cards, t):
	"""Return summed optical depth at unit ground opacity. No depth intersections or hull occlusion on a flat swatch."""
	def smooth(a, b, x):
		v = np.clip((x - a) / (b - a), 0, 1)
		return v * v * (3 - 2 * v)
	depth = np.zeros_like(grid[0])
	for born, life, origin, speed, decay, size, angle, spin, tint, growth, alpha, start in cards:
		dt = t - born
		if not 0 < dt < life:
			continue
		age = dt / life
		travel = (1 - math.exp(-decay * dt)) / decay
		x, y, z = [p + v * travel for p, v in zip(origin, speed)]
		a = math.radians(angle + spin * dt)
		w = size * np.interp(age, *growth)
		dx, dy = grid[0] - y, grid[1] - (.766 * x + .643 * z)
		u = .5 + (dx * math.cos(a) + dy * math.sin(a)) / w
		v = .5 + (dx * math.sin(a) - dy * math.cos(a)) / w
		inside = (u > 0) & (u < 1) & (v > 0) & (v < 1)
		u, v = u[inside], v[inside]
		i, j = (v * 256).astype(int), (u * 256).astype(int)
		f = (start + age * (61 - start)) * 64 / 63
		m, red = [img[int(f), i, j] * (1 - f % 1) + img[int(f) + 1, i, j] * (f % 1) for img in atlas]
		edge = smooth(0, .085, .5 - np.maximum(abs(u - .5), abs(v - .5)))
		core = 1 - smooth(.015, .18, (u - .5) ** 2 + (v - .5) ** 2)
		fold = smooth(.029, .104, red)
		wear = smooth(.40, .97, age) * (.28 + .58 * core)
		coverage = edge * np.maximum(0, m * (.06 + .94 * fold) - wear)
		depth[inside] += coverage * np.interp(age, *alpha) * tint
	return depth


# Clean plate means in linearized sRGB. Grass and snow are estimates. CPD comes from MoveStartSmokeMatchTest.
SAND = (1, .66, .38, 1.25)
SWATCHES = (
	("Sunlit sand", (.271, .087, .022), SAND),
	("Hull shadow", (.006, .001, .000), SAND),
	("Snow", (.78, .82, .87), (1.35, 1.48, 1.6, .9)),
	("Dark grass", (.048, .096, .030), (.6, .5, .38, .75)),
)
LUMA = (.2126, .7152, .0722)
PEAK_TIME = .55


def stack(layers, seed):
	import random
	rng = random.Random(seed)
	return [card for layer in layers for card in sample_cards(layer, rng)]


def profile(np, atlas, layers, key, target, errors):
	grid = grid_at(np, 20)
	r = radius(np, grid)
	centre, shoulder = r < .27, abs(r - .5) < .055
	times = (.1, .3, .45, PEAK_TIME, .65, .75, .9, 1.2, 1.6, 2.2)
	peaks, rings, centres = [], [], []
	for seed in range(64):
		cards = stack(layers, seed)
		frames = [optical_depth(np, atlas, grid, cards, t) for t in times]
		alpha = 1 - np.exp(-SAND[3] * np.array(frames))
		centres.append(alpha[times.index(PEAK_TIME), centre].mean())
		peaks.append(alpha[:, centre].max(axis=1))
		rings.append(alpha[:, shoulder].mean(axis=1))
	peaks, rings = np.array(peaks), np.array(rings)
	peak = np.median(peaks.max(axis=1))
	ring = np.median(rings[:, times.index(PEAK_TIME)])
	print(f"{key} centre peak {peak:.4f}   half radius {ring:.4f}   median centre by time {np.median(peaks, axis=0).round(3)}")
	if abs(peak - target) > .005 or not .30 <= ring <= .50 or peaks[:, -1].max() > 0:
		errors.append(f"{key} expected peak {target}, half radius .30-.50 and zero at 2.2 s")
	# Use the same representative start for every tile. Rank by proximity to the requested centre and typical profile.
	score = abs(peaks[:, times.index(PEAK_TIME)] - target) + abs(rings[:, times.index(PEAK_TIME)] - ring)
	return score + abs(np.array(centres) - np.median(centres))


def smoke_color(np, layers, level, tint):
	hue = 1 + .30 * np.clip(np.array(tint[:3]) - 1, -1, 1)
	for layer in layers:
		modules = layer["modules"]
		rgb = parse(modules["InitializeParticle"]["ColorDistribution"])
		curves = parse(modules["ScaleColor"]["ScaleDistribution"])["ChannelCurves"]
		if any(float(k["Value"]) != 1 for c in curves[:3] for k in c["Keys"]):
			raise ValueError("RGB must stay constant over life")
		color = np.array([float(rgb["Min"][k]) for k in "RGB"])
		if any(float(rgb["Max"][k]) != level for k in "RGB") or not np.allclose(color, level):
			raise ValueError(f"{layer['name']} expected neutral particle luminance {level}")
	return color * hue / (hue @ LUMA)


def composite(np, depth, grid, index, color):
	from PIL import Image
	_, base, tint = SWATCHES[index]
	# Low-amplitude detail shared by all three grades makes the remaining substrate visible.
	x, y = grid
	grain = np.random.default_rng(index).normal(size=x.shape)
	if index <= 1:
		ripple = np.sin(.63 * x + .19 * y + 1.6 * np.sin(.07 * y + .14 * x))
		grain = .11 * grain + .18 * ripple
	else:
		grain *= .03 if index == 2 else .21
	clean = np.array(base) * np.maximum(.1, 1 + grain - grain.mean())[..., None]
	opacity = 1 - np.exp(-tint[3] * depth[..., None])
	result = clean + (color - clean) * opacity
	window = radius(np, grid) < .27
	y0, y1 = [np.mean(pixels[window] @ LUMA) for pixels in (clean, result)]
	contrast = (y1 - y0) / (y1 + y0)
	srgb = np.where(result <= .0031308, result * 12.92, 1.055 * result ** (1 / 2.4) - .055)
	return Image.fromarray((np.clip(srgb, 0, 1) * 255).round().astype("uint8")), contrast, y1 - y0


def preview(np, atlas, trials, seed, errors):
	from PIL import Image, ImageDraw, ImageFont
	from move_recipe import SAVED, STRENGTH
	page = Image.new("RGB", (1920, 1392), "#10161a")
	draw = ImageDraw.Draw(page)

	def label(x, y, value, size=21, bold=False, ink="#f2f1e9"):
		font = ImageFont.truetype("segoeuib.ttf" if bold else "segoeui.ttf", size)
		draw.text((x, y), value, font=font, fill=ink, anchor="lm")
	gold = "#ffca7b"
	label(28, 43, "Track bite    /    Smoke strength", 36, True)
	label(920, 44, f"Panzer IV    /    one side    /    {PEAK_TIME} s    /    50° down    /    seed {seed}    /    2× pixel display", 23)
	for i, (surface, _, _) in enumerate(SWATCHES):
		label(170 + 438 * i, 108, surface, 25, True, gold)
	for row, (key, layers) in enumerate(trials.items()):
		level = STRENGTH[key][0]
		y = 146 + 398 * row
		label(30, y + 121, key, 57, True, gold)
		label(30, y + 185, f"Y  {level:.2f}", 23, True)
		cards = stack(layers, seed)
		for metres, offset, width in ((20, 0, 244), (35, 248, 176)):
			grid = grid_at(np, metres)
			depth = optical_depth(np, atlas, grid, cards, PEAK_TIME)
			if metres == 20:
				peak = 1 - math.exp(-SAND[3] * depth[radius(np, grid) < .27].max())
				label(30, y + 220, f"α  {peak:.2f}", 23)
			for i, (surface, _, tint) in enumerate(SWATCHES):
				color = smoke_color(np, layers, level, tint)
				swatch, contrast, delta = composite(np, depth, grid, i, color)
				print(f"{key} {metres} m  {surface:12}  Y {color @ LUMA:.3f}  contrast {contrast:+6.1%}  delta Y {delta:+.3f}")
				if key == "B" and metres == 20 and i != 2 and min(abs(contrast), abs(delta)) < .12:
					errors.append(f"20 m B {surface} contrast below 12% or absolute luminance change below .12")
				x = 170 + i * 438 + offset
				page.paste(swatch.resize((width, 344), Image.Resampling.NEAREST), (x, y))
				label(x + 4, y + 364, f"{metres} m    {contrast:+.1%}", 19)
	label(29, 1361, "Offline composite    /    signed Michelson contrast in the centre    /    sand and shadow sampled from Off    /    "
			"estimated snow and grass    /    no hull or depth clipping", 20, ink="#b5c5ce")
	SAVED.mkdir(parents=True, exist_ok=True)
	page.save(SAVED / "preview.png")


def offline():
	import numpy as np
	import move_recipe as art

	atlas = read_flipbook(np)
	errors, scores, trials = [], [], {}
	for key, (_, target, _, _) in art.STRENGTH.items():
		layers = art.layers(key)
		trials[key] = layers
		entry = dict(target=art.SYSTEM + "_" + key, stateless=layers, max_pool_size=art.POOL_SIZE, pool_prime_size=art.PRIME_SIZE)
		errors.extend(check_budget(entry))
		scores.append(profile(np, atlas, layers, key, target, errors))
	seed = int(np.argmin(np.sum(scores, axis=0)))
	preview(np, atlas, trials, seed, errors)
	if errors:
		raise ValueError("\n".join(errors))


if __name__ == "__main__":
	offline()
