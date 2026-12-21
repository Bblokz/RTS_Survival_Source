// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "RTSMenuBattleVista.generated.h"

class UBillboardComponent;

/**
 * @brief Place on the start map next to a landmark: one authored camera move (a slow pan, crane or dolly) the menu
 * battle camera plays as the establishing shot of battles in its region, and as a cutaway from battles elsewhere.
 * The camera eases from CameraStart to CameraEnd while its aim eases from LookStart to LookEnd (all relative to the
 * actor, with editor widgets).
 */
UCLASS()
class ARTSMenuBattleVista : public AActor
{
	GENERATED_BODY()

public:
	ARTSMenuBattleVista();

	FName GetRegion() const { return M_Region; }
	float GetDurationSeconds() const { return M_DurationSeconds; }
	float GetFieldOfView() const { return M_FieldOfView; }
	bool GetIsEstablishingShot() const { return bM_UseAsEstablishingShot; }
	bool GetIsCutaway() const { return bM_UseAsCutaway; }

	/**
	 * @brief The camera pose along the move.
	 * @param Alpha 0 at the start of the move, 1 at its end; eased in and out here.
	 * @param OutLocation World location of the camera.
	 * @param OutLookAt World point the camera aims at.
	 */
	void GetPose(const float Alpha, FVector& OutLocation, FVector& OutLookAt) const;

private:
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USceneComponent> M_VistaRoot;

#if WITH_EDITORONLY_DATA
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UBillboardComponent> M_Billboard;
#endif

	// Region of the arenas whose battles open on this shot (the arena setting of the same name).
	UPROPERTY(EditAnywhere, Category = "MenuBattle")
	FName M_Region = TEXT("Reichstag");

	UPROPERTY(EditAnywhere, Category = "MenuBattle", meta = (MakeEditWidget = true))
	FVector M_CameraStart = FVector(-6000.f, -3000.f, 2500.f);

	UPROPERTY(EditAnywhere, Category = "MenuBattle", meta = (MakeEditWidget = true))
	FVector M_CameraEnd = FVector(-6000.f, 3000.f, 2000.f);

	UPROPERTY(EditAnywhere, Category = "MenuBattle", meta = (MakeEditWidget = true))
	FVector M_LookStart = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "MenuBattle", meta = (MakeEditWidget = true))
	FVector M_LookEnd = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "MenuBattle", meta = (ClampMin = "10", ClampMax = "120"))
	float M_FieldOfView = 50.f;

	UPROPERTY(EditAnywhere, Category = "MenuBattle", meta = (ClampMin = "2"))
	float M_DurationSeconds = 7.f;

	UPROPERTY(EditAnywhere, Category = "MenuBattle")
	bool bM_UseAsEstablishingShot = true;

	UPROPERTY(EditAnywhere, Category = "MenuBattle")
	bool bM_UseAsCutaway = true;
};
