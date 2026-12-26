// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WarsawGrainBloom.generated.h"

class UInstancedStaticMeshComponent;
class UPurpleDeathGrowthSubsystem;
class UStaticMesh;
class UWarsawBloomFooting;

/**
 * @brief The picture of one spill: grain that rots, the mound that swells out of it, and ears of dead wheat on every
 * piece of ground the growth covers. The growth code spreads and hurts; this only shows it.
 * @note All movement is in the material, from two moments per instance (custom data), so nothing ticks.
 */
UCLASS()
class RTS_SURVIVAL_API AWarsawGrainBloom : public AActor
{
	GENERATED_BODY()

public:
	AWarsawGrainBloom();

	/** @brief Same seed, same picture. Call before the first grain. */
	void SetSeed(int32 Seed);
	void AddGrain(const FVector& Ground, int32 NumLoads);
	/** @brief The grain turns black and the mound swells, ready after Seconds. */
	void StartRipening(float Seconds);
	/** @brief The growth is open now; ears stand up where it arrives. */
	void Open(float ReachCm);
	/** @brief Everything dries from the centre outward and stays as a dull husk. */
	void Wither();

	int32 GetNumEars() const { return M_NumEars; }
	int32 GetNumSpots() const { return M_Spots.Num(); }
	const UWarsawBloomFooting* GetFooting() const { return M_Footing; }
	/** @brief Lays the plates that lift the growth over the pavement. Call it right before the growth opens. */
	void PrepareGround(float ReachCm);
	/** @brief No bloom will come of this grain after all. */
	void StopRipening();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FSpot
	{
		FVector Location = FVector::ZeroVector;
		float Yaw = 0.f;
		float Scale = 1.f;
		int32 Variant = 0;
		// Index in its instance component once the ear stands.
		int32 Instance = INDEX_NONE;
		bool bIsDead = false;
	};

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<USceneComponent> M_Root;

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UInstancedStaticMeshComponent> M_Grain;

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UInstancedStaticMeshComponent> M_Mound;

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UWarsawBloomFooting> M_Footing;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> M_Ears;

	// Stalks with ears, pivot at the root.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TArray<TObjectPtr<UStaticMesh>> EarMeshes;

	// Clumps on a bloom of one truck; a wider bloom gets more in proportion to its area.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death", meta = (ClampMin = "0", ClampMax = "300"))
	int32 NumEarsAtTwelveMetres = 90;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death", meta = (ClampMin = "0", ClampMax = "300"))
	int32 MaxEars = 160;

	// No clumps closer to the centre: the mound stands there.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death", meta = (ClampMin = "0"))
	float MoundRadiusCm = 300.f;

	TArray<FSpot> M_Spots;
	FRandomStream M_Random;
	FTimerHandle M_PollTimer;
	int32 M_NumEars = 0;
	float M_ReachCm = 0.f;
	bool bM_HasMound = false;

	void PickSpots(float ReachCm);
	void CreateEarComponents();
	void AddMound(float GrowSeconds);
	void Poll();
	void RaiseEar(FSpot& Spot);
	void KillEar(FSpot& Spot, float AfterSeconds) const;
	float GetNow() const;
	const UPurpleDeathGrowthSubsystem* GetGrowth() const;
	static void SetLife(UInstancedStaticMeshComponent& Component, int32 Instance, float Birth, float GrowSeconds);
	static void SetDeath(UInstancedStaticMeshComponent& Component, int32 Instance, float Death, float WitherSeconds);
};
