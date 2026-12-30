# Purple Death | Merge

**Milestone 1 accepted for single-player play on build 17**

Crawler packs can feed a Ram or Quill Walker. Both combinations passed the input run and all 58 automation tests passed. The Walker held contact for 60 seconds over 31,600 samples with no drift. A shoved donor returned and paid once. The merged Walker completed the same 25 m move after Tripwire as the plain control. Stopping distances differed by 0.50 cm at normal speed and 4.80 cm at 30 Hz. The orchestrator accepted the grafts through growth, walking, bracing and firing. See `Saved/PurpleFaction/merge/done/lead_solo_accepted_17.txt` and `done/lead_m1_tests_11.txt`.

**Build 23 passed the first three co-op cases on protocol 32.** Two local game processes ran with 2% packet loss and 15 ms lag per process. Each player fed both host types across the two runs. Each run matched all 24 payments to Crawler removals. The guest saw the Gift card at six paid and no payment appeared ahead of removal. After guest loss the host also took control and paid once from the guest's pack. The combined suite passed 444 of 444 tests. The forward Contend run also passed. Twelve distinct Crawlers paid once each toward one Ram. See `Saved/PurpleFaction/merge/design/m1_two_computers.md` for evidence and runner warnings.

**Build 24 passed all 446 combined automation tests.** StartFeed, ContendReverse, CastReverse and Return at Nine passed on all endpoints. The returning guest can continue a feed that started before its new local clock. Selection and the progress bar after return still need a picture. The guest saw each release in CastReverse. A rendered Fan impact remains unverified. In forward Cast, the guest passed and the host test compared the raw clock with a deadline rounded to milliseconds. The corrected test and the live wire spring need a rerun.

The first Crawler appeared without breaking the guest's tracked cohort of 100 soldiers over 1,953 frames in a 300-soldier run. This checks presentation state. The rendered check remains open. In hostile fog the guest saw Tripwire disappear and reappear during one 6.6 s cast, then stay gone after expiry. See `Saved/PurpleFaction/merge/lead/suites_24.log` lines 1960 and 7685, `done/lead_second_round_24.txt` lines 1 to 4, `done/lead_continuity_24_pass.txt` line 1 and `done/lead_tripwire_24_pass.txt` line 1.

**Build 26 compiled with the new Gift effects.** The player keeps the thin aiming guides. After the order, Tripwire grows a tendon between forked stakes. A spring whips it apart at the crossing. An untouched wire sinks quietly. Breach Fan raises ivory talons through wet ridges on the confirmed release. The mesh remains where the cast landed as the host moves. All five packages passed import readback. The combined suite passed 449 of 449 tests without a crash. Forward Cast passed on both endpoints. The live spring and both picture rehearsals stopped in the test fixtures. Rendered soldier continuity, guest impact, warm sand and Paris pictures, and the real-cursor UI check remain open. Additional species, peer trades and second-seat play await review.

**Built in milestone 1.** Under `Source/RTS_Survival/Units/PurpleDeath/Merge/`, `Core/PDMergeRules.cpp` tracks payment, ripening and recovery. `Core/PDMergeSubsystem.cpp` records original members for three training callbacks and the test scenario. `Gifts/PDMergeGiftQuery.cpp` uses local overlaps for Breach fan and Tripwire. A crossing outside both samples can still be missed after a teleport or long hitch. `View/PDMergeViewSubsystem.cpp` drives the donor lunge and graft. The cook directory is in `Config/DefaultGame.ini:138`. The orchestrator imported seven art packages and eight card textures in headless DebugGame. The orchestrator saved DT_PDMerge from the six-row CSV with zero import problems. ImportedTable, ImportedCards and ImportedMesh passed. Both initial map runs stopped at the missing base-unit spawner rows. Build 05 added the missing rows in the test world. The earlier Ram deaths stopped after build 08 cleared opposing combat units in the test world. The Walker approach previously aimed at mid-body height. Build 11 uses the chassis footprint at ground level. In rehearsal 04 both hosts reached twelve at a fixed 30 Hz. At normal speed the Ram finished and the Walker stalled after one payment. See `Saved/PurpleFaction/units/spines/runs/pdmerge_rehearse_04.log:4334` and `Saved/PurpleFaction/merge/lead/map_free_04.log:3002,3677`. Build 12 passed this sequence. The earlier log lacks the samples needed to identify the precise cause of that stall. The saved training setup still needs verification. Cook and measured rendering costs remain open.

`Tests/PDMergeNetTests.cpp` and `Tests/PDMergeAITests.cpp` exercise wire formats, roster reuse and planner decisions in isolation. `AI/PDMergeAIWorld.cpp` connects the planner to strategic control and observed infantry. Mission reservations and actual match behaviour need verification. The orchestrator reports 67/67 co-op checks passed for the three base units.

The compiled `Orders/` and `UI/` code handles targeting, approach and retirement. The panel matches live orders by offer ID and host through `CopyPDMergeOrders`. Both ends of the gift command use `Command.Location`. The map scenario includes a Walker at 9/12. A pack of six queues Move → Merge → Move. The check requires the three Crawlers excluded from the offer to come within 4 m of the exit and three reinforcement places to close. `Tests/PDMergeGiftsContinuity.cpp` compares the native command, target, magazine, reload and brace across gift submission. Both build 12 rehearsals passed the Walker queue sequence. The rendered input fixture passed card activation and selection transfer. Real-cursor screenshots and a firing cadence comparison against an unmerged control remain open.

**Visual revision.** The initial Ram graft was too small at play distance. The approved Blender Ram now grows one pair of ivory hooks per quarter around a recessed Crawler cage. Keep the bone colour of the Ram and light thin red threads inside dark glass. The orchestrator imported SM_PDMerge_RamCrawler and its three materials. The three levels use 1,548 / 542 / 304 triangles with three sections each. See `Saved/PurpleFaction/merge/lead/import_ram_crawler.log:4200` and `Saved/PurpleFaction/merge/done/lead_m1_import_ram_03.txt`. DebugGame Editor build 13 compiled the fitted Ram view (see `Saved/PurpleFaction/merge/done/lead_m1_build_13.txt:1`). It mounts in body-bone space and interpolates five poses through the GraftGrowth material parameter. Build 13 passed all 56 automation tests. The Ram silhouette, red threads and smooth growth of the last pair passed the in-game review. Early frames showed a grey full-sized graft during partial growth. Build 15 introduced lighter horns and recessed joints. Its editor shader check left the graft invisible in the Ram comparison. Build 16 restores unconditional visibility when growth begins. See `Saved/PurpleFaction/merge/done/lead_m1_tests_07.txt` and `Saved/PurpleFaction/merge/done/lead_judgement_ram_pictures_02.txt`. The fifth Walker model passed Blender review. Its largest claws emerge last. The warm Ram comparison showed correct partial growth without grey frames. The paired import saved ten packages including SM_PDMerge_RamCrawlerIvory and SM_PDMerge_WalkerCrawler. The three levels use 1,548 / 542 / 304 triangles on the Ram and 1,770 / 674 / 332 on the Walker (see `lead/import_paired_grafts.log:4276-4277`). Both use three sections per level. The orchestrator accepted the finished Ram in the build 16 ivory 04 pictures. The knuckles match its flesh, the claws match its tusks and the threads read at play distance. The uncooked editor can show grey partial stages during the first shader compile. Keep the approved Ram unchanged. The orchestrator accepted Walker growth and walking clearance on build 16. The claws and cage stayed attached through twelve stride frames (Saved/PurpleFaction/units/spines/runs/pdmerge_walker_01). The bracing and firing pictures passed on build 17 (pdmerge_walker_02/s_fire.jpg). Defer the foot grooves and darker claw roots until another art pass. See `Saved/PurpleFaction/merge/done/lead_judgement_walker_r05.txt`.

**Asset checks.** The first imported mesh matched the offline cut in `art/crawler_graft_manifest.json` with 1,409 triangles in two sections up close, 594 in one at 30 m and 180 in one at 50 m. The same cut reproduced all eight card textures pixel for pixel. Check the trial notch at 720p, host clearance in motion and actual draw calls in game. The acceptance scrape and wire placement pluck are missing. Half growth, completion, cancellation and Breach fan use temporary sounds listed in `Source/Tools/PurpleDeathMerge/art/graft_art.md`.

## The rule in three sentences

