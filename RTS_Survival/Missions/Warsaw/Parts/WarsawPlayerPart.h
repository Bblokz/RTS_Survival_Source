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

	/** @brief Replaces the headquarters truck by an unfolded one at its place in Praga (checkpoints, console). */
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
	void SpawnHeadquarters(bool bIsDeployed);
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
	float M_SecondsWithoutHeadquarters = 0.f;
	int32 M_Payout = 0;
	bool bM_WaitsForResult = false;
	float M_QuietSeconds = 0.f;
	// How long the end screen has waited since the film for the last words.
	float M_LastWordsSeconds = 0.f;
};
