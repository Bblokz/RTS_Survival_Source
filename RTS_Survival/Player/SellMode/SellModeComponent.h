// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTSSellTypes.h"

#include "SellModeComponent.generated.h"

class ACPPController;
class UPrimitiveComponent;
class UW_SellConfirmDialog;
class UW_SellCursorTooltip;

UENUM()
enum class ESellModeState : uint8
{
	Inactive,
	// Hovering: outlines what a click would sell and previews the refund beside the cursor.
	Targeting,
	// The confirm dialog for a base building or expansion is open.
	Confirming
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnSellModeChanged, const bool /*bIsSellModeActive*/);

/** A component the sell outline changed, with the custom depth it had, so the outline can be taken off exactly. */
struct FSellOutlinedComponent
{
	TWeakObjectPtr<UPrimitiveComponent> Component;
	bool bHadRenderCustomDepth = false;
	int32 PreviousStencilValue = 0;
};

/**
 * @brief The sell mode of the minimap's sell button (Docs/UI/SellMode.md): while it is on, the structure under the
 * cursor is outlined when it can be sold, a plate beside the cursor shows what it pays back, and a left click sells
 * it (base buildings and their expansions after a confirm). The controller forwards its clicks and Esc here first.
 */
UCLASS(ClassGroup=(Custom))
class RTS_SURVIVAL_API USellModeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USellModeComponent();

	/** Switches the mode; the controller first ends the other cursor modes (abilities, placement). */
	void ToggleSellMode();
	void EnterSellMode();
	void ExitSellMode();

	bool GetIsSellModeActive() const { return M_State != ESellModeState::Inactive; }

	/**
	 * @brief Called by the controller every frame while the mode is on: outline, cursor preview, open confirm.
	 * @param MouseViewportPixels The mouse in viewport pixels.
	 * @param HitActor What the cursor trace hit (its health bar counts as the unit); may be null.
	 * @param bCursorOverHUD The cursor is over a HUD panel: nothing in the world is targeted.
	 */
	void TickSellMode(const FVector2D& MouseViewportPixels, AActor* HitActor, const bool bCursorOverHUD);

	/**
	 * @param ClickedActor The actor of the primary click.
	 * @param bKeepModeAfterSale Shift is held: a sale without confirm leaves the mode on for the next structure.
	 * @return Whether the sell mode took the click (always, while it is on).
	 */
	bool TryHandlePrimaryClick(AActor* ClickedActor, const bool bKeepModeAfterSale);

	/** @return Whether the secondary press ended the mode; its release must then be swallowed too. */
	bool TryHandleSecondaryClickStart();

	/** @return Whether this release belongs to a secondary press that ended the mode (consumed once). */
	bool TryConsumeSecondaryClickRelease();

	/** @return Whether Esc closed the confirm or ended the mode. */
	bool TryHandleEscape();

	FOnSellModeChanged OnSellModeChanged;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	ESellModeState M_State = ESellModeState::Inactive;
	bool bM_SwallowNextSecondaryRelease = false;

	UPROPERTY()
	TObjectPtr<UW_SellCursorTooltip> M_CursorTooltip;

	UPROPERTY()
	TObjectPtr<UW_SellConfirmDialog> M_ConfirmDialog;

	// The structure the open confirm dialog asks about.
	TWeakObjectPtr<AActor> M_PendingSaleTarget;

	TWeakObjectPtr<AActor> M_OutlinedTarget;

	// Weak: a sold or destroyed structure takes its components along, there is nothing to restore then.
	TArray<FSellOutlinedComponent> M_OutlinedComponents;

	ACPPController* GetPlayerController() const;
	bool GetIsValidCursorTooltip();
	bool GetIsValidConfirmDialog();

	void Tick_UpdateTargeting(const FVector2D& MouseViewportPixels, AActor* HitActor, const bool bCursorOverHUD);
	void Tick_UpdateConfirm();

	void SellNow(AActor* Target, const bool bKeepModeAfterSale);
	void OpenConfirm(AActor* Target, const FRTSSellQuote& Quote);
	void CloseConfirmAndReturnToTargeting();
	void OnConfirmDialogConfirmed();
	void OnConfirmDialogCancelled();

	/** Outlines the target and the actors that are sold with it (turrets, attachments, expansions). */
	void SetOutlinedTarget(AActor* Target);
	void ClearOutline();
	void OutlineActor(AActor& Actor);
	static void GatherActorsSoldWithTarget(AActor& Target, TArray<AActor*>& OutActors);

	void SetState(const ESellModeState NewState);
};
