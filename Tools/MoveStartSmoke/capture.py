# Copyright (C) Bas Blokzijl - All rights reserved.
"""GPU editor worker for look.py. Temporary blank world, no level or asset saves."""

import json
import os
import sys
import time
import traceback
from pathlib import Path

import unreal as u

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "GlobalAbilityIcons")]
import move_recipe as art
import ue_render_unit as studio

OUT = Path(os.environ["MOVE_SMOKE_CAPTURE"])
ROOT = "/Game/RTS_Survival/"
VEHICLES = ROOT + "Blueprints/GroundVehicles/"
TANK = VEHICLES + "TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G"
TRUCK = VEHICLES + "SupplyTruck/BP_Ger_OpelSupplyTruck"
GROUNDS = (
	("/Engine/BasicShapes/BasicShapeMaterial", (1.0, 0.66, 0.38, 1.25)),
	("StarterContent/Materials/M_Ground_Grass", (0.6, 0.5, 0.38, 0.75)),
	("WorldCampaign/MapObjects/Missions/Story/FrozenLake/MI_WP_FL_Snow", (1.35, 1.48, 1.6, 0.90)),
)
V = u.Vector
ACTORS = u.get_editor_subsystem(u.EditorActorSubsystem)
EDITOR = u.get_editor_subsystem(u.UnrealEditorSubsystem)
LEVEL = u.get_editor_subsystem(u.LevelEditorSubsystem)
CONTROL = "Exhaust"
DT = 1 / 60
JOBS = [(CONTROL, 0)] + [(key, row) for row in range(3) for key in art.targets()]
STATE = dict(frame=0, phase="load", live=[], probe=[], serial=0, faults=set(), busy=False)


def load(path):
	obj = u.load_asset(path)
	if obj is None:
		raise RuntimeError("Missing " + path)
	return obj


def chassis(path, name, center, wheeled):
	vehicle = ACTORS.spawn_actor_from_class(u.EditorAssetLibrary.load_blueprint_class(path), center)
	parts = studio._collect_actors(vehicle)
	studio._visible_mesh_components(parts, ())
	for actor in parts:
		for fx in actor.get_components_by_class(u.FXSystemComponent):
			fx.deactivate()
			fx.set_visibility(False)
	for comp in vehicle.get_components_by_class(u.SkeletalMeshComponent):
		mesh = comp.get_editor_property("skinned_asset")
		if mesh and mesh.get_name() == name:
			break
	else:
		raise RuntimeError("Cannot find running gear " + name)
	bounds = mesh.get_bounds()
	extent = bounds.box_extent
	transform = comp.get_world_transform()
	base = transform.transform_location(bounds.origin - V(0, 0, extent.z))
	vehicle.set_actor_location(vehicle.get_actor_location() + (center - base), False, True)
	transform = comp.get_world_transform()
	width = extent.y * abs(comp.get_world_scale().y)
	size = min(1.50, max(0.55, width / 140.0)) * (0.65 if wheeled else 1.0)
	rear = bounds.origin.x - 0.52 * extent.x
	if wheeled:
		bones = ("RL", "RR")
		if any(comp.get_bone_index(bone) < 0 for bone in bones):
			raise RuntimeError("Missing Opel RL/RR wheel bones")
		rear = min(transform.inverse_transform_location(comp.get_socket_location(bone)).x for bone in bones)
		if rear >= bounds.origin.x:
			raise RuntimeError(f"Check Opel rear axle at {rear}")
	points = []
	for sign in (-1, 1):
		contact = transform.transform_location(V(rear, bounds.origin.y + sign * extent.y, bounds.origin.z - extent.z))
		points.append(V(contact.x, contact.y, 0))
	u.log(f"MOVE_SMOKE {name} half width {width:.1f}, scale {size:.3f}, contacts {points}")
	return points, size, comp.get_world_rotation()


def camera(target, distance, yaw):
	rotation = u.Rotator(roll=0, pitch=-50, yaw=yaw)
	eye = target - rotation.get_forward_vector() * distance
	actor, cap, target = studio._make_capture(STATE["world"], 720, u.SceneCaptureSource.SCS_FINAL_COLOR_LDR,
		u.TextureRenderTargetFormat.RTF_RGBA8, [], eye, rotation, 29.0, 0.5, studio.AMBIENT_CUBEMAP, 1.4)
	cap.set_editor_property("primitive_render_mode", u.SceneCapturePrimitiveRenderMode.PRM_RENDER_SCENE_PRIMITIVES)
	return dict(actor=actor, cap=cap, rt=target, ev=0.5)


