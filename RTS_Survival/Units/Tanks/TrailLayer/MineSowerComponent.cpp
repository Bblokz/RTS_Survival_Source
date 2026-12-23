// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Units/Tanks/TrailLayer/MineSowerComponent.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace MineSowerConstants
{
	// Same rule as AAirDroppedMine: without vision bindings only the human player's mines are seen.
	constexpr uint8 HumanPlayer = 1;
}

UMineSowerComponent::UMineSowerComponent()
{
	DropSpacingCm = 400.f;
	MaxDropsPerUse = 6;
	DropDistanceBehindCm = 420.f;
}

void UMineSowerComponent::BeginPlay()
{
	Super::BeginPlay();
	TInlineComponentArray<USceneComponent*> SceneComponents(GetOwner());
	for (USceneComponent* SceneComponent : SceneComponents)
	{
		if (IsValid(SceneComponent) && SceneComponent->GetFName() == LoadComponentName)
		{
			M_LoadComponent = SceneComponent;
			break;
		}
	}
}

void UMineSowerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RefillTimer);
	}
	// The mines stay armed when the vehicle is lost, like those infantry lays.
	Super::EndPlay(EndPlayReason);
}

void UMineSowerComponent::OnLayingStarted()
{
	Super::OnLayingStarted();
	UWorld* World = GetWorld();
	if (not M_LoadComponent.IsValid() || not IsValid(World))
	{
		return;
	}
	M_LoadComponent->SetVisibility(false);
	World->GetTimerManager().SetTimer(M_RefillTimer, this, &UMineSowerComponent::ShowLoad, RefillSeconds, false);
}

void UMineSowerComponent::ShowLoad()
{
	if (not M_LoadComponent.IsValid())
	{
		return;
	}
	M_LoadComponent->SetVisibility(true);
}

int32 UMineSowerComponent::GetStandingMineCount() const
{
	int32 StandingMineCount = 0;
	for (const TWeakObjectPtr<AFieldMine>& StandingMine : M_StandingMines)
	{
		StandingMineCount += StandingMine.IsValid() ? 1 : 0;
	}
	return StandingMineCount;
}

bool UMineSowerComponent::DropAt(const FTransform& GroundTransform, const uint8 OwningPlayer)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	if (not IsValid(MineClass))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "MineClass", "DropAt", GetOwner());
		return false;
	}
	const float Side = GetDropsMade() % 2 == 0 ? 1.f : -1.f;
	FTransform MineTransform = GroundTransform;
	MineTransform.AddToTranslation(GroundTransform.GetUnitAxis(EAxis::Y) * SideOffsetCm * Side);
	AFieldMine* Mine = Cast<AFieldMine>(
		FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, MineClass, MineTransform, OwningPlayer));
	if (not IsValid(Mine))
	{
		return false;
	}
	if (not FRTSVisionBindings::Enabled(*Mine) && OwningPlayer != MineSowerConstants::HumanPlayer)
	{
		Mine->ConcealMine();
	}
	M_StandingMines.Add(Mine);
	RemoveOldestMinesAboveLimit();
	return true;
}

void UMineSowerComponent::RemoveOldestMinesAboveLimit()
{
	M_StandingMines.RemoveAll([](const TWeakObjectPtr<AFieldMine>& StandingMine)
	{
		return not StandingMine.IsValid();
	});
	while (M_StandingMines.Num() > MaxStandingMines)
	{
		// Oldest first. Destroy, not a kill: a removed mine does not go off.
		const TWeakObjectPtr<AFieldMine> OldestMine = M_StandingMines[0];
		M_StandingMines.RemoveAt(0);
		if (OldestMine.IsValid())
		{
			OldestMine->Destroy();
		}
	}
}
