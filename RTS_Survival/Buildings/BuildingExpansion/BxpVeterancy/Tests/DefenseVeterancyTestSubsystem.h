// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DefenseVeterancyTestSubsystem.generated.h"

class ABuildingExpansion;
class UMeshComponent;

enum class EDefenseVeterancyTestStep : uint8
{
	WaitingToSettle,
	WaitingAfterKills,
	WaitingForLevelThree,
	Done
};

// What the test reads off a pit before and after its promotions.
struct FDefenseVeterancyTestStats
{
	float ReloadTime = 0.f;
	int32 Accuracy = 0;
	float MaxHealth = 0.f;
	float TurretRotationSpeed = 0.f;
	int32 CamoSlots = 0;
	int32 VeterancySlots = 0;
	int32 MarkedSlots = 0;
};

/** One weapon pit or bunker the test spawns at its Blueprint's default owner. */
struct FDefenseVeterancyTestSubject
{
	FString Name;
	FString ClassPath;
	TWeakObjectPtr<ABuildingExpansion> Expansion;
	FDefenseVeterancyTestStats StatsAtSpawn;
	float StepStartGameSeconds = 0.f;
	EDefenseVeterancyTestStep Step = EDefenseVeterancyTestStep::WaitingToSettle;
};

/**
 * @brief Headless check of pit and bunker veterancy (-DefenseVeterancyTest -DVTAt=X,Y [-DVTBxps=ClassPath;...]):
 * spawns weapon pits of both factions, feeds each the kill of another until it is promoted, then raises it to level
 * three and checks the "Steady crew" reload, accuracy, health and traverse bonuses and the veterancy camo slots.
 * Logs RTS_DVT lines and exits. Run with Tools/DefenseVeterancy/run_defense_veterancy_test.sh.
 */
UCLASS()
class UDefenseVeterancyTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	bool TryStartGame() const;
	bool TryGetTestCentre(FVector& OutCentre) const;
	TArray<FString> GetSubjectClassPaths() const;
	void SpawnSubjects(const FVector& Centre);
	void TickSubject(FDefenseVeterancyTestSubject& Subject, const int32 SubjectIndex);
	void FeedKillsUntilPromoted(FDefenseVeterancyTestSubject& Subject, ABuildingExpansion& Expansion,
	                            const int32 SubjectIndex);
	void PromoteToLevelThree(FDefenseVeterancyTestSubject& Subject, ABuildingExpansion& Expansion);
	void CheckLevelThree(const FDefenseVeterancyTestSubject& Subject, ABuildingExpansion& Expansion);
	AActor* GetVictimFor(const int32 SubjectIndex) const;

	FDefenseVeterancyTestStats ReadStats(const ABuildingExpansion& Expansion) const;
	void CountSlotsOnMesh(const UMeshComponent& Mesh, FDefenseVeterancyTestStats& InOutStats) const;
	void BuildMaterialSets();

	void Check(bool bCondition, const FString& Subject, const TCHAR* Description, const FString& Details);
	void Finish(const TCHAR* Reason);
	float GetGameSeconds() const;

	TArray<FDefenseVeterancyTestSubject> M_Subjects;
	TSet<FSoftObjectPath> M_CamoMaterials;
	TSet<FSoftObjectPath> M_VeterancyMaterials;
	TSet<FSoftObjectPath> M_MarkedMaterials;

	double M_StartRealSeconds = 0.0;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	bool bM_IsActive = false;
	bool bM_HasStartedGame = false;
	bool bM_IsFinished = false;
};
