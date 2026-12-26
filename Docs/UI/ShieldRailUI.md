# Shield rail base: player UI

The owner picked **design 1 with the ground signs of design 2** on 2026-12-24. What is built of it:
[ShieldRailDepot.md](ShieldRailDepot.md). The rest of this page is the original proposal of five designs.

Images: `Saved/Concepts/ShieldRailUI/` (`overview.png`, `sheet_1..5.png`, `design_<n><a|b|c>.png`; a = buy and place,
b = cut track, c = rail car). How the base works: [SovietShieldRailBase](../Units/SovietShieldRailBase.md).

## The seven things the UI must do

1. Buy a building with its plate: preview, track surcharge apart, snap or island, rotate, other route, refusal reasons.
2. Buy an empty plate for pits and guns.
3. Lay extra track by hand, from the Barriers tab.
4. Cut track: red preview with price, one click repairs; repair a whole route; "No route to HQ"; minimap ping.
5. Rail guns and cranes: track in reach, area covered, guard on or off, cap; buy cars.
6. Network state: one route left, cut off, crane jobs.
7. Sell a plate, with a warning for what gets cut off.

## The same in every design

- Preview colours: plate and building green or red (as today), new track amber, broken track red.
- State colours: green = two or more routes, amber = one route, red = cut off. Always with a word beside it.
- Placement keys: LMB build, RMB cancel, `<` `>` rotate. `Tab` for the next route is a proposal: it is bound to
  `NextUnitActionUI` today, so the preview would have to take the key while it is open.
- A cut gives a red pulse on the minimap; clicking it moves the camera there.
- Refusals: Too far for a link, No route, Bend too tight, Too steep, each with the measured and allowed number if there is one.
- Text is Roboto, at least 14 units high, except the badges and key caps that the HUD already has.

### Code that is there already

The base code is being built right now in another session, so names can still move.

| Need | Existing code |
|---|---|
| Try a building, buy it | `AShieldRailBase::BeginPlanning`, `PlanBuilding`, `CommitBuilding` |
| Extra track | `AShieldRailBase::PlanTrack`, `CommitTrack` |
| Surcharge | `AShieldRailBase::GetSurchargeInMetal` |
| Repair one piece | `AShieldRailBase::GetCanRepair`, `StartRepair` |
| Is a building supplied | `AShieldRailBase::GetHasSupply` |
| What a lost piece cuts off | `FShieldRailNetwork::GetRegionsThatLoseHQ` |
| Refusal reason | `EShieldRailRefusal` (NoRoute, TooTight, TooSteep, ...) |
| Gun cap, buy, order, release | `UShieldRailTrafficComponent::GetGunCarLimit`, `AddGunCar`, `OrderCar`, `ReleaseCar` |
| Crane at a site | `UShieldRailTrafficComponent::GetIsCraneAt` |
| Preview in the world | `ACPPConstructionPreview`, `AShieldRailTrackActor`, `AShieldRailPlateActor` |

### Code that every design still needs (shared work: medium to large)

- A placement mode for plates in the player controller, like `UBarbedWirePlacementComponent`.
- "Too far for a link": `EShieldRailRefusal` has no such value.
- Alternative routes: I found no call that returns more than one plan. "Route 1 / 3" needs it.
- Repair a whole route: find the cheapest set of cuts that brings a building back. Only one piece at a time exists.
- Count of routes per building (one or more than one), from `GetRegionsThatLoseHQ`.
- Selling a plate with its track, and the list of what it cuts off. Selling and refunds are not in `AShieldRailBase`.
- Drawing the track in reach, the covered area and the dead zone on the ground.
- Icons for the Soviet buildings, plate, track and cars. The images use renders of the game meshes.

## 1. Depot: build menu first

**Idea.** The HQ is the shop. Everything goes through the training menu and the placement panel the player already knows.

| Mechanic | Clicks |
|---|---|
| 1 Building | HQ, tab Buildings, click tile. Preview follows the mouse and snaps within about 10 m of a plate, else island. Placement panel: Building, Track, Total, Route, Routes to HQ. `<` `>` rotate, `Tab` route, LMB build. Refused: the reason replaces the green status line |
| 2 Empty plate | HQ, tab Defenses, tile Empty plate, LMB. Then place a pit or gun on it as today |
| 3 Extra track | HQ, tab Barriers, tile Track, LMB per point, last LMB on track. RMB takes back a point |
| 4 Cut | Hover red track: price; LMB repairs. Or select the building: "No route to HQ" lies over its items with Repair route |
| 5 Cars | HQ, tab Rail, click gun. Select a car: blue line = track in reach, dashed = covered area. Right-click track to send it. `F` = guard |
| 6 Network | Coloured lines on the minimap and a lamp on each building in the quick-nav row. Hover = "1 route". Crane job: select the crane |
| 7 Sell | Sell button, hover plate: amber plate, refund per building, "Cuts off" row. LMB, then the confirm dialog |