def ground_tiles(center):
	plane = load("/Engine/BasicShapes/Plane")
	for ix in range(-2, 3):
		for iy in range(-2, 3):
			tile = ACTORS.spawn_actor_from_class(u.StaticMeshActor, center + V(ix * 500, iy * 500, 0))
			tile.static_mesh_component.set_static_mesh(plane)
			tile.set_actor_scale3d(V(5, 5, 1))
			yield tile.static_mesh_component


def fault(message):
	if message not in STATE["faults"]:
		STATE["faults"].add(message)
		u.log_warning("MOVE_SMOKE " + message)
		with (OUT / "faults.txt").open("a", encoding="utf-8") as file:
			print(message, file=file)


def observation(message):
	u.log("MOVE_SMOKE " + message)
	with (OUT / "checks.txt").open("a", encoding="utf-8") as file:
		print(message, file=file)


def phase(name):
	STATE.update(phase=name, frame=0, since=time.monotonic())


def sunlight(pitch, yaw, intensity, color, shadows):
	sun = ACTORS.spawn_actor_from_class(u.DirectionalLight, V(0, 0, 1000), u.Rotator(roll=0, pitch=pitch, yaw=yaw))
	light = sun.light_component
	light.set_mobility(u.ComponentMobility.MOVABLE)
	light.set_intensity(intensity)
	light.set_light_color(u.LinearColor(*color))
	light.set_cast_shadows(shadows)


def stage():
	u.EditorLoadingAndSavingUtils.new_blank_map(False)
	world = EDITOR.get_editor_world()
	STATE["world"] = world
	for command in ("fx.Niagara.ForceWaitForCompilationOnActivate 1", "t.IdleWhenNotForeground 0"):
		u.SystemLibrary.execute_console_command(world, command)
	EDITOR.set_level_viewport_camera_info(V(-1800, 0, 2600), u.Rotator(roll=0, pitch=-55, yaw=0))
	sunlight(-48, -18, 6.0, (1, .97, .92, 1), True)
	sunlight(-32, 155, 2.4, (.78, .88, 1, 1), False)
	STATE.update(vehicles={}, tiles=[], cameras={}, systems={}, mats=[])
	for index, (path, mesh) in enumerate(((TANK, "SK_PanzerIV_Tracks"), (TRUCK, "SK_Ger_Opel"))):
		center = V(0, 3200 * index - 1600, 0)
		STATE["tiles"].extend(ground_tiles(center))
		try:
			vehicle = chassis(path, mesh, center, bool(index))
			STATE["vehicles"][index] = vehicle
			STATE["cameras"][index, False] = camera(center + V(0, 0, 65), 2000, 24)
			STATE["cameras"][index, True] = camera(vehicle[0][0] + V(0, -25, 30), 800, 44)
		except Exception:
			fault(mesh + " " + traceback.format_exc())
	paths = {**art.targets(), CONTROL: art.HOME.rsplit("/", 1)[0] + "/NS_ExhaustTank"}
	for key, path in paths.items():
		try:
			STATE["systems"][key] = load(path)
		except Exception as exc:
			fault(str(exc))
	for row, (path, _) in enumerate(GROUNDS):
		try:
			mat = load(ROOT + path if row else path)
			if not row:
				mat = STATE["tiles"][0].create_dynamic_material_instance(0, mat)
				mat.set_vector_parameter_value("Color", u.LinearColor(.46, .35, .22, 1))
			STATE["mats"].append(mat)
		except Exception as exc:
			fault(str(exc))
			STATE["mats"].append(None)
	phase("warm")


def ground(row):
	for tile in STATE["tiles"]:
		tile.set_material(0, STATE["mats"][row])


def spawn(key, row, point, rotation, scale, side, mode, label):
	fx = None
	try:
		manual = mode == "photo"
		pool = u.NCPoolMethod.MANUAL_RELEASE if mode == "PIE" else u.NCPoolMethod.NONE
		control = key == CONTROL
		if control:
			point, scale = point + V(-40, 35 * side, 65), 1.0
		fx = u.NiagaraFunctionLibrary.spawn_system_at_location(STATE["world"], STATE["systems"][key], point,
			rotation, V(scale, side * scale, scale), False, False, pool, mode == "PIE")
		if not fx:
			raise RuntimeError("spawn returned null")
		if manual:
			fx.set_force_solo(True)
			fx.set_editor_property("allow_scalability", False)
		if not control:
			fx.set_variable_vec2("User.SizeScale", u.Vector2D(scale, scale))
			for slot, channel in enumerate(GROUNDS[row][1]):
				fx.set_custom_primitive_data_float(slot, channel - 1.0)
		fx.activate(True)
		if manual:
			fx.set_component_tick_enabled(False)
		# ActivateInternal checks asset and world readiness before setting the active flag.
		u.log(f"MOVE_SMOKE {label} {fx.get_name()} ready(inferred from activation)={fx.is_active()} soloRequested={manual}")
		if not manual and not fx.is_active():
			fault(label + " inactive on activation, check readiness / culling")
		return label, fx
	except Exception as exc:
		fault(f"{label} spawn failed {exc}")
		if fx:
			fx.set_visibility(False)
	return label, None


