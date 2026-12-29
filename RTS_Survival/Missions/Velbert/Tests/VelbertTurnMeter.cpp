// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertTurnMeter.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace VelbertTurnMeterPrivate
{
	constexpr double StandingCmPerSecond = 40.0;
	constexpr double TurningDegreesPerSecond = 5.0;
	constexpr double LeastTravelCm = 200.0;
	// More than a full circle in one go: no corner needs that.
	constexpr double SpinDegrees = 360.0;
	constexpr double CmPerMetre = 100.0;
}

void FVelbertTurnMeter::Step(const UWorld& World)
{
	const double Now = World.GetTimeSeconds();
	const double Seconds = Now - M_LastTime;
	M_LastTime = Now;
	for (TActorIterator<ATankMaster> Tank(&World); Tank; ++Tank)
	{
		Watch(**Tank, Seconds);
	}
}

void FVelbertTurnMeter::Watch(const ATankMaster& Tank, const double Seconds)
{
	using namespace VelbertTurnMeterPrivate;
	const FVector Place = Tank.GetActorLocation();
	const double Yaw = Tank.GetActorRotation().Yaw;
	FVelbertTurnRecord* const Known = M_Records.Find(&Tank);
	// The first look, or the first after a map was loaded or the game stood still.
	if (not Known || Seconds <= UE_KINDA_SMALL_NUMBER)
	{
		FVelbertTurnRecord& Record = Known ? *Known : M_Records.Add(&Tank);
		Record.Name = Tank.GetName();
		Record.LastPlace = Place;
		Record.LastYaw = Yaw;
		return;
	}
	const double Moved = FVector::Dist2D(Place, Known->LastPlace);
	const double Turned = FMath::Abs(FMath::FindDeltaAngleDegrees(Known->LastYaw, Yaw));
	Known->LastPlace = Place;
	Known->LastYaw = Yaw;
	Known->TravelledCm += Moved;
	if (Moved > StandingCmPerSecond * Seconds || Turned < TurningDegreesPerSecond * Seconds)
	{
		Known->RunSeconds = 0.0;
		Known->RunDegrees = 0.0;
		return;
	}
	Known->TurningSeconds += Seconds;
	Known->RunSeconds += Seconds;
	Known->RunDegrees += Turned;
	if (Known->RunDegrees > Known->WorstDegrees)
	{
		Known->WorstSeconds = Known->RunSeconds;
		Known->WorstDegrees = Known->RunDegrees;
		Known->WorstPlace = Place;
	}
}

void FVelbertTurnMeter::Report()
{
	using namespace VelbertTurnMeterPrivate;
	int32 Moved = 0;
	int32 Spun = 0;
	for (const TPair<TWeakObjectPtr<const ATankMaster>, FVelbertTurnRecord>& Row : M_Records)
	{
		const FVelbertTurnRecord& Record = Row.Value;
		if (Record.TravelledCm < LeastTravelCm && Record.WorstDegrees <= 0.0)
		{
			continue;
		}
		++Moved;
		Spun += Record.WorstDegrees >= SpinDegrees ? 1 : 0;
		UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT turns unit=%s driven_m=%.0f turning_s=%.1f worst_s=%.1f worst_deg=%.0f at=(%.0f, %.0f)"),
		       *Record.Name, Record.TravelledCm / CmPerMetre, Record.TurningSeconds, Record.WorstSeconds, Record.WorstDegrees,
		       Record.WorstPlace.X, Record.WorstPlace.Y);
	}
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT turns_all moved=%d spun=%d"), Moved, Spun);
	M_Records.Reset();
}
