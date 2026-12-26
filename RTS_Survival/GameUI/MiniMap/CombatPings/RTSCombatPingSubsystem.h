// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "RTSCombatPingSubsystem.generated.h"

class URTSCombatPingSettings;
class URTSComponent;

struct FRTSCombatPing
{
	FVector M_WorldLocation = FVector::ZeroVector;
	// Real time, so pings last as long on screen at any game speed.
	double M_SpawnRealTimeSeconds = 0.0;
	// Points out a place instead of a hit; it never holds back the pings of real hits.
	bool bM_IsNotice = false;
};

namespace RTSReinforcementsPingConstants
{
	// Also the default of UMissionBase::ShowReinforcementsOnMiniMap; UFUNCTION defaults must be literals.
	constexpr float DefaultDurationSeconds = 5.f;
}

/** What an arrival circle announces; decides its label and colour. */
enum class ERTSArrivalPingKind : uint8
{
	// Player reinforcements arrive.
	Reinforcements,
	// An enemy world division enters the mission map (UMissionDivisionEntryDirector).
	EnemyDivision
};

struct FRTSReinforcementsPing
{
	ERTSArrivalPingKind M_Kind = ERTSArrivalPingKind::Reinforcements;
	FVector M_WorldLocation = FVector::ZeroVector;
	double M_SpawnRealTimeSeconds = 0.0;
	float M_DurationSeconds = 0.f;
};

/** The order a map click gave; decides the word in its ring. */
enum class ERTSMapOrderKind : uint8
{
	Move,
	// The rally point of the selected trainers moved.
	RallyPoint
};

struct FRTSMapOrderPing
{
	ERTSMapOrderKind M_Kind = ERTSMapOrderKind::Move;
	FVector M_WorldLocation = FVector::ZeroVector;
	double M_SpawnRealTimeSeconds = 0.0;
};

/**
 * @brief Collects hits on player units and turns them into a few map pings: hits near a recent ping, too soon after
 * the last one or beyond the visible cap are dropped. UHealthComponent reports hits; UW_MiniMap draws the pings.
 */
UCLASS()
class URTSCombatPingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/** Called on every hit a unit takes; only player units under the throttle limits create a ping. */
	void ReportUnitHit(const URTSComponent& HitUnitRTSComponent);

	/** @return True if a ping was created; false when the throttle dropped it. */
	bool TryAddPing(const FVector& WorldLocation);

	/**
	 * @brief Review tooling (UI snapshots): places a ping past the throttle so a capture shows a chosen moment.
	 * @param WorldLocation Where the ping shows.
	 * @param AgeNowSeconds Age the ping has right now; negative starts it later.
	 */
	void AddPreviewPing(const FVector& WorldLocation, const float AgeNowSeconds);

	/** Flashes at a place that the player should look at. Neither throttled nor counted when a real hit wants a ping. */
	void AddNoticePing(const FVector& WorldLocation);

	/**
	 * @brief Asks about the hits themselves, before any throttle and also with the pings turned off.
	 * @param Player Whose units and buildings; on the host of a network match any player.
	 * @param Place Middle of the area, in world units.
	 * @param RadiusCm Size of the area.
	 * @param WithinSeconds How long ago the hit may be, in time of the match, which a pause stops; at most HitMemorySeconds.
	 * @return Whether something of the player was hit there.
	 */
	bool GetWasHitNear(const int32 Player, const FVector2D& Place, const double RadiusCm, const double WithinSeconds) const;
	/** @return What was hit last of what GetWasHitNear asks about, or null when that is gone: a soldier, vehicle or building. */
	AActor* FindHitNear(const int32 Player, const FVector2D& Place, const double RadiusCm, const double WithinSeconds) const;

	/** What is known about the last attack on a unit. */
	struct FAttack
	{
		// The squad of a soldier. Null when it is gone, or when nobody has said who it was, like a mine.
		TWeakObjectPtr<AActor> M_Attacker;
		// Its display name, unit and player, also when it is gone by now.
		FString M_AttackerName;
		FTrainingOption M_AttackerUnit;
		int32 M_AttackerPlayer = INDEX_NONE;
		// Where the attacker was; unset without one.
		TOptional<FVector2D> M_AttackerPlace;
		double M_MatchSeconds = 0.0;
	};

	/**
	 * @param HitUnit A vehicle, building or squad controller; it can be gone by now.
	 * @return The last attack on it whose attacker is known, or null.
	 */
	const FAttack* FindLastAttack(const TObjectKey<AActor>& HitUnit) const { return M_LastAttacks.Find(HitUnit); }

	/** A squad goes on as another actor, for example with a gun that it has manned: what is known about the attacks stays. */
	void HandleReplaced(const AActor& Old, AActor& New);

	// How long hits are remembered at least.
	static constexpr double HitMemorySeconds = 30.0;

	// Holds pings still visible and ones that only keep their area quiet; check the age before drawing.
	const TArray<FRTSCombatPing>& GetPings() const { return M_Pings; }

	/**
	 * @brief Shows a "Reinforcements" circle on the minimap and tactical map; never throttled like combat pings.
	 * @param WorldLocation Where the reinforcements arrive.
	 * @param DurationSeconds Real seconds the circle stays on the map.
	 */
	void AddReinforcementsPing(const FVector& WorldLocation, const float DurationSeconds);

	/** Shows an "Enemy Division" circle where an enemy world division enters the map, for the settings' duration. */
	void AddEnemyDivisionPing(const FVector& WorldLocation);

	// May hold expired pings until the next add; check the age against the duration before drawing.
	const TArray<FRTSReinforcementsPing>& GetReinforcementsPings() const { return M_ReinforcementsPings; }

	/** Shows where the local player gave an order on the minimap or tactical map; replaces the previous order's ring. */
	void ShowMapOrder(const ERTSMapOrderKind Kind, const FVector& WorldLocation);

	// The latest map order only. Stays set after its ring faded; check the age before drawing.
	const TOptional<FRTSMapOrderPing>& GetLatestMapOrder() const { return M_LatestMapOrder; }

	double GetRealTimeSeconds() const;
	/** @return The clock of the remembered hits and attacks. It stands still while the game is paused. */
	double GetMatchSeconds() const;

