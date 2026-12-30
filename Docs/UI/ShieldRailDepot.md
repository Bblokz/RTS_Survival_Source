# Shield (Rails) for the player: the Depot menu

Built 2026-12-24 from design 1 (Depot) with the ground signs of design 2 (Open ends), see `ShieldRailUI.md`. Rules of the
rail base itself: `../Units/ShieldRailBuilt.md`. Skirmish against the AI only; not offered in co-op yet.

## Try it

Skirmish lobby, your own slot: pick *Shield (Rails)* in the side drop-down. The faction screen is skipped. You start with
the HQ truck, a T-34, a Mosin squad and a harvester. Unfold the HQ; the menu opens once the shed stands.

| Tab | What it sells |
|---|---|
| Buildings | Barracks, vehicle factory, refinery, research centre, Gun Works, Guards House (`../Units/ShieldRailWorks.md`), assembly yard, fixed crane, harvester |
| Defenses | Empty plate, DShK pit, 45 mm gun pit, barrel thrower, 203 mm gun mound, Katyusha turret, 180 mm turret (`../Units/ShieldRailDefensesBuilt.md`) |
| Rail | 50 mm, autocannon and 100 mm gun car |
| Barriers | Track by hand, passing bay, siding, barbed wire, hedgehogs |
| Support | Repair bay, med bay |

- The factory needs the barracks. Research centre and 100 mm gun car need the factory. The assembly yard, T-34/85, T-34 AA,
  SU-85, Red Hammer and Toxic Guard need the research centre. The Gun Works needs the factory, the Guards House the research centre.
- **Placing:** the plate, the building and the track it would get follow the mouse. The panel shows the price of building and
  track, the total, and how many routes to the HQ it would have. Green signs stand where a plate can snap on.
  Where it cannot come, the building and the edge of its plate show in red, with the reason in the panel and
  no build hint. The preview follows the base: it is worked out again when track is laid, cut or repaired.
- **Track by hand:** click a start, points between if you want, then the end. Right click takes the last point back.
  One end has to join the base (within 7 m of its track); loose track is not sold.
  Striped orange ground shows where a bucket wheel cart can dig, a yellow ring the radixite in it (`Units/ShieldRailHarvestCart.md`).
- **Passing bay and siding:** point at straight track and click once. `<` and `>` turn the siding round. See
  `../Units/ShieldRailPassing.md`.
- **Prices:** track and gun cars cost Radixite and metal.
- **Repair:** a cut shows as red track with its price. One click pays, and the track is repaired.
- **Sell** an empty plate with the usual sell mode. The HQ cannot pack up any more: the rails start there.
- **Gun cars and carts** go into the queue of the HQ like units (`ShieldRailCarQueue`): Shift queues five, a right click holds
  and then cancels, they are paid while they are built, 15 s each (`PlayerCarBuildSeconds`). They can be queued
  without the resources for them: the queue waits until there are some. A finished car waits until the one
  before it has left the hall. Queued cars count for the limit; when track is lost and a finished car has no room, it is refunded.
- **Gun cars:** select one and right click; it drives along the track to the nearest point.
- **Drop-off cart** (Rail tab) and **crane yard** (Buildings tab): see `../Units/ShieldRailDropOff.md`. An order moves the stop of the cart.
- **Bucket wheel cart** (Rail tab): see `../Units/ShieldRailHarvestCart.md`. An order chooses where it digs or parks.

## Parts (`Buildings/ShieldRail/Player/`)

| File | Does |
|---|---|
| `ShieldRailMenus` | What the HQ, barracks, factory and assembly yard sell, and what needs which building |
| `ShieldRailDepot` | Prices and refunds |
| `ShieldRailPlacementComponent`, `ShieldRailGhost`, `ShieldRailMarkers`, `ShieldRailPlacementTexts` | The preview, the signs and the panel |
| `ShieldRailConstructionComponent` | Builds what the trainer queue paid for |
| `ShieldRailBaseControls` | Repair, selling plates and gun car orders with the mouse |
| `ShieldRailPlayerStart`, `ShieldRailPlayerHQComponent` | The start of the match and the HQ |

Prices: `ShieldRailSettings` (`PlayerPrices` and the values round it), editable in the project settings. All are proposals.

## Soviet Blueprints and their owner

Soviet Blueprints belong to player 2 by default. Whatever this player gets must be spawned for them:
`ShieldRailPlayerStart::GetSpawnOwnerOverride` (starting units, trained units, pits). It is off for every other side.

## Pictures

The table `Blueprints/Buildings/ShieldRail/UI/DT_ShieldRailTrainingOptions` holds the picture and texts of everything in the
menus. The menu tiles only read `DT_TrainingOptions`, so `ShieldRailPlayerStart::AddMenuTexts` adds the rows to it in memory
when a match of this side starts. The shared asset itself does not change; a row that it has already counts.

To make them again, from the project folder:

1. `_AssetSource/ShieldRail/render_depot_pictures.sh` (graphics card), or one part: `units`, `soldiers`, `guns`, `buildings`.
2. `Source/Tools/UnitPortraits/crop_portraits.py` for the folders `depot`, `depot_soldiers` and `depot_guns` in
   `Saved/UnitPortraits`, each into `<folder>_crop`.
3. `_AssetSource/ShieldRail/depot_portraits.py`: picks, crops and class badges.
4. `_AssetSource/ShieldRail/ue_add_depot_rows.py` (headless): textures, brushes and the table.

## First version: not there yet

- Co-op with a rail player.
- Soviet units say little: only the lines that exist play. There is no commander, so no global abilities.
- Track on the minimap, a question before a plate is sold, a guard key for gun cars.
- Cold mortar, air drop field and fuel depot.

## Test

`Tools/SkirmishAI/run_skirmish_ai.ps1 -Suite ShieldRailPlayer`: plays the menu step by step, from unfolding the HQ to a cut, a
repair and a sale. With `-RailShots <folder>` it also takes nine pictures with the whole UI (graphics card). Rules: `RTS.ShieldRail.Depot...`.
