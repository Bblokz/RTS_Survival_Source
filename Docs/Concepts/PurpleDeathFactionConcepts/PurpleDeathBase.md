# Purple Death: base building

Design, 30 December 2026. Built so far: [the Heart](PurpleDeathHeart.md), as a building that beats; the rest of its work is not. Units: [PurpleDeathFaction.md](PurpleDeathFaction.md). Merging:
[PurpleDeathMerging.md](PurpleDeathMerging.md). The growth as it works today: [ParisPurpleDeath.md](../../Environment/ParisPurpleDeath.md).

## The idea in three sentences

The base is living ground. You plant nests to spread it, and the same nests carry the eggs that every new creature hatches from.
So one purchase gives land, production and a place to deliver resources, and one kill by the enemy takes all three away.

## Decided (owner, 30 December 2026)

| Question | Decision |
|---|---|
| What is the base? | **Living ground.** Organs (the buildings) may stand on any ripe growth of your own. |
| What does your ground do? | Your creatures are safe and faster on it. It hurts enemies at **half the Paris strength**. Wild growth of a mission stays its own side. |
| How does it spread? | **You plant nests** at the edge. Each spreads its own circle and then rests. |
| What does it live on? | **The same three resources** as the other factions, brought in by a harvester system. |
| What is the harvester? | **A new grazing creature.** The Reclaimer stays the wreck worker. |
| How are units born? | **From eggs.** Each nest has a few eggs that come back slowly. More nests = more land and more eggs. |
| An organ loses its ground or nest? | It **sleeps at once, and after about 20 s starts to starve** (loses health). |
| Defence | **Spines you place** on ripe ground, for resources: the finished scythe and quill of Paris. |

Everything below is a proposal until the owner confirms it, including every number.

## Buildings and what they unlock

Strike Division has 12 nomadic buildings, and its production is split by weight: infantry, light vehicles, medium, heavy, air. The Purple
Death has 8, split by **how a creature hunts**. No organ trains anything itself: it unlocks creatures for the eggs of all nests.

| Building | What it is for | Unlocks | Strike Division spreads this over |
|---|---|---|---|
| **Heart** | Start, first storage, 3 eggs, widest ground | Grazer, Reclaimer, Crawlers. Burster once any other organ lives | Headquarters, part of Barracks and Refinery |
| **Nest** | Ground, 2 eggs, delivery of crystals, metal and wrecks | Nothing | Gamma Facility (build radius), every factory's queue, refinery drop-off |
| **Stomach** | More storage; slowly turns radixite and metal into vehicle parts | Nothing | Refinery, Metal Vault, their converter and smelter |
| **Host Womb** | Takes over what belongs to the enemy | Latcher. Crawlers may turn infantry into Husk Squads. A wreck that a Reclaimer brings here becomes a Husk Tank | Nothing like it |
| **Worm Well** | Hunts from below | Root Runner, Burrower, Lasher | Mechanized Depot and Light Forge, loosely |
| **Glass Kiln** | Grows black glass and horn: armour and siege | Ram. Quill Walker and Mortar Bloom need the Nerve Knot too | Medium and Experimental Factory |
| **Cloud Chimney** | Hunts through the air | Spore Fog, Purple Swarm, Rust Swarm, Carrier | Airbase |
| **Nerve Knot** | Researches strains (upgrades); feels enemies that walk on your ground | Opens the late creatures | Communication Center and Armory |

That covers all 16 picked units and the new Grazer.

- **Two creatures need no egg.** Husk Squads come from infected infantry, and Husk Tanks from wrecks. Both cost the enemy something first.
- **Energy:** none. Living ground does what power does for the Germans.
- **Order:** Heart, first nest, then Stomach, Host Womb or Worm Well in any order. Glass Kiln needs a Stomach. Cloud Chimney and Nerve Knot need one
  organ that unlocks creatures. A Ram around minute 7 stays possible, as the merging document expects.
- **One of each is enough.** A second organ of the same kind is only a spare, because eggs set the pace and not the number of organs.

## The heartbeat

Decided (owner, 30 December 2026): **the Heart really has to beat like a heart.** The first seven sketches (A to G) had no chambers to squeeze, so they are dropped.

One beat, at rest 45 a minute (1.33 s):

| Time | What moves |
|---|---|
| 0.0 s | Forechambers clench ("lub") and push the main chambers full |
| 0.2 s | Main chambers squeeze, shorten and wring ("DUB"); the forechambers fill again |
| 0.25 to 0.5 s | A bulge runs down the great vessels into the ground |
| 0.45 to 1.0 s | A low swelling runs outward through the living ground |
| 0.7 s | Main chambers spring open, a little past their resting size, and fill slowly |

