// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Behaviours/Derived/ExperienceLevelBehaviour/TankExperienceBehaviour.h"
#include "FieldKitTraverseTestSubsystem.generated.h"

UENUM()
enum class EFieldKitTraverseTestPhase : uint8
{
	WaitingForStart,
	// The hosts are out; their turret speeds are measured before the kit is researched.
	BeforeResearch,
	// The kit is researched; the stunned host waits until its stun ran out.
	AfterResearch,
	Finished
};

/** How the test treats one host of the Electric Turret Drive kit test. */
UENUM()
enum class EFieldKitTraverseHostRole : uint8
{
	Eligible,
	// Left out of the kit: its turrets must keep their speed.
	Control,
	// Spawned after the research: must get the boost from its own turret registration.
	BuiltAfterResearch,
	// Stunned right before the research: the stun's restore must not wipe the boost.
	StunnedAtResearch,
	// Has a veterancy level before the research and levels up after it.
	VeteranLevelsUp
};

/** One vehicle of the Electric Turret Drive kit test with its turret speeds before the research. */
USTRUCT()
struct FFieldKitTraverseHostUnderTest
{
	GENERATED_BODY()

	FString Label;
	FString ClassPath;
	EFieldKitTraverseHostRole Role = EFieldKitTraverseHostRole::Eligible;

	UPROPERTY()
	TWeakObjectPtr<AActor> Tank;

	// Effective turret speeds (deg/s) before any behaviour or the kit, in GetTurrets order.
	TArray<float> SpeedsBefore;
};

class ACPPController;

/** Veterancy stand-in with a known turret multiplier, so the test can level a host up around the research. */
UCLASS(NotBlueprintable)
class RTS_SURVIVAL_API UFieldKitTraverseTestVeterancy : public UTankExperienceBehaviour
{
	GENERATED_BODY()

public:
	UFieldKitTraverseTestVeterancy();
};

/**
 * @brief Map test for the Electric Turret Drive field kit, started with -FieldKitTraverseValidate on RTS_ToCopySmall:
 * spawns every eligible vehicle and variant plus controls, researches the kit through the player tech manager and
 * checks every turret turns 33 % faster, controls do not, a vehicle built afterwards gets it, and a stun or a
 * veterancy level-up around the research cannot wipe it. Logs RTS_FIELDKIT_TRAVERSE; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UFieldKitTraverseTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EFieldKitTraverseTestPhase M_Phase = EFieldKitTraverseTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	FVector M_Anchor = FVector::ZeroVector;
	bool bM_VeteranLeveledUp = false;
	double M_TechMapWaitStartRealSeconds = -1.0;

	UPROPERTY()
	TArray<FFieldKitTraverseHostUnderTest> M_Hosts;

	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void EnterPhase(EFieldKitTraverseTestPhase NewPhase);
	void Finish();

	void TickWaitingForStart();
	void TickBeforeResearch();
	void TickAfterResearch();

	void InitHostList();
	bool SpawnHost(FFieldKitTraverseHostUnderTest& Host, const int32 SlotIndex);
	void MeasureAndCheckHostBeforeResearch(FFieldKitTraverseHostUnderTest& Host);
	void PrepareRoleBeforeResearch(const FFieldKitTraverseHostUnderTest& Host) const;
	void ResearchKit();
	void CheckHostAfterResearch(const FFieldKitTraverseHostUnderTest& Host);
	void CheckVeteranAfterLevelUp(const FFieldKitTraverseHostUnderTest& Host);

	TArray<float> GetEffectiveSpeeds(const AActor* Tank) const;
	bool GetIsKitSubtype(const AActor* Tank) const;
	bool GetGroundAt(const FVector2D& Location2D, FVector& OutGround) const;
	AActor* SpawnUnitForPlayer(const FString& ClassPath, const FTransform& Transform, uint8 OwningPlayer) const;
	void KeepHostsAlive() const;
	/** Calls the controller Blueprint's GetPlayerTechs directly and logs its params and map size. */
	void LogBlueprintPlayerTechs(ACPPController* Controller) const;
};
