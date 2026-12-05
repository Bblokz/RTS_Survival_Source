// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SellModeComponent.h"

#include "RTSSellRules.h"
#include "Blueprint/UserWidget.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/GameUI/SellMode/W_SellConfirmDialog.h"
#include "RTS_Survival/GameUI/SellMode/W_SellCursorTooltip.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerOutlineComponent/RTSOutlineHelpers/FRTSOutlineHelpers.h"
#include "RTS_Survival/Player/PlayerOutlineComponent/RTSOutlineTypes/RTSOutlineTypes.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

USellModeComponent::USellModeComponent()
{
	// The controller drives the mode from its own tick, after its cursor trace.
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void USellModeComponent::ToggleSellMode()
{
	if (GetIsSellModeActive())
	{
		ExitSellMode();
		return;
	}
	EnterSellMode();
}

void USellModeComponent::EnterSellMode()
{
	if (GetIsSellModeActive())
	{
		return;
	}
	bM_SwallowNextSecondaryRelease = false;
	SetState(ESellModeState::Targeting);
	if (GetIsValidCursorTooltip())
	{
		M_CursorTooltip->ShowIdle();
	}
}

void USellModeComponent::ExitSellMode()
{
	if (not GetIsSellModeActive())
	{
		return;
	}
	if (IsValid(M_ConfirmDialog))
	{
		M_ConfirmDialog->CloseDialog();
	}
	M_PendingSaleTarget.Reset();
	ClearOutline();
	if (IsValid(M_CursorTooltip))
	{
		M_CursorTooltip->HideTooltip();
	}
	SetState(ESellModeState::Inactive);
}

void USellModeComponent::TickSellMode(const FVector2D& MouseViewportPixels, AActor* HitActor,
                                      const bool bCursorOverHUD)
{
	switch (M_State)
	{
	case ESellModeState::Inactive:
		return;
	case ESellModeState::Targeting:
		Tick_UpdateTargeting(MouseViewportPixels, HitActor, bCursorOverHUD);
		return;
	case ESellModeState::Confirming:
		Tick_UpdateConfirm();
		return;
	}
}

bool USellModeComponent::TryHandlePrimaryClick(AActor* ClickedActor, const bool bKeepModeAfterSale)
{
	if (M_State != ESellModeState::Targeting)
	{
		// Inactive: not ours. Confirming: the dialog takes every click itself.
		return M_State == ESellModeState::Confirming;
	}
	AActor* const Target = RTSSellRules::ResolveSellTarget(ClickedActor);
	const FRTSSellQuote Quote = RTSSellRules::MakeQuote(Target);
	if (not Quote.GetIsSellable())
	{
		// The cursor plate already says why; a click on anything else must not select or command.
		return true;
	}
	if (Quote.GetNeedsConfirm())
	{
		OpenConfirm(Target, Quote);
		return true;
	}
	SellNow(Target, bKeepModeAfterSale);
	return true;
}

bool USellModeComponent::TryHandleSecondaryClickStart()
{
	if (not GetIsSellModeActive())
	{
		return false;
	}
	ExitSellMode();
	bM_SwallowNextSecondaryRelease = true;
	return true;
}

bool USellModeComponent::TryConsumeSecondaryClickRelease()
{
	if (not bM_SwallowNextSecondaryRelease)
	{
		return false;
	}
	bM_SwallowNextSecondaryRelease = false;
	return true;
}

bool USellModeComponent::TryHandleEscape()
{
	if (M_State == ESellModeState::Confirming)
	{
		CloseConfirmAndReturnToTargeting();
		return true;
	}
	if (M_State == ESellModeState::Targeting)
	{
		ExitSellMode();
		return true;
	}
	return false;
}

void USellModeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ExitSellMode();
	if (IsValid(M_CursorTooltip))
	{
		M_CursorTooltip->RemoveFromParent();
	}
	if (IsValid(M_ConfirmDialog))
	{
		M_ConfirmDialog->OnConfirmed.Unbind();
		M_ConfirmDialog->OnCancelled.Unbind();
		M_ConfirmDialog->RemoveFromParent();
	}
	Super::EndPlay(EndPlayReason);
}

