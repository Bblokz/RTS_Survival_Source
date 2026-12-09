// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/SlateWrapperTypes.h"
#include "W_WorldRelayPanel.generated.h"

class AWorldPlayerController;
class UBorder;
class UButton;
class UCanvasPanel;
class UImage;
class UTextBlock;
class UWidget;
class UWorldFreezeChainManager;
enum class EWorldRelayAttackState : uint8;
struct FWorldCampaignUILook;
struct FWorldFreezeChainSnapshot;

/**
 * @brief The plate that opens above a clicked Cold Mortar relay: its state in the freeze chain and, when the relay
 * can be attacked, the button that launches the attack. Full-screen and click-through except for the plate itself.
 * The campaign HUD creates it, calls InitRelayPanel before adding it and OpenForRelay when a relay is clicked.
 * It keeps the relay's slot, never the actor: the chain manager respawns the relay actors on every change.
 */
UCLASS()
class RTS_SURVIVAL_API UW_WorldRelayPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Builds the panel (closed) and listens to changes of the chain.
	 * @param WorldPlayerController Controller that owns the freeze chain manager.
	 * @param Look Shared art of the campaign screens; owned by the HUD and must outlive this widget.
	 */
	void InitRelayPanel(AWorldPlayerController* WorldPlayerController, const FWorldCampaignUILook* Look);

	/** Opens the panel for a relay slot, or refreshes it when it is already open; the plate follows the relay. */
	void OpenForRelay(int32 RelaySlot);

	void ClosePanel();

	bool GetIsOpen() const { return bM_IsOpen; }

	int32 GetOpenRelaySlot() const { return bM_IsOpen ? M_OpenRelaySlot : INDEX_NONE; }

	/** The map's cursor trace ignores widgets; the controller asks this before it reacts to what lies behind. */
	bool GetIsCursorOverPlate() const;

	/** Capture hook: the same path the Attack button takes. */
	void AttackForCapture();

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;

private:
	void BuildWidgetTree();
	void BuildWidgetTree_Plate();

	/** Re-reads the open relay: its state, its place in the chain and whether it can be attacked. */
	void RefreshContent();

	/** @return The line under the title for this state of the relay. */
	FText GetStatusText(EWorldRelayAttackState AttackState, const FWorldFreezeChainSnapshot& Snapshot) const;

	void PlacePlate(const FGeometry& MyGeometry);
	void PlaceStem(const FVector2D& PlateTopLeft);

	UFUNCTION()
	void HandleAttackClicked();

	UFUNCTION()
	void HandleFreezeChainChanged(const FWorldFreezeChainSnapshot& Snapshot);

	// Takes every click on the plate, so a click beside the button never reaches the map under it.
	UFUNCTION()
	FEventReply HandlePlateMouseDown(FGeometry MyGeometry, const FPointerEvent& MouseEvent);

	bool GetIsValidWorldPlayerController() const;
	bool GetIsValidFreezeChainManager() const;

	UPROPERTY()
	TWeakObjectPtr<AWorldPlayerController> M_WorldPlayerController;

	UPROPERTY()
	TWeakObjectPtr<UWorldFreezeChainManager> M_FreezeChainManager;

	// Owned by the HUD that created this widget.
	const FWorldCampaignUILook* M_Look = nullptr;

	int32 M_OpenRelaySlot = INDEX_NONE;

	bool bM_IsOpen = false;

	// False while the relay is off screen: the plate then waits in the middle of the view.
	bool bM_HasAnchor = false;

	// The relay in this widget's local units; the plate is placed relative to it.
	FVector2D M_AnchorPosition = FVector2D::ZeroVector;

	FVector2D M_PlateSize = FVector2D::ZeroVector;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_RootCanvas;

	UPROPERTY()
	TObjectPtr<UBorder> M_Plate;

	// Opaque dark sheet under the bolted frame, so the map does not read through the plate.
	UPROPERTY()
	TObjectPtr<UImage> M_PlateBacking;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> M_PlateCanvas;

	// Thin line from the plate to the relay.
	UPROPERTY()
	TObjectPtr<UImage> M_Stem;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_TitleText;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_StatusText;

	UPROPERTY()
	TObjectPtr<UWidget> M_AttackButtonBox;

	UPROPERTY()
	TObjectPtr<UButton> M_AttackButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> M_AttackLabel;
};