Select the creatures you want to give up, press **Merge**, then click a stronger creature of your own.  
Feed it more of the same kind to see their signature part grow, one body at a time.  
Halfway you can use its trick once, and when the part is whole you can use it again after every cooldown.

**The decision is when to spend your screen.** A pack can cover a road, chase a gun or start a permanent change. After it goes in, that road is open. A wound does not make an expensive creature cheap. You choose the new organ by choosing the giver.

### One forty-minute match

* **Minute 7, the wall.** Six Crawlers could go round the wall. Instead you stop a Ram behind it. At three, a little cage pokes out between the plates. At six it looks back at you. You drive through and fire a fan of stings at the gun crew beyond. The cage goes dark. You have bought one breach, and lost six scouts.
* **Minute 19, the orchard.** A Quill Walker covers the long road. You bring a pack with four survivors, then a fresh six. The head grows on its shoulder. At ten you still have only one shot. Aim it at the near hedge while the quill faces down the road. Infantry cutting through the hedge trip the sting. The other player can wait it out or come from the far side. Feed two more and the four spare Crawlers walk away.
* **Minute 34, the counterattack.** The Ram has eaten its second pack. You could feed it two Lashers to pin a retreating vehicle. Instead you give it four Spore Fogs. A pale frill opens opposite the cage. Cast the screen over the crossing and the sting also goes on cooldown. The Ram reaches the far bank alone. The infantry there still matter.

## Who eats whom

Use the pick numbers in `PurpleDeathFaction.md:12–29`. Weight is how much tissue **one living body** supplies. A host needs its own weight **per gift**. Distinct tiers have distinct weights. Tier 1 is food only. Clouds have no stable back, a squad has no single body, a Burster is disposable and a Carrier needs its outline and underside free to show cargo. Each swarm or fog costs a whole living, orderable cloud. Particles and cast effects never count.

| ID | Living unit | Tier | Weight | Gift seats | Seat order and protected features |
|---|---|---|---|---|---|
| 1 | Purple Swarm | 1 | 3 | 0 | Give only |
| 2 | Rust Swarm | 1 | 3 | 0 | Give only |
| 3 | Spore Fog | 1 | 3 | 0 | Give only |
| 4 | Crawler | 1 | 1 | 0 | Give only |
| 5 | Burster | 1 | 3 | 0 | Give only |
| 6 | Latcher | 2 | 4 | 1 | `body` behind left shoulder, below head |
| 7 | Burrower | 3 | 6 | 1 | `spine_26` left, two rings behind jaws |
| 8 | Husk Tank | 4 | 12 | 2 | Hull growth root, rear deck left then right, clear turret and trailing roots |
| 9 | Husk Squad | 1 | 2 | 0 | Give only |
| 10 | Reclaimer | 3 | 6 | 1 | `spine_24` dorsal, between plates behind the carrying fan |
| 12 | Ram | 4 | 12 | 2 | `body` rear left then front right, clear jaw, star and moving fringe |
| 13 | Lasher | 3 | 6 | 1 | `spine_30` outside neck bend, clear stylet |
| 14 | Mortar Bloom | 3 | 6 | 1 | `body` forward left shoulder below tube, clear tail sac |
| 15 | Quill Walker | 4 | 12 | 2 | `body` left rear then right rear shoulder, below head sweep |
| 17 | Carrier | 3 | 6 | 0 | Give only |
| 19 | Root Runner | 2 | 4 | 1 | `spine_29` high on first exposed turn behind drill |

### Price of one finished gift

Read **across the host row**. Columns are givers. Numbers count bodies from empty, including individual soldiers. `–` forbids the pair. `1v` requires a strictly higher promotion on the receiving creature. `★` marks a different delivery of the same gift. There are 83 ordinary legal cells including the two stars, 24 conditional cells and 149 forbidden cells.

| Host ↓ | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 12 | 13 | 14 | 15 | 17 | 19 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – |
| 2 | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – |
| 3 | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – |
| 4 | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – |
| 5 | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – |
| 6 | 2 | 2 | 2 | 4 | 2 | – | – | – | 2 | – | – | – | – | – | – | 1v |
| 7 | 2 | 2 | 2 | 6 | 2 | 2 | – | – | 3 | 1v | – | 1v | 1v | – | 1v | 2 |
| 8 | 4 | 4 | 4 | 12 | 4 | 3 | 2 | – | 6 | 2 | 1v | 2 | 2 | 1v | 2 | 3 |
| 9 | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – |
| 10 | 2 | 2 | 2 | 6 | 2 | 2 | 1v | – | 3 | – | – | 1v | 1v | – | 1v | 2 |
| 12 | 4 | 4 | 4 | 12★ | 4 | 3 | 2 | 1v | 6 | 2 | – | 2 | 2 | 1v | 2 | 3 |
| 13 | 2 | 2 | 2 | 6 | 2 | 2 | 1v | – | 3 | 1v | – | – | 1v | – | 1v | 2 |
| 14 | 2 | 2 | 2 | 6 | 2 | 2 | 1v | – | 3 | 1v | – | 1v | – | – | 1v | 2 |
| 15 | 4 | 4 | 4 | 12★ | 4 | 3 | 2 | 1v | 6 | 2 | 1v | 2 | 2 | – | 2 | 3 |
| 17 | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – | – |
| 19 | 2 | 2 | 2 | 4 | 2 | 1v | – | – | 2 | – | – | – | – | – | – | – |

* **Strength** means higher tier. At equal tier only a more experienced host of a different species wins. Treat no promotion as −1. A tied level fails even if the host is healthier. The tie break lets the biggest creatures give too. Neither more health nor an existing gift counts as a promotion.
* Both must be live, deployed in the world, same owner and independently controllable. Reject a giver below 25% of its own max HP. At exactly 25% or more it gives full weight. A host at any positive health may risk it. Check each soldier separately. Show the eligible count before the click. No healing by donation.
* Reject copies, summons, temporary or free replenishment bodies, objective or scripted units, passengers, loaded carriers, units towing or carrying a wreck, units being reinforced, attached, burrowed, taking off or in forced motion. A Carrier must land empty to give. A legitimate nest birth or converted permanent Husk can give once. Tag the origin at creation. Unknown provenance stays ineligible until classified.
* A body with any paid progress or gift can never give. No copies of one gift on a host. Fill the first seat before starting the second. The first payment fixes the species and seat forever. No alternating donors within a seat. No sale, extraction, replacement, decay or inheritance of the giver's own orders, equipment or XP.
* `needed = ceil((capacity − paid) / giver weight)`. Consume only that many, discard excess weight on the last body. Two Bursters fill a four-point Latcher. Only one point of the second counts. A pack of six is one order, six separate risks. Four can fill a Root Runner and two stay selected. No split squad or remainder token.
* The matrix is derived, never a second editable allow list. At first release of the vertical slice only **4 → 12** and **4 → 15** are enabled. All other cells, including veteran trades between those vehicles, wait for the first review.

## The gift book

Each row buys **one aimed action**. No second autonomous weapon. A gift remains useful even on a host with no gun, turret, cargo bay or compatible locomotion. Use it from the surface, detached and unladen. The ground cursor previews exactly what will be hit. A host can aim away from its own target. Normal attacks keep their target. This lets a worker protect a retreat or a gun cover another approach.

### One tuning table

Author one `DT_PDMerge` with one `FPDMergeRow` schema. The roster columns above, action columns below and named policy rows further down are views of **this same table**. Key unit rows by stable pick ID, never by row order. Use typed fields with units, a delivery enum, effect enum, target mask, magnitude, count, timing, gate, AI tag and presentation reference. Special rows `4_12` and `4_15` override delivery fields only. Policy keys have a row-kind discriminator. No second set of numbers in a Blueprint, tooltip, AI or test fixture. Recompute the price sheet on validation.

Distances in metres, time in game seconds. **Reach** is the furthest aim point from the host centre. A disc is specified by radius. A line runs to the click, capped at reach. Width is full width. **CD** locks *both* gifts for that long on use. A second seat adds choices, never a double volley.

