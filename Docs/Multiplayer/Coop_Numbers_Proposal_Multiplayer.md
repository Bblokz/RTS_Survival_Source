# Berlin co-op numbers for the first play-test

Use one Soviet army and one attack limit for the whole map. On Normal with Balanced AI, eight minutes of quiet allow **96 combat value** at home. At the alarm, **192** can be committed against the team. A full Normal Reichstag wave costs **148**, leaving **44** for everything else.

These are proposed limits, not free troops. Keep single-player data untouched. All prices below are per whole squad, crewed weapon, vehicle or aircraft. Count a crew and its gun once.

## 1. Combat value (CV)

**CV = training point cost × role adjustment, rounded to the nearest integer, halves up.** Use 1 for the adjustment unless listed otherwise. Training points already put Soviet infantry and armour on one scale. A T-34/76 costs as much as five PTRS squads.

The cost column comes from the two switches in [EnemyTrainingHelpers.cpp](../../RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyTrainingHelpers/EnemyTrainingHelpers.cpp). Compare [EnemyAITechLevel.cpp](../../RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyAITechLevel/EnemyAITechLevel.cpp) for actual training tiers. The table includes reserves and scripted options too. A price never unlocks a unit.

Each name in a row gets the stated value. **~** marks an estimated cost in equivalent points. Adjustments are design estimates. Never use the helper's error fallback of 10 as a real price.

| Soviet squads and weapon teams | Cost | CV each | Reason where adjusted |
|---|---:|---:|---|
| Mosin | 3 | 3 | |
| Okhotnik (ordinary PTRS), Hazmat Bazooka, Hazmat Engineers | 4 | 4 | |
| Dyakonov | 5 | 5 | |
| ROKS3 PPSH | 6 | 6 | |
| Korovin Assault | 7 | 7 | |
| Armored Mosin | ~5 | 5 | Skirmish drop option, allow two more than Mosin for protection |
| Large PTRS, Large Mix Basic, Red Hammer | 10 | 10 | |
| Red Hamer PTRS, Large Mix T2 | 12 | 12 | |
| Toxic Guard, Ghosts of Stalingrad | 15 | 15 | |
| Kvarc77, Tucha12T | 25 | 25 | |
| Cortex Officer | 30 | 30 | |
| Maxim, DShK, 53-K 45 mm | 8 | 8 | |
| ZiS 57 mm, 80 mm mortar | 10 | 10 | |
| 120 mm mortar | 12 | 12 | |
| ZiS 76 mm, Bofors | 15 | 15 | |
| BS-3 100 mm | 22 | 22 | |
| KS-30 130 mm, M1938 122 mm | 35 | 35 | |
| ML-20 152 mm | 38 | 38 | |
| B-4 203 mm | 45 | 45 | |
| Medic | ~4 | 2 | Half credit for keeping fighters alive |
| Bailed-out tank crew | ~3 | 0 | No extra wave slot for survivors |

| Soviet vehicles and aircraft | Cost | CV each | Reason where adjusted |
|---|---:|---:|---|
| MS-1 | 8 | 8 | |
| BA-12, BA-14, GAZ-MM 72-K | 10 | 10 | |
| BT-7, BT-7-4, T-26 | 10 | 10 | Berlin uses BT-7 for BT-5 |
| T-70, T-70F, T-50, BTR-152A, SU-76 | 12 | 12 | |
| T-28, T-28F | 15 | 15 | |
| T-34/76, T-34 AA | 20 | 20 | |
| T-34E, SU-122, BM-13 Katyusha | 25 | 25 | |
| T-34/76 L, T-34/85, SU-85, T-35, KV-1 (L-11), KV-IS | 28 | 28 | |
| T-34/100, SU-85 L | 30 | 30 | |
| SU-100 | 35 | 35 | |
| KV-2, KV-1E, KV-1 Arc | 40 | 40 | |
| T-44/155 | 42 | 42 | |
| T-44/100 L | 45 | 45 | |
| IS-1 | 50 | 50 | |
| IS-2, SU-152, ISU-152 | 55 | 55 | |
| ISU-130, KV-3 | 60 | 60 | |
| SMK | 70 | 70 | |
| IS-6 | 75 | 75 | |
| IS-3, IS-3 Flame, KV-5 | 100 | 100 | |
| Zil Ammo, Zil Fuel, Soviet Tanker | 10 | 2 | One fifth for field support, never use as extra firepower |
| T-34 Harvester, ZIL Radio expansion truck, unarmed transports including cargo Pe-8 | — | 0 | Count the delivered troops only |
| Il-2 Sturmovik (Sturmovic) | ~20 | 20 | One medium tank's threat for a strafe and hunt |
| Yak, MiG-21 | ~12 | 12 | Light vehicle equivalent for air cover |
| Su-2, Su-2 Attack, Pe-2 | ~20 | 20 | Use the Il-2 estimate for tactical strikes |
| Bombing Pe-8, including 4×1000 and 1×3000 | ~40 | 40 | One KV-2 equivalent for a heavy bombing pass |

