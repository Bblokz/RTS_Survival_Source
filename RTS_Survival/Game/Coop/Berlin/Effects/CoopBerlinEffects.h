#pragma once

#include "CoopAttackMarker.h"
#include "CoopPatrolMarker.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

class ACoopBerlinBindings;
class ACoopMissionManager;
class ASquadController;
struct FCoopMatchContext;
struct FCoopMissionPicture;
struct FPlayerAirDropPayload;

/** @brief Use the placed box in its local frame or a horizontal circle around a plain marker. */
struct FCoopForecourt
{
	FTransform Transform = FTransform::Identity;
	FVector Extent = FVector::ZeroVector;

	bool Contains(const FVector& Location) const;
};

/** @brief Keep the grant ledger and sampling deadlines independent of link generations. */
struct FCoopEffectState
{
	bool Queue(uint32 Grant, uint32 Owner);
	using FSubmit = TFunctionRef<bool(EBerlinGrant, uint8, bool)>;
	/**
	 * @brief Keep each accepted flight or ground squad out of later retries.
	 * @param Submit Synchronous submission by grant, seat and cargo selection.
	 * @param OnlyGrant Newly awarded grant or zero for all pending deliveries.
	 * @return Bit mask of grants failing for the first time.
	 */
	uint32 SubmitPending(FSubmit Submit, uint32 OnlyGrant = 0);
	/**
	 * @brief Let a first loss reveal the station even when neither seat can see it.
	 * @param Frame Facts merged by the mission session.
	 * @param State Stage at the time of the combat observation.
	 */
	static void PrepareForge(FBerlinMissionFrame& Frame, ECoopStageState State);
	/**
	 * @brief Keep cellar intelligence independent of patrol lifetime and runner visibility.
	 * @param Points Authored locations in world space.
	 * @param Icon Catalogue entry carrying the minimap brush.
	 * @param Markers Public points sharing the high end of the marker ID range.
	 */
	static void AppendMarkers(const TArray<FVector>& Points, EBerlinCue Icon, TArray<FCoopRow>& Markers);
	static uint8 RailOwner(int32 CommandOwner);
	bool Due(uint32 Now);
	static int32 RemovedGuns(int32 Available, uint32 Requested);

private:
	struct FDelivery
	{
		uint8 Owner = 0;
		bool bPrimaryPending = false;
		bool bCargoPending = false;
		bool bReported = false;
	};

	// Owner stays reserved after submission so journal replays cannot redeliver.
	FDelivery M_Deliveries[uint32(EBerlinGrant::Train) + 1];
	uint64 M_NextSample = 0;
};

namespace CoopBerlinRewards
{
	FPlayerAirDropPayload Forge(ERTSGameDifficulty Difficulty, uint8 Owner);
	FPlayerAirDropPayload Train(bool bStrike, uint8 Owner);
	/**
	 * @brief Use the beneficiary's ability manager even when the host ordered the delivery.
	 * @param World Host simulation.
	 * @param Grant Forge relief or HQ airlift.
	 * @param Owner Seat selected by the mission ledger.
	 * @param bCargo Select the vehicle flight independently of the glider or parachutes.
	 * @return True when this flight was submitted.
	 */
	bool Deliver(UWorld& World, EBerlinGrant Grant, uint8 Owner, bool bCargo);
}

