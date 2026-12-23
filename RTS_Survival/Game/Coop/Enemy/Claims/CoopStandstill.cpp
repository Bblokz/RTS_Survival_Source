#include "CoopStandstill.h"
#include "CoopVehicleRescue.h"

#include "../Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/CoopRouteWork.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

bool FCoopStandstill::Sample(const FVector& Here, const int64 Now, const bool bBusy)
{
	constexpr double MovedCm = 300;
	constexpr int64 PatienceMs = 45000;
	if (Since < 0 || bBusy || FVector::Dist2D(Here, Location) > MovedCm)
	{
		Location = Here;
		Since = Now;
		Stopped = Now;
		Tries = 0;
		return false;
	}
	return Now - Since >= PatienceMs;
}

void FCoopStandstill::Sent(const int64 Now)
{
	Since = Now;
	++Tries;
}

bool FCoopStandstill::Fights(const AActor& Unit)
{
	constexpr float ContactSeconds = 8.f;
	const auto* const Component = Unit.FindComponentByClass<URTSComponent>();
	return IsValid(Component) && Component->GetSecondsSinceLastCombatEvent() < ContactSeconds;
}

bool FCoopEnemyPolicy::StandsStill(const uint64 Key, AActor& Unit)
{
	auto& Still = M_Standstill.FindOrAdd(Key);
	const FCoopStandstill Before = Still;
	const bool bFights = FCoopStandstill::Fights(Unit);
	const bool bTooLong = Still.Sample(SkirmishUnitOrders::GetUnitLocation(Unit), M_Now, bFights);
	// Shorter stops are normal at a turn or behind another vehicle.
	constexpr int64 WorthNotingMs = 20000;
	if (Before.Stopped >= 0 && Still.Stopped != Before.Stopped && M_Now - Before.Stopped >= WorthNotingMs)
	{
		UE_LOG(LogTemp, Log, TEXT("COOP_ENEMY stood ticket=%llu unit=%s seconds=%.0f tries=%d fights=%d at=%s"), Key,
			*Unit.GetName(), (M_Now - Before.Stopped) / 1000., Before.Tries, int32(bFights),
			*Before.Location.ToCompactString());
	}
	return bTooLong;
}

void FCoopEnemyPolicy::SendOn(const uint64 Key, const uint8 Seat)
{
	auto* const Row = M_Claims.Rows.Find(Key);
	AActor* const Unit = Row ? Row->Actor.Get() : nullptr;
	if (not IsValid(Unit))
	{
		return;
	}
	auto& Still = M_Standstill.FindOrAdd(Key);
	const int32 Try = Still.Tries;
	Still.Sent(M_Now);
	Row->LastOrder = M_Now;
	const FVector Goal = Row->Target;
	// Every other time the route again: from some places the HQ cannot be reached or hit.
	const bool bAttacksHQ = Try % 2 == 0 && AttackHQ(Key, *Unit, Seat);
	auto* const Orders = Cast<ICommands>(Unit);
	UE_LOG(LogTemp, Warning, TEXT("COOP_ENEMY %s sent on ticket=%llu unit=%s try=%d how=%s idle=%d at=%s to_go_m=%.0f"),
		*Row->Source.ToString(), Key, *Unit->GetName(), Try, bAttacksHQ ? TEXT("attack_hq") : TEXT("route"),
		int32(Orders && Orders->GetIsUnitIdle()),
		*SkirmishUnitOrders::GetUnitLocation(*Unit).ToCompactString(),
		FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(*Unit), Goal) / 100.);
	if (bAttacksHQ)
	{
		return;
	}
	auto* const Squad = Cast<ASquadController>(Unit);
	// Moves only soldiers without a way to the goal, so there is no reason to wait for a second failed order.
	if (IsValid(Squad))
	{
		FreeSoldiers(*Squad, Goal);
	}
	if (auto* const Tank = Cast<ATankMaster>(Unit))
	{
		FreeTank(*Tank, Key, Seat, Try);
	}
	constexpr bool bUnderWay = true;
	Dispatch({Key}, Seat, bUnderWay);
}

void FCoopEnemyPolicy::FreeTank(ATankMaster& Tank, const uint64 Key, const uint8 Seat, const int32 Try)
{
	const auto Row = M_Claims.Rows.FindRef(Key);
	const FVector Here = SkirmishUnitOrders::GetUnitLocation(Tank);
	TArray<FVector> Points = M_Map.Route(Row.Source, Here, Seat);
	FCoopRouteWork::SkipPassed(Points, Here, Row.Target);
	// An idle tank gets one plain order first. One that holds an order but stands will not go with the same order again.
	auto* const Orders = Cast<ICommands>(&Tank);
	const bool bStepOn = Try > 0 || (Orders && not Orders->GetIsUnitIdle());
	const TCHAR* const Result = FCoopVehicleRescue::Free(Tank, Points.IsEmpty() ? Row.Target : Points[0], bStepOn, Try);
	UE_LOG(LogTemp, Warning, TEXT("COOP_ENEMY %s rescue ticket=%llu unit=%s try=%d result=%s from=%s to=%s"),
		*Row.Source.ToString(), Key, *Tank.GetName(), Try, Result, *Here.ToCompactString(),
		*SkirmishUnitOrders::GetUnitLocation(Tank).ToCompactString());
}

bool FCoopEnemyPolicy::AttackHQ(const uint64 Key, AActor& Unit, const uint8 Seat)
{
	// Buildings and fences around an HQ stop a column about 40 m before its centre.
	constexpr double BeforeHQCm = 7000;
	auto* const Orders = Cast<ICommands>(&Unit);
	AActor* const Target = EnemyMissionPlayers::LivingHQ(&Unit, Seat);
	if (not Orders || not IsValid(Target) || M_Routing.Contains(Key) || not Orders->HasAbility(EAbilityID::IdAttack)
		|| FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(Unit), Target->GetActorLocation()) > BeforeHQCm)
	{
		return false;
	}
	Detach(Unit);
	constexpr bool bSetUnitToIdle = true;
	return Orders->AttackActor(Target, bSetUnitToIdle) == ECommandQueueError::NoError;
}
