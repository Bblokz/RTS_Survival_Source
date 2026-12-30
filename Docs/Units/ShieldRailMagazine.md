# Shield rail base: sunken magazine

Built 2026-12-25 from design 1 of [ShieldRailShellWorks](ShieldRailShellWorks.md). For the human player in a skirmish as *Shield (Rails)*.
**(u)** marks a number nobody has reviewed. They are in `UShieldRailMagazineSettings` (Project Settings), except the price of the building
(`ShieldRailSettings.cpp`) and its health (heavy bunker, `CPPGameState.cpp`).

## What it does

- The magazine fills shell carts. A cart brings its load to a gun, and the next salvo of that gun is stronger.
- Menu of the HQ: **Sunken Magazine** in Defenses (500 Radixite, 300 metal, 45 s (u); needs the factory), **Shell Cart** in Rail (100 Radixite,
  150 metal (u); needs a magazine). At most 2 carts (u). Loads are free. A lost cart has to be bought again.
- Select the magazine to choose the shells: armour-piercing (white), high-explosive (yellow), Radixite (red). The lamp on the post shows the choice.
  A loaded cart keeps what it has; the choice counts for the next load. All carts get the same kind.

## Closed and open

Closed there is only a low mound of earth with the rims of four shut hatches, the wall and the guard house. Nothing works above ground.
Heights over the plate: earth 2.5 m, hatch rims 3.2 m, guard house 4.0 m. The open leaves slide out over the earth on steel beams.

| Order | What happens |
|---|---|
| 1 | A cart comes near (or waits at its place): the warning lamps go on |
| 2 | The hatches slide open, over a dark shaft with walls |
| 3 | The lift of the chosen kind brings up two trays; the crane rises out of its own pit |
| 4 | The crane puts four trays of four shells on the cart. The lift goes down once for the second pair |
| 5 | No cart left: crane turned back over its pit, crane and lift down, hatches shut |

A whole load takes about 30 s from shut, 25 s when it is still open. Shutting takes 5 s, and at most 8 s from any moment.

- **It cannot stay open by accident.** The cart has to ask again every second. When it is gone, full, or the way to the HQ is cut, the magazine puts everything
  away and shuts. A load that was broken off goes on later with the same cart.
- Where everything is stands in `ShieldRailMagazineLayout.h` and in `build_magazine.py`. **Change both together.** Nothing goes below the plate, because the landscape
  is there: the crane folds into the hollow bunker.
- Shut it takes half the damage, open a quarter more (u).

## Carts and guns

- `UShieldRailShellCartComponent` on the rail base drives the carts, with the traffic rules of the other cars. They wait in the magazine or beside the track.
- `UShieldRailShellReceiver` is the interface of a gun. The cart only knows this class. A new kind of gun makes a subclass.
  Now it takes: turrets on rail cars, gun pits within 40 m of the track (u), and the four special cannons. The gun on the roof of a factory gets nothing. Only guns of 20 mm and more (u).
- Which gun first: one that fits the kind and is not loaded yet, near enemies first. A special cannon always comes before the other guns. When its own car is bringing a load just then, a full cart waits up to 25 s (u) for it.
- **Cannons** (`UShieldRailCannonReceiver`): the cart needs their dead end. Their own car then loads and waits at the HQ, for at most 75 s (u). The shells of the
  cart are also the reload. When the cart is late or lost, the own car comes as always, so a cannon never waits for a magazine.

## The stronger salvo

One load is one magazine of the gun, but at least 3 and at most 48 shots (u). Then the gun is as before. An icon on the gun and in its list of behaviours shows it.

| Kind | Effect (u) |
|---|---|
| Armour-piercing | Other shell with more penetration, 60% more damage |
| High-explosive | 25% more damage, wider blast |
| Radixite | 25% more damage, burning ground |

A gun that always fires that kind gets 60% more damage and a 30% wider blast instead.

## When it is destroyed

