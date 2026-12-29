// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDrivers.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Engine/DamageEvents.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Enemy/VelbertUnits.h"
#include "RTS_Survival/Missions/Velbert/Guns/VelbertGunsRules.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceSubsystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

namespace VelbertDriversPrivate
{
	constexpr double OrderExtent = 3000.0;
	constexpr double PostExtent = 600.0;
	// A unit that cannot reach its post or turn on it stays as it is after this many orders.
	constexpr int32 MostPostTries = 3;
	constexpr double LiftCm = 50.0;

	bool GetIsSeen(AActor& Unit)
	{
		const auto GetIsShown = [](const AActor* const Actor)
		{
			return RTSFunctionLibrary::RTSIsVisibleTargetOfOwner(Actor, UVelbertSitesPart::ShieldPlayer, UVelbertSitesPart::HumanPlayer);
		};
		ASquadController* const Squad = Cast<ASquadController>(&Unit);
		if (not Squad)
		{
			return GetIsShown(&Unit);
		}
		return Squad->GetSquadUnitsChecked().ContainsByPredicate(GetIsShown);
	}

	/** @brief A move that ends with the facing of the post, also when the vehicle arrives in reverse. */
	ESkirmishOrderResult OrderToPost(AActor& Unit, const FVelbertDriver& Driver)
	{
		ICommands* const Commands = Cast<ICommands>(&Unit);
		if (not Commands)
		{
			return ESkirmishOrderResult::NoCommandInterface;
		}
		FVector Goal;
		if (not SkirmishUnitOrders::TryProjectForUnit(Unit, Driver.Post, PostExtent, Goal))
		{
			return ESkirmishOrderResult::OffNavmesh;
		}
		constexpr bool bSetUnitToIdle = true;
		constexpr bool bForceFacing = true;
		const ECommandQueueError Error = Commands->MoveToLocation(Goal, bSetUnitToIdle, FRotator(0.0, Driver.PostYaw, 0.0), bForceFacing);
		return Error == ECommandQueueError::NoError ? ESkirmishOrderResult::Issued : ESkirmishOrderResult::CommandRefused;
	}

