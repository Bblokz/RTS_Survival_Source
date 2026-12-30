# What the guest does not see (audit, 2026-12-22)

## Status after the fixes (2026-12-22, protocol 24)

All 23 gaps below are fixed in code. Four two-player Berlin matches (case Return: the guest leaves and comes back)
checked them with `-NetSmokeGuestView -RTSNetCueLines` and `compare_guest_view.py`. The tables below describe the state
BEFORE the fixes.

| Result | Rows |
|---|---|
| Seen on the guest in the last match (run e419b302) | 1, 3-10, 12-21 |
| Coded, never seen working | 2 (no unit uses a turret swap), 11 (needs a skirmish), 22 (the stress voice line was refused), 23 (the ambush timed out) |

Found by the matches and fixed as well:

- Rejoin: the guest's squads asked for state that only the host has (`RTSNetInfantryPlayers.cpp` NetCopy_ReadSquadMode).
- Short bars (reinforcement) ended before the slow state pass sent them (`RTSNetStatePoll.cpp` ReadFields).
- Texts, bars and shouts of allied units were held back where the sight grid has no answer, such as the map's edge.
  `FRTSNetFeedback::Allowed` now always lets both players' units through.

The same check has two more rows: 24, placing a structure, and 25, a rally point on a far resource. Both players' rally
points were accepted, and both players' buildings stood on both sides about 35 s after the order, also after the rejoin.

Rows 20 and 21 played nothing in one match (3be9f18d). No soldier was in the guest's view then, and short sounds and
texts further than 300 m from its camera are not sent. The camera's place was not logged, so this is the likely cause,
not a proven one. The check now logs `camera_away` and brings the camera back.

Just after the opening film, new soldiers can show 100 health on the guest for a second or two.
`compare_berlin.py` then fails at one step with `HP ... /100.0` (2 of 4 runs; 51 soldiers in run e419b302). All were equal
by the arrival step, about 7 s later. The cause is not proven.

Row 16 showed the reinforcement and construction bars only, not the turret swap and aircraft rearming bars.
All four matches ran on the DebugGame editor build, not on a package. The three fixes found by the matches had no second
review.

Since protocol 25 both players can pause and give orders while paused, and the guest sees the site of its planned building.

## Second audit (2026-12-23, protocol 26)

Thirteen readers went through the code by area; every row was checked in the code before it was fixed. Only what can
happen in co-op Berlin counts: the two-player lobby cannot host another map (`RTSCoopMatchSetup.h`).
Checked on the DebugGame editor build, not on a package. RTS.Net and RTS.Coop pass. Match 5f328e36 (28 minutes, both HQs
kept alive): `compare_guest_view.py` 21 rows PASS, 0 FAIL, 4 not triggered (2 turret swap, 11 cold mortar, 22 stress shout,
23 ambush); these are the 25 rows of the FIRST audit. Match 41064d94 (case Full, 33 minutes, to the end of the mission):
PASS on both sides, no ensures.

Of the second audit, the logs of 5f328e36 show on both sides: weapon reloads (855 host, 851 guest), shell holes in wrecks
(24, 24), aircraft drop-off texts (3, 3) and fire heat (3, 1; why the guest missed two was not traced). Everything else in
this table, the wall gates and fuel barrels included, is coded and reviewed but was not seen on the guest's screen.

| Area | The guest now gets |
|---|---|
| Combat | ground hits and ricochets of direct-fire guns, craters of airburst shells, armour texts of every shot, module damage texts, charge-up and reload sounds, sniper aim laser, laser impact, strafe hits on units, mine damage number |
| Attached weapons | shots of attached ability weapons and shrapnel turrets, reload animation of turrets and pits |
| Infantry | breach charge, grapple line, blind fire, trench gunner, weapon on the back after a switch, tools in hand, medic icon, squad weapon icon, pickup sound |
| Vehicles | ropes under dropped vehicles, extra death explosions, fire resistance bar, shell holes in wrecks |
| Aircraft | pitch and bank, runway take-off, airbase roof and doors, take-off texts, ground marker, rearm and drop-off sounds, canopies of paratroopers, buildings and team weapons |
| Buildings | training at work, deployed truck's bar and selection size, build smoke, stalled build bar, crane menu, trench ports and plugs, gates in AI walls, fuel barrels beside a Soviet depot |
| Economy | harvester load, saw and unloading bar, storage piles, dumped pack amount, supply crate text and sound, storage-full and low-energy lines, "not enough" lines |
| Panel and orders | ability buttons that change, expansion slots, behaviour icons, garrison bar, stance and shell type after reselecting, node amounts, manning an abandoned gun, unloading at a drop-off, sending aircraft to an airfield |

