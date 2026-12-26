// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "TacticalMapMissionWidgetSubsystem.generated.h"

class UUserWidget;

/** A place of the mission that the tactical map rings and names. */
struct FTacticalMapPlaceMark
{
	FVector Location = FVector::ZeroVector;
	// Short: it stands on the map, above the ring.
	FText Name;
	FLinearColor Colour = FLinearColor::White;
};

/**
 * @brief Lets a mission show one widget of its own in the tactical map, above the mission cards and scrolling with them.
 * The mission keeps updating its widget; the map only gives it a place, and picks it up whenever it is opened, so it can
 * be handed over before the map was ever open. Collapse the widget while it has nothing to show.
 * @note Described in Source/Docs/UI/MiniMapControls.md.
 */
UCLASS()
class UTacticalMapMissionWidgetSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** @return The subsystem of this world, or null without a world. */
	static UTacticalMapMissionWidgetSubsystem* Get(const UObject* WorldContextObject);

	virtual void Deinitialize() override;

	/** @brief Hands a widget over; it replaces an earlier one. It must not be in the viewport itself. */
	void ShowMissionWidget(UUserWidget* MissionWidget);

	/** @brief Takes a widget back. Does nothing when another one is shown by now. */
	void RemoveMissionWidget(const UUserWidget* MissionWidget);

	UUserWidget* GetMissionWidget() const { return M_MissionWidget; }

	/** @brief Replaces the named places that only the tactical map shows, never the small minimap. Empty takes them away. */
	void ShowPlaceMarks(TArray<FTacticalMapPlaceMark> PlaceMarks) { M_PlaceMarks = MoveTemp(PlaceMarks); }
	const TArray<FTacticalMapPlaceMark>& GetPlaceMarks() const { return M_PlaceMarks; }

private:
	UPROPERTY()
	TObjectPtr<UUserWidget> M_MissionWidget = nullptr;

	TArray<FTacticalMapPlaceMark> M_PlaceMarks;

	void DropMissionWidget();
};
