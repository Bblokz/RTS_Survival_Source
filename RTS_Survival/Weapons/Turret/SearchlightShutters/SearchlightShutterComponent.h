// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Weapons/Turret/SearchlightShutters/SearchlightShutterMotion.h"
#include "SearchlightShutterComponent.generated.h"

class ACPPTurretsMaster;
class UInstancedStaticMeshComponent;
class ULightComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** @brief One slat: its hinge in the turret mesh's space and the width of the glass at that height. */
USTRUCT(BlueprintType)
struct FSearchlightSlat
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Slat")
	FVector Hinge = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, Category = "Slat", meta = (Units = "Centimeters"))
	float WidthCm = 50.f;
};

/** @brief A lamp and the brightness its Blueprint gave it, which is the brightness with open shutters. */
USTRUCT()
struct FSearchlightLamp
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ULightComponent> Light;

	float OpenIntensity = 0.f;
};

/**
 * @brief Louvre shutters of the searchlights on a turret: they open and the lamps light up while the turret has a
 * target or an attack-ground order, and close some seconds later. Range and vision do not depend on them.
 * @note Blueprint of the turret: an instanced static mesh tagged SearchlightSlats, attached so that its axes are those
 * of the turret mesh. Lights and beam meshes, on the turret or on its vehicle, are tagged SearchlightLamp.
 * @note Clients of a networked match know whether the turret aims at something, so the shutters need no traffic.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API USearchlightShutterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USearchlightShutterComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	/** @return 0 closed, 1 open. */
	UFUNCTION(BlueprintPure, Category = "Searchlight Shutters")
	float GetOpenAlpha() const { return M_Motion.GetOpenAlpha(); }

	/**
	 * @brief Finds the slats, lamps and glass. Runs by itself one tick after the turret began play; call it only when
	 * the vehicle adds its lamps later than that.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Searchlight Shutters")
	void InitShutters();

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category = "Searchlight Shutters")
	TArray<FSearchlightSlat> M_Slats;

	// Pitch of a closed slat: a few degrees, so that the slats overlap like shingles instead of lying in one plane.
	UPROPERTY(EditDefaultsOnly, Category = "Searchlight Shutters", meta = (Units = "Degrees"))
	float M_ClosedPitch = 8.f;

	UPROPERTY(EditDefaultsOnly, Category = "Searchlight Shutters", meta = (Units = "Degrees"))
	float M_OpenPitch = 82.f;

	UPROPERTY(EditDefaultsOnly, Category = "Searchlight Shutters", meta = (ClampMin = "0.05", Units = "Seconds"))
	float M_MoveSeconds = 0.45f;

	UPROPERTY(EditDefaultsOnly, Category = "Searchlight Shutters", meta = (ClampMin = "0", Units = "Seconds"))
	float M_StayOpenSeconds = 4.f;

	// Slot of the glowing glass on the turret mesh, and its brightness with open shutters.
	UPROPERTY(EditDefaultsOnly, Category = "Searchlight Shutters")
	int32 M_LensMaterialSlot = 1;

	UPROPERTY(EditDefaultsOnly, Category = "Searchlight Shutters")
	FName M_LensStrengthParameter = TEXT("Emissive_Strength");

	UPROPERTY(EditDefaultsOnly, Category = "Searchlight Shutters")
	float M_LensStrength = 100.f;

private:
	UPROPERTY()
	TWeakObjectPtr<ACPPTurretsMaster> M_Turret;
	bool GetIsValidTurret() const;

	UPROPERTY()
	TWeakObjectPtr<UInstancedStaticMeshComponent> M_SlatMeshes;
	bool GetIsValidSlatMeshes() const;

	UPROPERTY()
	TArray<FSearchlightLamp> M_Lamps;

	UPROPERTY()
	TArray<TWeakObjectPtr<UStaticMeshComponent>> M_Beams;

	// Optional: without a glass slot only the slats and lamps change.
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_LensMaterial = nullptr;

	FSearchlightShutterMotion M_Motion;

	void InitShutters_AddSlats();
	void InitShutters_FindLamps();
	void InitShutters_FindLens();
	void AddLampsOf(const AActor& LampOwner);
	FTransform GetSlatTransform(const FSearchlightSlat& Slat) const;

	void ApplyOpenAlpha() const;
	void ApplySlats() const;
	void ApplyLamps() const;
};
