#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "UWeaponStateLaser.generated.h"

class UNiagaraComponent;

/**
 * @brief Used by weapon owners to fire a laser beam with timed trace pulses.
 */
UCLASS()
class UWeaponStateLaser : public UWeaponState
{
	GENERATED_BODY()

public:
	void InitLaserWeapon(
		int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		FLaserWeaponSettings LaserWeaponSettings);

	inline int32 GetLaserTicks() const { return M_LaserWeaponSettings.BeamIterations; }

protected:
	virtual void FireWeaponSystem() override;
	virtual void CreateLaunchVfx(const FVector& LaunchLocation, const FVector& ForwardVector,
	                             const bool bCreateShellCase) override;
	virtual void BeginDestroy() override;

	virtual void OnStopFire() override;

	UPROPERTY(Transient)
	FLaserWeaponSettings M_LaserWeaponSettings;

	bool EnsureLaserEffectIsValid() const;
	void SetupLaserBeam();
	void InitLaserBeamParameters() const;
	bool EnsureLaserBeamSystemIsValid() const;

	// ------------ Beam Niagara ------------
	UPROPERTY()
	UNiagaraComponent* M_LaserBeamSystem = nullptr;

	void SetBeamHidden(const bool bHidden) const;

	// Hide-beam timer (unchanged behavior).
	FTimerHandle M_LaserHideTimerHandle;
	void SetTimerToHideBeamPostShot();

	// ------------ Iterative tracing within one pulse ------------
	float GetIterationTime() const;
	void StartBeamIterationSchedule();
	void DoBeamIteration(); // timer callback
	virtual void FireTraceIteration(const int32 PulseSerial);

	// Track the active pulse to ignore late async results from prior pulses.
	int32 M_CurrentPulseSerial = 0;
	int32 M_IterationsToDo = 0;
	int32 M_IterationsDone = 0;
	float M_PulseEndTime = 0.f;
	FTimerHandle M_LaserIterationTimerHandle;

	// Async trace plumbing
	void PlayImpactSound(const FVector& ImpactLocation) const;
	virtual void OnLaserAsyncTraceComplete(
		FTraceDatum& TraceDatum,
		float ProjectileLaunchTime,
		const FVector& LaunchLocation,
		const FVector& TraceEnd,
		const int32 PulseSerial);

	float GetDamageToDealAndVerifyHitActor(const FHitResult& TraceHit, AActor*& OutHitActor) const;

	// Lasers have no shell type: a weapon with FWeaponData::RadixiteDot* set applies that DoT on every hit.
	void TryApplyWeaponRadixiteDot(AActor* HitActor) const;

	// ------------ Damage ramp (FLaserWeaponSettings::RampMaxDamageMlt) ------------
	bool GetUsesDamageRamp() const { return M_LaserWeaponSettings.RampMaxDamageMlt > 1.f; }
	void ResetDamageRamp();

	/**
	 * @brief Counts one more iteration on the target, so a beam that stays on one unit cuts ever deeper.
	 * @param HitActor The unit this iteration hit; a unit other than the last one starts the ramp over.
	 * @return Damage multiplier of this iteration; 1 for lasers without a ramp.
	 */
	float AdvanceDamageRamp(AActor* HitActor);

	UPROPERTY()
	TWeakObjectPtr<AActor> M_RampTarget;
	int32 M_RampHits = 0;

	// ------------ Niagara params ------------
	inline static const FName NsLaserLocationParamName = TEXT("Location");
	inline static const FName NsLaserColorParamName = TEXT("LaserColor");
	inline static const FName NsLaserScaleParamName = TEXT("Scale");

	void UpdateLaserParam_Location(const FVector& NewEndLocation) const;
	void UpdateLaserParam_Color(const FLinearColor& NewColor) const;
	void UpdateLaserParam_Scale(const float NewScale) const;
	void StartBeamPulse(const FVector& InitialEndLocation) const;
	void StopBeamPulse() const;

	static FORCEINLINE bool IsFiniteVector(const FVector& V)
	{
		return FMath::IsFinite(V.X) && FMath::IsFinite(V.Y) && FMath::IsFinite(V.Z);
	}
};