	void OrderOn(FVelbertDriver& Driver, AActor& Unit)
	{
		const bool bIsLastPoint = Driver.NextPoint >= Driver.Way.Num() - 1;
		const ESkirmishOrderResult Result = bIsLastPoint
			? OrderToPost(Unit, Driver)
			: SkirmishUnitOrders::IssueMove(Unit, Driver.Way[Driver.NextPoint], OrderExtent);
		if (Result == ESkirmishOrderResult::Issued)
		{
			Driver.bNeedsOrder = false;
			return;
		}
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT road order_refused unit=%s point=%d reason=%s"), *Unit.GetName(),
		       Driver.NextPoint, SkirmishUnitOrders::ToString(Result));
		if (Result == ESkirmishOrderResult::OffNavmesh && not bIsLastPoint)
		{
			++Driver.NextPoint;
		}
	}

	bool GetHasArrived(const FVelbertDriver& Driver, AActor& Unit, const FVector& Place, const FVelbertFighterNumbers& Numbers)
	{
		if (Driver.NextPoint < Driver.Way.Num() - 1)
		{
			return false;
		}
		const double Distance = FVector::Dist2D(Place, Driver.Post);
		// The point before the post is the mouth of its lane, when it has one.
		const bool bHasLane = not Driver.Mouths.IsEmpty() && Driver.Way.Num() > 1;
		const double LaneCm = bHasLane ? FVector::Dist2D(Driver.Way.Last(1), Driver.Post) : 0.0;
		return Distance <= Numbers.PostLeash
			|| (Distance <= VelbertGunsRules::GetStoppedRadius(Numbers.ArriveRadius, LaneCm, bHasLane) && VelbertUnits::GetIsIdle(Unit));
	}

	void Arrive(FVelbertDriver& Driver)
	{
		Driver.bIsOnRoad = false;
		Driver.Way.Reset();
		Driver.Mouths.Reset();
		Driver.NextPoint = 0;
		Driver.PostTries = 0;
		Driver.UntilOrder = 0.f;
	}

	/** @return The next point. A vehicle that stopped a little beside the mouth of a lane has passed it as well. */
	int32 FindNextPoint(const FVelbertDriver& Driver, AActor& Unit, const FVector& Place, const FVelbertFighterNumbers& Numbers)
	{
		const bool bHasStopped = Driver.bHasStarted && not Driver.bNeedsOrder && VelbertUnits::GetIsIdle(Unit);
		return VelbertGunsRules::PassPoints(Place, Driver.Way, Driver.NextPoint, Numbers.PathPointRadius, Driver.Mouths,
		                                    bHasStopped ? Numbers.PostLeash : Numbers.LaneMouthRadius);
	}

	/** @brief For the tests: how far from the middle of the lanes it drove. */
	void WatchLane(FVelbertDriver& Driver, const FVector& Place, const FVelbertFighterNumbers& Numbers)
	{
		Driver.WorstLaneCm = FMath::Max3(Driver.WorstLaneCm, VelbertGunsRules::GetOffLane(Place, Driver.OldPost, Numbers.LaneCm),
		                                 VelbertGunsRules::GetOffLane(Place, Driver.Post, Numbers.LaneCm));
	}

	void TellLane(FVelbertDriver& Driver, const TCHAR* const Direction)
	{
		if (Driver.Mouths.IsEmpty())
		{
			return;
		}
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT lane %s unit=%s aside_cm=%.0f seconds=%.0f pad=%s"), Direction,
		       *GetNameSafe(Driver.Unit.Get()), Driver.WorstLaneCm, Driver.RoadSeconds, *Driver.Post.ToCompactString());
		Driver.WorstLaneCm = -1.0;
	}

	/** @brief At the mouth of the old pad the way out is told; at that of the new one the way in begins, so the drive to it does not count. */
	void LeaveMouth(FVelbertDriver& Driver, const int32 Next)
	{
		if (Next < Driver.Way.Num() - 1)
		{
			TellLane(Driver, TEXT("out"));
		}
		Driver.WorstLaneCm = -1.0;
	}

	void ForgetProgress(FVelbertDriver& Driver)
	{
		Driver.NearestCm = TNumericLimits<double>::Max();
		Driver.SecondsWithoutProgress = 0.f;
	}

	/** @brief A unit that comes no nearer gets a new order. */
	void WatchProgress(FVelbertDriver& Driver, const AActor& Unit, const FVector& Place, const float Seconds,
	                   const FVelbertFighterNumbers& Numbers)
	{
		const double Remaining = VelbertGunsRules::GetRemaining(Place, Driver.Way, Driver.NextPoint);
		if (Remaining < Driver.NearestCm - Numbers.ProgressCm)
		{
			Driver.NearestCm = Remaining;
			Driver.SecondsWithoutProgress = 0.f;
			Driver.StuckOrders = 0;
			return;
		}
		Driver.SecondsWithoutProgress += Seconds;
		if (Driver.SecondsWithoutProgress < Numbers.StuckSeconds)
		{
			return;
		}
		ForgetProgress(Driver);
		++Driver.StuckOrders;
		Driver.bNeedsOrder = true;
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT road stuck unit=%s left_cm=%.0f at=%s try=%d"), *Unit.GetName(), Remaining,
		       *Place.ToCompactString(), Driver.StuckOrders);
	}

	/** @return True when the unit left its post by itself and was sent back. */
	bool ReturnToPost(FVelbertDriver& Driver, AActor& Unit, const FVelbertFighterNumbers& Numbers)
	{
		if (FVector::Dist2D(SkirmishUnitOrders::GetUnitLocation(Unit), Driver.Post) <= Numbers.PostLeash)
		{
			return false;
		}
		(void)OrderToPost(Unit, Driver);
		return true;
	}
}

void VelbertDrivers::TakeArrived(FVelbertDriver* const Driver, AActor* const Unit)
{
	if (not Driver || Driver->Phase != EVelbertDriverPhase::Loading)
	{
		if (IsValid(Unit))
		{
			VelbertUnits::Remove(*Unit);
		}
		return;
	}
	if (not IsValid(Unit))
	{
		Driver->Phase = EVelbertDriverPhase::Gone;
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT road unit %d could not be made"), Driver->Id);
		return;
	}
	Driver->Unit = Unit;
	Driver->Phase = EVelbertDriverPhase::Living;
	Driver->bNeedsOrder = Driver->bIsOnRoad;
	VelbertUnits::TakeForMission(*Unit);
	constexpr bool bGoesAfterEnemies = false;
	VelbertUnits::SetStance(*Unit, bGoesAfterEnemies);
}

