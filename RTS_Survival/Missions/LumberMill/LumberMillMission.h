// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "LumberMillMission.generated.h"

class ASquadController;
class AEnemyWaveSpawner;
class UBoxComponent;
class ANomadicVehicle;
class UTextRenderComponent;
class AStaticMeshActor;

/** Dedicated mill intake. Accepts a commanded delivery without crediting the player's resource storage. */
UCLASS()
class RTS_SURVIVAL_API UMillFuelIntake : public UResourceDropOff
{
    GENERATED_BODY()
public:
    void OpenBay(UMeshComponent* Bay);
    virtual FVector GetDropOffLocationNotThreadSafe() const override;
    int32 GetFuel() const { return M_Fuel; }
    int32 ConsumeFuel(int32 Requested);
private:
    virtual bool UsesEconomyStorage() const override { return false; }
    virtual int32 AddDroppedOffResources(ERTSResourceType ResourceType, int32 Amount) override;
    int32 M_Fuel = 0;
};

/** Campaign sawmill controller. The level supplies the guards, base site, waves, timber spans and far landing. */
UCLASS()
class RTS_SURVIVAL_API ALumberMillMission : public AActor
{
    GENERATED_BODY()
public:
    ALumberMillMission();
    bool BindLevel(AStaticMeshActor& Machine);
    virtual void Tick(float DeltaSeconds) override;
protected:
    virtual void BeginPlay() override;
    UPROPERTY(EditInstanceOnly, Category="Lumber Mill")
    TArray<TObjectPtr<ASquadController>> Garrison;
    UPROPERTY(EditInstanceOnly, Category="Lumber Mill")
    TArray<TObjectPtr<AEnemyWaveSpawner>> Waves;
    UPROPERTY(EditInstanceOnly, Category="Lumber Mill")
    TArray<TObjectPtr<AActor>> BridgeSections;
    UPROPERTY(EditInstanceOnly, Category="Lumber Mill")
    FVector BaseSite;
    UPROPERTY(EditInstanceOnly, Category="Lumber Mill")
    FVector RallyPoint;
    UPROPERTY(EditInstanceOnly, Category="Lumber Mill")
    FVector DepotSite;
    UPROPERTY(EditInstanceOnly, Category="Lumber Mill")
    TSubclassOf<AActor> RefineryClass;
    UPROPERTY(EditInstanceOnly, Category="Lumber Mill")
    TSubclassOf<ANomadicVehicle> HeadquartersClass;
    UPROPERTY(EditInstanceOnly, Category="Lumber Mill")
    TSubclassOf<AActor> HarvesterClass;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UStaticMeshComponent> UnloadingBay;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UMillFuelIntake> Intake;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UTextRenderComponent> MillSign;
private:
    enum class EPhase : uint8 { Capture, Deploy, Defend, Cross, Complete };
    EPhase M_Phase = EPhase::Capture;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UBoxComponent>> M_ClosedSpanModifiers;
    int32 M_Work = 0;
    bool HasPlayerSquadNear(const FVector& Site, float Radius) const;
    bool GarrisonCleared() const;
    void OpenBaseSite();
    void StartDefence();
    void CutTimber();
    void SetBridgeSection(int32 Index, bool bBuilt) const;
    void SetSign(const FString& Text) const;
};

UCLASS()
class RTS_SURVIVAL_API ULumberMillLevelSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& World) override;
};
