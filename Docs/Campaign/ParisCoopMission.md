# Paris co-op mission (design)

Status: first design and layout sketch A, 2026-12-24. Nothing is built in Unreal: no map, no scripting. The working title is
"Three Crowns".

- **Decided** marks the owner's picks. Everything else is a proposal, and every number is a starting value to tune.
- **(open)** marks what still needs the owner's decision. Section 12 collects those points.
- Related: [BerlinMissionFlow.md](BerlinMissionFlow.md),
  [PurpleDeathGrowthSystem.md](../Environment/PurpleDeathGrowthSystem.md),
  [SkirmishAI.md](../EnemyAI/SkirmishAI.md),
  [Coop_Design_Decisions_Multiplayer.md](../Multiplayer/Coop_Design_Decisions_Multiplayer.md),
  `DesignTexts/Lore.txt`.

## 1. The mission in one paragraph

Two players land on opposite banks of a dry Seine, with the broken Eiffel Tower lying across it between them. They fight
the Director of Harvest's troops for three landmarks, the crowns: the Tower, the Arc de Triomphe and Les Invalides.
Holding two of them wears down the Soviet hold on the city. What the players do not know is that the crowns are
containment stations. As the hold weakens, the Purple Death breaks out of the catacombs, one nest at a time, and swallows
ground that both sides are fighting over. When the hold reaches zero the Soviets break and the mother nest opens under the
Tower. The players split up to cut the arteries that feed it, then destroy it together.

## 2. Decisions (owner, 2026-12-24)

1. **Setting:** a post-apocalyptic Paris with a destroyed Eiffel Tower.
2. **Co-op map**, a bit smaller than Berlin, with objectives that differ from Berlin's.
3. **Core:** Three Crowns (fight the Soviet AI for three landmarks) plus the Purple Death rising from the catacombs.
4. **Win:** holding two of the three crowns drains the Soviet score. At zero the Soviets break and the mother nest opens
   under the Tower. Destroying it wins the mission.
5. **Nests:** a new nest bursts open each time the Soviet score passes 75, 50 and 25 percent.
6. **Story: Harvest's quarantine.** The Director of Harvest keeps the Purple Death sealed under Paris to study it. It ate
   the ground under one leg and the Tower fell. The crowns are containment stations.
7. **Crowns give one gift each:** the Tower gives sight, the Arc an artillery strike, Les Invalides healing and repair.
8. **Finale: three arteries.** The mother nest cannot be hurt while its arteries live. Nests killed earlier leave their
   artery already dead.
9. **Bonus: the last metro.** A Burrower group is trapped in a metro station and joins the players if they are reached
   before the second nest opens.
10. **A bridge between the two player bases** makes it easier to help each other. It carries infantry, team weapons and light
    tanks. Medium and heavy tanks cannot cross it.

The options that were not picked are in section 11.

### The story in the mission

- **Before:** Paris was never burned by Operation Svarog, so the Purple Death survived in the old quarries and catacombs under
  the city. Harvest sealed the shafts, built a station at each landmark to keep it sedated, and studied it. It kept growing.
  It hollowed out the ground under the Tower's river-side leg, and the Tower fell across the Seine.
- **What the players are told:** Harvest guards three stations in Paris and nobody knows why. Take them.
- **The turn (first nest, 75%):** the advisor understands that the stations were holding something in, and that the players have
  been switching them off.
- **The end:** the Soviets run. What they were guarding does not. The only way left is to kill the source.
- This builds on Act 1 of the lore: the Purple Death is alive, and somebody has been studying it for thirty years.
- **Radixite in an unburned city:** the lore says Radixite forms where atomic heat met the Purple Death. The Paris fields are
  therefore root veins that grew in from burned ground outside the city, and they stay toward the map's edges.
- `Lore.txt` says only that Harvest controls the food supply, and it does not mention Paris. The quarantine, the unburned
  city and the fall of the Tower have to be added there once the owner approves this text.

## 3. How it differs from Berlin

| | Berlin | Paris |
|---|---|---|
| Start | Quiet; the enemy does not know you are there | Open war from the first minute |
| Shape | One long push from east to west | Ground changes hands all match |
| Players | Two bases on the same side of the map | Opposite banks; light units cross between the bases, heavy tanks only by the Tower |
| Pressure | The alarm, then a response force on the base | The Soviets first, then a second enemy that attacks everyone |
| Finale | Hold a bunker until the data is out | Attack and destroy the mother nest |

Paris has no stealth, no alarm, no runners, no data hold and no rail response force.

