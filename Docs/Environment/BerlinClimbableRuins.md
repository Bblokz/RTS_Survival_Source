# Climbable Berlin ruins (C1-C6)

Larger versions of six ruins of the Berlin kit with upper floors that only infantry reaches, over 1.8 m wide stairs or a fallen
floor slab. Soldiers take cover up there and fall to their deaths when the ruin comes down.

| Blueprint (`RuinKit/Blueprints/`) | Takes the place of | Floors | Way up |
|---|---|---|---|
| `BP_BerlinRuin_C1_ClimbStreet_A` | `B2_Facade2St_A` | 1 | stairs |
| `BP_BerlinRuin_C2_ClimbStreet_B` | `B2_Facade2St_B` | 1 + 2 | stairs, stairs |
| `BP_BerlinRuin_C3_ClimbGateway` | `B3_Facade4St` | 1 + 2 | stairs, stairs |
| `BP_BerlinRuin_C4_ClimbFirewall` | `B4_Firewall` | 1 + 2 | fallen slab, stairs |
| `BP_BerlinRuin_C5_ClimbCorner` | `B5_CornerL` | 1 + 2 | stairs, stairs |
| `BP_BerlinRuin_C6_ClimbHalfHouse` | `E7_HalfHouse_A` / `_B` | 1 + 2 | fallen slab, stairs |

Pivot, street front (+X) and front line are those of the original, so replacing the actor keeps the street line. The new part (return
walls, floors, stairs) lies behind the front, about 5.5 m deep, and needs free, fairly flat ground there.

## Placing them

1. Select the old ruin, right click, Replace Selected Actors With, the new Blueprint.
2. **Build > Build Paths.** The stairs and floors are part of the baked infantry navmesh: without it nobody walks up.
3. Do not scale below 1.0.
4. Look for loose cover (`BER_Cover_*`) and rubble beside and behind it. They can cut the ground under the stairs off from the yard,
   and a man who steps past the foot of the stairs is then trapped: at `0135` on the central road `BER_Cover_064` does that. The swap tool
   checks the way up from behind the ruin and from its ground floor too.
5. Try the way up at the angle it stands: `C2` loses its second floor at about 1 in 15 angles (the 19 cm cells of the navmesh), the
   others at none of 48. Turn it a few degrees then.

For many at once `Tools/BerlinMap/ruinkit/run_climbable_swap_apply.sh <sp|coop> <trial|real>` swaps the list in
`climbable_swap_apply.py`, on `Ger_Berlin` and `Coop_Berlin` alike, builds the paths and saves only when every floor and cover point can be
reached and lanes, sound links and the co-op gate are as before. It takes two stages: a commandlet can place actors but does not put them
into the navigation, an editor without graphics is the other way round. Then `run_climbable_map_play.sh </Game map> <name>` sends a squad up
every one of them in the running game and brings them all down; `climbable_angle_test.py` tries all six at 24 angles.

## On the maps

Fourteen ruins, the same on both maps, label `RUIN_<piece>_<number>` with the number of the ruin they replaced:

| Where | Ruins |
|---|---|
| Central road | `C3_ClimbGateway_0140`, `C1_ClimbStreet_A_0136` |
| North road, on both sides | `C1_ClimbStreet_A_0277`, `C5_ClimbCorner_0677` |
| Near the start, and between the roads | `C2_ClimbStreet_B_0262`, `C6_ClimbHalfHouse_0548`, `C5_ClimbCorner_0631` |
| South road | `C2_ClimbStreet_B_0199`, `C6_ClimbHalfHouse_0389`, `C6_ClimbHalfHouse_0502`, `C6_ClimbHalfHouse_0434` |
| Western end | `C4_ClimbFirewall_0258`, `C5_ClimbCorner_0457`, `C1_ClimbStreet_A_0308` |

## Parts

- **Walls:** an ordinary piece of the kit (holes, tank breach, falling sections, brown ground smoke). Only its nav boxes differ: they
  end under the first floor and hug the wall, so that soldiers get to the stairs.
- **Floors and stairs:** one mesh per piece that falls (`SM_BerlinClimb_*`, component tag `ClimbableRuinFloor`), without collision.
- **Walk surfaces:** `URuinWalkMeshComponent` per floor and flight: a smooth, never drawn surface with guards along every brink (1.7 m beside stairs, 2.6 m around floors). Along a
  stairwell the guard stands on the floor itself, or it would catch the heads of those who climb. Only
  the infantry navmesh is made on it (`GetNavigationData` filters by agent radius), shells and vehicles do not know it.
- **`UClimbableRuinComponent`:** publishes the cover upstairs, keeps light and medium vehicles off the ground inside
  (`UNavAreaMeta_ClimbableRuinInterior`), and brings floors down.

## Squads upstairs

- **Paths:** an order to or from a floor gives every soldier a path of his own (`GeneratePaths_AssignOwnPaths`). In the open the squad
  shares one path and moves its copies sideways; on 1.8 m wide stairs those copies end beside the stairs, or on the floor below.
