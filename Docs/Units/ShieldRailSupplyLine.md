# Tier 2 building of the Director of Shield, and its supply line

The research centre (`BTX_RusResearchCenter`) of Shield (Rails) is the **Dish Drum**: a round hall with an iron lattice dish on
the roof and a track right through it. The track runs on to a tunnel at the edge of the map. A supply train comes out of it now
and then, unloads in the hall and backs out. This is what the supply aircraft does for the German tier 2 building.
Every other Soviet side keeps its own research centre. The enemy AI does not build one, so only players get the train.

## Rules

| What | How |
|---|---|
| The line | Laid with the building, free, and not counted for the price of long rails. It looks for its own way round obstacles to the nearest edge. Without a way the site is refused: "No way for a track to the map edge" |
| The edge | The border of the fog of war map |
| Goods | 200 Radixite and 100 metal a train. The German aircraft brings 200 Radixite. **The metal is a proposal** |
| Pace | 10 s from the tunnel closing to the next train, 12 s to unload; the drive depends on the length of the line |
| Cuts | The line can be shelled and repaired as any track. The train stops before a cut |
| No supply | A building without a route to the HQ gets no train |
| Crossings | The line may cross other track at a right angle. Cars never drive on it. Who has a crossing first keeps the others off |
| Building lost or sold | The train backs out; the line stays, and serves the building when it is bought again |

The train cannot be shot: the enemy has to cut the line.

## Code: `Buildings/ShieldRail/SupplyLine/`

| File | What |
|---|---|
| `ShieldRailSupplyRoute` | Finds the way to the edge and lays the track |
| `ShieldRailSupplyRun` | The round of the train as plain data, and the rules of the crossings |
| `ShieldRailSupplyTrain` | The actor: tunnel, loco, three wagons, sounds, goods |
| `ShieldRailSupplyTrainSettings` | Goods, times and assets. Project Settings > RTS Shield Supply Train |

Crane, dish, smoke, light and the wreck come from `UShieldRailWorksComponent`, see [ShieldRailWorks](ShieldRailWorks.md); its
design is `MakeDishDrum`, with `bWorksForTrain`: the crane works while a train is unloaded, not while a unit is trained.

## Tests

- Rules: `RTS.ShieldRail.Supply`.
- Match: `Tools/SkirmishAI/run_skirmish_ai.ps1 -Suite ShieldRailPlayer -RailSupply`. The train comes and pays, stops for a cut,
  comes again after the repair, and the building leaves a wreck. `-RailShots <folder>` takes pictures.

Models, sounds and the scripts that make them: `_AssetSource/ShieldRail/DishDrum/`.