private:
	TArray<FRTSCombatPing> M_Pings;

	TArray<FRTSReinforcementsPing> M_ReinforcementsPings;

	TOptional<FRTSMapOrderPing> M_LatestMapOrder;

	double M_LastPingRealTimeSeconds = -DBL_MAX;

	// Real time of each player unit's last hit. Kept apart from the unit's in-combat flag, which firing also sets,
	// so a unit that shoots back still pings when it comes under fire.
	TMap<TWeakObjectPtr<const URTSComponent>, double> M_LastHitSecondsPerUnit;

	struct FHitRecord
	{
		FVector2D M_Place = FVector2D::ZeroVector;
		double M_MatchSeconds = 0.0;
		TWeakObjectPtr<AActor> M_Unit;
	};

	// The last hit in each square of the map, by player and square: a fight at the front does not hide one at the base.
	TMap<FIntVector, FHitRecord> M_LastHits;

	void RecordHit(const URTSComponent& HitUnitRTSComponent);

	// By the unit that was hit, for a soldier by the squad.
	TMap<TObjectKey<AActor>, FAttack> M_LastAttacks;

	void RecordAttack(AActor& HitUnit, const double NowSeconds);
	/** Notes who the attacker is; asked for every hit, so it does nothing when that is known. */
	static void NoteAttacker(FAttack& Attack, AActor& Attacker);

	bool GetWasUnitHitRecently(const URTSComponent& HitUnitRTSComponent, const double NowSeconds,
	                           const URTSCombatPingSettings& Settings) const;

	void RemoveStaleUnitHitRecords(const double NowSeconds, const URTSCombatPingSettings& Settings);

	void RemoveExpiredPings(const double NowSeconds, const URTSCombatPingSettings& Settings);

	void AddArrivalPing(const ERTSArrivalPingKind Kind, const FVector& WorldLocation, const float DurationSeconds);

	bool GetIsAreaSuppressed(const FVector& WorldLocation, const double NowSeconds,
	                         const URTSCombatPingSettings& Settings) const;

	int32 GetVisiblePingCount(const double NowSeconds, const URTSCombatPingSettings& Settings) const;
};