Use the base type for Forge and Shield variants, including the last train's armoured IS tanks. Revisit only if the variant changes the fight materially. Additional aircraft rows cover possible AI support, without adding flights to Berlin.

### Player costs and a cross-check on the scale

[FTrainingOption](../../RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h) identifies a type and subtype. TrainingMenuManager looks up the resource map described by [FUnitCost](../../RTS_Survival/UnitData/UnitCost.h). The asset prices were unavailable. An empty arrival cost says nothing about replacement cost.

The [Strike AI](../../RTS_Survival/Enemy/Skirmish/StrikeDivisionSkirmishComponent.cpp) prices a Pz III J at 9 and a Panther D at 16. Use **2 CV per German vehicle point** as a first estimate so the III J sits just below a 20 CV T-34/76. Use Soviet team equivalents for infantry and guns. These are comparison prices only.

| Arrival unit | Cost basis | CV | Reason |
|---|---:|---:|---|
| Pz III J | 9 | 18 | German anchor |
| Pz III J Commander | ~11 | 22 | Allow 4 CV for command support |
| Pz IV F1 | ~9 | 18 | Short gun trades anti-tank reach for infantry damage |
| Pz IV F1 Commander | ~11 | 22 | Same command allowance |
| Wespe | ~8 | 16 | Indirect fire on a vulnerable hull |
| Sd.Kfz. 251 mortar | ~6 | 12 | Comparable to the 120 mm mortar |
| Jagdpanzer IV/70 Siege | ~14 | 28 | SU-85 equivalent, retain the exact Siege class |
| PaK 38 | ~10 | 10 | ZiS 57 mm equivalent |
| Scavengers | ~3 | 3 | Rifle squad, no credit for future salvage |
| Pz I Harvester, deployed HQ | — | 0 | Economy and deployment only |

## 2. Turn a single-player composition into two shares

1. In separate co-op data, resolve the original difficulty, extras, random choices and wave number first. For a complete difficulty list use just that list. Sum its CV as V. The target is **ceil(7 × V / 5)** once per composition on every difficulty, including Ironman.
2. Keep every original unit. Add one of each combat vehicle type in descending CV that fits the remaining gap. Break equal prices by original list order. This keeps the leading armour and its support together.
3. If more than 12 CV remain, repeat that pass while a vehicle fits. Finish with squads in original order, cycling one of each. For infantry alone, cycle from the start. For vehicles or aircraft alone, repeat the pass and close any small gap with the cheapest eligible type. Stop immediately at or above target.
4. Use only types present in the resolved group. Never duplicate a named leader, final train boss or noncombat carrier. If only a unique combat unit is present, fill with ordinary escorts from that difficulty's pool. Zero CV needs no additions.
5. Limit a single departure to **20 ground units, 10 per HQ**, or **12 per patrol**, or **5 strike aircraft**. Respect smaller pad, train, supply and formation capacities. Send overflow in paired follow-up groups at least 30 seconds apart as space opens. Keep the same total and never scale a follow-up again.

The 12 CV cutoff leaves a light vehicle's worth of room for infantry. If closing with squads would overflow the departure, first try the smallest eligible vehicle that covers the gap. Small, uniform groups can overshoot 40% because half a tank cannot fight.

Split the finished force by minimum absolute CV difference, then smallest headcount difference, then closest mix of types. Keep at least one vehicle and one squad per side when available in pairs. Alternate who receives the larger share, starting with player 1. Keep squads intact and split before dispatch so both routes launch together.

### Three Reichstag waves from the C++ defaults

[BerlinReichstagWaveData.cpp](../../RTS_Survival/Missions/Berlin/Reichstag/BerlinReichstagWaveData.cpp) supplies the original lists. P means Okhotnik, H means Hazmat Bazooka, 76 and 85 mean T-34 variants, SU means SU-76. Each number before a name is a count.

