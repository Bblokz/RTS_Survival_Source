# Giving a vehicle real track links

You model the track link of one or more running gears and describe their wheels. The builder then puts your link, once per bone,
around the wheels of the existing chassis mesh. You work with Python files only.

## 1. How the live-track system works
Before: a chassis mesh had wheels plus one closed belt per side. The wheels only turned, the belt never moved, and its
texture slid. The hull slid over the ground on spheres of the physics asset.

Now:
- Every link of the track is a piece of mesh on its own bone (`T_L1..n`, `T_R1..n`, children of the root bone).
- `UTrackSuspensionComponent` looks up the ground under every wheel and holds the hull up with springs.
- `UTrackLinkAnimInstance` moves each wheel up and down to the ground it stands on, and then lays the links around the wheels
  as they are at that moment (`TrackLinkPath.cpp`; `gear_path.py` is the same code in Python).
- `UTrackRunningGearData` sits on the chassis mesh and holds the list of wheels. Any vehicle with such a mesh starts the new system
  by itself. **So the conversion is per chassis mesh, not per vehicle**: one gear can serve 40 Blueprints.
- The assets are replaced under their old names. Camouflage, team colours, films and Blueprints refer to them by name.

The path of the track follows from your data: down from the front wheel, under all wheels of the lower run, up around the rear
wheel, and back over the return rollers. Without rollers it lies on the road wheels that it reaches. It hangs through a little
between two supports (`upper_run_sag`).

## 2. Your files
Everything for a gear is in `Source/Tools/TrackFleet/gears/<Gear>/`:
| File | Who | What |
|---|---|---|
| `gear.json` | you finish the draft | wheels, sizes, track |
| `make_link.py` | you | makes `link.json`; model the link here |
| `link.json` | your script | the link |
| `side.png`, `link.png`, `whole.png` | `picture.py` | look at these yourself, every time |
| `NOTES.md` | you | real track used as example, choices, doubts, Blueprint findings |

`gears/TigerI/` is a finished example. Tools (run them from `Source/Tools/TrackFleet`):
```
python gears/<Gear>/make_link.py      python check_gear.py <Gear>      python picture.py <Gear>
```
Facts about the old mesh: `Saved/TrackFleet/facts/<mesh>.json` (wheels: place, radius, width across), `Saved/TrackFleet/old/<mesh>.json`
(geometry), `Saved/TrackFleet/textures/*.png`, `Saved/TrackFleet/users_by_scale.json` (which Blueprints use the mesh, at which size).

## 3. gear.json
The draft is measured by a script. Check every value; the script guesses roles and radii.
- `axles`: first the wheels the lower run goes around, **from the front to the rear**; then steered wheels; then return rollers.
  `left` is the bone at -Y, `right` the one at +Y. Go by the place of the bone in the facts, not by its name: on the T-35 the bones on
  the left are called `W_R*`. A single wheel in the middle has the same bone twice.
- `role`:
  - `Road`: carries weight, moves on a spring.
  - `End`: sprocket, idler, or any wheel of the lower run held off the ground (a raised guide wheel). Does not move.
  - `Steered`: front wheel of a half-track: on a spring, steers, outside the track.
  - `ReturnRoller`: holds the upper run up, never meets the ground.
  The first and last wheel of the lower run are always `End`.
- `radius`: from the axle to the inside of the track. For road wheels and rollers the radius of the rim. For a toothed sprocket less
  than the tips of the teeth, so that the teeth stick a few cm into the track between the links.
- `links_per_side`: take the real number if the pitch then fits the length of the loop within 10 %. Otherwise use the length divided by the
  real pitch. At most 100: a larger number costs frame time, so small links become a bit longer.
- `track_thickness`: from the wheel side of the plate to the ground side of the highest bar, usually 3.5 to 6.
- `max_compression`, `max_droop`: how far a wheel may go up and down, limited to 6-16 and 4-9.8. A wheel that goes up must not enter the
  hull or a mudguard, so do not raise the draft values. Wheels under 20 cm radius: 7 and 5.
