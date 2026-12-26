// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawPalmHouse.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"

const FName AWarsawPalmHouse::LitOnlyTag(TEXT("WarsawLit"));
const FName AWarsawPalmHouse::DarkOnlyTag(TEXT("WarsawDark"));

AWarsawPalmHouse::AWarsawPalmHouse()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AWarsawPalmHouse::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	CollectSwitchedComponents();
	ShowEndLook();
}

void AWarsawPalmHouse::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopLampRows();
	Super::EndPlay(EndPlayReason);
}

void AWarsawPalmHouse::SetWarsawState_Implementation(const int32 State, const bool bInstant)
{
	const EWarsawPalmHouseState NewState = State > 0 ? EWarsawPalmHouseState::Lit : EWarsawPalmHouseState::Dark;
	if (NewState == M_State)
	{
		return;
	}
	M_State = NewState;
	StopLampRows();
	if (bInstant || M_State == EWarsawPalmHouseState::Dark || SecondsPerLampRow <= 0.f)
	{
		ShowEndLook();
		return;
	}
	StartLampRows();
}

int32 AWarsawPalmHouse::GetWarsawState_Implementation() const
{
	return static_cast<int32>(M_State);
}

void AWarsawPalmHouse::CollectSwitchedComponents()
{
	M_LitComponents.Reset();
	M_DarkComponents.Reset();
	TInlineComponentArray<USceneComponent*> SceneComponents(this);
	// The rows light up from one end of the house to the other.
	SceneComponents.Sort([](const USceneComponent& First, const USceneComponent& Second)
	{
		return First.GetRelativeLocation().Y < Second.GetRelativeLocation().Y;
	});
	for (USceneComponent* Component : SceneComponents)
	{
		if (Component->ComponentHasTag(LitOnlyTag))
		{
			M_LitComponents.Add(Component);
		}
		else if (Component->ComponentHasTag(DarkOnlyTag))
		{
			M_DarkComponents.Add(Component);
		}
	}
}

void AWarsawPalmHouse::ShowEndLook() const
{
	const bool bLit = M_State == EWarsawPalmHouseState::Lit;
	for (USceneComponent* Component : M_LitComponents)
	{
		Component->SetVisibility(bLit);
	}
	for (USceneComponent* Component : M_DarkComponents)
	{
		Component->SetVisibility(not bLit);
	}
}

void AWarsawPalmHouse::StartLampRows()
{
	const UWorld* World = GetWorld();
	if (not World || M_LitComponents.IsEmpty())
	{
		ShowEndLook();
		return;
	}
	M_NextLampRow = 0;
	World->GetTimerManager().SetTimer(M_LampRowTimer, this, &AWarsawPalmHouse::LightNextLampRow, SecondsPerLampRow, true, 0.f);
}

void AWarsawPalmHouse::LightNextLampRow()
{
	constexpr float SameRowTolerance = 50.f;
	if (not M_LitComponents.IsValidIndex(M_NextLampRow))
	{
		StopLampRows();
		ShowEndLook();
		return;
	}
	const double RowY = M_LitComponents[M_NextLampRow]->GetRelativeLocation().Y;
	while (M_LitComponents.IsValidIndex(M_NextLampRow)
		&& FMath::Abs(M_LitComponents[M_NextLampRow]->GetRelativeLocation().Y - RowY) < SameRowTolerance)
	{
		M_LitComponents[M_NextLampRow]->SetVisibility(true);
		++M_NextLampRow;
	}
}

void AWarsawPalmHouse::StopLampRows()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_LampRowTimer);
	}
}
