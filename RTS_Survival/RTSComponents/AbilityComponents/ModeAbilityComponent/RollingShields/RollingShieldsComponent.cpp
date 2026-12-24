// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RollingShieldsComponent.h"

#include "Engine/World.h"
#include "RollingShield.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/ModeAbilityComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

namespace RollingShieldsConstants
{
	constexpr float WorkInterval = 0.25f;
	// The add-on armour keeps its panels as bits of an int32.
	constexpr int32 PanelBits = 31;
	constexpr float StandingSpeed = 20.f;
	constexpr int32 MaxSlots = DeployedPartChannels::Count - DeployedPartChannels::FirstRollingShield;
	constexpr float GroundTraceHalfHeight = 250.f;
	// Keeps the check for blockers off low bumps in the ground.
	constexpr float PlacedClearance = 30.f;
	const FVector PlacedHalfExtent(40.f, 90.f, 40.f);
}

bool FRollingShieldSlot::GetIsStanding() const
{
	return PlacedShield.IsValid() && PlacedShield->IsUnitAlive();
}

URollingShieldsComponent::URollingShieldsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URollingShieldsComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Tank = Cast<ATrackedTankMaster>(GetOwner());
	if (not GetIsValidTank())
	{
		return;
	}
	M_ModeAbility = M_Tank->FindComponentByClass<UModeAbilityComponent>();
	M_ArmorPanels = M_Tank->FindComponentByClass<UAddOnArmorPanelsComponent>();
	if (not GetIsValidModeAbility() || not GetIsValidArmorPanels() || not GetAreSlotsValid())
	{
		return;
	}
	for (FRollingShieldSlot& Slot : M_Slots)
	{
		Slot.Health = M_ShieldMaxHealth;
	}
	M_Tank->OnDeployedPartsChanged.AddUObject(this, &URollingShieldsComponent::SyncPanels);
	SyncPanels();
	// The host decides; a client gets the shield actors and which shields are down from the host.
	if (not FRTSNetRole::GetIsConnectedClient(*M_Tank))
	{
		M_ModeAbility->GetOnModeActiveChanged().AddUObject(this, &URollingShieldsComponent::OnModeActiveChanged);
	}
}

void URollingShieldsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// The placed shields stay: they no longer need the vehicle.
	StopWork();
	if (M_Tank.IsValid())
	{
		M_Tank->OnDeployedPartsChanged.RemoveAll(this);
	}
	if (M_ModeAbility.IsValid())
	{
		M_ModeAbility->GetOnModeActiveChanged().RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool URollingShieldsComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Tank", "GetIsValidTank", GetOwner());
	return false;
}

bool URollingShieldsComponent::GetAreSlotsValid() const
{
	const bool bHasBadPanel = M_Slots.ContainsByPredicate([](const FRollingShieldSlot& Slot)
	{
		return Slot.PanelIndex < 0 || Slot.PanelIndex >= RollingShieldsConstants::PanelBits;
	});
	if (bHasBadPanel || M_Slots.IsEmpty() || M_Slots.Num() > RollingShieldsConstants::MaxSlots)
	{
		RTSFunctionLibrary::ReportError("URollingShieldsComponent: M_Slots needs one to four slots with a panel on "
			+ GetNameSafe(GetOwner()));
		return false;
	}
	return true;
}

int32 URollingShieldsComponent::GetNumShieldsDown() const
{
	int32 NumShieldsDown = 0;
	for (int32 SlotIndex = 0; M_Tank.IsValid() && SlotIndex < M_Slots.Num(); ++SlotIndex)
	{
		NumShieldsDown += M_Tank->GetIsPartDeployed(DeployedPartChannels::FirstRollingShield + SlotIndex) ? 1 : 0;
	}
	return NumShieldsDown;
}

bool URollingShieldsComponent::GetIsValidModeAbility() const
{
	if (M_ModeAbility.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_ModeAbility", "GetIsValidModeAbility", GetOwner());
	return false;
}

bool URollingShieldsComponent::GetIsValidArmorPanels() const
{
	if (M_ArmorPanels.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_ArmorPanels", "GetIsValidArmorPanels", GetOwner());
	return false;
}

void URollingShieldsComponent::OnModeActiveChanged(const bool bIsModeActive)
{
	StartWork(bIsModeActive ? ERollingShieldsPhase::PuttingDown : ERollingShieldsPhase::TakingUp);
}

void URollingShieldsComponent::StartWork(const ERollingShieldsPhase WorkPhase)
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	M_Phase = WorkPhase;
	M_StandStill.Restart();
	World->GetTimerManager().SetTimer(M_WorkTimerHandle, this, &URollingShieldsComponent::OnWorkInterval,
	                                  RollingShieldsConstants::WorkInterval, true);
}

void URollingShieldsComponent::StopWork()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_WorkTimerHandle);
	}
}

void URollingShieldsComponent::OnWorkInterval()
{
	if (not M_Tank.IsValid() || not M_ArmorPanels.IsValid() || not M_Tank->IsUnitAlive())
	{
		StopWork();
		return;
	}
	const float SecondsStill = M_StandStill.Update(
		*M_Tank, RollingShieldsConstants::WorkInterval, RollingShieldsConstants::StandingSpeed);
	if (M_Phase == ERollingShieldsPhase::TakingUp && not GetIsNearShields())
	{
		M_StandStill.Restart();
		return;
	}
	if (SecondsStill < M_WorkTime)
	{
		return;
	}
	StopWork();
	if (M_Phase == ERollingShieldsPhase::PuttingDown)
	{
		PutDownShields();
		return;
	}
	TakeUpShields();
}

