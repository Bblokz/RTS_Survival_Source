// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Warsaw/Parts/WarsawPart.h"

#include "WarsawPlayerPart.generated.h"

class ACPPController;
class ANomadicVehicle;
struct FEnemyPlacementUnit;

/**
 * @brief The player's side of the mission: the headquarters (delivered by the profile, or a spare one without a
 * profile), what a checkpoint gives, the vision on the vault, and the end of the mission with its payout.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawPlayerPart : public UWarsawPart
{
	GENERATED_BODY()

public:
	virtual void Hear(const FWarsawEvent& Event) override;
	virtual void Step(float Seconds) override;
	virtual void ApplyCheckpoint(const FWarsawCheckpoint& Checkpoint) override;

	/** @return The living headquarters, or null. */
	ANomadicVehicle* GetHeadquarters() const;
	AActor* GetHeadquartersActor() const;

	/**
	 * @brief Replaces the headquarters truck by an unfolded one at its place in Praga (checkpoints, console). It comes at
	 * once; when the profile's truck arrives later, that one is taken away.
	 */
	void DeployHeadquartersNow();

	/** @return Blueprints of the victory payout; 0 before the end. */
	UFUNCTION(BlueprintPure, Category = "Warsaw")
	int32 GetPayout() const { return M_Payout; }

	/** @brief Puts units of the player round a layout point and shows it (checkpoints, console). */
	void SpawnForce(const TArray<FEnemyPlacementUnit>& Units, FName Point);
	/** @brief The same around a place on the ground. */
	void SpawnForceAt(const TArray<FEnemyPlacementUnit>& Units, const FVector& Base);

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
	void SpawnStrandedTruck();
	void ShowVault() const;
	void EndMission(const FWarsawEvent& Event);
	/** @brief Shows the end screen once the end film and its last words are over. */
	void WaitForResult(float Seconds);
	void ShowResult() const;
	void MoveCamera(const FVector& Place) const;
	ACPPController* GetController() const;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Headquarters;

	bool bM_HasHadHeadquarters = false;
	bool bM_WantsDeployed = false;
	// Ours came, not the profile's: the profile's truck may still follow.
	bool bM_HasPlacedOwn = false;
	float M_SecondsWithoutHeadquarters = 0.f;
	float M_SecondsSinceStart = 0.f;
	int32 M_CountsLogged = 0;
	int32 M_Payout = 0;
	bool bM_WaitsForResult = false;
	float M_QuietSeconds = 0.f;
	// How long the end screen has waited since the film for the last words.
	float M_LastWordsSeconds = 0.f;
};