- `half_width`, `track_y`: measured from the old belt. Keep the width; the hull was made around it.
- `real_track`: name, width, pitch and number of links of the real one.
- `texture`: the sheet in `Saved/TrackFleet/textures` your UVs are for, without .png.
- `track_material`: full asset path of a material on that sheet, or `""`. Leave it empty when all vehicles of this mesh already use materials on
  the same sheet. See section 5.
- `far_uv`: places on the sheet for the two simpler versions that are seen from far away: `outer` and `inner` as
  `[across0, across1, along0, along1]` for the length of ONE link; `along` says whether the track runs along `v` or `u` of the sheet.
- `free_bones`: wheels with geometry that belong to no axle. They stay where they are.
- `alternate_link` (optional): the file name of a second link shape in your folder, checked and built like `link.json`. The two take turns along the
  track (KV and T-34: a plate with a tooth, a plate without one); `links_per_side` must be even then.
- `accept`: `{"name of a rule": "reason"}` for a check that fails for a good reason. Explain it in NOTES.md; I decide.

## 4. The link
Link space, in centimetres: **X** along the track, **Y** across with +Y away from the hull, **+Z to the ground, -Z to the wheels**. The plate reaches
from -pitch/2 to +pitch/2. The highest bar is exactly at `track_thickness / 2`, the face the wheels roll on exactly at `-track_thickness / 2`.
The builder mirrors the link for the left track. Use the shapes in `link_shapes.py` (`box`, `hexa`, `prism`, `face`).

What makes it good:
1. **It looks like this vehicle's own track.** A T-34 has wide waffle plates with a tooth on every other link, a Panther has double bars with chevrons, a
   half-track has narrow links with rubber pads and a hollow middle, a Pz. 38(t) has narrow plates. Look at the wheels and at the old texture. No two
   gears should end up with the Tiger link at another size, unless the real vehicles shared their track (Pz III and Pz IV did).
2. **The outline counts, not the surface.** The player sees the vehicle from 15 to 50 m, from above and from the side. Bars, the gaps between links, the shape of the plate's
   edge and the teeth are visible. Bolts and small holes are not; the texture has those.
3. **40 to 110 triangles per link**, 160 at most: there are about 90 links per side and hundreds of vehicles. Leave out faces nobody can see
   (the underside of a bar on the plate: `skip=`). Count what matters: 2 x links x triangles, aim for under 16,000 per vehicle.
4. **Gaps:** let the plates end 0.2-0.4 cm short on both sides. When the track bends around the sprocket the gap opens on the ground side, so
   hinges should overlap there. Look at the bent links in `link.png`; you must not see through the track.
5. **Teeth** run in the gap between a double wheel or beside a single one. `check_gear.py` warns when they go into a wheel. Many of our wheels are one solid
   disc without a gap. Then make the teeth short (2-3 cm) or put them beside the disc, whichever is right for the vehicle, and accept a small rest.
6. **UVs** point into the existing sheet, on the area that shows the same thing: the plate from the ground side on the ground side, bars on bars, teeth on plain
   steel. No stretched streaks on the sides of bars: use a piece of plain steel of the right size. The texture carries the shading; a wrong
   place shows at once in `link.png`.

## 5. Textures and Blueprints
At runtime the vehicle Blueprint passes one track material, and both tracks get it. The sheets that exist:
| Material family | Sheet | Layout |
|---|---|---|
| `MI_PanzerIVTracks`, `MI_T34_Tracks`, `MI_Sdkfz-250_Tracks`, `MI_PanzerWerfer_Tracks` (MM_NormalTracks) | `T_PZIV_Tracks_Wheels`, `T_Rus_Tracks_Wheels`, `T_Sdkfz-250_Tracks_D`, `T_PanzerWerfer_TracksWheels_D` | the same: ground side u 0.753-0.997, wheel side u 0.503-0.747, track along v, 10 links per sheet |
| `MI_Panzer1_Tracks` | `Panzer_I_Tracks` | track in the right half, but its own place and number of links |
| `MI_T26_Track` (Track_Master) | `Tank_t26_track_01_BaseColor` | track pieces in bands along u |
| `MI_TigerDessert_Tracks` | `Tiger_low_tracks_BaseColor` | not used any more |

