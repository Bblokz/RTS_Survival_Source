"""Renders the round glass materials to render targets for the concept sheets.

UI-domain materials cannot be drawn on a canvas, so this builds UNSAVED Surface/Unlit/Opaque twins of each master
from the same HLSL string (glass_graph.py), copies the saved instance's parameters into a dynamic instance, and draws
colour (channel 0) and alpha (channel 1) separately into a float render target. A flat sentinel colour (channel 2)
proves the twin's shader is compiled before anything is read back.

Run in a full editor with RHI (one render process at a time):
  UnrealEditor-Cmd.exe <uproject> /Engine/Maps/Entry -ExecCmds="py <this>" -RenderOffscreen -unattended -nosplash ...
Writes Source/Tools/RoundMiniMap/GlassBorder/renders/<name>.bin (float32 RGB rows) + index.txt.
"""
import array
import os
import sys
import time
import traceback

import unreal

HERE = r"D:/UE5Projects/RTS_Survival/Source/Tools/RoundMiniMap/GlassBorder"
sys.path.insert(0, HERE)
import importlib  # noqa: E402
import glass_graph as G  # noqa: E402
importlib.reload(G)

OUT = os.path.join(HERE, "renders")
os.makedirs(OUT, exist_ok=True)
LOG = os.path.join(HERE, "render_out.txt")
ONLY = os.environ.get("RG_ONLY", "")  # optional comma list of spec keys
lines = []


def log(s):
    lines.append("%.1f %s" % (time.time() - T0, s))
    open(LOG, "w", encoding="utf-8").write("\n".join(lines))


T0 = time.time()
MEL = unreal.MaterialEditingLibrary
RL = unreal.RenderingLibrary
TMP = G.FOLDER + "/_PreviewTmp"
VARIANTS = [(480, 0.925), (240, 0.925), (480, 0.88), (480, 0.95), (240, 0.88), (240, 0.95)]


