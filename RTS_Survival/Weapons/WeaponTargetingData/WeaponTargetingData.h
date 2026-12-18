// Copyright (C) Bas Blokzijl

#pragma once

#include "CoreMinimal.h"

#include "WeaponTargetingData.generated.h"

class AActor;

/** 
 * @brief Explicit target mode used by FWeaponTargetingData.
 * Prevents mistaking "Ground" for "None" or "cleared target".
 */
UENUM()
enum class ETargetMode : uint8
{
	None   = 0,
	Actor  = 1,
	Ground = 2
};

/**
 * @brief What a weapon owner passes to FWeaponTargetingData::GetAircraftLeadAimLocation about the gun that leads.
 * Built only while the target is an aircraft, so ground engagements never read weapon data for it.
 */
struct FAircraftLeadShot
{
	// Speed of the shells in cm/s; 0 for hit-scan weapons, which only lead by the aim refresh interval.
	float ProjectileSpeed = 0.f;

	// Share of the full lead the gunner aims ahead, in [0, 1].
	float LeadFraction = 1.f;
};

/**
 * @brief Velocity of an aircraft target, measured from its positions at the aim refreshes.
 * Seeded with the aircraft's movement velocity when it becomes the target, so the first shots already lead.
 */
struct FAircraftLeadVelocityEstimate
{
	FVector LastSampledLocation = FVector::ZeroVector;
	double LastSampleSeconds = 0.0;
	FVector Velocity = FVector::ZeroVector;
	bool bHasSample = false;
};

/**
 * @brief Lightweight, cache-friendly targeting core shared by all weapons.
 * - Supports Actor/Ground/None via ETargetMode.
 * - Caches exactly 4 local aim offsets once when a new Actor target is set.
 * - Exposes the current world-space ActiveTargetLocation for hot paths.
 * - Provides TickAimSelection() to rotate the selected aim point after N requests.
 * @note InitTargetStruct: call whenever/after owning player is known (or changes).
 * @note SetTargetActor / SetTargetGround: set the active target; actor target reads refresh from current world loc.
 */
USTRUCT()
struct FWeaponTargetingData
{
	GENERATED_BODY()

public:
	FWeaponTargetingData();

	/**
	 * @brief Check if the given killed actor equals the current actor target.
	 * @param KilledActor The actor that was reported as killed.
	 * @return true if Mode==Actor and the current target actor equals KilledActor, false otherwise.
	 */
	bool WasKilledActorCurrentTarget(const AActor* KilledActor) const;

	/** @brief Initialize or re-initialize with owning player index and (re)seed switching threshold. */
	void InitTargetStruct(int32 OwningPlayer, const UWorld* World = nullptr);

	/** @brief Sets the active target to an Actor. Caches 4 local aim offsets (or fallbacks). */
	void SetTargetActor(AActor* NewTarget);

	/** @brief Sets the active target to a ground world location (no actor). */
	void SetTargetGround(const FVector& GroundWorldLocation);

	/** @brief Clears target and resets state to None. */
	void ResetTarget();

	/**
	 * @brief Returns whether the current target is valid for engagement.
	 * @return true if Mode==Ground; or Actor visible & valid for owning player; false otherwise.
	 */
	bool GetIsTargetValid() const;

	/**
	 * @brief Mutating call used by hot paths to rotate the selected aim offset.
	 * Call once per “use” (e.g., before reading ActiveTargetLocation each tick/loop).
	 * Rotates to next aim offset when internal counter exceeds randomized threshold.
	 */
	void TickAimSelection();

	/** @return Current world-space target location for aiming. */
	FVector& GetActiveTargetLocation();

	/** @return Raw actor pointer if Mode==Actor and still valid; otherwise nullptr. */
	AActor* GetTargetActor() const { return M_TargetActor.Get(); }

	/** @return Current explicit mode. */
	ETargetMode GetMode() const { return M_TargetMode; }
	const FVector& NetGroundPoint() const
	{
		return M_GroundWorldLocation;
	}