What the beat can tell the player (proposal):

- **Health:** faster under attack, uneven below about a third of its health, one last long squeeze when it dies.
- **Hatching:** one extra hard beat.
- **Connection:** each nest swells once when the ground wave reaches it. A nest without living ground to the heart does not swell, so both sides see that it is cut off.

In the game this can be movement in the material (weight and delay stored per vertex, one shared clock), without a skeleton. Eggs and cups must move as one piece.
The mother nest of Paris already has a two-beat sound.

## Eggs

| | Heart | Nest |
|---|---|---|
| Eggs it can hold | 3 | 2 |
| Time for one to come back | 25 s | 45 s |

- The eggs stand visibly on the building, so both sides can count them. An empty nest looks empty.
- **Look, picked by the owner:** tardigrade egg B, something stirs inside and the skin tears into four rags. Pale means ready, dark means growing.
  The game version is `UPDEggComponent`: [PurpleDeathEgg.md](PurpleDeathEgg.md).
- **Hatching:** select one or more nests, click a creature. It uses the free egg nearest to the rally point, and costs resources. The egg swells on the ground
  beside the nest and can be shot; then the resources are lost. Cancelling gives everything back.
- **Price in eggs:** one for small and middle creatures (a pack of six Crawlers is one egg), two for Ram, Quill Walker and Mortar Bloom.
- **No free eggs left?** The order waits in line, so nobody has to click again when an egg returns. The panel shows one number for the whole base, such as 5/9.
- Eggs only return up to the limit. A full nest wastes time, which rewards steady hatching.
- **Planting a nest costs resources but no egg**, so a player without eggs can always recover.
- **How it scales:** heart alone about 2.4 eggs a minute, with four nests about 7.7. Early on eggs are the limit, later resources are.
- **Merging:** a hatched creature was paid for, so it may be merged once, as the merging rules allow for "a legitimate nest birth".

## Ground

