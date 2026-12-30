"""Names and numbers shared by import_units.py and check_units.py (Unreal side)."""
import json
import os

ROOT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/models/"
HOME = "/Game/RTS_Survival/Units/PurpleDeath"
GLASS = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/Glass/"
WET = "/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Organisms/M_PD_OrganismWet"
SKIN = HOME + "/Shared/M_PD_UnitSkin"                                             # copy of the wet master for meshes with bones
UNITS = [n for n in os.environ.get("PDU_UNITS", "Crawler").split(",") if n]
VEIN = HOME + "/Shared/M_PD_GlassVein"                                            # glass lines of the worms, made by PurpleDeathGrowth/glass/vein
# Colours of the glass, read by the import and by the pictures of rig_lib.py. The defaults of the masters: pale lilac glass with a thin strand (looks pink from afar), shimmer .44.
RED = dict(numbers=dict(Strand=.34, Drop=.74, Smoke=.20), vectors=dict(GlassTint=(.24, .007, .012), StrandColor=(.130, .0028, .0055)))
BLACK = dict(Reclaimer=dict(Shimmer=.10), HuskTank_Hull=dict(Shimmer=.16), HuskTank_Turret=dict(Shimmer=.16))
FOLDER = dict(QuillWalker_Quill="QuillWalker", MortarBloom_Tube="MortarBloom", SporePod="MortarBloom", HuskTank_Hull="HuskTank", HuskTank_Turret="HuskTank", HuskSquad_A="HuskSquad", HuskSquad_B="HuskSquad", HuskSquad_C="HuskSquad", CloudBody="Shared")      # a mesh that lies with another unit
TURRETS = ("QuillWalker_Quill", "MortarBloom_Tube")                               # bones as on other turrets instead of `body`; no physics asset

# Height of the mesh in the picture below which the next detail level is shown. Tanks at the furthest zoom (52 m) are about .09.
SCREEN = dict(Crawler=(1.0, .16, .075, .034), Ram=(1.0, .22, .10, .045), QuillWalker=(1.0, .26, .12, .055), QuillWalker_Quill=(1.0, .16, .075, .035), Latcher=(1.0, .18, .08, .036), MortarBloom=(1.0, .25, .115, .052),
              MortarBloom_Tube=(1.0, .18, .08, .037), SporePod=(1.0, .10, .045, .02),
              Burrower=(1.0, .42, .20, .09), Reclaimer=(1.0, .45, .21, .095), Lasher=(1.0, .66, .32, .145), RootRunner=(1.0, .33, .16, .07),
              Burster=(1.0, .20, .09, .042), HuskTank_Hull=(1.0, .26, .12, .055), HuskTank_Turret=(1.0, .14, .065, .030), Carrier=(1.0, .40, .19, .085), CloudBody=(1.0,),
              HuskSquad_A=(1.0, .24, .125, .08), HuskSquad_B=(1.0, .24, .125, .08), HuskSquad_C=(1.0, .24, .125, .08))      # for the wide bounds of ROOM: 18, 35 and 55 m     # worms: for the bounds of the straight mesh
FILM = dict(Crawler=1.0, Ram=1.4, QuillWalker=1.4, QuillWalker_Quill=1.0, Latcher=1.0, MortarBloom=1.6, MortarBloom_Tube=1.6, SporePod=.6, Burrower=1.6, Reclaimer=1.8, Lasher=1.5, RootRunner=1.0, Burster=1.0, HuskTank_Hull=1.4, HuskTank_Turret=1.4, Carrier=1.8, HuskSquad_A=.6, HuskSquad_B=.6, HuskSquad_C=.6)      # metres that one tile of the slime film covers
PODS = HOME + "/Shared/M_PD_PodGlass"                                            # the head glass with spore pods inside (build_pod_glass.py)
# Skin that goes over from purple to pale: how much is in the alpha of the mask, the colours are those of the horn (wet instead of dry).
PALE = dict(MortarBloom_Tube=dict(numbers=dict(BoneFromAlpha=1.0, HornRough=.22), vectors=dict(HornDark=(.030, .010, .034), HornPale=(.36, .235, .40))))
LOOK = dict(SwellAmount=0.0, TipDelay=0.0, GlowStrength=1.0, SkinLift=2.7, ShadeLift=0.32)                   # the test had 1.6 and 0.22 and was nearly black at dusk

