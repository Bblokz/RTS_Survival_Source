// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZilWreckTestSubsystem.generated.h"

class AActor;
class AConvoy;
class ACPPController;
class ASceneCapture2D;
class AScavengeableObject;
class ASquadController;
class ATankMaster;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
struct FConvoyCargoCache;

enum class EZilWreckTestStep : uint8
{
	WaitingForGameStart,
	WaitingForTrucks,
	WaitingForWreck,
	WaitingForWheelsToLand,
	WaitingForConvoyTruck,
	WaitingForConvoyCache,
	WaitingForScavengers,
	WaitingForScavenge,
	Done
};

/**
 * @brief Map test for the Zil cargo truck hit collision, wreck wheel toss, rack scavenge mesh and the convoy cargo on
 * the truck's own wreck; started with -ZilWreckValidate (spot: -ZilWreckAt=X,Y, pictures: -ZilWreckDir=<dir>,
 * hit grid only: -ZilWreckHitsOnly, convoy: -ZilWreckConvoy=<definition path>, shoot the cargo wreck apart:
 * -ZilWreckDestroyCargoWreck). Logs RTS_ZILWRECK lines and quits.
 */
UCLASS()
class RTS_SURVIVAL_API UZilWreckTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	// The game boots paused behind the start widget; the test has to tick to start it.
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	bool bM_IsActive = false;
	bool bM_IsFinished = false;
	bool bM_IsSuppressingErrorDialogs = false;
	bool bM_HitsOnly = false;
	bool bM_TookFlightPicture = false;
	// -ZilWreckDestroyCargoWreck: the convoy wreck holding the cargo is destroyed; the cache class must replace it.
	bool bM_DestroyCargoWreck = false;
	bool bM_DidDestroyCargoWreck = false;
	FString M_ConvoyDefinitionPath;
	FVector M_AmmoDeathLocation = FVector::ZeroVector;
	EZilWreckTestStep M_Step = EZilWreckTestStep::WaitingForGameStart;
	double M_StartRealSeconds = 0.0;
	float M_StepStartGameSeconds = 0.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	FVector M_Centre = FVector::ZeroVector;
	FVector M_DeathLocation = FVector::ZeroVector;
	FString M_PictureDirectory;
	int32 M_ConvoyTruckMemberId = INDEX_NONE;

	TWeakObjectPtr<ACPPController> M_PlayerController;
	TArray<TWeakObjectPtr<ATankMaster>> M_Trucks;
	TWeakObjectPtr<AScavengeableObject> M_Wreck;
	TWeakObjectPtr<AConvoy> M_Convoy;
	// The convoy wreck holding the cargo, and the player squad sent to scavenge it.
	TWeakObjectPtr<AScavengeableObject> M_CargoWreck;
	TWeakObjectPtr<ASquadController> M_ScavengerSquad;
	// Wheels the toss threw off the parked truck's wreck; checked again once they landed.
	TArray<TWeakObjectPtr<UStaticMeshComponent>> M_ThrownWheels;

	UPROPERTY()
	TObjectPtr<ASceneCapture2D> M_Capture;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> M_RenderTarget;

	float GetGameSeconds() const;
	float GetSecondsInStep() const;
	void EnterStep(EZilWreckTestStep NewStep);
	void Check(bool bCondition, const FString& Description, const FString& Details);
	void Finish(const TCHAR* Reason);
	void TakePicture(const FVector& LookAt, const FString& FileName);

	void TickWaitingForGameStart(double RealSeconds);
	void TickWaitingForTrucks();
	void TickWaitingForWreck();
	void TickWaitingForWheelsToLand();
	void TickWaitingForConvoyTruck();
	void TickWaitingForConvoyCache();
	void TickWaitingForScavengers();
	void TickWaitingForScavenge();
	const FConvoyCargoCache* FindConvoyTruckCache() const;

	/** @brief Shoots a weapon-channel ray grid at the truck from five sides and logs how many rays hit it. */
	void CheckHitGrid(ATankMaster& Truck);
	void CheckWreckParts(AScavengeableObject& Wreck);
	void StartTestConvoy();
	AScavengeableObject* FindWreckNear(const FVector& Location) const;
	static TArray<UStaticMeshComponent*> GetWheelParts(const AActor& Wreck);
	static void KillUnit(AActor& Unit);
};
