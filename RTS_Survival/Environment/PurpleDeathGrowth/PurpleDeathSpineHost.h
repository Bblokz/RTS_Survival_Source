// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathAttackMoves.h"
#include "PurpleDeathSpine.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

class AActor;
class APurpleDeathTarget;
class UPurpleDeathGrowthSubsystem;
struct FPurpleDeathBody;
struct FPurpleDeathSpineNumbers;

/**
 * @brief Decides on the host when and where a spine comes, what it hurts, and how much health the root spines give their
 * nest. Everything it decides goes out as a row; it only runs while the growth is dangerous.
 */
class FPurpleDeathSpineHost
{
public:
	/** Something of the growth that can be shot. */
	struct FAim
	{
		FVector Place = FVector::ZeroVector;
		// See GetNestKey; a spine has its id.
		uint32 Key = 0;
	};

	/** A vehicle or squad that is hostile to the growth. */
	struct FShooter
	{
		TWeakObjectPtr<AActor> Unit;
		FVector Place = FVector::ZeroVector;
		float RangeCm = 0.f;
		EPurpleDeathOrders Orders = EPurpleDeathOrders::None;
		// Keys of what stands behind a wall for this one: its shells would not arrive.
		TArray<uint32, TInlineAllocator<8>> Blocked;
		// Its main gun shoots at something, even if that is a wall. See FPurpleDeathAttackMoves::GetIsBusy.
		bool bHasTarget = false;

		bool GetIsInRange(const FVector& Point) const { return FVector::DistSquared(Place, Point) <= FMath::Square(RangeCm); }
		bool GetReaches(const FAim& Aim) const { return GetIsInRange(Aim.Place) && not Blocked.Contains(Aim.Key); }
		bool GetReachesAny(const TConstArrayView<FAim> Aims) const
		{
			return Aims.ContainsByPredicate([this](const FAim& Aim) { return GetReaches(Aim); });
		}
	};

	static uint32 GetNestKey(const uint8 Source) { return 0x10000u + Source; }

	void Tick(UPurpleDeathGrowthSubsystem& Growth);
	void Reset();
	// Takes every target away without a death.
	void RemoveTargets(UPurpleDeathGrowthSubsystem& Growth);
	/** @brief The target of a standing spine was shot. */
	void OnTargetDied(UPurpleDeathGrowthSubsystem& Growth, uint16 Id);
	APurpleDeathTarget* FindTarget(uint16 Id) const;
	/** @return How far a scythe hits, without the half width of the unit. */
	static float GetScytheReachCm(const FPurpleDeathSpineNumbers& Numbers, bool bIsRoot);
	int32 GetNumTargets() const { return M_Targets.Num(); }
	/** @brief Every nest and spine can be found by the automatic search again. */
	void OfferAll(const UPurpleDeathGrowthSubsystem& Growth) const;
	/**
	 * @brief Units that choose for themselves take the nearest target; a nest behind its roots would eat all their shells.
	 * @param bHasRoot Whether a root of this nest can be shot.
	 * @param NumReachNest Hostile units that have the nest in range.
	 * @param NumReachRoot How many of these have a root in range too.
	 * @param NumLeftIdle How many have no order and no root in range: they do not drive on to one.
	 * @return Whether the nest lets itself be found.
	 */
	static bool GetMustOfferNest(bool bHasRoot, int32 NumReachNest, int32 NumReachRoot, int32 NumLeftIdle);
	/**
	 * @brief Free spines stay out of the search while units that choose for themselves fight the nest these belong to.
	 * @param Aims What can be shot of this nest: itself while it is offered, and its joined roots.
	 * @return Whether such a unit reaches one of them.
	 */
	static bool GetIsFought(TConstArrayView<FAim> Aims, TConstArrayView<FShooter> Shooters);
	/**
	 * @return Whether this unit chooses for itself, has no target, and reaches this spine and nothing of its nest. For its sake the
	 * spine is offered, for all, as the list is one. Once it has taken it the spine hides again, and only this unit stays on it.
	 */
	static bool GetNeedsSpine(const FShooter& Shooter, const FAim& Spine, TConstArrayView<FAim> Aims);
	/** @return The first unit that needs this spine. */
	static const FShooter* FindWithoutAim(const FAim& Spine, TConstArrayView<FAim> Aims, TConstArrayView<FShooter> Shooters);
	/** @return Units that choose for themselves and reach one of these: they can leave a hidden target without standing idle. */
	static TArray<AActor*> FindWithAim(TConstArrayView<FAim> Aims, TConstArrayView<FShooter> Shooters);
	/** @return Whether a nest of this half width stands in the way of a shell on a root. */
	static bool GetIsNestBetween(const FVector& Gun, const FVector& Nest, const FVector& Foot, float HalfWidthCm);
	/** @return Whether this root shields its nest already. Before its cord joins, a shell on the nest is worth more. */
	static bool GetHidesNest(const FPurpleDeathSpine& Spine, float Time);
	/** @return Middle of the widest gap between these directions, in degrees; there has to be at least one. */
	static float GetWidestGap(TArray<float> Angles);
#if RTS_WITH_MAP_TESTS
	/** @brief One spine now and here, a tusk at the vehicle that stands here. */
	void GrowForTest(UPurpleDeathGrowthSubsystem& Growth, EPurpleDeathSpineKind Kind, const FVector& Place);
	/** @brief As if so many units stood near every nest; INDEX_NONE counts the real ones again. */
	void SetNumAttackersForTest(const int32 NumUnits) { M_NumAttackersForTest = NumUnits; }
	/** @brief As if these stood there instead of the real ones, from the next look on; an empty list takes the real ones again. */
	void SetShootersForTest(const TArray<FShooter>& Shooters) { M_ShootersForTest = Shooters; }
	/** @brief These can be hurt too, as soldiers; no lancet comes for them. */
	void SetVictimsForTest(const TArray<AActor*>& Units, int32 OnlyAttacker);
#endif
	// Hits dealt by each kind, for the tests.
	int32 GetNumHits(EPurpleDeathSpineKind Kind) const { return M_NumHits[int32(Kind)]; }
	bool GetIsUnlocked(const UPurpleDeathGrowthSubsystem& Growth, EPurpleDeathSpineKind Kind) const;

private:
	/** A soldier or a vehicle, looked up a few times per second. */
	struct FVictim
	{
		TWeakObjectPtr<AActor> Unit;
		int32 Player = 0;
		bool bIsVehicle = false;
		// Half length and half width of a vehicle's hull.
		FVector2D HalfSize = FVector2D::ZeroVector;
		// Whose cover it stands in or beside.
		uint8 Source = PurpleDeath::NoSource;
	};

