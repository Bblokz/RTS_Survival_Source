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
	TArray<uint32> Trips;
	TMap<uint8, TSet<FObjectKey>> RewardsSeen;
	FDelegateHandle Feedback;
	double Waiting = 0;
	double ExitAt = 0;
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
	void Supply(const FBerlinFrame& Frame);
	void Rewards(const FBerlinFrame& Frame);
	void Relay(const FBerlinFrame& Frame);
	/** With a saved lobby profile: log on both sides which version of its unit each player gets. */
	void Variants(const FBerlinFrame& Frame);
	void Loss(const FBerlinFrame& Frame);
	bool Ready(const FString& Step) const;
	void Synchronize(const FBerlinFrame& Frame);
	void Snapshot(const FBerlinFrame& Frame, const FString& Step) const;
	void Advance();
};
#endif
