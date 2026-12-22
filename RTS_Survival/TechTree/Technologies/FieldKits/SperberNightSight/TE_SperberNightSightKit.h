// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "TE_SperberNightSightKit.generated.h"

class ACPPTurretsMaster;
class ATankMaster;
class UMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UStreamableRenderAsset;

/** Where the Sperber lamp sits on one turret mesh; turrets are found at runtime by the mesh asset they show. */
USTRUCT(BlueprintType)
struct FSperberLampPlacement
{
	GENERATED_BODY()

	// Turret mesh asset (static or skeletal) as the turret shows it at runtime.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sperber Night Sight")
	TSoftObjectPtr<UStreamableRenderAsset> TurretMesh;

	// Location and rotation in the turret mesh's own space (scaled with the turret). The scale is the lamp's WORLD
	// scale, so a turret the vehicle Blueprint scales up (Panther II) does not stretch the lamp and its beam.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sperber Night Sight")
	FTransform LampTransform = FTransform::Identity;
};

/**
 * @brief Field modification kit "Sperber Night Sight": researched in a building expansion during a mission, never on
 * the campaign tech tree. Mounts the Sperber infrared lamp (one mesh with its fake beam) on the commander's cupola of
 * every Panther, and adds UBehSperberNightSight (+10% vision, +20% accuracy). The lamp is a component of the turret
 * actor, so it turns, hides and dies with it.
 * @note LampMesh / Placements: set on the kit's TEBP (Source/Tools/LampBeams/setup_lamp_beams.py).
 */
UCLASS()
class UTE_SperberNightSightKit : public UTechnologyEffect
{
	GENERATED_BODY()

public:
	UTE_SperberNightSightKit();

	/** Name of the lamp component on a turret actor; tests look it up by this name. */
	static const FName LampComponentName;

	UStaticMesh* GetLampMesh() const { return LampMesh; }
	const TArray<FSperberLampPlacement>& GetPlacements() const { return Placements; }

protected:
	virtual void ApplyOnTank_Internal(ATankMaster* Tank) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Technology|Sperber Night Sight")
	TObjectPtr<UStaticMesh> LampMesh = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Technology|Sperber Night Sight")
	TArray<FSperberLampPlacement> Placements;

public:
	/** @return True when the turret got a lamp (or already had one). */
	bool MountLampOnTurret(ACPPTurretsMaster* Turret) const;

private:
	/**
	 * @brief Finds the turret's mesh component whose asset has a placement; prefers a visible one.
	 * @param Turret The turret actor to search.
	 * @param OutPlacement The matching placement.
	 * @return The turret mesh component, or null when none of its meshes has a placement.
	 */
	UMeshComponent* FindTurretMeshWithPlacement(const ACPPTurretsMaster* Turret,
	                                            FSperberLampPlacement& OutPlacement) const;

	const FSperberLampPlacement* FindPlacementForAsset(const UObject* MeshAsset) const;

	UStaticMeshComponent* CreateLampComponent(ACPPTurretsMaster* Turret, UMeshComponent* TurretMesh,
	                                          const FSperberLampPlacement& Placement) const;

	static TArray<ACPPTurretsMaster*> GetTankTurrets(const ATankMaster* Tank);
	void ReportMissingPlacement(const ATankMaster* Tank) const;
};
