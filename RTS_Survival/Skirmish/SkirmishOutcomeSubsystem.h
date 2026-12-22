// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "SkirmishOutcomeSubsystem.generated.h"

struct FSkirmishResolvedPlayer;

/** @brief One player the skirmish outcome watches: its game player number, relation team and whether it is the human. */
struct FSkirmishOutcomePlayerSetup
{
	int32 Player = INDEX_NONE;
	int32 Team = INDEX_NONE;
	bool bIsHuman = false;
};

/** @brief How the watched skirmish match stands. */
enum class ESkirmishOutcome : uint8
{
	NotWatching,
	Running,
	Victory,
	Defeat
};

/**
 * @brief Decides who wins a skirmish match.
 * - A player is knocked out once it owns no production for KnockoutConfirmSeconds: no nomadic vehicle (German HQ,
 *   factories and their trucks, packed or deployed), no Soviet production building (assembly yard, barracks, factory,
 *   refinery, research center, crane, air control tower, air drop field, outpost) and no Soviet expansion truck.
 *   Pits, bunkers, walls and units do not keep a player in. A player is only judged once it has owned production
 *   (the Soviet AI starts with nothing built, the human HQ spawns after the profile loads), or after
 *   UnarmedKnockoutSeconds without ever owning any.
 * - A knocked-out AI's controller is removed (the Soviet planner builds from points without a building), and after
 *   SelfDestructWarningSeconds everything it still owns blows up in a staggered chain.
 * - The human knocked out: defeat, even while an AI ally stands. Only the human's team left: victory.
 * - The end pans the camera to the last production that fell, plays the HQ loss announcer line when the human's last
 *   production was its HQ, then shows the mission manager's end screen.
 * USkirmishMatchSubsystem starts it for a lobby match; tests start it with StartWatching.
 */
UCLASS()
class USkirmishOutcomeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/** @brief Starts judging these players (a lobby match passes its resolved players). */
	void StartWatchingResolvedPlayers(const TArray<FSkirmishResolvedPlayer>& Players);

	/** @brief Starts judging these players; a second call replaces the first while the match has not ended. */
	void StartWatching(const TArray<FSkirmishOutcomePlayerSetup>& Players);

	/**
	 * @brief Watches the players of a match between two PCs. Knocked-out players still lose what they have left, but the
	 * caller decides who has won and shows it.
	 * @param Players All players of the match.
	 * @param OnKnockedOut Called with the players that fell in one check.
	 */
	void StartWatchingForNetwork(const TArray<FSkirmishResolvedPlayer>& Players,
	                             TFunction<void(const TArray<int32>&)> OnKnockedOut);

	/** @brief Knocks a watched player out at once: its person left the match. */
	void Forfeit(int32 Player);

	/** @return Whether the actor keeps its owner in the match (see the class comment); false for dead actors. */
	static bool GetIsProductionAsset(AActor* Actor);

	/** @return The living production of a player, from the game unit manager's registry. */
	TArray<AActor*> GetProductionAssets(int32 Player) const;

	/** @return Living actors with health that the player owns: what a self-destruct chain still has to destroy. */
	TArray<AActor*> GetLivingOwnedActors(int32 Player) const;

	ESkirmishOutcome GetOutcome() const { return M_Outcome; }
	bool GetIsPlayerKnockedOut(int32 Player) const;
	bool GetIsPlayerArmed(int32 Player) const;
	bool GetIsSelfDestructRunning(int32 Player) const;
	/** How often the end screen was requested; a match ends once. */
	int32 GetEndScreenRequestCount() const { return M_EndScreenRequests; }

private:
	struct FWatchedPlayer
	{
		FSkirmishOutcomePlayerSetup Setup;
		bool bArmed = false;
		bool bKnockedOut = false;
		// World time the player was first seen without production; negative while it has some.
		double EmptySince = -1.0;
		FVector LastProductionLocation = FVector::ZeroVector;
		bool bHasLastProductionLocation = false;
		// Whether the last production seen was the German HQ (picks the defeat announcer line).
		bool bLastProductionWasHQ = false;
	};

	struct FSelfDestructChain
	{
		int32 Player = INDEX_NONE;
		TArray<TWeakObjectPtr<AActor>> Pending;
		double NextRescanAt = 0.0;
		double StartedAt = 0.0;
		int32 EmptyRescans = 0;
		int32 Destroyed = 0;
	};

	TArray<FWatchedPlayer> M_Players;
	// Only set for a match between two PCs.
	TFunction<void(const TArray<int32>&)> M_OnKnockedOut;
	TArray<FSelfDestructChain> M_Chains;
	ESkirmishOutcome M_Outcome = ESkirmishOutcome::NotWatching;
	double M_WatchStartedAt = 0.0;
	int32 M_EndScreenRequests = 0;
	FTimerHandle M_CheckTimer;
	FTimerHandle M_ChainTimer;
	FTimerHandle M_EndScreenTimer;

	FWatchedPlayer* FindWatchedPlayer(int32 Player);
	const FWatchedPlayer* FindWatchedPlayer(int32 Player) const;

	void CheckPlayers();
	void UpdatePlayer(FWatchedPlayer& Watched, double Now);
	void KnockOut(FWatchedPlayer& Watched);
	void StopAIController(int32 Player) const;
	/** @param KnockedOutNow The players knocked out in this check; each AI among them starts its chain. */
	void EvaluateMatchEnd(const TArray<int32>& KnockedOutNow);

	void StartSelfDestruct(int32 Player, float DelaySeconds);
	void ScheduleChainTick();
	void TickChains();
	void RescanChain(FSelfDestructChain& Chain, double Now) const;
	void DestroyForSelfDestruct(AActor& Actor) const;

	void BeginMatchEnd(bool bVictory, const FWatchedPlayer& Focus);
	void PanCameraTo(const FVector& Location) const;
	void ShowEndScreen(bool bVictory);

	double GetNow() const;
};