How it travels: new shot kinds and cues in the event stream, new fields in the slow state pass, runtime actor kind 17
(`WallGate`). Props that belong to no kind are shown with `FRTSNetRuntimeActorNotes::NoteRemnantSpawned`.

To find the next gap: the host logs `RTS_NET_UNTOLD class=...` once for each class it spawned without telling the guest.
Many lines are harmless, because each side makes its own copy. Read the list after a match.

Left out on purpose:

- After a rejoin only: fire and char on old wrecks, ruins of destroyed props, craters, corpses, control groups, running strikes.
- A shell hole made in a wreck while the guest cannot see it.
- Random looks each PC rolls itself: debris, animals, crow, decal sizes.
- Paratrooper order arrow, crew that jumps with a dropped gun, repair crew outlines, tow sway, pulse aura.
- Skirmish-only rows: Soviet refinery crane and heaps, skirmish music.

Missing for both players, so not a replication gap: victory and defeat music with the debrief, mission jingles, the
Sturmovik take-off call, the command vehicle warning, the alarm lines Spotted and RelayBunker, the supply point capture
tour, the minimap ping of the Forge drop. "Restart level" in the escape menu opens the level again without leaving the
match first.
Fixed 2026-12-30: the two restart buttons are now hidden in every networked match.

## Third audit: sounds and effects (2026-12-23, still protocol 27)

Six readers listed every place in the code that plays a sound, an effect or an animation (`Saved/Multiplayer/audit3/`).
Each row was checked against what the host sends and what the guest plays. Nearly all fixes make the guest play the thing
itself from what it already knew, so the messages did not change and the protocol number stayed.

| Area | What the guest missed, now fixed |
|---|---|
| Machine guns drawn as a bullet stream, Flakvierling | sparks where the rounds hit; the casings, recoil and gunner's montage restarted with every round instead of once a burst |
| Soviet wall shrapnel turret | the whole volley: warning light and ground fan, sounds, smoke, streaks. The trigger is now sent when the warning starts, and withdrawn if the turret gives up |
| Splitter shells, piercing laser | the burst in the air where the shell splits; the laser's impact sound |
| Aircraft | the staged crash (ploughing on, blasts, fires); engine noise of a tank hanging under its carrier |
| Dropship of the airfield | engine and rotor sounds, the text and sound of delivered resources. The guest also flew a second dropship of its own |
| Vehicles | tracks and dust kept running when standing; pieces that fly off when an add-on plate breaks; the Soviet bottle against vehicles |
| Harvesting | the saw played once per visit instead of once per cut; crash and dust of an emptied metal field |
| Buildings | promotion sound and sparkle of expansions, pits and bunkers; an expansion whose pack-up is called back (its gun stayed hidden, the HQ radar stood still); the teardown when the AI sells walls |
| Map | ambient sound and smoke that belong to a prop now end when the prop dies; fuel crane and fuel truck wreck smoke |
| Both players | the formation markers of a group order (the host did not see them in a match either) |

Left out on purpose:

- Out of view anyway: cargo train engine and cold mortar launch in the fog, a tank idling inside its glider for seconds.
- Animations without sound or effect: poses of knocked-down and bailed-out crew, cover slide, team weapon legs, gun wheels.
- Scorch marks under the fuel truck wreck; the "unit lost" line for a selected soldier who is run over.
- Not in co-op Berlin: GeometryDamage, RaisedGunMount, molten metal of the Harvest variants, bell tower, crows, buried
  vehicles, growing radixite.
- The Blueprint event of a finished pack-up only hides meshes of an actor that is destroyed in the same call. The storage
  and unit-spawned events are empty. (Read in 15 Blueprints, among them the radixite crystals and the tank master.)

`FRTSNetCues::ProofSome` logs most of these on each side with `-RTSNetCueLines` (`SHOWN side=guest what=stream_hit`).

