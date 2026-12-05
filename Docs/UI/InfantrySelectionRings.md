# Infantry selection rings

Changed 2026-12-04, because the infantry selection decals were hard to read from the top-down camera.

## What was wrong

Infantry used `M_Selection_Round_Thin` on a 64 cm decal. That made a ring about 3 cm wide and 51 cm across. From
the RTS camera (spring arm pitch -70, FOV 90, arm 100 to 5200 cm), the soldier's own body covered most of the ring.
The decal also faded out at long range: `FadeScreenSize` was 0.01, and on a decal this small the ring disappeared
when the camera was zoomed out.

## What it is now

- **Materials:** `/Game/RTS_Survival/Materials/Selection/Infantry/M_Selection_Infantry` (selected) and
  `M_Selection_Infantry_Deselected`. These are procedural rings in deferred decal materials. They use the same colour
  source as before: `MPC_Selection` `Selected_Color` and `Deselcted_Color`. The deselected parameter name has a typo
  in the collection; keep it.
- **Size:** the ring's outer edge is 51 cm from the centre, so the ring is about 1 m across and clear of the soldier.
- **Line width:** the line width follows the distance to the camera. It is 0.0032 x the distance, limited to 6 to
  16 cm. That is about 3 px at 1080p, so the ring has about the same weight at every zoom.
- **Halo:** a dark band on each side of the line keeps the ring readable on sand, snow and concrete.
- **Decal component:** half size 40 x 64 x 64 cm and `FadeScreenSize` 0. The 40 cm depth keeps the ring painted on
  slopes up to about 25°. Soldiers and their weapons do not receive decals, so the extra depth does not paint them.

The decal and material settings are on the four infantry bases:
- `RTS_BP_SquadUnit`
- `RTS_BP_MedicSquadUnit`
- `RTS_BP_GuardUnit`
- `RTS_BP_SoloInfantryUnit`

All 82 infantry blueprints with a selection decal inherit them. `M_Selection_Round_Thin` is not changed, but no unit
uses it now.

To tune the ring, change the scalar parameters on the two materials (`OuterRadius`, `WidthPerCameraCm`, `MinWidthCm`,
`MaxWidthCm`, `HaloWidthFraction`, `HaloOpacity`, `EmissiveBoost`, `RingOpacity`). `DecalHalfSizeCm` must match the
decal component's Y and Z half size.

## Tools

Both tools are in `Source/Tools/SelectionDecals/`. They run in a throwaway headless editor; never run them in a shared
editor.

| Tool | What it does |
|---|---|
| `run_build_infantry_selection_decals.sh` | Builds the two materials and applies them to the four bases. Set `INFSEL_SKIP_MATERIALS=1` to only apply them. |
| `run_selection_decal_capture.sh <case>` | Shows Kar squads on dark ground and on a light patch, with a Tiger II for scale. Captures them with the game camera at arm lengths 1500, 3000 and 5200 cm, and writes `Saved/SelectionDecals/<case>_{close,mid,far}.png`. |

## Open

`M_UI_SelectionDecal_RoundThin` is the UI copy used in the camera-controls info takeover illustration. It still
shows the old thin ring.