| ID · action | Reach / CD | Result and reason to aim it | What the enemy can do |
|---|---|---|---|
| 1 · Scour | 10 / 24 | Lay a 2 m disc for 4 s. Up to 5 infantry take 16 damage each second they stay. Clear a trench exit. | Walk out between ticks. |
| 2 · Rust spit | 12 / 26 | Nearest hostile vehicle within 2 m of point loses turret traverse for 3 s. Cross its line of fire. | Hull guns and forward fire still work. |
| 3 · Veil | 10 / 28 | A 3 m disc for 5 s blocks new direct fire locks across its boundary both ways. Cover a crossing. | Move inside or use ground fire. |
| 4 · Sting | 7 / 20 | A 2 m disc after 0.4 s. Hit up to 5 infantry with one sting each. Defend a flank. | Spread or send armour. |
| 5 · Blister | 8 / 22 | Mark a 2.5 m disc. After 1.6 s a sac bursts once for 100 blast damage to up to 6 infantry. Deny a repair stop. | Move on the swelling tell. |
| 6 · Hook | 9 / 22 | Nearest vehicle within 2 m is slowed 45% for up to 4 s while within 10 m of caster. Shadow a retreat. | Break line of sight or range. |
| 7 · Ambush | 14 / 26 | Bury a tooth in a 2 m disc for 7 s. First hostile ground unit crossing springs it, losing movement for 1.5 s. Guard a side road. | A visible ripple warns scouts. |
| 8 · Canister | 10 / 24 | Aim a 45° cone. Strike up to 5 infantry for 85 each after 0.8 s. Sweep a lane. | Flank the marked wedge. |
| 9 · Crossfire | 13 / 20 | Paint a 2 m wide line for 3 s. At 0, 1 and 2 s shoot the nearest soldier in it for 35. Cover a withdrawal. | Screen with cover or leave the line. |
| 10 · Salvage | 6 / 32 | Channel on the nearest unclaimed salvageable wreck within 2 m for 4 s. Consume it to repair 12% max HP on the caster. Choose between repair here and recovery at home. | Damage or movement breaks the claim. |
| 12 · Split | 5 / 25 | After 0.8 s strike the first breakable fence or wall along a 2 m lane with one Ram drill hit ×3. Open a firing slit. If a vehicle is first it takes that hit instead. | Block with heavy armour or build in depth. |
| 13 · Snare | 8 / 30 | Coil round the nearest hostile vehicle within 2 m. Both bodies lose movement for up to 3 s. Hold for an ally's shot. | Fire back. A hit on the caster cuts the coil. |
| 14 · Lob | 6–18 / 30 | Arc one pod over cover. A visible 3 m disc bursts after 2 s for 110 blast to up to 6 infantry. Displace a back line. | Close inside its minimum or dodge. |
| 15 · Lance | 5–16 / 32 | Stay still 1.5 s to drive a half-damage Quill shot down a 1 m line. First vehicle only. Line up a side plate. | Move across the tell, force the caster to move or angle armour. |
| 17 · Lift | 12 / 26 | A 4 m disc gives ordinary air-height vision for 5 s. Scout over a wall before committing. | Move out. No detection of hidden units. |
| 19 · Slipway | 12 / 24 | Lay a 3 m wide strip for 6 s. Up to 6 allied ground units on it gain 25% move speed. Point it behind you to extract allies. | Cut across the exit. It makes no permanent growth. |

**Two signature pairs, both replace Sting.**

| Host | Cast | Why it feels different |
|---|---|---|
| Ram · **Breach fan** | Aim within 6 m, within 45° of the nose. After 0.4 s spit a 90° fan 6 m long from the nose, up to 6 soldiers. Freeze origin and heading on cast. | Turn the weak side away, break through, then sweep. No free rear defence. |
| Quill Walker · **Tripwire** | Place a visible strand across a path 2–8 m away. Centre on click, 5 m long perpendicular to aim, 1 m wide. Arms in 0.6 s, expires 6 s after arming. First soldier crossing triggers one 2.5 m burst at contact, up to 6 soldiers. | Aim into the gun's close dead zone. It guards one approach and can be baited. Moving or losing brace does not move the strand. |

Both use the Sting cooldown and payload. No automatic drill or quill trigger. Neither requires a kill, wall or acquired target. Do not bind over the existing single-cast weapon callbacks.

**Combat contract**

* Validate the point, terrain and ordinary sight at launch. Lift may target explored ground. Lob clears intervening cover on the way in. Other shots use normal weapon obstruction. Discs check cover outwards from impact. Never reveal hidden victims through feedback. Ground enemies only, exclude allies, passengers and untargetable bodies. Order candidates by distance to centre or first intersection, then stable unit and member ID. One hit per body per pulse. Check occupants at arming and swept crossings thereafter at 10 Hz. Use ordinary weapon hits and armour resolution. Treat Scour as the existing radiation damage kind, Crossfire and Canister as kinetic rifle hits, Blister and Lob as explosive hits. Borrow the owner's rifle or explosive template for resistances and penetration, override base damage, disable extra shrapnel and enforce the listed victim cap. Listed damage is pre-mitigation.
* Sting uses **3 ×** the owner's Crawler sting base damage, same penetration, then normal Crawler poison on surviving eligible soldiers. At current defaults that is 78 direct and at most 24 over four seconds per fresh target. Refresh through the existing poison service. No additive stack. Against an immune body keep direct damage only. Gift damage is never a Crawler conversion, growth seed or new giver.
* A timed effect lives in the gift runtime, keyed by source and cast. Show its line, tether, impact or zone before harm. An instant lock or Salvage without a valid target fails. Refuse Salvage at full health. A miss after launch spends the use. Check tether and channel conditions every simulation step. A root blocks translation, allows fire and rotation. An explicit move breaks the caster's own channel or Snare. Expire fields and release claims on caster death or side change. Already applied damage and poison stand.
* Reuse the strongest effect of a kind, refresh to the later expiry. Roots and slows share one control group. First control wins. Reject overlapping roots or slows and give that target 8 s immunity to both after expiry. Reject a lock on an immune target before charging. Cap overlapping speed bonuses at the larger value including growth. Veils do not change fog ownership. Test every ordinary target lock, including automatic reacquisition, against the same disc boundary rule. Graft fields never feed growth, create wrecks or satisfy Merge.

## What happens at contact

**Select givers → Merge → left-click host.** No inferred right-click sacrifice. Right-click or Escape leaves targeting. Select one or more of the same kind. Reject a mixed selection, a selected host or no eligible bodies. No mass gifting from one host click to another. Shift queues behind the giver's orders. A normal order replaces them after validation. The host never has to abandon an attack order.

| Policy key | Initial setting | Reason |
|---|---|---|
| Intake | 1 seat in progress, 1 active body, up to 12 waiting source orders per host | Make the risk and next loss legible. |
| Approach | 2 m clear surface gap, 0.1 s checks, repath at most once per 0.6 s, 15 s without progress expires | Respect formation size, obstacles and moving targets. |
| Settle | Both speeds ≤0.3 m/s for 0.3 s, no forced movement | A pass through another formation cannot eat it. |
| Feed | 1.2 s continuous contact per body, 0.9 s on living growth under host at start | Twelve Crawlers need 14.4 s of contact off growth or 10.8 s on it. Add approach, settling and 0.5 s for the last point to ripen. |
| Hit | Losing HP on either active body resets contact and imposes 1.5 s quiet. After 6 s of repeated interruption release the order. | Rifle fire can drive a pack off. Hits stopped by armour do nothing. |
| Ripen | 0.5 s per accepted weight, quarter updates for a heavy meal | A single veteran trade still grows visibly. |
| Eligibility | 25% minimum giver HP, different species, promotion lead ≥1 for equals | Keep wounded survivors useful without rewarding the last hit point. |
| Gifts | Trial at 50%, full at 100%, 1 trial, shared CD, 8 s control immunity | No burst from completing or cycling seats. |
| AI | Review 6 units per 0.5 s, plan once per 10 s per owner, start after 360 s, quiet 8 s, radius 25 m, keep 1 other pack, host HP ≥65%, back off 30 s on failure, infantry memory 12 m / 30 s, repair below 70%, area minimum 2 | Protect the army before investing. |
| Safety | 10 Hz active checks, one live field per caster, one existing wreck claim per target, no passive bonus | Bounded work and no compound income. |

**Approach.** Queue entries are promises to try. Only the front command can reserve. Server acceptance order then stable source ID breaks ties. First live order claims the open seat provisionally. Same-kind orders reserve only unclaimed room, in whole bodies, never beyond the last necessary one. Refuse later overflow before redirecting it. Snapshot eligible member IDs in order, closest then stable member ID. Never substitute unselected units or later reinforcements. Recheck on arrival. Release claims on cancellation, loss or timeout. When a seat has no payment and no claim it is free again.

