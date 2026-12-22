# What the guest does not see (audit, 2026-12-22)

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

## Reported by the audit, not confirmed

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
- Any wire change needs a protocol bump (now 23); follow the checklist used for the minimap icons.
