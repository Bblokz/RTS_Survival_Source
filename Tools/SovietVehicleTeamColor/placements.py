"""Chevron placement per mesh (owner's pick 2026-12-23: "E2", Guards chevron with half-thick arms).
Reads mesh/ (ue_survey.py) and inventory.tsv, writes placements.json for ue_chevron.py. Rule, the same for every vehicle:
  hull   two chevrons, tips at 98.5 % and 40 % of the hull length, arms 4.25 % of it, on faces that look up
  turret one chevron on the main turret, tip at 86 % of the turret length, arms 10 % of it, running on down the walls
Trucks and the T-26 have cab or turret in the hull mesh: BOX gives that part. Guns, tracks, small turrets, kits: nothing."""
import json, os, re
import numpy as np
W = "D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor/"
HULL_FRONT, HULL_REAR, HULL_ARM = .985, .40, .0425
TURRET_TIP, TURRET_ARM = .86, .10
# skeletal turret meshes that hold the turret itself and not only the gun
TURRET_SKELETAL = r"BT-7_Turret_Full|SK_KV_IS_Turret|SK_Turret_T-28|SK_IS_1_Turret|SK_T35_76mmTurret"
TURRET_COMPONENTS = {"MainTurretMesh", "BaseMesh", "TurretMesh"}
TURRET_EXTRA = r"SM_BA11Turret|SM_MS1_Turret|SM_T26_Ox_Turret"
HULL_COMPONENTS = {"Hull", "Collision"}
# versions with spikes, cranes, masts or skirts use the numbers of the plain mesh, so the chevron stays where it was
T34_85, T34_100 = "SM_T3485_TurretBase_T34_85_Tower", "SM_T34_100_TurretBase"
SAME_AS = {"SM_Hull_ZilRadio": "SM_Hull_Zil", "SM_Hull_ZilTroops": "SM_Hull_Zil", "SM_BM13_Forge_Hull_AddOnPanels": "SM_Hull_BM13",
           "SM_GAZMM_Forge_Hull_AddOnPanels": "SM_Hull_GAZMM72K", "SM_KV-5_Harvest_Hull": "SM_KV-5_Hull", "SM_KV5_Forge_Hull_AddOnPanels": "SM_KV-5_Hull",
           "SM_KV1_Homestead_Hull": "SM_KV1_Hull", "SM_KV1_Siege_Hull_AddOnPanels": "SM_KV1_Hull", "SM_KV1_Forge_Hull_AddOnPanels": "SM_KV1_Hull",
           "SM_KV2_Kletka_Hull_AddOnPanels": "SM_KV-2_Hull", "SM_KV2_Kuvalda_Hull_AddOnPanels": "SM_KV-2_Hull",
           "SM_SU100_Harvest_RedSickle_Hull": "SM_SU100_Hull", "SM_SU100_Harvest_Thresher_Hull_AddOnPanels": "SM_SU100_Hull",
           "SM_SU100_Soviet_SpacedArmor_Hull_AddOnPanels": "SM_SU100_Hull", "SM_SU122_Harvest_Hull": "SM_SU85_Hull",
           "SM_SU85_Soviet_SpacedArmor_Hull_AddOnPanels": "SM_SU85_Hull", "SM_SU76_Burdock_Hull_AddOnPanels": "SM_SU76_Hull",
           "SM_SU76_Stork_Hull_AddOnPanels": "SM_SU76_Hull", "SM_SU76_Zaslon_Hull_AddOnPanels": "SM_SU76_Hull",
           "SM_T34E_Harvest_Hull_AddOnPanels": "SM_T-34E_Hull_AddOnPanels", "SM_T34Breaker_Hull": "SM_T34_Hull", "SM_T34RadixHull": "SM_T34_Hull",
           "SM_T34_100_Harvest_Yozh_Hull_AddOnPanels": "SM_T34_Hull", "SM_T34_85_Harvest_Yozh_Hull_AddOnPanels": "SM_T34_Hull",
           "SM_T70_CropDuster_Hull_AddOnPanels": "SM_T70_Hull", "SM_T70_SeedDrill_Hull_AddOnPanels": "SM_T70_Hull",
           "SM_T26_Harvest_OxHull_AddOnPanels": "SM_T26_Soviet_SpacedArmor_Hull_AddOnPanels", "SM_T26_Harvest_WeevilHull_AddOnPanels": "SM_T26_Soviet_SpacedArmor_Hull_AddOnPanels",
           "SM_KV2_Millstone_Turret": "SM_KV-2_Turret", "SM_T34E_Harvest_Turret": "SM_T-34E_Turret",
           "SM_T34_100_Harvest_Nakal_Turret": T34_100, "SM_T34_100_Harvest_Yozh_Turret_AddOnPanels": T34_100,
           "SM_T34_85_Harvest_Karusel_Turret": T34_85, "SM_T34_85_Harvest_Rubin_Turret": T34_85, "SM_T34_85_Harvest_Yozh_Turret_AddOnPanels": T34_85}
