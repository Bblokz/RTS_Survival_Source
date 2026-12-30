# Ger_Velbert, "Three lies in a row": what is left for you

State of 29 December 2026. Map: `/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert`. The rules are in [VelbertMission.md](VelbertMission.md),
checkpoints and console commands in [VelbertTesting.md](VelbertTesting.md). Nobody has played the mission by hand yet.

## Play this

Type `Velbert Go <checkpoint>` in the console to start further on.

1. **Whole mission, lie kept.** From `Start` to the column that leaves in the east. Is 1500 Radixite, 800 metal and 400 vehicle parts at the start too much or too little?
2. **Whole mission, lie broken.** `Velbert Go Hold` gives only the last six minutes. A scripted player won this way with three units left. Is it too hard?
3. **First spotter plane** (`FirstPlane`). Switch the blackout on in the tactical map. The workshop goes dark and training stops until the light is back.
4. **First lie** (`Lie1`, `Lie1Salvo`). The target ring, the countdown and the tactical map have to agree.
5. **Ravines.** Move a squad and a tank through the shade below the first hill. Can you see them at 720p?
6. **Hill edges, ramps and the six holes in the roads.** Drive a King Tiger over the ramps and past the holes. Turn the camera so that you see the cliffs from behind.
7. **Broken bridge** (`Bridge`). Pay for it on the tactical map.
8. **Purple Death** (`Lie1Basket`). Light the basket, let the salvo tear the canister and pull your squad out. It hisses for ten seconds before it grows. Is that enough?
9. **The column** (`ColumnSoon`). You get 60 seconds of warning; a King Tiger can need 72 to leave the road. Then attack the column once on purpose: the lie has to break.
10. **A mill falls** (`HoldLastMinute`). Does the dust hide your units?
11. **Sounds near the fires, wrecks and lamps.** Loud enough, and not in the way?
12. **Trucks at the headquarters, in any mission.** The cranes of the mobile buildings no longer push units. Look at a truck that is delivered beside them.
13. **Dust behind tanks.** Drive a tank over grass, a road, a ravine and a bridge. The map got its surface map last, and nobody has seen the dust with it yet.

## Decide this

| Question | What stands there now |
|---|---|
| Names and histories of Lene Kotthaus (workshop) and "Magpie" (the enemy's spotter) | proposals |
| Opening text on forced labour | A reviewer proposes: "The decoy was built to draw bombers away from the gun works in Essen. People there were forced to make weapons." He would drop "we built it" and the two years, which nobody could confirm. |
| Portraits `GermanMechanic` and `SovietSpotter` | stand-ins |
| Voices | 155 lines without a recording. The Russian lines need a native speaker first. |
| Start resources 1500 / 800 / 400 | proposal; was 600 / 200 / 100 |
| Warning before the column: 60 s | 75 s would let every King Tiger get away |
| A strike within 25 m of the column's road breaks the lie for 60 s; 15 s of grace after a clue | proposal |
| Fire does double damage to the growth; units are hurt for 2.5 s after they leave it | shared with the other Purple Death maps |
| Harvesters get no warning of their own near the growth | infantry does |
| Place in the campaign menu | none yet |
| Two wishes of the last reviewer | overhanging slabs or a fence on the rim of the hills; two low banks or hedges beside the forward base |

## Known and left alone

- The road meets the first north bridge 4.4 m beside the middle of the deck. The reviewer wanted it moved; I left it.
- The metal field lies 119 m from the headquarters, so harvesters have a long way.
- In one test game two units jumped 8 m for a moment. The cause is unknown.
- Every road can be driven (0 of 86 pieces closed). One place is narrow, 3.1 m: the north-west edge of the map, where the ammunition trucks come in.
- The headquarters marker stands on the rim of the minimap; clicks on the last 29 m in the east and west do not land.
- The mission has no saved games, like the other missions.
- The Breakthrough headquarters' crane hooks come within 1.6 m of the ground (2.5 m allowed). That is an older fault.
- The stress run for all mobile buildings (`NomadicBxp`) has not been done since the crane change. It exists only in the packaged test program
  `RTS_SurvivalShippingMapTests`, not in the editor.
- The packaged game has not been tried. The map is on the packaging list.
- The first explosion of a game can show flat, hard-edged smoke for a moment in the editor. The effect is shared, not made for this map.
- Faults found in shared code, not touched: an order into an empty paused queue still trains (`TrainerComponent_Enqueue.inl:84`); trained vehicles leave
  a building without a check of the space; `RTSUnitGroundRecovery.cpp` can put a unit outside the navigation; soldiers of a squad copy their leader's
  path sideways and can end up below a ramp.

## Changed in code that other missions use

- `NomadicSkeletalAttachment`: the moving parts of all mobile buildings can be shot at but push nobody. A solid crane used to fling new trucks away.
- `RTSGroundSurfaceSettings.cpp`: the names of this map's ground layers. Bake the surface map again after you repaint the map
  (`Source/Tools/GroundSurface/bake_surface_maps.sh`).

Everything since round 7 is uncommitted, with `SurfaceMap_Ger_Velbert` and `Ger_Velbert_Test/` as new files. Both editors (Development and
DebugGame) were built after the last change to the code. A few old test programs hang and go away when you restart the PC.

## Still to render at 720p

Target ring, quiet infantry ring, road strip, repair lamps, the control panel, sandbags close up. Also the start view at 21:9.
