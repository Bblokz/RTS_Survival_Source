// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/MasterObjects/ActorObjectsMaster.h"

#include "RTSNavigator.generated.h"


class UVehiclePathFollowingComponent;

USTRUCT()
struct FVehicleAgent
{
	GENERATED_BODY()

	UPROPERTY()
	UVehiclePathFollowingComponent* Vehicle = nullptr;

	UPROPERTY()
	float AgentRadius = 100.0f;

	UPROPERTY()
	float AgentQueryRange = 1000.0f;
	
};

class UVehiclePathFollowingComponent;
UCLASS()
class ARTSNavigator : public AActorObjectsMaster
{
	GENERATED_BODY()

public:
	// Sets default values for this actor's properties
	ARTSNavigator(const FObjectInitializer& ObjectInitializer);

	void RegisterWithNavigator(UVehiclePathFollowingComponent* Vehicle);

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<UVehiclePathFollowingComponent>> M_TVehicles;
};
