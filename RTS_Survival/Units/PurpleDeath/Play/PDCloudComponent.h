// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "PDFloatGround.h"
#include "PDHeightCells.h"
#include "PDCloudComponent.generated.h"

class UMaterialInstanceDynamic;
class UTexture2D;

/** What differs between the clouds in how they are drawn. */
struct FPDCloudLook
{
	// Size of one height of the ground, and half the width of what looks for it.
	float CellCm = 100.f;
	float LookRadiusCm = 100.f;
	// Higher than this over the ground beside it is not drawn over: the unit goes round it.
	float ClearanceCm = 450.f;
	// Off: it stands in walls instead of lying over them.
	bool bLiesOverWalls = true;
	// What it dives on.
	float DiveRadiusCm = 85.f;
	float DiveHeightCm = 190.f;
};

/**
 * @brief Draws a swarm or a fog: one mesh that moves in its shader, on every machine from what the machine knows itself.
 * It is told where the cloud is, how it is doing and what it eats, and glides from one to the other. The owner calls
 * UpdateCloud each frame.
 * @note Setup in Blueprint: the mesh of the cloud with its materials, scale 1, no collision.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDCloudComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UPDCloudComponent();

	/** @brief Call once. @param Number Another one for each cloud, or they all move alike. */
	void StartCloud(const FPDCloudLook& Look, int32 Number);

	/** @brief How much of it is left, 0 to 1. A sudden loss makes it glow and curl up. */
	void SetHealthShare(float Share);

	/** @param Share Of the bodies that it shows at all, for a lesser copy; health thins these further. */
	void SetBodyShare(const float Share) { M_BodyShare = Share; }

	/** @param Foot Ground under what it eats now; unset when it eats nothing. */
	void SetVictim(const TOptional<FVector>& Foot) { M_Victim = Foot; }

	/** @param Veil The most that a fog hides, 0 to 0.95. */
	void SetVeil(float Veil);

	void UpdateCloud(float DeltaSeconds);

	/** @return How far it has dived on its victim, 0 to 1. */
	float GetDive() const { return M_Dive; }
	float GetBurn() const { return M_Burn; }
	bool GetKnowsGround() const { return bM_KnowsGround; }

private:
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> M_Skins;

	UPROPERTY()
	TObjectPtr<UTexture2D> M_GroundMap;

	FPDCloudLook M_Look;
	FPDFloatGround M_Ground;
	FPDHeightCells M_Cells;
	bool bM_HasStarted = false;
	bool bM_KnowsGround = false;

	FVector M_LastPlace = FVector::ZeroVector;
	FVector M_Speed = FVector::ZeroVector;
	float M_HealthWanted = 1.f;
	float M_Health = 1.f;
	float M_BodyShare = 1.f;
	float M_Burn = 0.f;
	float M_SecondsToBurn = 0.f;
	TOptional<FVector> M_Victim;
	FVector M_DiveTarget = FVector::ZeroVector;
	float M_Dive = 0.f;

	void SetNumber(FName Name, float Value) const;
	void UpdateSpeed(float DeltaSeconds);
	void UpdateHealth(float DeltaSeconds);
	void UpdateDive(float DeltaSeconds);
	void UpdateGround();
	float LookAtCell(const FIntPoint& Cell) const;
	void MakeGroundMap();
	void SendGroundMap() const;
};