**Contact.** Move each pack to staggered reachable waiting points outside the hull, using ordinary nav and collision. Only the lead living candidate closes to a free flank. Check unblocked path to the host surface at comparable ground height. No donation through a wall, from underground or in the air. Let the pack advance a file as bodies disappear. Wait time behind another active source does not consume path timeout. Block giver auto-fire and hunting while its order runs. It remains selectable and vulnerable, including the body lunging. A host may fire, brace and use a ready gift. Forbid giving and receiving concurrently. Refuse a conflicting request until the active lease ends. The host must stand still to feed. Moving within reach restarts settling. Aim for half the clear gap, including on diagonal approaches. After entry allow one extra donor capsule radius before declaring separation. A passing packmate cannot block the lunge. Losing reach interrupts the unfinished lunge. Keep both packs in order and send the same living donor back. Settle and feed afresh. Measure progress from the displaced position and retain the 15 s timeout. Stop on the host dismisses the line. Stop or replacement on a giver releases just that source.

**Commit.** On the last authoritative check, resolve deaths and cancellations first. Recheck owner, generation, seat, member, range, HP and command serial. Debit exactly one body and credit `min(weight, room)` in one game-thread transaction. Store the credit as paid before publishing removals. The removal must be guaranteed by preflight. If it cannot be guaranteed, spend nothing. A killed or invalid candidate contributes zero. Try the next surviving reserved member. If the source dies completely, release its claim and advance to the next source. Already paid weight is permanent. A host death loses everything and releases all living donors. Control change aborts all intake. Completed and partial tissue follows a captured host with its cooldown and spent flag. Never transfer an in-flight order.

**Growth.** Paid reserves capacity immediately. Ripe drives shape and play. Advance ripe toward paid at two points per second even on the move or under fire. Queue no second species until the first is ripe and full. A large meal animates through every quarter. On a six-point host the first quarter comes at 1.5 ripe points. Show the floor of actual percent, never round 99 up. No credit or visible maturation for a cancelled lunge. Fire removing growth only changes the next contact duration. Growth confers no extra healing or free gift.

| Ripe | Read on the creature before looking at UI | Play |
|---|---|---|
| 0 | Plain host. During contact a small fold reaches for the giver. | No gift. A provisional hold costs nothing. |
| 25% | A low purple bud breaks the seam. First hard edge or cloud curl, one exposed rib. | Committed to that species. No cast. |
| 50% | Half a cage, hook or frill stands out. A thread inside pulses once. | One normal cast unlocked. If spent it stays empty until full. |
| 75% | Outline nearly whole, three ribs taut, tip still folded. | Same unused trial or spent state. No second charge. |
| 100% | Last rib shuts, tip unfolds and starts breathing. | Repeatable action. Existing cooldown remains. No banked trial or free reset. |

Each arrival sends a distinct pulse through the seam. Grow continuously between poses. Small fractions above zero already show a raised seam. The ribs are ridges on one collar, never extra heads. A spent trial goes still with the thread dim inside. Full cooldown returns in a single intake of breath.

## Reading and commanding a merged unit

* **Before spending**, point at a host. Show a joining-claws cursor and the giver silhouette. Draw a thin ivory ring with four cuts around a valid host. Solid arcs show ripe tissue, hatched arcs include paid and the preview outlines this order's share. A barred cursor and broken ring give a reason, for example “Needs a higher rank” or “Finish Sting first”. No colour-only signals.
* Example at six paid and ripe on a Ram with a fresh pack selected, **“Breach fan · 6/12 → 12/12 · consumes 6 · permanent”**. At ten, **“Consumes 2 of 6 · 4 stay”**. Show wounds skipped, reservation conflicts and a clock while waiting on authority. Refresh on membership or target change. The quoted number is an upper bound for that order. Allocate the preview in stable source order and omit any source with a zero share. Never silently take more if someone dies.
* Use existing order feedback at acceptance. While selected, draw one dotted world line per source controller to its host, ending at the feeding side. Dim queued lines, pulse the active line. Drop on release, fog, deselection or target loss. Only the controlling viewer sees reservations. A visible enemy shows the graft itself.
* **Panel.** Keep the host noun first, e.g. **Ram · Sting / Veil**, in seat order. Hover gives donor, action name, effect, aim, counter, CD and exact “8 ripe · 9 fed / 12 · needs 3 more”. Before half, show a disabled growing icon in its eventual command slot. Then show one notch for trial, hollow after use, normal cooldown sweep when full. Project shared lock on both buttons. Mark host-only action on multiple selection. Gift casts use the primary only. No new HUD box, XP strip, unit portrait or second health bar.
* Give Merge its own ordinary command card entry while eligible to give. If there is no enabled recipient species, omit it. In this slice the two host classes need only the gift buttons. On the first payment replace the host's own Merge entry if present with its first gift. Reserve room for the second via the generic card allocator. Validate real cards before admitting donations. Hold the chosen generic slot during contact. A lost slot aborts before the debit. Never overwrite Stop, suppressed actions or reserved repair slots. Full or unavailable card means explain and refuse before spending.
* Gift button → left-click ground. Preview origin, min and max range, affected shape and delayed tell in world space. Outside range gives feedback without walking. This is an immediate use that leaves the host queue alone. Shift does not repeat it. Validate on authority before starting the shared clock or spending the trial. A channel interrupted after acceptance pays. Stop cancels a held channel. Placed traps persist to expiry.
* Keep host actor, identity, control groups, stance, primary weapon, health, armour, selection and veterancy. Refresh remaining packs in place. If the last selected giver disappears and selection has not changed since the order, select the receiving host once. Never steal focus after another click. Ordinary healing affects the host only. Ordinary credited direct hits use the host as instigator. No XP transfer, merger XP, extra death bounty or fabricated credit for poison.
* Count living units through the existing mode. A partial pack still costs a squad, last body frees it once. A lone giver frees its normal slot on retirement. Grafts cost no extra units. No manual supply refund, resource payout, nest trigger, death blast, mission kill or salvage from a donation. Permanently close consumed reinforcement places on a surviving pack, even after reorder. Genuine casualties keep normal replacement rules. Do not alter unrelated training limits.
* Host death plays its usual fall once. Pin each organ to the falling bone, crumple the collar, let its hard tip slip and sink within 1 s. Cloud frills unravel. No persistent debris, collisions, pickups or extra death actors. Use no equipment-drop gameplay.
* **Sound** is physical. A short claw scrape as a valid order is accepted locally. One damp puncture per payment, shifted slightly by member index. Glass tension at half, a low double knock at completion. Ram casts with a lateral series of ticks. Walker lays a taut pluck, then a short snap only when sprung. Use filtered breath for cloud gifts, horn knocks for bone, skin stretch for cords. A cancelled reach exhales. No voice lines. Use local project sounds cleared for reuse or new owner-supplied recordings. Match creature attenuation. Limit payment sounds to four per second per listener, prioritise selected completion and enemy danger tells. Respect fog, pause and mute. No replay on resync.

## One recognisable silhouette

The **host** owns the footprint, gait, largest mass and attack axis. The first Ram capture failed the visual review. At 45 m the finished tissue almost vanished into the dark shell. The following milestone 1 direction supersedes the earlier small cut and distance budgets for these two hosts. It awaits Blender review before import.

Grow one recessed red-thread cage in a purple flesh collar, with ivory Crawler claws arching over both flanks. One new pair breaks through at each quarter. Keep the red interior visible between the ribs. Leave enough black glass exposed to read the Ram as low, broad and tusked. On the Walker spread the root over the rear hips, clear of the legs, high central head and full quill sweep. No six heads, borrowed chassis, miniature rider or whole dead animal.

At 45 m distinguish 0 from 25 percent and plain from complete without selection. At 14 m distinguish all five steps. Aim for visible tissue covering 20 to 25 percent of the original outline from above and a changed side profile. Use one graft mesh at a time per host, at most three sections and under 400 triangles at the far level. Check the moving tusks, legs and quill before approval.

### Cut list and evidence

