# Purple Death: defence structures

Sketch round 1, 30 December 2026. **Everything here is a proposal; no pick has been made and nothing is in the game.**
Base design: [PurpleDeathBase.md](PurpleDeathBase.md).

The rule, following the Glass Kiln's horn bow: each defence is a **real historic weapon or field work**, built out of
flesh, horn and black glass, with its anatomy taken from a real micro-organism.

## Spines on the ground

Placed on ripe living ground, beside the scythe and quill.

| | Name | Historic device + organism | What it does | Weak point of the idea or sketch |
|---|---|---|---|---|
| A | Gall trebuchet | Counterweight trebuchet + Sphaerobolus | Lobs a bursting gall far into groups; cannot shoot close | Close to the job of the Mortar Bloom |
| B | Harpoon winch | Capstan harpoon gun + Hydra's stinging cell | Spears one vehicle, holds or drags it | The thread drum competes with the harpoon; holds a vehicle, as G does |
| C | Thorn organ gun | Ribauldequin + Paramecium trichocysts | One volley into infantry, reloads tube by tube | Looks more mechanical than the rest |
| D | Juice siphon | Greek fire siphon + contractile vacuoles | Short cone of digestive juice | The spray shows only as drips |
| E | Gas-spore projectors | Livens projector + Pilobolus | All tubes fire together, gas blankets an area, long regrowth | Low and very regular |
| F | Stinging barrage balloon | WWII barrage balloon + Noctiluca | Aircraft cannot pass its trailing lines | Tall and large on screen |
| G | Ring-snare jaws | Foothold trap + Arthrobotrys | Lies flat, snaps shut on a vehicle and holds it | Could hardly be hidden at this size |
| H | Glass hedgehogs | Czech hedgehogs + acantharian skeletons | No attack; vehicles cannot cross, creatures pass under | Passive and repetitive; all three beams only read with the stars leaned towards the camera |

## Only on a Nest

Proposal: **one per nest**, gone with the nest, asleep when the nest is cut off. All are drawn on the picked nest
("Cupped pegs").

| | Name | Historic device + organism | What it does | Weak point of the idea or sketch |
|---|---|---|---|---|
| A | Pop-up stingers | Maginot / Gruson disappearing turret + Vorticella | Spring out of the cups, shoot, snap back down | Needs a rule for when they can be hit |
| B | Rotifer flak | Flakvierling + rotifer crown | Anti-air | Barrels look like steel guns; does the job of ground F |
| C | Scale testudo | Roman testudo + coccolithophore plates | No weapon: shields close over the eggs under fire | Hides the egg count while closed |
| D | Pitch parapet | Machicolation + Stentor | Pours burning juice on whatever presses against the nest | Busiest outline; juice reads pink, not hot |
| E | Fog pots | WWII smoke generators + slime mould sporangia | Fog hides the nest and what hatches | Fog must stay thin over eggs and bowl |
| F | Listening dishes | British sound mirrors + diatom disc | No weapon: early warning of aircraft and hidden enemies | Reads as radar; close to the Nerve Knot's job |

## Suggested set

- **Ground:** A (long range), F (the only anti-air among the placed spines), G (stops a tank rush). Three jobs that the
  scythe and quill do not describe, and three outlines that cannot be confused.
- **Nest:** A (a weapon) and C (protects the eggs, which is what the enemy is after). A nest then asks a real question:
  fight back, or protect its eggs.

## What it would need in code (not checked in detail)

- The Nest is itself a building expansion ([PurpleDeathNest.md](PurpleDeathNest.md)), so a nest defence cannot simply be
  a second expansion on it. It would be a choice on the nest that adds parts and a weapon.
- The sketches replace some pegs or cups. The built nest mesh is one piece, so each defence needs its own parts or a nest
  variant.
- Ground spines need the same "growth per player" step as the rest of the base. G and B need a "held" state for
  vehicles, H needs to block vehicles but not creatures.

## Sketches

`Saved/PurpleFaction/concepts/defences/` (not in git): `sheets/ground.jpg` and `sheets/nest.jpg`, single pictures in
`ground1/` (A to D), `ground2/` (E to H) and `nest/`, each with `labels.txt` and `notes.txt`. `BRIEF.md` is the brief,
`sheets.sh` remakes the sheets.
