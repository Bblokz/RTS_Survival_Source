#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "Engine/World.h"
#include "UObject/ObjectKey.h"

namespace BerlinCheck
{
	constexpr uint8 Host = RTSLobby::Host;
	constexpr uint8 Guest = RTSLobby::Guest;
	constexpr uint8 Both = Host | Guest;
	constexpr uint32 Second = 1000;
	constexpr int32 Harvesters = 2;
	constexpr int32 SupplyTrips = 2 * CoopBerlin::Seats;
}

struct FBerlinFrame
{
	UWorld& World;
	FCoopMatchContext& Context;
	const FRTSCoopMatchSetup& Setup;
	ARTSNetStateChannel& Stream;
	const FCoopMissionReader& Reader;
	const FCoopRow& Match;

	const FCoopRow* Row(ECoopRow Kind, uint32 Id) const;
	bool Active(EBerlinStage Stage) const;
	uint32 Progress(EBerlinStage Stage) const;
	double Time() const;
};

struct FBerlinWallet
{
	bool bInitial = false;
	bool bIncome = false;
	TSet<FObjectKey> Loaded;
};

/** @brief Retain observations across ticks without keeping world objects alive. */
struct FBerlinRun : TSharedFromThis<FBerlinRun>
{
	FString Scenario;
	FString Run;
	FString Directory;
	FString Side;
	TArray<FString> Steps;
	TSet<FString> Passed;
	TMap<uint8, FBerlinWallet> Wallets;
	TMap<uint32, bool> Requests;
	TMap<uint64, FVector> PatrolOrigins;
	TMap<uint64, FVector> ArmyOrigins;
	/** Since when (host ms) an army unit has stood outside the Soviet home during the quiet phase. */
	TMap<uint64, uint32> ArmyAwaySince;
	TArray<uint32> Trips;
	/** Supply capture the last truck belonged to, and the truck's turn within that capture. */
	uint32 TripGeneration = 0;
	/** Last relay state line logged, so it is written only when it changes. */
	FString LastRelayState;
	int32 TripTurn = 0;
	FString LastSupplyState;
	// The guest soldier last sent to the crane.
	TWeakObjectPtr<const AActor> SupplyVisitor;
	double SupplyGapSeconds = 0;
	bool bSupplyStarted = false;
	bool bLastTruckLoaded = false;
	TMap<uint8, TSet<FObjectKey>> RewardsSeen;
	FDelegateHandle Feedback;
	double Waiting = 0;
	/** @return Extra seconds of war before the relay is taken, from -BerlinHoldWarMinutes. For long performance runs. */
	static double HoldWarSeconds();
	/** @brief Host only, with -BerlinHoldWarMinutes: heals both HQs, so an undefended base cannot end the run. */
	static void KeepHeadquartersAlive(UWorld& World);
	/** @brief Host only, during that hold: gives both sides a fighting unit a minute, sent to its own front. */
	void FeedWar(UWorld& World);
	int32 WarUnits = 0;
	/** @return With -BerlinRepeat: that hold tests the second heavy battalion and the trains after the last wave. */
	static bool IsRepeatAsked();
	/** @brief Host only. Ends once both work, or with the hold. */
	void RepeatWar(const FBerlinFrame& Frame);
	void RepeatBattalion(const FBerlinFrame& Frame);
	void RepeatTrains(const FBerlinFrame& Frame);
	/** @brief Host only: destroys the Forge station and waits for the tanks the Soviets drop round it. */
	void RepeatForge(const FBerlinFrame& Frame);
	bool bForgeDestroyed = false;
	TMap<uint64, double> BattalionSpawns[2];
	double RailCutAt = 0;
	uint32 TrainsAtCut = 0;
	double ExitAt = 0;
	/** Ensures raised before this side's match began (for the guest of a Return case: in the main menu between). */
	int32 EnsuresBefore = 0;
	double SampleAt = 0;
	uint32 Opened = 0;
	uint32 Skip = 0;

	uint32 LastAction = 0;
	uint32 FirstReward = 0;
	int32 Index = 0;
	int32 Kills = 0;
	bool bHost = false;
	bool bFailed = false;
	bool bSent = false;
	uint32 BuildRequest = 0;
	bool bBuildAccepted = false;
	bool bRunner = false;
	bool bPatrolMoved = false;
	bool bLeft = false;
	bool bVariantsAsked = false;
	// Owner last logged per unit; a guest copy can show up a moment before its owner does.
	TMap<FObjectKey, int32> VariantsSeen;

	void Begin(const FBerlinFrame& Frame);
	void Plan();
	/** @return Whether this guest world replaced an earlier one, or the host already took its guest back. */
	bool Returned(const FBerlinFrame& Frame) const;
	void Resume();
	void Return(const FBerlinFrame& Frame);
	/** @return Whether the host still triggers what -NetSmokeGuestView compares. */
	bool GuestViewRuns(const FBerlinFrame& Frame) const;
	void Tick(const FBerlinFrame& Frame);
	void Observe(const FBerlinFrame& Frame);
	void Film(const FBerlinFrame& Frame);
	void Vote(const FBerlinFrame& Frame) const;
	void Check(const FString& Name, bool bPass, const FString& Detail = FString());
	void End(bool bSuccess);
	void Orders(const FBerlinFrame& Frame);
	void Construction(const FBerlinFrame& Frame);
	/**
	 * @brief Distinguish authoritative refusal from a local failure to build the order.
	 * @param World World broadcasting the receipt.
	 * @param Intent Submitted movement or construction request.
	 * @param Result Final host verdict or pending notification.
	 */
	void Receipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result);
	void Opening(const FBerlinFrame& Frame, uint8 Owner);
	void Story(const FBerlinFrame& Frame);
	void War(const FBerlinFrame& Frame);
	void ClearCraneGuards(const FBerlinFrame& Frame);
	/** @brief Host: defeats Soviet units that stand near the crane while the guest captures it (Supply case). */
	void ClearCraneCircle(const FBerlinFrame& Frame, const FVector& Centre, float CaptureRadius, float FireMarginCm = 2500.f);
	void Supply(const FBerlinFrame& Frame);
	void Rewards(const FBerlinFrame& Frame);
	void Relay(const FBerlinFrame& Frame);
	/** With a saved lobby profile: log on both sides which version of its unit each player gets. */
	void Variants(const FBerlinFrame& Frame);
	void Loss(const FBerlinFrame& Frame);
	bool Ready(const FString& Step) const;
	/**
	 * @brief Keep the guest on the actual host capture frame when a hitch skips the planned time.
	 * @param Step Determines the host settling interval.
	 * @param TimeFile Rendezvous file shared by the two peers for this step.
	 * @param Now Host frame stamp or guest render stamp, in host seconds.
	 * @return Whether this peer should capture its current frame.
	 */
	bool IsSnapshotDue(const FString& Step, const FString& TimeFile, double Now);
	void Synchronize(const FBerlinFrame& Frame);
	void Snapshot(const FBerlinFrame& Frame, const FString& Step) const;
	void Advance();
};
#endif
