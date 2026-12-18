// Units USkirmishScoutingComponent holds out of the side's pool: the raid reserve (light vehicles no main wave may
// take) and the repair stops (damaged vehicles parked at the repair post until repaired).

#include "SkirmishScoutingComponent.h"

#include "SkirmishAttackJudgement.h"
#include "SkirmishBaseDefenseComponent.h"
#include "SkirmishEnemyController.h"
#include "SkirmishUnitOrders.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/RepairPostComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/StrategicAIHelpers.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RepairComponent/RepairHelpers/RepairHelpers.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace SkirmishHeldUnitsPrivate
{
	// A vehicle on a repair stop parks this far from the post, on the side it comes from: well inside the crew's reach.
	constexpr double RepairStopDistance = 1200.0;
	// The post stands among other buildings: project the parking spot with a wide box.
	constexpr double RepairStopProjectionExtent = 1500.0;

	float GetHealthRatio(const AActor& Unit)
	{
		const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) ? Health->GetHealthPercentage() : 1.f;
	}

	bool GetHasDamage(const AActor& Unit)
	{
		const UHealthComponent* const Health = Unit.FindComponentByClass<UHealthComponent>();
		return IsValid(Health) && Health->GetHasDamageToRepair();
	}

	/** @return True for a fighting vehicle of the pool (no supply truck) that should stop at the repair post. */
	bool GetNeedsRepairStop(AActor& Unit)
	{
		return Unit.IsA<ATankMaster>() && not FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools(&Unit)
			&& SkirmishAttackJudgement::GetShouldStopForRepair(GetHealthRatio(Unit))
			&& FRTSRepairHelpers::GetIsUnitValidForRepairs(&Unit);
	}

	FVector GetRepairStopLocation(const AActor& RepairPost, const FVector& From)
	{
		const FVector PostLocation = RepairPost.GetActorLocation();
		FVector TowardUnit = (From - PostLocation).GetSafeNormal2D();
		if (TowardUnit.IsNearlyZero())
		{
			TowardUnit = RepairPost.GetActorForwardVector();
		}
		return PostLocation + TowardUnit * RepairStopDistance;
	}

	// Non-const: RTSIsValid takes a mutable actor.
	bool GetIsStandingRepairPost(ABuildingExpansion* Building)
	{
		return RTSFunctionLibrary::RTSIsValid(Building) && Building->GetIsStanding()
			&& IsValid(Building->FindComponentByClass<URepairPostComponent>());
	}
}

void USkirmishScoutingComponent::UpdateHeldUnits(const ASkirmishEnemyController& Controller)
{
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not bM_IsLobbyMatch || not IsValid(DirectControl))
	{
		return;
	}
	// Only while a hostile harvester is known: before that a reserve would only keep light tanks out of the waves.
	const bool bSideRaids = GetShouldKeepRaidersBack(Controller);
	const AActor* const RepairPost = FindRepairPost(Controller);
	UpdateRepairStops(Controller, *DirectControl, RepairPost);
	UpdateRaidReserve(Controller, *DirectControl, bSideRaids, RepairPost);
}

void USkirmishScoutingComponent::UpdateRaidReserve(const ASkirmishEnemyController& Controller,
	UEnemyDirectControlComponent& DirectControl, const bool bSideRaids, const AActor* RepairPost)
{
	if (not bSideRaids)
	{
		for (const FSkirmishHeldUnit& Held : M_RaidReserve)
		{
			if (AActor* const Unit = Held.Unit.Get())
			{
				DirectControl.RegisterDirectControlUnit(Unit);
			}
		}
		M_RaidReserve.Reset();
		return;
	}
	// A damaged reserve vehicle goes back to the pool only when there is a post to mend it.
	PruneHeldUnits(Controller, DirectControl, M_RaidReserve, IsValid(RepairPost), TEXT("raid_reserve"));
	int32 Shortfall = SkirmishAttackJudgement::GetRaidReserveShortfall(bSideRaids, M_RaidReserve.Num());
	if (Shortfall == 0)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	for (AActor* Unit : SkirmishUnitOrders::GetFreePoolUnits(DirectControl, Controller.GetControlledPlayer()))
	{
		const bool bCanServe = IsValid(Unit) && SkirmishUnitOrders::GetIsRaidVehicle(*Unit)
			&& not FStrategicAIHelpers::GetIsExcludedFromEnemyUnitPools(Unit)
			&& not SkirmishAttackJudgement::GetShouldStopForRepair(SkirmishHeldUnitsPrivate::GetHealthRatio(*Unit));
		if (Shortfall == 0 || not bCanServe || not DirectControl.DeregisterDirectControlUnit(Unit))
		{
			continue;
		}
		M_RaidReserve.Add({Unit, Now});
		--Shortfall;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_RAID_RESERVE player=%d hold %s reserve=%d"),
		       Controller.GetControlledPlayer(), *Unit->GetName(), M_RaidReserve.Num());
	}
}

