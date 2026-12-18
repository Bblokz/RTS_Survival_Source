// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTSOptimizationDistance.h"
#include "Components/ActorComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RTSOptimizer.generated.h"

class ACPPController;
class URTSPlayerViewsSubsystem;
struct FRTSPlayerView;
class UVehicleFireFeedbackComponent;

USTRUCT()
struct FRTSTickingComponent
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UActorComponent> TickingComponent = nullptr;

	UPROPERTY()
	float BaseTickInterval = 0.f;

	UPROPERTY()
	float CloseOutFovInterval = 0.f;

	UPROPERTY()
	float FarOutFovInterval = 0.f;

	// A movement component: what it does is seen by a player on another machine too.
	UPROPERTY()
	bool bCarriesMovement = false;
};

USTRUCT()
struct FRTSOptimizePrimitive
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UPrimitiveComponent> PrimitiveComponent = nullptr;

	UPROPERTY()
	bool bCastContactShadow = false;

	UPROPERTY()
	bool bCastDynamicShadow = false;
};


USTRUCT()
struct FSkeletonOptimizationSettings
{
	GENERATED_BODY()
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Skeleton = nullptr;
	
	UPROPERTY()
	EVisibilityBasedAnimTickOption BasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	UPROPERTY()
	bool bCastDynamicShadow = false;

	UPROPERTY()
	bool bCastContactShadow = false;

	UPROPERTY()
	bool bPauseAnimations = false;
};

USTRUCT()
struct FRTSVehicleFireFeedbackOptimizationSettings
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UVehicleFireFeedbackComponent> FireFeedbackComponent = nullptr;

	UPROPERTY()
	float BaseTickInterval = 0.f;
};


/**
 * @brief Added to actors whose component update cost should scale with camera visibility and distance.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API URTSOptimizer : public UActorComponent
{
	GENERATED_BODY()

public:
	URTSOptimizer();

	void SetOptimizationEnabled(const bool bEnable);
	ERTSOptimizationDistance GetCurrentOptimizationDistance() const;
	bool GetIsInFOV() const;
	/**
	 * @return Whether a player on another machine looked at the owner at the last optimization pass; never true
	 * in a single-player game. For gameplay that takes a shortcut because nobody looks, next to GetIsInFOV.
	 */
	bool GetIsInRemoteView() const { return bM_IsInRemoteView; }

	/**
	 * @brief Far out of view the owner's skeletal meshes stop ticking, which freezes montages. Gameplay that waits for a
	 * montage to end (a harvester's harvest montage) turns this on while it plays, so the montage still advances and
	 * fires its end; only montages tick then, the anim graph does not.
	 * @param bKeepTicking True while such a montage plays.
	 */
	void SetKeepMontagesTicking(const bool bKeepTicking);

protected:
	// Called when the game starts
	virtual void BeginPlay() override;
	virtual void DetermineOwnerOptimization(AActor* ValidOwner);

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BeginDestroy() override;


	virtual void InFOVUpdateComponents();
	virtual void OutFovCloseUpdateComponents();
	virtual void OutFovFarUpdateComponents();

	virtual void DetermineCharMovtOptimization(UCharacterMovementComponent* CharacterMovementComponent);
	virtual void DetermineChildActorCompOptimization(UChildActorComponent* ChildActorComponent);

	void AddSkeletonToOptimize(USkeletalMeshComponent* Skeleton);
	void AddPrimitiveComponentToOptimize(UPrimitiveComponent* PrimitiveComponent);
	void StopSkeletalMeshAnimations();

	virtual bool ShouldAlwaysConsiderOwnerInFOVAtCloseRange() const;

	/**
	 * @brief The optimization level follows the local player's camera only: it decides what is shown and heard on
	 * this machine. The owner's movement is the one thing a player on another machine sees of it, so while such a
	 * player looks at the owner its movement must run as if in view, whatever the level.
	 * Called when a remote view starts or stops holding the owner, and after every level change while one holds it.
	 * @param bIsInRemoteView True: run the owner's movement at its in-view settings. False: at the settings of
	 * the current level.
	 */
	virtual void UpdateMovementForRemoteView(const bool bIsInRemoteView);

private:
	UPROPERTY()
	TArray<FRTSTickingComponent> M_TickingComponentsNotSkeletal = {};

	UPROPERTY()
	TArray<FRTSOptimizePrimitive> M_PrimitiveComponents = {};

	UPROPERTY()
	TArray<FSkeletonOptimizationSettings> M_SkeletalMeshComponents = {};

	UPROPERTY()
	TArray<FRTSVehicleFireFeedbackOptimizationSettings> M_VehicleFireFeedbackComponents = {};

	FTimerHandle M_OptimizationTimer;

	void OptimizeTick();

	// Whether a view of another machine held the owner at the last pass; never true in a single-player game.
	bool bM_IsInRemoteView = false;

	/** @return Whether bM_IsInRemoteView changed. Without views of other machines this is one comparison. */
	bool RefreshIsInRemoteView();

	float M_OptimizeInterval = 0.f;

	ERTSOptimizationDistance M_PreviousOptimizationDistance = ERTSOptimizationDistance::None;

	// Set by SetKeepMontagesTicking: far out of view, skeletons keep ticking their montages instead of stopping.
	bool bM_KeepMontagesTicking = false;

	// Far-out-of-view skeleton settings; respects bM_KeepMontagesTicking.
	void UpdateSkeletonsForOutFovFar();

	// In view if the local player's view sees the owner; out of view its distance decides between close and far.
	ERTSOptimizationDistance GetOptimizationDistanceToCamera() const;

	/**
	 * @brief The view cone and distance test of the owner against the camera of one player.
	 * @param PlayerView The view to test against.
	 * @param OwnerLocation World location of the owning actor.
	 * @return In view, or out of view close to or far from that camera.
	 */
	ERTSOptimizationDistance GetOptimizationDistanceToView(const FRTSPlayerView& PlayerView,
	                                                       const FVector& OwnerLocation) const;

	UPROPERTY()
	TObjectPtr<ACPPController> M_PlayerController = nullptr;

	// Holds the views of all players; cached so the periodic view test needs no subsystem lookup.
	UPROPERTY()
	TObjectPtr<URTSPlayerViewsSubsystem> M_PlayerViewsSubsystem = nullptr;

	void BeginPlay_SetPlayerController();
	void BeginPlay_SetPlayerViewsSubsystem();
	void BeginPlay_SetupComponentReferences();


	void TickingComponentDetermineOptimizedTicks(
		UActorComponent* TickingComponent);

	void UpdateVehicleFireFeedbackComponentsForInFOV() const;
	void UpdateVehicleFireFeedbackComponentsForOutFOVFar() const;
};
