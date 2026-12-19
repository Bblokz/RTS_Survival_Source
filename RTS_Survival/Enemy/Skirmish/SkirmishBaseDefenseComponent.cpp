#include "SkirmishBaseDefenseComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"

// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "SkirmishEnemyController.h"
#include "SkirmishSupplyCaptureComponent.h"
#include "SkirmishUnitOrders.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "TimerManager.h"

namespace SkirmishBaseDefenseConstants
{
	constexpr float UpdateIntervalSeconds = 2.f;
	constexpr float FirstUpdateDelaySeconds = 12.f;
	// A hostile ground unit this close to one of the side's buildings threatens the base.
	constexpr double ThreatRadius = 6500.0;
	// Own units this close to a building, or to the threat, are near the base and defend it.
	constexpr double DefenderRadius = 9000.0;
	// The alert lasts this long after the last hostile unit left or died, so no wave leaves between two sightings.
	constexpr double AlertHoldSeconds = 8.0;
	// The defence commands the units near the base for this long, then lets them go for ReleaseSeconds, and so on
	// while the alert lasts. Without the release a side whose base is next to its opponent's, or one harassed from
	// range, would never send a wave again.
	constexpr double HoldUnitsHomeSeconds = 90.0;
	constexpr double ReleaseSeconds = 60.0;
	constexpr double ThreatProjectionExtent = 1500.0;
}

namespace
{
	double GetDistanceSquaredToNearestAnchor(const FVector& Location, const TArray<FVector>& Anchors)
	{
		double NearestSquared = TNumericLimits<double>::Max();
		for (const FVector& Anchor : Anchors)
		{
			NearestSquared = FMath::Min(NearestSquared, FVector::DistSquared2D(Location, Anchor));
		}
		return NearestSquared;
	}

	/** @return False for a vehicle that cannot hurt the base: a truck, a harvester, anything without an attack order. */
	bool GetIsArmedVehicle(ATankMaster& Vehicle)
	{
		if (Vehicle.IsA<ANomadicVehicle>() || IsValid(Vehicle.FindComponentByClass<UHarvester>()))
		{
			return false;
		}
		ICommands* const Commands = Cast<ICommands>(&Vehicle);
		return Commands && Commands->HasAbility(EAbilityID::IdAttack);
	}

	/** @return True for a squad with a soldier on a trench gun or another emplacement: it already defends from there. */
	bool GetIsOperatingEmplacement(AActor& Unit)
	{
		ASquadController* const Squad = Cast<ASquadController>(&Unit);
		if (not Squad)
		{
			return false;
		}
		return Squad->GetSquadUnitsChecked().ContainsByPredicate([](const ASquadUnit* Soldier)
		{
			return IsValid(Soldier) && Soldier->GetIsOperatingEmplacement();
		});
	}

	/** Counts a hostile unit that stands inside the threat radius and keeps the one closest to a building. */
	void AddHostileNearBase(AActor* Hostile, const TArray<FVector>& BaseAnchors, double& InOutNearestSquared,
		FSkirmishBaseThreat& InOutThreat)
	{
		if (not RTSFunctionLibrary::RTSIsValid(Hostile))
		{
			return;
		}
		if (ATankMaster* const Vehicle = Cast<ATankMaster>(Hostile); Vehicle && not GetIsArmedVehicle(*Vehicle))
		{
			return;
		}
		const FVector Location = Hostile->GetActorLocation();
		const double DistanceSquared = GetDistanceSquaredToNearestAnchor(Location, BaseAnchors);
		if (DistanceSquared > FMath::Square(SkirmishBaseDefenseConstants::ThreatRadius)
			|| (FCoopEnemyPolicy::AppliesTo(Hostile) && not FCoopEnemyPolicy::Active->War() && not FCoopEnemyPolicy::Active->Local(Location)))
		{
			return;
		}
		++InOutThreat.HostileCount;
		if (DistanceSquared < InOutNearestSquared)
		{
			InOutNearestSquared = DistanceSquared;
			InOutThreat.Location = Location;
			InOutThreat.NearestHostileName = Hostile->GetName();
		}
	}
}

void USkirmishBaseDefenseComponent::BeginPlay()
{
	Super::BeginPlay();
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	using namespace SkirmishBaseDefenseConstants;
	World->GetTimerManager().SetTimer(M_UpdateTimer, this, &USkirmishBaseDefenseComponent::UpdateDefense,
	                                  UpdateIntervalSeconds, true, FirstUpdateDelaySeconds);
}

void USkirmishBaseDefenseComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_UpdateTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void USkirmishBaseDefenseComponent::UpdateDefense()
{
	const ASkirmishEnemyController* const Controller = Cast<ASkirmishEnemyController>(GetOwner());
	if (not IsValid(Controller))
	{
		return;
	}
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(Controller);
	if (not IsValid(UnitManager))
	{
		return;
	}
	const int32 Player = Controller->GetControlledPlayer();
	const TArray<FVector> BaseAnchors = GetBaseAnchors(*UnitManager, *Controller);
	FSkirmishBaseThreat Threat;
	if (not TryFindThreat(*UnitManager, Player, BaseAnchors, Threat))
	{
		EndAlertWhenQuiet(Player);
		return;
	}
	StartOrKeepAlert(Player, Threat);
	// In the release part of a long siege the units are left to the waves, which attack-move and so still fight.
	if (GetIsHoldingUnitsHome())
	{
		OrderDefenders(*UnitManager, *Controller, BaseAnchors, Threat);
		return;
	}
	ReleaseTrenchHolders(TEXT("release_period"));
}

UEnemyDirectControlComponent* USkirmishBaseDefenseComponent::GetDirectControl() const
{
	const ASkirmishEnemyController* const Controller = Cast<ASkirmishEnemyController>(GetOwner());
	return IsValid(Controller) ? Controller->GetEnemyDirectControlComponent() : nullptr;
}

TArray<FVector> USkirmishBaseDefenseComponent::GetBaseAnchors(const UGameUnitManager& UnitManager,
	const ASkirmishEnemyController& Controller) const
{
	const uint8 Player = static_cast<uint8>(Controller.GetControlledPlayer());
	TArray<FVector> BaseAnchors;
	BaseAnchors.Add(Controller.GetActorLocation());
	for (const ABuildingExpansion* Expansion : UnitManager.GetPlayerBxps(Player))
	{
		if (IsValid(Expansion))
		{
			BaseAnchors.Add(Expansion->GetActorLocation());
		}
	}
	for (const ATankMaster* Tank : UnitManager.GetTanksOfPlayerView(Player))
	{
		const ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(Tank);
		if (IsValid(Truck) && Truck->GetNomadicStatus() != ENomadStatus::Truck)
		{
			BaseAnchors.Add(Truck->GetActorLocation());
		}
	}
	return BaseAnchors;
}

bool USkirmishBaseDefenseComponent::TryFindThreat(const UGameUnitManager& UnitManager, const int32 Player,
	const TArray<FVector>& BaseAnchors, FSkirmishBaseThreat& OutThreat) const
{
	const uint8 HostilePlayers = FRTSPlayers::GetActiveHostileMask(Player);
	double NearestSquared = TNumericLimits<double>::Max();
	for (int32 Opponent = RTSPlayers::HumanPlayer; Opponent <= RTSPlayers::MaxPlayers; ++Opponent)
	{
		if (not FRTSPlayers::IsPlayerInMask(Opponent, HostilePlayers))
		{
			continue;
		}
		for (ASquadUnit* Soldier : UnitManager.GetSquadUnitsOfPlayerView(static_cast<uint8>(Opponent)))
		{
			AddHostileNearBase(Soldier, BaseAnchors, NearestSquared, OutThreat);
		}
		for (ATankMaster* Tank : UnitManager.GetTanksOfPlayerView(static_cast<uint8>(Opponent)))
		{
			AddHostileNearBase(Tank, BaseAnchors, NearestSquared, OutThreat);
		}
	}
	return OutThreat.HostileCount > 0;
}

bool USkirmishBaseDefenseComponent::GetIsHoldingUnitsHome() const
{
	const UWorld* const World = GetWorld();
	if (not bM_IsBaseUnderAttack || not World)
	{
		return false;
	}
	using namespace SkirmishBaseDefenseConstants;
	const double SecondsIntoCycle = FMath::Fmod(World->GetTimeSeconds() - M_AlertStartedAt, HoldUnitsHomeSeconds + ReleaseSeconds);
	return SecondsIntoCycle < HoldUnitsHomeSeconds;
}

void USkirmishBaseDefenseComponent::StartOrKeepAlert(const int32 Player, const FSkirmishBaseThreat& Threat)
{
	const double Now = GetWorld()->GetTimeSeconds();
	M_LastThreatSeenAt = Now;
	if (bM_IsBaseUnderAttack)
	{
		return;
	}
	bM_IsBaseUnderAttack = true;
	M_AlertStartedAt = Now;
	M_OrdersThisAlert = 0;
	++M_AlertCount;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_BASE_DEFENSE player=%d alert hostiles=%d nearest=%s at=(%.0f,%.0f)"),
	       Player, Threat.HostileCount, *Threat.NearestHostileName, Threat.Location.X, Threat.Location.Y);
}

void USkirmishBaseDefenseComponent::EndAlertWhenQuiet(const int32 Player)
{
	if (not bM_IsBaseUnderAttack)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - M_LastThreatSeenAt < SkirmishBaseDefenseConstants::AlertHoldSeconds)
	{
		return;
	}
	bM_IsBaseUnderAttack = false;
	ReleaseTrenchHolders(TEXT("alert_clear"));
	M_TrenchRefusedSquads.Empty();
	M_Defenders.Reset();
	for (auto It = M_DefendOrderTimes.CreateIterator(); It; ++It)
	{
		if (not It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_BASE_DEFENSE player=%d clear after=%.0fs orders=%d"), Player,
	       Now - M_AlertStartedAt, M_OrdersThisAlert);
}

