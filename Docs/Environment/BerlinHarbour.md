# Ger_Berlin harbour basin on the Spree: concept v01

Status: **owner picked B "Hafenbecken mit Mole" (2026-12-01); built as a dry run, see "Built" at the end.** The
map itself is written only by the coordinator, who runs `place()` on Ger_Berlin and saves.

**Placed on Ger_Berlin, 2026-12-01 12:48.** The coordinator ran all four new-POI `place()` calls in one
`-nullrhi` editor, rebuilt nav once, and saved with the guard. After a save and reload, every `check()` passes
(gasometer 48, church 88, harbour 90, boulevard 45, 0 FAIL), and berlin_nav_check finds 0 problems. Backups:
`Saved/BerlinPOI/backup/Ger_Berlin_2026-12-01_prePOI.umap` (before) and `_postPOI_1248.umap` (after). Not committed.
Not seen in PIE or by eye.

- Sheet: `Docs/Concepts/BerlinHarbour/v01/BerlinHarbour_v01_sheet.png` (in this worktree; `_sheet_small.jpg` is half
  size). Each setup has a top-down plan with lanes, detection zones and routes, a game-camera view and the text.
- Detail pages: `BerlinHarbour_v01_A.png` to `_C.png`. Each has a large plan, the game view, a close-up of the crane
  bridge, the route check and the full Built from / New lists.
- Scripts: `D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinHarbour/Concepts/`.
  - `bh_versions.py`: the three setups as data (Unreal cm).
  - `bh_prep.py`: cuts the basin into the generator data and writes the ground and scene. Runs the route check on
    the 2 m route grid, from the HQ to every barge, per class, with each DZ grown by the unit radius.
  - `bh_blender.py`: the renders. It runs only through the scratchpad `cycles_cpu_wrap.py` (Cycles on the CPU),
    because EEVEE needs the GPU, which the editors hold.
  - `bh_sheet.py`: composes the sheet and the detail pages.
  - The scripts reuse the start-resource, extra-Radixite and rail-yard concept tools read-only.

## The brief (owner approved)

A quay basin off the Spree with 3-4 portal cranes, half-sunk barges and a grain silo. One crane has fallen across the
basin and makes an infantry-only bridge. Hook: salvage on the barges.

## The design fork

The Spree trench is about 30 m wide (25 m of water plus 2.8 m quay slopes), with the bed at -4.8 m and the water at
-1.9 m. Only the Moltke bridge (17500, -12500) crosses it, for infantry and light vehicles. The north bank (Moabit) has
no other way in, so medium and heavy tanks never reach it.

| | A Moabiter Stichhafen | B Hafenbecken mit Mole | C Kranbruecke |
|---|---|---|---|
| Site | north bank, basin centre (19650, -31000), cut north into Moabit | south bank, basin X 9400..11800, Y -48500..-41500, parallel to the river | south bank, basin centre (13000, -27000), cut south into the bank |
| Fallen crane spans | the basin (east to west) | the basin, onto an island mole | the whole Spree, to Moabit: a NEW crossing |
| Infantry | yes (via the Moltke bridge) | quay and mole (the mole only over the crane) | both banks |
| Light | yes (via the Moltke bridge) | quay only | south quays only |
| Medium / heavy | no | quay only | south quays only |
| Salvage noise | LOUD: every route passes 24-25 m inside dz_bridge, and there is no quiet way | quiet | quiet (one medium/heavy route touches dz_shield_base; a quiet detour is 2 m longer) |
| Silo | 3 x SM_Quarry_Silo3 (existing) | 4 x SM_Silos (existing) | new concrete silo battery |
| New assets | 4 | 4 | 5 |

Route check of C: with the crane, infantry have a quiet way to the north bank (734 m from the HQ). Without it there
is none, because the Moltke bridge way passes dz_bridge.

## Existing assets used (owner's rule: reuse first)

