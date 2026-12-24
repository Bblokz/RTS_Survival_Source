// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/RadixiteRegrowthComponent.h"

#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelsComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RadixiteRegrowthConstants
{
	// Clumps on SM_KV1_Garden_TurretCrystals (uv 3 index 0..7).
	constexpr int32 TurretClumpCount = 8;
}

URadixiteRegrowthComponent::URadixiteRegrowthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URadixiteRegrowthComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_InitReferences();
}

void URadixiteRegrowthComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopGrowthTimer();
	if (M_PanelsComponent.IsValid())
	{
		M_PanelsComponent->GetOnAddOnArmorPanelsChanged().Remove(M_PanelsChangedHandle);
	}
	M_PanelsChangedHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

void URadixiteRegrowthComponent::BeginPlay_InitReferences()
{
	const AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	TInlineComponentArray<UAddOnArmorPanelsComponent*> PanelsComponents(Owner);
	for (UAddOnArmorPanelsComponent* const PanelsComponent : PanelsComponents)
	{
		// The turret's clumps follow the hull's, so only the hull zones count.
		if (IsValid(PanelsComponent) && not PanelsComponent->GetIsOnTurret())
		{
			M_PanelsComponent = PanelsComponent;
			break;
		}
	}
	M_RTSComponent = Owner->FindComponentByClass<URTSComponent>();
	if (not GetIsValidPanelsComponent())
	{
		return;
	}
	M_PanelsChangedHandle = M_PanelsComponent->GetOnAddOnArmorPanelsChanged().AddUObject(
		this, &URadixiteRegrowthComponent::OnPanelsChanged);
}

bool URadixiteRegrowthComponent::GetIsValidPanelsComponent() const
{
	if (M_PanelsComponent.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_PanelsComponent", "GetIsValidPanelsComponent", GetOwner());
	return false;
}

bool URadixiteRegrowthComponent::GetIsValidRTSComponent() const
{
	if (M_RTSComponent.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_RTSComponent", "GetIsValidRTSComponent", GetOwner());
	return false;
}

void URadixiteRegrowthComponent::OnPanelsChanged(const int32 HiddenPanelMask, const bool bThrowsDebris)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not GetIsValidPanelsComponent())
	{
		return;
	}
	const int32 BrokenMask = HiddenPanelMask & ~M_PreviousHiddenMask;
	const int32 RegrownMask = M_PreviousHiddenMask & ~HiddenPanelMask;
	M_PreviousHiddenMask = HiddenPanelMask;
	const float WorldSeconds = World->GetTimeSeconds();
	if (RegrownMask != 0)
	{
		if (UStaticMeshComponent* const HullCrystals = M_PanelsComponent->GetPanelMesh())
		{
			WriteGrowth(*HullCrystals, RegrownMask, WorldSeconds);
		}
	}
	UpdateTurretCrystals(HiddenPanelMask, WorldSeconds);
	if (bThrowsDebris)
	{
		OnPanelsChanged_SprayBrokenClumps(BrokenMask);
	}
	if (HiddenPanelMask != 0 && not M_PanelsComponent->GetHasBlownOffPanelsOnDeath())
	{
		StartGrowthTimer();
		return;
	}
	StopGrowthTimer();
}

void URadixiteRegrowthComponent::OnPanelsChanged_SprayBrokenClumps(const int32 BrokenMask) const
{
	const TArray<FVector> Centres = M_PanelsComponent->GetPanelWorldCentres();
	for (int32 PanelIndex = 0; PanelIndex < Centres.Num(); ++PanelIndex)
	{
		if ((BrokenMask & (1 << PanelIndex)) != 0)
		{
			SpraySplinters(Centres[PanelIndex]);
		}
	}
}

void URadixiteRegrowthComponent::StartGrowthTimer()
{
	UWorld* const World = GetWorld();
	// The host regrows the armour; a connected client only shows the module state it receives.
	if (not IsValid(World) || FRTSNetRole::GetIsConnectedClient(World)
		|| World->GetTimerManager().IsTimerActive(M_GrowthTimerHandle))
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_GrowthTimerHandle, this, &URadixiteRegrowthComponent::GrowOneStep,
	                                  M_SecondsPerGrowthStep, true);
}

void URadixiteRegrowthComponent::StopGrowthTimer()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_GrowthTimerHandle);
	}
}

