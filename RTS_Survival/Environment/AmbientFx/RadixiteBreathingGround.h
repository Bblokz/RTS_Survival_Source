// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RadixiteBreathingGround.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class ERadixiteBreathStyle : uint8
{
	DustSigh,
	PressureTiles
};

/** @brief Place the Dust Sigh or Pressure Tiles Blueprint at ground height and rotate it to suit the room. */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API ARadixiteBreathingGround : public AActor
{
	GENERATED_BODY()

public:
	ARadixiteBreathingGround();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	// Starts an immediate breath when idle. Useful for synchronizing a nearby prop or mission event.
	UFUNCTION(BlueprintCallable, Category = "Radixite Breath")
	void PlayBreath();

protected:
	virtual void BeginPlay() override;

private:
	static constexpr int32 TileCount = 4;

	UPROPERTY(EditDefaultsOnly, Category = "Radixite Breath")
	ERadixiteBreathStyle M_Style = ERadixiteBreathStyle::DustSigh;

	UPROPERTY(EditAnywhere, Category = "Radixite Breath")
	bool bM_AutoPlay = true;

	UPROPERTY(EditAnywhere, Category = "Radixite Breath", meta = (ClampMin = "0.1", Units = "s"))
	FVector2D M_FirstDelay = FVector2D(3.0, 9.0);

	UPROPERTY(EditAnywhere, Category = "Radixite Breath", meta = (ClampMin = "0.1", Units = "s"))
	FVector2D M_IdleDelay = FVector2D(13.0, 27.0);

	UPROPERTY(EditAnywhere, Category = "Radixite Breath", meta = (ClampMin = "-200", ClampMax = "200", Units = "cm"))
	float M_DustDriftDistance = 84.0f;

	UPROPERTY(EditAnywhere, Category = "Radixite Breath", meta = (ClampMin = "1", ClampMax = "18", Units = "cm"))
	float M_TileRise = 10.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Radixite Breath|Assets")
	TObjectPtr<UStaticMesh> M_SurfaceCardMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Radixite Breath|Assets")
	TObjectPtr<UMaterialInterface> M_SurfaceMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Radixite Breath|Assets")
	TObjectPtr<UMaterialInterface> M_VaporMaterial;

	UPROPERTY(EditDefaultsOnly, Category = "Radixite Breath|Assets")
	TObjectPtr<UStaticMesh> M_TileMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Radixite Breath|Assets")
	TObjectPtr<UStaticMesh> M_DrainMesh;

	UPROPERTY(EditAnywhere, Category = "Radixite Breath|Assets")
	TObjectPtr<USoundBase> M_BreathSound;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USceneComponent> M_Anchor;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> M_Fissure;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> M_Vapor;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> M_Drain;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> M_Tiles;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> M_Seams;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_FissureInstance;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_VaporInstance;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> M_SeamInstances;

	FTimerHandle M_IdleTimer;
	float M_Elapsed = 0.0f;
	bool bM_Ready = false;

	UStaticMeshComponent* CreateVisual(FName Name, const FVector& Position, const FVector& Scale);
	void BeginPlay_CreateMaterialInstances();
	bool GetHasRequiredAssets() const;
	void ScheduleBreath(const FVector2D& DelayRange);
	void UpdateDust(float Time);
	void UpdateTiles(float Time);
	void FinishBreath();
};
