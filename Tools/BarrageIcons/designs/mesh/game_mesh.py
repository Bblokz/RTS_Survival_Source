"""Blender 4.0 helpers for the mesh action icons: load a game mesh exported by export_mesh_icon_sources.py
(Saved/MeshIconsPBR/src/<mesh>/<mesh>.obj: metres, Blender axes = Unreal x, -y, z, per-corner UVs + normals, one
`usemtl <slot>_<name>` group per material slot) and give each slot a Principled material built from that mesh's own
game textures (src/<mesh>/*.png, colour space from manifest.json's srgb flag).

Channel packing differs per texture family (all verified on the exports):
  Tank atlas RAOM (Tiger wreck, sandbag wall)  R roughness, G AO, B metallic
  Harvester equipment MAR                       R metallic, G AO, B roughness
  Infantry weapons MetRouAO                     R metallic, G roughness, B AO
  Panzer IV *_S                                 greyscale specular/gloss (as behaviours/_pz4_turret.py)
Normal maps are DirectX (green flipped for Blender).
Unreal placement: ue(loc_cm) converts an Unreal location (cm) to Blender metres; mesh objects keep Unreal's pivot.
"""
import json
import math
import os
import re

import bpy
from mathutils import Matrix, Vector

import pbr_icon_lib as L

SRC = "D:/UE5Projects/RTS_Survival/Saved/MeshIconsPBR/src/"
_MAN = {}


def manifest(mesh):
    if mesh not in _MAN:
        _MAN[mesh] = json.load(open(SRC + mesh + "/manifest.json"))
    return _MAN[mesh]


def ue(loc_cm):
    return Vector((loc_cm[0] / 100.0, -loc_cm[1] / 100.0, loc_cm[2] / 100.0))


# ---------------------------------------------------------------- textures / materials
def tex(nt, mesh, name, non_color=None, interp="Smart"):
    """Image node for src/<mesh>/<name>.png; colour space from the manifest unless forced."""
    if non_color is None:
        non_color = True
        for s in manifest(mesh)["slots"]:
            for t in s["textures"].values():
                if t.get("file") == name + ".png":
                    non_color = not t["srgb"]
    n = nt.nodes.new("ShaderNodeTexImage")
    n.image = bpy.data.images.load(SRC + mesh + "/" + name + ".png", check_existing=True)
    n.image.colorspace_settings.name = "Non-Color" if non_color else "sRGB"
    n.interpolation = interp
    return n


def _math(nt, op, a, b=None):
    m = nt.nodes.new("ShaderNodeMath")
    m.operation = op
    for i, v in enumerate((a, b)):
        if v is None:
            continue
        if isinstance(v, (int, float)):
            m.inputs[i].default_value = v
        else:
            nt.links.new(v, m.inputs[i])
    return m.outputs[0]


def _maprange(nt, v, lo, hi, flo=0.0, fhi=1.0):
    m = nt.nodes.new("ShaderNodeMapRange")
    m.inputs["From Min"].default_value = flo
    m.inputs["From Max"].default_value = fhi
    m.inputs["To Min"].default_value = lo
    m.inputs["To Max"].default_value = hi
    nt.links.new(v, m.inputs["Value"])
    return m.outputs["Result"]


def _mix(nt, fac, a, b, blend="MIX"):
    m = nt.nodes.new("ShaderNodeMixRGB")
    m.blend_type = blend
    for sock, v in ((m.inputs["Fac"], fac), (m.inputs["Color1"], a), (m.inputs["Color2"], b)):
        if isinstance(v, (int, float)):
            sock.default_value = v
        elif isinstance(v, tuple):
            sock.default_value = (*v[:3], 1.0)
        else:
            nt.links.new(v, sock)
    return m.outputs["Color"]


