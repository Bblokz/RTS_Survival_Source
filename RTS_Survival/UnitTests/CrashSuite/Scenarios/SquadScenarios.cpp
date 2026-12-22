// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeAbilityTypes/GrenadeAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/Reinforcement/ReinforcementPoint.h"
#include "RTS_Survival/Units/Squads/Reinforcement/SquadReinforcementComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSCrashSuite::Squads::Infantry
{
	const TCHAR* const MauserSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const MosinSquad = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const GrenadeSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/JagerTrupp/Squad_Ger_JagerTrupp.Squad_Ger_JagerTrupp_C");
	const TCHAR* const ScavengerSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/Squad_Ger_Scavengers.Squad_Ger_Scavengers_C");
	const TCHAR* const MedicSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Barracks_Infantry/Scavengers/Squad_Ger_MedicScavengers.Squad_Ger_MedicScavengers_C");
	const TCHAR* const PioneerSquad = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/T2/SturmPioneer/Squad_Ger_SturmPioneers.Squad_Ger_SturmPioneers_C");
	const TCHAR* const PanzerTank = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C");
	const TCHAR* const RifleOnGround = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/Items/WeaponPickups/GerWpPickups/Ger_WeaponPickup_STG44.Ger_WeaponPickup_STG44_C");
	const TCHAR* const ScavengeWreck = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/DestroyedTanks/German/Light/PZ38T/ScavObj_Ger_Pz38T.ScavObj_Ger_Pz38T_C");
	const TCHAR* const CaptureBunker = TEXT(
		"/Game/RTS_Survival/Blueprints/Environment/CaptureObjects/Bunkers/BP_CaptureBunker_37MM.BP_CaptureBunker_37MM_C");

	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float LoadTimeoutSeconds = 15.f;
	constexpr float EventTimeoutSeconds = 12.f;
	constexpr float ShortWaitSeconds = 0.5f;
	constexpr float AftermathSeconds = 3.f;
	constexpr float NearDistance = 400.f;
	constexpr float WalkDistance = 900.f;
	constexpr float FireDistance = 1400.f;
	constexpr float FarDistance = 2600.f;
	constexpr float WoundDamage = 30.f;
	constexpr float LethalSoldierDamage = 100000000.f;
	constexpr float VehicleDamageShare = 0.5f;
	constexpr int32 ResourceGrant = 2000;
	constexpr float ProviderRadius = 2000.f;
	constexpr float ReinforceTimeoutSeconds = 30.f;
	constexpr float RallyNotSelectableSeconds = 1.f;
	constexpr float CoverMoveWaitSeconds = 0.3f;
	constexpr float CoverSettleSeconds = 1.f;
	constexpr float EngageSeconds = 1.5f;
	constexpr float SwapTimerWaitSeconds = 0.2f;
	constexpr float SwapFinishSeconds = 1.5f;
	constexpr float SwitchTimerWaitSeconds = 0.3f;
	constexpr float GrenadeWindUpSeconds = 2.f;
	constexpr float GrenadeFlightSeconds = 1.f;
	constexpr float GrenadeAftermathSeconds = 4.f;
	constexpr float SalvageTeleportSeconds = 1.f;
	constexpr float TankSettleSeconds = 1.f;
	constexpr float HealingSeconds = 2.f;
	constexpr float CrushDistance = 500.f;
	constexpr float DeathMontageSeconds = 0.2f;
	constexpr float RagdollSeconds = 2.5f;
	constexpr float ReinforceTimerWaitSeconds = 0.2f;

	using FSquadPtr = TWeakObjectPtr<ASquadController>;

	struct FState
	{
		FSquadPtr Own;
		FSquadPtr Other;
		TWeakObjectPtr<AActor> Thing;
		TArray<TWeakObjectPtr<AActor>> Bodies;
		TMap<ERTSResourceType, int32> ResourcesBefore;
		int32 SoldiersBefore = 0;
		float HealthAfterDamage = 0.f;
	};

	using FStateRef = TSharedRef<FState>;

	TArray<AActor*> Soldiers(const FSquadPtr& Squad)
	{
		TArray<AActor*> Result;
		if (not Squad.IsValid())
		{
			return Result;
		}
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			Result.Add(Soldier);
		}
		return Result;
	}

	TArray<AActor*> Controller(const FSquadPtr& Squad)
	{
		return TArray<AActor*>{Squad.Get()};
	}

	TArray<AActor*> Single(const TWeakObjectPtr<AActor>& Actor)
	{
		return TArray<AActor*>{Actor.Get()};
	}

	bool IsReady(const FSquadPtr& Squad)
	{
		return not Squad.IsValid() || Squad->GetIsSquadFullyLoadedAndInitialized();
	}

	FSquadPtr SpawnSquad(FScenario& Scenario, const TCHAR* ClassPath, const int32 Player, const FVector& Offset)
	{
		return Scenario.SpawnUnitAs<ASquadController>(ClassPath, Player, Scenario.GetGround(Offset));
	}

	/** Queues the spawn of one player squad and, when asked, one enemy squad, and waits for their soldiers. */
	void QueueSquads(FScenario& Scenario, const FStateRef& State, const TCHAR* OwnClass, const float EnemyDistance)
	{
		Scenario.Do(TEXT("spawn squads"), [&Scenario, State, OwnClass, EnemyDistance]
		{
			State->Own = SpawnSquad(Scenario, OwnClass, HumanPlayer, FVector::ZeroVector);
			if (EnemyDistance > 0.f)
			{
				State->Other = SpawnSquad(Scenario, MosinSquad, EnemyPlayer, FVector(EnemyDistance, 0.f, 0.f));
			}
		});
		Scenario.WaitUntil(TEXT("squads loaded"), [State] { return IsReady(State->Own) && IsReady(State->Other); },
		                   LoadTimeoutSeconds);
		Scenario.Wait(ShortWaitSeconds);
	}

	void OrderMove(FScenario& Scenario, const FSquadPtr& Squad, const FVector& Offset)
	{
		if (Squad.IsValid())
		{
			(void)Squad->MoveToLocation(Scenario.GetGround(Offset), true, FRotator::ZeroRotator);
		}
	}

	void QueueMoveOrder(FScenario& Scenario, const FStateRef& State, const FVector& Offset)
	{
		Scenario.Do(TEXT("move survivors"), [&Scenario, State, Offset] { OrderMove(Scenario, State->Own, Offset); });
	}

	void AttackFirstSoldier(const FSquadPtr& Attacker, const FSquadPtr& Target)
	{
		const TArray<AActor*> Targets = Soldiers(Target);
		if (Attacker.IsValid() && not Targets.IsEmpty())
		{
			(void)Attacker->AttackActor(Targets[0], true);
		}
	}

	AActor* SpawnProp(FScenario& Scenario, const TCHAR* ClassPath, const FVector& Offset)
	{
		UClass* const PropClass = LoadClass<AActor>(nullptr, ClassPath);
		if (not Scenario.Check(IsValid(PropClass), FString::Printf(TEXT("class_loads:%s"), ClassPath)))
		{
			return nullptr;
		}
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* const Prop = Scenario.GetWorld().SpawnActor<AActor>(
			PropClass, Scenario.GetGround(Offset), FRotator::ZeroRotator, Parameters);
		(void)Scenario.Check(IsValid(Prop), FString::Printf(TEXT("prop_spawns:%s"), *PropClass->GetName()));
		Scenario.Track(Prop);
		return Prop;
	}

	void DamageActor(AActor* Actor, const float Damage)
	{
		if (IsValid(Actor))
		{
			UGameplayStatics::ApplyDamage(Actor, Damage, nullptr, nullptr, UDamageType::StaticClass());
		}
	}

	void DamageSoldiers(const FSquadPtr& Squad, const float Damage)
	{
		for (AActor* Soldier : Soldiers(Squad))
		{
			DamageActor(Soldier, Damage);
		}
	}

	/** Writes where every soldier is, so a missed arrival can be told apart from a refused or never issued order. */
	void LogArrival(const TCHAR* What, const FSquadPtr& Squad, const AActor* Target)
	{
		if (not Squad.IsValid() || not IsValid(Target))
		{
			return;
		}
		const FVector TargetLocation = Target->GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("RTS_CRASH_DIAG %s squad=%s command=%s target=%s target_speed=%.0f"), What,
		       *Squad->GetName(), *UEnum::GetValueAsString(Squad->GetActiveCommandID()), *TargetLocation.ToCompactString(),
		       Target->GetVelocity().Size());
		for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_CRASH_DIAG %s soldier=%s at=%s distance_2d=%.0f speed=%.0f pathing=%d"),
			       What, *Soldier->GetName(), *Soldier->GetActorLocation().ToCompactString(),
			       FVector::Dist2D(Soldier->GetActorLocation(), TargetLocation), Soldier->GetVelocity().Size(),
			       Soldier->GetIsPathFollowingActive() ? 1 : 0);
		}
	}

	void QueueArrivalLog(FScenario& Scenario, const FStateRef& State, const TCHAR* What)
	{
		Scenario.Do(TEXT("log arrival"), [State, What] { LogArrival(What, State->Own, State->Thing.Get()); });
	}

	bool IsAnySoldierNear(const FSquadPtr& Squad, const FVector& Location, const float Distance)
	{
		for (const AActor* Soldier : Soldiers(Squad))
		{
			if (FVector::Dist2D(Soldier->GetActorLocation(), Location) < Distance)
			{
				return true;
			}
		}
		return false;
	}

	/** Proves that the order is still being carried out at the kill points that follow. */
	void QueueProveCommand(FScenario& Scenario, const FStateRef& State, const EAbilityID Ability)
	{
		Scenario.Do(TEXT("order is running"), [&Scenario, State, Ability]
		{
			if (Scenario.GetHasKilled() || not State->Own.IsValid())
			{
				return;
			}
			(void)Scenario.Check(State->Own->GetActiveCommandID() == Ability, TEXT("order_is_running"));
		});
	}
}

