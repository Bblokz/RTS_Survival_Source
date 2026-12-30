# The Purple Death on Ger_Velbert: the fire baskets

**The only line the player reads:** *"Light a fire basket, and his guns dig up the Purple Death."*

The map has one rule: what glows gets shot at. So here the player can light something that nobody lives in. In 1941 the decoy had fire baskets far from
the sheds, to pull the bombs into the empty field. Beside three of them lies a canister of 1945 ("Project Demeter: Wheat Defoliant"): the lie once fooled
one plane too many. It is too deep and too thick for tank guns. A howitzer salvo opens it, and only Shield has howitzers.

## Ideas that were weighed

| Idea | Verdict |
|---|---|
| **A. Fire baskets**: a lit basket outshines the lies; the salvo tears the canister beside it; growth lies across the way of the attack | **Chosen.** The rule of the map itself, the player decides place and moment, costs a salvo that the lie needed |
| B. Canister among the duds of the bomb graveyard, salvo lured there (the seed) | No. 543 m from the nearest gun place, the guns reach 300 m; nobody fights there |
| C. Canisters inside the rings of the lies; a salvo on the lie may free one | No. Chance instead of choice; punishes lighting the lie, the thing the player has to do |
| D. The growth eats the dummies (wood and felt are its food) | No. Would take part in "believed dead" and make a lie fall for nothing |
| E. It creeps up the dry Deilbach towards every light | No. Closes the footbridges and stairs, and "it wants heat" is an Act 3 secret |
| F. A shot-down spotter plane or an ammunition truck brings it | No. Truck cargo is Warsaw's idea; without the plane the rule of the map stands still |
| G. Nests that wake up with each fallen lie | No. That is Paris, and it punishes the plan of the mission |

## What happens

1. **Light.** A button per basket on the control panel. It is free, burns 220 s and glows 120 (a full lie is 100, the workshop 60). It burns magnesium: a cold white
   point with pale smoke, 3 m up, not to be taken for an amber lamp or a red tar fire. The canister lies plainly beside it from the start.
2. **Report and salvo.** The next flight on that hill's line reports it; 20 s later the shells fall there and not on the lie. That salvo gives no conviction. Any salvo whose middle lies
   within 35 m opens the canister, also when the basket was just put out.
3. **Warning, 10 s.** The torn canister hisses, and a wet black knot swells out of it.
4. **Growth.** It runs out to **18 m**: about 4 m/s for the first 12 m, then 3 m/s (the data asset says 1.4; the growth code triples and doubles it
   near a source); black briars up to 3 m high stand up behind the front.
5. **End.** It starves **120 s** after it opened, dries from the middle and leaves the husk. Each canister works once.

| | At (cm) | Lies across | Leaves free |
|---|---|---|---|
| 1 | 22400, -12400 | first attack, before the ramp of hill 1; lane w1 runs 36 m through it | Radixite field 3 (48 m from its middle; the harvester's way stays 52 m off) |
| 2 | 22400, 8200 | second attack, before the ramp of hill 2; w2 passes its edge, 29 m | the corner of the north road (24 m off) |
| 3 | 24600, 30800 | third attack, at the foot of the ramp of hill 3; w3, 49 m | gun place 3: 30 m from its edge; a salvo reaches 24.8 m at most |

**The choice.** A salvo on the lie makes the lie believable; a salvo on the basket kills an attack. Too early, and the growth is dry before they come.
Too late, and it eats whoever holds the foot of the ramp. **For both sides:** infantry dies in about 6 s, hazmat is immune, a tank that drives through loses 50 to 135 of
864, one that stays about 9 a second, a harvester 10 a second of its 360.
**Never in the way for good:** it does not block navigation, it ends by itself, and `EndAll` clears the road for the inspection column.
**Different:** Paris has nests with a boss, Warsaw has an accident of the food trucks. This is a trap that the player sets with the enemy's own guns.

## Three places, three stories (round 6)

| Site | Blueprint | What happened there | Canister | Basket |
|---|---|---|---|---|
| 1 | `BP_VEL_DemeterSite_Wagon` | the farm wagon with fuel for the baskets tipped over on its way from the road | flat, at the end of a furrow | tall |
| 2 | `BP_VEL_DemeterSite_Orchard` | sparks burnt the orchard: rows of dead fruit trees with lime-washed trunks, one torn out | upright in a crater | low |
| 3 | `BP_VEL_DemeterSite_Shelter` | the shelter of the fire crew, iron vault and sandbags | through its roof | leaning |

**The one sign of danger:** a claw of thorn canes closed over the canister, and dark roots that run out 6 m like a star. It is the growth's own bark and thorns, so what the player sees before is what
comes out later. It is part of the whole canister's mesh and goes when the canister is torn. The dead canister in the graveyard has no claw: nothing left in it.
Wagon and trees are own actors (parent `VelbertLivingProp` of `living`): tanks crush them, shells break them. The shelter is solid. The rule, the places and all numbers are unchanged.
Tools: `dth_sites.py` (models), `dth_paint_sites.py`, `sites_layout.py` (where things stand), `build_sites.py`, `make_placement_r6.py`. The meshes hold the ground heights of their site: if terrain
changes the ground there, run `dth_sites.py` and `build_sites.py` (`S_AGAIN=1`) again.

## The skin on the growth (from the installation of round 8 on)

While a growth is open, a skin lies over the ground tiles of the growth code: wet, dark, veined, torn at the edge. Everything that hurts lies under it; what reaches further out is harmless.
- `VelbertDeathCover` (skin) and `VelbertDeathRoots` (roots round the edge). The shape of the edge is written once, in `VelbertDeathCoverShape.h`; `build_cover.py` copies it into `M_VEL_DTH_Cover`, so build the material again after a change there.
- `CoverMaterial` in `DA_VEL_PurpleDeath` is the switch: empty means no skin and no roots.
- The first drawing of the material on a computer shows grey slabs for about 1.5 s. So the part `SkinWarmUp` of `BP_VEL_DTH_DeadCanister_Bare` draws it from map start, far under and far above the map. The bounds of that actor therefore span about 1 km each way: never seat it by its bounds.
- The growth's `BurstDust` is made for daylight and is a white cloud at night.
- Measure with `cover_cost2.py`, look with `scripts/slabs_*.txt`. The tests `RTS.VelbertDeath.Skin*` need a renderer (`GPU=1 tests.sh`).

## For the next one who works on it

- Code `Source/RTS_Survival/Environment/Velbert/Death/`, assets `/Game/RTS_Survival/Blueprints/Environment/Velbert/Death/`, numbers `DA_VEL_PurpleDeath`,
  tools `Source/Tools/VelbertMap/death/` (models, textures, sounds, assets, test scripts), sources `V:/RR_Velbert/death` and `V:/RR_Velbert/blender/death`.
- It uses the growth code of Paris (`Environment/PurpleDeathGrowth`) and the bloom, footing and fire rule of Warsaw (`Environment/Warsaw/Death`) unchanged.
- Mission calls: `V:/RR_Velbert/death/mission_request.md`. Tests: `RTS.VelbertDeath`. Console: `VEL.Death.Light|Salvo <1-3>`, `VEL.Death.End`, `VEL.Death.Report`.
