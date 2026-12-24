// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "KnuckleCraneUnloadStation.h"

#include "RefineryTwinCraneUnloadStation.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/** The moving parts of the level-luffing crane: the house slews on the pedestal, the boom and jib hang from it. */
struct FLuffingCraneRig
{
	TWeakObjectPtr<UStaticMeshComponent> House;
	TWeakObjectPtr<UStaticMeshComponent> Boom;
	TWeakObjectPtr<UStaticMeshComponent> Jib;
	TWeakObjectPtr<UStaticMeshComponent> Tie;
};

/**
 * @brief The Strike Division refinery's "Zwilling" drop-off (concept B): two Radixite bays side by side in front of
 * the truck nose, each with its own crane.
 * Bay 0 (-Y) keeps the knuckle-boom loader on its portal; bay 1 (+Y) gets a level-luffing pedestal crane
 * (Wippdrehkran) outside the front-right corner. Both tip paths form one open rail (knuckle hopper -> bed -> luffing
 * hopper); bay 0 runs along it, bay 1 against it. The luffing beak rides LuffRailHeightOffset above the knuckle's tip
 * and drops at its own point behind the knuckle's, so the two never meet.
 * @note Rig numbers mirror _AssetSource/RefineryUnloadCrane/build_twin_cranes.py (which also sweeps both cranes for
 * clashes); see Docs/Units/RefineryUnloadCrane.md.
 */
UCLASS()
class ARefineryTwinCraneUnloadStation : public AKnuckleCraneUnloadStation
{
	GENERATED_BODY()

public:
	ARefineryTwinCraneUnloadStation();

protected:
	virtual void OnTrolleyCreated(FUnloadTrolley& Trolley) override;
	virtual void UpdateTrolleyVisuals(const FUnloadTrolley& Trolley) const override;

	// Slew axis of the luffing crane (station frame, cm); Z is the ring top the house turns on.
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Rig")
	FVector LuffSlewAxis = FVector(420.f, 620.f, 318.f);

	// Boom foot pin in the house (X forward towards the jib, Y up), cm.
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Rig")
	FVector2D LuffBoomPivot = FVector2D(70.f, 100.f);

	// Boom foot pin to the elbow pin (cm).
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Rig", meta=(ClampMin="10"))
	float LuffBoomLength = 650.f;

	// Elbow pin to the beak sheave (cm); the beak is where the rail puts this bay's "trolley".
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Rig", meta=(ClampMin="10"))
	float LuffJibFrontLength = 380.f;

	// Elbow pin to the tie eye on the jib's tail (cm).
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Rig", meta=(ClampMin="0"))
	float LuffJibRearLength = 170.f;

	// A-frame apex the tie hangs from (house frame, X forward, Y up), cm.
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Rig")
	FVector2D LuffTieApex = FVector2D(-70.f, 430.f);

	// Length the tie mesh is modelled at along +X; it is scaled to the apex-to-eye distance.
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Rig", meta=(ClampMin="1"))
	float LuffTieModelLength = 100.f;

	// Static pedestal (station frame, like the portal).
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Meshes")
	TObjectPtr<UStaticMesh> LuffPedestalMesh;

	// Origin on the slew axis at the ring top, +X towards the jib.
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Meshes")
	TObjectPtr<UStaticMesh> LuffHouseMesh;

	// Origin on the boom foot pin, boom along +X, elbow pin at LuffBoomLength.
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Meshes")
	TObjectPtr<UStaticMesh> LuffBoomMesh;

	// Origin on the elbow pin, beak sheave at +X LuffJibFrontLength, tie eye at -X LuffJibRearLength.
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Meshes")
	TObjectPtr<UStaticMesh> LuffJibMesh;

	// Origin on the apex pin, along +X, LuffTieModelLength long.
	UPROPERTY(EditDefaultsOnly, Category="Luffing Crane|Meshes")
	TObjectPtr<UStaticMesh> LuffTieMesh;

private:
	static constexpr int32 LuffBayIndex = 1;

	FLuffingCraneRig M_LuffRig;

	void BuildTwinDefaults();
	void PoseLuffingCrane(const FVector& BeakWorld) const;
};
