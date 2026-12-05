// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RallyPointAction.h"

#include "RallyPoint.generated.h"

class UInstancedStaticMeshComponent;
class UWidgetComponent;
class UW_RTSVerticalAnimatedIcon;
class SWidget;
class UMaterialInterface;
class UStaticMesh;

/**
 * @brief Lightweight rally point marker for a Trainer. Does not tick.
 * Hidden by default after spawn; used as a target for newly trained units.
 * Draws a dashed line on the ground from the trainer's exit to the marker; the line hides with the actor.
 * Placed on a target (a resource, an item, a capture point, ...) it also keeps that target and its action, and shows
 * the action's command icon above the marker while the actor is shown.
 */
UCLASS()
class RTS_SURVIVAL_API ARTSRallyPointActor : public AActor
{
	GENERATED_BODY()
	// Reads the action icon's visibility (-RallyTargetValidate).
	friend class URallyTargetTestSubsystem;

public:
	ARTSRallyPointActor();

	/**
	 * @brief Rebuild the dashed line from LineStart to this actor's location.
	 * @param LineStart World location where trained units leave the trainer.
	 * Call after the actor or the trainer moves; the actor never ticks.
	 */
	UFUNCTION(BlueprintCallable, Category = "Rally Line")
	void UpdateLineFrom(const FVector& LineStart);

	/**
	 * @brief Makes trained units act on Target instead of only walking to the marker.
	 * @param Action What the units do; None or an unusable target clears the target.
	 * @param Target The clicked actor; its destruction clears the target and the icon.
	 */
	void SetRallyTarget(const ERallyPointAction Action, AActor* Target);
	void ClearRallyTarget();

	/** @brief Drops a target that can no longer be acted on (harvested out, captured, picked up). */
	void RefreshRallyTarget();

	ERallyPointAction GetRallyAction() const { return M_RallyAction; }
	AActor* GetRallyTarget() const { return M_RallyTarget.Get(); }

	/** @return The landscape point under Location; Location itself if no landscape is hit. */
	FVector GetGroundLocationUnder(const FVector& Location) const;

	/** Also shows or hides the action icon, which as a screen-space widget does not follow the actor's hidden flag. */
	virtual void SetActorHiddenInGame(bool bNewHidden) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Height of the action icon above the marker.
	UPROPERTY(EditDefaultsOnly, Category = "Rally Action Icon", meta = (ClampMin = "0", Units = "cm"))
	float ActionIconHeight = 260.f;

	// Multiplies the catalog icon size; the catalog sizes command icons for the cursor.
	UPROPERTY(EditDefaultsOnly, Category = "Rally Action Icon", meta = (ClampMin = "0.1"))
	float ActionIconScale = 1.4f;

	// Flat mesh used for every dash; X is the length axis, Y the width axis (engine plane: 100x100 cm).
	UPROPERTY(EditDefaultsOnly, Category = "Rally Line")
	TObjectPtr<UStaticMesh> DashMesh;

	// Unlit translucent material for the dashes.
	UPROPERTY(EditDefaultsOnly, Category = "Rally Line")
	TObjectPtr<UMaterialInterface> DashMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Rally Line", meta = (ClampMin = "10"))
	float DashLength = 160.f;

	UPROPERTY(EditDefaultsOnly, Category = "Rally Line", meta = (ClampMin = "0"))
	float DashGap = 120.f;

	UPROPERTY(EditDefaultsOnly, Category = "Rally Line", meta = (ClampMin = "2"))
	float DashWidth = 44.f;

	// Lift above the traced ground so the dashes do not z-fight with the landscape.
	UPROPERTY(EditDefaultsOnly, Category = "Rally Line", meta = (ClampMin = "0"))
	float HeightAboveGround = 8.f;

	// Free space kept around the marker so the line ends at its ring instead of under it.
	UPROPERTY(EditDefaultsOnly, Category = "Rally Line", meta = (ClampMin = "0"))
	float EndClearance = 320.f;

	// Free space kept after the trainer's exit point.
	UPROPERTY(EditDefaultsOnly, Category = "Rally Line", meta = (ClampMin = "0"))
	float StartClearance = 40.f;

	UPROPERTY(EditDefaultsOnly, Category = "Rally Line", meta = (ClampMin = "1"))
	int32 MaxDashes = 200;

private:
	// Root scene to ensure a stable transform parent.
	UPROPERTY()
	TObjectPtr<USceneComponent> M_SimpleRoot;

	// One instance per dash, in world space.
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> M_LineDashes;

	// Screen-space command icon above the marker; shown only with a rally target.
	UPROPERTY()
	TObjectPtr<UWidgetComponent> M_ActionIcon;

	UPROPERTY()
	TObjectPtr<UW_RTSVerticalAnimatedIcon> M_ActionIconWidget;

	// Keeps the Slate tree alive while the component is hidden, as the pooled icons do.
	TSharedPtr<SWidget> M_ActionIconSlate;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_RallyTarget;

	ERallyPointAction M_RallyAction = ERallyPointAction::None;

	bool GetIsValidLineDashes() const;
	bool GetIsValidActionIcon() const;

	void BeginPlay_InitActionIcon();
	void UpdateActionIcon();
	void HideActionIcon();

	UFUNCTION()
	void OnRallyTargetDestroyed(AActor* DestroyedActor);

	/** @return Ground point under Location (landscape trace), lifted by HeightAboveGround; FallbackZ if nothing is hit. */
	FVector GetGroundPoint(const FVector& Location, const float FallbackZ) const;
};
