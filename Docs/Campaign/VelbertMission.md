# The Works That Never Was (campaign mission, map `Ger_Velbert`)

Status: being built since 2026-12-28. The owner picked the idea and layout **C, "Three lies in a row"**
(`MapDesigner/MissionIdeas/decoy/out_C/look.png`, `decoy_C.layout.json`, `gen_decoy.py` function `C()`). Everything marked *(proposal)* is
the orchestrator's choice so that the work can start; it lives in one data asset or in text that can be taken out.
Build rules and ownership: [VelbertBuild.md](VelbertBuild.md).

## 1. The mission in one paragraph

Night, 1976, the Rottberg near Velbert on the south edge of the Ruhr. In the old hammer mills of the dry Deilbach valley the resistance
repairs tanks and needs more time to move out. The Director of Shield searches the valley from the air, and his howitzers shell whatever
looks most like a base. In 1941 a fake steelworks stood on this hill to draw the bombers away from Essen. The player lights the lie
again, loses it, lights the next one further east, and the guns follow. At the end an inspection column looks at the ruins and drives home to
report that the resistance is dead. It must get home alive.

**Identity: win by losing in the right place.** Every stage asks: what does he see from up there?

Real history used: the Krupp decoy site on the Rottberg (1941-44): shed roofs, chimneys, a gasometer of wood and roofing felt, a small train on
a ring track, lights and fires, run from a bunker that still stands. Nothing here conflicts with `Source/DesignTexts/Lore.txt`; the heat
photographs in the observation post serve Act 3 (Radixite reaches for heat).

## 2. The one rule: glow

The map has four places that can glow: the workshop valley (with the headquarters) and the three lies.

- A place glows by what is lit in it. Each number is in the data asset *(proposal)*: workshop valley lit 60, dark 5; a lie: 20 for the ring
  lights and the train, plus 20 for each standing, lit dummy (up to four). Units that fire do not count.
- A **spotter plane** crosses about every 100 s; its line is announced 25 s before. It reports every place that it passes within 120 m
  and that glows. The guns take the brightest reported place in their range and fire one salvo 20 s later.
- **The player must see why.** From the report until the shells land, the target wears a mark in the world (a ring on the ground where the
  shells will fall) and on the tactical map, with the seconds left. Nothing goes into the main HUD.
- **Blackout** is a switch of the player: valley dark, but the buildings in the blackout zone stop producing while it is on. It can be
  thrown at any time and takes 3 s.
- Guns: range 305 m, measured from each gun. From the 1st place they reach the workshop (288 m) and lie 1 (258 m), from the 2nd lie 2 (233 m), from the 3rd
  lie 3 (175 m). The 2nd place also reaches lie 1 (294 m) and the 3rd also lie 2 (277 m), but these have fallen by then: a fallen lie does not glow, so it
  is never reported and never shelled. The guns can therefore only hit the workshop, the lie of the stage or a burning fire basket.

## 3. Stages (about 35 minutes)

| Stage | Starts | What happens | Ends |
|---|---|---|---|
| **1 Dark start** | begin play: film, short tour | Base in the south-west, workshop beside it. Flight 1 at 3:00 crosses the workshop and teaches the blackout. Light garrison at the control bunker | the control bunker is taken |
| **2 Lie 1** (Rottberg) | bunker taken: the panel wakes up | Two dummies stand, two plots are empty; the player raises dummies for a price and switches the lie on. Flight, salvo, first Shield attack from the north | lie 1 is believed dead |
| **3 Lie 2** | the guns limber up and drive to the 2nd place | Lie 2 stands between the ravines. The broken bridge can be mended (7 to 12 m) so that tanks get there; forward base ground at the south foot. Second attack over north bridge 1 | lie 2 is believed dead |
| **4 Lie 3** | the guns drive to the 3rd place | Lie 3 on the guns' own road. Third, heaviest attack over north bridge 2 | lie 3 is believed dead |
| **5 Let them go home** | 60 s warning | The inspection column (6 vehicles) drives the north road, climbs lie 3, looks, and leaves by the east edge | the column has left = **victory** |

**Believed dead** *(proposal)*: each lie has a conviction of 0 to 100. A destroyed dummy gives 15, a wreck of any vehicle inside the ring 10 (at most
40), Shield troops alone in the ring 2 per second. At 100 the lie falls: everything that still stands burns, the train derails, Shield
reports the base destroyed. So the player defends with real troops, but not too well. If the lie has no standing dummy left and nobody
fights there, conviction still rises by 1 per second: the mission can never stand still.

