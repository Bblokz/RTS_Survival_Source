// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AircraftVtolEnginesComponent.generated.h"

class AAircraftMaster;
class UNiagaraSystem;
class UStaticMesh;
class UStaticMeshComponent;

/** Where the engine mesh sits and what it hangs on. */
USTRUCT(BlueprintType)
struct FAircraftVtolEnginesMount
{
	GENERATED_BODY()

	// One static mesh holding every engine of the aircraft, its origin on the tilt axis (a line along the mesh's Y).
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UStaticMesh> EnginesMesh = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UNiagaraSystem> ExhaustSystem = nullptr;

	// Right nozzle centre in engine-local centimetres. The left outlet mirrors Y.
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector Nozzle = FVector::ZeroVector;

	// The tilt axis (cm) in the space of the attach component: where the mesh origin goes when the aircraft is in its
	// reference pose. The engines take the scale of what they hang on, like the airframe does.
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector PivotLocation = FVector::ZeroVector;

	// Component the engines hang on (for example "Frame", the separate airframe mesh of the Pe-8). None = the aircraft
	// skeletal mesh.
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName AttachComponentName = NAME_None;

	// Bone of the attach component the airframe is skinned to (B_Frame on the Ju 390), so the engines bank, climb and
	// dive with the airframe animations. None = the component itself.
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName AttachBoneName = NAME_None;
};

/** How far and how fast the engines turn. */
USTRUCT(BlueprintType)
struct FAircraftVtolEnginesTilt
{
	GENERATED_BODY()

	// Pitch of the engines (degrees) when landed or hovering: +90 points the mesh's forward axis up, nozzles down.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "-180.0", ClampMax = "180.0"))
	float LandedPitch = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1.0", UIMin = "1.0"))
	float TiltDegreesPerSecond = 55.f;

	// Airborne at or below this ground speed the engines are fully turned down (cm/s).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.0", UIMin = "0.0"))
	float HoverSpeed = 150.f;

	// Airborne at or above this ground speed the engines lie flat for cruise (cm/s).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "1.0", UIMin = "1.0"))
	float CruiseSpeed = 900.f;
};

/**
 * @brief Gives a drop plane turning VTOL engines: add it to the aircraft Blueprint and fill Mount (mesh + pivot); it
 * creates the engine mesh at BeginPlay and turns it down while the aircraft is landed, takes off, lands or hovers,
 * and flat as it gathers cruise speed. No collision, no navigation, no physics.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UAircraftVtolEnginesComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAircraftVtolEnginesComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	/** @return The engines' current pitch away from cruise (degrees, 0 = flat, LandedPitch = turned down). */
	UFUNCTION(BlueprintPure, Category="VTOL Engines")
	float GetCurrentTiltPitch() const { return M_CurrentPitch; }

	UFUNCTION(BlueprintPure, Category="VTOL Engines")
	float GetLandedPitch() const { return Tilt.LandedPitch; }

	UStaticMeshComponent* GetEnginesComponent() const { return M_EnginesComponent; }

	static const FName EnginesComponentTag;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Engines")
	FAircraftVtolEnginesMount Mount;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Engines")
	FAircraftVtolEnginesTilt Tilt;

private:
	UPROPERTY()
	TWeakObjectPtr<AAircraftMaster> M_Aircraft;
	bool GetIsValidAircraft() const;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_EnginesComponent;
	bool GetIsValidEnginesComponent() const;

	// Relative rotation the engines got when attached; the tilt is applied on top of it about the mesh's own Y axis.
	FQuat M_BaseRelativeRotation = FQuat::Identity;

	float M_CurrentPitch = 0.f;

	// Ground speed is measured from the actor's movement: aircraft set their location directly, without a velocity.
	FVector M_LastLocation = FVector::ZeroVector;
	bool bM_HasLastLocation = false;

	// Applies the tilt the aircraft's state asks for at once, the first frame its ground speed is known.
	bool bM_HasSnappedToTarget = false;

	// Continuous VAT phase in turns, preserved while the fans coast to rest.
	float M_RotorPhase = 0.f;
	float M_RotorSpeed = 0.f;
	bool bM_ExhaustActive = false;

	void UpdateBoosters(float DeltaTime);
	void CreateExhaust(UStaticMeshComponent& Engines, FVector Nozzle) const;
	void BeginPlay_CreateEnginesComponent();
	USceneComponent* FindAttachParent(USceneComponent& AircraftMesh) const;

	/**
	 * @brief The pivot is given in the attach component's space; on a bone it is turned into the bone's space through
	 * the reference pose, so an animated or import-scaled bone carries the engines without moving them off the wing.
	 * @param AttachParent Component the engines hang on.
	 * @param OutSocketName Bone to attach to, or None.
	 * @return Relative transform of the engines to the attach point.
	 */
	FTransform GetPivotRelativeTransform(const USceneComponent& AttachParent, FName& OutSocketName) const;

	/** @return 1 = turned down for landing or hover, 0 = flat for cruise. */
	float GetTargetTiltAlpha(float GroundSpeed) const;
	float MeasureGroundSpeed(float DeltaTime);
	void ApplyPitch(float Pitch) const;
};