`J` means `Saved/PurpleFaction/units/models/mesh_table.json`. `G` means `Source/Tools/PurpleDeathUnits/models/`. Numbers are lines at inspection. Mesh names are keys in J. For actual asset paths read each key's `mesh`, including the static pod. Recipes below are proposed cuts. A listed bone is a skin selector, never an assumption that all faces on it form a detachable part.

| Gift | Source and cut | One read at distance |
|---|---|---|
| 1 | No rig. Reuse cloud sprite input when supplied. Until then use one curved sheet of plum motes, round heads with short radial spikes, baked silhouette from the picked B sketch (faction lines 45–47). | Dense round rosette orbiting close to skin |
| 2 | Effect only. One tight double curl of dark segmented flecks with iron-orange edges, following pick 50–51. | Two rusty commas closing like pincers |
| 3 | Effect only. Fold a translucent violet fan round four bone-coloured radial tips, pick 53–54. | Pale scalloped fan breathing mist |
| 4 | Crawler `head`, `Glass` panes and `Flesh` cage. Pair `leg_01_b/02_b` distal `Bone` talons as one collar. Exclude body sting. `Sting` is on `body`. J 1084–1488, G `build_units.py:70–129`. | Faceted red-thread cage with an ivory fork |
| 5 | Burster `swell`, `Glass` and `Flesh` rim only. Omit `Wound` and fringe. J 529–1083, G `wave4.py:45–55,146–162`. | Smooth, lopsided bladder |
| 6 | Latcher `leg_01_c/02_c`, distal `Flesh` and `Bone` hooks. Keep the two separate tips, no second head. J 2342–2812, G `wave2.py:19–103`. | Tall opposed fishing hooks |
| 7 | Burrower `jaw_01/02`, `Bone`, short `head` flesh lip behind `Mouth`. J 3–528, G `wave3.py:359–390`. | Downward digging scoop |
| 8 | HuskTank_Hull `root`, largest connected torn `Armour` petal by area, with a folded `Flesh` ridge. Keep torn metal grey. Never lift `Plate`. J 1489–1646, G `wave4.py:514–590,652–727`. | Notched steel visor |
| 9 | Pending Husk Squad. Request data selector for the parasite's two rifle grips, `Flesh`, and a short grey barrel from its carried rifle. Until available, bind Crawler `leg_01_b/02_b` flesh cuffs round one plain dark tube. J 1175–1452, pick 68–69. | Thin horizontal rifle fork, no soldier |
| 10 | Reclaimer `jaw_01/09` outer `Bone` tines, crop to their outer halves. Omit ring armour. J 4682–5297, G `wave3.py:563–618`. | Broad upward salvage tongs |
| 12 | Ram `jaw_01/03` `Bone`, lay parallel with a short purple root. No plates or fringe. J 4062–4681, G `build_units.py:201–216`. | Forward twin corkscrew |
| 13 | Lasher `spine_31/32` short `Flesh` sleeve and longitudinal `Vein`, bend into a C. Keep glass UV direction. J 1778–2341, G `wave3.py:644–688`. | Open loop with internal thread |
| 14 | MortarBloom_Tube distal `B_Barrel`, `Flesh` and `Bone` lip around `Muzzle`. Use SporePod `root/Flesh` for the launched tell only. J 3320–3439, 5852–5924, G `wave2.py:310–395`. | Upturned flared cup with teeth |
| 15 | QuillWalker_Quill `B_Gun` `Flesh`, last third along base-to-`Muzzle`, keep longest three spikes. J 3956–4061, G `build_units.py:450–533`. | Single swept-back feather |
| 17 | Pending Carrier. Bind two hanging terminal claws by the future mesh row. Until then fold Latcher `leg_01_c/02_c` with `Bone` toes down from a purple arch, J 2433–2812, pick 88–89. | Hanging three-prong grapnel, kept above ground |
| 19 | RootRunner `spine_28–30` `Flesh/Vein`, form a short tight S from the corded stretch. J 5298–5851, G `wave3.py:729–755`. | Horizontal double bend |

The three effect designs come from the picks. No particle assets were verified. The updated 15-entry manifest includes Burster and both Husk Tank parts (J 529–1083,1489–1777). The hull and turret have separate roots and empty socket lists. Bind the gift to the hull only. Verify against the imported assets before release. No verified Husk Squad or Carrier rig in J. Do not invent socket names. New data can replace temporary selectors without changing gameplay.

### How to build and seat it

1. **Offline only.** New `Source/Tools/PurpleDeathMerge/cut_grafts.py` reads the same `Saved/PurpleFaction/units/models/Meshes/<key>.json` as G `mesh_table.py:11–23`. Read points, triangle indices, per-face slots, normals, UVs and vertex influences. Leave generators and originals untouched. Resolve slot and bone by name. Keep a triangle when its slot matches and mean summed selected weight is ≥0.5. Split by welded islands, apply the named distance cuts in rest space, cap open bases below the collar. Fail missing selectors, inverted faces, detached specks or empty LODs. Keep material seams. Store input digest, names, pivot and retained counts in a build report.
2. **Concrete first cut.** In `Meshes/Crawler.json:1`, for `head` on Flesh + Glass that predicate counted **2,912 / 1,510 / 512 / 277** triangles before capping, from high to low. Start at the second level. Save the head and paired claws as a single new rigid static mesh, two sections maximum. Bake claw and skin colour into one opaque surface using vertex masks. Preserve a separate glass section. On cords preserve `Vein` instead of glass. Preserve glass rest coordinates by retaining original local head positions and using an offset parent, or bake the source rest coordinates into spare UVs and feed a new material instance's parent copy. Verify the internal thread sticks across LOD and tilt. Do not reuse a pre-skinned position node blindly on a static mesh.
3. **Mount.** One collisionless static component per seat on the visible skeletal **bone**, with a data transform in its reference frame. No added host sockets, leader pose or runtime mesh merge. At import, project rest-space seeds onto the nearest outward, body-weighted triangle. Push the collar base 3 cm into skin. Convert by the inverse reference bone transform. Follow that bone at runtime. Start Ram at `(−108,−45,130)` and `(8,52,130)` cm. Walker at `(−58,−83,170)` and its mirror. These are proposed starting points for fitting. Aim out and up, never mount on `HitBody`. Ram `body` starts at Z 72 with no sockets (J 4218–4238,4527). Walker body starts at Z 130 and `TurretSocket` follows `head` (J 3575–3604,3918–3930). Bloom's turret follows `body` (J 2939–2969,3282–3295). Never occupy those sockets. Use the same projection on named worm rings. Hide the graft with a buried segment and restore on exposure.
4. **Shape limits.** One cluster of at most two recognisable features per gift. One cluster per seat even for twelve meals. Seat A and B have opposite sides and different fore-aft positions where possible. Scale longest dimension to 28% of host standing width, clamped to 55–110 cm, capped again at 40% of local supporting body diameter on a worm. Allow at most 15% growth of the host's projected footprint per side. Tilt outward for separation. Keep the Ram graft low against the plates and the Walker graft below its native head. Clear muzzle arc, claws, star, exposed armour and the other seat through full turn, recoil, coil and collapse. Fix obstructed fits in seat data. Require a recognisable tip against the ground in three of four cardinal views.
5. **Life.** Unfold along the collar normal with a vertex-colour growth mask. Reveal the ridges in quarters. Bend the two weighted tips in opposite directions by up to 6° on a seeded idle beat. Pull them shut on cast. One material pulse follows each meal. Animate red *inside* glass only. No exterior red paint, neon, green living graft or luminous black armour. Keep purple flesh, ivory horn and existing overlapping volcanic plates. Black glass remains exclusive to armoured Ram, Reclaimer, Quill Walker and Husk Tank. See faction lines 33–41 and `CONTRACT.md:71–79`.
6. **Intake animation.** In the first 60% the actual Crawler plants its back legs and lunges at the near seam. The host fold catches its leading claws. In the last 40% draw a tightening cord back to the seat. On commit the body disappears into a short inward smear and a lump travels up the cord. Before commit release to grounded stance on abort. No collision teleport or gameplay attachment. Larger donors fold down and sink at their own feet, sending a thicker pulse along the ground. Clouds spiral in. Use their existing visible body until payment. No duplicate giver mesh. On an obscured client show only the pulse on reveal.
7. **Grab decision.** `Legs/PDSquadLegsAnimInstance.h:29,57–92` exposes a lunge and a grab with a handoff, attach and detach contract. `PDLegsGrabVehicle.cpp:19–51,69–99` gathers queryable static parts and requires a grab field. `Play/PDVehicle.cpp:75–85,141–157,192–208` builds a hidden skeletal hit copy. Even `PDRam.cpp:37–43` turns off drill-point collision. A reliable climb on those bodies is unproven. Use `PlayLunge` and the seam for both. Never derive payment from an animation fraction. This avoids a protected-code dependency and also runs headless.