const TCHAR* USkirmishScoutingComponent::GetHeldUnitDropReason(const ASkirmishEnemyController& Controller,
	const UEnemyDirectControlComponent& DirectControl, const FSkirmishHeldUnit& Held, const bool bReleaseDamaged) const
{
	AActor* const Unit = Held.Unit.Get();
	if (not RTSFunctionLibrary::RTSIsValid(Unit))
	{
		return TEXT("dead");
	}
	// Back in the pool by another way (a queued return, a refused order): a wave may take it now, so it is not ours.
	if (DirectControl.GetRegisteredDirectControlUnits().Contains(Unit))
	{
		return TEXT("back_in_pool");
	}
	if (DirectControl.GetRetreatGroupUnitsToExclude().Contains(Held.Unit))
	{
		return TEXT("damaged_vehicle_retreat");
	}
	const USkirmishBaseDefenseComponent* const Defense = Controller.FindComponentByClass<USkirmishBaseDefenseComponent>();
	if (IsValid(Defense) && Defense->GetWasOrderedToDefendSince(Unit, Held.HeldAt))
	{
		return TEXT("defending_base");
	}
	if (bReleaseDamaged && SkirmishAttackJudgement::GetShouldStopForRepair(SkirmishHeldUnitsPrivate::GetHealthRatio(*Unit)))
	{
		return TEXT("needs_repair");
	}
	return nullptr;
}

void USkirmishScoutingComponent::PruneHeldUnits(const ASkirmishEnemyController& Controller,
	UEnemyDirectControlComponent& DirectControl, TArray<FSkirmishHeldUnit>& InOutHeld, const bool bReleaseDamaged,
	const TCHAR* ListName) const
{
	TArray<AActor*> ToRelease;
	for (int32 HeldIndex = InOutHeld.Num() - 1; HeldIndex >= 0; --HeldIndex)
	{
		const TCHAR* const Reason = GetHeldUnitDropReason(Controller, DirectControl, InOutHeld[HeldIndex], bReleaseDamaged);
		if (Reason == nullptr)
		{
			continue;
		}
		AActor* const Unit = InOutHeld[HeldIndex].Unit.Get();
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_HELD player=%d drop list=%s unit=%s reason=%s"),
		       Controller.GetControlledPlayer(), ListName, *GetNameSafe(Unit), Reason);
		if (FCString::Strcmp(Reason, TEXT("needs_repair")) == 0)
		{
			ToRelease.Add(Unit);
		}
		InOutHeld.RemoveAt(HeldIndex);
	}
	// Registered after the removal: registering can run callbacks.
	for (AActor* Unit : ToRelease)
	{
		DirectControl.RegisterDirectControlUnit(Unit);
	}
}

TArray<AActor*> USkirmishScoutingComponent::GetReserveRaiders() const
{
	TArray<AActor*> Raiders;
	for (const FSkirmishHeldUnit& Held : M_RaidReserve)
	{
		AActor* const Unit = Held.Unit.Get();
		if (RTSFunctionLibrary::RTSIsValid(Unit) && Raiders.Num() < SkirmishAttackJudgement::RaidMaxUnits)
		{
			Raiders.Add(Unit);
		}
	}
	return Raiders;
}

void USkirmishScoutingComponent::RemoveFromRaidReserve(const TArray<AActor*>& Units)
{
	M_RaidReserve.RemoveAll([&Units](const FSkirmishHeldUnit& Held)
	{
		return Units.Contains(Held.Unit.Get());
	});
}