# mesh -> (min x, max x, min z, half width) of the cab or turret inside a hull mesh
ZIL_CAB, T26_TURRET = (20, 222, 150, 115), (-116, 79, 152, 78)
BOX = {"SM_Hull_Zil": ZIL_CAB, "SM_Hull_BM13": (48, 178, 150, 75), "SM_Hull_GAZMM72K": (25, 175, 110, 92), "SM_Hull_SovietTanker": (75, 222, 150, 95),
       "SM_Hull_ZIS5V": (28, 200, 110, 100), "Tank_t26_TrackedSim": T26_TURRET, "SK_T26_Soviet_AnimatedParts": T26_TURRET, "SK_T26_Harvest_WeevilParts": T26_TURRET}
# mesh -> values that the rule does not get right
FIX = {"SM_Hull_Zil": dict(HullMinZ=92), "SM_Hull_BM13": dict(HullMinZ=85), "SM_Hull_GAZMM72K": dict(HullMinZ=90), "SM_Hull_SovietTanker": dict(HullMinZ=100),
       "SM_Hull_ZIS5V": dict(HullMinZ=75), "SM_Hull_BTR152A": dict(HullMinZ=90), "SM_Ba11_Hull": dict(HullMinZ=80),
       "SM_Ba11_Soviet_SpacedArmor_Hull_AddOnPanels": dict(HullMinZ=80), "Tank_t26_TrackedSim": dict(HullMinZ=88)}
# a towed tail or tow gear longer than the hull: x range from the wide part only
WIDE_PART = {"SM_MS1_Hull": .6}


# Half-tracks and the new GAZ-MM (2026-12-29), set by hand: open carriers have no room behind the cab, so both chevrons lie on bonnet and cab front
HALF = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/"
US = dict(HullFrontTipX=283., HullRearTipX=212., HullArm=25., HullMinZ=140., CentreY=0.)
ZIS = dict(TurretTipX=162., TurretArm=16., TurretTopZ=210., CentreY=0., HullFrontTipX=303., HullRearTipX=-72., HullArm=26., HullMinZ=120.,
           BoxMinX=22., BoxMaxX=185., BoxMinZ=110., BoxHalfWidth=100.)
GAZ = dict(TurretTipX=154., TurretArm=15., TurretTopZ=161., CentreY=0., HullFrontTipX=258.79, HullRearTipX=-51.55, HullArm=22.55, HullMinZ=90.,
           BoxMinX=25., BoxMaxX=175., BoxMinZ=110., BoxHalfWidth=92.)       # as SM_Hull_GAZMM72K
BY_HAND = {**{HALF + "Halftracks/%s/SM_Hull_%s.SM_Hull_%s" % (v, v, v): p for v, p in (("ZiS42", ZIS), ("ZiS42AA", ZIS), ("M3", US), ("SU57", US), ("M17", US))},
           HALF + "GAZMM_72K/Shield/GAZ72K/SM_Hull_GAZ72K.SM_Hull_GAZ72K": GAZ}


def load(name):
    a = np.loadtxt(W + "mesh/%s.txt" % name, ndmin=2)
    t = a[:, 1:].reshape(-1, 3, 3)
    c = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); area = np.linalg.norm(c, axis=1)
    keep = area > 1e-4
    # Unreal's winding: the front side is the reversed cross product
    return a[keep, 0].astype(int), t[keep], -c[keep] / area[keep, None], area[keep] / 2


def wq(v, w, q):
    o = np.argsort(v); c = np.cumsum(w[o]); return float(v[o][min(np.searchsorted(c, q * c[-1]), len(v) - 1)])


