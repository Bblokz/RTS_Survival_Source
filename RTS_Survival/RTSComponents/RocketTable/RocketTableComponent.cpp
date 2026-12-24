// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RocketTableComponent.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RocketTableConstants
{
	constexpr float StandingStillSpeedSquared = 25.0f;
}

URocketTableComponent::URocketTableComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URocketTableComponent::BeginPlay()
{
	Super::BeginPlay();
	if (const AActor* Owner = GetOwner())
	{
		M_VehicleTow = Owner->FindComponentByClass<UVehicleTowComponent>();
	}
}

void URocketTableComponent::InitRocketTable(USceneComponent* Table, USceneComponent* Stays,
                                            USceneComponent* RocketsOnTable)
{
	M_Table = Table;
	M_Stays = Stays;
	M_RocketsOnTable = RocketsOnTable;
	if (not GetAreTablePartsValid())
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "Table, Stays or RocketsOnTable",
		                                                             "InitRocketTable", GetOwner());
		return;
	}
	ApplyOpenAlpha();
	SetComponentTickEnabled(true);
}

void URocketTableComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                          FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float TargetAlpha = GetWantsTableDown(DeltaTime) ? 1.0f : 0.0f;
	if (FMath::IsNearlyEqual(M_OpenAlpha, TargetAlpha))
	{
		return;
	}
	const float SwingSpeed = 1.0f / FMath::Max(M_Settings.SwingTime, KINDA_SMALL_NUMBER);
	M_OpenAlpha = FMath::FInterpConstantTo(M_OpenAlpha, TargetAlpha, DeltaTime, SwingSpeed);
	ApplyOpenAlpha();
}

bool URocketTableComponent::GetWantsTableDown(const float DeltaTime)
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return false;
	}
	const bool bIsMoving = Owner->GetVelocity().SizeSquared2D() > RocketTableConstants::StandingStillSpeedSquared;
	if (bIsMoving || GetIsTowing(*Owner))
	{
		M_TimeStandingStill = 0.0f;
		return false;
	}
	M_TimeStandingStill += DeltaTime;
	return M_TimeStandingStill >= M_Settings.StandStillTimeToOpen;
}

bool URocketTableComponent::GetIsTowing(const AActor& Vehicle) const
{
	if (M_VehicleTow.IsValid() && not M_VehicleTow->IsTowFree())
	{
		return true;
	}
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	// The second player's copy has no tow relation, only the gun attached to it.
	TArray<AActor*> AttachedActors;
	Vehicle.GetAttachedActors(AttachedActors);
	return AttachedActors.ContainsByPredicate([](const AActor* Attached)
	{
		return IsValid(Attached) && Attached->IsA<ATeamWeapon>();
	});
}

void URocketTableComponent::ApplyOpenAlpha() const
{
	if (not GetAreTablePartsValid())
	{
		return;
	}
	const float TableRoll = FMath::Lerp(0.0f, M_Settings.TableOpenRoll, M_OpenAlpha);
	const float StaysRoll = FMath::Lerp(M_Settings.StaysFoldedRoll, M_Settings.StaysOpenRoll, M_OpenAlpha);
	M_Table->SetRelativeRotation(FRotator(0.0f, 0.0f, TableRoll));
	M_Stays->SetRelativeRotation(FRotator(0.0f, 0.0f, StaysRoll));
	M_RocketsOnTable->SetVisibility(FMath::IsNearlyEqual(M_OpenAlpha, 1.0f), true);
}

bool URocketTableComponent::GetAreTablePartsValid() const
{
	return M_Table.IsValid() && M_Stays.IsValid() && M_RocketsOnTable.IsValid();
}
