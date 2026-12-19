#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "DontLoseHQMission.generated.h"

class ANomadicVehicle;
class ATankMaster;

/**
 * @brief Tracks the player's HQ so its destruction can focus the camera and end the mission.
 * It retries HQ lookup during startup because profile-driven spawning may finish after mission loading.
 */
UCLASS(Blueprintable, EditInlineNew)
class UDontLoseHQMission : public UMissionBase
{
	GENERATED_BODY()

protected:
	virtual void OnMissionStart() override;
	virtual void OnMissionStartedNative() override;
	virtual void OnMissionComplete() override;
	virtual void OnMissionFailed() override;

private:
	void ClearMissionTimers();
	void TryFindAndBindPlayerHQ();
	void HandleNoPlayerHQFound();
	void BindToPlayerHQDeath();
	void BindMatchHQs();
	/** @brief Catch late arrivals and cancel a pending loss if the seat receives a replacement.
	 * @param Tank Registered vehicle.
	 * @param bAdded Only additions can establish a new HQ.
	 */
	void OnMatchTankChanged(ATankMaster* Tank, bool bAdded);
	/** @brief Require a death event for each human so a missing arrival cannot count as a loss.
	 * @param Player Seat at binding time.
	 * @param HQ Source of the final camera position if still available.
	 */
	void OnMatchHQDied(uint8 Player, TWeakObjectPtr<ANomadicVehicle> HQ);
	// Separate masks distinguish a seat awaiting arrival from one that has lost its base.
	uint8 M_BoundHQs = 0;
	uint8 M_FallenHQs = 0;
	void HandlePlayerHQDied();
	void StartHQLossCameraPan();
	void TriggerHQLossAnnouncerVoiceLine() const;
	void ScheduleMissionDefeat();

	UFUNCTION()
	void HandleRetryFindPlayerHQ();

	UFUNCTION()
	void HandleTriggerDefeatDelayed();

	bool GetIsValidPlayerHQ() const;

private:
	// Used to track the player HQ lifetime without owning it.
	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_PlayerHQ;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|HQ", meta=(AllowPrivateAccess = "true"))
	float M_CameraPanTimeToHQDeathLocation = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mission|HQ", meta=(AllowPrivateAccess = "true"))
	float M_DefeatDelayAfterHQLost = 5.0f;

	UPROPERTY()
	FVector M_LastKnownHQPosition = FVector::ZeroVector;

	UPROPERTY()
	FTimerHandle M_RetryFindHQHandle;

	UPROPERTY()
	FTimerHandle M_DefeatAfterHQLostHandle;

	int32 M_HQFindAttempts = 0;
	bool bM_HasTriggeredHQLossFlow = false;
};
