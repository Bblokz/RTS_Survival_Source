// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathField.h"

struct FPurpleDeathBody;

/** On the wire as one byte; never renumber. */
enum class EPurpleDeathSpineKind : uint8
{
	// Thorns under soldiers.
	Lancet,
	// A bone wedge that breaks up beside a vehicle.
	Tusk,
	// Stands and cuts round itself.
	Scythe,
	// Stands and throws needles.
	Quill,
	Count
};

/** Seconds of every phase. The clips of the meshes have the same lengths: Saved/Paris/death2/spines/interface.md. */
namespace PurpleDeathSpineTimes
{
	constexpr float LancetBulge = 0.8f;
	constexpr float LancetHit = 0.9f;
	constexpr float LancetRetract = 4.f;
	constexpr float LancetGone = 4.6f;
	// The ground rises slowly and creaks before the knocks begin: a player needs this second to see it and give an order.
	constexpr float TuskLead = 1.f;
	constexpr float TuskBulge = TuskLead + 2.5f;
	constexpr float TuskHit = TuskLead + 2.63f;
	constexpr float TuskSink = TuskLead + 8.f;
	constexpr float TuskGone = TuskLead + 9.2f;
	constexpr float StandBulge = 1.5f;
	constexpr float StandReady = 3.1f;

	constexpr float Turn = 0.5f;
	constexpr float WindUp = 1.2f;
	constexpr float ScytheHit = 1.4f;
	constexpr float Throw = 1.27f;
	constexpr float AttackEnd = 2.6f;
	constexpr float NeedleCmPerSecond = 6000.f;
	constexpr float NeedleStuck = 6.f;
	// Whatever it did before flows into the attack, and into the death, within these times.
	constexpr float AttackBlend = 0.3f;
	constexpr float DieBlend = 0.25f;

	constexpr float CordJoined = 5.1f;
	// An emergency root swells and rises like any other, but its cord whips over.
	constexpr float QuickCordJoined = 3.5f;
	constexpr float CordWither = 2.5f;
	constexpr float Die = 2.5f;
	constexpr float StumpGone = 14.f;
}

namespace PurpleDeathSpineFrames
{
	// One pose of the scythe and the quill, curled back from a hit.
	constexpr float Hurt = 563.f;
}

/** Where one needle of a volley ends, from the foot of its quill. */
struct FPurpleDeathNeedle
{
	float ReachCm = 0.f;
	float RiseCm = 0.f;
};

namespace PurpleDeath
{
	// Below these shares of its health a nest clenches, once each.
	inline constexpr float ClenchesBelow[] = {0.5f, 0.25f};
}

/**
 * @brief One spine from its bulge until nothing is left of it. Everything that is seen and heard of it follows from
 * these numbers and the growth time, on both PCs.
 */
struct FPurpleDeathSpine
{
	static constexpr int32 NumNeedles = 9;
	static constexpr float NeedleFanDegrees = 40.f;
	static constexpr float NeedleStartHeightCm = 380.f;
	// A root scythe is drawn as much smaller as it reaches less far: what is seen is what hits.
	static constexpr float RootScytheSize = 0.65f;
	// Where the cord ends, from the middle of the foot of a spine of full size.
	static constexpr float CordFootCm = 60.f;

	uint16 Id = 0;
	EPurpleDeathSpineKind Kind = EPurpleDeathSpineKind::Lancet;
	// Tied to the nest by a cord; its health is part of the nest's.
	bool bIsRoot = false;
	// An emergency root: its cord joins sooner.
	bool bIsQuick = false;
	// Source of the nest that feeds it.
	uint8 Source = PurpleDeath::NoSource;
	uint8 Variant = 0;
	FVector Location = FVector::ZeroVector;
	float StartTime = 0.f;
	// The slow looking round goes on from here.
	float RestYaw = 0.f;
	float RestTime = 0.f;
	float AttackTime = PurpleDeath::Never;
	float AttackYaw = 0.f;
	float DeathTime = PurpleDeath::Never;
	bool bWasShot = false;
	// A dead root for which another will come: its stump stays moist. Without one it dries out and turns pale.
	bool bComesBack = false;
	TArray<FPurpleDeathNeedle, TInlineAllocator<NumNeedles>> Needles;

	// ---- Not in the state: each PC's own notes ----
	uint8 CuesPlayed = 0;
	float CuedAttack = PurpleDeath::Never;
	float CuedStrike = PurpleDeath::Never;
	bool bIsDeathCued = false;
	// Host: the blow of a short one, or of the attack at this time, has been dealt.
	bool bHasStruck = false;
	float DealtAttack = PurpleDeath::Never;
	// Host: fire hit it, until then it begins no attack.
	float BurnUntil = 0.f;
	// Host: it has looked round for this pose of the idle clip.
	float NextLook = 0.f;
	// How long it had rested when the last attack began: its idle pose flows into the attack.
	float RestedBefore = 0.f;

