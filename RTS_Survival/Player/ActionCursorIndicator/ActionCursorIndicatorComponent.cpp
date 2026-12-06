// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "ActionCursorIndicatorComponent.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/GameUI/ActionCursorIndicator/W_ActionCursorIndicator.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace ActionCursorIndicatorConstants
{
	// Slate units from the cursor hotspot: above-right, the spot the hover command icon uses, which is hidden
	// while an action is armed. Keeps the arrow tip and the hover description (below-right) uncovered.
	const FVector2D CursorOffset(18.0, -4.0);
	// Anchors the badge's bottom-left corner on the offset point.
	const FVector2D IndicatorAlignment(0.0, 1.0);
	// Above the regular HUD so panels near the cursor never cover it; below the escape menu (1900).
	constexpr int32 IndicatorViewportZOrder = 100;
}

UActionCursorIndicatorComponent::UActionCursorIndicatorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UActionCursorIndicatorComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_CreateIndicatorWidget();
}

void UActionCursorIndicatorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(M_IndicatorWidget))
	{
		M_IndicatorWidget->RemoveFromParent();
	}
	M_IndicatorWidget = nullptr;
	Super::EndPlay(EndPlayReason);
}

void UActionCursorIndicatorComponent::BeginPlay_CreateIndicatorWidget()
{
	APlayerController* OwningPlayerController = Cast<APlayerController>(GetOwner());
	if (not IsValid(OwningPlayerController) || not OwningPlayerController->IsLocalController())
	{
		return;
	}
	const TSubclassOf<UW_ActionCursorIndicator> WidgetClass = IndicatorWidgetClass
		                                                          ? IndicatorWidgetClass
		                                                          : TSubclassOf<UW_ActionCursorIndicator>(
			                                                          UW_ActionCursorIndicator::StaticClass());
	M_IndicatorWidget = CreateWidget<UW_ActionCursorIndicator>(OwningPlayerController, WidgetClass);
	if (not GetIsValidIndicatorWidget())
	{
		return;
	}
	M_IndicatorWidget->AddToViewport(ActionCursorIndicatorConstants::IndicatorViewportZOrder);
	M_IndicatorWidget->SetAlignmentInViewport(ActionCursorIndicatorConstants::IndicatorAlignment);
	M_IndicatorWidget->SetDormant();
}

void UActionCursorIndicatorComponent::SetArmedAction(UObject* IconResource, const EAbilityID AbilityId,
                                                     const int32 CustomType)
{
	M_ArmedIconResource = IconResource;
	M_ArmedAbility = AbilityId;
	M_ArmedCustomType = CustomType;
	// The widget may still show the previously armed action's icon.
	bM_IsIndicatorShown = false;
}

void UActionCursorIndicatorComponent::ClearArmedAction()
{
	M_ArmedIconResource.Reset();
	M_ArmedAbility = EAbilityID::IdNoAbility;
	M_ArmedCustomType = 0;
	HideIndicator();
}

void UActionCursorIndicatorComponent::UpdateIndicator(const bool bAllowIndicator,
                                                      const FVector2D& MouseViewportPosition)
{
	if (not bAllowIndicator || not M_ArmedIconResource.IsValid())
	{
		HideIndicator();
		return;
	}
	if (not bM_IsIndicatorShown)
	{
		if (not GetIsValidIndicatorWidget())
		{
			return;
		}
		bM_IsIndicatorShown = M_IndicatorWidget->ShowIndicator(
			M_ArmedIconResource.Get(), M_ArmedAbility, M_ArmedCustomType);
	}
	if (bM_IsIndicatorShown)
	{
		PositionIndicatorAtCursor(MouseViewportPosition);
	}
}

void UActionCursorIndicatorComponent::HideIndicator()
{
	if (not bM_IsIndicatorShown)
	{
		return;
	}
	bM_IsIndicatorShown = false;
	if (GetIsValidIndicatorWidget())
	{
		M_IndicatorWidget->SetDormant();
	}
}

void UActionCursorIndicatorComponent::PositionIndicatorAtCursor(const FVector2D& MouseViewportPosition) const
{
	if (not GetIsValidIndicatorWidget())
	{
		return;
	}
	// The mouse position is in viewport pixels while the offset is in Slate units.
	const float ViewportScale = UWidgetLayoutLibrary::GetViewportScale(M_IndicatorWidget);
	const FVector2D IndicatorPixelPosition =
		MouseViewportPosition + ActionCursorIndicatorConstants::CursorOffset * ViewportScale;
	constexpr bool bRemoveDPIScale = true;
	M_IndicatorWidget->SetPositionInViewport(IndicatorPixelPosition, bRemoveDPIScale);
}

bool UActionCursorIndicatorComponent::GetIsValidIndicatorWidget() const
{
	if (IsValid(M_IndicatorWidget))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		TEXT("M_IndicatorWidget"),
		TEXT("GetIsValidIndicatorWidget"),
		this);
	return false;
}