### Per-host rendering budget

**Milestone 1 replaces the original visual estimates below for the two Crawler pairs.** The accepted grafts have four claw pairs and a glass cage. The approved Gift meshes replace the cast ribbons. Each cast uses one component with a terrain fit sampled at placement. The spring also samples the slope at the crossing. These are submitted triangle and section counts, including geometry collapsed by the shader.

| Increment over the host | Triangles, near / middle / far where applicable | Sections |
|---|---:|---:|
| Ram graft | 1,548 / 542 / 304 | 3 |
| Walker graft | 1,770 / 674 / 332 | 3 |
| Breach Fan, Torn Ridges | 2,312 | 1 |
| Tripwire, Forked Stakes | 2,358 | 2 |
| Feeder trail | 12 | 1 |

At close range a Walker with a wire and feeder trail adds up to 4,140 triangles in six sections. A Ram with a fan and trail adds 3,872 in five. The Gift mesh can cast a visible shadow. Measure actual draws, shadow passes and frame time in the renderer. See `Saved/PurpleFaction/merge/lead/import_pdmerge_gifts.log` line 4194 and `lead/b25/render_review.md` for the capture checks.

#### Original two-seat estimates for later review

These are **incremental caps**, including both seats. Count base-pass submissions per view with zero graft shadows, no new physics bodies, no skeletal bones, no per-graft actor or tick. Each effect frill uses one bounded mesh sheet with animated UVs in place of a solid graft.

| At most per host | Triangles | Draws | Bones |
|---|---:|---:|---:|
| Two grafts close, 2,000 each including cap and collar | 4,000 | 4 | 0 |
| Two at 30 m, 750 each, one baked section each | 1,500 | 2 | 0 |
| Two past 50 m, 180 each, no twitch | 360 | 2 | 0 |
| Concurrent contact strip and one cast tell, combined extra | 256 | 2 | 0 |

Use screen-size transitions calibrated to the game camera. Worst simultaneous overhead is 4,256 triangles and 6 draws. Include pulses in those sections. Gameplay marks outlive any culling of the cosmetic twitch. Reference LOD0 asset totals are 13,848 triangles, 34 bones, four slots for Ram and 18,096 + 3,854 triangles, 27 + 3 bones, four + one slots for Walker plus quill (J 3515–3604,3961–4039,4158–4246 and bone arrays through 3917,4038,4526). Thus solid geometry with two gifts is capped at 17,848 and 25,950 respectively before transient strips. Measure actual frame draws separately from material slots. Require an imported section audit and captures.

## Enemy play

Run only on the authority, for an AI owner with strategic permission to spend both units. Honour mission gates, difficulty, retreat, escort, objective, hold and manual reservations. Never merge pre-alarm patrols. Use visible contacts and the AI's own recent observations, never a hidden enemy roster.

1. Within the policy budget look for an idle eligible host and idle, unclaimed eligible givers. Require quiet and a safe route. Leave one combat pack uncommitted. Require enough to reach half or finish in this visit. Prefer finishing a seat, then protecting a threatened role, then the shorter trip, then lower stable ID. Claim only one group per owner at a time. Cancel for danger or a conflicting strategic order. Respect the same timers and costs.
2. First slice, favour a Walker if infantry were seen approaching within 12 m in the last 30 s. Otherwise favour a Ram facing a defended gap. No infantry evidence means keep the pack. Place Tripwire across the approach to a stationary Walker when an observed soldier is closing. Cast Breach fan only for at least two visible infantry in the preview. Never spend the trial at an empty wall.
3. Breadth uses action tags. Pick area denial for clustered infantry, Hook or Rust for vehicles, Split for barriers, Veil or Slipway for a withdrawal, Lift for a blind approach and Salvage below 70% HP with a safe wreck. Use a valid vehicle for Lance or Snare. Score candidate points with the same shape query as player casts. Require two infantry for area damage or a single appropriate vehicle, obstacle, crossing, ally or wreck for utility. Reject friendly obstruction and duplicate claims. Record refusal and reason. AI never initiates a veteran trade. Use the same command wrappers as players.

## Implementation contract

Everything below is proposed. All paths in this section are relative to `Source/RTS_Survival/` unless prefixed otherwise. `Merge/` abbreviates `Units/PurpleDeath/Merge/`. A bare filename continues the preceding directory. `Play/` and `Legs/` here mean the subfolders of `Units/PurpleDeath/`. Source lines identify the inspected behaviour. Re-locate by symbol after concurrent work.

### Boundaries

| New owner and location | Job |
|---|---|
| `Units/PurpleDeath/Merge/Core/PDMergeTypes.h`, `PDMergeRules.*`, `PDMergeCatalog.*` | Plain input and verdict with a reason code, quote, seat and take count. Derive price and trial availability with integers. Load the table once, freeze for match and validate all references. |
| `Merge/Core/PDMergeSubsystem.*` and `PDMergeComponent.*` | World registry and bounded active timer. Per command owner keep two seats, one intake queue, shared clock, closed roster positions and a revision. Give a read-only snapshot to UI, AI, net and view. |
| `Merge/Orders/PDMergeOrder.*`, `PDMergeApproach.*`, `PDMergeRetire.*` | Queue adapter, path completion, per-member commit and retirement. A squad controller is the order source. Its members are the bodies. Never make a member a separate command source. |
| `Merge/Gifts/PDGiftRuntime.*`, `PDGiftQuery.*`, `PDGiftEffects.*` | Immediate validated casts, positions, timed field and effect handlers. Implement delivery shapes and effects once. Two delivery overrides in data. No class per pair. |
| `Merge/View/PDGraftView.*`, `PDMergeAudio.*`, `PDMergeLook.h` | `UPDMergeLook` data asset per species for selector, anchors, sizes, material, sound, icon and view-only curves. Components reconstruct from snapshot. No gameplay delegate on animation completion. |
| `Merge/UI/PDMergePresenter.*`, `Merge/Net/PDMergeNet.*`, `Merge/AI/PDMergePlanner.*` | Command feedback, card projection, network encoding and policy. Each consumes plain snapshots. Views cannot mutate gameplay. |
| `Source/Tools/PurpleDeathMerge/` and new `/Game/RTS_Survival/Units/PurpleDeath/Merge/` assets | Separate cutter, validator and import scripts. New mesh, material, sound, icons, looks and table only. Explicit cook reference from a new catalog loaded through project settings. No existing asset edits. |

**Registration without unit edits.** Use a world subsystem with a spawn listener and one pass for preplaced actors. Defer matching until type, owner, command data and roster are ready. Retry on squad load, reinforcement and client binding. Install once per actor generation, unbind and release on end play. Match exact soft class and unit type/subtype with explicit aliases, reject ambiguous rows. For intake, use the actual query shapes and a separate world obstruction check. `Play/PDReach.cpp:27–50` provides a closest-surface pattern. Do not rely on a weapon channel that may ignore friendlies. Use actor roles `Squad`, `Ground`, `LandedAir`, `Cloud`, and named component/bone bindings. Supply a common readiness view for free, carried, attached, buried, scripted, temporary, full roster and eligible origin. Deny when required data is missing. No inference from art or name substrings.

A later base unit must supply a real alive, owned, network-addressable command actor, supported movement and removal route, health, exposure and payload state. For clouds this is a logical actor behind the effect. Do not treat a Niagara component as a unit. Build those adapters and all gift primitives in the breadth phase with stand-ins. Once a base unit meets this contract, activation consists of a catalog row, a look, existing feature selectors and passing validation. A missing base game capability is a dependency for that unit team. No Merge-specific hook required in protected sources or assets by this proposal. If that changes, use `Saved/PurpleFaction/merge/needs.md` with the current file, line and exact change before requesting it.

