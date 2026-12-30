# Plant Spine (Quill Walker): wiring

## What it does
The Walker shoots a quill at a clicked place. Where it lands a small spine turret grows. A new quill withers the old
spine (one per Walker). The spine stays if the Walker dies; a quill still in the air is lost with it.

| Number | Value | Where |
|---|---|---|
| Cooldown / cast range | 45 s / 25 m | `PDAbility_PlantSpine.cpp` |
| Quill flight | 30 m/s, 0.4 to 1.2 s | same |
| Spine health / life | 330 / 30 s | `PDAbility_PlantSpine_Actor.cpp` |
| Ready after / volley every | 2 s / 4 s | same |
| Range / targets per volley | 18 m / 3 (soldiers first) | same |
| Needles per target | 3; 30 to a soldier, 8 to a vehicle, armour ignored | same |

## Works now
- The shared ability hook: button, cooldown, walking into range.
- The growth's spine mesh `Environment/PurpleDeathGrowth/Meshes/SM_PD_Quill` with its clips (break out, idle, throw,
  wither) and `SM_PD_Needle` for needles and the flying quill. A cone stands in if the spine mesh is gone.
- Owner and hostility as any unit: hostile units find and shoot it, it has a health bar, it throws only at hostiles.
- A wall between the spine and a unit blocks the shot.
- The Walker's `Muzzle` socket on the quill mesh (fallback 7 m above the Walker) and the legs' recoil.

## Still to do in Unreal
- **Look check** (not seen yet): spine size (0.7), needle and flying quill size (3, 4, 4), whether the clip frames read
  right, and whether the ground needs a bulge or decal at its foot.
- **Muzzle socket**: check that `SK_PD_QuillWalker_Quill` has `Muzzle` at the tip of the quill.
- **Animation (optional)**: a throw of the quill into the ground (the quill turret dips down) and a new quill growing.
  Today only the legs recoil; the quill does not turn to the place.
- **Sounds**: create the child Blueprint `Units/PurpleDeath/QuillWalker/BP_PD_PlantedSpine` (parent `APDPlantedSpine`,
  the ability picks it up by this path) and set `BreakOutSound` = `S_PD_Quill_BreakOut`, `ThrowSound` =
  `S_PD_Quill_Strike`, `DeathSound` = `S_PD_Quill_Death` (all in `Environment/PurpleDeathGrowth/Sounds`) and
  `SoundAttenuationSettings`, or they are heard over the whole map. Also a launch sound for the quill (no property yet).
- **Effects**: dirt burst where the quill lands, blood or spark at needle hits (no properties yet).
- **Icon** for the Plant Spine button, and its card button row once the card art exists.
- **Cooking**: after a cook run `find_uncooked_references.py`; the two meshes are only named in C++.

## Still to do in code
- **AI use**: the enemy AI never presses the button.
- **Co-op guest**: no button, and the spine is not mirrored to the guest (only its death is noted). Needs a runtime
  actor copy and the needles and pose on the guest.
- **Saving**: a standing spine and a quill in the air are not saved.
- **Preview**: no range circle for the cast or the spine's 18 m.
- **Fog**: the spine gives no sight and also throws at hostiles in range that its owner does not see.
- **Brace**: it shoots at once, without planting its legs first.
- **Experience**: the spine's kills give the Walker none.
- **Merged Walker**: gift buttons share the command card; check that there is still room for this button.
- The growth's own spines are not reused as actors (no player, tied to nests, never expire). Only mesh and clip frame
  numbers are copied; if `PurpleDeathSpine.cpp` or the quill mesh changes its frames, update the constants.

## To test by playing
1. Select a Walker, press Plant Spine, click near and then beyond 25 m (it walks up first).
2. Does the quill fly and the spine break out, turn, throw and hit soldiers?
3. Enemies shoot it down; it sinks and leaves the target lists. It goes by itself after 30 s.
4. Clicking a roof or water does nothing and costs no cooldown.
5. Right-clicking your own spine with infantry selected must not try to garrison it (it is listed as a building).
