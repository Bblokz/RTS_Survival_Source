// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Camera/Settings/RTSVehicleWreckShakeSettings.h"
#include "VehicleWreckShakeTestSubsystem.generated.h"

class ATankMaster;
class UPlayerCameraController;
class URTSVehicleWreckShakeSubsystem;

/**
 * @brief -VehicleWreckShakeTest: player 1 vehicles are destroyed in front of the RTS camera on RTS_ToCopySmall, one
 * case at a time. Kubelwagen (light), Panzer IV H (medium) and Maus (heavy) on screen must each start their own wreck
 * shake, and the measured peak camera deviation must rise light < medium < heavy. A Maus off screen (checked with
 * ProjectWorldLocationToScreen) must not shake; three wrecks in one frame make one capped heavy shake; the player's
 * shake option off and a cinematic take-over block it. Also checks the weight classing of trains, harvesters and
 * aircraft. Logs RTS_WRECK_SHAKE_TEST lines and quits with RTS_WRECK_SHAKE_TEST RESULT PASS|FAIL.
 * Map tests only: compiles to nothing without RTS_WITH_MAP_TESTS.
 */
UCLASS()
class UVehicleWreckShakeTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

#if RTS_WITH_MAP_TESTS

private:
	enum class ECaseKind : uint8
	{
		OnScreen,
		OffScreen,
		Burst,
		PlayerOptionOff,
		Cinematic
	};

	enum class EStep : uint8
	{
		StartGame,
		SpawnCase,
		WaitLoaded,
		AimCamera,
		Settle,
		Kill,
		Measure,
		Done
	};

	struct FCase
	{
		FString Label;
		ECaseKind Kind = ECaseKind::OnScreen;
		TArray<FString> ClassPaths;
		EVehicleWreckShakeWeight ExpectedWeight = EVehicleWreckShakeWeight::Light;
		TArray<TWeakObjectPtr<ATankMaster>> Vehicles;
		FVector Spot = FVector::ZeroVector;
		// The vehicle only marks the spot: the shake of a fighter crashing there is requested instead of killing it.
		bool bIsAircraftCrash = false;
		float PeakDegrees = 0.f;
		float PeakFov = 0.f;
	};

	EStep M_Step = EStep::StartGame;
	TArray<FCase> M_Cases;
	int32 M_CaseIndex = 0;
	FVector M_Arena = FVector::ZeroVector;
	double M_StartRealSeconds = -1.0;
	float M_StepStartSeconds = 0.f;
	float M_OffScreenShiftCm = 0.f;
	bool bM_OffScreenSeenOnce = false;
	bool bM_OffScreenConfirmed = false;
	bool bM_ActiveChecked = false;
	int32 M_PlayCountBeforeKill = 0;
	int32 M_Passed = 0;
	int32 M_Failed = 0;

	void BuildCases();
	void CheckClassing();
	void CheckProfiles();
	bool TryStartGame() const;
	void KeepGameRunning() const;
	void EnterStep(EStep NewStep);
	void SpawnCase();
	bool AimCamera();
	void KillCase();
	bool GetIsShakeSettled(float InStep) const;
	void TickMeasure();
	void EvaluateCase();
	void NextCase();
	void SetGateOverrides(bool bApply) const;
	bool GetIsOffScreenByProjection(const ATankMaster& Vehicle) const;
	FVector GetCaseCentre() const;
	UPlayerCameraController* GetCameraController() const;
	URTSVehicleWreckShakeSubsystem* GetShakeSubsystem() const;
	int32 CountActiveWreckShakes(EVehicleWreckShakeWeight& OutWeight, float& OutScale) const;
	void Check(bool bCondition, const FString& Name, const FString& Detail);
	void Finish(const FString& Reason);
	bool TryGetGroundZ(const FVector& Location, float& OutGroundZ) const;
	float GetGameSeconds() const;
#endif
};