	struct FRegrow
	{
		float Time = 0.f;
		uint8 Source = PurpleDeath::NoSource;
		bool bIsRoot = false;
	};

	struct FPlan
	{
		float NextLancet = 0.f;
		float NextTusk = 0.f;
		float NextStanding = 0.f;
		float NextRoot = 0.f;
		// Of the nest these numbers belong to.
		float OpenTime = -1.f;
		int32 NumRootsGrown = 0;
		float NextReturn = 0.f;
		float NextAmbush = 0.f;
		// To see that the nest is being hit.
		float LastHealth = 0.f;
		float LastRootHealth = 0.f;
		float HitTime = -PurpleDeath::Never;
		// Clenches that have been answered with emergency roots, how many of the last are still to come, and until when they may.
		int32 NumWaves = 0;
		int32 NumEmergencyRoots = 0;
		float EmergencyUntil = 0.f;
		// The vehicle or squad the last one came for; the next comes for another.
		TWeakObjectPtr<AActor> LastAmbushed;
	};

	/** A needle on its way. Whom it hits is decided at the throw, the damage lands when it arrives. */
	struct FFlyingNeedle
	{
		float HitTime = 0.f;
		uint16 Id = 0;
		FVictim Victim;
	};

	/** The blade of a scythe on its way through the arc. */
	struct FSweep
	{
		// Seconds of the attack up to which it has been looked at.
		float Done = 0.f;
		TArray<TWeakObjectPtr<AActor>, TInlineAllocator<8>> Struck;
		// Squads that this blow has thrown flat: their other men follow when the blade reaches them.
		TArray<TWeakObjectPtr<AActor>, TInlineAllocator<4>> Thrown;
	};

	TArray<FFlyingNeedle> M_Needles;
	TMap<uint16, FSweep> M_Sweeps;
	TArray<FVictim> M_Victims;
	// Of the last look, like the victims.
	TArray<FShooter> M_Shooters;

