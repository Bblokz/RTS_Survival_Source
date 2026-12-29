// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/WorldSubsystem.h"
#include "VelbertLivingSubsystem.generated.h"

class AVelbertDecoyTrain;
class AVelbertLivingProp;

/** One mission actor (mill, lie, dummy) and the state that its followers were last told. */
USTRUCT()
struct FVelbertLivingHost
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Actor;

	int32 LastState = INDEX_NONE;
	// Looking through all actors is dear; an actor that is not on the map is not looked for forever.
	int32 SearchesLeft = 0;
	bool bWasFound = false;
	bool bHasLastState = false;
};

/**
 * @brief The only thing of the living set that runs all the time: twice a second it asks the few mission actors for their
 * state, tells the props that follow them, and starts or stops the sounds that are near the ear. The props never tick.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertLivingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	void RegisterProp(AVelbertLivingProp* Prop);
	void UnregisterProp(AVelbertLivingProp* Prop);
	void RegisterTrain(AVelbertDecoyTrain* Train);

	/**
	 * @brief The mission calls this after it set a state, so that a checkpoint shows burnt-out wrecks and no fresh fires.
	 * Without it the followers learn the new state at the next beat, but not whether it was a jump.
	 * @param Tag Tag of the actor; without followers nothing happens.
	 * @param bInstant True shows the end look at once. False leaves the change to the next beat.
	 */
	UFUNCTION(BlueprintCallable, Category = "Velbert Living")
	void OnHostStateSet(FName Tag, AActor* Host, bool bInstant);

	/** @return Whether the timer runs; it stops when no prop and no train is left. For the tests. */
	UFUNCTION(BlueprintPure, Category = "Velbert Living")
	bool GetIsBeating() const;

	/** @return How many props play their loop now; for the tests. */
	UFUNCTION(BlueprintPure, Category = "Velbert Living")
	int32 GetSoundingCount() const;

	/** @brief One beat at once, for the tests and after a skip of the mission. */
	UFUNCTION(BlueprintCallable, Category = "Velbert Living")
	void BeatNow() { Beat(); }

private:
	void Beat();
	void Beat_FindMissingHosts();
	void Beat_TellFollowers();
	void Beat_UpdateNear();
	void Beat_StopWhenEmpty();
	void StartBeating();
	/** @param Changed Tag -> (state, whether it is shown at once). */
	void TellFollowers(const TMap<FName, TPair<int32, bool>>& Changed) const;

	/** @return False without a local player, for example in a commandlet. */
	bool GetEarAndEye(FVector& OutEar, FVector& OutEye) const;

	UPROPERTY()
	TArray<TWeakObjectPtr<AVelbertLivingProp>> M_Props;

	UPROPERTY()
	TArray<TWeakObjectPtr<AVelbertDecoyTrain>> M_Trains;

	UPROPERTY()
	TMap<FName, FVelbertLivingHost> M_Hosts;

	FTimerHandle M_BeatTimer;
	// Looking through all actors for a tag is dear, so missing hosts are only looked for now and then.
	int32 M_BeatsUntilSearch = 0;
};
