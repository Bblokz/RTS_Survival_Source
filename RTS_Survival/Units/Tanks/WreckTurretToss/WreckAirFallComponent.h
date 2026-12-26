// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckAirFallMath.h"

#include "WreckAirFallComponent.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UNavRelevantComponent;
class UPrimitiveComponent;

enum class EWreckAirFallPhase : uint8
{
	Waiting,
	// The physics engine moves a body as large as the hull; the wreck follows it.
	Simulating,
	// Without physics: only when the body cannot simulate, left the map or came to rest on something above the ground.
	Falling,
	Settling,
	// Client only: the host moves the copy.
	Following,
	Done
};

/**
 * @brief Added at runtime to the wreck of a tank that died hanging under an aircraft: the wreck falls to the ground,
 * hits it with a thud, bounces and rolls until it lies still. Every other wreck never gets this component.
 * An invisible box as large as the hull is simulated and the wreck actor follows it: the root of the actor is a plain
 * scene component, and a simulating hull mesh would leave the actor, its navigation blocker and its fires in the air.
 * @note In a networked match the host moves the wreck and the copy of a client follows it like any other remnant; there
 * the component only plays the landing.
 * @note Call AddToWreck before the death effects start on the wreck (they ask GetFallsFromAir), and StartFall or
 * FollowHost after them.
 */
UCLASS(ClassGroup=(RTS))
class UWreckAirFallComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWreckAirFallComponent();

	/**
	 * @param Wreck Actor spawned by the death of the tank.
	 * @return The fall component of this wreck, added when it had none; null for debris that is no wreck.
	 */
	static UWreckAirFallComponent* AddToWreck(AActor* Wreck);

	/** @return Whether this wreck starts in the air: nothing may be left burning or exploding at that place. */
	static bool GetFallsFromAir(const AActor* Wreck);

	/**
	 * @brief Host and standalone: lets the wreck fall; does nothing when it already falls.
	 * @param CarrierVelocity Velocity of the aircraft at the death; the wreck flies on with its horizontal part.
	 */
	void StartFall(const FVector& CarrierVelocity);

	/** @brief Client: the host moves this copy; plays the landing when it reaches the ground. */
	void FollowHost();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

private:
	void MeasureWreck();
	/** @return Whether the physics engine took over the fall. */
	bool StartSimulation();
	void TickSimulating(float DeltaTime);
	/** @brief Removes the physics body; the wreck stays where it is. */
	void StopSimulation();
	/** @brief The body lies still, or its time is up: the wreck stays here, or drops on when nothing holds it up. */
	void EndSimulation();
	/** @return Height of the lowest corner of the wreck above the ground below its centre. */
	double GetHeightAboveGround() const;
	void StartTumble();
	void TickFalling(float DeltaTime);
	void TickSettling(float DeltaTime);
	void TickFollowing(float DeltaTime);
	void StartSettling();
	void FinishLanding();
	void PlayLanding() const;
	void ApplyPose() const;

	/** @brief Moves the wreck sideways only where there is ground below; keeps the old column otherwise. */
	void UpdateGroundOrStay(const FVector& OldCentre);

	/**
	 * @brief Ground (never a unit or a movable thing) in the column of a location.
	 * @param Location The column; the search starts a little above it.
	 * @param OutGround The ground found.
	 * @return False when there is no ground in this column.
	 */
	bool FindGround(const FVector& Location, FWreckAirFallGround& OutGround) const;

	// Mid air the wreck blocks no path and cannot be scavenged; both come back where it lands.
	void SuspendGroundUse();
	void RestoreGroundUse();

	// The burn marks are drawn around a world location and have to come along with the wreck.
	void CollectCharMaterials();
	void MoveCharMaterials() const;

	EWreckAirFallPhase M_Phase = EWreckAirFallPhase::Waiting;
	FWreckAirFallBody M_Body;
	FWreckAirFallState M_State;
	FWreckAirFallGround M_Ground;

	// ---- Simulating ----
	UPROPERTY()
	TObjectPtr<UBoxComponent> M_PhysicsBody;
	// Parts of the wreck that would push the physics body away; their collision comes back after the fall.
	TMap<TWeakObjectPtr<UPrimitiveComponent>, TEnumAsByte<ECollisionEnabled::Type>> M_SuspendedCollision;
	float M_StillSeconds = 0.f;

	// ---- Settling ----
	FQuat M_ContactRotation = FQuat::Identity;
	float M_SettleElapsed = 0.f;
	float M_SettleSeconds = 0.f;

	// ---- Following ----
	float M_FollowSecondsLeft = 0.f;
	bool bM_WasSeenInAir = false;
	bool bM_HasPlayedLanding = false;

	bool bM_RestoreScavenging = false;
	TArray<TWeakObjectPtr<UNavRelevantComponent>> M_SuspendedNavigation;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> M_CharMaterials;
	// Centre of the burn mark of each entry of M_CharMaterials in the frame of the wreck actor.
	TArray<FVector> M_CharLocalCentres;
};