**The column.** It does not shoot first, and no unit of the player fires at it by itself. It collects clues: a direct attack on it (at
once 3), the workshop lit (1 per flight or 1 per 20 s), a player unit within 45 m of its road that it can see (after 10 s
in sight; then 15 s in sight do not count *(proposal)*, so that a player who hears the warning can still move the unit away). Three clues break the lie.
The strip lies on the ground from the announcement on, 60 s before the column: it climbs the third hill over the only ramp, so an army up there must
step aside and must not go home. While a unit is seen, both maps mark the place.
Only an attack the player means counts as one: an attack order on a vehicle of the column, ground fire or a grenade aimed within 15 m of one of its
vehicles (weapons with a bigger blast: the blast and 5 m), a strike ordered since the announcement within 25 m of its road, his mine on it *(proposal)*. A shell that was meant for somebody else, whoever fired it, takes nothing from the column. While its first vehicle is up
the hill, the others wait at least 65 m *(proposal)* from the last place of the howitzers.

**The lie breaks** (three clues, or the howitzers were destroyed): Shield knows, and the film says which of these it was: shots, a light in the valley, soldiers
somebody saw, the canvas (only when the column stood at it), or the guns. A full division enters from the north and goes for the
workshop. No instant defeat: hold the workshop for 6 minutes until its tanks drive out = victory with a smaller reward.

**Defeat:** the headquarters is lost, or all three mills are destroyed.
**Reward** *(proposal)*: 4 blueprints per standing mill, 4 more when the lie held.

**Start** *(proposal, 29 December)*: 1500 Radixite, 800 metal, 400 vehicle parts, instead of 600 / 200 / 100. Both complete runs without gifts were lost with the
smaller start. The prices stay as everywhere. With the larger start one
scripted game each was won, lie held and lie broken; nobody has played it by hand.

**The workshop gives tanks back** *(proposal, 29 December)*: a player who starts with four units cannot earn tanks in time, and the story is about a workshop
that repairs them. Every standing mill that is lit adds 1 repair point per second; dark or destroyed mills add nothing, so a blackout costs time.
At 900 points (three lit mills: 5 minutes) a repaired tank drives out of the yard and belongs to the player, at most six in one mission: Panzer IV, StuG, Panzer IV, Panther, StuG, Panther.
Only types that the player's division knows; otherwise the nearest one it has. A tank that is ready while the column is on the map stays in the yard and comes
when the column is gone or the lie is broken; the limit counts delivered tanks. Progress is part of every checkpoint. It is shown at the mills in the world and on the tactical map, not in the main HUD.

**No dead end at the bunker** *(proposal)*: when the bunker is not taken, fewer than two soldiers are left and nothing can train a squad for 90 s, one rifle
squad comes to the headquarters, once in the mission. The advisor reports it.

## 4. On the side

| Place | What it gives |
|---|---|
| Ammunition road (north-west edge to the 1st gun place) and later the moving guns | A truck shot at the ambush spot takes shells from the next salvo: 6 shells, minus 2 per truck, at least 2 |
| Observation post (south-east, medium garrison) | Every coming flight line is shown 60 s earlier, and what the spotter would report. On its wall: heat photographs of the same hill, one per year |
| Broken bridge | Mended for a price; tanks reach lies 2 and 3 without the north road |
| Bomb graveyard (south-east corner) | Duds of 1943; hidden find, one short text |
| Purple Death | One mechanic of its own, designed by the agent `death`: `Docs/Environment/VelbertPurpleDeath.md` |

## 5. Measured on the layout (route lengths of a medium tank)

HQ to workshop 153 m, to the control bunker 293 m, to lie 1 332 m, to lie 2 586 m, to lie 3 817 m for small vehicles and 1126 m for tanks while the
bridge is broken (396 m from the forward base once it is mended). Ramps 13 m wide, footbridges 5 m for infantry only. While the player
holds hill 1, no medium or heavy tank reaches the workshop from the north except by the long way round of about 1084 m.

## 6. Tone

Krupp and the decoy were run with forced labour around them in the real war: no worker barracks, no cheerful nostalgia, no Krupp name or
rings on any object. The 1941 trick is a tool, not a glory. No Nazi emblems. The residents of Velbert and Langenberg left long ago;
their houses are empty. Shield is dangerous, not stupid: he falls for it because he wants to go home.
