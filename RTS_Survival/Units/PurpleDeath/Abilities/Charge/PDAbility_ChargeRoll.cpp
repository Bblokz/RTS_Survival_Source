// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_ChargeRoll.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "PDAbility_ChargeWorld.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarOwner.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceSubsystem.h"

UPDAbility_ChargeRoll::UPDAbility_ChargeRoll()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// After the timers: the vehicle's own check for a hull on its side must not have the last word in a frame.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

UPDAbility_ChargeRoll* UPDAbility_ChargeRoll::FindOn(const AActor& Actor)
{
	return Actor.FindComponentByClass<UPDAbility_ChargeRoll>();
}

void UPDAbility_ChargeRoll::StartOn(ATankMaster& Vehicle, const FPDRamRollPath& Path, const float Seconds)
{
	if (FindOn(Vehicle) != nullptr)
	{
		return;
	}
	UPDAbility_ChargeRoll* const Roll = NewObject<UPDAbility_ChargeRoll>(&Vehicle);
	Roll->RegisterComponent();
	Roll->Begin(Vehicle, Path, Seconds);
}

void UPDAbility_ChargeRoll::Begin(ATankMaster& Vehicle, const FPDRamRollPath& Path, const float Seconds)
{
	M_Path = Path;
	M_Seconds = FMath::Max(Seconds, KINDA_SMALL_NUMBER);
	M_Elapsed = 0.f;
	M_Hold.Take(Vehicle, *this);
	// Told before the wreck is made.
	if (FOnUnitDies* const Dies = Vehicle.GetOnUnitDiesDelegate())
	{
		M_DeathHandle = Dies->AddUObject(this, &UPDAbility_ChargeRoll::OnVehicleDies);
	}
	SetComponentTickEnabled(true);
}

void UPDAbility_ChargeRoll::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                          FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ATankMaster* const Vehicle = Cast<ATankMaster>(GetOwner());
	if (not IsValid(Vehicle))
	{
		return;
	}
	if (Vehicle->GetIsSwallowed())
	{
		Finish(EPDRamRelease::Swallowed);
		return;
	}
	if (Vehicle->GetAttachParentActor() != nullptr)
	{
		// Something carried it off.
		Finish(EPDRamRelease::Alive);
		return;
	}
	M_Elapsed += DeltaTime;
	if (M_Elapsed >= M_Seconds)
	{
		PlaceOnLanding(*Vehicle);
		Finish(EPDRamRelease::Alive);
		return;
	}
	Vehicle->SetActorTransform(PDAbilityChargeRules::GetRollTransform(M_Path, M_Elapsed / M_Seconds), false, nullptr,
	                           ETeleportType::TeleportPhysics);
}

void UPDAbility_ChargeRoll::PlaceOnLanding(ATankMaster& Vehicle) const
{
	FTransform Landing = PDAbilityChargeRules::GetRollTransform(M_Path, 1.f);
	const UWorld* const World = Vehicle.GetWorld();
	const URTSVehicleAvoidanceSubsystem* const Avoidance =
		World != nullptr ? World->GetSubsystem<URTSVehicleAvoidanceSubsystem>() : nullptr;
	const FPDRamRect Hull = PDAbilityChargeWorld::GetHullRectAt(Vehicle, Landing);
	bool bIsTaken = false;
	if (World != nullptr)
	{
		for (TActorIterator<ATankMaster> It(World); It && not bIsTaken; ++It)
		{
			ATankMaster* const Other = *It;
			bIsTaken = Other != &Vehicle && Other->IsUnitAlive() && Other->GetIsOnGround()
				&& Other->GetAttachParentActor() == nullptr && Other->GetActorEnableCollision()
				&& FindOn(*Other) == nullptr
				&& Hull.GetOverlaps(PDAbilityChargeWorld::GetHullRectAt(*Other, Other->GetActorTransform()));
		}
	}
	FVector Free;
	if (bIsTaken && Avoidance != nullptr && Avoidance->FindFreeLocationNear(
		Landing.GetLocation(), FVector2D(Hull.HalfLength, Hull.HalfWidth).Size(), &Vehicle, Free))
	{
		Landing.SetLocation(Free);
	}
	Vehicle.SetActorTransform(Landing, false, nullptr, ETeleportType::ResetPhysics);
}

void UPDAbility_ChargeRoll::OnVehicleDies()
{
	if (ATankMaster* const Vehicle = Cast<ATankMaster>(GetOwner()); IsValid(Vehicle))
	{
		PlaceOnLanding(*Vehicle);
	}
	Finish(EPDRamRelease::Dead);
}

void UPDAbility_ChargeRoll::Finish(const EPDRamRelease How)
{
	SetComponentTickEnabled(false);
	ATankMaster* const Vehicle = Cast<ATankMaster>(GetOwner());
	if (FOnUnitDies* const Dies = IsValid(Vehicle) ? Vehicle->GetOnUnitDiesDelegate() : nullptr)
	{
		Dies->Remove(M_DeathHandle);
	}
	M_Hold.Release(How);
	DestroyComponent();
}

void UPDAbility_ChargeRoll::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Still holding here means the vehicle itself is going away.
	M_Hold.Forget();
	Super::EndPlay(EndPlayReason);
}