def fire(key, row):
	STATE["live"] = []
	for index, (points, scale, rotation) in STATE["vehicles"].items():
		for side, point in zip((-1, 1), points):
			label = f"photo {key} {art.ROWS[row]} vehicle={index} side={side}"
			STATE["live"].append(spawn(key, row, point, rotation, scale, side, "photo", label))


def ready(frame, elapsed):
	# A pending activation normally retries via TickComponent, which is deliberately off here.
	pending = False
	for label, fx in STATE["live"]:
		if not fx or active(fx):
			continue
		try:
			fx.activate(True)
			fx.set_component_tick_enabled(False)
			if active(fx):
				u.log(f"MOVE_SMOKE {label} ready on activation retry {frame}")
			elif frame < 60 and elapsed < 1:
				pending = True
			else:
				fault(label + " activation failed after compile wait")
		except Exception as exc:
			fault(f"{label} activation retry {exc}")
	if not pending:
		phase("shoot")


def active(fx):
	return fx is not None and u.SystemLibrary.is_valid(fx) and fx.is_active()


def sample(fx):
	# A transient one-frame readback. Debug data includes lightweight emitter layouts in 5.5.
	lib = u.NiagaraSimCacheFunctionLibrary
	cache = lib.create_niagara_sim_cache(STATE["world"])
	options = u.NiagaraSimCacheCreateParameters()
	options.set_editor_property("include_debug_data", True)
	lib.capture_niagara_sim_cache_immediate(cache, options, fx, False)
	if not cache.get_num_frames():
		return None, "no simulation frame"
	age = cache.get_start_seconds()
	counts = {}
	for name in cache.get_emitter_names():
		if str(name) != "None":
			try:
				counts[str(name)] = len(cache.read_position_attribute("Position", name, False, 0))
			except Exception as exc:
				counts[str(name)] = str(exc)
	return age, f"emitters={cache.get_num_emitters()} positions={counts}"


def diagnose(live, seconds, key, manual=False, readback=True):
	for label, fx in live:
		if not fx or not u.SystemLibrary.is_valid(fx):
			fault(label + " invalid component")
			continue
		try:
			bounds = u.SystemLibrary.get_component_bounds(fx)
			u.log(f"MOVE_SMOKE {label} {fx.get_name()} t={seconds:.3f} active={active(fx)} visible={fx.is_visible()} bounds={bounds}")
			if not active(fx) or not readback:
				continue
			age, counts = sample(fx)
			u.log(f"MOVE_SMOKE {label} {fx.get_name()} Niagara age={age} {counts}")
			if label.startswith("editor auto"):
				observation(f"{label} world={seconds:.3f} s, Niagara age={age}, {counts}")
			if manual and age is None:
				fault(label + " no simulation frame after advance")
			if manual and age is not None and abs(age - seconds) > .005:
				fault(f"{label} simulation age {age:.4f}, expected {seconds:.4f}")
		except Exception as exc:
			u.log_warning(f"MOVE_SMOKE {label} readback unavailable {exc}")
	name = "NS_ExhaustTank" if key == CONTROL else "NS_MoveStartSmoke"
	try:
		u.SystemLibrary.execute_console_command(STATE["world"], "fx.Niagara.DumpComponents filter=" + name)
	except Exception as exc:
		fault(f"Niagara execution dump {exc}")


def retire(live, pooled=False):
	for label, fx in live:
		if fx and u.SystemLibrary.is_valid(fx):
			try:
				if pooled:
					fx.release_to_pool()
				else:
					fx.set_visibility(False)
					fx.deactivate()
			except Exception as exc:
				fault(f"{label} cleanup {exc}")
	live.clear()