- A nest reaches about 28 m and the heart about 45 m (today's headquarters radius). At Paris speeds a nest needs about half a minute to fill its circle.
- **Ripe** = covered for 10 s and still living. Organs, spines and nests need ripe ground; a nest may stand on the outermost ring.
- Full-grown ground rests and costs next to nothing to compute. Only new nests and holes make it move.
- **Cramped maps and water:** the ground flows round obstacles and stops at water. The placement preview shows the land a nest will really win, not a circle.
- **Two Purple Death players:** whoever covers a spot first holds it. The fronts stop against each other. The same goes for wild growth: it neither joins
  nor hurts your creatures, but you cannot build on it.
- The player's ground swallows no houses or vehicles in the first version.

## The first ten minutes

1. **0:00** Heart with three eggs. Hatch two Grazers and a pack of Crawlers.
2. **1:30** Plant a nest beside the crystals. It is the shorter trip, two more eggs and safe ground at once.
3. **3:00** First real choice: Host Womb (use the enemy's losses), Worm Well (raid from below) or Stomach (longer economy, earlier Glass Kiln).
4. **6:00** Three nests. One is far forward, where creatures hatch close to the fight. It is also the easiest to lose.
5. **10:00** Second and third organ, spines at the pass, and the first merge.

## What the enemy does about it

| Attack | Result |
|---|---|
| Shell or bomb the ground | A hole that closes by itself after about 12 s. Organs in it sleep meanwhile. |
| Kill a nest | Its eggs are gone, its ground withers, and organs that stood only on that ground starve after 20 s. |
| Shoot eggs | The resources of that creature are lost. |
| Hunt Grazers | Income stops, as with any harvester. |
| Hazmat infantry | Walks on the ground unharmed. |

A new nest saves a starving organ if it covers it in time. **Losing the heart** does not end the game while a nest lives; a new heart can grow from a nest, at
a high price. That keeps the rule the same as for the other factions as far as the mission allows it.

## Spines

Scythe (close, both kinds of target) and quill (35 m, both) on ripe ground, for resources only. Without ground they sleep and starve like organs. Tusks and lancets stay
with the wild nests. Paris rules that make wild nests hard (returning roots, emergency roots, clench) do not apply here.

**Glass Kiln** (owner, 30 December 2026): one large spine that helps defend the building is part of it, not an expansion. **Picked: B, Horn bow**,
out of four sketches: two horns with a cord on its back shoot an 8 m spine at vehicles, then the next one grows. See [PurpleDeathGlassKiln.md](PurpleDeathGlassKiln.md).
It sleeps when the Kiln sleeps.

## Harvesting

- **Grazer:** slow, soft, defenceless. Grazes radixite and metal and brings them to the nearest nest, heart or Stomach. How full it is must be visible from the game camera.
- Real models to sketch from: *Difflugia*, an amoeba that builds a shell from grains (the load sticks to its back); *Stentor*, a trumpet mouth; a rotifer with two grinding wheels.
- **Reclaimer:** wrecks for vehicle parts, or for a Husk Tank at the Host Womb.

## What this needs in code

| Part | State today |
|---|---|
| Spreading, holes, regrowth, withering, rows for co-op | Built |
| Growth hurts no creatures of the Purple Death | Built |
| Scythe and quill, models and attacks | Built, but tied to a nest of the wild growth |
| Reclaimer brings wrecks to an own nest or drop-off | Built; "own" means the one owner of all growth |
| **Growth per player** | **Missing, and first.** One owner per map now. Each source needs an owner, and damage, speed and targets must ask for it |
| Room for enough nests | At most 32 sources per map. Four players with a heart and seven nests each fill it, with nothing left for wild growth. Raise it |
| Eggs, hatching, organs that sleep and starve, placement on ripe ground | Missing |
| Grazer | Missing: design, model, harvesting |
| Enemy AI that plants nests and hatches | Missing |

Suggested order: growth per player, then nest and eggs with Crawlers only, then Grazer and Stomach, then one unlocking organ, then the rest, then the AI.

## Open points

1. Burster, Mortar Bloom and Root Runner were picked as creatures that leave growth behind, but nests are now the way to spread. Proposal: they leave **loose patches** that
   hurt enemies, wither in about 20 s, and never carry eggs or organs.
2. Half damage of the ground may still be too strong against infantry factions; test it first with Crawlers only.
3. Which of the seven sketches for each building.

## Sketches

Seven per building: `Saved/PurpleFaction/concepts/buildings/sheets/` (not in git).

All 56 were drawn on 30 December 2026. **Picked so far: Heart H, Worm Well F, Host Womb G, Stomach E, Glass Kiln D, Cloud Chimney C, Nerve Knot A, Nest E. All eight buildings have a pick.** Suggested set, chosen so that no two buildings look alike from above:

| Building | Suggested | Second | Avoid |
|---|---|---|---|
| Heart | **Owner's pick, 30 December 2026: H, Living heart** | K, Caged heart | A to G, they cannot beat |
| Nest | **Owner's pick, 30 December 2026: E, Cupped pegs**, with light and movement as version B, Lit cups. Game version: [PurpleDeathNest.md](PurpleDeathNest.md) | A, Bullseye of waves | C, looks like a flytrap |
| Stomach | **Owner's pick, 30 December 2026: E, Trumpet bowl with bead gauge** | A, Slipper with filled chambers | D, a tank goes in, as at the Host Womb |
| Host Womb | **Owner's pick, 30 December 2026: G, Opened star capsid**, with more emissive light | D, Toothed clamp ring | B, looks like a creature |
| Worm Well | **Owner's pick, 30 December 2026: F, Three leaning flask necks**, moving as version B, Swallowing. Game version: [PurpleDeathWormWell.md](PurpleDeathWormWell.md) | G, Fissure with plaited lips | C, reads as a mound |
| Glass Kiln | **Owner's pick, 30 December 2026: D, Horn garden**, with the built-in Horn bow (spine sketch B) | E, Iris over the pit | F, black on black |
| Cloud Chimney | **Owner's pick, 30 December 2026: C, Sheaf of net columns**, moving version C, Swaying sheaf with deep red thread (`07_cloud_chimney_motion/`) | G, Pile of bellows bags | A, looks like mushrooms |
| Nerve Knot | **Owner's pick, 30 December 2026: A, Woven vein tower**, moving version C, Listening feelers (`08_nerve_knot_motion/`) | C, Three listening collars | D, looks like a tree |

**Heart, second round (moving clips):** `Saved/PurpleFaction/concepts/buildings/01_heart_beat/clips/`. H, Living heart. I, Star pump (canals and dome take turns). J, Wringing tube
(the squeeze runs from end to end). K, Caged heart (stiff horn, soft heart). The owner picked H.

For the models: radixite is amber (the Heart and Nest sketches show green bits), and footprints must include or shorten the roots, which reach 15-17 m on the Host Womb and Worm Well.