bool VelbertDrivers::NoticeDeath(FVelbertDriver& Driver)
{
	if (not Driver.GetIsLiving() || VelbertUnits::GetIsLiving(Driver.Unit.Get()))
	{
		return false;
	}
	Driver.Phase = EVelbertDriverPhase::Dead;
	return true;
}

void VelbertDrivers::Remove(FVelbertDriver& Driver)
{
	if (Driver.GetIsLiving() && Driver.Unit.IsValid())
	{
		VelbertUnits::Remove(*Driver.Unit.Get());
	}
	Driver.Phase = EVelbertDriverPhase::Gone;
}

void VelbertDrivers::Kill(const FVelbertDriver& Driver)
{
	constexpr float MoreThanAnyHealth = 1.0e6f;
	AActor* const Unit = Driver.Unit.Get();
	if (not Driver.GetIsLiving() || not IsValid(Unit))
	{
		return;
	}
	TArray<AActor*> Targets;
	if (ASquadController* const Squad = Cast<ASquadController>(Unit))
	{
		// A copy: the squad forgets its soldiers while they die.
		const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
		Targets.Append(Soldiers);
	}
	else
	{
		Targets.Add(Unit);
	}
	for (AActor* const Target : Targets)
	{
		if (IsValid(Target))
		{
			(void)Target->TakeDamage(MoreThanAnyHealth, FDamageEvent(), nullptr, nullptr);
		}
	}
}

void VelbertDrivers::SendOn(FVelbertDriver& Driver, const TArray<FVector>& Way, const FVector& Post, const double PostYaw,
                            const float DelaySeconds)
{
	if (Driver.bIsOnRoad && not Driver.Way.IsEmpty())
	{
		// The post it was driving to is only a place on its road now.
		Driver.Way.Pop();
	}
	Driver.Way.Append(Way);
	Driver.Way.Add(Post);
	Driver.Post = Post;
	Driver.PostYaw = PostYaw;
	Driver.NextPoint = FMath::Min(Driver.NextPoint, Driver.Way.Num() - 1);
	Driver.UntilOrder = Driver.bIsOnRoad ? 0.f : DelaySeconds;
	Driver.bHasStarted &= Driver.bIsOnRoad;
	Driver.RoadSeconds = Driver.bIsOnRoad ? Driver.RoadSeconds : 0.f;
	Driver.bIsOnRoad = true;
	Driver.bNeedsOrder = true;
	Driver.StuckOrders = 0;
	VelbertDriversPrivate::ForgetProgress(Driver);
}

void VelbertDrivers::SendThroughLanes(FVelbertDriver& Driver, const TArray<FVector>& Way, const FVector& Post, const double PostYaw,
                                      const float DelaySeconds, const double LaneCm)
{
	const FVector Lane = FVector::ForwardVector * LaneCm;
	Driver.OldPost = Driver.Post;
	TArray<FVector> Whole = {Driver.OldPost + Lane};
	Whole.Append(Way);
	Whole.Add(Post + Lane);
	SendOn(Driver, Whole, Post, PostYaw, DelaySeconds);
	const int32 Last = Driver.Way.Num() - 1;
	Driver.Mouths.Add(Last - Whole.Num());
	Driver.Mouths.Add(Last - 1);
	Driver.WorstLaneCm = -1.0;
}

void VelbertDrivers::StepRoad(FVelbertDriver& Driver, const float Seconds, const FVelbertFighterNumbers& Numbers)
{
	using namespace VelbertDriversPrivate;
	AActor* const Unit = Driver.Unit.Get();
	if (not IsValid(Unit) || not VelbertUnits::GetIsReady(*Unit))
	{
		return;
	}
	const FVector Place = SkirmishUnitOrders::GetUnitLocation(*Unit);
	Driver.RoadSeconds += Seconds;
	WatchLane(Driver, Place, Numbers);
	const int32 Next = FindNextPoint(Driver, *Unit, Place, Numbers);
	const bool bPassedPoint = Next != Driver.NextPoint;
	if (bPassedPoint && Driver.Mouths.Contains(Driver.NextPoint))
	{
		LeaveMouth(Driver, Next);
	}
	Driver.NextPoint = Next;
	Driver.bNeedsOrder |= bPassedPoint;
	Driver.UntilOrder = bPassedPoint && Driver.bHasStarted ? 0.f : Driver.UntilOrder - Seconds;
	if (GetHasArrived(Driver, *Unit, Place, Numbers))
	{
		TellLane(Driver, TEXT("in"));
		Arrive(Driver);
		return;
	}
	if (Driver.UntilOrder > 0.f)
	{
		return;
	}
	WatchProgress(Driver, *Unit, Place, Seconds, Numbers);
	if (Driver.bNeedsOrder || VelbertUnits::GetIsIdle(*Unit))
	{
		Driver.UntilOrder = Numbers.OrderSeconds;
		Driver.bHasStarted = true;
		OrderOn(Driver, *Unit);
	}
}