	/** Whether a unit can hit a target, as it was at this time. */
	struct FLine
	{
		float Time = 0.f;
		bool bIsFree = true;
	};
	TMap<TPair<TWeakObjectPtr<AActor>, uint32>, FLine> M_Lines;
	FPurpleDeathAttackMoves M_AttackMoves;
	// For whom a free spine came back into the list: they stay on it until it is dead, also when it hides from the others.
	TMap<uint16, TArray<TWeakObjectPtr<AActor>>> M_SpineTakers;
	TArray<FRegrow> M_Regrows;
	FPlan M_Plans[PurpleDeath::MaxSources];
	TMap<uint16, TWeakObjectPtr<APurpleDeathTarget>> M_Targets;
	TMap<TWeakObjectPtr<AActor>, float> M_LastTusk;
	int32 M_NumHits[int32(EPurpleDeathSpineKind::Count)] = {};
	float M_NextLook = 0.f;
	float M_NextPlan = 0.f;
	uint16 M_NextId = 1;
#if RTS_WITH_MAP_TESTS
	int32 M_NumAttackersForTest = INDEX_NONE;
	TArray<FShooter> M_ShootersForTest;
	TArray<FVictim> M_VictimsForTest;
	// Id of the one spine that may attack, INDEX_NONE for all.
	int32 M_OnlyAttackerForTest = INDEX_NONE;
#endif

	void CollectVictims(UPurpleDeathGrowthSubsystem& Growth);
	void AddVictim(UPurpleDeathGrowthSubsystem& Growth, AActor& Unit, int32 Player, bool bIsVehicle);
	uint8 FindCoverBeside(const UPurpleDeathGrowthSubsystem& Growth, const FVector& Location, float Radius) const;

	void PlanBody(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body);
	/** @brief A nest that is hit sends free scythes up beside whoever stands in its cover. */
	void PlanAmbush(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body);
	bool TryAmbush(UPurpleDeathGrowthSubsystem& Growth, uint8 Source);
	bool GetIsAmbushSpot(const UPurpleDeathGrowthSubsystem& Growth, const FVector2D& Spot, const FVector& Unit, uint8 Source) const;
	int32 CountAmbushers(const UPurpleDeathGrowthSubsystem& Growth, uint8 Source) const;
	static bool GetIsNear(const FVictim& Victim, const FVector& Place, float Within);
	/** @return Vehicles and whole squads near this nest. */
	int32 CountAttackers(const UPurpleDeathGrowthSubsystem& Growth, uint8 Source) const;
	void CollectShooters(const UPurpleDeathGrowthSubsystem& Growth);
	/** @brief Finds out what stands behind a wall for whom, a few lines per look; until a line is known it counts as free. */
	void TraceLines(const UPurpleDeathGrowthSubsystem& Growth);
	static bool GetIsLineFree(const FShooter& Shooter, const APurpleDeathTarget& Target);
	/** @return Whether only parts of the growth are between a gun and this point. */
	static bool GetIsWayFree(const UWorld& World, const FShooter& Shooter, const FVector& Point, const AActor* Ignored);
	/** @brief Hides nests behind their roots, and free spines behind their nest, from units that look for a target by themselves. */
	void OfferTargets(const UPurpleDeathGrowthSubsystem& Growth);
	void OfferNest(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body);
	/** @brief After the nests: what is offered of them decides about the free spines. */
	void OfferFreeSpines(const UPurpleDeathGrowthSubsystem& Growth);
	void OfferFreeSpine(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine, APurpleDeathTarget& Target);
	/** @return Places of the roots of this nest that shield it and can be shot. */
	TArray<FAim> GetJoinedRoots(const UPurpleDeathGrowthSubsystem& Growth, uint8 Source) const;
	/** @brief Remembers everybody for whose sake this spine is offered. */
	void NoteTakers(const FAim& Spine, TConstArrayView<FAim> Aims);
	/** @brief Units on an attack move leave a nest or a free spine that hides, for something offered that they reach. */
	void HandBackAttackMoves(const UPurpleDeathGrowthSubsystem& Growth, const APurpleDeathTarget& Target, TConstArrayView<AActor*> Units);
	/** @return False when no hostile unit is near or they stand all around. */
	bool FindAttackSide(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Nest, float& OutAngle) const;
	/** @return Direction from the nest in which the next root should stand. */
	float GetRootAngle(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body) const;
	/** @return Health of all living roots of this nest together. */
	float GetRootHealth(const UPurpleDeathGrowthSubsystem& Growth, uint8 Source) const;
	void PlanStanding(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body, float Area);
	/** @brief A free standing spine goes to make room. @param Source NoSource for one of any nest. */
	void WithdrawOne(UPurpleDeathGrowthSubsystem& Growth, uint8 Source = PurpleDeath::NoSource);
	bool TryLancet(UPurpleDeathGrowthSubsystem& Growth, uint8 Source);
	bool TryTusk(UPurpleDeathGrowthSubsystem& Growth, uint8 Source);
	void GrowTusk(UPurpleDeathGrowthSubsystem& Growth, const FVictim& Victim, uint8 Source);
	// True while a nest is so young that nothing in its cover strikes yet.
	bool GetIsInGrace(const UPurpleDeathGrowthSubsystem& Growth, uint8 Source) const;
	void PlanRoots(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body);
	/** @brief A large group that brings a nest to its clench meets new roots at once. */
	void PlanEmergencyRoots(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body);
	void RaiseEmergencyRoots(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body);
	bool TryRoot(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body, bool bIsQuick);
	/** @param bInSight Only a place that at least half of the attackers can hit. @return Whether there is one. */
	bool FindRootSpot(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body, bool bInSight, FVector& OutFoot, float& OutAngle) const;
	bool GetIsInSight(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathBody& Body, const FVector& Foot) const;
	bool TryStanding(UPurpleDeathGrowthSubsystem& Growth, uint8 Source);
	int32 CountWaiting(uint8 Source, bool bOnlyRoots) const;
	EPurpleDeathSpineKind ChooseStandingKind(UPurpleDeathGrowthSubsystem& Growth) const;
	bool GetIsStandingSpot(const UPurpleDeathGrowthSubsystem& Growth, const FVector2D& Spot, uint8 Source, bool bIsRoot) const;
	void Grow(UPurpleDeathGrowthSubsystem& Growth, EPurpleDeathSpineKind Kind, uint8 Source, const FVector& Location,
	          float Yaw, bool bIsRoot, bool bIsQuick = false, uint8 TuskHull = 0);

