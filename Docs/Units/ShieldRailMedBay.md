# Shield rail base: med bay "Folding hood"

Built 2026-12-26. A bay on the plate of the rail HQ (menu, price and place: [ShieldRailHQ](ShieldRailHQ.md)). For either player of *Shield (Rails)*.
**(u)** marks a number nobody has reviewed. They are in `UShieldRailMedBaySettings` (Project Settings).

## What it does

| Step | What happens |
|---|---|
| 1 | A hurt squad is ordered in with a right click. A squad that stands still within 16 m (u), out of combat and with a soldier below 90% health (u), goes in by itself |
| 2 | Every soldier has a place of his own under the hood (12 places; no Soviet squad is larger) |
| 3 | The canvas hood folds down in about 4 s. Lamps, stove, smoke and medics work |
| 4 | Every living soldier gets 12 health per second (u) |
| 5 | All whole: the hood opens, and the squad walks back to where it came from when that was within 25 m, else to the side of the bay. A squad that waited beside the bay walks out in front of it |

- One squad at a time. Others that were ordered in wait beside the bay and follow by themselves.
- Squads with a team weapon are healed beside the bay, with the hood open.
- **Lost soldiers do not come back.** The project has a rule for that only at a German reinforcement point, for a price; the Soviet HQ has none.
- A squad that was ordered away is not called again until it has been 20 m away, or is ordered in.

## Nobody can get stuck

The soldiers are not cargo. They stand free on ordinary places, so any order walks them out. The bay looks at the number of the squad's last order
(`GetCurrentCommandExecutionSerial`); when that is not its own any more, the hood springs open within a second.

| Interruption | Result |
|---|---|
| Another order, at any moment | Hood opens fast, the order is carried out, the healing stops |
| Stop order | The same on the way in; under the hood it changes nothing |
| Some soldiers die | The others are healed |
| All die | Hood opens |
| Another unit stands under the hood or walks in | Hood stays open or springs open; the healing goes on. An empty bay that somebody stands in calls the next squad after 8 s |
| Bay destroyed or sold, HQ destroyed | Squad is let go; a destroyed bay leaves a wreck without collision |

While it is healed a squad does not look for cover and does not chase. Both are given back in every case (`FShieldRailMedPatient::Free`).

Soldiers never take cover in the bay by themselves: it has the actor tag `NoCover`. Without it healed squads stayed inside and blocked it.

The hood only comes down when it misses every soldier where he really stands (`ShieldRailMedHood::GetIsClear`); soldiers stop up to 75 cm before their place.

## Code

`Source/RTS_Survival/Buildings/ShieldRail/MedBay/`

| Class | Task |
|---|---|
| `FShieldRailMedCycle` | The steps as plain data; no world, unit tests |
| `ShieldRailMedHood` | The shape of the hood at every angle, and whether it goes through a man |
| `ShieldRailMedPlaces` | Where soldiers stand |
| `FShieldRailMedPatient` | One squad that was sent somewhere |
| `FShieldRailMedRig` | Ribs, bow, canvas, ropes, lamps, smoke, and the areas that keep soldiers out of the canvas |
| `UShieldRailMedBayComponent` | Ties it together; on the Blueprint `Rus_Bxp_RailMedBay` |

- The numbers of the hood stand in `ShieldRailMedHood` and in `_AssetSource/ShieldRail/MedBay/build_medbay.py`. **Change both together.**
- The canvas is a procedural mesh with the same formula as the model, so the pleats are right at every angle. It is only rebuilt while the hood moves.
- In a networked match only the host heals. On the other computers the hood stays open; not tested.

## Tests

- `RTS.ShieldRail.MedBay.*`: `Source/Tools/ShieldRail/run_shield_rail_tests.ps1 -Configuration DebugGame`
- In the game: `Source/Tools/ShieldRail/run_shield_rail_medbay_test.ps1` (`-First N -One` for one scenario, `-Shots` for pictures on the graphics card).

## Look (2026-12-29)

Materials, edge data and how to rebuild: see *Look* in [ShieldRailMagazine](ShieldRailMagazine.md). Here:

- `MI_RailMed_Canvas`, `_Linen`, `_LinenLit`, `_Wool`, `_Blanket`, `_White`, `_Red`, `_Burnt` are cloth: weave and folds, no steel, no worn edges.
  `_Linen` and `_LinenLit` differ only in `Glow`, because the hood swaps them at run time.
- `_Glow`, `_GlowLow`, `_Warm`, `_WarmOff` keep the old plain branch.
