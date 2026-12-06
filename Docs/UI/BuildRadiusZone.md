# Build radius zone

While the player places a building, every enabled build radius (HQ, Forge, Gamma Facility, Breakthrough HQ) is drawn as
**one zone with one border**. Overlapping radii merge; there are no inner arcs.

Replaces the old system, where every `UBuildRadiusComp` showed its own large translucent ring mesh and the material
masked at most 3 neighbours (so clusters of 4+ radii showed crossing rings).

## How it works

- `UPlayerBuildRadiusManager` (on the controller) collects the enabled radii, drops the ones fully inside another
  enabled radius, sorts them largest first and hands them to `ABuildRadiusZoneDecal`. While shown, a 0.25 s timer
  re-collects them, so radii enabled, disabled, resized or destroyed during placement update the border.
- `ABuildRadiusZoneDecal` is one deferred decal, projected down, fitted around all circles. It sets `CircleCount` and
  `Circle0..Circle31` = (world X, world Y, radius cm) on its MID. More than 32 circles: the smallest are dropped and an
  error is reported.
- `M_BuildRadiusZone` (`/Game/RTS_Survival/Materials/RadiusMaterials/BuildRadiusZone`, always cooked) computes per
  pixel the union distance `min(distance to centre - radius)`: negative inside, zero on the merged border. It draws a
  dark halo, a thin continuous core line, cream segments along the border (whole number per circle, slowly marching,
  like C&C3's "decal cloud" segments) and a soft tint band inside the edge. Steep receivers (walls, unit sides, cliffs)
  fade out. Colours stay off green/red, which belong to the placement grid.
- `UBuildRadiusComp` no longer draws a mesh (`URadiusComp::SetDrawsRadiusMesh(false)`); its radius only feeds the zone
  and placement checks. The other `URadiusComp` users (expansion radius, aim radii, pooled aura radii) are unchanged.
- `GetBuildRadiiForConstruction` returns every enabled radius, unscaled.
- Buildings, field defenses and field constructions (`ACPPConstructionPreview::GetisWithinBuildRadii`) pass when
  **any of their grid squares** has its centre inside a radius, not only the building's centre, so a building may
  stick out past the border. The distance is measured on the ground (XY) from the radius owner to the nearest square;
  without grid squares it falls back to the preview location. The placement panel's distance is to that nearest square.
- The rules themselves live in `FBuildRadiusPlacementRules` (`Player/PlayerBuildRadiusManager/BuildRadiusPlacementRules`):
  nearest-square distance for buildings, `GetIsBarrierLocationInRadius` for trench pieces and wire posts, and the
  barrier scale the zone draws with.
- Radii: HQ 4500 cm, Gamma Facility `GammaFacilityBuildRadius` 5280 cm (doubled from 3300, then cut by 20%), in
  `DeveloperSettings::GameBalance::BuildingRadii` / `CPPGameState.cpp`.

## Barrier radius (trenches, barbed wire)

Barriers may be laid `BarrierBuildRadiusMlt` (1.33, `DeveloperSettings::GameBalance::BuildingRadii`) times further out
than buildings, so a trench or wire line fits in front of the buildings at the zone's edge.

- `UFieldTrenchPlacementComponent` and `UBarbedWirePlacementComponent` multiply each radius by it in
  `GetIsWithinBuildRadii`.
- The controller shows the zone with `EBuildRadiusZoneStyle::Barrier` for those two placements (`Regular` for every
  other one). The manager keeps the style, so the refresh timer redraws with the same scale; `CollectZoneCircles`
  scales every circle before the coverage check and the sort.
- `ABuildRadiusZoneDecal` sets the material's `LineColor` and `TintColor` to a strong blue for the barrier style and
  back to the material's own defaults (read when the MID is made) for the regular one. The blue is
  `BarrierLineColor` / `BarrierTintColor` in `BuildRadiusZoneDecal.cpp`.

## Tuning the look

Scalar/vector parameters on the material (defaults in `Source/Tools/BuildRadiusZone/build_build_radius_zone_material.py`):
`LineHalfWidthCm`, `HaloWidthCm`, `SegmentLengthCm`, `GapFraction`, `MarchSpeed`, `TintBandCm`, `TintAlpha`,
`InteriorAlpha`, `SteepFade`, `EmissiveStrength`, `LineColor`, `TintColor`, `HaloColor`. Emissive is masked to the
near-opaque border, so the faint interior tint is unlit and never washes the ground out. Re-running the script in a live
editor only replaces the Custom node code; the headless runner's `-BuildMaterial` rebuilds the whole graph with the
script's defaults (`RTS_BUILD_RADIUS_ZONE_REBUILD=1`).

The test runner turns post-process materials off (`r.PostProcessing.DisableMaterials 1`) so the fog of war does not
hide the cluster; in game the zone sits under the fog like any other decal.

## Test

`-BuildRadiusZoneValidate -BuildRadiusZoneCapture=<dir>` on a unit-test map (UT_Nomadics): spawns six overlapping test
radii (one fully covered, one crossing four others), shows the zone, disables one, shows the barrier zone (checks the
1.33x radius, its own colour, and that the regular colour and radius come back), hides it, screenshots each step and
logs `RTS_BUILD_RADIUS_ZONE RESULT PASS|FAIL`. Runner: `Source/Tools/BuildRadiusZone/run_build_radius_zone_test.ps1`.

Unit tests for the rules: `RTS.BuildRadius.Rules.*` (`Tests/BuildRadiusPlacementRulesTests.cpp`): footprint squares
(one square inside is enough, border counts, ground distance, no-square fallback), barrier radius (1.33x, a building
square at the same spot still fails) and the Gamma Facility radius (1.6 x 3300 cm, HQ unchanged). Runner:
`Source/Tools/BuildRadiusZone/run_build_radius_rules_tests.ps1` (headless, -nullrhi).