def normal_dx(nt, b, node, strength=1.0):
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(node.outputs["Color"], sep.inputs["Color"])
    comb = nt.nodes.new("ShaderNodeCombineColor")
    nt.links.new(sep.outputs["Red"], comb.inputs["Red"])
    nt.links.new(_math(nt, "SUBTRACT", 1.0, sep.outputs["Green"]), comb.inputs["Green"])
    nt.links.new(sep.outputs["Blue"], comb.inputs["Blue"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nm.inputs["Strength"].default_value = strength
    nt.links.new(comb.outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], b.inputs["Normal"])


def pbr(name, mesh, base, normal=None, packed=None, order="RAOM", rough=(0.35, 0.85), metal=1.0, rough_const=None,
        metal_const=None, ao=0.85, tint=None, bright=1.0, nstrength=1.0, emission=None):
    """Principled material from a mesh's textures.
    packed: packed map name; order: 'RAOM' (R rough, G ao, B metal), 'MAR' (R metal, G ao, B rough),
    'MRAO' (R metal, G rough, B ao), 'S' (greyscale gloss -> rough), 'R' (roughness), 'M' (metallic).
    rough (lo, hi) remaps the roughness channel; metal scales the metallic channel."""
    m, nt, b = L.new_mat(name)
    col = tex(nt, mesh, base).outputs["Color"] if base else None
    if col is not None and tint:
        col = _mix(nt, 1.0, col, tuple(tint), "MULTIPLY")
    if col is not None and bright != 1.0:
        col = _mix(nt, 1.0, col, (bright, bright, bright), "MULTIPLY")
    if packed:
        pk = tex(nt, mesh, packed, non_color=True)
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(pk.outputs["Color"], sep.inputs["Color"])
        ch = {"R": sep.outputs["Red"], "G": sep.outputs["Green"], "B": sep.outputs["Blue"]}
        if order == "S":
            g = nt.nodes.new("ShaderNodeRGBToBW")
            nt.links.new(pk.outputs["Color"], g.inputs["Color"])
            nt.links.new(_maprange(nt, g.outputs["Val"], rough[1], rough[0]), b.inputs["Roughness"])
            nt.links.new(_math(nt, "MULTIPLY", g.outputs["Val"], metal), b.inputs["Metallic"])
        else:
            lay = {"RAOM": ("R", "G", "B"), "MAR": ("B", "G", "R"), "MRAO": ("G", "B", "R"),
                   "R": ("R", None, None), "M": (None, None, "R")}[order]
            if lay[0]:
                nt.links.new(_maprange(nt, ch[lay[0]], rough[0], rough[1]), b.inputs["Roughness"])
            if lay[2]:
                nt.links.new(_math(nt, "MULTIPLY", ch[lay[2]], metal), b.inputs["Metallic"])
            if lay[1] and col is not None and ao > 0:
                aof = _maprange(nt, ch[lay[1]], 1.0 - ao, 1.0)
                col = _mix(nt, 1.0, col, aof, "MULTIPLY")
    if rough_const is not None:
        b.inputs["Roughness"].default_value = rough_const
    if metal_const is not None:
        b.inputs["Metallic"].default_value = metal_const
    if col is not None:
        nt.links.new(col, b.inputs["Base Color"])
    if normal:
        normal_dx(nt, b, tex(nt, mesh, normal, non_color=True), nstrength)
    if emission:
        ecol, estr = emission
        if ecol == "base" and col is not None:   # emission = base colour
            nt.links.new(col, b.inputs["Emission Color"])
        else:
            L.bsdf_set(b, "Emission Color", (*ecol, 1))
        L.bsdf_set(b, "Emission Strength", estr)
    return m


# ---- family presets (one per game material family; all read the mesh's own exports)
def mat_pz4(mesh="SM_PanzerIV_Hull", tint=None, dust=0.0):
    """Panzer IV G desert camo: D + N + greyscale S (TankRoughnessScalar 0.5, TankMetallicScalar 0.75 in game)."""
    return pbr("PzIV_" + mesh, mesh, "Panzer_IV_G_DesertCamo_1", "Panzer_IV_G_N", "Panzer_IV_G_S", "S",
               rough=(0.32, 0.82), metal=0.2, tint=tint, nstrength=1.3)


def mat_tiger_wreck(mesh="SM_Destroyed_Tiger1_Hull", bright=1.0):
    return pbr("TigerWreck_" + mesh, mesh, "T_ScavObj_Ger_Tiger1_Diffuse", "T_Tiger_DessertCamo_Normal",
               "T_Tiger_DessertCamo_RAOM", "RAOM", rough=(0.3, 0.95), metal=0.6, bright=bright, nstrength=1.2)


def mat_burnt(name="EngineBayBurnt"):
    """M_EngineDeckDebris has no textures: charred steel."""
    return L.mat_paint(name, (0.035, 0.03, 0.028), 0.55, 0.8, wear_metal=(0.25, 0.2, 0.17))


def mat_harv_equip(mesh="SK_PZ4Harvester_Equipment"):
    return pbr("HarvEquip_" + mesh, mesh, "T_PZ4Harvester_Equip_D", "T_PZ4Harvester_Equip_N", "T_PZ4Harvester_Equip_MAR",
               "MAR", rough=(0.0, 1.0), metal=1.0, nstrength=1.0)


def mat_crystal(mesh, diffuse="Cristal_3A_Yellow_Cristal_03_Emissive", normal="Cristal_3A_LOW_Cristal_03_Normal",
                glow=0.4, rough=(0.06, 0.4)):
    """MM_Crystal_Emissive: the yellow 'DiffuseMap' doubles as emissive (the crystals glow in game)."""
    return pbr("Crystal_%s_%s" % (mesh, diffuse), mesh, diffuse, normal, "Cristal_3A_LOW_Cristal_03_Roughness", "R",
               rough=rough, metal_const=0.0, emission=("base", glow), nstrength=0.8)


ORE = {  # M_RTS_MetalResource_Ore instance parameters (manifest vectors)
    "Katzengold": dict(tint=(1.83, 1.23, 0.38), a=(0.26, 0.12, 0.03), b=(0.08, 0.035, 0.014)),
    "Glaskopf": dict(tint=(0.96, 0.134, 0.075), a=(0.22, 0.028, 0.012), b=(0.035, 0.009, 0.006)),
    "Blutbarren": None, "Gelbguss": None,
}


def mat_ore(mesh, kind="Katzengold", crust=1.0, crust_tiling=2.5, metal_rough=0.28):
    """M_RTS_MetalResource_Ore rebuilt: T_Metal_Aluminum_D x Tint as bare metal, a crust of CrustColorA/B (rough 0.85)
    over T_RTSNoise_MacroVariation (CrustNoiseTiling 2.5, CrustSharpness 6) - the game material has no colour map."""
    p = ORE.get(kind) or {}
    if not p:
        vec = manifest(mesh)["slots"][0]["material"]["vectors"]
        p = dict(tint=tuple(vec["Tint"][:3]), a=tuple(vec["CrustColorA"][:3]), b=tuple(vec["CrustColorB"][:3]))
    m, nt, b = L.new_mat("Ore_%s_%s" % (mesh, kind))
    uv = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (crust_tiling, crust_tiling, crust_tiling)
    nt.links.new(uv.outputs["UV"], mp.inputs["Vector"])
    al = tex(nt, mesh, "T_Metal_Aluminum_D")
    t = tuple(c / max(1.0, max(p["tint"])) for c in p["tint"])   # keep the hue of over-bright tints
    metalcol = _mix(nt, 1.0, al.outputs["Color"], t, "MULTIPLY")
    nz = tex(nt, mesh, "T_RTSNoise_MacroVariation", non_color=True)
    nt.links.new(mp.outputs["Vector"], nz.inputs["Vector"])
    g = nt.nodes.new("ShaderNodeRGBToBW")
    nt.links.new(nz.outputs["Color"], g.inputs["Color"])
    # sharpened crust mask (more crust in cavities via pointiness-free AO approximation: none; noise only)
    # crust in the darker noise patches (texture median ~0.73): crust 1.0 covers ~30 %, sharpness 6 -> narrow ramp
    thr = 0.52 + 0.12 * crust
    mask = _maprange(nt, g.outputs["Val"], 0.0, 1.0, thr + 1.0 / 12.0, thr - 1.0 / 12.0)
    crustcol = _mix(nt, g.outputs["Val"], p["b"], p["a"])
    col = _mix(nt, mask, metalcol, crustcol)
    nt.links.new(col, b.inputs["Base Color"])
    nt.links.new(_maprange(nt, mask, 1.0, 0.0), b.inputs["Metallic"])
    nt.links.new(_maprange(nt, mask, metal_rough, 0.85), b.inputs["Roughness"])
    normal_dx(nt, b, tex(nt, mesh, "T_Metal_Gold_N", non_color=True), 0.8)
    return m


def mat_sandbag(mesh="SM_Ger_MediumTank_Wall1", tint=(1.12, 0.98, 0.78), bright=1.25):
    """tint warms the green camo sandbags a little so the wall separates from the green hex."""
    return pbr("Sandbag_" + mesh, mesh, "T_Sn0Sn1Sn2Scaffold_Atlas_Diffuse", "T_Sn0Sn1Sn2Scaffold_Atlas_Normal",
               "T_Sn0Sn1Sn2Scaffold_Atlas_RAOM", "RAOM", rough=(0.45, 1.0), metal=1.0, tint=tint, bright=bright)


def mat_weapon(mesh="SM_Ger_InfWeapon_MP40", bright=1.6):
    """bright lifts the dark gunmetal/wood atlas so small arms read on the dark hex."""
    return pbr("InfWeapon_" + mesh, mesh, "T_Ger_InfWeapons_Base_atlas", "T_Ger_InfWeapons_Normal_Atlas",
               "T_Ger_InfWeapons_MetRouAO_Atlas", "MRAO", rough=(0.15, 0.9), metal=1.0, bright=bright)


def mat_mp44(mesh="SM_Weapon_MP44"):
    return pbr("MP44", mesh, "MP44_albedo", rough_const=0.45, metal_const=0.4, bright=1.5)


def mat_rocket(mesh="SM_JagdPantherRocket"):
    return pbr("JPRocket", mesh, "T_JagdpantherRocket_Diffuse", "T_JagdpantherRocket_Normal", "T_JagdpantherRocket_Metallic",
               "M", metal=1.0, rough_const=0.4)


def mat_jp_weapon(mesh="SK_JagdPanther_Weapon"):
    m = pbr("JPWeapon", mesh, "Hull_low_BaseColor", "Hull_low_Normal", "Hull_low_Metallic", "M", metal=1.0)
    nt = m.node_tree
    r = tex(nt, mesh, "Hull_low_Roughness", non_color=True)
    nt.links.new(r.outputs["Color"], nt.nodes["Principled BSDF"].inputs["Roughness"])
    return m


def mat_flare(mesh="SM_Flare_Parachute", rough=0.7):
    """M_Flare: colours come from the 128 px T_Flare_Palette cells the UVs point at (closest filtering)."""
    m, nt, b = L.new_mat("Flare_" + mesh)
    t = tex(nt, mesh, "T_Flare_Palette", interp="Closest")
    nt.links.new(t.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = rough
    return m


def mat_parts(mesh="SM_ScavObj_VehicleParts1"):
    return pbr("Parts_" + mesh, mesh, "Atlas_Diffuse", "Atlas_Normal", rough_const=0.55, metal_const=0.45)


def mat_tracks(mesh="SK_PanzerIV_Tracks"):
    return pbr("Tracks", mesh, "T_PZIV_Tracks_Wheels", "T_PZIV_Tracks_Wheels_N", rough_const=0.6, metal_const=0.5)


def auto_mats(mesh):
    """Material per slot index for a mesh, by family."""
    n = mesh
    man = manifest(mesh)
    out = {}
    for i, s in enumerate(man["slots"]):
        sn = s["slot"]
        if "Crystal" in n or "Radixite" in n:
            if "Cyrstals2" in json.dumps(s["textures"]) and "Fracture" not in sn:
                out[i] = mat_crystal(n, "T_Cyrstals2_Diffuse", "T_Cyrstals2_Norrmal")
            else:
                out[i] = mat_crystal(n)
        elif "OreMetal" in n:
            kind = re.search(r"OreMetal_([A-Za-z]+)", n).group(1)
            out[i] = mat_ore(n, kind)
        elif n == "SM_PZ4Harvester_MetalAt100":
            out[i] = mat_ore(n, "Katzengold", crust=0.3)
        elif "Harvester_Equipment" in sn or n == "SK_PZ4Harvester_Equipment":
            out[i] = mat_harv_equip(n)
        elif "PanzerIV" in n or "PZ4Harvester_Hull" in n:
            out[i] = mat_tracks(n) if "Tracks" in n else mat_pz4(n)
        elif "Destroyed_Tiger" in n:
            out[i] = mat_burnt() if "EngineBay" in sn else mat_tiger_wreck(n)
        elif "Tank_Wall" in n:
            out[i] = mat_sandbag(n)
        elif "InfWeapon" in n:
            out[i] = mat_weapon(n)
        elif "MP44" in n:
            out[i] = mat_mp44(n)
        elif "JagdPantherRocket" in n:
            out[i] = mat_rocket(n)
        elif "JagdPanther_Weapon" in n:
            out[i] = mat_jp_weapon(n)
        elif "Flare" in n:
            out[i] = mat_flare(n)
        elif "VehicleParts" in n:
            out[i] = mat_parts(n)
        else:
            out[i] = L.MATS["steel"]
    return out


# ---------------------------------------------------------------- mesh
def read_obj(mesh):
    vs, ts, ns = [], [], []
    groups = {}
    cur = 0
    with open(SRC + mesh + "/" + mesh + ".obj") as f:
        for line in f:
            if line.startswith("v "):
                vs.append(tuple(map(float, line.split()[1:4])))
            elif line.startswith("vt "):
                ts.append(tuple(map(float, line.split()[1:3])))
            elif line.startswith("vn "):
                ns.append(tuple(map(float, line.split()[1:4])))
            elif line.startswith("usemtl "):
                cur = int(line.split()[1].split("_")[0])   # names contain spaces / '#': key by the leading slot index
            elif line.startswith("f "):
                cs = [p.split("/") for p in line.split()[1:4]]
                # The exporter reversed the winding for the Y mirror, but Geometry Script triangles are already outward
                # after the mirror (as found for _pz4_turret.py): swap back so faces agree with the game normals.
                cs = [cs[0], cs[2], cs[1]]
                if len({c[0] for c in cs}) == 3:   # skip degenerate triangles (keeps loops and custom normals aligned)
                    groups.setdefault(cur, []).append(cs)
    return vs, ts, ns, groups


def load(mesh, mats=None, drop_slots=(), obj_name=None, scale=1.0):
    """Builds the game mesh (metres, Unreal pivot) with its materials. mats: {slot: material} overrides auto_mats.
    drop_slots: slot indices left out (e.g. the 'Fracture' chunk interiors)."""
    vs, ts, ns, groups = read_obj(mesh)
    am = auto_mats(mesh)
    if mats:
        am.update(mats)
    faces, fuv, fn, fmat = [], [], [], []
    slots = sorted(k for k in groups if k not in drop_slots)
    for si, k in enumerate(slots):
        for cs in groups[k]:
            faces.append(tuple(int(c[0]) - 1 for c in cs))
            fuv.append(tuple(int(c[1]) - 1 for c in cs))
            fn.append(tuple(int(c[2]) - 1 for c in cs) if len(cs[0]) > 2 and cs[0][2] else None)
            fmat.append(si)
    used = sorted({i for f in faces for i in f})
    remap = {o: n for n, o in enumerate(used)}
    me = bpy.data.meshes.new(obj_name or mesh)
    me.from_pydata([tuple(c * scale for c in vs[i]) for i in used], [], [tuple(remap[i] for i in f) for f in faces])
    uv = me.uv_layers.new(name="UV0")
    lnor = []
    for poly, f_uv, f_n, mi in zip(me.polygons, fuv, fn, fmat):
        poly.material_index = mi
        poly.use_smooth = True
        for li, ti, k in zip(poly.loop_indices, f_uv, range(3)):
            uv.data[li].uv = ts[ti]
            lnor.append(ns[f_n[k]] if f_n else (0, 0, 1))
    for k in slots:
        me.materials.append(am.get(k, L.MATS["steel"]))
    if hasattr(me, "use_auto_smooth"):
        me.use_auto_smooth = True
    if all(x is not None for x in fn):
        me.normals_split_custom_set(lnor)
    me.validate(clean_customdata=False)
    return L.link(bpy.data.objects.new(obj_name or mesh, me))


def bounds(objs):
    pts = []
    for o in (objs if isinstance(objs, (list, tuple)) else [objs]):
        bpy.context.view_layer.update()
        pts += [o.matrix_world @ Vector(c) for c in o.bound_box]
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return lo, hi


def group(name, objs, loc=(0, 0, 0), rot=(0, 0, 0), scale=1.0):
    """Parents objs under a new empty (keeping their transforms) and places the empty."""
    e = bpy.data.objects.new(name, None)
    L.link(e)
    for o in objs:
        o.parent = e
    e.location = loc
    e.rotation_euler = tuple(math.radians(a) for a in rot)
    e.scale = (scale, scale, scale)
    return e


def fit(root, objs, size, ground=True, center_xy=True):
    """Scales root so the objs' largest extent equals size; optionally recentres them on the origin and seats them on z 0."""
    bpy.context.view_layer.update()
    lo, hi = bounds(objs)
    ext = max(hi - lo)
    k = size / ext
    root.scale = tuple(s * k for s in root.scale)
    bpy.context.view_layer.update()
    lo, hi = bounds(objs)
    c = (lo + hi) / 2
    if center_xy:
        root.location.x -= c.x
        root.location.y -= c.y
    if ground:
        root.location.z -= lo.z
    return root


# ---------------------------------------------------------------- accents
def mat_glow(name, color, strength=3.0):
    return L.mat_emit(name, color, strength)


HEX_GLOW = {"green": (0.35, 1.0, 0.45), "blue": (0.35, 0.7, 1.0), "red": (1.0, 0.25, 0.15)}
RIM = {"green": (0.62, 1.0, 0.7), "blue": (0.62, 0.8, 1.0), "red": (1.0, 0.55, 0.4)}