Three columns of fire, one per shaft, and a burnt wreck without collision. 350 damage within 8 m of each shaft (u): enough for its own dead end, never for the loop.
A cart in the dead end is lost. The wreck goes when something is built there or the plate is gone.

## Tests

- `RTS.ShieldRail.Magazine.*`: whole loads, breaking off at every quarter second, no part through a hatch, the wall, the cart or another part.
- `RTS.ShieldRail.Magazine.EverythingUnderTheHatches`: measures the real meshes. Shut, the highest sinking part is at 286 cm, the hatches begin at 297.
- `RTS.ShieldRail.Spur.SecondDeadEnd`: a plate with two dead ends.
- `RTS.ShieldRail.Magazine.NotOnAnotherPlate`: a rail building is refused on top of another plate ("Something is in the way").
- `RTS.ShieldRail.Magazine.EveryBoughtDeadEndIsReached`: a building is refused when no car could drive from the HQ into its dead end.
- `Source/Tools/ShieldRail/run_shield_rail_magazine_test.ps1`: buys everything through the menu and plays it. `-Shots` takes pictures (graphics card).
- Log: `SHIELD_RAIL_MAGAZINE`, `SHIELD_RAIL_SHELL_CART`, `SHIELD_RAIL_SHELLS`.

## Not there yet

- Enemy: it has to buy the magazine and choose a kind (`EnemyRailBaseComponent`). The rest works for every player.
- Co-op: the guest sees a shut magazine. It needs the phase and the kind of the magazine and the trays of the carts, which is a change of the protocol.
- A danger circle in the preview, and another kind per gun.

## Look (2026-12-29)

`M_RailMag_Paint` is the paint of the magazine, the med bay, the repair bay and the four heavy guns. With the switch `Worn` off (default) it is the plain
colour it always was: lamps and glowing parts use that. With `Worn` on it adds patches, sun-bleached paint, rust runs on walls, dust on flat faces, relief,
and paint that is rubbed off at the edges down to steel (or stone).

| What | How |
|---|---|
| Kind of surface | `Body` 1 = bare metal, `ChipMetal` 1 = steel under the paint, 0 = stone under it. Cloth: `Wear`, `Rim` and `RimTint` 0, relief `T_RailLook_Cloth_N` |
| Relief | `ReliefMap`: `T_RailLook_Paint_N`, `_Armour_N` (welded plates with bolts), `_Concrete_N` (boards), `_Cloth_N`; all DirectX |
| Wear | `T_RailLook_Paint_M`: chips, clouds, rust runs, scratches |
| Camouflage | switch `UseColourMap` with `ColourMap` |

**Edge data in the meshes.** `ue_edges.py` adds UV1 and UV2 (distance to the edges of the face, in widths of the worn rim) and UV3 (a random number per part);
the 180 mm barrel and cradle also get UV4 (2 m mapping, switch `MetricUV`). Shape, UV0, colours, normals, slots and collision stay the same; the script checks that.
Do not put `M_ShieldRail_Painted` of the other rail buildings on these meshes: it reads the same channels in metres.
Three Katyusha meshes have no edge data (their double-sided parts would lose the back): their materials end in `_NoEdges` and have the switch `EdgeData` off.

**A new import of a mesh removes the channels, and the import scripts put old parents back.** So after any import, as the last step, in `_AssetSource/ShieldRail/Look/bays/`:
`job_apply.sh` (materials), `job_edges.sh` (edge data; set `EDGE_ONLY` to the mesh names), `ue_verify.py` (checks both in a fresh process).
The pictures it imports come from `tiles.py`, `bakes.py` (guns), `rocket.py` and `floors.py` (Katyusha rockets, turntable floors) and `planks.py` (floor of the 203 mm mound; reads `T_ShieldRail_Timber_*.png` of `Look/track`), in `Tex/`.
All through `run_locked.py`. Numbers of every material: `presets.py`; `preview.py` draws them without Unreal. Pictures: `shots.sh <folder>`.
