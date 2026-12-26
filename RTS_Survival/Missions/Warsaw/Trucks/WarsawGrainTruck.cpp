// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawGrainTruck.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Enemy/Skirmish/SkirmishUnitOrders.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawTrucksPart.h"

namespace WarsawGrainTruckPrivate
{
	// Longer than any mission: the base class must never start its own supply run.
	constexpr float NeverSeconds = 1.0e6f;
	constexpr double ArrivedCm = 600.0;
	// A yard full of defenders can keep a truck from its exact spot.
	constexpr double ArrivedAfterRetriesCm = 1800.0;
	constexpr int32 RetriesBeforeLoose = 3;
	constexpr double SameGoalCm = 100.0;
	constexpr double ProjectCm = 1500.0;
	constexpr float StuckSeconds = 8.f;
	constexpr double ProgressCm = 150.0;
}

AWarsawGrainTruck::AWarsawGrainTruck(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SurrenderSettings.SurrenderStandSeconds = WarsawGrainTruckPrivate::NeverSeconds;
	DeliverySettings.bUseFixedCargo = true;
	DeliverySettings.FixedCargo.Reset();
}

void AWarsawGrainTruck::BeginPlay()
{
	// A Blueprint child may carry its parent's old numbers; these two make the truck what it is.
	SurrenderSettings.SurrenderStandSeconds = WarsawGrainTruckPrivate::NeverSeconds;
	DeliverySettings.bUseFixedCargo = true;
	DeliverySettings.FixedCargo.Reset();
	Super::BeginPlay();
	OnSurrendered.AddUniqueDynamic(this, &AWarsawGrainTruck::OnTaken);
	OnCapturedTruckLost.AddUniqueDynamic(this, &AWarsawGrainTruck::OnGone);
}

void AWarsawGrainTruck::OnTaken(ASurrenderingCargoTruck* Truck)
{
	if (const AWarsawDirector* const Director = AWarsawDirector::Get(this))
	{
		Director->GetTrucks()->Register(*this);
	}
}

void AWarsawGrainTruck::OnGone(ASurrenderingCargoTruck* Truck)
{
	if (const AWarsawDirector* const Director = AWarsawDirector::Get(this))
	{
		Director->GetTrucks()->OnLost(*this);
	}
}

void AWarsawGrainTruck::DriveTo(const FTransform& Goal)
{
	const bool bIsSame = bM_HasGoal
		&& FVector::Dist2D(Goal.GetLocation(), M_Goal.GetLocation()) < WarsawGrainTruckPrivate::SameGoalCm;
	if (bIsSame)
	{
		return;
	}
	M_Goal = Goal;
	bM_HasGoal = true;
	M_Orders = 0;
	M_StuckSeconds = 0.f;
	M_LastPlace = GetActorLocation();
	Order();
}

void AWarsawGrainTruck::Stop()
{
	if (not bM_HasGoal)
	{
		return;
	}
	bM_HasGoal = false;
	StopCommand();
}

void AWarsawGrainTruck::Order()
{
	++M_Orders;
	const ESkirmishOrderResult Result = SkirmishUnitOrders::IssueMove(
		*this, M_Goal.GetLocation(), WarsawGrainTruckPrivate::ProjectCm);
	if (Result != ESkirmishOrderResult::Issued && M_Orders == WarsawGrainTruckPrivate::RetriesBeforeLoose)
	{
		UE_LOG(LogWarsaw, Warning, TEXT("RTS_WARSAW truck %s order refused: %s goal=%s"), *GetName(),
		       SkirmishUnitOrders::ToString(Result), *M_Goal.GetLocation().ToCompactString());
	}
}

bool AWarsawGrainTruck::StepDrive(const float Seconds)
{
	using namespace WarsawGrainTruckPrivate;
	if (not bM_HasGoal)
	{
		return false;
	}
	const double Distance = FVector::Dist2D(GetActorLocation(), M_Goal.GetLocation());
	const bool bIsIdle = GetIsUnitIdle();
	const bool bIsLoose = bIsIdle && M_Orders >= RetriesBeforeLoose && Distance <= ArrivedAfterRetriesCm;
	if (Distance <= ArrivedCm || bIsLoose)
	{
		return true;
	}
	WatchProgress(Seconds);
	if (bIsIdle)
	{
		Order();
	}
	return false;
}

void AWarsawGrainTruck::WatchProgress(const float Seconds)
{
	using namespace WarsawGrainTruckPrivate;
	M_StuckSeconds += Seconds;
	if (M_StuckSeconds < StuckSeconds)
	{
		return;
	}
	const bool bHasMoved = FVector::Dist2D(GetActorLocation(), M_LastPlace) >= ProgressCm;
	M_StuckSeconds = 0.f;
	M_LastPlace = GetActorLocation();
	if (not bHasMoved)
	{
		Order();
	}
}