A review of the change found four small mistakes. Three are fixed: the first promotion of an expansion was still silent,
a dropship delivery showed at buildings of an AI or neutral player, and a guest who joined could hear a take-off of a
dropship that was waiting out of sight. One is accepted: if one packet is lost, the wall shrapnel turret shows a volley
that was given up, or misses one. It does no damage.

Tested 2026-12-24: RTS.Net (338) and RTS.Coop (76) pass, and two-player matches of Coop_Berlin (Return and Trains) ran
without an ensure or crash (last one: `c8cff9fa`). Rows 26 to 33 of the guest-view check (`Smoke/PlayCheck/RTSGuestViewEffects.cpp`) force the effects a
normal match rarely shows; `play/compare_guest_view.py` reports them.

Seen on the guest: bullet stream (hits, misses, bursts, rounds), staged crash, silent payload, emptied metal field,
repeated saw, ended ambience, expansion promotion, called-back pack-up, splitter burst, piercing laser, wall shrapnel
volley, bottle against a vehicle, falling fuel crane, dropship delivery. That is every effect the check logs.
Not logged, so only read and reviewed: vehicle dust and tracks, add-on plate pieces, AI wall teardown, formation markers,
fuel truck wreck smoke.

The matches found two faults the review had missed. The dropship's stage was sent as two bytes without the mark (0x80)
that announces the second one, so the host's own format check held it back and no landing ever reached the guest; the
unit test `RTS.Net.Events.DropshipStage` now covers it. And a fuel crane is shared by the engine, not by our own messages, so its
death message has no address and never arrived: the crane sank without smoke or marks. The guest now plays them itself
once its crane starts to sink (`MissionFuelCraneNet.cpp`).

The rows need the guest's camera at its base, because the host sends short effects only near it. With graphics an
offscreen window follows the desktop cursor, so the check now switches edge scrolling off. The reload bar (row 17) needs
graphics: with `-nullrhi` it always fails.

Known and left alone: when port 7777 is taken, the lobby opens on 7778 but the mission listens on 7777 again, and the
guest never gets in (`Lobby/Online/RTSLanSession.cpp`).

## The audit

Listen host + guest. By reading code only: nothing was changed, built or run for this list, and Blueprint graphs were not
inspected. "Confirmed" = the host-only path was read, the host sends nothing for it, and no receiver on the guest
makes up for it (C++ only). An early return on the guest alone was not counted as proof.
Raw evidence per area: `Saved/Multiplayer/codex/guestgaps/<area>/handback.md` (not re-checked line by line).

## Confirmed: missing or wrong in the world

| # | What the guest misses | Why | Code |
|---|---|---|---|
| 1 | Soviet reinforcement train (Berlin rail attacks); the units just appear | Spawned by the host's enemy policy; no runtime kind, class does not replicate, no train code on the guest | `Game/Coop/Enemy/Scripts/CoopEnemyRail.cpp:31`, `Game/Net/State/RTSNetRuntimeActorKinds.cpp` ClassifySpawned |
| 2 | Turret swap: the old turret stays | The swap runs on the host only, nothing is sent | `TurretSwapComp.cpp` ExecuteSwapNow |
| 3 | Research looks on vehicles: armour plates, night-sight lamps, hatch gunner (or its removal) | The guest gets the list of researched techs, but no effect object is made there, so ApplyOnTank never runs | `PlayerTechManager.cpp` OnTechResearched / CheckTechsToApplyToTank; `RTSOwnerView.cpp` PresentTech |
| 4 | Trench positions (gun or observation post on a trench piece) | ARTSTrenchModification has no runtime kind and is not in the trench state | `RTSFieldTrench.cpp` AddModification |
| 5 | Tank illumination flare | Returns early on the guest; no event | `FlareAimAbilityComponent.cpp` ExecuteAbilityInRange |
| 6 | Rifle-grenade volley from vehicles | No throw id, so neither throw nor explosion is sent | `RifleGrenadeVolleyAimAbilityComponent.cpp` LaunchGrenade |
| 7 | Airburst frag volley | AAirburstFragFlight is host only; no event | `AirburstFragComponent.cpp` Launch |
| 8 | Rocket racks and bomb racks stay empty after a reload | The guest hides a rocket or bomb per launch, only the host's reload shows it again | `AttachedRockets.cpp:954-976, 1007-1019`; `WeaponData.cpp:3841, 4729`; `BombComponent.cpp:88-119, 596` |
| 9 | Glider: nose stays closed, no skid dust | Follower looks carry place and size, no rotation, for class components; its tick is off on the copy | `RTSNetComponentLooks.cpp`, `GliderTankDelivery.cpp` |
| 10 | Selling: sinking structure, smoke, dust, refund text | Played inside the host's ExecuteSale | `Game/Net/Players/RTSOwnerSale.inl` |
| 11 | AI cold mortar: launched shell and mortar wreck | Host only; the freeze strike itself is sent | `SkirmishColdMortarComponent` ShowLaunch / SpawnWreck |
| 12 | Low-power look of the guest's own buildings | Energy components do not register with the guest's passive wallet | `RTSOwnerWallet.inl` RegisterEnergyComponent; `EnergyComp.cpp` |