void URollingShieldsComponent::PutDownShields()
{
	for (FRollingShieldSlot& Slot : M_Slots)
	{
		PutDownShield(Slot);
	}
	M_Phase = ERollingShieldsPhase::Placed;
	ShareShieldsDown();
}

void URollingShieldsComponent::PutDownShield(FRollingShieldSlot& Slot)
{
	FTransform Place;
	const bool bIsShotOff = (M_ArmorPanels->GetHiddenPanelMask() & (1 << Slot.PanelIndex)) != 0;
	// Down already when the mode was switched off and on again before the crew was done; there is only one of it.
	if (bIsShotOff || Slot.bIsDown || not IsValid(M_ShieldClass) || not GetGroundedPlace(Slot, Place))
	{
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARollingShield* Shield = GetWorld()->SpawnActor<ARollingShield>(M_ShieldClass, Place, SpawnParameters);
	if (not IsValid(Shield))
	{
		return;
	}
	const URTSComponent* RTSComponent = GetOwner()->FindComponentByClass<URTSComponent>();
	const uint8 OwningPlayer = IsValid(RTSComponent) ? RTSComponent->GetOwningPlayer() : 0;
	Shield->InitRollingShield(M_ShieldMaxHealth, Slot.Health, OwningPlayer);
	Slot.PlacedShield = Shield;
	Slot.bIsDown = true;
}

bool URollingShieldsComponent::GetGroundedPlace(const FRollingShieldSlot& Slot, FTransform& OutPlace) const
{
	using namespace RollingShieldsConstants;
	const FTransform Wanted = Slot.PlacedOffset * GetOwner()->GetActorTransform();
	const FVector Reach(0.f, 0.f, GroundTraceHalfHeight);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RollingShieldGround), false, GetOwner());
	FHitResult Ground;
	const bool bHasGround = GetWorld()->LineTraceSingleByObjectType(
		Ground, Wanted.GetLocation() + Reach, Wanted.GetLocation() - Reach, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	if (not bHasGround || FMath::Abs(Ground.ImpactPoint.Z - Wanted.GetLocation().Z) > M_MaxGroundStep)
	{
		return false;
	}
	const FQuat Yaw(FVector::UpVector, FMath::DegreesToRadians(Wanted.Rotator().Yaw));
	FCollisionObjectQueryParams Blockers(ECC_WorldDynamic);
	Blockers.AddObjectTypesToQuery(ECC_Destructible);
	Blockers.AddObjectTypesToQuery(ECC_Vehicle);
	const FVector Middle = Ground.ImpactPoint + FVector(0.f, 0.f, PlacedHalfExtent.Z + PlacedClearance);
	if (GetWorld()->OverlapAnyTestByObjectType(Middle, Yaw, Blockers, FCollisionShape::MakeBox(PlacedHalfExtent), Params))
	{
		return false;
	}
	OutPlace = FTransform(Yaw, Ground.ImpactPoint);
	return true;
}

void URollingShieldsComponent::TakeUpShields()
{
	for (FRollingShieldSlot& Slot : M_Slots)
	{
		if (not Slot.bIsDown)
		{
			continue;
		}
		if (Slot.GetIsStanding())
		{
			Slot.Health = Slot.PlacedShield->GetShieldHealth();
			Slot.PlacedShield->TakeUp();
		}
		else
		{
			// Shot down on the ground: its panel is lost too, until a full service.
			M_ArmorPanels->KnockOffPanel(Slot.PanelIndex);
			Slot.Health = M_ShieldMaxHealth;
		}
		Slot.PlacedShield.Reset();
		Slot.bIsDown = false;
	}
	M_Phase = ERollingShieldsPhase::Hung;
	ShareShieldsDown();
}

bool URollingShieldsComponent::GetIsNearShields() const
{
	const FVector VehicleLocation = GetOwner()->GetActorLocation();
	for (const FRollingShieldSlot& Slot : M_Slots)
	{
		if (Slot.GetIsStanding()
			&& FVector::Dist2D(Slot.PlacedShield->GetActorLocation(), VehicleLocation) > M_TakeUpRadius)
		{
			return false;
		}
	}
	return true;
}

void URollingShieldsComponent::ShareShieldsDown() const
{
	if (not GetIsValidTank())
	{
		return;
	}
	for (int32 SlotIndex = 0; SlotIndex < M_Slots.Num(); ++SlotIndex)
	{
		M_Tank->SetDeployedPart(DeployedPartChannels::FirstRollingShield + SlotIndex, M_Slots[SlotIndex].bIsDown);
	}
}

void URollingShieldsComponent::SyncPanels()
{
	if (not M_Tank.IsValid() || not M_ArmorPanels.IsValid())
	{
		return;
	}
	int32 TakenDownMask = 0;
	for (int32 SlotIndex = 0; SlotIndex < M_Slots.Num(); ++SlotIndex)
	{
		const bool bIsDown = M_Tank->GetIsPartDeployed(DeployedPartChannels::FirstRollingShield + SlotIndex);
		TakenDownMask |= bIsDown ? 1 << M_Slots[SlotIndex].PanelIndex : 0;
	}
	M_ArmorPanels->SetPanelsTakenDown(TakenDownMask);
}
