// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "ShieldRailStorageSettings.generated.h"

class UStaticMesh;

/**
 * @brief The stores and cranes of the HQ of a Shield rail base. First values that the owner has not looked at yet.
 * Project Settings > RTS Shield Rail Storage.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Shield Rail Storage"))
class RTS_SURVIVAL_API UShieldRailStorageSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UShieldRailStorageSettings();

	/** @return Every mesh of the stores and cranes, so that a co-op match loads them before it starts. */
	TArray<FSoftObjectPath> GetAssets() const;

	/** @return The extra storage of the resource, 0 for one without a store. */
	int32 GetExtraStorage(ERTSResourceType Resource) const;

	// Walls and floor of the stores; its collision keeps vehicles and shells out.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Bins;

	// The rail with its painted beams and posts, and the marks of the bays.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Gantry;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> RadixitePile;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> MetalPile;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> PartsPile;

	// What the hoist carries.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> PartsCrate;

	// These come from the crane of the German HQ, with its paint.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> TrolleyBody;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Rope;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> GrabHead;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Jaw;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Crystal;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Ingot;

	// On top of what the Soviet HQ stores (1000 radixite, 500 metal, 250 vehicle parts, the same as the German HQ).
	UPROPERTY(Config, EditAnywhere, Category = "Storage (unreviewed)", meta = (ClampMin = "0"))
	int32 ExtraRadixite = 0;

	UPROPERTY(Config, EditAnywhere, Category = "Storage (unreviewed)", meta = (ClampMin = "0"))
	int32 ExtraMetal = 0;

	UPROPERTY(Config, EditAnywhere, Category = "Storage (unreviewed)", meta = (ClampMin = "0"))
	int32 ExtraVehicleParts = 0;

	// The HQ of an AI stores nothing: its harvesters go to its refineries. Its stores look this full.
	UPROPERTY(Config, EditAnywhere, Category = "Storage (unreviewed)", meta = (ClampMin = "0", ClampMax = "1"))
	float ShownFillWithoutStorage = 0.5f;
};
