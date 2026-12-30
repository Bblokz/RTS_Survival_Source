// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "ShieldRailWorksSettings.generated.h"

class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;
class UStaticMesh;

/** @brief Smoke or steam on a building, in the frame of its mesh. */
USTRUCT(BlueprintType)
struct FShieldRailWorksSmoke
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Smoke")
	FVector Place = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Smoke")
	TSoftObjectPtr<UNiagaraSystem> Effect;

	UPROPERTY(EditAnywhere, Category = "Smoke")
	float Scale = 1.f;

	// Only while something is trained; otherwise as long as the building stands.
	UPROPERTY(EditAnywhere, Category = "Smoke")
	bool bOnlyAtWork = false;
};

/** @brief A light on a building, in the frame of its mesh. */
USTRUCT(BlueprintType)
struct FShieldRailWorksLight
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Light")
	FVector Place = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Light")
	FLinearColor Colour = FLinearColor::White;

	UPROPERTY(EditAnywhere, Category = "Light")
	float Intensity = 5000.f;

	UPROPERTY(EditAnywhere, Category = "Light")
	float Reach = 500.f;

	// What is left of it while nothing is trained.
	UPROPERTY(EditAnywhere, Category = "Light", meta = (ClampMin = "0", ClampMax = "1"))
	float IdleShare = 1.f;
};

/** @brief What one building with moving parts sounds and looks like. */
USTRUCT(BlueprintType)
struct FShieldRailWorksDesign
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Building")
	EBuildingExpansionType Building = EBuildingExpansionType::BXT_Invalid;

	// Length of the loop that runs while something is trained; WorkSound has to be as long.
	UPROPERTY(EditAnywhere, Category = "Building", meta = (ClampMin = "0.1"))
	float WorkSeconds = 24.f;

	// The machines unload a supply train instead: they run while one stands there.
	UPROPERTY(EditAnywhere, Category = "Building")
	bool bWorksForTrain = false;

	UPROPERTY(EditAnywhere, Category = "Building")
	TSoftObjectPtr<UStaticMesh> Wreck;

	UPROPERTY(EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundBase> IdleSound;

	UPROPERTY(EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundBase> WorkSound;

	UPROPERTY(EditAnywhere, Category = "Sound")
	TSoftObjectPtr<USoundBase> StartSound;

	UPROPERTY(EditAnywhere, Category = "Sound")
	FVector SoundPlace = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Look")
	TArray<FShieldRailWorksSmoke> Smokes;

	UPROPERTY(EditAnywhere, Category = "Look")
	TArray<FShieldRailWorksLight> Lights;
};

/**
 * @brief The Gun Works and the Guards House of a Shield rail base: sounds, smoke, lights and wrecks. First values that the
 * owner has not looked at yet. Project Settings > RTS Shield Rail Works.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Shield Rail Works"))
class RTS_SURVIVAL_API UShieldRailWorksSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UShieldRailWorksSettings();

	/** @return The design of a building; null for one without. */
	const FShieldRailWorksDesign* FindDesign(EBuildingExpansionType Building) const;

	/** @return Every asset of these buildings, so that it is cooked and loaded before a match. */
	TArray<FSoftObjectPath> GetAssets() const;

	UPROPERTY(Config, EditAnywhere, Category = "Buildings")
	TArray<FShieldRailWorksDesign> Designs;

	UPROPERTY(Config, EditAnywhere, Category = "Sound (unreviewed)")
	TSoftObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(Config, EditAnywhere, Category = "Sound (unreviewed)", meta = (ClampMin = "0"))
	float IdleVolume = 0.45f;

	UPROPERTY(Config, EditAnywhere, Category = "Sound (unreviewed)", meta = (ClampMin = "0"))
	float WorkVolume = 0.7f;

	UPROPERTY(Config, EditAnywhere, Category = "Sound (unreviewed)", meta = (ClampMin = "0"))
	float StartVolume = 0.7f;

	UPROPERTY(Config, EditAnywhere, Category = "Wreck (unreviewed)", meta = (ClampMin = "0"))
	float WreckSeconds = 40.f;
};
