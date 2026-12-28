# GAZ-MM

The GAZ-AA/MM family used front steering and a driven rear axle with dual tyres (4×2).
The GAZ-AA manual shows front steering knuckles and stops. The GAZ-MM retained this layout
with a revised steering mechanism. The 3.34 m wheelbase and 7.5 m turning radius suggest
about 27° at the inside front wheel using the manual's inside-wheel convention.
The exact stop angle for the 72-K truck is unverified.
[Zasov, 1943](https://djvu.online/file/D3VO5wsYtTdAm) · [GAZ-AA/MM chassis history](https://modelist-konstruktor.com/avtosalon/gaz-aa-gaz-mm) · [GAZ-MM dimensions](https://military.wikireading.ru/avd5HWwPDs)

The fleet export lists both GAZMM72K and GAZMM72K_Forge at scale 1.0.
Rear W_L2/W_R2 are Road at X −139 cm. Front W_L1/W_R1 are Steered at X +205 cm.
The exported bone centres match the draft. All four tread radii round to 42.00 cm
and all four treads reach Z 0.00 cm. The front arch starts at |Y| 50 cm.

Set ±27° (0.4712388980 rad), +6 cm compression and −12 cm droop, with Puma tuning.
The old clips use ±30° on the move and ±45° stationary. At +8 cm the front fender
enters the swept tyre envelope by about 1.7 cm. At +6 cm the finer sweep samples
about 0.2 cm of clearance at the front fender on both body variants.

## Hand-back

- Both bodies pass all eight wheel checks without exceptions. The fixed front axle ends
  account for 5.2 cm of reported overlap versus 7.5 cm in the old clips. The fixed
  rear axle ends account for the existing 10.0 cm at rest and over travel.
- Reviewed side and top plots for both bodies. The Forge skirt covers the rear tyre in
  side projection. The rear tyre sweep remains inside the skirt in plan view.
- In game, compress a front wheel during tight turns in both directions. Check the
  Forge rear skirts over a diagonal bump and the gun mount while the truck rocks.
  The checker covers the exported static hulls. The separate gun needs in-game QA.
