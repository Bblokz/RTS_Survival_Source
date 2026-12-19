// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "HealthBarCursorPick.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/HitResult.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/HittestGrid.h"
#include "Slate/SObjectWidget.h"
#include "Widgets/SWindow.h"
#include "Components/PrimitiveComponent.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace HealthBarCursorPickStatics
{
	// The Slate type of the widget that hosts a UUserWidget.
	const FName UserWidgetHostType(TEXT("SObjectWidget"));
	// An exact point test: a bar is small, a radius would pick a neighbour's bar.
	constexpr float CursorRadius = 0.f;
}

AActor* FHealthBarCursorPick::GetUnitOfHealthBarUnderCursor()
{
	if (not FSlateApplication::IsInitialized())
	{
		return nullptr;
	}
	return GetUnitOfHealthBarAtPosition(FSlateApplication::Get().GetCursorPos());
}

AActor* FHealthBarCursorPick::GetUnitOfHealthBarAtPosition(const FVector2D& AbsolutePosition)
{
	using namespace HealthBarCursorPickStatics;
	if (not FSlateApplication::IsInitialized() || GEngine == nullptr || not IsValid(GEngine->GameViewport))
	{
		return nullptr;
	}
	const TSharedPtr<SWindow> GameWindow = GEngine->GameViewport->GetWindow();
	if (not GameWindow.IsValid())
	{
		return nullptr;
	}
	// The topmost hit-testable widget at the position and its parents. A bar that something covers is not in it.
	const TArray<FWidgetAndPointer> BubblePath = GameWindow->GetHittestGrid().GetBubblePath(
		AbsolutePosition, CursorRadius, false, INDEX_NONE);
	for (int32 Index = BubblePath.Num() - 1; Index >= 0; --Index)
	{
		const TSharedRef<SWidget>& Widget = BubblePath[Index].Widget;
		if (Widget->GetType() != UserWidgetHostType)
		{
			continue;
		}
		const UUserWidget* UserWidget = StaticCastSharedRef<SObjectWidget>(Widget)->GetWidgetObject();
		// Deepest first: a user widget nested inside a bar (module icons) leads up to the bar itself.
		if (const UW_HealthBar* HealthBar = Cast<UW_HealthBar>(UserWidget))
		{
			return GetUnitOfHealthBar(*HealthBar);
		}
	}
	return nullptr;
}

bool FHealthBarCursorPick::ApplyHealthBarUnderCursor(FHitResult& InOutHit)
{
	AActor* Unit = GetUnitOfHealthBarUnderCursor();
	if (not IsValid(Unit))
	{
		return false;
	}
	if (not InOutHit.bBlockingHit)
	{
		InOutHit.Location = Unit->GetActorLocation();
		InOutHit.ImpactPoint = InOutHit.Location;
		InOutHit.bBlockingHit = true;
	}
	InOutHit.HitObjectHandle = FActorInstanceHandle(Unit);
	InOutHit.Component = Cast<UPrimitiveComponent>(Unit->GetRootComponent());
	return true;
}

AActor* FHealthBarCursorPick::GetUnitOfHealthBar(const UW_HealthBar& HealthBar)
{
	const UHealthComponent* HealthComponent = HealthBar.GetOwningHealthComponent();
	if (not IsValid(HealthComponent))
	{
		return nullptr;
	}
	AActor* Owner = HealthComponent->GetOwner();
	ASquadController* Squad = Cast<ASquadController>(Owner);
	if (not IsValid(Squad))
	{
		return RTSFunctionLibrary::RTSIsValid(Owner) && FRTSVisionBindings::Eligible(Owner) ? Owner : nullptr;
	}
	for (ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
	{
		if (RTSFunctionLibrary::RTSIsValid(Soldier) && FRTSVisionBindings::Eligible(Soldier))
		{
			return Soldier;
		}
	}
	return nullptr;
}