# Bodies: bone -> shapes in the space of the mesh, cm. A sphere is (name, x, y, z, radius), a capsule (name, from, to, radius).
# Vehicles: one body on `root`, because the simulated body carries the whole vehicle and `body` has to stay free to sway on its legs. As on the tanks it slides over the
# ground on spheres; the shapes in NO_MASS are only there to be hit and to push, so the weight stays low. A mesh that is not listed gets no physics asset (the quill).
BODIES = dict(
    Crawler=dict(body=dict(capsules=[("Tail", (0, 0, 62), (0, 0, 118), 34)]), head=dict(spheres=[("Head", 0, 0, 195, 58)])),
    Burster=dict(root=dict(spheres=[("%s%d" % (s, k), x, y * 45, 45, 45) for s, y in (("L", -1), ("R", 1)) for k, x in enumerate((95, 0, -95), 1)] + [("Bladder", -50, 0, 84, 68)],
                           capsules=[("Slipper", (-70, 0, 60), (95, 0, 62), 40)])),      # not on `swell`, which is scaled before it bursts
    Ram=dict(root=dict(spheres=[("%s%d" % (s, k), x, y * w, 55, 55) for s, y in (("L", -1), ("R", 1)) for k, (x, w) in enumerate(((140, 32), (50, 48), (-50, 48), (-145, 34)), 1)] + [("Hull1", 45, 0, 80, 60), ("Hull2", -55, 0, 80, 60)],
                       capsules=[("Drill", (130, 0, 72), (235, 0, 72), 26)])),
    QuillWalker=dict(root=dict(spheres=[("%s%d" % (s, k), x, y * w, 60, 60) for s, y in (("L", -1), ("R", 1)) for k, (x, w) in enumerate(((130, 85), (0, 150), (-130, 85)), 1)] + [("Head", 0, 0, 390, 108)],
                               capsules=[("Sheath", (0, 0, 130), (0, 0, 270), 68)])),
    Latcher=dict(root=dict(spheres=[("%s%d" % (s, k), x, y * w, 60, 60) for s, y in (("L", -1), ("R", 1)) for k, (x, w) in enumerate(((130, 85), (0, 150), (-130, 85)), 1)] + [("Head", 0, 0, 329, 74)],
                           capsules=[("Trunk", (0, 0, 150), (0, 0, 225), 38)])),
    MortarBloom=dict(root=dict(spheres=[("%s%d" % (s, k), x, y * w, 60, 60) for s, y in (("L", -1), ("R", 1)) for k, (x, w) in enumerate(((130, 80), (0, 135), (-140, 80)), 1)] +
                                       [("Trunk", 5, 0, 175, 82), ("Sac", -166, 0, 166, 108)])),
    Carrier=dict(body=dict(capsules=[("Hub", (-95, 0, 535), (35, 0, 690), 62)]), head=dict(spheres=[("Bag", 159, 0, 838, 165)])),      # it flies: nothing on the arms, so its load and the ground do not push it
    CloudBody=dict(root=dict(spheres=[("Cloud", 0, 0, 200, 200)])),                 # what is hit on the three clouds (cloud_body.py); never drawn
    # worms: only the part above the root, about a tank long; the body goes where the code bends it
    Burrower=dict(root=dict(spheres=[("%s%d" % (s, k), x, y * 28, 50, 50) for s, y in (("L", -1), ("R", 1)) for k, x in enumerate((145, 48, -48, -145), 1)])),
    Reclaimer=dict(root=dict(spheres=[("%s%d" % (s, k), x, y * 45, 75, 75) for s, y in (("L", -1), ("R", 1)) for k, x in enumerate((165, 55, -55, -165), 1)])),
    Lasher=dict(root=dict(spheres=[("%s%d" % (s, k), x, y * 32, 50, 50) for s, y in (("L", -1), ("R", 1)) for k, x in enumerate((150, 50, -50, -150), 1)])),
    RootRunner=dict(root=dict(spheres=[("%s%d" % (s, k), x, y * 40, 40, 40) for s, y in (("L", -1), ("R", 1)) for k, x in enumerate((150, 50, -50, -150), 1)])),
)

NO_MASS = ("Hull1", "Hull2", "Drill", "Sheath", "Head", "Trunk", "Sac", "Slipper", "Bladder")


def asset(unit, kind):
    return "%s/%s/%s_PD_%s" % (HOME, FOLDER.get(unit, unit), kind, unit)


def material(unit, slot):
    """Both pieces on the taken tank share its paint, which Play also puts on the tank itself."""
    if slot == "Hidden":
        return "/Engine/EngineMaterials/WorldGridMaterial"
    if slot == "Armour":
        return HOME + "/HuskTank/MI_PD_HuskTank_Armour"
    if unit in TEXTURES and slot != "Glass":                                      # the three husks differ only in where their glass head is
        return "%s/%s/MI_PD_%s_%s" % (HOME, FOLDER[unit], TEXTURES[unit], slot)
    return asset(unit, "MI") + "_" + slot


TEXTURES = dict(HuskSquad_A="HuskSquad", HuskSquad_B="HuskSquad", HuskSquad_C="HuskSquad")      # units that share one pair of pictures
RUS = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/SkeletonsRus/RusSoldier/"
UNIFORM = (RUS + "Atlas/M_RusSoldier", "Diffuse", HOME + "/HuskSquad/T_PD_HuskSquad_Uniform", HOME + "/HuskSquad/MI_PD_HuskSquad_Uniform")      # stained copy of the soldier's picture, to be put on him in Play


T34 = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/"
ARMOUR = (T34 + "Meshes/M_T34_Base", dict(DiffuseColorMap=T34 + "Meshes/T_T34_85_D", MetalRoughMap=T34 + "PBR/T_T34_85_MR_Green"))   # the green colour picture that the tank had before its brown one


def record(unit):
    return json.load(open(ROOT + "Meshes/%s.json" % unit))

# Room around the straight worms in cm (above, below): the worm code scales the bounds until a bent worm fits, and the flat straight mesh made them far too long.
WORM_ROOM = ((400, 400, 500), (400, 400, 200))
ROOM = {n: WORM_ROOM for n in ("Burrower", "Reclaimer", "Lasher", "RootRunner")}
HUSK_ROOM = ((110, 340, 35), (95, 215, 105))                                      # the growth has no bodies to be measured by; this holds a man who lies, rolls and falls (husk_room.py)
ROOM.update({n: HUSK_ROOM for n in TEXTURES})
