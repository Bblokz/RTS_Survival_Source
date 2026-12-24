# Soviet Director of Forge: cast base

Design draft, 2026-12-23. Nothing here is built. No balance numbers yet.

## Status

| Part | Status |
|---|---|
| Buildings are cast by a foundry | Owner likes it |
| Quench: choose how a casting cools | Owner likes it ("very cool idea") |
| One Quench button on the glowing building | Owner asked to write it down |
| Base layout: melt channels, Sluice Tree combined with High Troughs | Chosen by the owner, 2026-12-23 |
| How metal is lifted up slight hills: the Tipping Stair | Chosen by the owner, 2026-12-23 |
| Melt channels and Tipping Stair: pieces, planner, flow, display, test tool ([specification](ForgeMeltKit.md)) | Built 2026-12-23, not yet played by the owner |
| Tipping Stair details (batches, weak spot, crossing) | From the concept sheet, not confirmed one by one |
| Automatic steel lids and the blocked-path warning | Approved by the owner, 2026-12-23 |
| Everything under "Later" | Proposal |

## Layout: Sluice Tree + High Troughs

Owner's direction, 2026-12-23:

- The player draws channels from the foundry, and gates share out one flow of metal (Sluice Tree).
- Channels can also go up or down (High Troughs).
- To go up, a special conveyor carries the metal up slight hills where needed.

Sketches: `Saved/Concepts/SovietForgeBase/renders_melt/` (`01_sluice_tree.png`, `02_high_troughs.png`; four other versions
were not picked). The Deep Foundry round is in `renders_deep/`.

### Uphill: the Tipping Stair

A row of basins climbs the hill. Each basin rises on rams and tips its metal into the next one. Every second basin pours
while the others fill, so the stair moves in a steady rhythm.

From the concept sheet (proposal):

- **Placing:** the player only draws the line. The game adds piers over dips and a stair on slopes, and shows both and their
  cost in the blue preview. Steep cliffs stay closed.
- **Length:** any slight hill; a longer one gets more steps.
- **Flow:** small batches. A longer stair takes longer to start.
- **Crossing:** tanks cannot cross the stair and must go round.
- **Damage:** a destroyed step breaks the line there; the other basins wait, still full.
- **Weak spot:** one oil pump beside the stair drives every step. Destroying it stops the whole stair.

Sketch: `renders_lift/05_tipping_stair.png`. The five other conveyors in that folder were not picked.

### Crossing

- **Steel lids:** where a ground channel crosses a road or a gap that tanks need, the game adds a steel lid by itself.
  Tanks drive over it while the metal flows underneath.
- **The Tipping Stair stays solid.** Tanks go round it.
- **Blocked-path warning:** the blue preview warns the player when the line would close off the last way through.

## Casting

Forge buildings are poured, not constructed. Molten metal fills a mould, the building glows, then it cools and hardens.
How it cools decides what kind of steel the player gets.

| Cooling | Result | Look |
|---|---|---|
| Slow cool (default) | Takes longer and stays soft while glowing; ends up tougher and easier to repair | Dark, blue-black steel |
| Cryo quench | Ready fast and shrugs off light fire; cracks under heavy hits | Pale, frosted steel |

**Why it fits:** real steel cooled fast is hard but brittle. In the lore, Forge runs the foundries and has the cryo-tech.

## One button: Quench

The player never picks a cooling type in a menu. Slow cooling is what happens if they do nothing.

1. The player places the building as normal. The metal pours in and it starts to glow.
2. A cooling bar appears above it, with a frost button beside it and a hotkey.
3. Ignored, it cools slowly into tough, dark steel.
4. Pressing **Quench** at any time while it glows blasts it with cryo. It is finished within moments, pale and brittle.

**Why during cooling and not at placement:** the player decides when they know more. They start a bunker calmly, see tanks
coming, and quench it.

### Rules

- **All or nothing.** A late quench gives the same brittle steel; it only saves less time.
- **Works on a group.** One press quenches every selected glowing building.
- **Shift + place** queues the quench in advance.
- **Button text:** "Finish now. Weak to heavy guns."
- **Always readable.** The steel keeps its colour after cooling, and a small icon on the health bar shows the type. Enemies
  can read it too: pale means bring heavy guns, glowing means attack now.

## Later (proposals)

Add these only once the button and its default feel good.

- **Factory switch:** each factory is set to slow-cooled or quenched, and everything it builds follows that until it is
  changed. No choice per tank.
- **Reheat:** a brittle building near a melt channel can be heated again and left to cool slowly. It is soft while it glows.
  This depends on the melt channel layout.

## Open

- Does quenching cost something (for example coolant), so it cannot be used everywhere?
- What counts as a "light" and a "heavy" hit?
- When the skirmish AI quenches. A simple start: quench when enemies are near, otherwise cool slowly.

## Related

- `SovietShieldRailBase.md`: the Director of Shield's base.
- `SovietCustomization.md`: the Troika Council. The playable Soviet faction has to be built first (its section 3).
- Sketches: `Saved/Concepts/SovietForgeBase/`.
