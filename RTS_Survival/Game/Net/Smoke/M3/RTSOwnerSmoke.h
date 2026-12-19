#pragma once

#include "RTS_Survival/Game/Net/Players/RTSOwnerWire.h"

struct FRTSMatchStart;
struct FRTSOwnerSession;
class ACPPController;
class UTrainerComponent;

/** @brief Run the real owning-controller path on the tagged fixture and record observations through S1. */
struct FRTSOwnerSmoke
{
	bool bEnabled = false;
	bool bObserveReturn = false;
	bool bGap = false;
	int32 Deliveries = 0;
	int32 CompletedJobs = 0;
	static void TrainingCompleted(UTrainerComponent& Trainer, const AActor& TrainedActor);
	int32 ResearchCompletions = 0;
	int32 GuestSimulation = 0;
	int32 Reopens = 0;
	int32 Accepted = 0;
	int32 Sent = 0;
	int32 Actions = 0;
	int32 Snapshots = 0;
	int32 Timers = 0;
	int32 Voices = 0;
	uint32 LastSample = 0;
	double NextAction = 0;
	double NextSample = 0;
	bool bSummary = false;
	bool bStarted = false;
	bool bP1Changed = false;
	FString InitialWallet;
	bool bDifferent = false;
	bool bExtraListener = false;
	TSet<TWeakObjectPtr<UObject>> DisplayListeners;
	static FString WalletDigest(const class UPlayerResourceManager& Manager);
	uint64 BeforeSelection = 0;
	FVector InitialCamera = FVector::ZeroVector;

	void Install();
	void Step(FRTSMatchStart& Start);
	void SendVoice(FRTSMatchStart& Start);
	void Observe(FRTSMatchStart& Start, const FOwnerFrame& Frame);
	void Summary(FRTSMatchStart& Start);
	void Drive(FRTSMatchStart& Start, ACPPController& Controller);
	void Gap(ERTSControl Kind, FRTSStartWire& Body);
	static FRTSOwnerSmoke* Get(const UObject* Context);
};
