# M2 round 9 fight diagnosis

## Return and end samples

The table counts soldiers, before any exception for transitions. L counts live combat bytes differing from the last applied order. A counts applied bytes differing from the host snapshot. The comparisons are independent. All ten pairs have identical soldier key sets at each sample.

| Run | Return soldiers | Return L | Return A | Final soldiers | Final L | Final A |
|---|---:|---:|---:|---:|---:|---:|
| r5 clean |89|0|0|89|0|0|
| r5 loss |81|0|0|81|0|0|
| r6 clean |78|1|1|78|0|0|
| r6 loss |75|1|0|74|1|0|
| r7 clean |85|2|0|85|2|0|
| r7 loss |78|0|0|77|0|0|
| r8 clean |80|0|0|80|0|0|
| r8 loss |80|17|0|80|0|0|
| r9 clean |85|0|4|85|0|0|
| r9 loss |87|14|0|87|0|0|

**Decision.** Match the last committed SoldierState at or before client render time to the accepted state. Preserve the raw return snapshot as a second check. If it differs because the host is between polls, require a subsequent publication and live draw of those exact raw bytes on the same body. For an advancing cover exit require the same later proof, without intervening conflicting orders. Log every changed match result between 89 and 94 seconds and take an independent recheck at 91 seconds. End equality remains exact.

**Why.** The host samples its actual animation, while the client draws state batches on their host timestamps. A soldier polling interval is at least 100 ms and can be longer offscreen. The clean client had four pending events at 90.324 seconds (client.log 79835), but the log does not identify their keys. The four mismatched orders at return matched the live poses. The host had new cover orders at the end (host.log 93170?93205), so simply checking end equality cannot prove the intermediate Regular pose. In loss client.log 79163, 5893 is exiting prone cover, with the position moving from 0.421655 to 0.425328 of 2.10 seconds. An exit clears both the source stance and cover pose.

**Rejected.** Sleeping longer can just sample another order. Accepting any live match to a received order could hide a dropped update. Archived logs lack publication and follow-up evidence and receive no retrospective exception.

## Delivery

**Decision.** Protocol 12 prefixes each Look batch with the same one-byte host roster generation used for SoldierState. World format 6 and roster 3 stay unchanged. Both executables must match. See RTS.Net.Events.LookBeforeRoster and KnownBytes.

**Why.** In loss client.log 5694?5701, 3329 and 3341 each lost two Look fields as gone at stamp 12344. Soldiers publish health and maximum health. Assigning the local roster generation at admission prevented the future-slot wait when a batch arrived before the reliable roster. The maximum never changed, so the client clamped health at 100. Both bodies were still present at 94174 and 94196.

**Rejected.** Retrying a stale Look against any future occupant risks applying it to a replacement soldier.

**Decision.** On links already using burst redundancy, retain each transmitted P2 batch for one budgeted copy next pass. Preserve the original batch number, stamp, loss trigger and deduplication.

**Why.** All 606 ShellLaunch events matched. The audio check measures calls to PlayLaunchSoundAtLocation. At stamp 25407 there were 214 host TraceBurst entries (20622?20847) and 88 client entries (18337?18650). At 25.38?25.48 seconds there were 226 host and 100 client launch calls. The old single spare buffer left the subsequent batches of a volley uncovered. Packet-level loss of individual batches and the other 83 calls cannot be reconstructed from these logs.

**Rejected.** Widening the audio tolerance or converting transient bursts to assured traffic would change the intended check or delivery class.

## Repeating the measurement

Run the fight and its loss variant twice each with matching binaries. Keep each run in a separate directory. Judge each run independently with compare_net_smoke_fight.py and the existing --loss switch for each loss run. To report raw rates together from Source after the four runs use

```powershell
$Runs = Get-ChildItem ../Saved/Multiplayer -Directory | Where-Object { $_.Name -match '^m2r10_fightB?(_loss)?$' }
python -B Tools/Multiplayer/compare_net_smoke_fight.py --pose-rates $Runs.FullName
```

FIGHT_SENT records host publication history. FIGHT_UNIT retains live and applied bytes, body, applied host milliseconds, sample seconds, montage, position, writer names and reconciliation decision with its render time. FIGHT_DRAW records actual post-animation observations. Writer names are the EWriter identifiers in RTSNetFightPose.h. Trace collection is restricted to the fight drive in map-test builds.

## Source audit against 86df133d

The 75 changed source files below already exceeded 700 lines at HEAD. None grew. No new source file exceeds 700. The three added RTS_SURVIVAL_API lines in the diff replace declarations of already exported AHPActorObjectsMaster, ACharacterObjectsMaster and AHpPawnMaster with the same exports plus IRTSNetDeathLook. No untracked source introduces an export.

