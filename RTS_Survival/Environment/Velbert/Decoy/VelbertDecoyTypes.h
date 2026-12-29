// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "VelbertDecoyTypes.generated.h"

class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** Custom primitive data that M_VEL_Decoy reads; the shell holes own 8 to 34. The same numbers are in Source/Tools/VelbertMap/decoy/decoy_build.py. */
namespace VelbertDecoySlots
{
	constexpr int32 Burn = 0;
	constexpr int32 Heat = 1;
	constexpr int32 Glow = 2;
	constexpr int32 Raise = 3;
	constexpr int32 Wear = 4;
	constexpr int32 Phase = 5;
	constexpr int32 Fold = 6;
	constexpr int32 Height = 7;
}

/** @brief A lamp of a dummy or a lie: warm, without shadows, dark together with its object. */
USTRUCT(BlueprintType)
struct FVelbertDecoyLamp
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamp")
	FVector Place = FVector::ZeroVector;

	// Candela at full light; a lamp without intensity is not used.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamp", meta = (ClampMin = "0"))
	float Intensity = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamp", meta = (ClampMin = "0", ClampMax = "1200", Units = "cm"))
	float Reach = 1000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamp")
	FLinearColor Color = FLinearColor(1.f, 0.56f, 0.2f);
};

/** @brief How the cloth, boards and lamps of one mesh look right now. */
struct FVelbertDecoyLook
{
	// 0 untouched, 1 the fire has reached the top.
	float Burn = 0.f;
	float Heat = 0.f;
	float Glow = 0.f;
	// 0 lies on the ground, 1 stands.
	float Raise = 1.f;
	// 1 has folded in on itself.
	float Fold = 0.f;
};

/** @brief What dummies, lies and the opening lamp share. */
struct FVelbertDecoyProps
{
	/** @brief Constructor only: a mesh without navigation and decals whose waving cloth does not refresh the shadow cache. */
	static UStaticMeshComponent* CreateMesh(AActor& Owner, USceneComponent* Root, const FName& Name);

	/** @brief Constructor only. */
	static UPointLightComponent* CreateLamp(AActor& Owner, USceneComponent* Root, const FName& Name);
	static void ApplyLamps(const TArray<FVelbertDecoyLamp>& Lamps, const TArray<TObjectPtr<UPointLightComponent>>& Lights);

	/** @brief Glow 0 switches the light off for good, not only to black. */
	static void DimLamps(const TArray<FVelbertDecoyLamp>& Lamps, const TArray<TObjectPtr<UPointLightComponent>>& Lights, float Glow);

	/** @return 0 to 1, from the place on the map: every object flickers and waves in its own rhythm, the same in each run. */
	static float GetPhase(const AActor& Owner);

	/** @brief What never changes. Again at BeginPlay: the numbers are not saved with a placed actor. */
	static void WriteFixedData(UStaticMeshComponent& Mesh, float Wear, float Phase);
	static void WriteLook(UStaticMeshComponent& Mesh, const FVelbertDecoyLook& Look);

	/** @brief Shadows follow a mesh only while it is raised or falls. */
	static void SetShadowsFollow(UStaticMeshComponent& Mesh, bool bFollow);

	/** @return An old bulb coming on: a few short drops, then steady. Alpha and result run from 0 to 1. */
	static float GetFlicker(float Alpha, float Phase);
};