void VelbertDrivers::StepPost(FVelbertDriver& Driver, const float Seconds, const FVelbertFighterNumbers& Numbers)
{
	using namespace VelbertDriversPrivate;
	Driver.UntilOrder -= Seconds;
	AActor* const Unit = Driver.Unit.Get();
	ICommands* const Commands = Cast<ICommands>(Unit);
	const bool bCanOrder = IsValid(Unit) && Commands && Driver.UntilOrder <= 0.f && Driver.PostTries < MostPostTries;
	if (not bCanOrder || not VelbertUnits::GetIsReady(*Unit) || not VelbertUnits::GetIsIdle(*Unit))
	{
		return;
	}
	Driver.UntilOrder = Numbers.OrderSeconds;
	if (ReturnToPost(Driver, *Unit, Numbers))
	{
		++Driver.PostTries;
		return;
	}
	// The squad of foot soldiers itself does not turn.
	const bool bCanTurn = not Cast<ASquadController>(Unit) || not VelbertUnits::GetTurrets(*Unit).IsEmpty();
	const double Off = FMath::Abs(FMath::FindDeltaAngleDegrees(VelbertUnits::GetFacing(*Unit), Driver.PostYaw));
	if (bCanTurn && Off > Numbers.PostDegrees)
	{
		constexpr bool bSetUnitToIdle = true;
		++Driver.PostTries;
		(void)Commands->RotateTowards(FRotator(0.0, Driver.PostYaw, 0.0), bSetUnitToIdle);
	}
}

void VelbertDrivers::TurnTo(FVelbertDriver& Driver, const double Yaw)
{
	if (FMath::IsNearlyEqual(Driver.PostYaw, Yaw))
	{
		return;
	}
	Driver.PostYaw = Yaw;
	Driver.PostTries = 0;
	// At once: aiming takes no longer than some seconds.
	Driver.UntilOrder = 0.f;
}

bool VelbertDrivers::TryPutAtPost(const AVelbertDirector& Director, FVelbertDriver& Driver)
{
	using namespace VelbertDriversPrivate;
	// Units of the player this near would see the post.
	constexpr float SightCm = 7000.f;
	ATankMaster* const Vehicle = Cast<ATankMaster>(Driver.Unit.Get());
	if (not IsValid(Vehicle) || GetIsSeen(*Vehicle)
		|| Director.GetSites()->CountUnits(UVelbertSitesPart::HumanPlayer, Driver.Post, SightCm) > 0)
	{
		return false;
	}
	const FVector Place = Driver.Post + FVector::UpVector * LiftCm;
	const URTSVehicleAvoidanceSubsystem* const Vehicles = Director.GetWorld()->GetSubsystem<URTSVehicleAvoidanceSubsystem>();
	if (IsValid(Vehicles) && not Vehicles->GetIsLocationFreeForVehicle(Place, Vehicle))
	{
		return false;
	}
	Vehicle->SetUnitToIdle();
	constexpr bool bSweeps = false;
	Vehicle->SetActorLocationAndRotation(Place, FRotator(0.0, Driver.PostYaw, 0.0), bSweeps, nullptr, ETeleportType::TeleportPhysics);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT road put_at_post unit=%s seconds=%.0f at=%s"), *Vehicle->GetName(),
	       Driver.RoadSeconds, *Place.ToCompactString());
	Arrive(Driver);
	return true;
}

FVector VelbertDrivers::GetPlace(const FVelbertDriver& Driver)
{
	AActor* const Unit = Driver.Unit.Get();
	return IsValid(Unit) ? SkirmishUnitOrders::GetUnitLocation(*Unit) : Driver.Start;
}

void VelbertDrivers::HoldFire(const FVelbertDriver& Driver)
{
	AActor* const Unit = Driver.Unit.Get();
	if (not IsValid(Unit))
	{
		return;
	}
	for (ACPPTurretsMaster* const Turret : VelbertUnits::GetTurrets(*Unit))
	{
		Turret->SetIsHoldingFire(true);
	}
}
