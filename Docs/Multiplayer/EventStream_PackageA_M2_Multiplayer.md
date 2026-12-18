# M2 package A · Infantry hand-back

**Integration is incomplete.** The final ownership instruction reserves all of `Weapons/**` for B, overriding §4.4’s infantry exception. I left that directory untouched. B’s fire gate exists. The infantry weapon’s own engage timers still need gates.

## Implemented

Paths are relative to `RTS_Survival`. New soldier files are in `Units/Squads/Net`.

- I1–I6, I10–I11 · `RTSNetSoldierState.h` and `RTSNetSoldierCombat.cpp` pack and apply stance, yaw, aiming, cover/peek, suppression, knockdown, loop fire, remaining reload and activity. `NetCopy_ReadCombatState` feeds the core poll. `NetCopy_ApplyCombatState` uses the real anim instance, compensates for late reloads and finishes late cover transitions.
- I5 · `Units/SquadController.cpp::SpawnHostDrivenSoldierPuppet` binds the child weapon through `SetupOwner`. B’s existing `WeaponData.cpp::NetNoteTrigger`, `Weapons/Net/WeaponMounts.cpp::Weapon` and `WeaponBurst.cpp::NetCopy_PlayBurst` supply host counts, real muzzle, montage, trace and sound playback. No duplicate trigger or ammo logic in A.
- I7 · `SquadUnit.cpp::SetupSwappedWeapon` and `OnSecondaryWeapon_SpawnAndInitializeNewWeapon` note the weapon. `RTSNetSoldierLife.cpp::NetCopy_ApplyWeapon` replaces the child and restores aim and switch presentation.
- I8–I9 · `GrenadeComponent.cpp::StartThrowForThrower` and `AGrenadeActor::Explode` note the throw and impact. `GrenadeNetCopy.cpp` uses the pool, hand or muzzle, throw clip, flight arc, fuse warning, authoritative explosion point, effects and sound. No copy fuse decision, damage, flashbang gameplay or burn ticks. Includes rifle shaped-charge appearance and rifle launch feedback.
- I10 · `BehSquadKnockedDown.cpp::KnockDownSoldier` and `NetCopy_Fall` carry the fall direction and play a local clip. `SquadUnitSuppression.cpp`, `SquadUnitStress.cpp`, `SquadUnitAnimInstance.cpp` and `SquadUnit.cpp` gate suppression, stress, local stance rolls and cover search.
- I12–I13 · `SquadUnit.cpp::UnitDies` notes before roster removal. `RTSNetSoldierLife.cpp::NetCopy_PlayDeath` plays the full look even when late, including crush effects, montage, ragdoll and corpse budgets. `UnitDies_EndActor` ends ledger playback. `NetCopy_LeaveRoster` releases membership independently.
- I14–I17 · `RTSNetInfantryPlayers.cpp` registers state, facet, event and Look handlers. `NetCopy_Seat` uses the cargo socket and offset. Carrier resolution retries across spawn order. Crew state drives packing, deploying, role loops, reload reactions and carry walks. Push movement follows keyframes. Puppet spawn seeds health, removal unregisters it, level updates use C’s experience helper and apply camo and rank.
- I18 · Local routing and notices added for soldier kills, squad loss, scavenging and full reinforcement. Soldier and team attack, target, barrage and re-engage paths have client gates. `TeamWeaponBarrage.cpp::FireWeaponsAtLocation` counts attempted client fire. B counts `UWeaponState::Fire`.

## Decisions and remaining gaps

- Used the built protocol 8 field callbacks and varint Carrier because the core owns delivery. Rejected extra RPCs. Carrier names the gun for an on-foot team so separately spawned actors can pair. Crew roles 6/7 encode deploy/pack. Subtype 15 falls back to the squad subtype.
- Used grenade events for rifle grenades because this checkout launches `AGrenadeActor`. Rejected a second shell replay. The settings byte carries ability and shaped-charge bit. Unknown or expired throws lack explosion settings after a one-second retry. Sticky movement, cancellation and mid-flight corrections are approximate. Loop aim uses yaw and weapon range because the record lacks a point.
- Used a UTF-8 class path for rare SoldierWeapon facets because the roster dictionary contains soldier classes. No invented class numbers. Synchronous loads can hitch. First-burst hold is still missing.
- Scavenging plays welding without the protected equipment data. Parachute activity is recorded without the ability’s montage. Squad capture, repair and suppression bits are read but have no dedicated icon playback. Knockdown uses prone pose and fall without separate lying/get-up loops. No new smoke drive under core-owned Game/Net.
- **[BP]** Verify first weapon creation, SetupOwner and auto-engage calls, animation slots and notifies, grenade defaults, health graphs and player-specific audio. No Blueprint was opened.

## REQUESTS TO OTHER OWNERS

- **B** · `Weapons/InfantryWeapon/InfantryWeaponMaster.cpp` include `RTS_Survival/Game/Net/RTSNetRole.h`. Start `SetAutoEngageTargets`, `SetEngageSpecificTarget`, `SetEngageGroundLocation`, `InitiateAutoEngageTimers`, `InitiateSpecificEngageTimers`, `AutoEngage`, `SpecificEngage`, `GetClosestTarget` and `OnTargetsFound` with `if (FRTSNetRole::GetIsConnectedClient(*this)) { return; }`. Keep `SetupOwner` and `PlayWeaponAnimation` live.
- **B/core** · `Weapons/Net/RTSNetWeaponPlayers.cpp::Burst` needs a weapon revision to distinguish a stale child. Hold mismatches up to 300 ms and resolve again before `State->NetCopy_PlayBurst(Count, Interval, AimPoint, Late)`. The current weapon byte alone cannot identify a class swap.
- **D** · `Scavenging/ScavengerComponent/ScavengerComponent.h` expose `friend class ASquadUnit;` for the four equipment defaults used by `OnScavengeStart_SetupScavengeEquipmentMesh`.
- **B** · `GlobalAbilitySystem/GlobalAbilities/Paratroopers/ParachuteDescentComponent.cpp` pass the cast’s montage to `AnimInstance->StartParachuteDescentAnimation(M_Settings.ParachuteMontage)` on the copy, then `StopParachuteDescentAnimation()` at landing.
- **Core** · `Game/Net/State/RTSNetHostSquads.cpp::ReadMember` keep an initial keyframe available for late joiners already seated. Check the seated early return against puppet creation. In `RTSNetClientSquads.cpp::DrawPuppet` skip stale movement while `Puppet.NetCopy_IsSeated()`.

## Verification and smoke

- Python event model and comparator self-test passed. An independent Python check covered 9,504 soldier layouts. File limits, exports, reflected function counts and whitespace passed. Added `RTS.Net.Infantry.State` and `RTS.Net.Infantry.Wire` in `Units/Squads/Tests/RTSNetInfantryTests.cpp`.
- No build, Unreal, automation or smoke run. Compile risks remain around UHT, simultaneous C and B interface edits and the stage-two death ledger. CPU, bytes and audiovisual parity are unmeasured.
- With events enabled on both peers, run two squads 40 m apart for 60 s with one in cover. Expect ≥97% matched poses, ≥98% clean bursts, p95 ≤20 ms, reload count within one, grenade impact within 15 cm and 50 ms, zero own fire and damage. Exercise gun pack/carry/deploy and cargo enter/exit. Under loss, every known death should play once even after slot reuse.