The runtime material of a tested vehicle is in `Saved/TrackFleet/logs/old_g.txt` (lines `standing class=... materials=|slot0|slot1|...`); the slots of the mesh are in the facts.
Work out for **every Blueprint** of your gear which sheet it uses:
- All on the first family: lay your UVs on that layout and leave `track_material` empty. Each vehicle keeps its own colour.
- All on another sheet: use that sheet, and leave it empty too.
- Mixed, or a sheet that does not fit the mesh: choose the best sheet and set `track_material`. Say in NOTES.md which vehicles change their look.

Blueprint setup is done through this data. You do not open Blueprints. In NOTES.md, list Blueprints of your gear that need attention: another scale, a hull whose skirts
or mudguards may meet the moving track, a different material, or anything odd in `Saved/TrackFleet/inventory.json`.

## 6. Rules
- Write only in your own `gears/<Gear>/` folders and your task folder. If a shared tool is wrong, describe the fault in your hand-back; do not change it.
- No Unreal Editor, no builds, no git commands that write, nothing under `Content/`. No downloads.
- Do not make a check pass by bending the data. A `FAIL` you cannot solve honestly belongs in NOTES.md.
- Look at your pictures. "The checks pass" is not enough: compare `side.png` with the old belt, and ask whether someone who knows the vehicle would recognise the track.

## 7. Done means
`make_link.py`, `check_gear.py` (exit code 0) and `picture.py` run without errors; you have looked at all three pictures; NOTES.md is written. End with a hand-back of
at most 25 lines per gear: links, pitch, triangles, thickness, texture and material choice, accepted rules with reason, doubts, Blueprints that need attention.

## 8. What happens next (quality assurance, not your job)
`build_gear.py` builds the meshes, `fleet_run.sh` drives every vehicle over the hills (course) and photographs it standing on uneven ground (gallery), next to the
same pictures with the old track. A gear that fails goes back with remarks.

## Building and checking (whoever does the quality check)
Run everything through `../ParisMap/run_locked.py`, after `../AgentEditor/status.ps1`. Read the log for `BUILT` for every mesh:
```
bash build.sh <Gear> [Gear...]                 rebuilds mesh, skeleton and physics asset under their old names
python try_gears.py <name> <Gear> [Gear...]    drives and photographs the test vehicles, prints them beside the old tracks
python contact.py try_<name>_ger 0 7 out.jpg   picture sheet
bash special_all.sh new                        the existing map tests (dig in, mounts, ramps, folding parts, towing, masts)
```
The builder reads the untouched meshes in `Content/RTS_Survival/_TrackFleetOld` (this PC only), so a gear can be built again and again.

Faults found while converting the first 25 gears:
- **Springs at 0, vehicle falls through the ground**: its Blueprint casts the anim instance to its old anim Blueprint, so
  `InitTrackedTank` never runs. Point the cast to `TrackedAnimationInstance` with `fix_casts.sh`. If the graph reads or sets variables
  of the anim Blueprint (T-26 turret), make that anim Blueprint a child of `TrackLinkAnimInstance` instead.
- **Vehicle is thrown around**: a part on the chassis has full physics collision. The suspension component now switches that off.
- **Giant wheels**: root bone with a scale. Handled now.
- **`anim` is still the old class in the result**: the mesh was not saved, another editor held the file. The builder tries again and
  stops with an error now.
- **Body drives off while the vehicle stays put** (nomadic trucks after packing up, out of view): physics was switched on before
  collision, so the engine did not register the step that moves the mesh along. Switch collision on first. Fixed in `NomadicVehicle.cpp`.
- **Crash in the physics step while a vehicle is destroyed**: the game thread clears `M_TrackSuspension` during the step. Code on the
  physics thread reads such a pointer once into a local variable and uses only that. Found by the crash suite; run it after changes here.
