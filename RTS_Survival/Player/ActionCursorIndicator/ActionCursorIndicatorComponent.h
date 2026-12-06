// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Player/Abilities.h"
#include "ActionCursorIndicatorComponent.generated.h"

class UW_ActionCursorIndicator;

/**
 * @brief Owned by ACPPController: SetArmedAction when a command card ability waits for its target click,
 * ClearArmedAction when it fires or is cancelled, and UpdateIndicator every tick to follow the cursor.
 * The mouse cursor itself stays the normal arrow; this badge next to it shows which action is armed.
 */
UCLASS(ClassGroup=(Player))
class RTS_SURVIVAL_API UActionCursorIndicatorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UActionCursorIndicatorComponent();

	/**
	 * @brief Remembers the armed action's artwork; shown from the next UpdateIndicator.
	 * @param IconResource Texture or material of the command card button; null shows nothing.
	 * @param AbilityId The armed ability.
	 * @param CustomType Subtype of the armed ability.
	 */
	void SetArmedAction(UObject* IconResource, const EAbilityID AbilityId, const int32 CustomType);

	void ClearArmedAction();

	/**
	 * @brief Keeps the badge on the cursor, or hides it while an overlay (tech tree, full map, cinematic) is open.
	 * @param bAllowIndicator False while the controller is in a state where the badge would mislead.
	 * @param MouseViewportPosition Cursor position in viewport pixels.
	 */
	void UpdateIndicator(const bool bAllowIndicator, const FVector2D& MouseViewportPosition);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Optional Blueprint restyle; the native widget is used when unset.
	UPROPERTY(EditDefaultsOnly, Category = "ActionCursorIndicator")
	TSubclassOf<UW_ActionCursorIndicator> IndicatorWidgetClass;

private:
	UPROPERTY()
	TObjectPtr<UW_ActionCursorIndicator> M_IndicatorWidget;

	// The button artwork is owned by the command card's data table; held weakly.
	UPROPERTY()
	TWeakObjectPtr<UObject> M_ArmedIconResource;

	EAbilityID M_ArmedAbility = EAbilityID::IdNoAbility;
	int32 M_ArmedCustomType = 0;

	// Whether the widget currently shows the armed icon; false forces a refresh on the next update.
	bool bM_IsIndicatorShown = false;

	void BeginPlay_CreateIndicatorWidget();
	void HideIndicator();
	void PositionIndicatorAtCursor(const FVector2D& MouseViewportPosition) const;
	bool GetIsValidIndicatorWidget() const;
};
