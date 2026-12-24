# SK_Kursk: 2v2 skirmish map

`/Game/RTS_Survival/Maps/Skirmish/SK_Kursk`, map data in the folder of the same name. 685 x 685 m of dead steppe near
Prokhorovka, long after the end: two large hills (16 m) and a low burial mound (the kurgan, 5 m) between them, a neutral
supply point on each, open tank ground around them, two small streams. Design history and the reviewer's points:
`MapDesigner/Skirmish/Kursk/Kursk_Design.md`.

## Layout

- Teams: players 1 and 2 hold the south edge, 3 and 4 the north. The layout is its own 180-degree turn, except the one
  metalled road (an S through the middle) and the kurgan's east track. They favour nobody by much (see the path lengths).
- Heavy-tank path lengths from the engine's navmesh: Hill West 275 m (player 1) and 260 m (player 4), Hill East 276 m
  (player 2) and 253 m (player 3), kurgan 281 to 301 m from all four (unchanged by the village, 2026-12-23). The north is 15 to 23 m nearer to its hills.
- Each hill has two tracks up (steepest 20 %), but no face is too steep for a tank: the tracks are the easy way, not the only way.
- Three fords and one road dam with a culvert cross each stream; water has no navigation mesh. A ford is a white chalk bed
  under shallow water, so the pale stretch says "cross here".
- Trenches: `SteppeFieldTrench`, the third `EFieldTrenchKit`. Neutral, so soldiers of every player take cover in them.
- Village round the kurgan: `MapDesigner/Skirmish/Kursk/ku_village.py`, plain data with its own checks (`VILLAGE ISSUES: 0`).
  18 plots (8 log houses, 8 burnt ones, 2 hay sheds) on level pads, two streets, orchards and fences. The mound's long flanks stay
  open so the supply point is seen, and six lanes of 11 to 12 m stay clear. It reads roads and craters from
  `gen_kursk.py`: run it again after changing those.
- Each start has a radixite crater (1 large and 18 small crystals) and an open cut for metal: chalk benches, a haul ramp, spoil
  heaps, three ore nodes. See "Resources".
- Old craters (`OLD_BIG`, `CRATERS`): slumped rim, gullies, silted floor, grass grown back; plough rows and chalk stop at the rim. No fresh shell holes on the map.
- Never paint a floor with `KU_Ash`: its texture has moss in it and turns bare ground olive.
- Everything dug or fenced off near a start costs the AI plots: with the mine 71 m and the crater 69 m from the start, one AI
  never found room for its air drop field (42 x 23 m). Mines, crystal craters and gun pits now lie 80 m and more from it.
- Eight gun pits to capture (`FORTS`), two near each start on the side the enemy comes from: `BP_CaptureGerPit_*` with a
  wire arc that has one gap, hedgehogs in front, the rear open. Wire and hedgehogs are the neutral ones.
- Destructibles: [../Environment/KurskDestructibles.md](../Environment/KurskDestructibles.md). Ground:
  [../Landscape/KurskLandscape.md](../Landscape/KurskLandscape.md).

## Teams in the lobby

`FSkirmishStartPosition.DefaultTeam` (0 = every player for himself, as before) fills the team column when the lobby picks
the map. SK_Kursk uses 1, 1, 2, 2.

## Resources

Average amounts in the game (it multiplies radixite by 3 and metal by 2 when play begins). Measured from 60 spawned nodes on
2026-12-23; each node rolls its own amount.

| Field | Before the owner's request | Now |
|---|---|---|
| Radixite, each start | about 8800 | about 25000 (16300 to 36000) |
| Metal, each start | about 5100 | about 5700 |

The owner asked for the number of crystals (1 large, 15 to 20 small), not for a total. To make it leaner, lower the small
crystals' amount, not their number.

## Start and fog

`step_mission()` copies the starting resources and the faint view of unexplored ground from SK_Domruine's mission manager
(owner's pick), but shows unexplored ground at 0.15, the maximum, where Domruine uses 0.1 (also the owner's pick). Without amounts of its own a map starts on the resource cards of the player's profile, which can be none in a
packaged game. If Domruine changes, rebuild this map or set it by hand.

## Rebuild

All positions, in metres, live in `MapDesigner/Skirmish/Kursk/gen_kursk.py`. From `Source/Tools/SkirmishMaps`:

1. `python ku_terrain_gen.py`: heights, paint, dressing, reachability checks. Must end with `ISSUES: 0`.
2. `sh ku_editor_nullrhi.sh` (no GPU) or `ku_editor_gpu.sh`: a throwaway editor that takes commands through `ku_cmd.py`.
3. Once: `ku_water_build.build()` (stream material) and `ku_light.apply_ground()` (ground colours).
   Then `_defer = ku_map_build.rebuild_all(landscape=True | "heights" | False)`: rebuilds, makes the navmesh and saves, the
   last two only when every step went through. `"heights"` keeps the old ground paint: use `True` when layers changed.
   Everything it places is labelled `KU_` and is replaced on the next run: do not hand-edit those actors.
4. Tests: `ku_nav_probe.py` (navigation, gun pits too), `ku_trench_test.py` (a squad of each player takes cover), `ku_prop_test.py`
   (crush and death), and a lobby match: `-game -SkirmishReact -SkirmishReactMap=SK_Kursk`. That test's own PASS / FAIL is
   written for 1v1; for this map read `RTS_SKIRMISH_MATCH applied ... match=2v2 players=4` and the construction lines.
5. `ku_capture.py` (pictures), `ku_minimap.py`, `ku_lobby_assets.py` (definition, preview, lobby list).

## Light

`ku_light.py` holds every number (`LOOK` for light, `GROUND` for the landscape colours): low amber sun, cool sky, cloud shadows from the light function
`Materials/Sky/M_LF_KurskSky`. Re-running it is safe. Judge it on the `g_*` pictures
(the game's real full zoom-out); `rts_*` are farther than a player can go and lose the prop shadows.

## Water

Tiles at z -55 that touch but never overlap, only along the streams (`KU_dress.json`, `water`), with `M_KU_StreamWater`: opacity and colour follow the water's depth over the bed.
The mines and craters go below that height and stay dry because no tile lies over them. Any other landscape must stay above
-55 outside the streams (`ku_terrain_gen.py` checks this).
The shared shore water rendered solid black here, whatever its opacity.

## Vegetation

9,927 small foliage plants and 102 crushable patches from one 16-slot atlas: see `../Environment/KurskVegetation.md`.

## Known limits

- Trench cover (`ku_trench_test.py`): 8 of 8 squads settle, spawned next to a trench or after a move order into it. Before
  2026-12-23 most squads never settled after a move order. Soldiers far off screen move 250 cm per movement tick, so one could
  step back and forth over the end of his path forever, and the squad waited for him. Fixed in `ASquadUnit::UpdateUnplannedWalkArrival`;
  it was never this map or its trench kit.
- A captured gun pit works for player 1 only (see `GerPitCapture.md`), and the AI never captures one.
- Landscape grass is off. Nobody has listened to the crush sounds.

## Crush sounds

`Sounds/Environment/KurskCrush/Cue_KU_Crush_{DryGrass,Wheat,Rock,FenceWood,Stump,ScrapMetal,Stalks,Reeds,Twigs,Leaves,Tumbleweed}`. A cue holds no attenuation:
always pass `Att_Collapse` and `SC_Collapse` with it. Wheat plays quieter because a crop field repeats its cue every 0.45 s.
