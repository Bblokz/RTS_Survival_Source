// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"

#include "ParisMetroStation.generated.h"

class UBoxComponent;
class UMaterialInterface;
class UPointLightComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class UStaticMeshComponent;

// How the station looks once the Burrowers are free, and how fast it gets there.
USTRUCT(BlueprintType)
struct FParisMetroOpenedLook
{
	GENERATED_BODY()

	// Where the barricade ends up, relative to its closed place.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Metro")
	FTransform BarricadeOffset = FTransform::Identity;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Metro", meta=(ClampMin="0.0"))
	float MoveSeconds = 2.6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Metro")
	FLinearColor LampColor = FLinearColor(0.35f, 1.f, 0.45f);

	// Glass of the signal lamp while opened; the closed one is whatever the lamp mesh carries.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Metro")
	TObjectPtr<UMaterialInterface> LampMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Metro")
	TObjectPtr<USoundBase> MoveSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Metro")
	TObjectPtr<USoundAttenuation> SoundAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Metro")
	TObjectPtr<USoundConcurrency> SoundConcurrency;
};

/**
 * @brief The last metro station of Coop_Paris. The mission calls SetOpened on both players' machines; the actor sends
 * nothing itself. It ticks only while the barricade moves. Meshes and navigation boxes are set in the Blueprint.
 */
UCLASS()
class AParisMetroStation : public AEnvironmentActor
{
	GENERATED_BODY()

public:
	AParisMetroStation(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaTime) override;

	// Pulls the barricade aside (or puts it back) and frees the way through it. Repeated calls do nothing; a call
	// before BeginPlay shows the final state at once.
	UFUNCTION(BlueprintCallable, Category="Metro")
	void SetOpened(const bool bOpened);

	UFUNCTION(BlueprintPure, Category="Metro")
	bool GetIsOpened() const { return bM_IsOpened; }

	// Clear ground in front of the station where the rescued squads step out.
	UFUNCTION(BlueprintPure, Category="Metro")
	FVector GetRescueExitLocation() const;

	// Behind the barricade, reachable once opened: for squads that should be seen walking out.
	UFUNCTION(BlueprintPure, Category="Metro")
	FVector GetRescueInsideLocation() const;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Metro")
	TObjectPtr<USceneComponent> StationRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Metro")
	TObjectPtr<UStaticMeshComponent> StationMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Metro")
	TObjectPtr<UStaticMeshComponent> BarricadeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Metro")
	TObjectPtr<UStaticMeshComponent> SignalLampMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Metro")
	TObjectPtr<UPointLightComponent> SignalLight;

	// Blocks navigation at the closed barricade; switched off when it opens.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Metro")
	TObjectPtr<UBoxComponent> BarricadeNavBlock;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Metro")
	TObjectPtr<USceneComponent> RescueExit;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Metro")
	TObjectPtr<USceneComponent> RescueInside;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Metro")
	FParisMetroOpenedLook OpenedLook;

private:
	void BeginPlay_SetupCollision() const;
	void BeginPlay_RememberClosedLook();
	void ApplyLamp() const;
	void ApplyNavigation() const;
	void ApplyBarricadePose() const;
	void PlayMoveSound() const;

	bool bM_IsOpened = false;

	// 0 closed, 1 opened.
	float M_OpenAmount = 0.f;

	FTransform M_ClosedBarricadeTransform = FTransform::Identity;
	FLinearColor M_ClosedLampColor = FLinearColor::White;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> M_ClosedLampMaterial;
};
