# MS-1 running gear

The four return rollers and the compact chassis fit the 1930 T-18 reference. The link models the later cast eagle's-claw shoe as a wide, clipped plate with a swept cast-in grouser, interleaved hinge lands and a single inside drive ridge. The manuals give 300 mm width and 51 shoes nominally, with 49–53 used in practice. The 14.95 cm pitch comes from the exported 762.5 cm loop and the nominal count. Treat it and the exact claw profile as modeling estimates. [Svirin's chassis drawings and track notes](https://izkorobka.ru/wp-content/uploads/2015/05/Svirin_Mihail_Pervye_sovetskie_tanki_Litmir.net_bid242037_original_73594.pdf#page=41), [Tank Archives development history](https://www.tankarchives.com/2020/04/t-18-mass-produced-answer-to-chamberlain.html), [period dimension summary](https://armor.photos/Tanks/BeforeWWII/MS1/).

## Fit and finish

- Each side has a split front idler, seven sprung road wheels, a rear drive wheel and four fixed return rollers. Both end wheels follow their exported working rims. The rear wheel export has a solid, simplified rim through the drive-ridge lane. The facts put slot 0 on the left and slot 2 on the right, despite the slot names.
- The new 30.2 cm tread sits on the old belt centerline. The lower run is 3.2 cm higher at rest and the visible top run hugs the rollers. On both sides the old-belt points outside the new track average 1.8 cm, with 90% within 4.0 cm. Travel is 7 cm up and 5 cm down for the 12.2 cm road wheels.
- 51 links per side at 14.95 cm pitch, 4.0 cm plate-to-grouser thickness, 90 triangles per link and 9,180 triangles per vehicle for the tracks. The near UVs use plain steel on the plate and a polished atlas strip on the claw. The distant UVs use a single repeat from the two track bands.
- No rules waived. The checker reports 2.0 cm nominal overlap of the shortened central ridge with the solid road wheels, return rollers and rear drive wheel. The split front idler clears it. The ridge remains centered to preserve the cast shoe silhouette. Inspect the rear wrap and the inner edge under suspension movement in the gallery.

## Blueprint and material audit

Both users have a unit-scale `TrackMesh`. Use `T_Rus_Tracks_Wheels` with an empty `track_material`. The two track slots default to `MI_T34_Tracks`.

| Blueprint | Track material evidence | QA |
|---|---|---|
| `Rus_Vehicle_MS1` | `MI_T34_Tracks` on both belts in `old_g.txt`. | Check stance and full compression under the mudguards. |
| `Rus_Vehicle_MS1_Soviet` | Inherits `Rus_Vehicle_MS1`. Its listed override is `MI_MS1_Soviet` on wheel slot 1. The track slots inherit the base setup. | Check that the Soviet wheel appearance is present and the belts use the Russian sheet. |

Audit inputs were `inventory.json`, `users_by_scale.json`, `materials.json`, the mesh facts and archived standing logs in `Saved/TrackFleet`.
