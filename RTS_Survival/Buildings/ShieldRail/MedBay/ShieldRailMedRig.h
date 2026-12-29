// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "ShieldRailMedHood.h"

class AActor;
class UActorComponent;
class UPointLightComponent;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** @brief The moving parts of the med bay in the world: ribs, bow, canvas, ropes, medics, lamps, stove and its smoke. */
class FShieldRailMedRig
{
public:
	/** @param Root The mesh of the building; every part hangs on it. */
	void Create(AActor& Owner, UStaticMeshComponent& Root);
	/** Takes every part away again. */
	void Destroy();
	bool GetIsMade() const { return M_Bow.IsValid(); }
	/** Puts ribs, ropes and canvas where the bow says. */
	void ShowHood(double BowAngle);
	/** Lamps and stove. */
	void ShowWork(bool bIsAtWork);
	/** @param Seconds Of the world; the medics turn from one patient to the other while they work. */
	void MoveMedics(double Seconds) const;
	/** The stove smokes; to be called again and again while it burns. */
	void Smoke(double Now);
	/** @return The box round everything that moves, in the axes of the bay. */
	FBox GetMovingBounds() const;

private:
	using FPart = TWeakObjectPtr<UStaticMeshComponent>;

	TArray<TWeakObjectPtr<UActorComponent>> M_All;
	FPart M_Ribs[ShieldRailMedHood::PleatCount];
	FPart M_Bow;
	FPart M_Ropes[2];
	FPart M_Signals[2];
	FPart M_Glow;
	FPart M_Lamp;
	TArray<FPart> M_Medics;
	TWeakObjectPtr<UProceduralMeshComponent> M_Canvas;
	TWeakObjectPtr<UPointLightComponent> M_Light;
	double M_NextPuff = 0.0;
	FShieldRailMedCanvas M_Cloth;

	UStaticMeshComponent* AddPart(AActor& Owner, UStaticMeshComponent& Root, UStaticMesh* Mesh);
	void AddLight(AActor& Owner, UStaticMeshComponent& Root);
	/** Soldiers walk round the canvas behind and beside them instead of through it. */
	void AddWalls(AActor& Owner, UStaticMeshComponent& Root);
	/** Lets the player click the open floor; the mesh has no collision there, because its edge would stop the soldiers. */
	void AddClickFloor(AActor& Owner, UStaticMeshComponent& Root);
};
