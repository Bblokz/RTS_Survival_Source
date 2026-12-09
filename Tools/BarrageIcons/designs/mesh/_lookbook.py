"""Check render: every exported game mesh with its game-texture material in a grid (3/4 view), plus the assemblies
(Pz IV hull + turret + tracks + dig-in wall, harvester hull + arm + cargo, Tiger wreck). Not an icon.
Run: blender.exe -b --factory-startup --python designs/mesh/_lookbook.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import pbr_icon_lib as L
import game_mesh as GM

SINGLE = ["SM_RadixiteCore_1", "SM_RadixiteCore_2", "SM_Crystal1", "SM_Crystals1", "SM_Crystals2", "SM_Crystals5",
          "SM_Crystal1_Debris_0", "SM_RadixiteCore_1_Debris_1", "SM_OreMetal_Katzengold", "SM_OreMetal_Glaskopf",
          "SM_OreMetal_Blutbarren", "SM_OreMetal_Gelbguss", "SM_OreMetal_Katzengold_Debris_0", "SM_OreMetal_Glaskopf_Debris_0",
          "SK_PZ4Harvester_Equipment", "SM_PZ4Harvester_CrystalsAt100", "SM_PZ4Harvester_MetalAt100",
          "SM_ScavObj_VehicleParts1", "SM_ScavObj_VehicleParts2", "SM_SavObj_VehicleParts3", "SM_ScavObj_VehicleParts4",
          "SM_Ger_MediumTank_Wall1", "SM_Ger_MediumTank_Wall2", "SM_Ger_LightTank_Wall1", "SM_Destroyed_Tiger1_Turret",
          "SM_JagdPantherRocket", "SK_JagdPanther_Weapon", "SM_Ger_InfWeapon_MP40", "SM_Ger_InfWeapon_Kar",
          "SM_Ger_InfWeapon_MG34", "SM_Weapon_MP44", "SM_Flare_Parachute", "SM_Flare_Cartridge", "SK_PanzerIV_Turret"]
def build():
    """Each entry built at the origin (fitted to 1.6 units) and rendered alone; writes _look/<n>.png per entry."""
    import bpy
    entries = []
    for m in SINGLE:
        o = GM.load(m)
        entries.append((m, GM.fit(GM.group("G_" + m, [o]), [o], 1.6), [o]))
    hull = GM.load("SM_PanzerIV_Hull"); hull.location = GM.ue((1, 2, -4))
    tur = GM.load("SK_PanzerIV_Turret"); tur.location = GM.ue((1, 2, 186))
    trk = GM.load("SK_PanzerIV_Tracks")
    wall = GM.load("SM_Ger_MediumTank_Wall1"); wall.location = GM.ue((0, 0, -15))
    entries.append(("A_PzIV_DigIn", GM.fit(GM.group("G_dig", [hull, tur, trk, wall]), [hull, tur, trk, wall], 1.9),
                    [hull, tur, trk, wall]))
    hh = GM.load("SM_PZ4Harvester_Hull"); hh.location = GM.ue((1, 2, -4))
    arm = GM.load("SK_PZ4Harvester_Equipment")
    cargo = GM.load("SM_PZ4Harvester_CrystalsAt100"); cargo.location = GM.ue((1 - 84, 2, 196))
    trk2 = GM.load("SK_PanzerIV_Tracks")
    entries.append(("A_Harvester", GM.fit(GM.group("G_harv", [hh, arm, cargo, trk2]), [hh, arm, cargo, trk2], 1.9),
                    [hh, arm, cargo, trk2]))
    wh = GM.load("SM_Destroyed_Tiger1_Hull"); wd = GM.load("SM_Destroyed_Tiger1_EngineDeck")
    wt = GM.load("SM_Destroyed_Tiger1_Turret"); wt.location = GM.ue((0, 0, 168))
    entries.append(("A_TigerWreck", GM.fit(GM.group("G_wreck", [wh, wd, wt]), [wh, wd, wt], 1.9), [wh, wd, wt]))
    cam = L.make_camera("Cam", False, 50, (-2.6, -4.4, 3.6), (0.0, 0.0, 0.35))
    sc = bpy.context.scene
    sc.camera = cam
    out = os.path.join(L._args()[0], "_look")
    os.makedirs(out, exist_ok=True)
    allobjs = [o for _, _, objs in entries for o in objs]
    for name, root, objs in entries:
        for o in allobjs:
            o.hide_render = o not in objs
        sc.render.filepath = os.path.join(out, name + ".png")
        bpy.ops.render.render(write_still=True)
    for o in allobjs:
        o.hide_render = True
    return cam


L.run("_lookbook", build)
