"""Time a single offscreen SceneCapture with UE 5.5 D3D12 ProfileGPU markers."""

from collections import defaultdict
import re
import statistics
import time

from pack_paths import PACKED
from r3_settings import VARIANTS

GPU_RESOLUTION = (2560, 1440)
GPU_VIEWS = ("45m", "12m")
GPU_PATHS = ("nanite", "raster")
REPEATS = 6
LOG_PREFIX = rb"LogRHI: (?:Log: )?"
HIERARCHY = re.compile(LOG_PREFIX + rb"( *)[\d.]+%\s*([\d.]+)ms\s+(.*)")
PROFILE_END = re.compile(LOG_PREFIX + rb"Total Nodes \d+ Draws \d+")
PROFILE_START = re.compile(LOG_PREFIX + rb"Perf marker hierarchy,")


def pass_time(block, label, path):
    """Return only the requested pass under this capture's named event root."""
    roots, found, nanite_passes = [], [], []
    for line in block.splitlines():
        match = HIERARCHY.search(line)
        if not match:
            continue
        indent, ms, name = match.groups()
        depth = len(indent)
        while roots and roots[-1][0] >= depth:
            roots.pop()
        words = name.strip().split()
        if not words:
            continue
        if words[:2] == [b"SceneCapture", label.encode("ascii")]:
            roots.append((depth, "capture"))
        elif roots and words[0] == b"BasePass":
            # The RDG draw scope is the first BasePass under this capture;
            # serial raster draws also have a nested marker called BasePass.
            if roots[-1][1] == "capture":
                roots.append((depth, "base"))
                if path == "raster" and re.search(rb"\b[1-9]\d* draws?\b", name):
                    found.append(float(ms))
        elif roots and roots[-1][1] == "base" and words[0] == b"NaniteBasePass":
            # DeferredShadingRenderer.cpp emits a separate NaniteBasePass
            # for the depth prepass. Only this child of BasePass shades GBuffer.
            if path == "nanite":
                dispatches = re.search(rb"\b[1-9]\d* dispatch(?:es)?\b", name)
                nanite_passes.append([float(ms), bool(dispatches)])
                roots.append((depth, "nanite"))
        elif roots and roots[-1][1] == "nanite" and words[0] == b"ShadeGBufferCS":
            # The RHI need not record a dispatch count for indirect shading.
            nanite_passes[-1][1] = True
    found.extend(ms for ms, has_shading in nanite_passes if has_shading)
    return found[0] if len(found) == 1 and found[0] > 0 else None


def import_plane(ue, directory):
    path = PACKED / "SM_CobbleTiming.fbx"
    if not path.is_file():
        raise FileNotFoundError(path)
    options = ue.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.set_editor_property("mesh_type_to_import", ue.FBXImportType.FBXIT_STATIC_MESH)
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    settings = options.static_mesh_import_data
    settings.set_editor_property("build_nanite", True)
    task = ue.AssetImportTask()
    task.filename = str(path)
    task.destination_path = directory
    task.automated = True
    task.save = False
    task.replace_existing = False
    task.factory = ue.FbxFactory()
    task.options = options
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = next((obj for obj in task.get_objects() if isinstance(obj, ue.StaticMesh)), None)
    if mesh is None:
        raise RuntimeError("FBX did not import the timing plane")
    subsystem = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    if not subsystem.get_nanite_settings(mesh).enabled or subsystem.get_num_uv_channels(mesh, 0) < 1:
        raise RuntimeError("Timing plane needs Nanite data and UV0")
    return mesh