	void TickSpine(UPurpleDeathGrowthSubsystem& Growth, uint16 Id);
	void TickStanding(UPurpleDeathGrowthSubsystem& Growth, uint16 Id);
	void TryAttack(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine, float AttackTime);
	const FVictim* FindVictim(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine) const;
	void AimNeedles(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine, FPurpleDeathSpineRow& Row) const;
	// The nearest unit on the way of a needle, INDEX_NONE for none. OutReach is how far away it is.
	int32 FindOnLane(const FPurpleDeathSpine& Spine, float Yaw, float Reach, float& OutReach) const;

	void StrikeShort(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine);
	/** @brief Hurts whom the blade has passed since the last tick, each once. @return Whether it is through its arc. */
	bool SweepScythe(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine);
	bool GetIsUnderBlade(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine, const FVictim& Victim) const;
	void ThrowNeedles(const FPurpleDeathSpine& Spine);
	void LandNeedles(UPurpleDeathGrowthSubsystem& Growth);
	/** @param Push Way the blow goes, for the fall of a soldier it kills; zero for a blow without one. @return Whether there was somebody to hurt. */
	bool Hurt(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine, const FVictim& Victim, float Damage,
	          const FVector& Push = FVector::ZeroVector);
	/** @brief Throws the soldiers flat that survived the blade. A squad that lies already, or has just stood up, is left alone. */
	void ThrowDown(const FPurpleDeathSpine& Scythe, TConstArrayView<FVictim> Struck);
	void Jolt(const FVictim& Victim, const FVector& From) const;
	/** @return Whether something of the street stands between this point and the body of the victim. */
	bool GetIsWallBefore(const UPurpleDeathGrowthSubsystem& Growth, const FVector& From, const FVictim& Victim) const;
	/** @return Whether something of the street stands between these points. OutHit says what. */
	static bool GetIsWallBetween(const UPurpleDeathGrowthSubsystem& Growth, const FVector& From, const FVector& To, FHitResult& OutHit);

	void TickTargets(UPurpleDeathGrowthSubsystem& Growth);
	bool GetNeedsTarget(const UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine) const;
	void MakeTarget(UPurpleDeathGrowthSubsystem& Growth, const FPurpleDeathSpine& Spine);
	void TickNestHealth(UPurpleDeathGrowthSubsystem& Growth);
	void Die(UPurpleDeathGrowthSubsystem& Growth, uint16 Id, bool bWasShot);
	/** @return Whether the nest has a return left for a root that dies now. */
	bool GetWillReplaceRoot(UPurpleDeathGrowthSubsystem& Growth, uint8 Source) const;
};
