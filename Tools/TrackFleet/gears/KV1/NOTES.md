# KV-1 running gear

## Reference and geometry

The reference is the spring/summer 1942 KV-1 split-link pattern. The British
assessment describes alternating links with and without a guide horn. The
preserved KV-1 at Aberdeen gives a 700 mm width and about 155 mm pin pitch for
this pattern. The brief specifies a nominal 160 mm pitch and 86–90 links.
The model uses broad cast plates, interleaving pin knuckles, a single central
horn on the full casting and a centre joint with a low bump on the split
casting. The common Soviet atlas supplies the wear, holes and recess shading.
[British assessment summary](https://www.tankarchives.com/2023/02/voroshilov-abroad.html),
[AMPS reference and measurements](https://www.amps-armor.org/SiteReviews/ShowReview.aspx?id=15005).

- 90 plates per side, 45 of each casting. The left and right rest loops are
  1,507.2 and 1,507.4 cm, with pitches of 16.75 cm on both sides when rounded.
  The pitch is about 4.7% above the brief's nominal pitch. The plates retain
  the old belt's 68.8 cm width, centres at −132.5 and +132.2 cm, and 4.4 cm
  thickness between the running face and the highest grouser.
- The front idler is axle 1 (39.2 cm). Axles 2–7 are 31.6 cm road wheels. The
  rear drive position is axle 8 (40.0 cm). The old rear wheel is a smooth
  solid mesh, so its measured rim sets the track radius. Return rollers
  11, 10 and 9 are 20.2 cm. Both belt slots are mapped by triangle side and
  bone. Slot 1 is geometric left although it is named `M_RightTrack`, and
  slot 2 is geometric right although it is named `M_LeftTrack`.
- Increased sag from the draft's 4.0 to 5.2 cm per reference span after
  comparing the side and textured old belt views. The new upper run still
  hangs less than the old one. The bottom is about 0.6 cm lower than the old
  belt. Mean contour error is 2.2 cm on each side, with 90% under 6.2 cm
  and a 10.5 cm maximum at the forward upper span.
- Kept the draft 16.0 cm compression and 9.8 cm droop. Hull and mudguard
  geometry are absent from this running-gear export, so roof clearance at
  full travel needs the gallery/course check. The real guide horn runs
  between wheel rims. Here the legacy wheel faces are solid. The 2.5 cm
  horn keeps the central silhouette and the checker reports 2.4–2.5 cm
  penetration. The split casting's 0.65 cm bump clears the warning
  threshold. No `accept` rules were used.

## Build and verification

`make_link.py` generates `link.json` (78 triangles) and `link_plain.json`
(96). For each side, use the full casting on odd-numbered bones
(`T_L1`, `T_R1`, and so on) and the split casting on even-numbered bones
at LOD 0. The number of links closes the alternation at the loop seam.
This is 15,660 track triangles per vehicle with the alternating sequence.

All three guide commands ran successfully. The stock checker returned 0
with the horn warning. It also returned 0 when run against the split JSON
using an in-memory filename substitution. Both meshes have nondegenerate
UV triangles. Reviewed all three stock renders plus the
[old and new comparison](../../../../../Saved/TrackFleet/codex/KV1/old-and-new.png)
and [alternating idler close-up](../../../../../Saved/TrackFleet/codex/KV1/alternating-links.png).
The close-up shows the join coverage and the difference between the horn
and the split casting. `preview_compare.py` in the task folder regenerates
both comparisons using the stock renderer.

The KV1 `alternate_link` field identifies the split casting for hand-off
and the local preview. The current `build_gear.py` reads only `link.json`
and repeats it on every LOD 0 bone. Its normal output therefore has a horn
on all 90 plates per side until it supports alternating shapes. Stock
`picture.py` has the same single-shape limit, its side view uses generic
pitch rectangles, and `check_gear.py` reports a single-shape triangle total.
Section 4 cites alternating tracks but sections 2 and 7 give no way to
describe or validate them. The old geometry export also stores UVs per
triangle corner, which matters when recreating the old textured belt.

## Blueprint materials and clearance

All 40 Blueprints below use `MI_T34_Tracks` on both track slots in
`inventory.json`. All 40 also appear in `users_by_scale.json` and have
the same root `TrackMesh` component and `AnimBp_KV-1_Tracks_C` recorded
with no component physics asset override. The mesh default agrees.
The five standing samples in `old_g.txt` confirm the material for
T-28, KV3, KV-5, IS6 and IS-3 Flame. The other 35 have inventory evidence.
Section 5 would benefit from this distinction because the gallery logs
one representative per scale for this mesh. Use `T_Rus_Tracks_Wheels`
and keep `track_material` empty so all vehicles retain their supplied
material. The simplified LODs use the same atlas with one link per 0.10 V.

Class names below omit the common `Rus_Vehicle_` prefix.

| Scale | Blueprints | Gallery check |
| --- | --- | --- |
| 0.9 | `T-28`, `T-28Flame`, `T-28_Forge_Domna`, `T-28_Forge_Cheshuya`, `T-28_Harvest_ColdStore`, `T-28_Harvest_ThreeSisters` | Check the T-28 fenders and any hull-specific coverage of the shared KV track. |
| 1.0 | `KV3`, `IS-1`, `IS-2`, `KV-2`, `KV-1E`, `KV_IS`, `ISU130`, `ISU152`, `KV-1Arc`, `KV-1_L11`, `IS-1_Soviet`, `IS-2_Soviet`, `IS-1_Harvest`, `IS-2_Harvest`, `KV-1E_Soviet`, `KV-2_Harvest`, `KV-1E_Harvest`, `KV-1Arc_Soviet`, `KV-1_L11_Garden`, `KV-1E_Transport`, `KV-1_L11_Soviet`, `KV-1_L11_Homestead`, `KV-2_Kletka_Soviet`, `KV-2_Kuvalda_Soviet`, `KV1_L11_Soviet_Siege` | Compare the baseline KV-1 L11 and the different hull profiles on KV-1E, KV-1Arc, KV-2, KV3, KV-IS, IS-1/2 and ISU. |
| 1.1 | `KV-5`, `KV-5_Forge`, `KV-5_Harvest` | Check guard clearance at compression on the KV-5 hull. |
| 1.2 | `IS6`, `IS-3`, `IS6_Green`, `IS-3_Soviet`, `IS-3_Harvest` | Check IS-3 and IS6 guard overlap on uneven ground. |
| 1.4 | `IS-3_Flame` | Verify fit and travel at the largest scale and inspect the front idler under its fender. |

Once the builder reads both castings, check the moving loop close up at
the end wheels, the LOD transition, and upper-run clearance under the
guards at full travel. Scale and hull fit still need verification in
Unreal.