## 4. Pacing at a glance

Target length: about 25 minutes on Normal.

| Phase | Rough time | Players | Soviets | Purple Death | Ends when |
|---|---|---|---|---|---|
| 0. Arrival | 0:00-1:00 | Location intro, briefing, one look at the Tower | Hold all three crowns lightly | - | Briefing ends |
| 1. Two banks | 1:00-6:30 | Deploy, harvest, each take the crown on their own bank | Build up, send first capture groups | - | Two crowns held |
| 2. The race | 6:30-10:00 | Hold two crowns, contest the Tower, look for the metro | Counterattack the crowns | - | Hold at 75% |
| 3. The seals break | 10:00-20:45 | One fights the growth, one holds the crowns; swap as needed | Weaker, more desperate | Three nests, at 75, 50 and 25% | Hold at 0% |
| 4. The heart | 20:45-25:00 | Split up to cut the arteries, then meet at the Tower | Broken; what is left retreats | Mother nest and its living arteries | Mother nest destroyed |

**How the times follow from the numbers.** The hold is 800 points. It loses 1 point per second with two crowns held and 2
with all three. If the players hold two or more crowns 75% of the time from 6:30, and all three for a quarter of that,
the average loss is about 0.94 per second. 800 points then take about 14 minutes, with roughly 3.5 minutes between the
nests.

**The last crown is spared.** Once the hold has begun to fall, the Soviets do not counterattack the only counted crown of
the players. A raid goes to the base of the player who holds it instead, so the other player can win a crown back. When a
Soviet crown falls, the rest of its garrison leaves and joins the next attack.

## 5. The map

### Size and shape

- **About 700 x 450 m**, 0.315 km2: 61% of Berlin's area (1000 x 520 m).
- Paris is squeezed the same way Berlin was: the landmarks keep their real directions, not their real distances.
- The long axis runs west to east and the Seine follows it through the middle.

### Layout sketch A (2026-12-24)

![Paris layout A](ParisCoopMission_layout_A.png)

The players start in the east and the Soviets in the west: each player meets their own crown first, and the Tower lies
between the two sides. Files, generator and checks: `MapDesigner/ParisCoop/` in the game project (see its README).

Drives for medium and heavy vehicles, measured on the sketch:

| From | To the Tower | To the Arc | To Les Invalides |
|---|---|---|---|
| Player 1 (south) | 376 m | 578 m | 220 m |
| Player 2 (north) | 405 m | 208 m | 555 m |
| Soviet HQ | 343 m | 353 m | 500 m |

- **Helping each other:** infantry, team weapons and light tanks cross the Concorde bridge, 275 m from one HQ to the other.
  Medium and heavy tanks drive 763 m around by the Tower. A quick rescue is always possible, but the heavy armour a player
  sends to the other bank is gone for a while.
- The bridge also lets light tanks reach the partner's crown: 430 m for Player 1 to the Arc, 375 m for Player 2 to Les
  Invalides. The drives to the Tower do not change.
- The Soviets can use the bridge too, with infantry and light tanks, once they reach a player base.
- Les Invalides is 147 m further from the Soviets than the Arc, so Player 2's crown will be attacked more. Garrisons and AI targets
  should even that out.

### Rules for the layout

Positions along the 700 m axis, measured from the west edge. Layout A keeps every rule below.

| Place | Position |
|---|---|
| Soviet HQ | 65 m |
| Tower | 300 m |
| Arc / Les Invalides | 390 m / 430 m |
| Player 1 HQ / Player 2 HQ | 642 m / 594 m |

- **The Tower is contested:** the Soviets are only a little closer to it than the players.
- **Fair to both players:** the stump stands on the south bank, which favours Player 1. The Tower's capture circle therefore
  sits where the wreck meets the quay, and the driving distance from the two player HQs to it may differ by at most 10%.
  Player 2's route runs over the wreck.
- **The growth never reaches a player base.** A nest reaches 90 m, so each entrance lies on the west side of its crown. The
  mother nest reaches 110 m and its surges stop at 150 m from the stump, which leaves more than 100 m to a player base.

### Places