def old_minimap_glass_spec():
    """The unmodified M_UI_MiniMapGlass code + defaults, for the gamma / composite calibration."""
    m = unreal.load_asset("/Game/RTS_Survival/Blueprints/GameUI/MiniMap/M_UI_MiniMapGlass")
    node = MEL.get_material_property_input_node(m, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    custom = MEL.get_inputs_for_material_expression(m, node)[0]
    names = [str(i.get_editor_property("input_name")) for i in custom.get_editor_property("inputs")]
    scalars = []
    vectors = []
    for n in names[1:]:
        if n == "EdgeTint":
            c = MEL.get_material_default_vector_parameter_value(m, n)
            vectors.append((n, (c.r, c.g, c.b, c.a)))
        else:
            scalars.append((n, MEL.get_material_default_scalar_parameter_value(m, n)))
    return dict(code=custom.get_editor_property("code"), scalars=scalars, vectors=vectors, source="calib")


class Job:
    def __init__(self, key, spec, mi_path=None, variants=VARIANTS):
        self.key = key
        self.spec = spec
        self.mi_path = mi_path
        self.variants = variants


def build_jobs():
    jobs = []
    for key, spec in G.SPECS.items():
        if ONLY and key not in ONLY.split(","):
            continue
        jobs.append(Job(key, spec, G.FOLDER + "/" + G.instance_name(key)))
    if not ONLY or "Calib" in ONLY:
        jobs.append(Job("Calib_OldGlass", old_minimap_glass_spec(), None, [(512, None)]))
    return jobs


def mid_for(world, job):
    twin = G.create_material(TMP, "M_Twin_" + job.key, job.spec, preview=True)
    mid = unreal.MaterialLibrary.create_dynamic_material_instance(world, twin)
    if job.mi_path and not os.environ.get("RG_USE_SPEC"):
        mi = unreal.load_asset(job.mi_path)
        for n, _ in job.spec["scalars"]:
            mid.set_scalar_parameter_value(n, MEL.get_material_instance_scalar_parameter_value(mi, n))
        for n, _ in job.spec["vectors"]:
            mid.set_vector_parameter_value(n, MEL.get_material_instance_vector_parameter_value(mi, n))
    return twin, mid


def dump_rt(world, rt, path):
    px = RL.read_render_target_raw(world, rt, False)
    buf = array.array("f")
    for c in px:
        buf.append(c.r)
        buf.append(c.g)
        buf.append(c.b)
    with open(path, "wb") as f:
        buf.tofile(f)
    return len(px)


class Runner:
    def __init__(self):
        self.world = unreal.UnrealEditorSubsystem().get_editor_world()
        self.rts = {}
        self.jobs = build_jobs()
        self.ji = 0
        self.state = "setup"
        self.wait_start = 0.0
        self.handle = None
        self.index = []
        self.busy = False
        self.done = False

    def rt(self, res):
        if res not in self.rts:
            self.rts[res] = RL.create_render_target2d(self.world, res, res, unreal.TextureRenderTargetFormat.RTF_RGBA16F,
                                                      unreal.LinearColor(0, 0, 0, 1), False)
        return self.rts[res]

    def recompile_masters(self):
        if os.environ.get("RG_USE_SPEC"):
            return
        for key in G.SPECS:
            m = unreal.load_asset(G.FOLDER + "/" + G.master_name(key))
            MEL.recompile_material(m)
            log("recompiled UI master %s" % G.master_name(key))

    def tick(self, dt):
        # recompiles / asset creation can pump Slate and re-enter this callback: ignore nested ticks
        if self.busy or self.done:
            return
        self.busy = True
        try:
            self.step()
        except Exception:
            log("FAIL\n" + traceback.format_exc())
            self.finish()
        finally:
            self.busy = False

    def step(self):
        if self.state == "setup":
            self.state = "next"
            self.recompile_masters()
            return
        if self.state == "next":
            if self.ji >= len(self.jobs):
                self.finish()
                return
            job = self.jobs[self.ji]
            self.twin, self.mid = mid_for(self.world, job)
            self.mid.set_scalar_parameter_value("PreviewChannel", 2.0)
            self.wait_start = time.time()
            self.state = "wait"
            log("job %s: waiting for shader" % job.key)
            return
        if self.state == "wait":
            job = self.jobs[self.ji]
            rt = self.rt(64)
            RL.clear_render_target2d(self.world, rt, unreal.LinearColor(0, 0, 0, 1))
            RL.draw_material_to_render_target(self.world, rt, self.mid)
            c = RL.read_render_target_raw_uv(self.world, rt, 0.5, 0.5)
            self.tries = getattr(self, "tries", 0) + 1
            if self.tries % 50 == 1:
                RL.clear_render_target2d(self.world, rt, unreal.LinearColor(0.1, 0.2, 0.3, 1))
                c0 = RL.read_render_target_raw_uv(self.world, rt, 0.5, 0.5)
                RL.draw_material_to_render_target(self.world, rt, self.mid)
                c = RL.read_render_target_raw_uv(self.world, rt, 0.5, 0.5)
                log("  try %d clear=%s drawn=%s" % (self.tries, c0, c))
            if abs(c.r - 0.25) < 0.02 and abs(c.g - 0.5) < 0.02 and abs(c.b - 0.75) < 0.02:
                log("job %s: shader ready after %.1fs" % (job.key, time.time() - self.wait_start))
                self.state = "draw"
            elif time.time() - self.wait_start > 240:
                log("job %s: TIMEOUT waiting for shader (last %s)" % (job.key, c))
                self.ji += 1
                self.state = "next"
            return
        if self.state == "draw":
            job = self.jobs[self.ji]
            for res, inner in job.variants:
                if inner is not None:
                    self.mid.set_scalar_parameter_value("InnerRadius", inner)
                rt = self.rt(res)
                for ch in (0, 1):
                    self.mid.set_scalar_parameter_value("PreviewChannel", float(ch))
                    RL.clear_render_target2d(self.world, rt, unreal.LinearColor(0, 0, 0, 1))
                    RL.draw_material_to_render_target(self.world, rt, self.mid)
                    name = "%s_%d_%s_c%d.bin" % (job.key, res, ("%.3f" % inner) if inner else "def", ch)
                    n = dump_rt(self.world, rt, os.path.join(OUT, name))
                    self.index.append("%s %d" % (name, res))
                    log("  wrote %s (%d px)" % (name, n))
            self.ji += 1
            self.state = "next"
            return

    def finish(self):
        if self.done:
            return
        self.done = True
        open(os.path.join(OUT, "index.txt"), "w").write("\n".join(self.index))
        log("DONE")
        if self.handle is not None:
            unreal.unregister_slate_post_tick_callback(self.handle)
            self.handle = None
        unreal.SystemLibrary.quit_editor()


try:
    RUNNER = Runner()
    RUNNER.handle = unreal.register_slate_post_tick_callback(RUNNER.tick)
    log("registered, %d jobs" % len(RUNNER.jobs))
except Exception:
    log("FAIL setup\n" + traceback.format_exc())