| Difficulty | Original | V → target | Add in order | Result |
|---|---|---:|---|---:|
| Normal | 3 P, 2 H, 3 76, 2 SU | 104 → 146 | 1 76, 1 SU, 1 P, 1 H, 1 P (+44) | 148, 15 units |
| Hard | 3 P, 2 H, 3 76, 2 85 | 136 → 191 | 1 85, 1 76, 1 P, 1 H (+56) | 192, 14 units |
| Brutal and Ironman | 3 P, 4 H, 3 85, 2 KV-1, 2 KV-2 | 248 → 348 | 1 KV-2, 1 85, 1 KV-1, 1 P (+100) | 348, 18 units |

| Wave | HQ A | HQ B |
|---|---|---|
| Normal | 2 P, 1 H, 2 76, 2 SU = **76** | 3 P, 2 H, 2 76, 1 SU = **72** |
| Hard | 3 P, 2 H, 1 76, 2 85 = **96** | 1 P, 1 H, 3 76, 1 85 = **96** |
| Brutal | 1 P, 2 H, 2 85, 1 KV-1, 2 KV-2 = **176** | 3 P, 2 H, 2 85, 2 KV-1, 1 KV-2 = **172** |

On NewToRTS the three T-26s and three BT-7s with 3 P and 2 H cost 80. Add one of each tank and three squads for 112. This is the lowest full wave the pressure limit must accommodate over time.

### Other Berlin sources

| Source | Apply the same rule this way | Why |
|---|---|---|
| Central, North, South | Scale each patrol independently at its original start. Normal 2 P, 2 BT-7, 1 76 costs 48. Add one 76 for 68 against a target of 68. | Each route still has its own tank-loss and runner behaviour. |
| Eight minutes without alarm | At 480 s send one intact surviving patrol to each living HQ. Choose the closest pair in CV. With only one patrol split its survivors if possible, otherwise send the lone unit to the less threatened HQ. With none, send none. | This scripted exception creates no new units and does not itself sound the alarm. |
| South air pads | Berlin first flight 90 s, then 240 s ±10%. Normal 2 P, 1 H, 2 BT-7, 1 76 costs 52. Add 1 76 and 1 P for 76 against 73. Use four pads in successive loads, skip replacement while the patrol lives. | Scale the payload once across pads. At alarm hand survivors and subsequent patrols to the AI. |
| Forge, strongpoints and timed reinforcements | Scale each spawned combat list once. Keep local defenders on post. Leave fixed scenery, buildings and already placed actors alone. | A spawn can defend without becoming a second attack. |
| Reichstag | First due 120 s after alarm, repeat every 120 s ±10% while the factory stands. | Preserve route and factory counterplay. |
| Runway | First due at alarm +120 s. Original aircraft 1/2/2/3 become 2/3/3/5. Keep 6 s take-off gaps and 360/300/240/180 s between sorties from flight end. | Split aircraft between HQ sectors. One extra aircraft is the smallest possible increase on NewToRTS. |
| Heavy battalion | Roll the original 6/8/10/13 tanks at 110/90/70/60 s per tank. Scale the rolled list once at muster, stage extras with the release and split by CV. | Preserve the first threat time and the original heavy pool. |
| Rail counterattack | Keep preparation 150/150/120/90 s, 3/4/5/6 waves, 70/60/60/50 s gaps. First wave rolls 6–8/9–12/10–13/12–15 units, then adds 1/1/2/2 each wave before scaling. | Count the last IS-1 on Hard or IS-2 on Brutal and Ironman once in V. Keep it on its own flatcar. Split after unloading. |

Four-number sequences follow NewToRTS, Normal, Hard, Brutal. Ironman uses Brutal here. These are native starting values or [documented Berlin settings](../Campaign/BerlinMissionScripting.md), not a live asset read. See [rail defaults](../../RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackSettings.cpp), [sorties](../../RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieData.cpp) and [muster](../../RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMusterData.cpp).

## 3. One army before detection, one pressure limit afterwards

Each cell gives **CV (rough units)**. Divide by 12 for a mixed force, roughly one T-34/76 plus one PTRS squad per 24 CV. A heavy column will be much smaller. Neither table grants income or bypasses training time.

### Undetected army at minute 8