- Cranes: `BP_Dest_4LeggedIndustrial_Crane` (`SK_4Legged_SovietCrane`).
  - Source: `CustomMapItems/SovietsStuff/4LeggedSovietCrane/SM_4LeggedSovietCrane_Rigged.blend`.
  - Measured: 14.75 m square footprint, deck at 7.4 m, boom tip 17.8 m out at 22 m.
  - The concept renders use this mesh with its own textures. The fallen pose bakes the boom raised about 44 deg (the
    rig's "Safe boom pitch range" limit is muted for the bake), tips the crane 90 deg over its front feet and
    collapses the hook. That gives a reach of 32.6 m beyond the feet.
- Water: none new. The existing `BERW_Spree_Water` plane (`MI_Water_Shore`) already lies under the whole north
  strip. The basin is a terrain cut like the Spree trench.
- Quay faces: `Rus_Wall_Concrete_Long` sunk to the coping (fit not measured). Bollards: NordicHarbour `SM_Pilar`.
- Rails and wagons: `BP_RoadSpline` + `SM_RustedRefinery_RailRoad`, and `SM_SovietTrain_*` cars (as in the rail
  yard).
- Containers: MillitaryBase `SM_ContainerRusted` / IndustrialArea `SM_Container`.
- Rowboats: Greek_island `SM_Boat_01-04`.
- Crane-bridge deck: MilitaryBaseCamp `SM_FloorPlanks`.
- Tank stop: `BP_NavBlocker_VolumeBlockTanks` at both ends of the bridge.
- Silos:
  - A: AtlassedQuarry `SM_Quarry_Silo3`, 9.1 x 18 m (from the FBX).
  - B: MillitaryBase `SM_Silos`, 4.6 x 11.4 m.
- Warehouses (A, B): Berlin ruin kit shells.

## New assets

All three setups:
1. `SM_Berlin_Barge`: a 28 x 5.2 m Spree barge hull. One mesh, shown afloat or half sunk by placement. Nothing in
   Content is a barge; the Greek_island boats are rowboats.
2. `BP_Berlin_BargeSalvage`: a child of `BP_ScavengeableObject`, as the rail-yard targets are.
3. `SM_4LeggedCrane_Fallen`: the existing rig posed and baked in Blender. No new modelling.
4. `BP_Berlin_CraneBridge`: walkable collision along the boom, tank blockers and a plank deck.

C only:
5. `SM_Berlin_GrainSilo`: an 8-cell concrete silo battery (27 m plus headhouse, with a stair tower). Nothing in
   Content is a concrete grain silo.

## Open / not verified

- Not measured: `Rus_Wall_Concrete_Long` as a 4.9 m quay face, `SM_Pilar` and the containers. I did not look at
  them in Unreal.
- Context is the generator data of 2026-11-14 plus the built landmark positions. Placements since then, near the
  sites, are not in the renders: the Reichstag detail pass and the patrol ring point (shown on C's plan).
- Not verified:
  - Whether salvage can be done from a crane bridge.
  - How the navmesh treats a walkable boom over water. Plan: walk collision plus tank blockers; needs a PIE test.
- C's crane tip lands about 2 m past the north quay edge: little margin.
- B keeps the flank lane: it passes the basin head 10 m clear and crosses the quay yard by the salvage crew.
- C reroutes the flank lane and the flank patrol round the basin head (+25 m).
- If the owner picks A and wants it quiet, dz_bridge has to shrink or the bridge lookout has to move.

## Built (B, 2026-12-01)

Scope: set pieces + garrison. No mission logic.

### Entry points

- `Source/Tools/BerlinMap/poi/harbour/harbour_place.py`: `place()`. It is idempotent and saves nothing.
  - It deletes the old `HBR_` actors.
  - It clears the dress and records every removal.
  - It cuts and paints the landscape.
  - It spawns everything.
  - `restore_removed()` and `restore_land()` are the undo.
  - `place_test()` is the placeholder riskiest-first proof.
- `.../harbour/harbour_check.py`: `check(lanes=True, build=True)` prints PASS/FAIL. It uses the 4 RTS nav filters on
  the editor nav, so a nav rebuild must come first.
- `.../harbour/harbour_assets.py`: `run()` re-imports the meshes and rebuilds the barge Blueprint. It saves only in
  the Harbour folder.
- Helpers: `harbour_probe.py` (read-only sizes and survey) and `harbour_navwait.py` (dry-run nav rebuild + wait).
- Records:
  - `Saved/BerlinPOI/harbour/removed.json`.
  - `Saved/BerlinPOI/harbour/land/`: `orig_*` are the untouched heights and 6 layers, `new_*` the cut, `region.json`
    is i 671..736 / j 106..187.
- Labels are `HBR_*`, in outliner folder `Berlin/POI_Harbour`.

### Assets (`/Game/RTS_Survival/Blueprints/Environment/Berlin/Harbour/`)

The Blender source is `CustomMapItems/Environment/BerlinHarbour/Model/hb_assets.py`, which exports to `FBX/`.

| Asset | Size | Collision | Notes |
|---|---|---|---|
| `SM_4LeggedCrane_Fallen` | 32.6 x 14.75 x 15.5 m | none | The crane rig in its baked fallen pose. Its materials are the crane SK's (MI_metal, M_ZoneIndustry_Atlas2). Origin is the front pad edge. |
| `SM_Berlin_CraneBridgeWalk` | 31.2 x 1.6 m | 3 UCX | The plank walkway along the boom. It is narrower than the 2.4 m light-tank diameter. |
| `SM_Berlin_Barge` | 28 x 5.3 x 5.4 m | 3 UCX | Has 4 `scav_*` sockets. |
| `BP_Berlin_BargeSalvage` | | | Child of `BP_ScavengeableObject`: 30 s, rewards on. |

### What `place()` builds (dry run, 56 `HBR_` actors)

- **Basin:** a landscape cut to -4.7 m over X 9400..11800 and Y -48500..-41500 (24 x 70 m). The head is chamfered
  10 m off the flank lane.
  - Two gaps (mouth Y < -46600, blown root Y > -42600) and the strip north of the mole are cut too, down to the Spree
    trench.
  - In total 2292 vertices are cut and 2443 painted (quay yard and mole BerlinCobble 175 / BerlinRubble 80, bed
    BerlinMud).
  - `HBR_Basin_Water` is a copy of the Spree plane's mesh and material at -1.9 m. It butts the `BERW_Spree_Water`
    plane at X 12000.
- **Mole:** a 10 x 40 m island (X 11800..12800, Y -46600..-42600).
- **Quay faces:** 13 x `SM_Wall_14` modules. They measure 22.6 m long, 0.2 m thick and 5 m high, with the coping
  12 cm above the ground. The blown-root end is tipped.
- **Cranes:**
  - 2 standing `BP_Dest_4LeggedIndustrial_Crane`, at (8500,-42900) and (8500,-47250). Neither has collision that
    affects nav.
  - `HBR_Crane_Fallen` lies north across the basin.
  - `HBR_CraneBridge_Walk` sits 3.2 m beside the boom, from the quay at (9237,-45070) to the mole at (12097,-45070).
- **Tank blockers:** 2 `BP_NavBlocker_VolumeBlockTanks` scaled x4 (2.6 m boxes), one over each walkway end. They
  work only in PIE / game. The 1.6 m walkway width is what keeps tank nav off it in every world.
- **Barges:** `HBR_Barge_Mole` (half sunk), `HBR_Barge_Moored` and `HBR_Barge_Spree`.
- **Silos:** 4 `SM_Silos` at X 6750.
- **Warehouse:** a 13 x 39 m shell built from 10 ruin-kit Blueprints.
  - A firewalled west wall.
  - A 10 m opening on the quay side.
  - Two debris beds inside.
- **Rail:** `HBR_Rail` is a `BP_RoadSpline` with 3 even 25 m segments. It carries 2 Soviet wagons.
- **Props:** 3 containers, 2 rowboats and the bollards.
- **Garrison:** `HBR_Strongpoint` "Harbour", player 2. It is a duplicate of `RY_Strongpoint` with reinforcements,
  trenches and minimap off.
  - Posts: SalvageSquad (Mosin) and SalvageTruck (ZIL ammo).

### Clearing (owner's explicit ask)

Removed: every dress actor, decal and ISM/HISM instance whose XY bounds overlap the footprint. The footprint is the
basin, gaps and mole, the quay yard X 7300..9400, the warehouse rectangle, and circles round the silos, cranes,
containers, posts and strongpoint.

- In the dry run that was 22 actors (9 ruins, 2 `BER_Cover` walls, 5 cover heaps, 1 car, 4 furniture, 1 litter
  emitter), 113 decals and 46 instances (DBK rubble, ruin footprints, furniture debris, 2 wreck cars).
- No non-dress actor and no Blueprint-component instance overlapped.
- `restore_removed()` put all 135 actors/decals and 46 instances back on the dry-run copy, and `place()` cleared them
  again (the record is de-duplicated).
- Kept: other POIs' labels, `BERW_`, `RY_` and mission/nav actors.

### Dry run (own unsaved copies, 12:05-12:45)

**Final: 90 PASS, 0 FAIL** on a freshly loaded map (assets loaded from disk). An earlier session gave 86/0 (before
the garrison lines were added), again after a re-run of `place()` on the same copy and after restore + `place()`.

The check covers:
- footprint clear;
- the real assets in use;
- garrison: release Never, no spawners or tags carried over from `RY_Strongpoint`, posts 6.6 / 8.4 m off the lane,
  nav at both posts, truck post -> quay for LightTank;
- positive nav controls;
- infantry quay <-> mole only over the walkway (49 m against 40 m straight);
- light, medium and heavy blocked from the mole while they have nav on its top;
- no path below -1.5 m;
- no tank nav on the walkway;
- all 12 scav sockets on infantry nav and reachable;
- `flank_lane` and `patrol_flank` routing at about straight length.

### Deviations from the sheet

- Crane 0 stands 4.5 m south of the sheet. Its portal straddles the flank lane. In the editor it has no nav effect, and
  `FRTS_CollisionSetup::SetupDestructibleEnvActorMeshCollision` sets its meshes to not affect nav at runtime either.
  Whether vehicles bump a leg physically in PIE is not verified.
- The salvage crew moved 6-8 m to the basin side of the lane centre line:
  - strongpoint (6300,-44200);
  - squad (5900,-44600);
  - truck (7200,-43600); (6900,-43800) sat on a rubble hummock with no tank nav.
- Two containers moved off the yard and head-quay control points: to (7500,-46150) yaw 94 and (12650,-40600).
- The quay faces are the 20 cm thick `SM_Wall_14` slab, not a 4.9 m block.
- The crane bridge is a static mesh plus walkway mesh. There is no `BP_Berlin_CraneBridge`.
- The mole ground is only 6 cm above the quay at the walkway (the bake assumed 20 cm), so the ramp foot on the mole
  sits about 2 cm above the ground. No re-export was needed.

### Not verified

- Look: no pictures, by the owner's rule.
- PIE:
  - the tank blockers (modifier nav);
  - physical contact of lane traffic with crane 0's legs;
  - the scavenge interaction from the walkway and the mole;
  - whether the crew's truck parks cleanly.
- The coordinator's combined run with the other three POIs.

### Follow-ups

- Mission hooks: salvage objectives or rewards per barge, crew alarm and response.
- Decide whether the mole barge rewards should differ from the moored one.
- Possibly a `NAVFIX`/blocker so that AI never targets the basin bed nav island. Nothing can reach that bed, but it has
  nav.
