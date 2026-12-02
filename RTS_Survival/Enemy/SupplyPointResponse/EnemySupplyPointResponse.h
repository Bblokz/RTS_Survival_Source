// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementActor.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"

#include "EnemySupplyPointResponse.generated.h"

class AEnemyController;
class AEnemyWaveSpawner;
class ASupplyPoint;
class ICommands;
class USoundBase;
class UTexture2D;

/** One unit the response sent to the supply point and the spot inside the hold radius it guards. */
USTRUCT()
struct FEnemySupplyPointHolder
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Unit = nullptr;

	FVector HoldSpot = FVector::ZeroVector;
};

/**
 * @brief Placed in a mission map next to a supply point: when the player captures that point, the nearest patrol of
 * the linked wave spawners that still has living, not fleeing units leaves its patrol for good, attack-moves to spread
 * spots inside the hold radius, retakes the point (needs SupplyPointSettings.bEnemyCanCapture on the point) and stays
 * there guarding it until every one of its units is dead. A portrait line plays LineDelaySeconds after the order.
 * The released units are taken from their spawner (AEnemyWaveSpawner::ReleaseLivingUnitsForExternalControl), so a
 * later alarm that sends every patrol at the player base leaves them on the point.
 * Nothing of it shows in game. Doc: Source/Docs/EnemyAI/EnemySupplyPointResponse.md.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API AEnemySupplyPointResponse : public AEnemyPlacementActor
{
	GENERATED_BODY()

public:
	AEnemySupplyPointResponse();

	virtual FColor GetPlacementColor() const override;
	virtual FString GetConfigurationProblem() const override;

	/** @return True once a patrol was sent to the point. */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Supply Point Response")
	bool GetHasResponded() const { return bM_HasResponded; }

	/** @return Units still alive and guarding the point (fleeing units are let go and not counted). */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Supply Point Response")
	int32 GetLivingHolderCount() const;

	/**
	 * @brief Sends the nearest available patrol to the point now, as if the player had just captured it (scripts,
	 * tests). Ignores bOnlyFirstCapture.
	 * @return True when a patrol was sent.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Supply Point Response")
	bool ForceResponse();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual FString GetPlacementKindName() const override;
	virtual FName GetPlacementId() const override { return ResponseId; }
	virtual UTexture2D* GetEditorSpriteTexture() const override;
	virtual void BuildEditorShapes(FEnemyPlacementShapes& OutSummary, FEnemyPlacementShapes& OutDetail) const override;
	virtual void OnEnemyAIReady(AEnemyController* EnemyController, const ERTSGameDifficulty Difficulty) override;

	// Shown on the editor label after the kind.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supply Point Response")
	FName ResponseId = TEXT("SupplyPointResponse");

	// The supply point this actor watches; a map can hold several, so it is linked per instance.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Supply Point Response")
	TObjectPtr<ASupplyPoint> SupplyPoint = nullptr;

	// Only the first time the player takes the point; off answers every player capture with another patrol.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supply Point Response")
	bool bOnlyFirstCapture = true;

	// Candidate patrols, linked per instance. Merged with PatrolSpawnerIds; the nearest one with units is sent.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Supply Point Response|Patrols")
	TArray<TObjectPtr<AEnemyWaveSpawner>> PatrolSpawners;

	// Candidate patrols by AEnemyWaveSpawner SpawnerId (FindEnemyWaveSpawner), resolved at the capture.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supply Point Response|Patrols")
	TArray<FName> PatrolSpawnerIds;

	// Skip spawners whose patrols an alarm already sent at the player (SendPatrolsToAttack).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supply Point Response|Patrols")
	bool bIgnorePatrolsSentToAttack = true;

	// Hold radius as a fraction of the point's CaptureRadius; the units' spots and the leash both use it.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supply Point Response|Hold",
		meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float HoldRadiusFraction = 0.6f;

	// Seconds between checks that send idle units outside the hold radius back to their spot.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supply Point Response|Hold", meta = (ClampMin = "0.5"))
	float HoldCheckIntervalSeconds = 3.f;

	// Played on the portrait when a patrol is sent; nothing plays when no patrol was available.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supply Point Response|Line")
	TSoftObjectPtr<USoundBase> CheckOutLine;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supply Point Response|Line")
	ERTSPortraitTypes Portrait = ERTSPortraitTypes::SovietMosin;

	// Delay after the order, so the advisor's "supply point captured" line goes first.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Supply Point Response|Line", meta = (ClampMin = "0.0"))
	float LineDelaySeconds = 4.f;

private:
#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UTexture2D> M_ResponseSprite = nullptr;
#endif

	UPROPERTY()
	TArray<FEnemySupplyPointHolder> M_Holders;

	// Set by OnEnemyAIReady; used to take holders back from the enemy AI if it ever picks them up.
	UPROPERTY()
	TWeakObjectPtr<AEnemyController> M_EnemyController = nullptr;

	// Hold centre and radius, kept from the response so the hold survives the point being destroyed.
	FVector M_HoldCentre = FVector::ZeroVector;
	float M_HoldRadius = 0.f;

	// Spots handed out so far; the spread pattern continues when a later capture adds units.
	int32 M_NextHoldSpotIndex = 0;

	FTimerHandle M_HoldTimerHandle;
	FTimerHandle M_LineTimerHandle;

	bool bM_HasSeenPlayerCapture = false;
	bool bM_HasResponded = false;
	// The player captured before the enemy AI was ready; OnEnemyAIReady responds.
	bool bM_IsResponsePending = false;

	void OnSupplyPointOwnerChanged(ASupplyPoint* ChangedSupplyPoint, uint8 PreviousOwner);

	/** @return True when a patrol was sent. */
	bool StartResponse();

	/** @return The candidate spawner with available units nearest the point; null when none has any. */
	AEnemyWaveSpawner* PickNearestSpawner() const;
	TArray<AEnemyWaveSpawner*> GetCandidateSpawners() const;

	void AddHoldersAndOrder(const TArray<AActor*>& Units);
	FVector BuildHoldSpot(const int32 SpotIndex) const;
	float GetHoldRadius() const;

	/**
	 * @brief Attack-moves the unit to its spot, in legs when it is far (navmesh search limit), facing away from the
	 * point on arrival.
	 * @param Unit A squad controller or vehicle.
	 * @param HoldSpot Where it ends up.
	 */
	void OrderUnitToSpot(AActor* Unit, const FVector& HoldSpot) const;

	void StartHoldTimer();
	void CheckHold();
	void PruneHolders();
	// Takes holders the enemy AI picked up (a formation, direct control) back; returns those it took back.
	TSet<AActor*> ReclaimHoldersFromEnemyAI() const;
	bool GetIsHolderOutOfPlace(AActor* Unit, ICommands* Commands) const;

	void ScheduleCheckOutLine();
	void PlayCheckOutLine();

	static FVector GetUnitLocation(AActor* Unit);
};