| Place | Role |
|---|---|
| **Eiffel Tower** | The middle crown. The four legs and the first floor still stand on the south bank. Everything above lies north across the river, and tanks can drive along it. |
| **Arc de Triomphe** | The north bank's crown, on a rise with avenues running into it. Long sight lines: tank and anti-tank ground. |
| **Les Invalides** | The south bank's crown, a walled court under a broken dome. Close quarters: infantry ground. |
| **The dry Seine** | Black sludge between quay walls, crossed by three bridges (the Tower wreck is one). A 5 m firm strip and quay stairs carry infantry only: a flank route with poor cover. Vehicles cannot enter it. |
| **The Bir-Hakeim bridge** | The only sound bridge left, 10 m wide, near the Soviet base in the west. With the Tower wreck it is the only crossing for medium and heavy tanks. |
| **The Concorde bridge** | A cracked bridge between the two player bases, open from the start. Infantry, team weapons and light tanks only; its damage has to show why. |
| **Catacomb entrances** | Three shafts under Harvest seals, one about 70 m from each crown, visible from the start. |
| **The metro station** | A collapsed station in the quay wall east of the Tower, reachable from both banks. Home of the trapped Burrowers. |

- Both players must be about equally far from their own crown.
- The lore says most water has boiled off and rivers were choked by purple algae, which is why the Seine is a dry bed with
  a dark stain, not a river. It also saves a water surface.
- Each player gets a Radixite field and a metal field near the start, on the map's edge. More metal (rubble, rail and Tower
  steel) lies toward the middle, so growing means taking risks.

### The Tower

- Real size for reference: about 125 m wide at the base, first floor at about 57 m, about 300 m tall without antennas. At full
  size the wreck alone would fill more than half of the map's short side.
- **Proposal: about 60% scale**: a stump about 75 m wide and 35 m high, and a fallen part about 145 m long over a riverbed about
  70 m wide.
- The stump must not hide units from the camera. Check this in the grey-box, before any modelling.
- The wreck is one walkable route. Holes in the lattice are closed by collapsed floor plates, so navigation stays
  simple.

## 6. Rules: the crowns

- **Capture:** infantry or vehicles inside the circle (12 m radius), 12 seconds uncontested. An enemy in the circle blocks it.
  These are the existing supply point values.
- **Team-owned:** a crown taken by either player counts for both.
- **The Soviet hold:** one shared bar, 800 points.

| Crowns the players hold | Loss per second |
|---|---|
| 0 or 1 | 0 |
| 2 | 1 |
| 3 | 2 |

- The hold never recovers. Losing crowns costs time, not progress.
- **Swallowed crowns:** once growth covers more than half of the circle, the crown counts for nobody and cannot be captured.
  Clearing it gives it back to whoever held it.
- **The Soviet HQ can be destroyed.** That ends Soviet training and takes 200 points off the hold at once. If this skips
  past a nest threshold, the nests open 60 seconds apart instead of together. A nest still waiting when the hold reaches
  zero opens at once, with a living artery.

### Gifts

| Crown | Gift while held |
|---|---|
| Eiffel Tower | Sight over a circle of about 120 m around the stump, for both players |
| Arc de Triomphe | One artillery strike per player every 3 minutes, anywhere the team can see |
| Les Invalides | Units of both players within about 40 m slowly heal and repair while out of combat |

- A gift stops when the crown is lost or swallowed.
- The Soviets get no gifts at first. If the AI turns out too weak, giving it the Arc's strike is the first thing to try.
- The strike hurts the growth like any other explosion, so the Arc is also the best crown for fighting nests.

## 7. Rules: the Purple Death

The base rules come from [PurpleDeathGrowthSystem.md](../Environment/PurpleDeathGrowthSystem.md): basic infantry dies in
about 4-6 seconds in full growth, hazmat infantry is immune, vehicles corrode slowly, explosions and fire push it back,
and a killed nest's growth withers. Paris adds:

- **Where a nest opens:** at the entrance beside the crown the players have held longest, never the same entrance twice.
  The three nests therefore cover all three crowns by the end.
- **Warning:** 30 seconds before it bursts, the ground shakes, purple light leaks from the entrance and the minimap
  marks it.
- **Speed:** the front moves about 0.5 m per second and reaches at most 90 m from its nest. From an entrance 70 m away it
  swallows a crown in a little over two minutes if nobody stops it.
- **Never on a base:** no nest can reach a player's start area.
- **It attacks everyone.** The Soviets lose men and crowns to it too. Luring them into it is a valid tactic.
- **Killing a nest** takes about 10 Panzer IV hits. Its growth withers and it never comes back.
- **Leaving nests alive** is allowed, but they keep growing, and each one leaves a living artery for the finale.

### Counters every team must have

The German hazmat squads are armoury unlocks and flame vehicles are training choices, so a team can arrive with neither.
Ordinary tank and artillery fire must therefore be enough to beat a nest. Flame and hazmat units make it faster but are
never required.

