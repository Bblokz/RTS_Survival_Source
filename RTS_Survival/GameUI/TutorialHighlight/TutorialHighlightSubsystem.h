// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

#include "TutorialHighlightSubsystem.generated.h"

struct FGeometry;
class FSlateWindowElementList;
class UUserWidget;

// A widget that can draw a highlight, and how to ask it whether it does right now.
struct FTutorialPulseWidget
{
	TWeakObjectPtr<UUserWidget> Widget;
	TFunction<bool()> GetIsHighlighted;
	bool bIsPulsing = false;
};

/**
 * @brief Which buttons the running tutorial wants the player to press: the widgets ask here while painting and draw
 * a pulsing gold frame when they are one of them. A highlight stays until the player clicks its button.
 * Missions set it through UMissionBase::HighlightPlayerTrainingOptions / HighlightPlayerBuildingExpansions.
 */
UCLASS()
class UTutorialHighlightSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;

	/**
	 * @brief Call from NativePaint of a widget that can draw a highlight. The main UI caches what widgets painted, so
	 * the subsystem makes the widget volatile (painted every frame) for as long as it is highlighted.
	 * @param GetIsHighlighted Asked every frame while anything is highlighted; only while the widget lives.
	 */
	static void TrackPulse(const UUserWidget* Widget, TFunction<bool()> GetIsHighlighted);

	/** @brief Replaces the highlighted training options. */
	void SetTrainingHighlights(const TArray<FTrainingOption>& Options);

	/**
	 * @brief Replaces the highlighted building expansions: their entries in the expansion list, and the empty
	 * expansion slots of buildings of the owner subtype, which open that list.
	 */
	void SetBuildingExpansionHighlights(const ENomadicSubtype Owner, const TArray<EBuildingExpansionType>& Types);

	void ClearHighlights();

	void NotifyTrainingOptionClicked(const FTrainingOption& Option);
	void NotifyBuildingExpansionOptionClicked(const EBuildingExpansionType Type);

	/** @brief Gold rings around buildings ask the player to press this button for as long as one of them stands. */
	void AddAbilityHighlight(const EAbilityID Ability);
	void RemoveAbilityHighlight(const EAbilityID Ability);

	static bool GetIsTrainingOptionHighlighted(const UObject* WorldContext, const FTrainingOption& Option);
	static bool GetIsBuildingExpansionHighlighted(const UObject* WorldContext, const EBuildingExpansionType Type);
	static bool GetIsExpansionSlotHighlighted(const UObject* WorldContext, const ENomadicSubtype Owner);
	static bool GetIsAbilityHighlighted(const UObject* WorldContext, const EAbilityID Ability);

	/**
	 * @brief Draws the pulsing gold frame over a button; call from NativePaint after the widget painted itself.
	 * @return The last layer used.
	 */
	static int32 PaintGoldPulse(const FGeometry& Geometry, FSlateWindowElementList& OutDrawElements,
	                            const int32 LayerId);

private:
	static const UTutorialHighlightSubsystem* Get(const UObject* WorldContext);
	bool GetHasAnyHighlight() const;

	TMap<TObjectKey<UUserWidget>, FTutorialPulseWidget> M_PulseWidgets;
	int32 M_PulsingCount = 0;

	TSet<FTrainingOption> M_TrainingHighlights;
	TSet<EBuildingExpansionType> M_ExpansionHighlights;
	// Only consulted while M_ExpansionHighlights has entries.
	ENomadicSubtype M_ExpansionOwner = ENomadicSubtype::Nomadic_None;
	// One entry per ring that asks for the button.
	TArray<EAbilityID> M_AbilityHighlights;
};
