// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "HEShellKnockdownTestSubsystem.generated.h"

class ASquadController;
class ASquadUnit;
enum class EWeaponShellType : uint8;

enum class EHEShellKnockdownTestStep : uint8
{
	StartGame,
	WaitUnits,
	Fire,
	CheckKnocked,
	CheckRecovered,
	FireAfterWindow,
	Done
};

/**
 * @brief -HEShellKnockdownTest (optionally -HEShellKnockdownTestAt=X,Y): checks the radius curve, then lands shells
 * (FHEShellKnockdown::KnockDown, the call AProjectile makes next to its splash) beside Mosin squads at set distances:
 * 75 mm HE knocks over a squad close by but not one just outside its radius, 150 mm and 380 mm HE reach further,
 * 50 mm HE and 150 mm AP knock nobody over, and a shell knocks over neither its shooter's nor his ally's soldiers.
 * Afterwards every knocked-down squad must be up again; a 75 mm shell landing beside the first squad right after it
 * stood up leaves it standing (recovery window), and one landing after the window knocks it down again. Logs
 * RTS_HE_KNOCKDOWN_TEST lines and quits with RTS_HE_KNOCKDOWN_TEST RESULT PASS|FAIL. Map tests only: compiles to nothing without RTS_WITH_MAP_TESTS.
 */
UCLASS()
class RTS_SURVIVAL_API UHEShellKnockdownTestSubsystem : public UTickableWorldSubsystem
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
	struct FTestShell
	{
		EWeaponShellType ShellType = {};
		int32 CalibreMm = 0;
		uint8 Shooter = 2;
	};

	struct FImpactSite
	{
		FString Label;
		TArray<FTestShell> Shells;
		FVector Location = FVector::ZeroVector;
	};

	struct FSiteSquad
	{
		FString Label;
		int32 SiteIndex = 0;
		uint8 Player = 1;
		// Distance from the impact along X; the soldiers stand in a file across it.
		float DistanceCm = 0.f;
		float Side = 1.f;
		bool bExpectKnocked = false;
		TWeakObjectPtr<ASquadController> Squad;
		TArray<TWeakObjectPtr<ASquadUnit>> Soldiers;
		bool bWasKnockedDown = false;
	};

	EHEShellKnockdownTestStep M_Step = EHEShellKnockdownTestStep::StartGame;
	FVector M_Arena = FVector::ZeroVector;
	TArray<FImpactSite> M_Sites;
	TArray<FSiteSquad> M_Squads;
	double M_StartRealSeconds = -1.0;
	float M_StepStartSeconds = 0.f;
	int32 M_Passed = 0;
	int32 M_Failed = 0;

	bool TryStartGame() const;
	void KeepGameRunning() const;
	void CheckRadii();
	void SpawnUnits();
	void PlaceSquads();
	void Fire();
	void CheckKnocked();
	void CheckRecovered();
	void FireAtFirstSquad(bool bExpectKnocked, const FString& CheckName);
	void FireAfterWindow();
	void Finish(const FString& Reason);
	void Check(bool bCondition, const FString& Name, const FString& Detail);
	bool TryGetGroundZ(const FVector& Location, float& OutGroundZ) const;
	float GetGameSeconds() const;
	static bool GetIsSquadKnockedDown(const ASquadController& Squad);

#endif
};