### The mother nest

- It opens under the Tower's stump when the hold reaches zero, after a short cinematic. Its growth reaches about 110 m.
- **Three arteries**, thick pulsing veins above the ground, run from the three old nest sites to the Tower.
- **While one artery lives, the mother nest takes no damage.** The minimap shows the arteries that are still alive.
- **Nest killed earlier:** its artery is dead from the start.
- **Nest still alive:** its artery is alive. Cut it by shooting a weak spot about halfway along it (about 5 Panzer IV
  hits). Killing the nest cuts it too. A cut artery never heals.
- **The heart** takes about 30 Panzer IV hits. Every 40 seconds it sends out a surge that pushes the growth 20 m forward, up to
  150 m from the stump, so a team that killed every nest still has a real fight.
- The third nest opens about 3.5 minutes before the end, so most teams should face at least one living artery.

### The last metro (bonus)

- The station gives off a faint radio call from the start; the minimap marks it once a player unit comes near.
- **Reach it with infantry** and hold the entrance for 20 seconds. The Burrowers come out and each player gets one squad.
- **It fails when the second nest opens** (about 13:30). The station is swallowed.
- The Burrowers know what is under the city. Reaching them before the first nest gives the players an early hint of the turn.

## 8. Win, loss and co-op rules

- **Win:** the mother nest is destroyed.
- **Loss:** either player's HQ is destroyed, as in Coop_Berlin.
- No other way to lose and no time limit.
- Lobby, colours, factions, pause, cinematic votes and disconnects work as in Coop_Berlin.
- Slots stay host = 1, guest = 2, Soviet AI = 3.

**Why it needs two players**

- Three crowns and two armies: someone always has to move.
- Each player starts with one crown that is easy to reach and none that is safe.
- From the first nest on there are two jobs at once: holding the crowns and fighting the growth.
- Light forces can rush to a partner in trouble; heavy tanks have to be committed to one bank.
- The finale first pulls the players apart to cut arteries, then brings both armies together at the Tower.

## 9. Mission stages

These follow the owner's mission rules: one `UMissionBase` Blueprint per stage, a flat `Missions[]` array, each stage started
by its own trigger, waits through `ScheduleSingleCallback`.

| # | Stage | Plate | Starts | Completes |
|---|---|---|---|---|
| 0 | `Mission_CoopParis_Arrival` | - | Map start | Briefing ends |
| 1 | `Mission_CoopParis_KeepHQs` | MAJOR "Both HQs must stay alive" | Arrival done | Never; fails the mission |
| 2 | `Mission_CoopParis_ThreeCrowns` | MAJOR "Hold two crowns", with the hold bar | Arrival done | Hold at 0 |
| 3-5 | `Mission_CoopParis_Nest` (three children) | BONUS "Destroy the nest" | Hold passes 75, 50, 25% | Nest dead |
| 6 | `Mission_CoopParis_SovietsBreak` | - | ThreeCrowns done | Short cinematic ends |
| 7 | `Mission_CoopParis_MotherNest` | MAJOR "Cut the arteries", then "Destroy the mother nest" | SovietsBreak done | Mother nest dead: win |
| 8 | `Mission_CoopParis_LastMetro` | BONUS "Find the source of the radio call" | Arrival done | Burrowers freed; fails when the second nest opens |

When the Soviets break, their AI stops training and attacking, and the surviving units retreat west, off the map.

## 10. What exists and what has to be built

"Exists" was looked up in the code, assets, docs and project notes on 2026-12-24. Nothing was run or tested for this list.