| Source file | Lines | Change from HEAD |
|---|---:|---:|
| `RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.cpp` | 2889 | -24 |
| `RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h` | 967 | 0 |
| `RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.cpp` | 960 | -21 |
| `RTS_Survival/Enemy/AirDrop/EnemyAirDrop.cpp` | 818 | 0 |
| `RTS_Survival/Enemy/ArtilleryBattery/EnemyArtilleryBattery.cpp` | 943 | -21 |
| `RTS_Survival/Enemy/EnemyController/EnemyController.cpp` | 1461 | 0 |
| `RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAIComponent.cpp` | 774 | -188 |
| `RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSubsystem.cpp` | 786 | -48 |
| `RTS_Survival/Enemy/Skirmish/Perception/SkirmishPerceptionComponent.cpp` | 818 | 0 |
| `RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent.cpp` | 2243 | -14 |
| `RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.cpp` | 1028 | 0 |
| `RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.cpp` | 814 | 0 |
| `RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.cpp` | 1558 | 0 |
| `RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallTankBreachComponent.cpp` | 1850 | 0 |
| `RTS_Survival/Environment/FrozenLake/FrozenLakeIceSubsystem.cpp` | 701 | 0 |
| `RTS_Survival/Environment/Splines/DestructibleSpline/DestructibleSplineActor.cpp` | 741 | 0 |
| `RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.cpp` | 2280 | -109 |
| `RTS_Survival/Game/Net/Smoke/RTSNetSmokeSubsystem.cpp` | 832 | -32 |
| `RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.cpp` | 2452 | 0 |
| `RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Paratroopers/GA_Paratroopers.cpp` | 1137 | 0 |
| `RTS_Survival/GlobalAbilitySystem/GlobalAbilities/RadixiteNuke/RadixiteNuke.cpp` | 919 | 0 |
| `RTS_Survival/Interfaces/Commands.cpp` | 4410 | -17 |
| `RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.cpp` | 3876 | 0 |
| `RTS_Survival/Missions/MissionClasses/SecureBaseMission/SecureBaseMission.cpp` | 1016 | -26 |
| `RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackMission.cpp` | 2557 | -67 |
| `RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.cpp` | 5120 | 0 |
| `RTS_Survival/Player/CPPController.cpp` | 10504 | -27 |
| `RTS_Survival/Player/PlayerAudioController/PlayerAudioController.cpp` | 1572 | -31 |
| `RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.cpp` | 1085 | 0 |
| `RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/AttachedRockets.cpp` | 1037 | -6 |
| `RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachedWeaponAbilityComponent.cpp` | 1688 | -106 |
| `RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.cpp` | 1992 | -44 |
| `RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h` | 828 | 0 |
| `RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.cpp` | 1490 | 0 |
| `RTS_Survival/RTSComponents/CargoMechanic/CargoSquad/CargoSquad.cpp` | 726 | 0 |
| `RTS_Survival/RTSComponents/HealthComponent.cpp` | 1282 | -44 |
| `RTS_Survival/Resources/Harvester/Harvester.cpp` | 3552 | 0 |
| `RTS_Survival/Resources/Harvester/Harvester.h` | 911 | 0 |
| `RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.cpp` | 1242 | 0 |
| `RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.cpp` | 1108 | 0 |
| `RTS_Survival/SupplyPoints/SupplyPoint.cpp` | 774 | 0 |
| `RTS_Survival/SurvivalMode/PointsOfInterest/SurvivalPointsOfInterestSubsystem.cpp` | 1035 | -34 |
| `RTS_Survival/Units/Aircraft/AircraftDeath/AircraftDeathComponent.cpp` | 1681 | -6 |
| `RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.cpp` | 4704 | -33 |
| `RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h` | 1215 | 0 |
| `RTS_Survival/Units/SquadController.cpp` | 4960 | -10 |
| `RTS_Survival/Units/SquadController.h` | 1436 | 0 |
| `RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.cpp` | 2866 | -92 |
| `RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/SquadUnitAnimInstance.h` | 1341 | 0 |
| `RTS_Survival/Units/Squads/SquadUnit/SquadUnit.cpp` | 5528 | -42 |
| `RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h` | 1663 | -6 |
| `RTS_Survival/Units/Tanks/CrewEscape/VehicleCrewEscapeSubsystem.cpp` | 2250 | 0 |
| `RTS_Survival/Units/Tanks/TankMaster.cpp` | 2740 | -52 |
| `RTS_Survival/Units/Tanks/TankMaster.h` | 1432 | 0 |
| `RTS_Survival/Units/Tanks/TankMasterModules.cpp` | 1301 | -31 |
| `RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.cpp` | 1869 | -3 |
| `RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.cpp` | 2558 | 0 |
| `RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h` | 881 | 0 |
| `RTS_Survival/Units/TeamWeapons/TeamWeapon.cpp` | 1054 | 0 |
| `RTS_Survival/Units/TeamWeapons/TeamWeaponController.cpp` | 4370 | -43 |
| `RTS_Survival/Units/TeamWeapons/TeamWeaponController.h` | 729 | 0 |
| `RTS_Survival/Utils/AOE/FRTS_AOE.cpp` | 924 | 0 |
| `RTS_Survival/Utils/RTSBlueprintFunctionLibrary.cpp` | 2006 | -39 |
| `RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/WeaponStateAircraftStrafeGun.cpp` | 880 | -29 |
| `RTS_Survival/Weapons/AircraftWeapon/AircraftWeapon.cpp` | 902 | 0 |
| `RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.cpp` | 1267 | -8 |
| `RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.cpp` | 1624 | -8 |
| `RTS_Survival/Weapons/Projectile/Projectile.cpp` | 3613 | 0 |
| `RTS_Survival/Weapons/Projectile/Projectile.h` | 1027 | 0 |
| `RTS_Survival/Weapons/Turret/CPPTurretsMaster.cpp` | 2256 | -12 |
| `RTS_Survival/Weapons/Turret/CPPTurretsMaster.h` | 759 | 0 |
| `RTS_Survival/Weapons/Turret/StandaloneTurret/SovietShrapnelTurret.cpp` | 1004 | -8 |
| `RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.cpp` | 2064 | -5 |
| `RTS_Survival/Weapons/WeaponData/WeaponData.cpp` | 4923 | -97 |
| `RTS_Survival/Weapons/WeaponData/WeaponData.h` | 2666 | -2 |
