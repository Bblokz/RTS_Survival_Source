# Ger_Berlin church POI (artillery spotter): concept round v01

Status: **the owner picked A "Hallenkirche - Gruftweg" (2026-12-01). It is built as a dry-run `place()`; the
coordinator places it on Ger_Berlin.** See "Built" at the end.

**Placed on Ger_Berlin, 2026-12-01 12:48.** The coordinator ran all four new-POI `place()` calls in one
`-nullrhi` editor, rebuilt nav once, and saved with the guard. After a save and reload, every `check()` passes
(gasometer 48, church 88, harbour 90, boulevard 45, 0 FAIL), and berlin_nav_check finds 0 problems. Backups:
`Saved/BerlinPOI/backup/Ger_Berlin_2026-12-01_prePOI.umap` (before) and `_postPOI_1248.umap` (after). Not committed.
Not seen in PIE or by eye.

- Sheet: `Docs/Concepts/BerlinChurch/v01/BerlinChurch_v01_sheet.png` (`_sheet_small.jpg` is half size). It shows
  setups A, B and C side by side, each with a plan and a game-camera view.
- Detail pages: `BerlinChurch_v01_A.png` to `_C.png`. Each has a full-size plan with route tags, the game camera, a
  closer view from the lane side, and the full text.
- Scripts: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinChurch/Concepts/`.
  - `bch_data.py` holds the site, the setups as data and the keep-out checks. Run it to print the checks;
    `work/check.txt` keeps a copy.
  - `bch_prep.py` writes the ground and context.
  - `bch_blender.py` renders the scenes.
  - `bch_sheet.py` composes the sheet.
  - The scripts reuse `BerlinStartResources/Concepts/bsr_blender.py` and `BerlinExtraRadixite/ber_*.py`, read-only.
- Renders use Cycles on the CPU, through `cycles_cpu_wrap.py` in the session scratchpad, which wraps `bb.render`.
  Don't use EEVEE while editors hold the GPU.

## Brief (owner-approved)

A church with a broken spire: the tower stump, a roofless nave and a small graveyard. A Soviet artillery spotter sits
in the tower. While he sees units on the lane he shells them, and taking the tower stops the shelling.

## Site

The ruin block south of the **south lane**, between the two diagonal side streets:
- About 64 x 90 m, inner street edges X -16500..-23300, Y -30500..-20900, centre about (-19400, -25800).
- Flat (within 0.4 m).
- The lane runs along the block's north street. Lane points: (-14625, -13333), (-15708, -24444), (-15167, -35556).
- The spotter stands 18-37 m from the lane centre line.

Keep-out checks (`bch_data.checks()`), each the distance from the edge of the cleared footprint:

| Keep-out | Distance |
|---|---|
| Zoo grounds | 81 m for A and C, 43 m for B (the spire block) |
| field hospital | 136 m |
| sinkhole line | 97 m |
| flak position | 163 m |
| Ju 52 crater | 224 m |
| Demeter pod | 217 m |
| E6 | 184 m |
| blast crater | 191 m |
| Leitturm | 135 m |

- The nearest detection zone is `dz_shield_base`, about 275 m away.
- The `exit_south` trigger rectangle starts on the far side of the block's south street. That is a mission trigger,
  not a keep-out.

## Setups

| | A Hallenkirche - Gruftweg | B Kreuzkirche - Turmsturz | C Doppelturm - Totwinkel |
|---|---|---|---|
| Plan | hall church 20 x 50 m, west tower 10 m square, apse | Latin cross: nave 14 m wide, transept 48 m across, choir + apse, west tower 9 m square | twin-tower front on the lane, church runs south, 22 x 44 m + apse |
| Spire | collapsed into itself: 24 m stump with a rubble cone | 38 m slate spire fell west across the side street, cracked in three (16 m stump) | west tower stands 34 m with an open belfry; the east tower's spire fell back into the nave (12 m stump) |
| Graveyard | medium, 29 x 57 m, 2.2 m brick wall, 3 gates, a mausoleum | small, round the apse, low iron railing (crushable) | large, fills the block, 2.4 m wall, gatehouse (rear) + lych-gate (lane), 4 mausoleums, 8 dead trees |
| Path to the spotter | crypt: broken-open family crypt in the graveyard, tunnel under the graveyard and nave to the tower cellar (infantry only) | breach: the north transept wall is a heavy-only breach facing the lane; the church doors are bricked up; a south-aisle shell hole under an MG for infantry | line of sight: the belfry cone covers the lane, while the church body and the walls leave a dead angle behind; enter by the rear gate, the graveyard, the apse and the choked nave |
| Spotter | eye 24 m, 220 deg (north), 100 m | eye 16 m, 160 deg (north-west), 85 m | eye 28 m, 140 deg (north), 110 m |
| New assets | 5 | 5 | 6 |

Each setup's **Built from / New / Watch** lines are on its sheet panel. Existing pieces used:
- Berlin ruin kit B8 debris bed and the cover set (cellar lip, masonry block, heap chunk, fallen chimney, breastwork).
  The concept renders import their real FBX.
- `BP_Scorch_Dest_DeadTree`, Rus sandbag cover and `MI_BerlinRuin_*`.
- To check by look: the Modular_MedievalTown_WI stone columns and railing, ApocalypticCity `Gate_sm`, ModularTemplePlaza
  `SM_TownWallShort`, IndustrialArea fence pillars.

No gravestone, church or spire mesh exists in Content: those are new in every setup.

## Not verified

- Routes are drawn by hand, not path-checked on the navmesh.
- The sizes of the "look to check" assets are not measured.
- The spotter cones are circles and sectors, not line-of-sight checks.
- The context ruins are the 2026-11-14 generator data. Later detail-pass props in the block are not shown.

## Built (pick A, 2026-12-01)

Set pieces + garrison only. No mission logic: the spotter does not shell anything.

### Entry points

- `Source/Tools/BerlinMap/poi/church/church_place.py`: `place()` makes every map edit. It is idempotent: it deletes its
  own `CHU_` actors first, and the landscape is always computed from the stored originals. It saves nothing.
- `church_check.py`: `check(sections=None)` prints PASS/FAIL lines with the 4 RTS nav filters. Sections: clear, tunnel,
  graveyard, nave, streets, garrison. Run it after one nav rebuild.
- `church_assets.py`: `run()` imports the Blender kit (legacy FBX, UCX kept) and builds the two destructible BPs.
- `church_land.py`: trench cut + paint. `restore()` puts the original region back.
- `church_proof.py`: the riskiest-first tunnel proof (clear + cut + shell only, nav, tunnel and nave checks).
- `church_lib.py`: shared helpers (footprint, `ground0` from the original heights, spawn, nav queries).
- Blender kit: `D:/Blender/.../BerlinChurch/Model/gen_church.py` writes `FBX/`, `church_kit.json` and
  `church_model.blend`.

### Assets (`/Game/RTS_Survival/Blueprints/Environment/Berlin/Church/`)

- `BP_Church_Nave`, `BP_Church_Tower`: children of `BP_BerlinRuin_Base`, with the ruin-kit death graph, holes and
  NavBlock boxes. The nave has 11 boxes, with 1.8 m infantry gaps in the north and south walls. The tower has 10
  boxes, with a 2.0 m door on the north (lane) side.
- **Death (owner, 2026-12-01): straight down 350 cm, and the piece stays**, the same as the Victory column.
  - `church_assets.SINK_DEATH`: `SinkDeltaZ` 350, tilt 0, yaw 0, `LeaveRemnant` true; the hero dust stays. It replaces
    the old 45 % / 40 % height sink with tilt. `apply_sink_death()` sets only these values.
  - `CHU_SpotterPost` (21 m up) is Movable and attached to `CHU_Tower`, so it sinks with the tower.
  - PIE test (`newpois/sink_death_pie_test.sh`): both pieces dropped 350 cm with 0° tilt and stayed, and the post
    went down with the tower.
  - **Saved 2026-12-01 15:24**: both Blueprints, and Ger_Berlin with the spotter post attached
    (`newpois/sink_death_finish.py`). Checks after a reload from disk: 88 PASS / 0 FAIL, 0 nav problems.
- `SM_Church_Nave` (3.8k tris, 25 UCX) and `SM_Church_Tower` (0.7k tris, 11 UCX).
- `SM_Church_FloorSlab` (the tunnel roof: 4 x 4.6 m, top +8 cm, 30 cm thick), `SM_Church_CryptFrame` and
  `SM_Church_Stair`.
- `SM_Church_GraveWall_A` / `_B`, `SM_Church_GatePost`, `SM_Church_Gravestone_A`-`D`, `SM_Church_SpotterPost`.
- All use `MI_BerlinRuin_Wall` / `_Rubble`. Import check: bounds error 0 cm, and hull counts match the kit.

### On the map (labels `CHU_`, outliner `Berlin/POI_Church`; 236 actors)

- Nave at (-18400, -25700) and tower at (-18400, -28700), yaw 0. The spotter post sits on the stump at +21 m.
- **Gruftweg (the infantry-only link).** It is a real tunnel, not a NavLink. The landscape is cut 230 cm deep, with a
  2 m flat floor:
  - S1 runs along X at y -24350, from the crypt (x -21450) to x -18450;
  - S2 runs along Y at x -18450, under the nave to the tower (y -28350);
  - ramps: 6 m in the crypt and 5 m inside the tower.
  - The roof is 19 floor slabs. Headroom is 208 cm under the slabs and at least 180 cm under the wall nav boxes.
  - Characters (r 35) fit. Light (r 120) erodes away on a 2 m floor, and Medium / Heavy have no navmesh there.
- **Graveyard.** The wall rectangle is x -22600..-19700, y -28700..-23000, 2.2 m high, 40 pieces.
  - Gates W (-21295, -28700), S (-22600, -25850) and E (-21295, -23000). Post centres are 4.0 m apart, so 305 cm is
    clear between the post hulls.
  - Also: 131 gravestones (no collision), 4 `BP_Scorch_Dest_DeadTree`, 2 `BP_BerlinCover_09_CellarLip` at the crypt.
- **Dressing.**
  - 14 piers from `SM_Column_Stone_1/2` (measured 0.6 x 3.0 m and 0.6 x 3.7 m; scaled to 1.2 m x 7-11 m). Three of
    them lie fallen, without collision.
  - Spire cone: 2 x `BP_BerlinRuin_B8_DebrisBed` at scale 0.6.
  - Nave rubble: 2 x B8 at 0.8, plus masonry and heap-chunk cover.
- **Garrison.** `CHU_Strongpoint` "Church" (a copy of `RY_Strongpoint`, player 2) has 4 posts:
  - PortalMG: Maxim at (-17150, -28700), with `SM_RL_MGNest` and the Rus sandbag arc;
  - Spotter: Mosin in the tower;
  - SentryNave: Mosin;
  - SentryGraveyard: Mosin at (-22400, -25500).
- **Landscape.** Region (362, 290)-(437, 393). The originals are in `Saved/BerlinPOI/church/land/orig_*` (taken
  11:20, before any edit). Paint: graveyard mud/scrub/ash, nave rubble/ash, rubble round the tower foot.

### Clearing (footprint = the block polygon, inner street edges)

`place()` removes:
- every actor whose bounds overlap the block;
- every ISM/HISM instance whose mesh box overlaps it;
- every decal centred in it.

Child actors go with their parents, and ambient birds (`AMB_`) are exempt.

On the 12:14 dry run this removed 26 actors (ruins B1-B8 / E1 / E2 / E6 / E7, heaps, covers, furniture, `DET_B_car_0008`),
64 instances (BER_ISM rubble and props, FOOT_ footprints, DET_I_ props and the crows on E7) and 88 decals. Every run
appends to `Saved/BerlinPOI/church/removed.json`: class, label, folder, transform, and for instances the
owner / component / mesh / index / transform. The map backup is `Saved/BerlinPOI/backup/Ger_Berlin_2026-12-01_prePOI.umap`.

### Dry run (own unsaved copy, 2026-12-01 12:14, `Saved/BerlinPOI/church/check_dryrun_1214.txt`)

**88 PASS, 0 FAIL.** `place()` was run twice (the second run removed nothing and left the same 236 labels).

- **Tunnel:** Character navmesh on the trench floor at 4 points. The Character path crypt floor -> tower end is 63.4 m
  and stays 2.16 m underground. Crypt head -> tower floor is 85.1 m through the tunnel.
- **Tanks:** Light / Medium / Heavy have no floor navmesh, and no path down the crypt.
- **Graveyard:** Light passes all 3 gates; Medium / Heavy are kept out.
- **Nave and tower:** Character reaches both from the lane; no tank class reaches either.
- **Streets:** the lane and the side / south streets are open to all 4 classes.
- **Garrison:** all 4 posts are on infantry nav and reachable.

### Deviations from the sheet

- The tunnel is a landscape trench under roof slabs, not a NavLink. Infantry really walk underground.
- The graveyard has a north wall (no gate). With the side open, Medium / Heavy could get in from the pocket between
  the tower and the graveyard.
- No mausoleum: it is not in the kit.
- The gate is the kit post, not ApocalypticCity `Gate_sm`, and there are no iron gate leaves.
- The rubble cones are smaller (B8 at 0.6). At full size, a B8 at the tower closed the 2 m door.
- The cellar lips are 5.2 m off the stair axis, because the lip is about 6.6 x 6.1 m.
- The nave sentry replaces the concept's "squad", and a graveyard sentry was added.

### Not verified

- **Nothing is seen in a render** (owner: no pictures). Gravestone tilt, fallen pier poses, cellar-lip yaw and
  the stair scale (1.2 x 1.21) are unchecked by eye.
- **Not tested in PIE.** The strongpoint spawning, the nav boxes after a ruin death, and units really walking the
  tunnel. Nav was checked only with editor-world queries after `RebuildNavigation`.
- The `exit_south` trigger was not found by label. It is outside the block, and its class is skipped.

### Follow-ups

- Mission hooks (out of scope):
  - spotter shelling of the lane while he sees units, and the stop when the tower is taken;
  - a trigger or objective on the crypt;
  - the spotter post as a BP with a radio.
- The gravestones should be crushable and get collision for infantry cover.
- An iron gate leaf ajar in each gate.
- A mausoleum mesh.
- Look pass in the owner's editor.