| Part | Exists | Missing |
|---|---|---|
| Crowns | `ASupplyPoint` has capture, flag, minimap icon, some networking, and a capture-only mode (`bRunsSupplies` off) | Swallowed state; landmark versions; the start-owner setting only allows 0-2, while the co-op AI is player 3 |
| Soviets take crowns | `USkirmishSupplyCaptureComponent` captures and recaptures points | It sends one free unit at a time and at most two; crowns need real attack groups and garrisons |
| The hold | - | Score, bar on both screens, reconnect state |
| Soviet HQ destroyed | Not looked up: what the skirmish AI and the co-op layer do when the AI loses its HQ | The -200 rule and the end of training |
| Soviets weaken and break | `UEnemyRetreatController` does scripted retreats | Fewer attack groups after each nest; the AI stopping for good; the final retreat |
| Purple Death | Design only | Steps 2, 3 and 5 of its plan (simulation, ground look, fighting) at the least; building, foliage and detail steps can follow |
| Purple Death in co-op | Not covered in its design | Host decides; the guest gets nest, damage and wither events, and the state on rejoin |
| Soviet AI and growth | Not covered in its design | Avoid it, burn it, or walk into it on purpose |
| Harvest as the enemy | `EEnemyDirector::DirectorOfHarvest`; Harvest versions of the T-34E, T-34/85, T-34/100, SU-100 and SU-122 | Check which units have no Harvest version and fall back to the standard one |
| Crown gifts | Barrages (`GA_Barrage`, `GA_LargeBarrage`) and recon flights (`GA_GerReconFlight`) exist as global abilities | Giving them to both players while a crown is held; a healing area |
| Mother nest and arteries | - | Both, on top of the growth system |
| The last metro | The Berlin Burrower squad type and Blueprint | The station, the rescue stage, a Paris look and voices if wanted |
| Counter units | Flame Hetzer, Puma, Panzer III and Jagdpanther; German hazmat squads; Soviet hazmat squads | Flame weapons must also damage the growth itself, not only units |
| Co-op layer | Lobby, mission host, journal, arrivals, films, pause, rejoin | 82 of the 136 source files under `Game/Coop` mention Berlin, and the stage folder and lobby map list are fixed to it. The shared parts have to be separated first |
| Light-only bridge | Separate navmeshes for infantry, light, medium and heavy tanks; Frozen Lake already blocks ground per class with `NavAreaMeta_SwitchByAgent` areas | The same area for the Concorde deck. Width alone cannot do it: the agents are only 2.4, 3.2 and 4 m wide. `ATankMaster` defaults to the light class, so check every medium and heavy vehicle's setting. Not looked up: which class team weapons, harvesters and HQ trucks use |
| Paris art | City ruin, bridge and underground packs | Tower wreck, Arc, Invalides dome, Paris facades, catacomb entrances, Harvest station equipment, metro station |

### Build order

1. **Growth prototype** on a small test map: one nest, tanks and flamers pushing it back, two players connected. **Decision
   point:** is fighting it fun, and does it hold its performance budget? If not, the mission changes before any art exists.
2. **Layout sketch** (A is drawn), then a grey-box map with a block Tower. Check the camera and the distances.
3. **Crowns and the hold** on the grey-box, against the Soviet AI. Playable without the Purple Death.
4. **Nests**, then the break, the arteries and the heart. The last metro comes after these.
5. **Paris art**, starting with the Tower.
6. **Voice lines, cinematics, balance.**

Steps 1 and 2 do not depend on each other.

### Risks

- **The growth system is the largest piece of work** and both the nests and the finale rest on it.
- **Two enemies can overwhelm a team.** The Soviets should weaken as the hold drops: fewer attack groups after each nest.
- **Stalemate.** A team stuck on one crown makes no progress. If tests show this, let the Soviet attacks ease off while the
  players hold fewer than two crowns.
- **Performance.** Growth, a large lattice wreck and three armies can be in view at the Tower at once. That is the worst case to
  measure.

## 11. Options not picked (2026-12-24)

Kept so that they are not proposed again by accident, and because some may suit another map.

| Question | Not picked |
|---|---|
| Core objective | Two Banks (each player silences the battery shelling the other); Bring Her Down (break the Tower's four legs in pairs); Iron Harvest (race Forge for the Tower's steel); Last Metro as the main mission |
| How the halves combine | Crowns alone win; nests unlock crowns; both goals in any order; race against the growth; crowns as burners |
| What wakes the nests | All from the start; a timer; deaths near an entrance; a Soviet weapon; holding too many crowns |
| Story | Forge's scrapyard; Shield's last outpost; the struck city; a race to an empty city; the Allies' last stand |
| Crown reward | Score only; weapons against the growth; income; fixed guns; faster abilities |
| Finale | Straight assault; drop the Tower on the heart; mark it for a rocket strike; truce with the last Soviets; burn and run |
| Bonus | Seal an entrance early; the fuel depot; the Demeter pod; the tank hall; none at first |

## 12. Still open

1. **Lore:** the owner's approval of "The story in the mission" (section 2) before it goes into `Lore.txt`.
2. **Layout A:** the owner's approval (section 5).
3. **Numbers per difficulty:** the hold, growth speed, Soviet strength, arrival forces and start resources.
4. **Names:** the mission title and what the hold bar is called on screen.
5. **Briefing and advisor lines**, including the line for the turn at 75%.
