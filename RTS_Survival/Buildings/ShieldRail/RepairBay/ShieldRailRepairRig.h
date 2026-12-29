// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UAudioComponent;
class UBoxComponent;
class UNiagaraComponent;
class UPointLightComponent;
class USceneComponent;
class UStaticMeshComponent;
struct FShieldRailRepairPose;

/** @brief The moving parts of the repair bay in the world: rings, cradle, clamps, rollers, the men, sparks and sound. */
class FShieldRailRepairRig
{
public:
	/** @param Root The mesh of the bay; every part hangs on it. */
	void Create(AActor& Owner, UStaticMeshComponent& Root);
	/** Takes every part away again. */
	void Destroy();
	bool GetIsMade() const { return M_Hoops.IsValid(); }

	/** How wide and how high the next vehicle is: where the clamps stop, and the work stand. */
	void Fit(double HalfWidth, double StandY);
	void Place(const FShieldRailRepairPose& Pose);
	/** @param bIsOn Whether the lamps shine now; the caller lets them blink. */
	void ShowWarning(bool bIsOn) const;
	/** Call it all the time while they weld: the sparks fly in bursts, and the light flickers. */
	void ShowWelding(bool bIsOn);
	/** @return The rings, the cradle, the clamps and the men, to look at in a test. */
	const TArray<TWeakObjectPtr<UStaticMeshComponent>>& GetParts() const { return M_All; }

private:
	using FPart = TWeakObjectPtr<UStaticMeshComponent>;
	static constexpr int32 ClampPairs = 3;

	TArray<FPart> M_All;
	FPart M_Hoops;
	FPart M_Cradle;
	FPart M_Clamps[ClampPairs][2];
	TArray<FPart> M_Rollers;
	FPart M_Stand;
	FPart M_Creeper;
	FPart M_Beacons[2];
	TArray<TWeakObjectPtr<UNiagaraComponent>> M_Sparks;
	// The light of each torch, in the order of the sparks.
	TArray<TWeakObjectPtr<UPointLightComponent>> M_WeldLights;
	// The glowing point of each torch: what the player sees from high above.
	TArray<FPart> M_WeldPoints;
	TWeakObjectPtr<UAudioComponent> M_WeldSound;
	TWeakObjectPtr<UBoxComponent> M_ClickFloor;
	double M_ClampClosed = 0.0;
	double M_StandClosed = 0.0;
	double M_LastRoll = 0.0;
	double M_LastClamps = 0.0;
	bool bM_IsWelding = false;
	double M_NextSparkAt = 0.0;
	int32 M_NextTorch = 0;

	UStaticMeshComponent* AddPart(AActor& Owner, USceneComponent& Parent, UStaticMesh* Mesh);
	/** Lets the player click the whole place: the mesh is solid only at its sides, so that vehicles can drive in. */
	void AddClickFloor(AActor& Owner, USceneComponent& Root);
	void AddEffects(AActor& Owner);
	void AddWeldLight(AActor& Owner, USceneComponent& Holder, const FVector& Place);
	void AddWeldPoint(AActor& Owner, USceneComponent& Holder, const FVector& Place);
	void Weld();
	/** One sound when something starts to move. */
	void PlaySounds(const FShieldRailRepairPose& Pose);
};