| Difficulty | Balanced | Aggressive | Defensive | Steamroller |
|---|---:|---:|---:|---:|
| NewToRTS | 72 (6) | 60 (5) | 96 (8) | 84 (7) |
| Normal | 96 (8) | 84 (7) | 120 (10) | 108 (9) |
| Hard | 120 (10) | 108 (9) | 144 (12) | 132 (11) |
| Brutal | 144 (12) | 132 (11) | 168 (14) | 156 (13) |
| Ironman | 156 (13) | 144 (12) | 180 (15) | 168 (14) |

Start at half the cell. Add one eighth of the cell at minutes 2, 4, 6 and 8, rounding the cumulative limit down. Stop there. Normal Balanced goes **48 → 60 → 72 → 84 → 96**. The eight-minute check marks the end of growth so waiting quietly cannot build an unlimited ambush.

- Count all living mobile AI combat units, home guards, escorts, garrisoned teams and paid training orders. Reserve CV before accepting a batch. Train only what fits, refund the reservation on cancellation and replace losses within the limit.
- Leave scripted patrols and fixed mission guards outside this cap while independently controlled. Absorbed troops count immediately. Keep any excess alive and stop further orders until there is room. Replace Reichstag scripted training with the one AI trainer network.
- Allow one home refinery, local harvesters, repairs, power, research, barracks, factories and a crane within the Reichstag base. Count existing buildings toward limits. Allow walls and up to **2/3/4/5/5** additional armed positions by difficulty, plus one for Defensive. Count armed wall mounts and pits. This closes the static defence loophole.
- Hold at most **40 unspent training points** before detection, enough for a KV-2. Pause excess training income at that ceiling. No remote outposts, scouts, raids, pursuit beyond home, supply capture or retake, offensive drops, long-range bombardment or strike orders. Local defence cannot borrow patrols.

### Shared attack pressure at the alarm

| Difficulty | Balanced | Aggressive | Defensive | Steamroller |
|---|---:|---:|---:|---:|
| NewToRTS | 144 (12) | 168 (14) | 120 (10) | 132 (11) |
| Normal | 192 (16) | 216 (18) | 168 (14) | 180 (15) |
| Hard | 252 (21) | 276 (23) | 228 (19) | 240 (20) |
| Brutal | 408 (34) | 432 (36) | 384 (32) | 396 (33) |
| Ironman | 432 (36) | 456 (38) | 408 (34) | 420 (35) |

Start a fresh clock at the alarm. Add the amount below at **+4, +8 and +12 minutes**, then stop. A late discovery always starts in the first column of time. The pre-alarm army cap ends, while normal supply and production limits continue.

| Personality | CV per step | Normal at alarm / +4 / +8 / +12 | Reason |
|---|---:|---|---|
| Balanced | 36 (~3) | 192 / 228 / 264 / 300 | Medium pushes with infantry left at home |
| Aggressive | 24 (~2) | 216 / 240 / 264 / 288 | More early room for light raids, smaller late army |
| Defensive | 24 (~2) | 168 / 192 / 216 / 240 | Strongest home guard, fewer flankers |
| Steamroller | 60 (~5) | 180 / 240 / 300 / 360 | Each step eventually funds another KV-3's worth of pressure |

The Brutal jump accommodates the 348 CV Reichstag list. Ironman adds only 24 CV because its native bonuses already include a veterancy rank. The [difficulty defaults](../../RTS_Survival/Enemy/Skirmish/Difficulty/SkirmishDifficultyBonusSettings.cpp) raise income from 1× to 1.75× and attack size from 1× to 1.4×. Apply those to ordinary AI decisions only, then enforce the limit. No second multiplier on scripted units or caps.

[Personality defaults](../../RTS_Survival/Enemy/Skirmish/SkirmishDecisionTree.cpp) guide what fills the room. Keep build focus and tech restrictions. At 14 passive training points per minute before difficulty and harvesting, Normal can plausibly reach 96 by minute eight if production survives.

### When several attacks are due

