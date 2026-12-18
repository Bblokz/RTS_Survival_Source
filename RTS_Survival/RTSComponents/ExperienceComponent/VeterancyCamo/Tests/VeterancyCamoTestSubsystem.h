// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "VeterancyCamoTestSubsystem.generated.h"

class ACPPController;
class UMeshComponent;

enum class EVeterancyCamoTestStep : uint8
{
	WaitingToSettle,
	CheckingBelowCamoLevel,
	WaitingForSwap,
	Done
};

/** One vehicle the test spawns; promoted live after it settled, or granted the rank on the frame it spawned. */
struct FVeterancyCamoTestSubject
{
	FString Name;
	FString ClassPath;
	bool bGrantRankAtSpawn = false;
	TWeakObjectPtr<AActor> Vehicle;
	// Camo slots counted before the promotion; the swap must leave none of them on the old camo.
	int32 CamoSlotCountAtSpawn = 0;
	float StepStartGameSeconds = 0.f;
	EVeterancyCamoTestStep Step = EVeterancyCamoTestStep::WaitingToSettle;
};

/**
 * @brief Headless check of the veterancy camo (-VeterancyCamoTest -VCTAt=X,Y [-VCTUnits=ClassPath;ClassPath]):
 * spawns German vehicles (or any units, squads included: their soldiers are counted) for the player, checks they
 * keep their camo below the camo level, promotes them (live,
 * and one granted the rank at spawn), then checks every camo slot of hull and turrets wears its veterancy material.
 * Logs RTS_VCT lines and exits. Run with Tools/VeterancyCamo/run_veterancy_camo_test.sh.
 */
UCLASS()
class UVeterancyCamoTestSubsystem : public UTickableWorldSubsystem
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
	bool TryStartGame();
	void KeepGameRunning() const;
	bool TryGetTestCentre(FVector& OutCentre) const;
	TArray<FString> GetSubjectClassPaths() const;
	void SpawnSubjects(const FVector& Centre);
	void TickSubject(FVeterancyCamoTestSubject& Subject);
	void PromoteSubject(FVeterancyCamoTestSubject& Subject, AActor& Vehicle);
	void CheckSwapped(const FVeterancyCamoTestSubject& Subject, const AActor& Vehicle);

	/**
	 * @brief Counts the mesh slots of the vehicle and its turrets by what they wear, against the camo data asset.
	 * @param Vehicle The spawned vehicle.
	 * @param OutCamoSlots Slots still wearing a camo the data asset lists.
	 * @param OutVeterancySlots Slots wearing one of the data asset's veterancy materials.
	 * @param OutMarkedSlots Of those, slots wearing a marked (medal) material.
	 */
	void CountSlots(const AActor& Vehicle, int32& OutCamoSlots, int32& OutVeterancySlots, int32& OutMarkedSlots) const;
	void CountSlotsOnMesh(const UMeshComponent& Mesh, int32& OutCamoSlots, int32& OutVeterancySlots,
	                      int32& OutMarkedSlots) const;
	void BuildMaterialSets();

	void Check(bool bCondition, const FString& Subject, const TCHAR* Description, const FString& Details);
	void Finish(const TCHAR* Reason);
	float GetGameSeconds() const;

	TArray<FVeterancyCamoTestSubject> M_Subjects;
	TSet<FSoftObjectPath> M_CamoMaterials;
	TSet<FSoftObjectPath> M_VeterancyMaterials;
	TSet<FSoftObjectPath> M_MarkedMaterials;

	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_PlayerController;

	double M_StartRealSeconds = 0.0;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	bool bM_IsActive = false;
	bool bM_HasStartedGame = false;
	bool bM_IsFinished = false;
};