**State.** `Quote(Source, Host, Rules) → Verdict` must be side-effect free. `TryReserve → Approach → Settle → Feed → CommitOne → AdvanceOrRelease` is the only debit path. Seat state is `giverId, paid, ripeStart, ripeTarget, startTime, trialSpent`. Use fixed server game time and integer milliseconds. Compute ripe analytically, clamp to paid, rebase at each commit. Never derive capacity from rendered scale. Keep active order serial, owner epoch, source and member generations, immutable upper bound, remaining IDs, host epoch and lease token. Use weak references and copy handles before callbacks. Remember a committed token through deferred teardown. Re-entry cannot issue a second debit or resurrect a body. On termination release only matching leases. A release must be idempotent.

### Shared C++ joins to make

| Inspected file and line | Work for implementation |
|---|---|
| `RTSComponents/RTSComponent.h:61–102`, `Units/SquadController.h:429–436`, `Play/PDUnits.cpp:13–16,30–35` | Read owner and type, wait for squad init, query real growth coverage at contact. The current growth predicate names three class families. Use catalog membership for Merge and exclude catalog allies from venom. Do not widen unrelated growth rules. |
| `Player/Abilities.h:11,79–87`, `Player/CPPController.cpp:3525,6264,6503`, `Source/Docs/Abilities/Abilities.md:7–39,191–220,256–294` | Append `IdPDMerge` and `IdPDGift` and string mappings. Button and second-click cases only. Route a unit order through the router. No automatic target decoder rule. One `FUnitAbilityEntry` per gift with `CustomType = pick ID`. Derive star action from receiver. |
| `Interfaces/Commands.h:56–80,345,729–733`, `Commands.cpp:165–205,619–648,721–740,887–963,1015–1040,3860–3905,4157`, `Interfaces/CommandsCrewRepair.cpp:225–249` | Add `ICommands::MergeInto` and `UsePDGift`. Store weak target and order provenance. Add quoted maximum and allowed roster generation handles to queued Merge context, copied before any mutation. Dispatch and terminate via component. Resolve a surviving command with `TryDoneExecutingCommand` and its execution serial exactly once. Do not advance a destroyed controller. Add subtype checks for gifts including suppressed entries. Gift checks card and lock then bypasses queue. Use zero built-in gift cooldown and project the authoritative shared timer. Ordinary queued commands start their cooldown before dispatch. |
| `Units/SquadController.cpp:664,939–966,3453–3477`, `RTSComponents/CargoMechanic/CargoSquad/CargoSquad.cpp:154–170`, `Resources/Harvester/Harvester.cpp:179–200,275–289,334` | Reuse navigable entrance and `RequestSquadMoveForAbility` under Merge ID. Divert its arrival to approach, never complete the order on movement alone. Use normal movement requests for solo actors with the same serial guard. Mirror cargo current/capacity arithmetic. Reject surplus bodies before clamping. No resource dump or cargo occupancy. |
| `Units/SquadController.cpp:878–936,2352–2401`, `Units/Squads/SquadUnit/SquadUnit.cpp:5004–5076`, `Play/PDCrawler.cpp:62–73`, `Units/Tanks/TankMaster.cpp:684–729` | Extract shared roster and noncombat cleanup into a dedicated retirement route. A Crawler starts its death pose before the base death path. Scavenging still broadcasts death. Tank death can reach blast, crew and wreck code. Do **not** call those paths for a meal. Remove actual designated member once, update commander counts and selection, cancel pending movement, stop AI, detach weapons and clear target handles. Split empty-squad cleanup to skip announcer, kill credit and ordinary command completion. Retire the solo actor through the analogous live-list removal. Use ordinary network removals with no death cue. |
| `Units/Squads/Reinforcement/SquadReinforcementComponent.cpp:110–124,330–334`, `RTSComponents/RTSComponent.cpp:173–231,455–457`, `Game/GameState/GameUnitManager/GameUnitManager.h:280–282,386` | Decrement the expected roster by consumed class before recalculating missing members. Close free-replacement loopholes. Let normal registration teardown update counts. Test no stranded combat targets, orders or HUD references. |
| `WorldBuilder/Document/WorldBuilderUnitLimit.h:8–21`, `Source/Docs/WorldBuilder/MissionsAndCoop.md:70–74`, `Enemy/EnemyController/EnemyFormationController.cpp:3020–3037` | World Builder's optional limit is 300 and counts squads once. Check mode-specific living and incoming counts and enemy wave bookkeeping. No assumption of one universal population counter. Prevent a second wave refund. |
| `RTSComponents/HealthComponent.h:143,161,188–203`, `RTSComponents/ExperienceComponent/ExperienceComponent.h:28–46`, `Play/PDVehicle.cpp:177–208` | Read actual HP loss before healing can mask it, add a post-damage notification in shared health code if needed. Use current promotion index, existing health bar, armour and healing pipeline. Preserve all host values. |
| `Game/GameState/CPPGameState.cpp:190–193,347–350`, `Play/PDUnitData.cpp:34–54,71–104,108–154`, `Play/WeaponStateSting.cpp:83–96`, `Play/PDPoisonSubsystem.cpp:32–41,75–86` | Copy owner-specific weapon data at cast. Never modify a shared table entry. Route actual hits through normal trace, damage and plate logic. Refresh poison once per surviving eligible target. Its current damage call has null instigator and causer. Do not duplicate XP. |
| `Play/PDUnitNumbers.h:27–36,47–55,68–83`, `Play/PDRam.cpp:42–44`, `Play/PDQuillWalker.cpp:84,105–123` | Basis for Sting, directional weakness, 9 m minimum and 1.5 s brace. Keep current reload, targeting and brace. Test a wire cast during a real quill attack and a fan during drilling. |
| `GameUI/ActionUI/ActionUIManager/ActionUIManager.cpp:203–218,304–325,458–471`, `Player/CommandTypeDecoder/PlayerCommandTypeDecoder.cpp:138–155,187–223`, `Source/Docs/UI/WeaponRangeIndicators.md:6–18` | Add dynamic description and icon resolver for these IDs ahead of button-table fallback. Refresh primary card only on change. Reuse radius and click systems. The inspected primary placement restoration function is a TODO. Supply selected-source links in the presenter. |
| `Source/Docs/Units/FieldKit_RoofGrenadeLauncher.md:25–37,106–117`, `Source/Docs/Units/UnitVariants.md:3–13` | Copy the field mount's idempotence, alignment and collision checks. A variant selects a class before spawning. Do not swap a live host or apply a player-wide technology. |
| `Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAIComponent.cpp:109–136,281–360`, `EnemyOrderQueueHelpers.cpp:7–24`, `Source/Docs/EnemyAI/EnemyUnitAbilityAI.md:3–26` | Feed the planner from bounded roster evaluation, respect difficulty and waypoints. Protect the running order from routine retasking. Permit real danger and strategic overrides. |
| `Scavenging/ScavengeObject/ScavengableObject.h:64–94` | Extend the existing exclusive scavenge path with a repair-only consumer. No metal plus healing. Add generic status adapters for movement, traverse and sight only in shared systems. Test expiry, conflicting effects and ordinary units with no Merge component. |

## Co-op, visibility and return

**Only the game host simulates**, including AI, roster choice, loss races, coverage, effect queries and damage. An offline game calls the same rules locally. No client-side consumption, damage, movement authority, arm timer or simulation based on deterministic animation. A pending ring is safe prediction.

