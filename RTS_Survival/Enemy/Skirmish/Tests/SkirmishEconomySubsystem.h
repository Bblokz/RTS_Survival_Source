#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishEconomySubsystem.generated.h"

class ABuildingExpansion;
class ACameraActor;
class ASkirmishEnemyController;

/** @brief Exercises construction, expansion, and natural Soviet refinery income with -SkirmishEconomy; the Soviet
 * construction crane's defense queue with -SkirmishCrane; the Strike Division supply crane with -SkirmishStrikeCrane. */
UCLASS()
class USkirmishEconomySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	UPROPERTY()
	TWeakObjectPtr<ASkirmishEnemyController> M_Controller;
#if RTS_WITH_MAP_TESTS
	bool StartScenario();
	void ObserveExpansionTruck();
	bool bM_InterceptedExpansionTruck = false;
	bool bM_SawReplacementDrive = false;
	bool TryFindFixtureLocations();
	bool SpawnResourcePair(const FVector& Site) const;
	bool CheckObjectives(bool bLog) const;
	// -SkirmishCrane: a standing construction crane runs its own defense queue and animates while it builds.
	bool CheckCraneObjectives(const ASkirmishEnemyController& Controller, bool bLog) const;
	// -SkirmishStrikeCrane: the Strike Division's supply crane stands, works its rig and finishes its own pits.
	bool CheckStrikeCraneObjectives(const ASkirmishEnemyController& Controller, bool bLog) const;
	// Sampled while checking: the rig is seen out of its idle pose at least once.
	mutable bool bM_SawStrikeCraneWork = false;
	// Each standing Soviet building class is checked once: it must show the mesh authored on its Blueprint.
	void RecordBuiltMesh(const ABuildingExpansion& Building) const;
	mutable TSet<FName> M_BuiltMeshCheckedClasses;
	mutable bool bM_SawWrongBuiltMesh = false;
	// -SkirmishColdMortar: the AI builds its Cold Mortar, the mortar strikes a player defense set down for it, the
	// defense is hurt, and after the mortar is destroyed no further strike is fired.
	bool CheckColdMortarObjectives(const ASkirmishEnemyController& Controller, bool bLog) const;
	ABuildingExpansion* SpawnColdMortarTarget() const;
	void DestroyColdMortar(const ASkirmishEnemyController& Controller) const;
	mutable TWeakObjectPtr<ABuildingExpansion> M_ColdMortarTarget;
	// Strikes fired when the test destroyed the mortar; INDEX_NONE while it still has to.
	mutable int32 M_StrikesWhenMortarDestroyed = INDEX_NONE;
	mutable float M_MortarDestroyedWorldSeconds = 0.f;
	// Health of the target when the strike aimed at it was fired; negative until then.
	mutable float M_TargetHealthWhenAimedAt = -1.f;

	/** One picture of the -SkirmishColdMortarCapture run: when it is taken and what the camera looks at. */
	struct FColdMortarShot
	{
		float WorldSeconds = 0.f;
		FString Label;
		FVector Focus = FVector::ZeroVector;
		float Distance = 0.f;
	};
	// -SkirmishColdMortarCapture (with -SkirmishColdMortar, rendered): pictures of the mortar standing, firing, its
	// strike landing and its wreck, into Saved/ColdMortar/Capture.
	void TickColdMortarCapture();
	void TickColdMortarCapture_QueueShots(const ASkirmishEnemyController& Controller, float Now);
	void QueueColdMortarShot(float WorldSeconds, const TCHAR* Label, const FVector& Focus, float Distance);
	void DisableFogDarkening() const;
	TArray<FColdMortarShot> M_ColdMortarShots;
	TWeakObjectPtr<ACameraActor> M_CaptureCamera;
	FVector M_CaptureMortarLocation = FVector::ZeroVector;
	int32 M_CaptureShotCount = 0;
	bool bM_CaptureSawMortar = false;
	bool bM_CaptureSawStrike = false;
	bool bM_CaptureSawWreck = false;
	void Finish(bool bPassed, const TCHAR* Reason);

	FVector M_BaseAnchor = FVector::ZeroVector;
	FVector M_HomeField = FVector::ZeroVector;
	FVector M_ExpansionField = FVector::ZeroVector;
	double M_FirstTickTime = 0.0;
	double M_ScenarioStartTime = 0.0;
	double M_NextObjectiveCheck = 0.0;
	double M_LastStatusTime = 0.0;
	bool bM_Finished = false;
#endif
};

