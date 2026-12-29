// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "VelbertPlayerPart.generated.h"

class ACPPController;
class ANomadicVehicle;
struct FEnemyPlacementUnit;

/**
 * @brief The player's side of the mission: the headquarters (delivered by the profile, or a spare one without a
 * profile), what a checkpoint gives, and the end of the mission with its payout.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertPlayerPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	virtual void Hear(const FVelbertEvent& Event) override;
	virtual void Step(float Seconds) override;
	virtual void ApplyCheckpoint(const FVelbertCheckpoint& Checkpoint) override;

	/** @return The living headquarters, or null. */
	ANomadicVehicle* GetHeadquarters() const;
	AActor* GetHeadquartersActor() const;
	/** @return Where the headquarters is, or was when it died; false when there never was one. */
	bool TryGetLastHeadquartersPlace(FVector& OutPlace) const;

	/**
	 * @brief Replaces the headquarters truck by an unfolded one at its place (checkpoints, console). It comes at
	 * once; when the profile's truck arrives later, that one is taken away.
	 */
	void DeployHeadquartersNow();

	/** @return Blueprints of the victory payout; 0 before the end. */
	UFUNCTION(BlueprintPure, Category = "Velbert")
	int32 GetPayout() const { return M_Payout; }

	/** @brief Puts units of the player round a layout point and shows it (checkpoints, console). */
	void SpawnForce(const TArray<FEnemyPlacementUnit>& Units, FName Point);
	/** @brief The same around a place on the ground. @param bLooksThere False leaves the camera where it is. */
	void SpawnForceAt(const TArray<FEnemyPlacementUnit>& Units, const FVector& Base, bool bLooksThere = true);
	/** @return Units asked for by SpawnForce that still load. */
	int32 GetForceComing() const { return M_ForceComing; }

protected:
	virtual void OnBegin() override;

private:
	void WatchHeadquarters(float Seconds);
	/** @brief Puts our own headquarters at its place, instead of the one that may already be there. */
	void PlaceHeadquarters(bool bIsDeployed);
	void SpawnHeadquarters(UClass& Kind, const FVector& Place, bool bIsDeployed);
	/** @brief The profile's truck can come after ours, because it loads in the background: there is only ever one. */
	void RemoveLateTruck(ANomadicVehicle& Kept);
	/** @brief Tells the log a while after the start how many headquarters the player has. */
	void CountHeadquarters(float Seconds);
	void LogHeadquarters() const;
	/** @return The living headquarters of the player in the world, also those this part does not know of. */
	TArray<ANomadicVehicle*> FindAllHeadquarters() const;
	bool GetIsProfileDone() const;
	/** @brief Only infantry can take the control bunker. Who has none and can train none gets one squad, once per game. */
	void WatchForRescue(float Seconds);
	bool GetHasInfantry() const;
	bool GetCanTrainInfantry() const;
	void EndMission();
	/** @brief Shows the end screen once the end film and its last words are over. */
	void WaitForResult(float Seconds);
	void ShowResult() const;
	void MoveCamera(const FVector& Place) const;
	/** @brief The first own view of the player, a little beside the headquarters. Only at the start of the mission. */
	void LookAtStart(const FVector& Headquarters) const;
	ACPPController* GetController() const;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;

	bool bM_HasHadHeadquarters = false;
	FVector M_LastPlace = FVector::ZeroVector;
	bool bM_WantsDeployed = false;
	// Ours came, not the profile's: the profile's truck may still follow.
	bool bM_HasPlacedOwn = false;
	float M_SecondsWithoutHeadquarters = 0.f;
	float M_SecondsSinceStart = 0.f;
	int32 M_CountsLogged = 0;
	int32 M_ForceComing = 0;
	int32 M_Payout = 0;
	// Without infantry and without a way to get any.
	float M_HelplessSeconds = 0.f;
	bool bM_HasBeenRescued = false;
	bool bM_WaitsForResult = false;
	float M_QuietSeconds = 0.f;
	// How long the end screen has waited since the film for the last words.
	float M_LastWordsSeconds = 0.f;
};