## Confirmed: texts, bars and selected-unit panel

| # | What the guest misses | Code |
|---|---|---|
| 13 | Income amounts at drop-off | `ResourceDropOff.cpp` CreateTextOfDropOff |
| 14 | Harvester texts: no drop-off, waiting, cargo dumped | `Harvester.cpp` 1865, 2178, 2225 |
| 15 | Team weapon texts: deploying, packing, abandoning | `TeamWeaponController.cpp` 2602-2675 |
| 16 | Progress bars: reinforcement, field construction, turret swap, aircraft rearming | `SquadReinforcementComponent.cpp:547`, `FieldConstructionAbilityComponent.cpp:528`, `TurretSwapComp.cpp:179`, `AircraftReloadManager.cpp:195` |
| 17 | Weapon reload bar in the unit panel | `WeaponData.cpp` Reload returns on the guest and no message sets the reload state, so GetReloadProgress is 0 |
| 18 | XP bar: rank is right, progress is not | `HealthComponentNet.cpp` NetCopy_ApplyLevel sends the level only |
| 19 | Ammo indicator above vehicles does not follow the magazine | `RTSOwnerView.cpp:562` writes the count without OnMagConsumed |
| 20 | Resource converter text and sound | `ResourceConverterComponent_ResourceTick.inl` |

## Confirmed: sound

| # | What the guest misses | Code |
|---|---|---|
| 21 | Infantry idle and combat chatter | `SquadUnitSpatialVoiceLinePlayer.cpp:76` |
| 22 | Stress shout | `SquadUnitStress.cpp` StartStress |
| 23 | First-contact warning for dug-in SU-85s | `TankMaster.cpp` OnFireWeapon |

## Reported by the audit, not confirmed (handled in the second audit)

- Squad weapon icon above the health bar: set only by OnAllSquadUnitsLoaded, which the guest never reaches; the icon the
  Blueprint shows by default is unknown.
- Active effects (behaviours) in the selected-unit panel; stance and target preference buttons after reselecting.
- Ropes under tanks delivered by aircraft; glider tug and cable; aircraft marker height; runway take-off pitch; airbase roof doors.
- Harvester cargo and resource amounts on hover; unloading bar; storage piles on deployed trucks; dumped pack amount;
  saw animation; bay preview; repair post crew.
- Unload crane idle when the dock event comes early (`RTSWorldDock.cpp` looks once within 500 cm); Soviet building crane;
  Soviet trainee squads and training bars.
- Dig-in progress bar; stressed firing pose; cover-entry pose; stowed weapon after a switch; night optics looks; pickup sound.
- Merged ground fires; grapple cables; flashbang light; fire-resistance indicator; bomb counters.
- Rejoining: nuke crater and running strikes. Radixite growth and animals may differ per PC.

## Checked and dropped

- Air raid warning for the ally's strike: the warning lists hold Soviet abilities only (`DefaultGame.ini`), so a German
  ally cannot set it off. It would matter only with an allied Soviet player.

## Shape of a fix

- 13-16 are one family: a small "world text / timed bar" message to the owner would cover them.
- 5-7 fit the event stream as new shot kinds; 8 needs a "reloaded" note; 1 and 4 need a runtime actor kind.
- 2 and 3 are lasting looks, so they belong in state (a rejoining guest needs them too), not in events.
- Any wire change needs a protocol bump (23 at the time of the audit); follow the checklist used for the minimap icons.