def capture(key, row, stamp):
	frames = {}
	for (index, detail), cam in STATE["cameras"].items():
		if detail and row:
			continue
		view = 3 if detail else row
		try:
			cam["cap"].capture_scene()
			if stamp is None:
				continue
			name = f"{key}_{view}_{stamp:03d}_{index}.png"
			u.RenderingLibrary.export_render_target(STATE["world"], cam["rt"], str(OUT), name)
			if not (OUT / name).is_file():
				raise RuntimeError("Missing capture " + name)
			frames[name] = cam
		except Exception as exc:
			fault(f"{key} view={view} vehicle={index} stamp={stamp} {exc}")
	return frames


def request_meter(key, row):
	# The parent meters the actual LDR PNGs with Pillow, including the render target's output gamma.
	frames = capture(key, row, 0)
	STATE["serial"] += 1
	serial = STATE["serial"]
	STATE.update(plates=frames, reply=OUT / f"ev_{serial}.json")
	temp = OUT / "meter.tmp"
	temp.write_text(json.dumps([serial, list(frames)]), encoding="ascii")
	temp.replace(OUT / "meter.json")
	phase("meter")


def meter(key, row):
	if not STATE["reply"].is_file():
		if time.monotonic() - STATE["since"] < 3:
			return
		fault("No exposure reply from look.py")
		phase("start")
		return
	values = json.loads(STATE["reply"].read_text(encoding="ascii"))
	retry = False
	for name, cam in STATE["plates"].items():
		try:
			mean, change = values[name]
			u.log(f"MOVE_SMOKE {name} mean={mean:.1f} EV bias={cam['ev']:.2f}")
			if not change or STATE["tries"] >= 5:
				continue
			# Bracket any overshoot from the filmic tone curve.
			cam["low" if change > 0 else "high"] = cam["ev"]
			lo, hi = cam.get("low", -8), cam.get("high", 8)
			candidate = cam["ev"] + change
			cam["ev"] = candidate if lo < candidate < hi else (lo + hi) / 2
			pp = cam["cap"].get_editor_property("post_process_settings")
			pp.set_editor_property("auto_exposure_bias", cam["ev"])
			cam["cap"].set_editor_property("post_process_settings", pp)
			retry = True
		except Exception as exc:
			fault(f"Meter {name} {exc}")
	if retry:
		STATE["tries"] += 1
		request_meter(key, row)
	else:
		phase("start")


