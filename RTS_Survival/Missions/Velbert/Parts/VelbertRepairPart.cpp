// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertRepairPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertSitesPart.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceSubsystem.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VelbertRepairPrivate
{
	const FName WayName(TEXT("repair_out"));
	// Half the length of a Panther and a little more.
	constexpr float TankRadiusCm = 500.f;
	constexpr double LiftCm = 50.0;
	// The finished tanks stand beside each other at the end of the way.
	constexpr double ParkingGapCm = 600.0;
	constexpr float TryAgainSeconds = 5.f;
}

void UVelbertRepairPart::Hear(const FVelbertEvent& Event)
{
	if (Event.Type == EVelbertEventType::TankRepaired)
	{
		M_Waiting.Add(Event.Number);
	}
}

void UVelbertRepairPart::Step(const float Seconds)
{
	M_UntilNextTry -= Seconds;
	const bool bIsReady = not M_Waiting.IsEmpty() && not bM_IsLoading && M_UntilNextTry <= 0.f;
	if (not bIsReady || not FVelbertRules::GetMayTankLeave(GetDirector()->GetState()))
	{
		return;
	}
	const TArray<FVector> Way = GetDirector()->GetGroundPath(VelbertRepairPrivate::WayName);
	constexpr int32 LeastPoints = 2;
	if (Way.Num() < LeastPoints)
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT repair no way out of the yard in the layout"));
		M_Waiting.Reset();
		return;
	}
	const int32 Number = M_Waiting[0];
	M_Waiting.RemoveAt(0);
	if (not GetIsPlaceFree(Way[0]))
	{
		TryLater(Number, TEXT("the yard is blocked"));
		return;
	}
	Request(Number, Way);
}

void UVelbertRepairPart::TryLater(const int32 Number, const TCHAR* const Reason)
{
	UE_CLOG(not bM_IsDelayTold, LogVelbert, Display, TEXT("RTS_VELBERT repair tank=%d waits: %s"), Number, Reason);
	bM_IsDelayTold = true;
	M_UntilNextTry = VelbertRepairPrivate::TryAgainSeconds;
	M_Waiting.Insert(Number, 0);
}

bool UVelbertRepairPart::GetIsPlaceFree(const FVector& Place) const
{
	const URTSVehicleAvoidanceSubsystem* const Vehicles = GetWorld()->GetSubsystem<URTSVehicleAvoidanceSubsystem>();
	return not IsValid(Vehicles) || Vehicles->GetIsLocationFreeOfVehicles(Place, VelbertRepairPrivate::TankRadiusCm, nullptr);
}

const FEnemyPlacementUnit* UVelbertRepairPart::FindTank(const int32 Number) const
{
	const FVelbertUnits* const Row = GetDirector()->GetForces().FindRepairedTanks(FRTS_Statics::GetPlayerFaction(this));
	return Row && Row->Units.IsValidIndex(Number - 1) ? &Row->Units[Number - 1] : nullptr;
}

void UVelbertRepairPart::Request(const int32 Number, const TArray<FVector>& Way)
{
	ARTSAsyncSpawner* const Spawner = FRTS_Statics::GetAsyncSpawner(this);
	const FEnemyPlacementUnit* const Tank = FindTank(Number);
	if (not IsValid(Spawner) || not Tank)
	{
		UE_LOG(LogVelbert, Warning, TEXT("RTS_VELBERT repair no tank %d in the data"), Number);
		return;
	}
	const FRotator Facing(0.0, (Way[1] - Way[0]).Rotation().Yaw, 0.0);
	bM_IsLoading = true;
	const bool bIsStarted = Spawner->AsyncSpawnOptionAtLocation(
		Tank->ToTrainingOption(), Way[0] + FVector::UpVector * VelbertRepairPrivate::LiftCm, this, Number,
		[WeakThis = MakeWeakObjectPtr(this)](const FTrainingOption&, AActor* const Unit, const int32 Id)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnArrived(Id, Unit);
			}
		}, Facing, UVelbertSitesPart::HumanPlayer);
	if (not bIsStarted)
	{
		bM_IsLoading = false;
		TryLater(Number, TEXT("the spawner refused"));
	}
}

void UVelbertRepairPart::OnArrived(const int32 Number, AActor* const Unit)
{
	bM_IsLoading = false;
	if (not IsValid(Unit))
	{
		TryLater(Number, TEXT("it could not be made"));
		return;
	}
	bM_IsDelayTold = false;
	SendOut(Number, *Unit);
}

void UVelbertRepairPart::SendOut(const int32 Number, AActor& Unit) const
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	TArray<FVector> Way = GetDirector()->GetGroundPath(VelbertRepairPrivate::WayName);
	if (not Commands || Way.IsEmpty())
	{
		return;
	}
	Way.Last().Y += (Number - 1) * VelbertRepairPrivate::ParkingGapCm;
	int32 Refused = 0;
	for (int32 Index = 1; Index < Way.Num(); ++Index)
	{
		const bool bIsFirst = Index == 1;
		const FRotator Facing = (Way[Index] - Way[Index - 1]).GetSafeNormal2D().Rotation();
		Refused += Commands->MoveToLocation(Way[Index], bIsFirst, Facing) == ECommandQueueError::NoError ? 0 : 1;
	}
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT repair tank=%d unit=%s orders=%d refused=%d"), Number, *Unit.GetName(), Way.Num() - 1, Refused);
}
