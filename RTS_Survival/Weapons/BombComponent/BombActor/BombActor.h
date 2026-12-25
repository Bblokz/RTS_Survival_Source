#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/BombComponent/BombActor/BombSettings/BombSettings.h"
#include "GameFramework/Actor.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "BombActor.generated.h"

struct FBombFXSettings;
class UBombComponent;
class UNiagaraComponent;

/**
 * @brief Pooled bomb actor used by bomb bays to trace impacts and apply explosion damage.
 */
UCLASS()
class ABombActor : public AActor
{
	GENERATED_BODY()

public:
	/**
	 * @brief Recreate the host release without arming local collision or damage.
	 * @param Launch Initial conditions captured by the host.
	 * @param Weapon Unused for this dedicated launcher.
	 * @param Late Elapsed seconds at dispatch.
	 */
	void NetCopy_Launch(const struct FRTSNetShellLaunch& Launch, class UWeaponStateProjectile* Weapon, float Late);
	void NetCopy_Impact(const struct FRTSNetShellImpact& Impact, float Late);
	void NetCopy_SetHitActor(AActor* Actor)
	{
		M_NetHitActor = Actor;
	}
private:
	UPROPERTY()
	TWeakObjectPtr<AActor> M_NetHitActor;
	uint16 M_NetShot = 0;
public:
	void NetNoteBomb(const AActor& Aircraft, uint8 Rack);
	// Sets default values for this actor's properties
	ABombActor();

	// Call this to “drop” the bomb: starts movement + trace timer
	void ActivateBomb(const FTransform& LaunchTransform, TWeakObjectPtr<AActor> TargetActor);
	void ActivateBombAtLocation(const FTransform& LaunchTransform, const FVector& TargetLocation);

	// Initialize mesh, owner, gravity scale, etc.
	void InitBombActor(const FWeaponData& NewWeaponData,
	                   uint8 OwningPlayer,
	                   UStaticMesh* BombMesh,
	                   UBombComponent* OwningComponent,
	                   float GravitySpeedMlt, const float InitialSpeed, const FBombFXSettings& BombSettings);

	/** @brief Rockets only: hits are traced over every bit of the flight. */
	virtual void Tick(float DeltaSeconds) override;

	// Puts the bomb back to hidden/inactive state
	void SetBombDormant();

	/** @return The aircraft that has dropped it, or null. */
	AActor* GetDroppingActor() const;

protected:
	virtual void BeginPlay() override;

private:
	// --- components ---
	UPROPERTY(VisibleAnywhere, Category = "Components")
	UStaticMeshComponent* M_BombMeshComp;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	UProjectileMovementComponent* M_ProjectileMovementComp;

	// Computes velocity blended toward target in XY, preserving Z from base velocity
	FVector ComputeNudgedVelocityXY(const FVector& BaseVel, const FVector& StartLoc,
	                                TWeakObjectPtr<AActor> TargetActor) const;
	FVector ComputeNudgedVelocityXYToLocation(const FVector& BaseVel, const FVector& StartLoc,
	                                           const FVector& TargetLocation) const;
	// Random per-bomb aim offset in XY (ellipse, longer along the flight path); wider for low accuracy.
	FVector ApplyBombScatter(const FVector& TargetLoc, const FVector& BaseVel) const;
	FVector ComputeVelocityTowardAimPoint(const FVector& BaseVel, const FVector& StartLoc,
	                                      const FVector& TargetLoc) const;

	// Distance/accuracy → blend factor [0..1]
	float ComputeNudgeAlpha(float PlanarDist) const;

	// --- state ---
	UPROPERTY()
	bool M_bIsDormant = false;

	// who to notify on hit
	TWeakObjectPtr<UBombComponent> M_Owner;

	// weapon data (assumes it contains e.g. InitialSpeed and TraceChannel)
	FWeaponData M_WeaponData;

	uint8 M_OwningPlayer = 0;

	// gravity multiplier
	float M_GravityFallSpeedMlt = 1.0f;
	float M_InitialSpeed = 100.f;

	ECollisionChannel M_TraceChannel = ECC_Visibility;

	float M_LastTraceTime = 0.f;
	FTimerHandle M_TraceTimerHandle;

	// ----------------------------- Rockets (FBombFXSettings::bM_IsRocket) -----------------------------
	/** @return Velocity of the straight flight to a random point close around the target. */
	FVector GetRocketVelocity(const FVector& TargetLocation) const;
	/** @brief Lights the tail and starts tracing, on the host and on the copy a co-op guest sees. */
	void StartRocketFlight();
	void StopRocketTrails();
	/** @return Share of the rocket's damage a direct hit does: little when it does not go through the armour. */
	float GetRocketDamageShare(const FHitResult& Hit) const;
	/** @brief Hides the rocket but not its trail, which belongs to this actor and has to fade out; a bomb hides whole. */
	void SetIsShown(bool bIsShown);
	void RequestCrater(const FVector& Location, const FVector& Normal, const AActor* HitActor) const;

	UPROPERTY()
	TArray<TObjectPtr<UNiagaraComponent>> M_RocketTrailComponents;

	FVector M_LastRocketLocation = FVector::ZeroVector;
	float M_RocketFlightSeconds = 0.f;

	// helpers
	bool EnsureOwnerIsValid() const;

	// every 0.2 do a line‐trace from previous location to new location
	void PreformAsyncLineTrace();
	void OnAsyncTraceComplete(const FTraceHandle& TraceHandle, FTraceDatum& TraceDatum);

	void OnHit(const FHitResult& Hit);

	void OnHitActor(
		AActor* HitActor,
		const FVector& HitLocation,
		const ERTSSurfaceType HitSurface,
		float DamageShare);

	UPROPERTY()
	FBombFXSettings M_BombSettings;

	UPROPERTY()
	FPointDamageEvent M_DamageEvent;

	UPROPERTY()
	TSubclassOf<UDamageType> M_DamageType;

	void SpawnExplosion(const FVector& Location, const ERTSSurfaceType HitSurface) const;
	void HandleAoe(const FVector& HitLocation, AActor* PrimaryHitActor);

	// ----------------------------- BALISTICS CALCULATIONS -----------------------------------
	// Try to compute a ballistic v0 that hits target using a fixed speed (M_InitialSpeed).
	// Returns ZeroVector if unsolvable with that speed.
	FVector SolveBallisticVelocity_FixedSpeed(
		const FVector& Start, const FVector& Target,
		float Speed, float GravityZ, bool bPreferLowArc, bool& bOutSolved) const;

	// Exact solution for a chosen flight time t: v0 = (Δ - 0.5*g*t^2)/t
	FVector SolveBallisticVelocity_ByTime(
		const FVector& Start, const FVector& Target,
		float Time, float GravityZ) const;

	// Pick a reasonable flight time from planar range and base speed
	float SuggestFlightTime(const FVector& Start, const FVector& Target, float BaseSpeed) const;

	// Blend velocity directions and speeds using alpha
	FVector BlendVelocityByAlpha(const FVector& BaseVel, const FVector& IdealVel, float Alpha) const;
};