using namespace RTSCrashSuite;

// The squad dies before its soldiers finished loading, and while the 0.5 s rally timer of a trained squad runs.
RTS_CRASH_SCENARIO(FSquadsSpawnRally, "Field.Squads.SpawnRally", EGroup::Field, TEXT("spawned"),
                   TEXT("rally_squad"), TEXT("rally_target"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State]
	{
		State->Own = SpawnSquad(Scenario, MauserSquad, HumanPlayer, FVector::ZeroVector);
		State->Other = SpawnSquad(Scenario, MosinSquad, EnemyPlayer, FVector(FarDistance, 0.f, 0.f));
	});
	Scenario.KillPoint(TEXT("spawned"), [State] { return Controller(State->Own); });
	Scenario.WaitUntil(TEXT("squads loaded"), [State] { return IsReady(State->Own) && IsReady(State->Other); },
	                   LoadTimeoutSeconds);
	Scenario.Do(TEXT("hold, set rally order on a target, release"), [&Scenario, State]
	{
		if (not State->Own.IsValid())
		{
			return;
		}
		State->Own->OnRTSUnitSpawned(true, 0.f, FVector::ZeroVector);
		const FSquadPtr Target = State->Other;
		State->Own->SetSpawnRallyOrder([Target](ASquadController& Squad)
		{
			const TArray<AActor*> Targets = Soldiers(Target);
			return not Targets.IsEmpty() && Squad.AttackActor(Targets[0], true) == ECommandQueueError::NoError;
		});
		State->Own->OnRTSUnitSpawned(false, RallyNotSelectableSeconds, Scenario.GetGround(FVector(0.f, WalkDistance, 0.f)));
	});
	Scenario.KillPoint(TEXT("rally_squad"), [State] { return Soldiers(State->Own); });
	Scenario.KillPoint(TEXT("rally_target"), [State] { return Soldiers(State->Other); });
	Scenario.Wait(AftermathSeconds);
}