void URadixiteRegrowthComponent::GrowOneStep()
{
	if (not GetIsValidRTSComponent() || not GetIsValidPanelsComponent())
	{
		StopGrowthTimer();
		return;
	}
	if (M_RTSComponent->GetSecondsSinceLastCombatEvent() < M_CalmSecondsBeforeRegrowth)
	{
		return;
	}
	M_PanelsComponent->RegrowZones(M_HealthFractionPerStep);
}

void URadixiteRegrowthComponent::UpdateTurretCrystals(const int32 HiddenPanelMask, const float WorldSeconds)
{
	if (not M_TurretCrystals.IsValid())
	{
		// The turret is a child actor that may still be in BeginPlay when this component starts.
		M_TurretCrystals = FindTurretCrystals();
	}
	const int32 PanelCount = M_PanelsComponent->GetPanelCount();
	if (not M_TurretCrystals.IsValid() || PanelCount <= 0)
	{
		return;
	}
	const float Lost01 = static_cast<float>(FMath::CountBits(static_cast<uint32>(HiddenPanelMask))) / PanelCount;
	const int32 HiddenCount = FMath::FloorToInt32(Lost01 * RadixiteRegrowthConstants::TurretClumpCount);
	const int32 TurretMask = (1 << HiddenCount) - 1;
	const TArray<float>& Data = M_TurretCrystals->GetCustomPrimitiveData().Data;
	const int32 PreviousMask = Data.IsValidIndex(AddOnArmorPanelMask::HiddenPanelsPrimitiveDataIndex)
		? FMath::RoundToInt32(Data[AddOnArmorPanelMask::HiddenPanelsPrimitiveDataIndex])
		: 0;
	if (TurretMask == PreviousMask)
	{
		return;
	}
	M_TurretCrystals->SetCustomPrimitiveDataFloat(AddOnArmorPanelMask::HiddenPanelsPrimitiveDataIndex,
	                                              static_cast<float>(TurretMask));
	if (HiddenCount < FMath::CountBits(static_cast<uint32>(PreviousMask)))
	{
		WriteGrowth(*M_TurretCrystals, PreviousMask & ~TurretMask, WorldSeconds);
	}
}

UStaticMeshComponent* URadixiteRegrowthComponent::FindTurretCrystals() const
{
	TArray<AActor*> AttachedActors;
	GetOwner()->GetAttachedActors(AttachedActors);
	for (const AActor* const Attached : AttachedActors)
	{
		if (not IsValid(Attached))
		{
			continue;
		}
		if (UStaticMeshComponent* const Mesh = Attached->FindComponentByTag<UStaticMeshComponent>(
			RadixiteRegrowthMask::TurretCrystalsTag))
		{
			return Mesh;
		}
	}
	return nullptr;
}

void URadixiteRegrowthComponent::WriteGrowth(UStaticMeshComponent& Mesh, const int32 GrowingMask,
                                             const float WorldSeconds)
{
	Mesh.SetCustomPrimitiveDataFloat(RadixiteRegrowthMask::GrowingClumpsPrimitiveDataIndex,
	                                 static_cast<float>(GrowingMask));
	Mesh.SetCustomPrimitiveDataFloat(RadixiteRegrowthMask::GrowthStartTimePrimitiveDataIndex, WorldSeconds);
}

void URadixiteRegrowthComponent::SpraySplinters(const FVector& WorldLocation) const
{
	if (M_SplinterDamage <= 0.f || not GetIsValidRTSComponent() || FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	AActor* const Owner = GetOwner();
	const TWeakObjectPtr<AActor> WeakOwner = Owner;
	const float Damage = M_SplinterDamage;
	FRTS_AOE::ApplyToActorsAsync(Owner, WorldLocation, M_SplinterRadius,
	                             FAoeInstigator::HostilesOf(M_RTSComponent->GetOwningPlayer()),
	                             [WeakOwner, Damage](AActor& FoundActor)
	                             {
		                             // Splinters cut men; armour and buildings do not notice them.
		                             if (not FoundActor.IsA<ASquadUnit>())
		                             {
			                             return;
		                             }
		                             const FDamageEvent DamageEvent;
		                             FoundActor.TakeDamage(Damage, DamageEvent, nullptr, WeakOwner.Get());
	                             });
}