1. Transfer surviving ground, air-pad and trained patrols once at alarm. Cancel old orders. Count already advancing or engaged troops immediately. Hold the rest at home. No automatic mass rush.
2. Charge full CV from commitment, including reserved spawns, marching columns, raids, offensive drops, sorties and supply assaults. Release on death, cancelled spawn, aircraft exit or confirmed return to home duty. A change of orders or a wounded squad frees nothing by itself.
3. Give the oldest due script first claim, breaking ties in favour of mission trains, then sorties, musters and repeating waves. Reserve room for scripts due within 30 seconds before sending an AI attack. With both HQs alive, keep each side near half and below 60% of the team limit. Charge a raid to the sector it threatens.
4. If a pair cannot fit, admit smaller paired groups, keeping the remaining CV pending. Never send half the attack to just one living player while both HQs stand. Hold the next train until the previous one clears. Keep one pending repeat per source, pause its timer and resume from actual release. Never discard a mission wave or count waiting troops as defeated.
5. With one HQ left send both shares there under the same team limit. If a patrol is already over budget at takeover, allow no new attack until room opens. A stuck group must return or be recovered before its CV can be reused.

For example, Normal Balanced has 192 at +120 s. Three Il-2s and the full Reichstag wave need 60 + 148 = 208. Send one plane to A and two to B. Hold one P and one H per side. That commits 20 + 68 to A and 40 + 64 to B, exactly 192. Release the remaining 16 together when room opens. The documented Normal march alone took about 230 seconds.

## 4. Each player's opening

Round **0.60 × the entire arrival list** to the nearest whole unit, halves up, excluding the HQ. Reserve two slots for harvesters first. Keep a commander, one line tank, one salvage squad, one PaK and each column's distinctive support. This avoids rounding every singleton away.

| Faction | Centre | North | South | Units retained | CV retained |
|---|---|---|---|---:|---:|
| Strike Division | 1 Pz III J, 1 III J Commander, 1 Wespe | 2 Pz I Harvesters, 1 Scavenger squad | 1 PaK 38, 1 Sd.Kfz. 251 mortar | 8/13 | 81/136 (60%) |
| Breakthrough Doctrine | 1 Pz IV F1, 1 IV F1 Commander | 2 Pz I Harvesters, 1 Scavenger squad | 1 PaK 38, 1 Jagdpanzer IV/70 Siege | 7/11 | 81/140 (58%) |
| Italian faction | 1 Pz IV F1, 1 IV F1 Commander | 2 Pz I Harvesters, 1 Scavenger squad | 1 PaK 38, 1 Jagdpanzer IV/70 Siege | 7/11 | 81/140 (58%) |

[Arrival selection](../../RTS_Survival/Missions/ArrivalForce/MissionArrivalForceData.cpp) gives Strike its own list and all other factions the same fallback. The [Berlin authoring script](../../Tools/BerlinMap/mission/build_arrival_force.py) supplies the original counts and Siege override. Use each player's own selection even for duplicate factions.

| Grant once on HQ deployment | HQs | Harvesters already included above | Radixite | Metal | Vehicle parts |
|---|---:|---:|---:|---:|---:|
| Each player, every difficulty | 1 | 2 | 600 | 200 | 100 |
| Team total in separate economies | 2 | 4 | 1,200 | 400 | 200 |

Use [Berlin's full mission grant](../Campaign/BerlinMission.md) with matching HQ storage and no profile resource cards. Send both harvesters to their owner's crater. Full resources let each player choose a first build despite the smaller escort.

## 5. What to test first

Run ten paired Normal games with the same seeds for each change. Swap host and guest starts. Repeat the worst overlap on Brutal and Ironman.

| Least certain number | Record | First change to try |
|---|---|---|
| Both openings worth 81 | Time to clear one identical Normal patrol and losses with no new production | If one faction loses over 15 CV more on average, retest the Siege and Wespe prices in 4 CV steps before changing the lists. |
| 96 home CV and 40 banked | Trigger at minutes 4, 8 and 16. Compare mobile defenders and first two minutes of launches. | If waiting from 8 to 16 adds over 20 attacking CV through instant replacements, cut the bank to 20. |
| 192 pressure and 20-unit departures | Track travel time, actual simultaneous HQ contact and oldest pending script. | If scripts wait over 120 s in half the games, check blocked routes first. With clear routes and no HQ losses, try +24 pressure. |
| Il-2 at 20 and small-group rounding | Compare HQ damage and harvesters lost with and without the first sortie. | If aircraft alone kill both harvesters at either start in three games, try 30 CV per aircraft and stagger take-offs by 12 s. |
| 60% sector ceiling and Steamroller growth | Record CV reaching each HQ over three waves, then repeat with early and late alarms. | If one HQ takes over 65% twice in succession, swap the next heavy share. If both collapse only after +8, try +48 per Steamroller step. |