- **Held up on the stairs, or stopped on the wrong floor:** he walks on after a second, six times at most per order
  (`TryWalkOnToOrderedFloor`).
- **Nobody stays on the steps:** free places on a floor come before the steps beside it (`FSquadMovePlanner::ChoosePlaceOnFloor`), and
  cover the finder sees along a flight is not handed out (`GetIsOnSteps`). A man there blocks the way of all others.
- **The order lasts until every man is up:** a man who has arrived can report again, often right after he ducks to reload (which call
  sends it is not known). It ended the move for a mate still on the stairs. `FSquadMoveReport` counts each man once, for moves only.
- **Beside or under the stairs:** a soldier nobody sees moves in half-second steps and can step past the foot of the stairs. He then
  pushes against them from below. Who comes no nearer to a path point on another floor for 2 s gets a new path (`TryLeaveSpotUnderPath`).
- **Held up twice at the same spot:** he is put a metre further along his path (`StepAlongPath`). A soldier is 42 cm wide, the infantry
  navmesh reckons with 35, so on a turned ruin an edge can hold him.
- **Cover:** who stands on a floor picks no cover on another one by himself, and nobody in the street runs up for cover
  (`UClimbableRuinSubsystem::GetIsOnOtherFloor`). An order always can.
- **Clicks:** a right click upstairs keeps the squad on the clicked floor, in the preview too. The engine's navmesh search takes the
  nearest place seen from above, so a click beside a wall used to find the street below: every click now goes through
  `TryGetPlaceOnFloor` first. Vehicles in the selection go to the street under the click (`GetStreetLevel`). Orders of a co-op guest keep
  their height (`RTSPlacementValidator::GroundOrRuinFloor`).
- **Arriving:** distances to cover are measured from above, so `SquadUnitCoverFloor.cpp` adds the floor to every arrival check; else a
  man in the yard counts as arrived at the cover over his head. The last steps of a stairs lie beside the floor they lead to, with a railing
  between: `GetIsBehindRailing`. That one must not restart the clock of `NoteNearGoal`: off screen a man steps over his goal back and
  forth, upstairs also over the last steps of the stairs, and then never arrived. The step into cover starts up to 1.8 m beside the point; where the floor
  ends before that, he takes the pose on the point itself (`GetHasRoomForCoverEnterClip`).
- **Rifles do not wear these ruins down, unlike the pieces they replace:** damage reduction 100 (rifles do 88) instead of 10, and 1.5
  instead of 5 cm hole radius per square root of damage for hits without a shell.
- **Shots from a floor pass the shooter's own ruin** (`FindRuinShotFrom`, used at launch in `Projectile.cpp`). A Panzerfaust makes holes of
  44 cm radius, and the squad upstairs used to shoot its own floor down within minutes.
- **Known limit:** a squad in the yard, behind the ruin, still fires its Panzerfausts at enemies in the street through the ruin, as with
  every other ruin. The floors held for about 30 such hits; after 80, in eight minutes, one of C5 came down with the squad's own men on
  it. Tank guns are faster: C4 lost its floors after 34 rockets and 11 hits of a Tiger's 88.
- **Who shoots at a ruin** is in the log: `RTS_WALL_HOLES hit ... by= of= direction=`.

## When floors fall

- more than `MaxLostSupport` (22 %) of the wall that holds a floor is gone, through shells or a tank;
- a heavy tank drives into the lower stairs;
- the ruin dies, or its actor is destroyed.

A floor takes along the stairs and floors that rest on it (`FallsWith`), 0.18 s apart. The cover is withdrawn, the way up is closed on
the navmesh, the meshes drop with the look of `DA_BerlinWallFall`, and everyone standing higher than `DeadlyHeight` (150 cm) dies through
`ASquadUnit::FallToDeath`. The host decides about deaths; guests see them.

## Rebuilding

0. Cover on a broken wall top needs a top between 0.78 m and about 1.5 m (`cover_of`, lower on higher floors): a soldier fires from 1.6 m
   and has to reach the street 15 m away over it.
0. Landings need 1.4 m, and floor edges beside a flight end 5 cm behind its railing (`behind_railing`): a man slid along the railing and
   caught his head on the floor above.
0. Piers under the second floor stand on the first floor where it lies below them, else on the ground (`pier_foot`).
1. `Model/Climbable/generate_climbable.py` in Blender 5: meshes and `climbable.json` (wall path, nav boxes, zones, cover points).
2. `Tools/BerlinMap/ruinkit/run_climbable_ruin_build.sh`: import and Blueprints. It only reads the kit's shared material and fall look.
3. `Tools/WallChunks/Breach/climbable_ruin_map.py` (test level `Maps/UnitTests/UT_ClimbableRuins`, git-ignored) and
   `climbable_ruin_test.py`: orders by click, five times up and down, a firefight from the top floor, then tank, shells or death.
   `CLIMB_PICTURES=1` takes pictures instead (needs the graphics card).