1. Append `PDMerge` and `PDGift` to `ERTSUnitOrderKind`. Use `FRTSPlayerCommandRouter::Submit`. Merge sends source command owner IDs, target ID, reset/queue flag and per-source sacrifice ceiling plus original eligible member identities. For solo actors the source itself is the sole identity. For squads use current roster address, member slot and generation validation. Never trust a client-supplied contribution or species. Reject stale or expanded offers. Gift sends one host ID, subtype and quantised point. Reject any unexpected fields. Carry normal request ID, driver, control and owner provenance. Dedupe retries and give per-source rejection. Server updates the accepted bound downwards only.
2. Validate through order resolver and executor at admission, queue front and commit. Require current control of the same owner on both ends even in shared control. Normal co-op visibility, pause, film and delegation rules apply. Enemy AI invokes the same gameplay validator with its own owner. No cross-player gifts. Handle a capture or destroyed/reused ID by generation, never by actor name.
3. Add `ERTSNetFacet::PDMerge` through `FRTSNetEventNotes::NoteObjectState` and `FRTSNetFacetHandlers`. Keep a versioned full replacement, including an explicit empty state. Budget ≤128 bytes per host record. Pack schema, host epoch, server stamp, each seat's pick, paid, ripe at stamp, spent bit, shared ready time, approach phase, start and due time, one field's ID, cast serial, origin, aim and expiry. Send on transitions and commits, not per frame. Ripe rate and geometry come from the frozen catalog. Use a separate bounded `PDMergeSource` facet for the active order link and closed member count. Store the link and feeding member address on the source, including roster generation. No full reservation or target list on the public host. Keep private pending feedback with the controlling connection. Gate source references, links, presentation and tells by viewer visibility. Omit hidden actor references before serialisation, using the per-channel offer path. Resolve the feeding member from the source facet only. Use per-viewer copies for redaction. Do not send hidden orders or targets with a public effect.
4. Existing roster changes remove members. Never despawn a client puppet from a graft message. Apply facets after binding and matching roster generation. Stash only the newest valid revision while awaiting a copy, discard on tombstone. Receive duplicates out of order without spending twice or replaying effects. Catch up animation from the host clock. Send one-shot cast, contact and sound cues as expendable presentation, deduplicated by epoch and serial. Never play historical cues from a snapshot. Include catalog digest in compatibility checks. Fail mismatch before play.
5. The standing rule is **no fresh late join**. On a permitted reconnect while paused or a newly relevant unit, restore from full state, including half-spent trials, remaining CD and armed field lifetime. The server keeps reservations and queue. Reconstruct links only after roster binding. Unpause against server game time. Do not simulate missing shots. If late joining is later enabled it uses this baseline.

**Wire evidence and edits.** Paths below are under `Game/Net/` except where marked.

* `Player/PlayerCommandRouter/RTSPlayerCommand.h:101–179,274–296` (game source root), `Orders/RTSOrderSubmit.inl:1–26`, `Orders/RTSOrderSession.cpp:250–288` and `Orders/RTSOrderExecutor.cpp:113–129,167–175,196–216,419–449` establish actor targets, routing, control, queued recheck and card validation. Add router dispatch and admission, bounded offer payload, result reasons and tests. In `Orders/RTSOrderCodec.cpp:12–30,78,172–204` the last enum and ranges matter. Explicitly classify target, point and subtype. Audit all ordinal comparisons. Appending alone misclassifies a new order as placement.
* `Events/RTSNetEventTypes.h:43–60` says the second Look mask byte is full. `Behaviours/BehaviourNet.cpp:26–38,99` at game source root shows a facet precedent. Extend facet ceilings in `Events/RTSNetObjectStates.cpp:93–123` and `State/RTSNetWorldRecords.cpp:160` and audit reader tables. `State/RTSNetWorldRecords.h:91–92` bounds the envelope. `State/RTSNetMoveEntry.h:58` read 31. Coordinate one protocol bump from the then-current head.
* `State/RTSNetSquadRoster.h:9–37,75–76` and `Source/Docs/Multiplayer/SquadRoster_SoldierPuppets_Step4Slice3_Multiplayer.md:17–21` give roster identities and puppet flow. `Source/Docs/Multiplayer/SyncStart_Reconnect_M3_Multiplayer.md:5–8,19–23` gives the return policy. Verify real snapshot inclusion and visibility with two endpoints. It is not established by these declarations alone.

## Balance and proof

| Failure to look for | Binding rule and test |
|---|---|
| Cheap food loops and XP farming | Irreversible meals, no harvest/death triggers, no redonation, free replacements excluded. Repeatedly reinforce a pack after donating five. It must never refill the five. |
| A mandatory half gift on every chassis | One irreversible seat and a single trial. A second species waits. Compare one pack retained, one pack spent and two spent against infantry, vehicles and a mixed screen. Count protection lost on the rest of the map too. |
| Two-gift burst or infinite immobilisation | Shared cooldown, one field, control immunity and same-kind refresh. Overlap ten casters, finish a gift during CD and check no extra volley. |
| A veteran eating the entire army | Two seats maximum, no base stat addition, strictly better promotion for peers. Two base units can still cover two roads. Losing a host loses all investment. |
| Free healing, coverage or economy | No body HP transfer. Salvage claims and spends a real wreck. Slipway cannot seed. Burn the ground mid-line and check only later feed times. |
| Irreversible misclick or economic grief | Explicit button, visible upper bound, owner check, no allied sacrifice. Race two commands against the last slot and repeat after roster reuse. |
| Obscured counterplay or weak gift | Read at game distance with HUD off. Each accepted cell must affect a valid fixture and leave a counter window. A cosmetic-only, self-cancelling or unanswerable cell fails. |

**Playtest target.** In 40-minute matched games log offers, aborts, bodies, time to half/full, trial uses, casts, actual hits, enemy escapes and survival by pair. Replay the same army and ground with donors retained. Investigate any gift chosen in over half of 30 comparable open choices, never cast in ten completions, or winning against both its intended target and its counter. Tune exposure, area and shared recovery before raising damage. No faction production prices assumed (`PurpleDeathFaction.md:7–8`).

### Build order and sign-off

The full briefs are in `Saved/PurpleFaction/merge/design/plan.md`. One writer per shared file. The design is accepted. Use the desk for all builds and tests. Merge rules forbid helpers starting Unreal, builds or cooks. GPU-free checks below are specifications for the authorised runner where they require Unreal. A source inspection is not a pass.

| Package | First proof without graphics | Breadth after review |
|---|---|---|
| 1 · Rules and state | Quote all 256 cells. Step 3/6/9/12, wounds, overfill, leases, interrupted and repeated commits. | Eligibility adapters, peer rank and two seats |
| 2 · Orders and retirement | Route a real pack through approach, Stop, death, five then one, next queued move and cap reconciliation. | Solo, landed and cloud retirement |
| 3 · Gifts and combat | Real fan and crossing with poison, misses, reload, armour and no double spend. | Shared delivery and effect handlers, every legal fixture |
| 4 · Grafts and sound | Reproduce cut counts, mount transforms, LOD caps, no hit shapes, cue order and silence on replay. | Remaining grafts, cloud sheets and cues |
| 5 · Input and UI | Controller-to-card, cancel, queue, mixed selection, no room, suppression, stale primary and guest feedback. | All tooltips, names and control cases |
| 6 · Network and AI | Two endpoints, loss, rebind, duplicate intent, fog, paused return and AI spending only spare packs. | Full catalog digest, strategic tags and soak |

**First gate.** Both Crawler combinations must be playable, visible, audible, counterable and usable by AI on the actual three unit classes. Test on a real map as well as pure rules. Use `Play/Tests/PDUnitsMapTest.cpp:124,187–190,553–575` as the spawn example, with a separate fixture. The orchestrator judges all five stages at 14 m for Ram and 16 m for Walker, with two more angles at 19 m. Check play-camera readability at 45 m at 0%, 50% and 100%. Also review day and dusk, ground and growth, close seam, turn and death. Watch uncut approach, interruption, last member, and both casts. Run pure wire and rule tests first. The orchestrator cleared two-computer guest tests after the first green build. Verify both pairs and paused reconnect once both machines have the integrated transport. Fail sliding claws, false deaths, a hidden quill, floating parts or any duplicate payment. No breadth until the orchestrator approves the pictures and films. Final gate adds a two-gift fight, all donors at range, a worm coil, a cloud, two-client soak and measured budgets.

### Six choices for the owner

| I chose | Alternative and cost |
|---|---|
| Twelve Crawlers for either large host | Eighteen gives a longer build but delays the first useful cast. |
| Higher promotion breaks tier ties | Ban peers and the heaviest species lose their giver role. |
| One real use halfway | Wait for completion for simpler balance and a longer wait for feedback. |
| Permanent tissue after the first body | Allow pruning without a refund to rescue a bad first choice. |
| Two different gifts on the largest hosts, one shared clock | One seat gives a clearer silhouette and fewer combinations. |
| Explicit giver-first targeting, same owner only | Host-first recruitment around a radius involves fewer clicks but weakens control over exactly who disappears. |

**Evidence boundary.** Read the local rules, agreement, faction sheet, supplied images, model records, generator source, gameplay and project docs. Source lines are a moving snapshot. During design no editor, asset inspection in Unreal, build, cook, runtime, network session, draw measurement or balance test was performed. Unverified fits, future actors and tuning above are design proposals.