	bool GetStands() const { return Kind == EPurpleDeathSpineKind::Scythe || Kind == EPurpleDeathSpineKind::Quill; }
	bool GetIsDying() const { return DeathTime < PurpleDeath::Never; }
	/** @return Scale of the spine with its bulge, stump and the end of its cord. */
	float GetSize() const { return bIsRoot && Kind == EPurpleDeathSpineKind::Scythe ? RootScytheSize : 1.f; }
	/** @return Seconds of quiet warning before the loud one. */
	float GetLeadSeconds() const { return Kind == EPurpleDeathSpineKind::Tusk ? PurpleDeathSpineTimes::TuskLead : 0.f; }
	float GetBulgeSeconds() const;
	float GetHitSeconds() const;
	float GetGoneTime() const;
	/** @return Growth time at which its cord has reached it and it counts for the nest. */
	float GetJoinTime() const;
	// Ready to attack: stands, lives and is not in the middle of one.
	bool GetIsAtRest(float Time) const;
	/** @brief An attack is announced before it begins; until then the rest goes on. @return How long it has rested, below 0 when it does not rest. */
	float GetRestedSeconds(float Time) const;
	/** @return Whether an attack may begin then: it does not burn and has recovered from the last one. */
	bool GetMayAttack(float Time, float Cooldown) const;
	float GetYaw(float Time) const;
	/** @return Degrees per second with which it looks round when nobody is near. */
	float GetIdleTurnPerSecond() const;
	/**
	 * @param DegreesBeside Direction seen from the scythe, from where it aims.
	 * @return Seconds after the start of the attack at which the blade passes there.
	 */
	static float GetScytheHitSeconds(float DegreesBeside);
	/** @param FromFoot Way from the foot of the scythe to a unit. @return Direction in which the blade moves there. */
	static FVector GetScythePush(const FVector& FromFoot);
	/** @param Needle Number of the needle. @return Where it ends. */
	FVector GetNeedleEnd(int32 Needle) const;
	// From here the host looks whether a wall is in the way.
	FVector GetNeedleStart() const { return Location + FVector(0.f, 0.f, NeedleStartHeightCm); }
	/** @return Where this needle leaves the mast, which is bent forward then. */
	FVector GetNeedleMuzzle(int32 Needle) const;
	/** @return Seconds after the start of the attack at which this needle arrives. */
	float GetNeedleHitSeconds(int32 Needle) const;
	float GetNeedleYaw(int32 Needle) const;
	void Serialize(FArchive& Ar);
};

/** @brief What an instance shows at one moment. */
struct FPurpleDeathSpinePose
{
	bool bIsSeen = false;
	bool bIsStump = false;
	float Frame = 0.f;
	float Wither = 0.f;
	// A second pose and its share, 0 for none.
	float OtherFrame = 0.f;
	float Blend = 0.f;
	// How far it is out of the ground, for a stand-in without clips.
	float Out = 0.f;
	bool bHasBulge = false;
	float BulgeFrame = 0.f;
	float BulgeOut = 0.f;
};

/**
 * @brief The hull above a tusk, packed into the variant of its row: from it every PC finds the places around the tank where
 * the ground breaks as a warning. A tusk that aims at no tank has 0.
 */
struct RTS_SURVIVAL_API FPurpleDeathTuskHull
{
	static constexpr int32 NumFlanks = 3;

	/**
	 * @param bIsOnRight Whether the foot stands at the right side of the hull.
	 * @param HalfSize Half the length and half the width of the hull in centimetres.
	 */
	static uint8 Pack(bool bIsOnRight, const FVector2D& HalfSize);
	/** @return Places in front of the hull and at both its sides, at the height of the foot; none without a hull. */
	static TArray<FVector, TInlineAllocator<NumFlanks>> GetFlanks(const FPurpleDeathSpine& Tusk);
	/** @param BulgeFrame Frame of the swelling at the foot. @return Frame of the ones around the hull: these rise sooner. */
	static float GetFlankFrame(float BulgeFrame, float Age);
};

struct FPurpleDeathSpineRow
{
	uint16 Id = 0;
	EPurpleDeathSpineKind Kind = EPurpleDeathSpineKind::Lancet;
	bool bIsRoot = false;
	bool bIsQuick = false;
	uint8 Source = PurpleDeath::NoSource;
	uint8 Variant = 0;
	float Yaw = 0.f;
	float AttackTime = 0.f;
	bool bWasShot = false;
	bool bComesBack = false;
	TArray<FPurpleDeathNeedle, TInlineAllocator<FPurpleDeathSpine::NumNeedles>> Needles;

	void SerializeGrow(FArchive& Ar);
	void SerializeAttack(FArchive& Ar);
	void SerializeDie(FArchive& Ar);
};

/** @brief All spines of the map. Host and guest apply the same rows and get the same set; holds no engine objects. */
class RTS_SURVIVAL_API FPurpleDeathSpineSet
{
public:
	static constexpr int32 MaxSpines = 96;

	void Reset() { M_Spines.Reset(); }
	bool GetIsEmpty() const { return M_Spines.IsEmpty(); }
	TConstArrayView<FPurpleDeathSpine> GetAll() const { return M_Spines; }
	TArrayView<FPurpleDeathSpine> GetAllMutable() { return M_Spines; }
	FPurpleDeathSpine* Find(uint16 Id);
	const FPurpleDeathSpine* Find(uint16 Id) const;

	void Grow(const FPurpleDeathSpineRow& Row, const FVector& Location, float Time);
	void Attack(const FPurpleDeathSpineRow& Row);
	void Die(uint16 Id, float Time, bool bWasShot, bool bComesBack);
	/** @brief The nest died: its spines go one after the other, the nearest first. */
	void DieWithSource(uint8 Source, const FVector& Nest, float Time);
	/** @return True when something was forgotten because nothing is left of it. */
	bool Prune(float Time);

	/** @param Kind Any count of living ones of these kinds. @param Source NoSource for the whole map. */
	int32 CountStanding(uint8 Source = PurpleDeath::NoSource) const;
	int32 CountRoots(uint8 Source) const;
	int32 CountKind(EPurpleDeathSpineKind Kind) const;
	/** @brief Feet of the living standing ones: no shell tears the cover away from under them. */
	TArray<FVector2D> GetAnchors() const;
	void Serialize(FArchive& Ar);

	static FPurpleDeathSpinePose GetPose(const FPurpleDeathSpine& Spine, float Time);

private:
	TArray<FPurpleDeathSpine> M_Spines;
};