def body(t, share):
    """x range where the mesh is at least `share` of its full width: leaves gun barrels out."""
    x0, x1 = t[..., 0].min(), t[..., 0].max(); n = max(int((x1 - x0) / 4), 2); lo = np.full(n, 1e9); hi = -lo
    a = np.clip(((t[..., 0].min(1) - x0) / (x1 - x0) * n).astype(int), 0, n - 1); b = np.clip(((t[..., 0].max(1) - x0) / (x1 - x0) * n).astype(int), 0, n - 1)
    for i, j, y0, y1 in zip(a, b, t[..., 1].min(1), t[..., 1].max(1)):
        lo[i:j + 1] = np.minimum(lo[i:j + 1], y0); hi[i:j + 1] = np.maximum(hi[i:j + 1], y1)
    wide = np.maximum(hi - lo, 0); on = wide > share * wide.max(); m = int(np.argmax(wide)); i = j = m
    while i > 0 and on[i - 1]: i -= 1
    while j < n - 1 and on[j + 1]: j += 1
    s = (x1 - x0) / n; return x0 + i * s, x0 + (j + 1) * s


def turret(t, n, w, share=.45):
    x0, x1 = body(t, share); inside = (t[..., 0].mean(1) > x0) & (t[..., 0].mean(1) < x1); L = x1 - x0
    up = inside & (n[:, 2] > .8); high = t[..., 2].mean(1) > t[inside][..., 2].min() + .5 * np.ptp(t[inside][..., 2])
    r = up & high
    return dict(TurretTipX=x0 + TURRET_TIP * L, TurretArm=TURRET_ARM * L, TurretTopZ=wq(t[r][..., 2].mean(1), w[r], .6),
                CentreY=float(.5 * (t[inside][..., 1].min() + t[inside][..., 1].max())))


def hull(t, w, share=0):
    z0, z1 = wq(t[..., 2].mean(1), w, .002), wq(t[..., 2].mean(1), w, .998)
    x0, x1 = wq(t[..., 0].min(1), w, .002), wq(t[..., 0].max(1), w, .998); 
    if share:
        x0, x1 = body(t, share)
    L = x1 - x0
    return dict(HullFrontTipX=x0 + HULL_FRONT * L, HullRearTipX=x0 + HULL_REAR * L, HullArm=HULL_ARM * L, HullMinZ=z0 + .28 * (z1 - z0), CentreY=0.)


def roles():
    out = {}
    for l in open(W + "inventory.tsv"):
        v, a, comp, mesh, *_ = l.split("\t"); name = mesh.split(".")[-1]
        if not os.path.exists(W + "mesh/%s.txt" % name) or "Collision_" in name:
            continue
        r = "hull" if comp in HULL_COMPONENTS or name == "Tank_t26_TrackedSim" else "box" if name in BOX else "turret" if comp in TURRET_COMPONENTS or re.search(TURRET_SKELETAL + "|" + TURRET_EXTRA, name) else None
        if r:
            out[mesh] = r
    return out


def placements():
    out = {}
    for mesh, role in sorted(roles().items()):
        name = mesh.split(".")[-1]; src = SAME_AS.get(name, name)
        if src is None:
            continue
        s, t, n, w = load(src); p = {}
        if role == "hull":
            p = hull(t, w, WIDE_PART.get(src, 0))
        if role == "turret":
            p = turret(t, n, w)
        if src in BOX:
            x0, x1, z, hw = BOX[src]; c = t.mean(1); m = (c[:, 0] > x0) & (c[:, 0] < x1) & (c[:, 2] > z) & (abs(c[:, 1]) < hw)
            b = turret(t[m], n[m], w[m], .3); b.update(TurretTipX=x0 + TURRET_TIP * (x1 - x0), TurretArm=TURRET_ARM * (x1 - x0))
            p = {**b, **p, **{k: b[k] for k in ("TurretTipX", "TurretArm", "TurretTopZ")}}; p.update(BoxMinX=x0, BoxMaxX=x1, BoxMinZ=z, BoxHalfWidth=hw)
        p.update(FIX.get(src, {})); out[mesh] = {k: round(float(v), 2) for k, v in p.items()}
    return out


if __name__ == "__main__":
    p = {**placements(), **BY_HAND}; json.dump(p, open(W + "placements.json", "w"), indent=1); print(len(p), "meshes")