**Reused.** `UW_TrainingMenu`, `UTrainingMenuManager`, `UW_TrainingItem`, `UW_TrainingSubSectionTab`, `UW_TrainingQuickNavButton`,
`UW_TrainingRequirement`, `UTrainingLayoutDataAsset`, `UW_PlacementPanel`, `USellModeComponent`, `UW_SellCursorTooltip`,
`UW_SellConfirmDialog`, `UW_ItemActionUI`, `URTSMiniMapPulseSubsystem`, `UMiniMapOverlayLayer`.
**New.** Tab Rail, the "No route to HQ" bar in the training menu, lamps on the quick-nav buttons, new placement panel
rows. The training menu would also stay open on tab Rail while a rail car is selected (picture 1c); today it only shows for buildings.
**Strong.** Nothing to learn for players of the other factions, least work.
**Weak.** Many trips to the HQ. The network is only visible as small lines and lamps. 
**Work.** Small to medium on top of the shared work.

## 2. Open ends: on the ground first

**Idea.** The base itself is the menu. Every free plate side and track end has a green plus.

| Mechanic | Clicks |
|---|---|
| 1 Building | Click a plus: a strip with buildings opens there. Hover a tile = preview with price, LMB buys. Drag the preview away from the plate to make it an island. `<` `>`, `Tab` as above. Refused: the reason stands on the red plate |
| 2 Empty plate | Same strip, last tile |
| 3 Extra track | Drag from a plus to another piece of track. Length and price stand beside it. The Barriers tab starts the same mode |
| 4 Cut | Each cut shows its price; LMB repairs. The dark plate has a tag: "No route to HQ", Repair route |
| 5 Cars | Drag the gun along its blue line; the covered area moves along. Guard and Hold are buttons at the car. Plus on track at the HQ: buy a car |
| 6 Network | Plate edges and link in green, amber or red, with "1 route" at the plate. Crane jobs: percent tag at the site |
| 7 Sell | Sell button, hover plate: amber plate, refund on it, red "Cuts off" tag |

**Reused.** `UW_FactoryQuickAccessPanel`, `UW_GlassIconButton` (the green plus), `UW_TrainingItem` for the strip tiles, `UW_CostDisplay`,
`USellModeComponent`, `UActionCursorIndicatorComponent`, `URTSMiniMapPulseSubsystem`.
**New.** World handles with hit tests, the strip, dragging track and cars, painted edges, stacking rules for tags.
**Strong.** Fewest clicks and shortest mouse path. Cause and place of a problem are the same spot.
**Weak.** Only works for what is on screen. Pluses clutter a big base and can catch clicks meant for units; show them only when the
mouse is near a plate edge. Free placing of islands is hidden behind a drag.
**Work.** Large.

## 3. Line plan: network panel

**Idea.** A line diagram, like a railway map, above the control groups. Buildings are stations, track is lines, cars are badges.

| Mechanic | Clicks |
|---|---|
| 1 Building | Click a tile in the panel, then a plus on the plan, or place it in the world. Camera moves to the spot. Route, Rotate, price and Build sit in the panel. Refused: the reason stands in the panel |
| 2 Empty plate | Same, last tile |
| 3 Extra track | Drag from one line or station to another; the track is generated. By hand in the world: Barriers tab |
| 4 Cut | Red dashed line with crosses. Click the grey station: Repair route, or Show cut. LMB on red track in the world also repairs |
| 5 Cars | List with Guard buttons and the cap, buy buttons under it. Click a line to send the selected car there |
| 6 Network | Always in view: two routes, 1 route, no route, crane and its job |
| 7 Sell | Sell button, click a station: what turns red is cut off. Sell or Cancel |

**Reused.** `UW_TrainingItem` tiles, `UW_CostDisplay`, `UW_FactoryQuickAccessPanel`, `USellModeComponent`, `UW_ItemActionUI`,
`URTSMiniMapPulseSubsystem`. The panel needs its own painter; `UMiniMapOverlayLayer` is a working example.
**New.** The panel, and an automatic layout of the diagram that stays calm while the base grows.
**Strong.** Best answer to "what is cut and what is at risk", also when the base is off screen.
**Weak.** Takes about 1036 x 204 units of screen. The diagram layout is the hardest single part of all five designs: it must handle
loops, branches and ten or more stations. Buying on a diagram says little about the ground.
**Work.** Large.

## 4. Plate wheel: radial at the plate

**Idea.** Click a plate, track or car and hold: a wheel with everything you can do there.

| Mechanic | Clicks |
|---|---|
| 1 Building | Wheel on a plate, near the side to build on (blue arrow). Hover a building = preview and price panel, release = take it, LMB = build. `<` `>`, `Tab` as above. Move away before LMB for an island. Refused: reason on the red plate |
| 2 Empty plate | Same wheel, plate |
| 3 Extra track | Wheel on a track end, track, then points. Barriers tab starts the same mode |
| 4 Cut | Wheel on the dark building: "No route to HQ" in the middle, Repair on top, map button jumps to the cut. LMB on red track repairs one piece |
| 5 Cars | Wheel on a car: Guard, Attack, Ground, Sell, Stop, Move. Wheel on track: buy a gun, cap in the middle |
| 6 Network | Middle of the wheel says "1 route"; plate edge turns amber. Crane job: wheel on the crane |
| 7 Sell | Wheel, coins: amber plate, refund and "Cuts off" row, LMB sells |

