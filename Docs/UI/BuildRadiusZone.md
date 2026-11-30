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
- Placement rules are unchanged: `GetBuildRadiiForConstruction` still returns every enabled radius.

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
radii (one fully covered, one crossing four others), shows the zone, disables one, hides it, screenshots each step and
logs `RTS_BUILD_RADIUS_ZONE RESULT PASS|FAIL`. Runner: `Source/Tools/BuildRadiusZone/run_build_radius_zone_test.ps1`.
