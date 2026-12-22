# SK_Kursk: 2v2 skirmish map

`/Game/RTS_Survival/Maps/Skirmish/SK_Kursk`, map data in the folder of the same name. 685 x 685 m of dead steppe near
Prokhorovka, long after the end: two large hills (16 m) and a low burial mound (the kurgan, 5 m) between them, a neutral
supply point on each, open tank ground around them, two small streams. Design history and the reviewer's points:
`MapDesigner/Skirmish/Kursk/Kursk_Design.md`.

## Layout

- Teams: players 1 and 2 hold the south edge, 3 and 4 the north. The layout is its own 180-degree turn, except the one
  metalled road (an S through the middle) and the kurgan's east track. They favour nobody by much (see the path lengths).
- Heavy-tank path lengths from the engine's navmesh: Hill West 275 m (player 1) and 260 m (player 4), Hill East 276 m
  (player 2) and 253 m (player 3), kurgan 281 to 301 m from all four. The north is 15 to 23 m nearer to its hills.
- Each hill has two tracks up (steepest 20 %), but no face is too steep for a tank: the tracks are the easy way, not the only way.
- Three fords and one road dam with a culvert cross each stream; water has no navigation mesh. A ford is a white chalk bed
  under shallow water, so the pale stretch says "cross here".
- Trenches: `SteppeFieldTrench`, the third `EFieldTrenchKit`. Neutral, so soldiers of every player take cover in them.
- Destructibles: [../Environment/KurskDestructibles.md](../Environment/KurskDestructibles.md). Ground:
  [../Landscape/KurskLandscape.md](../Landscape/KurskLandscape.md).

## Teams in the lobby

`FSkirmishStartPosition.DefaultTeam` (0 = every player for himself, as before) fills the team column when the lobby picks
the map. SK_Kursk uses 1, 1, 2, 2.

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
4. Tests: `ku_nav_probe.py` (navigation), `ku_trench_test.py` (a squad of each player takes cover), `ku_prop_test.py`
   (crush and death), and a lobby match: `-game -SkirmishReact -SkirmishReactMap=SK_Kursk`. That test's own PASS / FAIL is
   written for 1v1; for this map read `RTS_SKIRMISH_MATCH applied ... match=2v2 players=4` and the construction lines.
5. `ku_capture.py` (pictures), `ku_minimap.py`, `ku_lobby_assets.py` (definition, preview, lobby list).

## Light

`ku_light.py` holds every number (`LOOK` for light, `GROUND` for the landscape colours): low amber sun, cool sky, cloud shadows from the light function
`Materials/Sky/M_LF_KurskSky`. Re-running it is safe. Judge it on the `g_*` pictures
(the game's real full zoom-out); `rts_*` are farther than a player can go and lose the prop shadows.

## Water

One plane at z -55 over the whole map with `M_KU_StreamWater`: opacity and colour follow the water's depth over the bed.
The landscape must stay above -55 everywhere except in the streams (`ku_terrain_gen.py` checks this).
The shared shore water rendered solid black here, whatever its opacity.

## Known limits

- Squads that stand near a trench take cover in it (8 of 8, players 1 to 4, two factions). After a scripted move order into
  a trench some squads never settle, because one soldier runs on the spot: 4 of 8 here, 1 of 8 settled with the German kit in the
  same places. So it is not this kit. Not tested with real mouse orders.
- Landscape grass is off. The Stump and ScrapMetal crush cues have no user yet. Nobody has listened to the crush sounds.

## Crush sounds

`Sounds/Environment/KurskCrush/Cue_KU_Crush_{DryGrass,Wheat,Rock,FenceWood,Stump,ScrapMetal}`. A cue holds no attenuation:
always pass `Att_Collapse` and `SC_Collapse` with it. Wheat plays quieter because a crop field repeats its cue every 0.45 s.
