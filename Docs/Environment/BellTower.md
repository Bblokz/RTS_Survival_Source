# Bell tower (ABellTower)

A landmark tower that is shot to pieces but never destroyed, and rings its bells every few minutes in time with the
peal recording. First user: `BP_DOM_ClockTower` (SK_Domruine, design C "Gespaltener Chorturm", 2026-12-09).

- C++: `Source/RTS_Survival/Environment/BellTower/BellTower.h/.cpp`, a child of `ADestructableEnvActor`.
- Blueprint and meshes: `/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/ClockTower/`.
- Mesh generator (Blender 5): `BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/gen_dom_clocktower.py`.
- Unreal import and Blueprint: `Source/Tools/SkirmishMaps/clocktower/dom_clocktower_build.py`.
- Play test: `clocktower/ct_play_test.py`, run in a throwaway editor (`ct_editor_server.py` + `ct_cmd.py`).

## Health: holes, falling pieces, no death

- `TakeDamage` takes the damage off `Health`, but never below `MaxHealth * HealthFloorShare` (default 25 %).
- The hit goes to the hole component(s) with the true health before and after, so every hit cuts a hole.
  The hole budget grows with the health lost and stops growing at the floor.
- `OnUnitDies` is overridden and does nothing, so a crush or a scripted kill cannot remove the tower either.
- `DamageStages`: when health first reaches a stage's `HealthShare`, every primitive with the stage's
  `ComponentTag` drops.
  - A falling piece detaches, simulates physics and collides with WorldStatic only (it lands on the ground).
  - After `DropSettings.SettleSeconds` it freezes and stops colliding.
  - A piece that ends more than `MaxDriftCm` away from the tower is hidden.
- A drop piece needs simple collision (a UCX hull), and its component should have `bAlwaysCreatePhysicsState` set.
  Without the hull it is hidden and an error is reported.

## Bells

- **Schedule:** the first peal comes after `RingSettings.FirstRingDelayMin..Max`, then one every
  `RingIntervalMin..Max` (defaults 45–90 s, then 180–300 s). `RingNow()` rings at once.
- **Swing:** each entry in `Bells` names a component whose pivot is the axle; it swings about its local X.
  - Swing angle = amplitude × envelope × cos(2π (t − FirstStrikeSeconds) / SwingPeriodSeconds).
  - So the bell is at the end of its swing on each of its strikes: every half period from its first strike.
- **Envelope:**
  - It grows from rest over `PreRollSeconds` before the sound starts.
  - It is full until `LastStrikeSeconds`.
  - It dies away over `RingOutSeconds`.
- **Sync with the sound:** the peal plays on an audio component owned by the tower. Its playback percent resets the
  ring clock, so game-speed changes cannot drift the swing off the strikes.
- **Extras:**
  - Each strike may puff dust (`StrikeDust`, optional).
  - Crow roosts within `CrowScatterRadius` take off.
  - Each `ClockHands` entry jumps `DegreesPerRing` about its local Y: the stuck clock creeps on.

`Church_Bells` (27 s), as measured on 2026-12-09:
- an onset every ~0.84 s from 0.06 s;
- the pattern repeats every 3.35 s;
- full strikes until ~21.3 s, then a ring-out.

`BP_DOM_ClockTower` uses two bells. Each strikes at both ends of a 3.35 s swing; BellM is a quarter period behind
BellL. Which pitch belongs to which bell is not modelled.

## BP_DOM_ClockTower

Components, all children of DefaultSceneRoot:
- **Shell:** the walls. It has the ruin-kit collision and takes holes through `WallHoleDamage`.
- **Interior:** floors, clockwork, the bell cage, shores, rubble, candles and the fallen dial. No collision.
- **Bells:** BellL and BellM.
- **Dials and hands:** DialE and DialW, with HourE/W and MinuteE/W as children of their dial.
- **Drop pieces:**
  - stage 1 at 75 %: DropCornerNW and DropCross;
  - stage 2 at 50 %: DropCornerNE and DropSpire;
  - stage 3 at 25 %: DropBlockW and DialE, whose hands fall with it.
- **Navigation:** three null-area boxes, symmetric north–south: the tower with its buttresses, and the two shores.
- **Lights:** two candle point lights.

Frame: X north, Y east. The open (sheared) face is south, toward the game camera. The tower is about 10 m square with
walls 34 m high, and the cross reaches 38.6 m.