/** @brief Bind only on the released host. Sampling and dispatch share one simulation clock. */
struct FCoopBerlinEffects
{
	/**
	 * @brief Share the alarm geometry and attach listeners before the first host step.
	 * @param Context Released host services and target identities.
	 * @param Root Frozen map references.
	 * @return False when a required placement cannot supply its event.
	 */
	bool Bind(FCoopMatchContext& Context, const ACoopBerlinBindings& Root);
	void Close();
	/**
	 * @brief Apply committed operations without waiting on stage graphs.
	 * @param Manager Authority that owns this match.
	 * @param Effect Journal transition and economic recipient.
	 */
	void Dispatch(ACoopMissionManager& Manager, const FBerlinEffect& Effect);
	void Sample(FCoopMatchContext& Context);
	/**
	 * @brief Rebuild the viewer's archive after a link replacement.
	 * @param Manager Holds the local notification history.
	 * @param Picture Filtered cues and durable rewards.
	 */
	static void PresentLore(ACoopMissionManager& Manager, const FCoopMissionPicture& Picture);

private:
	struct FRally
	{
		TWeakObjectPtr<ASquadController> Squad;
		FVector Destination;
		uint8 Owner;
	};

	FCoopEffectState M_State;
	FCoopForecourt M_Forecourt;
	FVector M_ForgeCentre = FVector::ZeroVector;
	FTransform M_Hospital = FTransform::Identity;
	TArray<FRally> M_Rallies;
	TArray<TWeakObjectPtr<AActor>> M_Entrants;
	TArray<FCoopRow> M_RouteMarkers;
	bool bM_Reveal = false;
	// A defender can die between polls before its combat flag is observed.
	int32 M_PreviousDefenders = 0;
	bool bM_Engaged = false;
	TMap<TWeakObjectPtr<AActor>, FDelegateHandle> M_Delegates;
	// Death can invalidate the actor before the next sample. Keep the stable mission keys.
	TMap<uint64, uint8> M_RailEvents;
	TSet<uint64> M_DestroyedTargets;
	// Hold only spatial facts between polls. One-shot events still drain every step.
	FBerlinMissionFrame M_Occupancy;
	FCoopPatrolMarker M_PatrolMarkers[FCoopPatrolMarker::Count];
	void SamplePatrolMarkers(FCoopMatchContext& Context);
	FCoopAttackMarkers M_AttackMarkers;
	FCoopPatrolMarker M_RunnerMarker;
	void SampleAttackMarkers(FCoopMatchContext& Context);
	/** @brief Show the runners' shared arrow as solo does, even while the fog hides each of them. */
	void SampleRunnerMarker(FCoopMatchContext& Context);

	void CacheRoutes(const FCoopMatchContext& Context, const ACoopBerlinBindings& Root);
	bool CrewEngaged(const FCoopMatchContext& Context);
	void GrantReward(UWorld& World, const FBerlinEffect& Effect);
	/**
	 * @brief Retry rejected deliveries on the host simulation clock.
	 * @param World Released listen server.
	 * @param OnlyGrant Newly scheduled grant or zero for the periodic retry.
	 */
	void SubmitRewards(UWorld& World, uint32 OnlyGrant = 0);
	/**
	 * @brief Preserve objective progress when a target disappears between samples.
	 * @param Manager Delegate lifetime owner.
	 * @param Actor Bound salvage site or destructible target.
	 * @param Identity Stable key from the match facts.
	 * @return False for an unsupported placement.
	 */
	bool BindTarget(ACoopMissionManager& Manager, AActor& Actor, uint64 Identity);
	void Observe(FCoopMatchContext& Context);
	void ObserveRoster(ACoopMissionManager& Manager, uint8 Owner);
	/**
	 * @brief Defer alarm delivery until the roster views have expired.
	 * @param Manager Stage geometry for this match.
	 * @param Unit Current roster entry.
	 * @param Owner Seat of the roster.
	 * @param bInfantry Whether the unit counts for relay occupation.
	 */
	void ObserveUnit(ACoopMissionManager& Manager, AActor* Unit, uint8 Owner, bool bInfantry);
	/**
	 * @brief Resolve the recipient's squad class before owner registration.
	 * @param World Host simulation.
	 * @param Grant Ground reward selecting spawn and rally.
	 * @param Owner Economic seat.
	 * @return True when the squad was created.
	 */
	bool SpawnSquad(UWorld& World, EBerlinGrant Grant, uint8 Owner);
	void Rally();
};
