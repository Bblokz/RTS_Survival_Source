"""Flare parts: the game's SM_Flare_Parachute (canopy + shroud lines, T_Flare_Palette colours) with SM_Flare_Cartridge
hanging under it (the cartridge top meets the line apex at the parachute origin), plus the burning flare: an emissive
ball at the cartridge base and a warm point light."""
import bpy
import game_mesh as GM
import mesh_scenes as S
import pbr_icon_lib as L


def parachute_flare(burn=1.0):
    chute = GM.load("SM_Flare_Parachute")
    cart = GM.load("SM_Flare_Cartridge")
    objs = [chute, cart]
    m = S.glow("FlareBurn", (1.0, 0.75, 0.45), 9.0 * burn, base=(1.0, 0.9, 0.8))
    S.P.sphere("Burn", 0.075, (0, 0, -0.33), m).visible_shadow = False
    halo = S.glow("FlareHalo", (1.0, 0.35, 0.06), 1.2 * burn)
    h = S.P.sphere("Halo", 0.13, (0, 0, -0.35), halo, scale=(1, 1, 1.25))
    h.visible_shadow = False
    ld = bpy.data.lights.new("FlareLight", 'POINT'); ld.energy = 120 * burn; ld.color = (1.0, 0.7, 0.4); ld.shadow_soft_size = 0.1
    lo = bpy.data.objects.new("FlareLight", ld); L.link(lo); lo.location = (0, 0, -0.42)
    return objs + [bpy.data.objects["Burn"], h], lo