ACPPController* USellModeComponent::GetPlayerController() const
{
	return Cast<ACPPController>(GetOwner());
}

bool USellModeComponent::GetIsValidCursorTooltip()
{
	if (IsValid(M_CursorTooltip))
	{
		return true;
	}
	ACPPController* const PlayerController = GetPlayerController();
	if (IsValid(PlayerController))
	{
		M_CursorTooltip = CreateWidget<UW_SellCursorTooltip>(PlayerController, UW_SellCursorTooltip::StaticClass());
	}
	if (IsValid(M_CursorTooltip))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_CursorTooltip", "GetIsValidCursorTooltip",
	                                                             this);
	return false;
}

bool USellModeComponent::GetIsValidConfirmDialog()
{
	if (IsValid(M_ConfirmDialog))
	{
		return true;
	}
	ACPPController* const PlayerController = GetPlayerController();
	if (IsValid(PlayerController))
	{
		M_ConfirmDialog = CreateWidget<UW_SellConfirmDialog>(PlayerController, UW_SellConfirmDialog::StaticClass());
	}
	if (not IsValid(M_ConfirmDialog))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_ConfirmDialog",
		                                                             "GetIsValidConfirmDialog", this);
		return false;
	}
	M_ConfirmDialog->OnConfirmed.BindUObject(this, &USellModeComponent::OnConfirmDialogConfirmed);
	M_ConfirmDialog->OnCancelled.BindUObject(this, &USellModeComponent::OnConfirmDialogCancelled);
	return true;
}

void USellModeComponent::Tick_UpdateTargeting(const FVector2D& MouseViewportPixels, AActor* HitActor,
                                              const bool bCursorOverHUD)
{
	if (not GetIsValidCursorTooltip())
	{
		return;
	}
	if (bCursorOverHUD)
	{
		// Over the HUD (the sell button itself, the minimap): nothing in the world is under the cursor.
		ClearOutline();
		M_CursorTooltip->HideTooltip();
		return;
	}
	AActor* const Target = RTSSellRules::ResolveSellTarget(HitActor);
	const FRTSSellQuote Quote = RTSSellRules::MakeQuote(Target);
	if (Quote.GetIsSellable())
	{
		SetOutlinedTarget(Target);
	}
	else
	{
		ClearOutline();
	}
	if (Quote.GetIsPlayerStructure())
	{
		M_CursorTooltip->ShowQuote(Quote);
	}
	else
	{
		M_CursorTooltip->ShowIdle();
	}
	M_CursorTooltip->PositionAtCursor(MouseViewportPixels);
}

void USellModeComponent::Tick_UpdateConfirm()
{
	if (not IsValid(M_ConfirmDialog))
	{
		CloseConfirmAndReturnToTargeting();
		return;
	}
	const FRTSSellQuote Quote = RTSSellRules::MakeQuote(M_PendingSaleTarget.Get());
	if (not Quote.GetIsSellable())
	{
		// Destroyed, captured or busy since the question was asked: there is nothing left to confirm.
		CloseConfirmAndReturnToTargeting();
		return;
	}
	M_ConfirmDialog->RefreshQuote(Quote);
}

void USellModeComponent::SellNow(AActor* Target, const bool bKeepModeAfterSale)
{
	// The target goes in the sale; take the outline off its components first.
	ClearOutline();
	FRTSSellQuote PaidQuote;
	const bool bSold = RTSSellRules::ExecuteSale(Target, PaidQuote);
	if (bSold && not bKeepModeAfterSale)
	{
		ExitSellMode();
	}
}

void USellModeComponent::OpenConfirm(AActor* Target, const FRTSSellQuote& Quote)
{
	if (not GetIsValidConfirmDialog())
	{
		return;
	}
	M_PendingSaleTarget = Target;
	if (IsValid(M_CursorTooltip))
	{
		M_CursorTooltip->HideTooltip();
	}
	// The outline stays on the structure the question is about.
	SetOutlinedTarget(Target);
	SetState(ESellModeState::Confirming);
	M_ConfirmDialog->OpenDialog(Quote);
}

void USellModeComponent::CloseConfirmAndReturnToTargeting()
{
	if (IsValid(M_ConfirmDialog))
	{
		M_ConfirmDialog->CloseDialog();
	}
	M_PendingSaleTarget.Reset();
	ClearOutline();
	SetState(ESellModeState::Targeting);
}

