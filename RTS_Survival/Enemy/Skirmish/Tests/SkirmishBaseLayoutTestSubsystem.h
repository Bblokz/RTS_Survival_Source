#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishBaseLayoutTestSubsystem.generated.h"

class ASkirmishEnemyController;

#if RTS_WITH_MAP_TESTS
/** Where attacks on a measured AI come from: a hostile start (the human HQ, a rival skirmish AI). */
struct FLayoutRouteOrigin
{
	FVector Location = FVector::ZeroVector;
	int32 Player = 0;
	FString Label;
};

/** A hostile tank driven from an origin towards an AI's home at the start: the route units really take. */
struct FLayoutProbe
{
	TWeakObjectPtr<AActor> Tank;
	FString Label;
	int32 TargetPlayer = 0;
	FVector Target = FVector::ZeroVector;
	TArray<FVector> Predicted;
	TArray<FVector> Track;
	float SpawnedAt = 0.f;
	float LastProgressAt = 0.f;
	double BestDistance = 0.;
	bool bDone = false;
	FString Result;
};
#endif

/**
 * @brief -SkirmishBaseLayout: lets skirmish AIs build out their whole base with building points to spare, then measures
 * the layout against what stands in the world (mesh boxes, real training exits, dug trenches, resource nodes) and
 * writes it to Saved/SkirmishAI/BaseLayout/<map>_<label>.json for Source/Tools/SkirmishAI/BaseLayout/plot_base_layout.py.
 *
 * On RTS_ToCopySmall it spawns its own Soviet AI with a home and an expansion field and a hostile HQ to face
 * (-SkirmishBaseLayoutProfile=Balanced|Defensive|Turtle|Heavy|Tank|Aggressive). On any other map it uses the skirmish
 * controllers placed there, all on one team against the human.
 * Layout rules checked per player (each broken rule is an issue line RTS_SKIRMISH_LAYOUT issue=...):
 * - structures do not overlap; trench pieces stay out of structures;
 * - the lane in front of every training exit is free, and a vehicle (infantry for the barracks) can path from the exit
 *   out of the base without a long detour;
 * - the lanes from each refinery's unload station to its fields cross no structure;
 * - no production building stands on an approach road; no defense faces into its base;
 * - every building of the build order stands;
 * - routes: from every hostile start (the human HQ, a rival AI) a medium tank's navmesh route to the home; the first own
 *   structure it meets must be a defense, and at least two defenses must have the route's approach in weapon range.
 *   A probe tank drives each route at the start, to check the navmesh route against where units really go.
 * -SkirmishBaseLayoutRival adds a hostile rival skirmish AI (fixture), or puts the placed AIs on separate teams.
 * -SkirmishBaseLayoutMeasure exits 0 whatever the issues (baseline runs); otherwise the run passes only without issues.
 */
UCLASS()
class USkirmishBaseLayoutTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
#if RTS_WITH_MAP_TESTS
	bool StartFixture();
	bool StartPlacedControllers();
	/** @return Whether every AI stands its whole build order and has built nothing new for a while. */
	bool GetIsSettled(float Now);
	void RecordCompletions(float Now);
	void Finish(const TCHAR* Reason);
	void CollectRouteOrigins();
	void SpawnProbes();
	void UpdateProbes(float GameNow);
	bool SpawnRival(const FVector& BaseAnchor);

	TArray<TWeakObjectPtr<ASkirmishEnemyController>> M_Controllers;
	// Structures seen standing, with the game second they were first seen: the build timeline.
	TMap<TWeakObjectPtr<AActor>, float> M_FirstSeenStanding;
	// Standing AI structures with their name and spot, to report the ones that are lost.
	TMap<TWeakObjectPtr<AActor>, TPair<FString, FVector>> M_Standing;
	TArray<FString> M_Losses;
	TArray<TPair<float, FString>> M_Timeline;
	float M_LastNewStructureTime = 0.f;
	FString M_Label;
	FVector M_HostileHQ = FVector::ZeroVector;
	TArray<FLayoutRouteOrigin> M_RouteOrigins;
	TArray<FLayoutProbe> M_Probes;
	TArray<TWeakObjectPtr<ASkirmishEnemyController>> M_Rivals;
	bool bM_Rival = false;
	double M_FirstTickTime = 0.0;
	double M_StartRealTime = 0.0;
	float M_StartWorldTime = 0.f;
	double M_NextCheck = 0.0;
	double M_LastStatus = 0.0;
	bool bM_Started = false;
	bool bM_Finished = false;
#endif
};