class Bench:
    def __init__(self, ue, world, camera, capture, target, actor, materials, log_file, log):
        self.ue, self.world = ue, world
        self.camera, self.capture, self.target = camera, capture, target
        self.actor, self.materials, self.log = actor, materials, log
        self.log_file = log_file
        self.samples = defaultdict(list)
        self.queue = [
            (path, view, VARIANTS[(i + repeat + j) % len(VARIANTS)])
            for path in GPU_PATHS for repeat in range(REPEATS)
            for i in range(len(VARIANTS)) for j, view in enumerate(GPU_VIEWS)
        ]
        self.index = self.frames = 0
        self.log_window = b""
        self.log_offset = 0
        self.expires = 0
        comp = actor.static_mesh_component
        bounds = comp.static_mesh.get_bounding_box()
        spans = bounds.max - bounds.min
        wide, short = max(spans.x, spans.y), min(spans.x, spans.y)
        if wide <= 0 or abs(short / wide - 24 / 33.6) > 0.02 or spans.z > wide * 0.01:
            raise RuntimeError(f"Timing mesh imported with unexpected bounds {spans}")
        scale = 3360 / wide
        actor.set_actor_scale3d(ue.Vector(scale, scale, scale))
        self.focus = actor.get_actor_location() + (bounds.min + bounds.max) * (scale * 0.5)
        self.yaw = 90 if spans.x > spans.y else 0
        capture.set_editor_property("texture_target", target)
        capture.set_editor_property("capture_source", ue.SceneCaptureSource.SCS_SCENE_COLOR_HDR)
        capture.set_editor_property("use_ray_tracing_if_enabled", False)
        capture.set_editor_property("primitive_render_mode", ue.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
        capture.show_only_actor_components(actor, False)
        flags = []
        for name in ("AntiAliasing", "TemporalAA", "GlobalIllumination", "LumenGlobalIllumination",
                     "LumenReflections", "DynamicShadows", "AmbientOcclusion", "ScreenSpaceReflections",
                     "MotionBlur", "Bloom", "Fog", "Decals"):
            flag = ue.EngineShowFlagsSetting()
            flag.set_editor_property("show_flag_name", name)
            flag.set_editor_property("enabled", False)
            flags.append(flag)
        capture.set_editor_property("show_flag_settings", flags)
        settings = capture.get_editor_property("post_process_settings")
        for name, value in (("dynamic_global_illumination_method", ue.DynamicGlobalIlluminationMethod.NONE),
                            ("reflection_method", ue.ReflectionMethod.NONE)):
            settings.set_editor_property("override_" + name, True)
            settings.set_editor_property(name, value)
        capture.set_editor_property("post_process_settings", settings)
        for command in ("r.VSync 0", "r.VSyncEditor 0", "r.AntiAliasingMethod 0", "r.DynamicRes.OperationMode 0",
                        "r.ParallelBasePass 0", "r.RDG.Events 3", "r.ProfileGPU.ShowUI 0", "r.ProfileGPU.ThresholdPercent 0",
                        "r.ProfileGPU.ShowLeafEvents 1", "r.ProfileGPU.ShowEventHistogram 0",
                        'r.ProfileGPU.Root "SceneCapture CobbleTiming*"'):
            self.command(command)
        log(f"GPU setup {GPU_RESOLUTION[0]}x{GPU_RESOLUTION[1]}, D_A UV0, {REPEATS} interleaved repeats per case")

    def command(self, command):
        self.ue.SystemLibrary.execute_console_command(self.world, command)

    def poll_profile(self, label, path):
        try:
            with self.log_file.open("rb") as file:
                file.seek(self.log_offset)
                self.log_window += file.read()
                self.log_offset = file.tell()
        except OSError:
            return False, None
        start = PROFILE_START.search(self.log_window)
        end = PROFILE_END.search(self.log_window, start.end()) if start else None
        if end:
            return True, pass_time(self.log_window[start.end():end.start()], label, path)
        return False, None

    def tick(self):
        path, view, variant = self.queue[self.index]
        label = f"CobbleTiming{self.index:03d}"
        if self.frames == 0:
            if self.index == 0 or path != self.queue[self.index - 1][0]:
                self.command("r.Nanite " + ("1" if path == "nanite" else "0"))
            self.actor.static_mesh_component.set_material(0, self.materials[variant])
            location = self.focus + self.ue.Vector(0, 0, float(view[:-1]) * 100)
            self.camera.set_actor_location_and_rotation(location, self.ue.Rotator(0, -90, self.yaw), False, True)
            self.capture.set_editor_property("profiling_event_name", label)
        if self.frames == 6:
            self.log_offset = self.log_file.stat().st_size if self.log_file.exists() else 0
            self.log_window = b""
            self.expires = time.monotonic() + 1.35
            self.command("ProfileGPU")
        self.capture.capture_scene()
        self.frames += 1
        if self.frames <= 7:
            return False
        completed, ms = self.poll_profile(label, path)
        if not completed and time.monotonic() < self.expires:
            return False
        if ms is not None:
            self.samples[variant, view, path].append(ms)
        self.index += 1
        self.frames = 0
        return self.index == len(self.queue)

    def report(self, reason=""):
        usable = 0
        for path in GPU_PATHS:
            for view in GPU_VIEWS:
                for variant in VARIANTS:
                    values = self.samples[variant, view, path]
                    scope = f"GPU {variant} {view}-{path}"
                    if len(values) < 5:
                        reason_text = reason or "missing, ambiguous or zero-rounded ProfileGPU pass markers"
                        self.log(f"{scope} UNAVAILABLE valid={len(values)}/{REPEATS} ({reason_text})")
                        continue
                    usable += 1
                    self.log(f"{scope} {statistics.median(values):.3f} ms "
                             f"spread={min(values):.2f}..{max(values):.2f} ms n={len(values)}")
        self.log(f"GPU DONE {usable}/{len(VARIANTS) * len(GPU_VIEWS) * len(GPU_PATHS)} usable")
