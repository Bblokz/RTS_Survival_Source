# Supply point capture area

Every `ASupplyPoint` (supply cranes, direction-finder stations) draws a toothed line on the ground around its
capture radius, like the victory points in Company of Heroes. Units inside the line capture; the teeth point inward.

- `USupplyCaptureAreaComponent` (`SupplyPoints/CaptureArea`) is a decal the point creates at BeginPlay. It reads
  `SupplyPointSettings.CaptureRadius`, so a new radius on an instance or through `SetSupplyPointSettings` moves the
  line with it. No Blueprint or map work is needed.
- The shader measures the 3D distance to the point's origin, as the capture check does (a sphere overlap at the actor
  location). A unit counts as soon as its collision touches the sphere, so one standing on the line captures too.
- Full strength while the enemy or nobody holds the point, 40% while the player holds it.
- The line takes the holder's team colour once the point is taken (owner, 2026-12-24), and turns white again when it is
  lost. It stays white when the player picked no team colour, and for an enemy-held point in single player. In a match
  every slot's own colour is used. Source: `FRTS_TeamColor::GetTeamColorOfPlayer`, material parameter `LineColor`; the
  dark halo round the line keeps its colour.
- Below 300 cm there is no line: those points are captured by script only (`BP_Berlin_RelayFlag`, radius 100).
- The decal reaches 0.6 x the radius up and down, so it follows slopes without painting the crane's jib. Steep surfaces
  fade out. Soldiers do not receive decals; a vehicle crossing the line can show it on flat upper surfaces.
- Multiplayer: host and client each make their own; the client's follows the owner it gets from the host.

Look: parameters on `M_CaptureArea` (`/Game/RTS_Survival/Materials/RadiusMaterials/CaptureArea`, always cooked), built by
`Source/Tools/SupplyPoint/CaptureArea/build_capture_area_material.py`.

Test: `Source/Tools/SupplyPoint/run_supply_point_test.ps1` checks the radius, the strength and colour per
holder and the script-only case; `-Pictures` also takes pictures during the capture.
