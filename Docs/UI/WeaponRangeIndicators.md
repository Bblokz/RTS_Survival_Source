# Weapon range indicators

The ground disc that shows a weapon's range has two procedural shaders. The owner picked them on 2026-11-29 from six
browser mock-ups (Arc 2 "Feuerbereich" and Circle 2 "Gefahrenzone").

| Radius type | When | Material | Replaces |
|---|---|---|---|
| `FUllCircle_Weaponrange` | Weapons that can fire all the way round (turrets, infantry), and the aim-ability range rings | `RadiusMaterials/M_WeaponRangeRadius` | `MI_WeaponRange` |
| `FullCircle_TeamWeaponArc` | Weapons with a yaw limit: assault guns and tank destroyers with a hull gun (`AEmbeddedTurretsMaster`), team weapons, and the rotation-arrow preview of a team weapon | `RadiusMaterials/M_WeaponArcRange` | `M_ArcRange` |

Both are mapped in `DefaultGame.ini` under `RadiusPoolSettings` `TypeToMaterial`. The old materials are no longer
mapped but stay on disk.

Which type is used is decided in C++. A weapon whose `GetTurretYawLimit()` is above 0 gets the arc:
- weapon hover in the action UI: `UActionUIManager::CreateWeaponRangeRadius`;
- hovering a unit: `ACPPController::CreateHoverWeaponRangeRadius` (longest weapon wins; on a tie the arc wins);
- the team weapon rotation arrow: `FPlayerRotationArrowSettings` (`ATeamWeaponController::GetTeamWeaponArc`);
- placing an armed expansion or trench position: `FPlacementRangeRing` (see "While placing").

`URadiusComp::UpdateArc` sets `WeaponArc` on the disc's MID. It is the **half-angle** in degrees on every path:
`AEmbeddedTurretsMaster::GetTurretYawLimit` returns `M_MaxYaw` and the team weapon returns `M_YawArc.M_MaxYaw`. A gun
whose `M_MinYaw` is not `-M_MaxYaw` is still drawn symmetric about the hull's forward axis, as the old arc was.

## While placing

The preview of a weapon pit, bunker or other armed expansion shows the ring of its longest-range weapon. It follows the
preview and its yaw, and goes when the preview is placed, cancelled or replaced. Unarmed expansions show nothing.

- `ACPPController` calls `ACPPConstructionPreview::ShowWeaponRangeOfExpansion` after it starts a preview.
- A turret Blueprint sets its weapons in BeginPlay, so the class of an expansion that is not spawned cannot tell them.
  `Game/GameState/BxpDataHelpers/BxpWeaponRangeHelpers.cpp` therefore has a table per `EBuildingExpansionType`: the
  weapon names, the multiplier of the expansion's own range behaviour (HQ x2 and x3, MG tower x3) and the yaw limit.
  The range itself is read from the player's weapon data. **A new armed expansion the player can place needs a row, and
  a row has to change with the weapon or range behaviour in the Blueprint.**
- The ghost of a trench position carries its real gun, so `UTrenchModificationPlacementComponent` reads that gun. It
  always shows the full circle, because the soldier walks around the post with the gun.
- Checked by `-BreakthroughBunkersValidate`, `-FieldDefenseValidateMGTower` and `-TrenchPositionPlacementValidate`.

## The shaders

Unlit, Alpha Composite, two-sided, translucency after DOF, the same settings as the aura radii (`AuraRadii.md`). One
Custom node does everything. Unlike the aura shaders it works from the pixel's position in the plane's local space
(World Position → Transform to Local), not from the UVs, so local +X is the actor's forward whatever the plane's UV
layout is. The disc is attached yaw-only, so the wedge turns with the hull. `p` is the pixel in cm from the centre:
the radius pool scales the 100 cm engine plane to the diameter and sets `RadiusCm`. Everything is drawn 36 cm inside
the plane so the dark backing of the rim is never cut by the square plane edge. Strokes are antialiased with `fwidth`
and the hatching fades out when the camera is so high that it would shimmer.

Colours: signal red-orange `(1, 0.27, 0.07)`, cream `(0.95, 0.88, 0.72)` for the inner rule, near-black backing at 62 %
behind the red so it reads on sand and snow, all times `Brightness` (1.6). A low-frequency noise wears the strokes
down to 72 % in patches.

- **Circle ("Gefahrenzone", danger band):** a very faint wash inside the range; 45-degree map hatching that builds up
  in a band inside the rim (10 % of the radius, 2.2 to 5.2 m) and leaves the middle clear; a signal-red rim with teeth
  pointing in that creeps round slowly, and a thin cream rule just inside it.
- **Arc ("Feuerbereich", sector of fire):** only the sector the gun can traverse to is drawn. Hatching inside the
  sector, thicker towards the limits; the two traverse limits are dashed red lines marching outwards (solid near the
  gun, starting 1.6 m out so the hull covers the centre); the far edge is the same toothed red rim with the cream rule.

## Tools

`Source/Tools/WeaponRangeIndicators/`:
- `build_weapon_range_materials.py` builds both materials. A new material is built from scratch; an existing one only
  gets its Custom node code replaced, because pooled radius actors may hold it and emptying a live material can crash
  the editor. Run it in the editor (`exec(open(r"...").read())`) or in a throwaway editor.
- `weapon_range_headless_preview.py` runs in a throwaway DebugGame editor (command line in its docstring). It builds the
  materials, then captures the new and old materials top-down on real engine planes set up like the radius pool, with
  a cube marking the actor's forward, plus `M_CommandAuraRadius` as a control. Pictures go to
  `Saved/WeaponRangeIndicators/`. The shaders read local position, so `draw_material_to_render_target` cannot preview
  them.