**Reused.** `UW_FormationPicker` (the game's existing radial menu: segments, dead zone, highlight) as the base, `UW_PlacementPanel`,
`UW_GlassIconButton`, `USellModeComponent`, `UW_ItemActionUI`.
**New.** A wheel with icons, changing contents per target, the hold gesture, keeping it inside the screen edge.
**Strong.** One gesture for all seven. Fast once learned. No permanent screen space.
**Weak.** Covers the plate you work on. Room for about eight choices, and the faction will have more buildings. Icons need hover to
be named. It competes with selecting and dragging boxes. State is only seen by opening wheels.
**Work.** Medium to large.

## 5. Dispatcher: plan list, one confirm

**Idea.** A board in the bottom centre with tabs Plan, Buildings, Cars and Jobs. The player lays out several plates, sees one total and
confirms once.

| Mechanic | Clicks |
|---|---|
| 1 Building | Tile in the training menu, LMB puts it in the plan with a number. Repeat. Later plates may snap to planned ones. The list shows price and track per item; the cross removes one. Build all. Refused: the row turns red with the reason |
| 2 Empty plate | Same list |
| 3 Extra track | Barriers tab, track, points; becomes a row |
| 4 Cut | Tab Buildings: red row with Repair; Repair all below. LMB on red track also repairs |
| 5 Cars | Tab Cars: place, Guard button, Send for the crane, cap and buy buttons |
| 6 Network | Tab Buildings: routes per building. Tab Jobs: crane queue with time left |
| 7 Sell | Sell button, plate: its rows turn amber, what gets cut off turns red, Sell plate |

**Reused.** `UW_TrainingMenu`, `UW_TrainingSubSectionTab` for the tabs, the slot of `UW_BottomCenterUI`, `UW_CostDisplay`,
`UW_FactoryQuickAccessPanel`, `USellModeComponent`, `UW_ItemActionUI`.
**New.** The board, a plan that is checked again when anything changes, paying for several items at once, a crane queue.
**Strong.** Best for big layouts and for comparing prices. Lists stay readable with many buildings. Cars and jobs in one place.
**Weak.** An extra confirm for one building. Rows do not say where. The plan can go stale during a fight.
`UW_BottomCenterUI` uses that slot when a nomadic building with expansions is selected.
**Work.** Large, mostly the plan logic. The Buildings and Cars tabs alone: medium.

## Comparison

| | 1 Depot | 2 Open ends | 3 Line plan | 4 Plate wheel | 5 Dispatcher |
|---|---|---|---|---|---|
| Buy one building | Good | Best | Fair | Good | Fair |
| Lay out several | Fair | Good | Fair | Fair | Best |
| Repair | Good | Best | Good | Good | Good |
| Cars | Fair | Best | Good | Good | Best |
| See the network | Fair | Good on screen | Best | Weak | Good |
| Base bigger than the screen | Good | Weak | Best | Weak | Good |
| Extra screen space | None | Little | Much | None | Much |
| Learning | None | Little | Some | Some | Little |
| Work on top of the shared part | Small to medium | Large | Large | Medium to large | Large |
| Risk | Low | Clicks that hit a plus | Diagram layout | Clash with selecting | Stale plans |

## Recommendation

**Build 1 (Depot) and add the ground signs of 2.** In steps:

1. Depot as drawn. It covers all seven and uses the widgets that are there.
2. From 2: price tags on every cut, the tag with Repair route at the dark plate, coloured plate edges (only when a rail car, the HQ or a
   broken building is selected, or in sell mode). This fixes Depot's weak spot, seeing the network.
3. From 2: dragging a gun along its track, if right-click orders turn out clumsy.
4. From 5: the tab Cars as a small list, only if players lose track of guns and guard mode.

Do not start with 3: its diagram is the most work, and coloured lines on the minimap give a large part of it for little.
It becomes worth it if bases often grow past six or seven plates.

Other parts that combine: the plus of 2 with the training menu of 1; the plan list of 5 on top of 1 with a held key; the wheel of 4 for
cars only.

## Points for the owner

- **Zoom.** The images show about 1.8 times more ground than the game's largest zoom (assuming a 90 degree view). A base
  like this does not fit on the screen. So red state must also show on the minimap and in the quick access panel.
- **Tab** for the next route: fine while a preview is open?
- **Crane.** The current code gives it for free and sends a new one after a loss, so no design sells cranes.
- **Gun cap.** The images say 2 / 4. With the current first values (one gun per 160 m, at most 4) this base would allow 2.
- **Guard.** The code treats an ordered car as "stay there". The button would switch between that and driving on its own.
- Building prices are placeholders. Track, repair and crane numbers follow `UShieldRailSettings` as it was on 2026-12-24, all first values.