// Soldiers, then the controller, die on the march and on the way into cover; survivors get new orders.
RTS_CRASH_SCENARIO(FSquadsMoveAndCover, "Field.Squads.MoveAndCover", EGroup::Field, TEXT("moving"),
                   TEXT("to_cover"), TEXT("cover_controller"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, MauserSquad, 0.f);
	QueueMoveOrder(Scenario, State, FVector(FarDistance, 0.f, 0.f));
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("moving"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.Do(TEXT("enter cover and hold"), [State]
	{
		if (State->Own.IsValid())
		{
			(void)State->Own->EnterCoverAndHold(true);
		}
	});
	Scenario.Wait(CoverMoveWaitSeconds);
	Scenario.KillPoint(TEXT("to_cover"), [State] { return Soldiers(State->Own); });
	Scenario.KillPoint(TEXT("cover_controller"), [State] { return Controller(State->Own); });
	Scenario.Wait(CoverSettleSeconds);
	QueueMoveOrder(Scenario, State, FVector(0.f, WalkDistance, 0.f));
	Scenario.Wait(AftermathSeconds);
}

// A firefight: the ordered target, the other squad and the shooters die with shots in the air.
RTS_CRASH_SCENARIO(FSquadsAttack, "Field.Squads.Attack", EGroup::Field, TEXT("target"), TEXT("target_squad"),
                   TEXT("shooters"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, MauserSquad, FireDistance);
	Scenario.Do(TEXT("attack"), [State] { AttackFirstSoldier(State->Own, State->Other); });
	Scenario.Wait(EngageSeconds);
	Scenario.KillPoint(TEXT("target"), [State] { return Soldiers(State->Other); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("target_squad"), [State] { return Controller(State->Other); });
	Scenario.KillPoint(TEXT("shooters"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.Do(TEXT("attack again"), [State] { AttackFirstSoldier(State->Own, State->Other); });
	Scenario.Wait(AftermathSeconds);
}

// Attack-move interrupted by engagement, then a retreat out of the fight with soldiers dying on the way.
RTS_CRASH_SCENARIO(FSquadsAttackMoveRetreat, "Field.Squads.AttackMoveRetreat", EGroup::Field, TEXT("engaging"),
                   TEXT("retreating"), TEXT("retreat_controller"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, MauserSquad, FireDistance);
	Scenario.Do(TEXT("attack move through the enemy"), [&Scenario, State]
	{
		if (State->Own.IsValid())
		{
			(void)State->Own->AttackMoveToLocation(
				Scenario.GetGround(FVector(FarDistance, 0.f, 0.f)), true, FRotator::ZeroRotator);
		}
	});
	Scenario.Wait(EngageSeconds);
	Scenario.KillPoint(TEXT("engaging"), [State] { return Soldiers(State->Other); });
	Scenario.Do(TEXT("retreat"), [&Scenario, State]
	{
		if (State->Own.IsValid())
		{
			(void)State->Own->RetreatToLocation(Scenario.GetGround(FVector(-WalkDistance, 0.f, 0.f)), true);
		}
	});
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("retreating"), [State] { return Soldiers(State->Own); });
	Scenario.KillPoint(TEXT("retreat_controller"), [State] { return Controller(State->Own); });
	Scenario.Wait(AftermathSeconds);
}

// The weapon or the squad dies on the way to a pickup; the picking soldier dies during the swap timers.
RTS_CRASH_SCENARIO(FSquadsWeaponPickup, "Field.Squads.WeaponPickup", EGroup::Field, TEXT("walking_item"),
                   TEXT("walking_squad"), TEXT("swapping"), TEXT("switching_back"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, MauserSquad, 0.f);
	Scenario.Do(TEXT("pick up"), [&Scenario, State]
	{
		AItemsMaster* const Item = Cast<AItemsMaster>(
			SpawnProp(Scenario, RifleOnGround, FVector(WalkDistance, 0.f, 0.f)));
		State->Thing = Item;
		if (IsValid(Item) && State->Own.IsValid())
		{
			(void)Scenario.Check(State->Own->PickupItem(Item, true) == ECommandQueueError::NoError,
			                     TEXT("pickup_accepted"));
		}
	});
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("walking_item"), [State] { return Single(State->Thing); });
	Scenario.KillPoint(TEXT("walking_squad"), [State] { return Soldiers(State->Own); });
	Scenario.WaitUntil(TEXT("item taken"), [State] { return not State->Thing.IsValid() || not State->Own.IsValid(); },
	                   EventTimeoutSeconds);
	QueueArrivalLog(Scenario, State, TEXT("pickup"));
	Scenario.Wait(SwapTimerWaitSeconds);
	Scenario.KillPoint(TEXT("swapping"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(SwapFinishSeconds);
	Scenario.Do(TEXT("switch weapons"), [State]
	{
		if (State->Own.IsValid())
		{
			(void)State->Own->SwitchWeapons(true);
		}
	});
	Scenario.Wait(SwitchTimerWaitSeconds);
	Scenario.KillPoint(TEXT("switching_back"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(AftermathSeconds);
}

// Throwers die while running up, during the wind-up and with the grenade in the air.
RTS_CRASH_SCENARIO(FSquadsGrenade, "Field.Squads.Grenade", EGroup::Field, TEXT("running"), TEXT("winding_up"),
                   TEXT("in_air"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, GrenadeSquad, FarDistance);
	Scenario.Do(TEXT("throw"), [&Scenario, State]
	{
		if (not State->Own.IsValid())
		{
			return;
		}
		const UGrenadeComponent* const Grenades = State->Own->FindComponentByClass<UGrenadeComponent>();
		if (not Scenario.Check(IsValid(Grenades), TEXT("has_grenades")))
		{
			return;
		}
		const FVector Target = Scenario.GetGround(FVector(FarDistance, 0.f, 0.f));
		(void)Scenario.Check(State->Own->ThrowGrenade(Target, true, Grenades->GetGrenadeAbilityType())
		                     == ECommandQueueError::NoError, TEXT("grenade_accepted"));
	});
	Scenario.Wait(ShortWaitSeconds);
	QueueProveCommand(Scenario, State, EAbilityID::IdThrowGrenade);
	Scenario.KillPoint(TEXT("running"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(GrenadeWindUpSeconds);
	Scenario.KillPoint(TEXT("winding_up"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(GrenadeFlightSeconds);
	Scenario.KillPoint(TEXT("in_air"), [State] { return Controller(State->Own); });
	Scenario.Wait(GrenadeAftermathSeconds);
}

// The wreck or the scavengers die on the way and while the salvage runs.
RTS_CRASH_SCENARIO(FSquadsScavenge, "Field.Squads.Scavenge", EGroup::Field, TEXT("walking_wreck"),
                   TEXT("walking_squad"), TEXT("working_wreck"), TEXT("working_squad"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, ScavengerSquad, 0.f);
	Scenario.Do(TEXT("scavenge"), [&Scenario, State]
	{
		State->Thing = SpawnProp(Scenario, ScavengeWreck, FVector(WalkDistance, 0.f, 0.f));
		if (State->Thing.IsValid() && State->Own.IsValid())
		{
			(void)Scenario.Check(State->Own->ScavengeObject(State->Thing.Get(), true) == ECommandQueueError::NoError,
			                     TEXT("scavenge_accepted"));
		}
	});
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("walking_wreck"), [State] { return Single(State->Thing); });
	Scenario.KillPoint(TEXT("walking_squad"), [State] { return Soldiers(State->Own); });
	Scenario.WaitUntil(TEXT("salvage started"), [State]
	{
		const AScavengeableObject* const Wreck = Cast<AScavengeableObject>(State->Thing.Get());
		return not IsValid(Wreck) || not State->Own.IsValid() || not Wreck->GetCanScavenge();
	}, EventTimeoutSeconds);
	// The 2 s teleport onto the scavenge sockets is pending here.
	Scenario.Wait(SalvageTeleportSeconds);
	Scenario.KillPoint(TEXT("working_wreck"), [State] { return Single(State->Thing); });
	Scenario.KillPoint(TEXT("working_squad"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(AftermathSeconds);
}

// Squad repair: the vehicle or the repairing soldiers die while walking over and while the repair timer ticks.
RTS_CRASH_SCENARIO(FSquadsRepair, "Field.Squads.Repair", EGroup::Field, TEXT("approach"), TEXT("repair_vehicle"),
                   TEXT("repair_squad"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, PioneerSquad, 0.f);
	Scenario.Do(TEXT("spawn tank"), [&Scenario, State]
	{
		State->Thing = Scenario.SpawnUnit(PanzerTank, HumanPlayer, Scenario.GetGround(FVector(WalkDistance, 0.f, 0.f)));
	});
	Scenario.Wait(TankSettleSeconds);
	Scenario.Do(TEXT("damage and repair"), [&Scenario, State]
	{
		if (not State->Thing.IsValid() || not State->Own.IsValid())
		{
			return;
		}
		const UHealthComponent* const Health = State->Thing->FindComponentByClass<UHealthComponent>();
		if (not Scenario.Check(IsValid(Health), TEXT("tank_has_health")))
		{
			return;
		}
		DamageActor(State->Thing.Get(), Health->GetCurrentHealth() * VehicleDamageShare);
		State->HealthAfterDamage = Health->GetCurrentHealth();
		(void)Scenario.Check(State->Own->RepairActor(State->Thing.Get(), true) == ECommandQueueError::NoError,
		                     TEXT("repair_accepted"));
	});
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("approach"), [State] { return Single(State->Thing); });
	Scenario.WaitUntil(TEXT("health rises"), [&Scenario, State]
	{
		if (Scenario.GetHasKilled() || not State->Thing.IsValid() || not State->Own.IsValid())
		{
			return true;
		}
		const UHealthComponent* const Health = State->Thing->FindComponentByClass<UHealthComponent>();
		return not IsValid(Health) || Health->GetCurrentHealth() > State->HealthAfterDamage;
	}, EventTimeoutSeconds);
	Scenario.KillPoint(TEXT("repair_vehicle"), [State] { return Single(State->Thing); });
	Scenario.KillPoint(TEXT("repair_squad"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(AftermathSeconds);
}

// An ordered heal: the patients, their squad or the medics die on the way and while healing.
RTS_CRASH_SCENARIO(FSquadsHeal, "Field.Squads.Heal", EGroup::Field, TEXT("patient"), TEXT("medics"),
                   TEXT("patient_squad"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, MedicSquad, 0.f);
	Scenario.Do(TEXT("spawn patients"), [&Scenario, State]
	{
		State->Other = SpawnSquad(Scenario, MauserSquad, HumanPlayer, FVector(WalkDistance, 0.f, 0.f));
	});
	Scenario.WaitUntil(TEXT("patients loaded"), [State] { return IsReady(State->Other); }, LoadTimeoutSeconds);
	Scenario.Do(TEXT("wound and heal"), [&Scenario, State]
	{
		DamageSoldiers(State->Other, WoundDamage);
		const TArray<AActor*> Patients = Soldiers(State->Other);
		if (State->Own.IsValid() && not Patients.IsEmpty())
		{
			(void)Scenario.Check(State->Own->HealTarget(Patients[0], true) == ECommandQueueError::NoError,
			                     TEXT("heal_accepted"));
		}
	});
	Scenario.Wait(HealingSeconds);
	QueueProveCommand(Scenario, State, EAbilityID::IdHeal);
	Scenario.KillPoint(TEXT("patient"), [State] { return Soldiers(State->Other); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("medics"), [State] { return Soldiers(State->Own); });
	Scenario.KillPoint(TEXT("patient_squad"), [State] { return Controller(State->Other); });
	Scenario.Wait(AftermathSeconds);
}

// The capture point or the squad dies while walking there and after the squad gave soldiers to it.
RTS_CRASH_SCENARIO(FSquadsCapture, "Field.Squads.Capture", EGroup::Field, TEXT("walking_point"),
                   TEXT("walking_squad"), TEXT("capturing"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, MauserSquad, 0.f);
	Scenario.Do(TEXT("capture"), [&Scenario, State]
	{
		State->Thing = SpawnProp(Scenario, CaptureBunker, FVector(FireDistance, 0.f, 0.f));
		if (State->Thing.IsValid() && State->Own.IsValid())
		{
			State->SoldiersBefore = State->Own->GetSquadUnitsCount();
			(void)Scenario.Check(State->Own->CaptureActor(State->Thing.Get(), true) == ECommandQueueError::NoError,
			                     TEXT("capture_accepted"));
		}
	});
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("walking_point"), [State] { return Single(State->Thing); });
	Scenario.KillPoint(TEXT("walking_squad"), [State] { return Soldiers(State->Own); });
	Scenario.WaitUntil(TEXT("soldiers given"), [&Scenario, State]
	{
		return Scenario.GetHasKilled() || not State->Thing.IsValid() || not State->Own.IsValid()
			|| State->Own->GetSquadUnitsCount() < State->SoldiersBefore;
	}, EventTimeoutSeconds);
	QueueArrivalLog(Scenario, State, TEXT("capture"));
	Scenario.KillPoint(TEXT("capturing"), [State] { return Single(State->Thing); });
	Scenario.Wait(AftermathSeconds);
}

// A tank drives through enemy infantry: tank or squad die while soldiers are being run over.
RTS_CRASH_SCENARIO(FSquadsVehicleCrush, "Field.Squads.VehicleCrush", EGroup::Field, TEXT("tank"), TEXT("crushed"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn tank and squad in its way"), [&Scenario, State]
	{
		State->Thing = Scenario.SpawnUnit(PanzerTank, HumanPlayer, Scenario.GetGround(FVector::ZeroVector));
		State->Other = SpawnSquad(Scenario, MosinSquad, EnemyPlayer, FVector(WalkDistance, 0.f, 0.f));
	});
	Scenario.WaitUntil(TEXT("squad loaded"), [State] { return IsReady(State->Other); }, LoadTimeoutSeconds);
	Scenario.Do(TEXT("drive through"), [&Scenario, State]
	{
		if (ICommands* const Tank = Cast<ICommands>(State->Thing.Get()))
		{
			(void)Tank->MoveToLocation(Scenario.GetGround(FVector(FarDistance, 0.f, 0.f)), true, FRotator::ZeroRotator);
		}
	});
	Scenario.WaitUntil(TEXT("tank reaches the squad"), [&Scenario, State]
	{
		if (Scenario.GetHasKilled() || not State->Thing.IsValid() || not State->Other.IsValid())
		{
			return true;
		}
		// The nearest soldier, not the squad centre: soldiers step out of a hull's way, which spreads them.
		return IsAnySoldierNear(State->Other, State->Thing->GetActorLocation(), CrushDistance);
	}, EventTimeoutSeconds);
	Scenario.Do(TEXT("log crush"), [State] { LogArrival(TEXT("crush"), State->Other, State->Thing.Get()); });
	Scenario.KillPoint(TEXT("tank"), [State] { return Single(State->Thing); });
	Scenario.Wait(ShortWaitSeconds);
	Scenario.KillPoint(TEXT("crushed"), [State] { return Soldiers(State->Other); });
	Scenario.Wait(AftermathSeconds);
}

// Soldiers or the whole squad die while parachuting; the drop then ends on what is left.
RTS_CRASH_SCENARIO(FSquadsParachute, "Field.Squads.Parachute", EGroup::Field, TEXT("dropping"),
                   TEXT("dropping_controller"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn in a drop"), [&Scenario, State]
	{
		State->Own = SpawnSquad(Scenario, MauserSquad, HumanPlayer, FVector::ZeroVector);
		if (State->Own.IsValid())
		{
			State->Own->BeginParachuteDrop();
		}
	});
	Scenario.WaitUntil(TEXT("squad loaded"), [State] { return IsReady(State->Own); }, LoadTimeoutSeconds);
	Scenario.Do(TEXT("still dropping"), [&Scenario, State]
	{
		if (State->Own.IsValid())
		{
			(void)Scenario.Check(State->Own->GetIsInParachuteDrop(), TEXT("is_dropping"));
		}
	});
	Scenario.KillPoint(TEXT("dropping"), [State] { return Soldiers(State->Own); });
	Scenario.KillPoint(TEXT("dropping_controller"), [State] { return Controller(State->Own); });
	Scenario.Do(TEXT("land"), [State]
	{
		if (State->Own.IsValid())
		{
			State->Own->EndParachuteDrop();
		}
	});
	QueueMoveOrder(Scenario, State, FVector(WalkDistance, 0.f, 0.f));
	Scenario.Wait(AftermathSeconds);
}

// Bodies of a wiped squad are removed during the death montage and while they ragdoll.
RTS_CRASH_SCENARIO(FSquadsBodies, "Field.Squads.Bodies", EGroup::Field, TEXT("montage"), TEXT("ragdoll"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, MauserSquad, 0.f);
	QueueMoveOrder(Scenario, State, FVector(FarDistance, 0.f, 0.f));
	Scenario.Wait(ShortWaitSeconds);
	Scenario.Do(TEXT("wipe the squad"), [State]
	{
		for (AActor* Soldier : Soldiers(State->Own))
		{
			State->Bodies.Add(Soldier);
		}
		DamageSoldiers(State->Own, LethalSoldierDamage);
	});
	const auto GetBodies = [State]
	{
		TArray<AActor*> Bodies;
		for (const TWeakObjectPtr<AActor>& Body : State->Bodies)
		{
			if (Body.IsValid())
			{
				Bodies.Add(Body.Get());
			}
		}
		return Bodies;
	};
	Scenario.Wait(DeathMontageSeconds);
	Scenario.KillPoint(TEXT("montage"), GetBodies);
	Scenario.Wait(RagdollSeconds);
	Scenario.KillPoint(TEXT("ragdoll"), GetBodies);
	Scenario.Wait(AftermathSeconds);
}

namespace RTSCrashSuite::Squads::Infantry
{
	constexpr ERTSResourceType ReinforceResources[] = {
		ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal, ERTSResourceType::Resource_Fuel
	};

	void GrantResources(FScenario& Scenario, const FStateRef& State)
	{
		UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(&Scenario.GetWorld());
		if (not Scenario.Check(IsValid(Resources), TEXT("resource_manager")))
		{
			return;
		}
		for (const ERTSResourceType Type : ReinforceResources)
		{
			State->ResourcesBefore.Add(Type, Resources->GetResourceAmount(Type));
			(void)Resources->AddResource(Type, ResourceGrant);
		}
	}

	void RestoreResources(FScenario& Scenario, const FStateRef& State)
	{
		UPlayerResourceManager* const Resources = FRTS_Statics::GetPlayerResourceManager(&Scenario.GetWorld());
		if (not IsValid(Resources))
		{
			return;
		}
		for (const TPair<ERTSResourceType, int32>& Before : State->ResourcesBefore)
		{
			(void)Resources->AddResource(Before.Key, Before.Value - Resources->GetResourceAmount(Before.Key));
		}
	}

	/** A tank next to the squad that carries a reinforcement point of its own. */
	void SpawnProvider(FScenario& Scenario, const FStateRef& State)
	{
		State->Thing = Scenario.SpawnUnit(PanzerTank, HumanPlayer, Scenario.GetGround(FVector(0.f, NearDistance, 0.f)));
		if (not State->Thing.IsValid())
		{
			return;
		}
		USkeletalMeshComponent* const Mesh = State->Thing->FindComponentByClass<USkeletalMeshComponent>();
		const TArray<FName> Sockets = IsValid(Mesh) ? Mesh->GetAllSocketNames() : TArray<FName>();
		if (not Scenario.Check(not Sockets.IsEmpty(), TEXT("provider_has_socket")))
		{
			return;
		}
		UReinforcementPoint* const Point = NewObject<UReinforcementPoint>(State->Thing.Get());
		Point->RegisterComponent();
		Point->InitReinforcementPoint(Mesh, Sockets[0], HumanPlayer, ProviderRadius);
	}

	void KillOneSoldier(const FStateRef& State)
	{
		const TArray<AActor*> Own = Soldiers(State->Own);
		if (not Own.IsEmpty())
		{
			DamageActor(Own[0], LethalSoldierDamage);
		}
		State->SoldiersBefore = State->Own.IsValid() ? State->Own->GetSquadUnitsCount() : 0;
	}

	bool IsProviderInRange(const FStateRef& State)
	{
		if (not State->Own.IsValid())
		{
			return true;
		}
		const USquadReinforcementComponent* const Component = State->Own->GetSquadReinforcementComponent();
		return IsValid(Component) && IsValid(Component->GetActiveReinforcementPoint());
	}
}

// Reinforcement: squad or provider dies while the reinforcement timer runs; soldiers die as they walk in.
RTS_CRASH_SCENARIO(FSquadsReinforce, "Field.Squads.Reinforce", EGroup::Field, TEXT("pending_squad"),
                   TEXT("pending_soldier"), TEXT("pending_provider"), TEXT("arrived"))
{
	using namespace Squads::Infantry;
	const FStateRef State = MakeShared<FState>();
	QueueSquads(Scenario, State, MauserSquad, 0.f);
	Scenario.Do(TEXT("provider, resources, one loss"), [&Scenario, State]
	{
		GrantResources(Scenario, State);
		SpawnProvider(Scenario, State);
		KillOneSoldier(State);
	});
	Scenario.WaitUntil(TEXT("provider in range"), [State] { return IsProviderInRange(State); }, EventTimeoutSeconds);
	Scenario.Do(TEXT("reinforce"), [&Scenario, State]
	{
		if (State->Own.IsValid())
		{
			(void)Scenario.Check(State->Own->Reinforce(true) == ECommandQueueError::NoError, TEXT("reinforce_accepted"));
		}
	});
	Scenario.Wait(ReinforceTimerWaitSeconds);
	Scenario.KillPoint(TEXT("pending_squad"), [State] { return Controller(State->Own); });
	Scenario.KillPoint(TEXT("pending_soldier"), [State] { return Soldiers(State->Own); });
	Scenario.KillPoint(TEXT("pending_provider"), [State] { return Single(State->Thing); });
	Scenario.WaitUntil(TEXT("reinforced"), [&Scenario, State]
	{
		return Scenario.GetHasKilled() || not State->Own.IsValid() || State->Own->GetSquadUnitsCount() > State->SoldiersBefore;
	}, ReinforceTimeoutSeconds);
	Scenario.KillPoint(TEXT("arrived"), [State] { return Soldiers(State->Own); });
	Scenario.Wait(AftermathSeconds);
	Scenario.Do(TEXT("restore resources"), [&Scenario, State] { RestoreResources(Scenario, State); });
}

#endif // RTS_WITH_CRASH_SUITE