void USkirmishBaseDefenseComponent::OrderDefenders(const UGameUnitManager& UnitManager,
	const ASkirmishEnemyController& Controller, const TArray<FVector>& BaseAnchors, const FSkirmishBaseThreat& Threat)
{
	UEnemyDirectControlComponent* const DirectControl = Controller.GetEnemyDirectControlComponent();
	if (not IsValid(DirectControl))
	{
		return;
	}
	const TArray<TWeakObjectPtr<AActor>> RetreatingUnits = DirectControl->GetRetreatGroupUnitsToExclude();
	const TArray<AActor*> CombatUnits = SkirmishUnitOrders::GetCombatUnitsOfPlayer(UnitManager,
	                                                                               Controller.GetControlledPlayer());
	const int32 Player = Controller.GetControlledPlayer();
	// Trench points handed out in this update: the soldiers only reserve them once their move starts.
	// Spots of squads already holding count as taken for the whole alert, not only for this update.
	TSet<int64> ClaimedTrenchPoints = GetHeldTrenchPoints();
	int32 OrdersIssued = 0;
	for (AActor* Unit : CombatUnits)
	{
		// A damaged vehicle on its way to repairs stays on it.
		if (not IsValid(Unit) || RetreatingUnits.Contains(Unit) || GetKeepsHoldingTrench(*Unit, Threat)
			|| not GetShouldOrderDefender(*Unit, BaseAnchors, Threat))
		{
			continue;
		}
		OrdersIssued += TryOrderDefender(*Unit, *DirectControl, Threat, Player, ClaimedTrenchPoints) ? 1 : 0;
	}
	if (OrdersIssued == 0)
	{
		return;
	}
	M_DefenseOrderCount += OrdersIssued;
	M_OrdersThisAlert += OrdersIssued;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_BASE_DEFENSE player=%d defend units=%d hostiles=%d at=(%.0f,%.0f)"),
	       Controller.GetControlledPlayer(), OrdersIssued, Threat.HostileCount, Threat.Location.X, Threat.Location.Y);
}

bool USkirmishBaseDefenseComponent::GetShouldOrderDefender(AActor& Unit, const TArray<FVector>& BaseAnchors,
	const FSkirmishBaseThreat& Threat) const
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	// A unit raising a flag at a supply point keeps doing that.
	if (not Commands || Unit.ActorHasTag(SkirmishSupplyCapture::CapturerTag) || Commands->GetIsUnitInCombat())
	{
		return false;
	}
	if ((M_Defenders.Contains(&Unit) && not Commands->GetIsUnitIdle()) || GetIsOperatingEmplacement(Unit))
	{
		return false;
	}
	const double DefenderRadiusSquared = FMath::Square(SkirmishBaseDefenseConstants::DefenderRadius);
	const FVector UnitLocation = SkirmishUnitOrders::GetUnitLocation(Unit);
	return FVector::DistSquared2D(UnitLocation, Threat.Location) <= DefenderRadiusSquared
		|| GetDistanceSquaredToNearestAnchor(UnitLocation, BaseAnchors) <= DefenderRadiusSquared;
}

bool USkirmishBaseDefenseComponent::TryOrderDefender(AActor& Unit, UEnemyDirectControlComponent& DirectControl,
	const FSkirmishBaseThreat& Threat, const int32 Player, TSet<int64>& InOutClaimedPoints)
{
	if (ASquadController* const Squad = Cast<ASquadController>(&Unit);
		Squad && TryOrderSquadIntoTrench(*Squad, DirectControl, Threat, Player, InOutClaimedPoints))
	{
		return true;
	}
	const ESkirmishOrderResult Result = SkirmishUnitOrders::IssueAttackMove(
		Unit, Threat.Location, SkirmishBaseDefenseConstants::ThreatProjectionExtent);
	if (Result == ESkirmishOrderResult::CommandRefused)
	{
		// The refused order still cleared what the unit was doing, its own way back to the pool included.
		DirectControl.RegisterDirectControlUnit(&Unit);
	}
	if (Result != ESkirmishOrderResult::Issued)
	{
		return false;
	}
	// Out of the pool while it defends, so no wave takes it; it comes back by itself behind the order.
	DirectControl.DeregisterDirectControlUnit(&Unit);
	SkirmishUnitOrders::ReturnToPoolWhenDone(Unit);
	M_Defenders.Add(&Unit);
	M_DefendOrderTimes.Add(&Unit, GetWorld()->GetTimeSeconds());
	return true;
}

bool USkirmishBaseDefenseComponent::GetWasOrderedToDefendSince(const AActor* Unit, const double WorldTime) const
{
	const double* const OrderTime = M_DefendOrderTimes.Find(Unit);
	return OrderTime && *OrderTime >= WorldTime;
}