def warm(frame, elapsed):
	if frame in (1, 8, 15, 22):
		ground((frame // 7) % 3)
	if frame == 1:
		key = next(iter(art.targets()))
		STATE["probe"].append(spawn(key, 0, V(0, 0, 0), u.Rotator(), 1, 1, "editor", "editor auto " + key))
		STATE["auto_start"] = u.GameplayStatics.get_time_seconds(STATE["world"])
	if frame in (6, 13, 20, 32, 90):
		capture("", 0, None)
	if frame == 42 or frame >= 155 or elapsed > 14:
		t = u.GameplayStatics.get_time_seconds(STATE["world"]) - STATE["auto_start"]
		if frame == 42:
			diagnose(STATE["probe"], t, "")
		if frame < 155 and elapsed <= 14:
			return
		if u.ShaderCompilationScreenBPLibrary.are_shaders_compiling():
			if elapsed < 18:
				return
			fault("Shaders still compiling after warm-up")
		diagnose(STATE["probe"], t, "")
		remaining = sum(active(fx) for _, fx in STATE["probe"])
		observation(f"Editor auto reference at world t={t:.3f} s, {remaining} active. Photos use manual steps.")
		retire(STATE["probe"])
		phase("prepare")


def advance():
	# One step per call, stop before another ManualTick can run on a completed instance.
	for _ in range(min(6, STATE["stamps"][0] - STATE["steps"])):
		for label, fx in STATE["live"]:
			if active(fx):
				try:
					fx.advance_simulation(1, DT)
				except Exception as exc:
					fault(f"{label} advance {exc}")
		STATE["steps"] += 1


def next_job():
	retire(STATE["live"])
	JOBS.pop(0)
	phase("prepare" if JOBS else "play")


def shoot(key, row):
	if STATE["steps"] < STATE["stamps"][0]:
		advance()
		return
	step = STATE["stamps"].pop(0)
	live = STATE["live"]
	if step < 150:
		capture(key, row, round(100 * step * DT))
		if step <= 42:
			for label, fx in live:
				if not active(fx):
					fault(f"{label} inactive at {step * DT:.3f}")
	if step in (21, 42, 150):
		diagnose(live, step * DT, key, True, step == (42 if key == CONTROL else 21))
	u.log(f"MOVE_SMOKE {key} {art.ROWS[row]} submitted {step * DT:.3f} s active={sum(active(fx) for _, fx in live)}")
	if step == 150:
		observation(f"Solo {key} {art.ROWS[row]} at 2.500 s, {sum(active(fx) for _, fx in live)} of {len(live)} active")
		for label, fx in live:
			if active(fx):
				fault(label + " still active after 2.500 s of solo simulation")
	if not STATE["stamps"]:
		next_job()


def play():
	# Separate empty PIE map. No vehicle BeginPlay, editor camera, forced solo or manual advance in this test.
	STATE.update(vehicles={}, cameras={}, tiles=[], mats=[], plates={}, world=None)
	u.EditorLoadingAndSavingUtils.new_blank_map(False)
	world = EDITOR.get_editor_world()
	world.get_world_settings().set_editor_property("default_game_mode", u.load_class(None, "/Script/Engine.GameModeBase"))
	LEVEL.editor_request_begin_play()
	phase("wait_pie")


def pooled(frame, elapsed):
	if elapsed > 15:
		fault("PIE did not start or did not reach 2.5 seconds")
		finish()
		return
	if STATE["phase"] == "wait_pie":
		world = EDITOR.get_game_world()
		if not world or frame < 10:
			return
		STATE["world"] = world
		u.GameplayStatics.set_game_paused(world, False)
		for index, key in enumerate(art.targets()):
			for side in (-1, 1):
				label = f"PIE {key} side={side}"
				point = V(600, 500 * (index - 1) + 120 * side, 0)
				STATE["live"].append(spawn(key, 0, point, u.Rotator(), 1, side, "PIE", label))
		STATE.update(start=u.GameplayStatics.get_time_seconds(world), sampled=False)
		phase("pooled")
		return
	t = u.GameplayStatics.get_time_seconds(STATE["world"]) - STATE["start"]
	live = STATE["live"]
	if t >= .35 - .001 and not STATE["sampled"]:
		STATE["sampled"] = True
		diagnose(live, t, "")
		for label, fx in live:
			if not active(fx):
				fault(f"{label} not running at {t:.3f}")
	if t < 2.499:
		return
	diagnose(live, t, "", readback=False)
	for label, fx in live:
		if active(fx):
			fault(f"{label} still active after {t:.3f} s before pool release")
	observation(f"PIE before ManualRelease at {t:.3f} s, {sum(active(fx) for _, fx in live)} of {len(live)} active")
	retire(live, True)
	LEVEL.editor_request_end_play()
	phase("exit")


def step():
	STATE["frame"] += 1
	frame, name = STATE["frame"], STATE["phase"]
	elapsed = time.monotonic() - STATE.get("since", 0)
	if name == "load":
		if frame == 30:
			stage()
		return
	if name == "warm":
		warm(frame, elapsed)
		return
	if name == "play":
		play()
		return
	if name in ("wait_pie", "pooled"):
		pooled(frame, elapsed)
		return
	if name == "exit":
		if not EDITOR.get_game_world() or elapsed > 3:
			finish()
		return
	key, row = JOBS[0]
	if name == "prepare":
		if frame == 1 and STATE.get("ground") != row:
			ground(row)
			for cam in STATE["cameras"].values():
				cam.pop("low", None)
				cam.pop("high", None)
		if STATE.get("ground") == row:
			capture(key, row, 0)
			phase("start")
		elif frame >= 12:
			STATE.update(ground=row, tries=1)
			request_meter(key, row)
	elif name == "meter":
		meter(key, row)
	elif name == "start":
		fire(key, row)
		stamps = [42] if key == CONTROL else [round(t * .6) for t in art.TIMES] + [150]
		STATE.update(stamps=stamps, steps=0)
		phase("ready")
	elif name == "ready":
		ready(frame, elapsed)
	elif name == "shoot":
		shoot(key, row)


def finish():
	phase("done")
	(OUT / "complete.txt").write_text(f"Finished with {len(STATE['faults'])} faults", encoding="ascii")
	u.SystemLibrary.quit_editor()


def tick(delta):
	if STATE["phase"] == "done" or STATE["busy"]:
		return
	STATE["busy"] = True
	try:
		step()
	except Exception:
		name = STATE["phase"]
		fault(f"{name} {JOBS[:1]} {traceback.format_exc()}")
		if name == "warm":
			retire(STATE["probe"])
			phase("prepare")
		elif name in ("prepare", "meter"):
			phase("start")
		elif name == "ready":
			phase("shoot")
		elif name in ("start", "shoot"):
			next_job()
		else:
			finish()
	finally:
		STATE["busy"] = False


u.register_slate_post_tick_callback(tick)