void USkirmishScoutingComponent::UpdateRepairStops(const ASkirmishEnemyController& Controller,
	UEnemyDirectControlComponent& DirectControl, const AActor* RepairPost)
{
	PruneHeldUnits(Controller, DirectControl, M_RepairStops, false, TEXT("repair_stop"));
	const double Now = GetWorld()->GetTimeSeconds();
	M_RepairGivenUp.RemoveAll([Now](const FSkirmishHeldUnit& GivenUp)
	{
		return not GivenUp.Unit.IsValid() || Now - GivenUp.HeldAt > SkirmishAttackJudgement::RepairRetryCooldownSeconds;
	});
	TArray<TPair<AActor*, const TCHAR*>> ToRelease;
	M_RepairStops.RemoveAll([&](const FSkirmishHeldUnit& Held)
	{
		AActor* const Unit = Held.Unit.Get();
		const TCHAR* Reason = not SkirmishHeldUnitsPrivate::GetHasDamage(*Unit)
			                      ? TEXT("repaired")
			                      : (not IsValid(RepairPost)
				                         ? TEXT("post_lost")
				                         : (Now - Held.HeldAt > SkirmishAttackJudgement::MaxRepairStopSeconds
					                            ? TEXT("timeout")
					                            : nullptr));
		if (Reason == nullptr)
		{
			return false;
		}
		ToRelease.Add({Unit, Reason});
		return true;
	});
	for (const TPair<AActor*, const TCHAR*>& Release : ToRelease)
	{
		const bool bRepaired = FCString::Strcmp(Release.Value, TEXT("repaired")) == 0;
		M_UnitsRepaired += bRepaired ? 1 : 0;
		M_RepairGiveUps += bRepaired ? 0 : 1;
		if (not bRepaired)
		{
			// Not sent again at once, or a vehicle no crew can mend would never rejoin a wave.
			M_RepairGivenUp.Add({Release.Key, Now});
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REPAIR player=%d back %s reason=%s health=%.2f"),
		       Controller.GetControlledPlayer(), *Release.Key->GetName(), Release.Value,
		       SkirmishHeldUnitsPrivate::GetHealthRatio(*Release.Key));
		DirectControl.RegisterDirectControlUnit(Release.Key);
	}
	if (IsValid(RepairPost))
	{
		SendDamagedVehiclesToRepair(Controller, DirectControl, *RepairPost);
	}
}

void USkirmishScoutingComponent::SendDamagedVehiclesToRepair(const ASkirmishEnemyController& Controller,
	UEnemyDirectControlComponent& DirectControl, const AActor& RepairPost)
{
	using namespace SkirmishHeldUnitsPrivate;
	const double Now = GetWorld()->GetTimeSeconds();
	for (AActor* Unit : SkirmishUnitOrders::GetFreePoolUnits(DirectControl, Controller.GetControlledPlayer()))
	{
		const bool bGivenUpRecently = M_RepairGivenUp.ContainsByPredicate([Unit](const FSkirmishHeldUnit& GivenUp)
		{
			return GivenUp.Unit.Get() == Unit;
		});
		if (not IsValid(Unit) || bGivenUpRecently || not GetNeedsRepairStop(*Unit))
		{
			continue;
		}
		const FVector StopLocation = GetRepairStopLocation(RepairPost, SkirmishUnitOrders::GetUnitLocation(*Unit));
		if (SkirmishUnitOrders::IssueMove(*Unit, StopLocation, RepairStopProjectionExtent) != ESkirmishOrderResult::Issued)
		{
			continue;
		}
		// Out of the pool until repaired: no wave takes a half-dead tank in the meantime.
		DirectControl.DeregisterDirectControlUnit(Unit);
		M_RepairStops.Add({Unit, Now});
		++M_UnitsSentToRepair;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_REPAIR player=%d send %s health=%.2f post=%s"),
		       Controller.GetControlledPlayer(), *Unit->GetName(), GetHealthRatio(*Unit), *RepairPost.GetName());
	}
}

const AActor* USkirmishScoutingComponent::FindRepairPost(const ASkirmishEnemyController& Controller)
{
	using namespace SkirmishHeldUnitsPrivate;
	if (GetIsStandingRepairPost(Cast<ABuildingExpansion>(M_RepairPost.Get())))
	{
		return M_RepairPost.Get();
	}
	M_RepairPost.Reset();
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(&Controller);
	if (not IsValid(UnitManager))
	{
		return nullptr;
	}
	const FVector Home = Controller.GetActorLocation();
	double NearestDistanceSquared = TNumericLimits<double>::Max();
	for (ABuildingExpansion* Building : UnitManager->GetPlayerBxps(static_cast<uint8>(Controller.GetControlledPlayer())))
	{
		const double DistanceSquared = IsValid(Building) ? FVector::DistSquared2D(Home, Building->GetActorLocation()) : 0.0;
		if (GetIsStandingRepairPost(Building) && DistanceSquared < NearestDistanceSquared)
		{
			NearestDistanceSquared = DistanceSquared;
			M_RepairPost = Building;
		}
	}
	return M_RepairPost.Get();
}
