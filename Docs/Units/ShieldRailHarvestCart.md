# Shield rail base: bucket wheel cart

The owner picked design 2 of six sketches (`Saved/Concepts/ShieldRailHarvester/`) on 2026-12-28. A rail cart that digs radixite itself:
jacks out, boom round to the ore, the bucket wheel cuts, a belt fills the hopper.

## Try it

Play as Shield (Rails). "Bucket Wheel Cart" is in the menu of the HQ, tab Rail.

1. The track needs radixite beside it: 4.4 to about 9 m from the middle of the track. Without any the menu refuses and nothing is paid.
2. The cart drives to the place with the most ore, digs until its hopper is full and brings the load to a crane yard with room, else to the HQ.
3. An order moves it. At a place with ore it digs there until that is gone, then it finds other ore itself. At a place without ore it stays parked.
4. When another car or the armoured train has to pass, it folds in, lets that one by and goes on.

## Reach while track is laid

"Track" in the Barriers tab marks the ground where the cart can dig.

- Orange stripes with a border: a cart digs here. Before the first click it shows the track there is, up to 60 m from the mouse; after
  that only the new track, as it will be when it is built, so that you see what it adds.
- Yellow ring: radixite that a cart gets to. The mark lies on the ground under the fog of war, so it gives no hidden ore away.
- It is no even band. A cart stops only every 9 m or so, never within 7 m of a junction or a dead end, and never on a passing track or siding.
  On a track under 14 m no cart can stop: nothing is marked and the panel says "No room to stop here".
- Where the track is refused, only the reach of the track there is shows.

`ShieldRailWheelReach` works it out with the places of the traffic and the limits of the arm, without actors. `AShieldRailWheelReachDecal`
draws it: one decal for at most 32 places and 16 fields, the nearest first. Its material `M_RailWheel_Reach` has the colours and widths as
parameters; `Source/Tools/ShieldRail/build_wheel_reach_material.py` builds it. The shape is in both `GetDistance` and the material: change both.

## Rules

| What | Value (none reviewed by the owner) |
|---|---|
| Price | 200 radixite + 150 metal, two at most |
| Speed | 10 m/s |
| Hopper | 1800 radixite, two loads of a T-34 harvester; no metal |
| Digging | 120 radixite per second while the wheel is in the ore |
| Gun | The small autocannon of the drop-off cart, on the roof of the machine house |
| Shot cart | Its load falls as packs |
| Who has it | The player. The Soviet AI does not build it |

Settings: `ShieldRailHarvestCartSettings`.

## Against a T-34 harvester

The owner (2026-12-29): with its digging speed and capacity it has to pay off against the regular harvester, as the track costs extra. Measured in a match,
one of each at the same ore, 36 m from the crane yard and 39 m from the HQ, everything spent at once, radixite per minute:

| | T-34 harvester | Cart, first numbers | Cart now |
|---|---|---|---|
| With a crane yard | 880 | 485 | 1968 |
| Without | 690 | - | 1662 |

- **Price:** the cart with 100 m of hand-laid track is 238 radixite + 225 metal. A harvester carries half as much metal as radixite, so count metal
  double: 688 against 400, or 1.7 harvesters. It earns 2.2 to 2.4 harvesters.
- **Large crystals:** a harvester cuts 450 instead of 300 per stroke there: about 1050 per minute (calculated). The cart still earns 1.9 of them.
- **Farther away** the cart gains, as it drives faster and carries twice as much (calculated: 2.4 harvesters at 100 m).
- It empties the ore in its reach faster too. More track brings new ore in reach.
- Measure again after a change of numbers: `run_shield_rail_harvest_cart_test.ps1 -Parts income-cart` and `-Parts income-harvester` (faster than real time;
  `-WheelIncomeNoYard` on the game leaves out the crane yard).

## Code

`Buildings/ShieldRail/HarvestCart/`.

| Part | Work |
|---|---|
| `FShieldRailWheelArm`, `ShieldRailWheelRules` | Movement and choice of ore without actors; unit tests. Sizes: `ShieldRailWheelLayout`, the same as in `parts.py` of the model |
| `AShieldRailWheelStation` | The moving meshes, the ore on the belt, the digging. A cart station, so yards and the HQ empty it like a drop-off cart |
| `UShieldRailCartComponent` | Drives both kinds of cart; `ThinkAtDig`, `LeaveDig` and `FindDigStop` are for this one |
| `UShieldRailTrafficComponent::GetIsHoldingUpOthers` | Tells the cart to fold in |

The menu entry `BTX_RusRailWheelCart` has the fixed number 150.
Harvesters never come to it: its store is never active.
While the arm is out the car counts as busy: others wait up to 60 s for it. Folded in, they ask it to go aside and wait anew
(`SetIsBusy` restarts their wait; without that they drove straight through, as folding in takes longer than the normal 5 s).
When the only free track is behind the waiting car, the folded cart drives off (`LetGoAside`), so that the other one can back into a siding,
and returns to its ore afterwards.

Measured in the test match: a full hopper (1800) after 24 s with one change of field, at the crane yard and emptied 26 s later, digging again 14 s after that.
The HQ stores 1000: there the cart stays in the hall up to 16 s while room comes free, unless another car waits for it (`ThinkAtHQ`).

Tests: `RTS.ShieldRail.HarvestCart.*`, and two games with `Source/Tools/ShieldRail/run_shield_rail_harvest_cart_test.ps1`
(`-Parts digging`: dig, deliver, return; `-Parts traffic`: give way, orders, loss). `-Parts reach` lays track by hand with ore beside it and checks that a cart can dig what was
marked; with `-Shot <file.png>` it takes a picture (graphics card).
Tested with a crane car only: giving way to the armoured train uses the same folding in, but no match had both. The enemy AI does not use the cart,
and a co-op guest does not see the machine move.

## Model

`_AssetSource/ShieldRailHarvestCart/`: `build.py` (Blender: parts, procedural metal paints, bake to 4K colour, normal and roughness/metal maps),
`belt.py`, `tiles.py`, then `ue_run.sh import`. `export.py` writes the FBX files again without a new bake.
The material `M_RailWheel` is its own: the shared masters are not touched. Team colour comes through primitive data 4 to 7, the belt moves with 8 and 9.
Pictures: `job_pictures.sh` through `Source/Tools/ParisMap/run_locked.py gpu` (white light, reflections as in the game). Menu tile: shot `tile`, then `tile.py`, then
`ue_run.sh add_rows`.
The cabin glass `M_RailWheel_Glass` is put on the house by `ue_run.sh glass`: run that again after every import.
