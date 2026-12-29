// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PurpleDeathDevourMatchTest.generated.h"

class ASquadController;
class UPurpleDeathGrowthSubsystem;
struct FPurpleDeathBody;
struct FRuinSectionEvent;

/**
 * @brief Runs in both games of a Paris match started with -RTSPurpleDevourTest, without any case of the mission
 * (play_paris.ps1 -Case Play). The host opens the nest that is nearest to a house and parks vehicles in its cover: a
 * light, a medium and a heavy one stay, one drives out in time, one is shot dead there. Both sides wait until the three
 * are gone, a house has fallen and the cover stands where it was. A half-track there carries a squad, which must get
 * out in time. At the end one more light vehicle is taken; the guest drops out while it sinks and joins again.
 * Writes RTS_PD_TEST lines and a verdict, then quits.
 * Not in a shipping build.
 */
UCLASS()
class UPurpleDeathDevourMatchTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableInEditor() const override { return false; }

private:
	struct FParked
	{
		const TCHAR* Name = TEXT("");
		TWeakObjectPtr<AActor> Unit;
		TWeakObjectPtr<ASquadController> Passengers;
		double SpawnedAt = 0.0;
		int32 Kind = 0;
		bool bWasTaken = false;
		bool bIsOver = false;
		bool bHasBoarded = false;
	};

	TArray<FParked> M_Parked;
	TMap<TWeakObjectPtr<AActor>, FBox> M_Fallen;
	TArray<FBox> M_FreedPlaces;
	FDelegateHandle M_LandedHandle;
	double M_NextStepSeconds = 0.0;
	double M_StartSeconds = 0.0;
	double M_NextReportSeconds = 0.0;
	float M_WorstTickMs = 0.f;
	double M_SumTickMs = 0.0;
	int32 M_NumTicks = 0;
	int32 M_NumTries = 0;
	bool bM_HasParked = false;
	bool bM_WasShotDead = false;
	bool bM_HavePassengersLeft = false;
	// The first part is over; the rest is about the guest that joins again.
	bool bM_HasPassedMain = false;
	bool bM_IsLateGone = false;
	int32 M_NumTakenInMain = 0;
	double M_LeaveSeconds = 0.0;
	double M_QuitSeconds = 0.0;

	static const FPurpleDeathBody* FindNest(const UPurpleDeathGrowthSubsystem& Growth);
	void OpenNest(UPurpleDeathGrowthSubsystem& Growth) const;
	void Start(UPurpleDeathGrowthSubsystem& Growth, double Now);
	void Park(const UPurpleDeathGrowthSubsystem& Growth, const FVector& Nest, int32 Kind, double Now);
	bool FindPlace(const UPurpleDeathGrowthSubsystem& Growth, const FVector& Nest, FVector& OutPlace) const;
	AActor* Spawn(const struct FTrainingOption& Option, const FTransform& Spot) const;
	void StepPassengers(FParked& Parked);
	void StepParked(const UPurpleDeathGrowthSubsystem& Growth, int32 Index, const FVector& Nest, double Now);
	void WatchParked(const UPurpleDeathGrowthSubsystem& Growth, const FVector& Nest, double Now);
	void EndParked(const UPurpleDeathGrowthSubsystem& Growth, int32 Index, const FVector& Nest, double Now);
	void Shoot(AActor& Unit) const;
	void DriveOut(AActor& Unit, const FVector& Nest) const;
	void OnSectionLanded(const FRuinSectionEvent& Event);
	static float GetCoveredShare(const UPurpleDeathGrowthSubsystem& Growth, const FBox& Place);
	bool GetIsAnyFreedPlaceCovered(const UPurpleDeathGrowthSubsystem& Growth) const;
	void Judge(const UPurpleDeathGrowthSubsystem& Growth, double Now);
	bool GetHasPassedMain(const UPurpleDeathGrowthSubsystem& Growth) const;
	/** @brief The guest drops out one second after it saw the last vehicle go down. @return True when this side is done. */
	bool StepReturn(const UPurpleDeathGrowthSubsystem& Growth, double Now);
	void Report(const UPurpleDeathGrowthSubsystem& Growth) const;
	bool GetHasReturned() const;
	bool GetIsHost() const;
};