void USellModeComponent::OnConfirmDialogConfirmed()
{
	AActor* const Target = M_PendingSaleTarget.Get();
	M_PendingSaleTarget.Reset();
	SetState(ESellModeState::Targeting);
	// A base building is a big decision: the mode ends with it, Shift or not.
	SellNow(Target, /*bKeepModeAfterSale=*/ false);
}

void USellModeComponent::OnConfirmDialogCancelled()
{
	CloseConfirmAndReturnToTargeting();
}

void USellModeComponent::SetOutlinedTarget(AActor* Target)
{
	if (not IsValid(Target))
	{
		ClearOutline();
		return;
	}
	if (M_OutlinedTarget.Get() == Target && not M_OutlinedComponents.IsEmpty())
	{
		return;
	}
	ClearOutline();
	M_OutlinedTarget = Target;
	TArray<AActor*> SoldActors;
	GatherActorsSoldWithTarget(*Target, SoldActors);
	for (AActor* const SoldActor : SoldActors)
	{
		OutlineActor(*SoldActor);
	}
}

void USellModeComponent::ClearOutline()
{
	for (const FSellOutlinedComponent& Outlined : M_OutlinedComponents)
	{
		UPrimitiveComponent* const Component = Outlined.Component.Get();
		if (not IsValid(Component))
		{
			continue;
		}
		Component->SetCustomDepthStencilValue(Outlined.PreviousStencilValue);
		Component->SetRenderCustomDepth(Outlined.bHadRenderCustomDepth);
	}
	M_OutlinedComponents.Reset();
	M_OutlinedTarget.Reset();
}

void USellModeComponent::OutlineActor(AActor& Actor)
{
	TArray<UPrimitiveComponent*> PrimitiveComponents;
	Actor.GetComponents<UPrimitiveComponent>(PrimitiveComponents);
	for (UPrimitiveComponent* const Component : PrimitiveComponents)
	{
		// Only what is drawn: collision boxes, nav blockers and hidden helpers have no outline to show.
		if (not IsValid(Component) || not Component->IsVisible() || Component->bHiddenInGame)
		{
			continue;
		}
		FSellOutlinedComponent& Outlined = M_OutlinedComponents.AddDefaulted_GetRef();
		Outlined.Component = Component;
		Outlined.bHadRenderCustomDepth = Component->bRenderCustomDepth;
		Outlined.PreviousStencilValue = Component->CustomDepthStencilValue;
		FRTSOutlineHelpers::SetRTSOutLineOnComponent(Component, ERTSOutLineTypes::SellTarget);
	}
}

void USellModeComponent::GatherActorsSoldWithTarget(AActor& Target, TArray<AActor*>& OutActors)
{
	OutActors.AddUnique(&Target);
	// A building sells its built expansions along with it.
	if (const ANomadicVehicle* const Nomadic = Cast<ANomadicVehicle>(&Target))
	{
		for (const FBuildingExpansionItem& Item : Nomadic->GetBuildingExpansions())
		{
			if (IsValid(Item.Expansion))
			{
				OutActors.AddUnique(Item.Expansion);
			}
		}
	}
	// Turrets, guns and attachments are actors of their own on the structure; units sheltering in it are not sold.
	for (int32 Index = 0; Index < OutActors.Num(); ++Index)
	{
		TArray<AActor*> Attached;
		OutActors[Index]->GetAttachedActors(Attached, /*bResetArray=*/ true, /*bRecursivelyIncludeAttachedActors=*/ false);
		for (AActor* const AttachedActor : Attached)
		{
			if (IsValid(AttachedActor) && not AttachedActor->IsA<APawn>())
			{
				OutActors.AddUnique(AttachedActor);
			}
		}
	}
}

void USellModeComponent::SetState(const ESellModeState NewState)
{
	const bool bWasSellModeActive = GetIsSellModeActive();
	M_State = NewState;
	const bool bIsSellModeActive = GetIsSellModeActive();
	if (bWasSellModeActive != bIsSellModeActive)
	{
		OnSellModeChanged.Broadcast(bIsSellModeActive);
	}
}