	/** @return Whether the actor target is an aircraft, which ground weapons engage at anti-air range. */
	bool GetIsAircraftTarget() const { return M_TargetMode == ETargetMode::Actor && bM_IsAircraftTarget; }

	/**
	 * @brief Aims ahead of a moving aircraft so shells fired until the next aim refresh meet it. Call it only
	 * while GetIsAircraftTarget(): the caller skips building the lead shot for every other target.
	 * @param ShooterLocation Where the shells start.
	 * @param LeadShot Shell speed and gunner skill of the weapon that leads.
	 * @return The lead aim point; the active target location when lead aiming is off (RTS.AntiAir.LeadAim 0).
	 */
	FVector GetAircraftLeadAimLocation(const FVector& ShooterLocation, const FAircraftLeadShot& LeadShot);

	/** @brief Optional deterministic debug draw of aim points and selection. */
	void DebugDraw(UWorld* World) const;

private:
	void LoadAimOffsetsFromActor(AActor* Target);
	void UseFallbackAimOffsets();
	void RecomputeActiveWorldLocation();
	void RecomputeActorTargetLocationWithCurrentAimOffset();
	void RerollSwitchThreshold();
	bool GetIsValidTargetActor() const;

	void SeedAircraftVelocityEstimate(const AActor* Target);
	void UpdateAircraftVelocityEstimate();

	/**
	 * @brief Time ahead to aim: the shell's time of flight to where the aircraft will be, plus half an aim refresh.
	 * @param ShooterLocation Where the shells start.
	 * @param LeadShot Shell speed and gunner skill of the weapon that leads.
	 * @return Seconds of aircraft travel to aim ahead, capped and scaled by the gunner's lead fraction.
	 */
	float GetAircraftLeadSeconds(const FVector& ShooterLocation, const FAircraftLeadShot& LeadShot) const;

	/**
	 * @brief Re-judges the held actor target after teams or unit owners changed; costs one compare otherwise.
	 * @return True when the target has an owner that is now allied with the weapon's owner.
	 */
	bool GetHasTargetBecomeAllied() const;

	/** Owning player index used for visibility/validity checks. */
	UPROPERTY()
	int32 M_OwningPlayer = -1;

	// FRTSPlayers::GetRelationsVersion at the moment the held target was last judged hostile; mutable because the
	// const validity check stores the new version once it has re-judged the target.
	mutable uint32 M_TargetRelationsVersion = 0;

	/** Explicit target mode. */
	UPROPERTY()
	ETargetMode M_TargetMode = ETargetMode::None;

	/** Target actor (weak). Null if Mode != Actor. */
	UPROPERTY()
	TObjectPtr<AActor> M_TargetActor;

	// Cached once per new actor target so per-tick range checks need no cast.
	UPROPERTY()
	bool bM_IsAircraftTarget = false;

	// Only kept up to date while the target is an aircraft and the owner asks for a lead aim point.
	FAircraftLeadVelocityEstimate M_AircraftVelocityEstimate;

	/** Cached ground world location if Mode==Ground. */
	UPROPERTY()
	FVector M_GroundWorldLocation = FVector::ZeroVector;

	/** Current world-space aim point for hot reads. */
	UPROPERTY()
	FVector M_ActiveTargetLocation = FVector::ZeroVector;

	// Four local-space aim offsets (cached once when setting Actor target).
	using FOffsetsArray = TArray<FVector, TInlineAllocator<4>>;
	FOffsetsArray M_LocalAimOffsets;

	// Fixed size & indices for 4 points
	static constexpr int32 NumAimPoints = 4;

	// Fallback local offsets (applied at actor origin). Tuned to feel natural on biped/vehicle.
	static const FVector M_FallbackOffsets[NumAimPoints];

	// Selection bookkeeping
	int32 M_SelectedIndex = 0;
	int32 M_SwitchCounter = 0;
	int32 M_TargetCallCountSwitchAim = 30; // randomized in InitTargetStruct()

	FVector M_FallbackOffsetInvalidIndex = FVector(0, 0, 150);

	// Overrun guard for very long sessions
	static constexpr int32 M_MaxCounterBeforeReset = 1000000;
};
