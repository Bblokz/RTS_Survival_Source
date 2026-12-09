// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "RTS_Survival/Player/ConstructionPreview/NomadicPreviewAttachments/FNomadicPreviewAttachments.h"
#include "VehicleBaseNavTestSubsystem.generated.h"

class ABuildingExpansion;
class ACPPController;
class ANomadicVehicle;
class ATankMaster;
class ANavigationData;
class UPrimitiveComponent;
class UTrainerComponent;
enum class ERTSNavAgents : uint8;
class UStaticMesh;
struct FRTSNavFootprintPiece;
struct FAssetData;
struct FUnloadBaySettings;
class UHarvester;
class UResourceDropOff;

UENUM()
enum class EVehicleBaseNavTestStage : uint8
{
	WaitingForStart,
	WaitingForTrucks,
	// The HQ truck's placement preview with its drop-off areas and training exit arrow, screenshot at default zoom.
	PreviewMarkerShot,
	WaitingForDeploy,
	WaitingForSocketBxpLoaded,
	WaitingForExpansionsBuilt,
	WaitingForNavRebuild,
	WaitingForFleetReady,
	FleetDriving,
	// Panzer I harvesters work fields outside the base and unload at the HQ, refinery and metal depot cranes, twice.
	HarvestLoop,
	WaitingForHqPackUp,
	Finished
};

/** A building mesh vehicles must never drive into, with the name the log uses for it. */
struct FVehicleBaseNavTestObstacle
{
	TWeakObjectPtr<UPrimitiveComponent> Mesh;
	FString Label;
};

struct FVehicleBaseNavTestVehicle
{
	TWeakObjectPtr<ATankMaster> Vehicle;
	FString Label;
	FVector Goal = FVector::ZeroVector;
	FRTSVehicleFootprint Footprint;
	float ArrivalSeconds = -1.f;
	// Deepest hull level found inside a building (cm the hull was shrunk and still overlapped); -1 = never touched.
	float WorstClipDepth = -1.f;
	FString WorstClipObstacle;
	// Whether the hull's centre stood on its own vehicle navmesh at its deepest clip: off it means it was pushed there.
	bool bWorstClipCenterOnNavMesh = false;
	// Stood where the factory deployed during the drive: that building may overlap it until it was pushed out.
	bool bExcusedFromFactory = false;
	// The last few seconds of driving, printed when the hull first touches a building: how it got there.
	TArray<FString> RecentDrivingStates;
	float NextDrivingStateSeconds = 0.f;
};

/**
 * A Panzer I harvester of the harvest loop: it must unload at its crane, drive back out of the bay to its field, harvest
 * and unload again, without its hull entering a building on the way.
 */
struct FVehicleBaseNavTestHarvester
{
	// Hull clip oracle state, shared with the fleet's sampling.
	FVehicleBaseNavTestVehicle Drive;
	TWeakObjectPtr<UHarvester> Harvester;
	TWeakObjectPtr<AActor> Field;
	// Label of the building whose crane it should use (nearest drop-off to its field).
	FString ExpectedBuilding;
	bool bOrdered = false;
	int32 CraneUnloads = 0;
	// Harvesting again after an unload: it left the bay and reached its field.
	int32 ReturnsToField = 0;
	int32 UnstuckMoves = 0;
	// Unloads the old way (no free bay or the bay route failed).
	int32 OldDropOffs = 0;
	TSet<FString> CraneBuildings;
	// Where it stood docked; leaving the bay its hull still overlaps the crane building for a few metres.
	FVector LastDockLocation = FVector::ZeroVector;
	float LastUnloadEndSeconds = -1.f;
	// Game seconds from the end of an unload to harvesting again, worst trip.
	float WorstSecondsBackToField = -1.f;
	uint8 LastStatus = MAX_uint8;
};

/**
 * The drop-off areas and training exit the placement preview showed for a truck, taken while it was still a truck,
 * with the pose it was placed at: after the deploy they must lie where harvesters dock and trained units come out.
 */
struct FVehicleBaseNavTestPreviewMarkers
{
	bool bCaptured = false;
	// The placed preview's pivot and yaw (the truck deploys on its own spot); markers are in this frame.
	FTransform PreviewPose = FTransform::Identity;
	FNomadicPreviewAttachments Markers;
};

/** A trainer of the base, its unit queued at fleet start; the unit must get out of the building it spawned in. */
struct FVehicleBaseNavTestTrainer
{
	TWeakObjectPtr<UTrainerComponent> Trainer;
	TWeakObjectPtr<UPrimitiveComponent> BuildingMesh;
	FString Label;
	FVector SpawnLocation = FVector::ZeroVector;
	bool bQueued = false;
	TWeakObjectPtr<AActor> TrainedUnit;
	float TrainedSeconds = -1.f;
	float FarthestFromSpawn = 0.f;
	// Game seconds after spawning at which its hull no longer overlapped the building; -1 = not yet.
	float ClearedBuildingSeconds = -1.f;
	// Once it settled at its rally point the unit is sent to open ground; it must get there.
	FVector ExitGoal = FVector::ZeroVector;
	bool bOrderedOut = false;
	float ReachedExitGoalSeconds = -1.f;
};

/**
 * @brief -VehicleBaseNavValidate: a German base (HQ with a socket platform, breakthrough HQ, refinery, barracks, a Flak 88
 * pit and bunker) on open ground; then a fleet of light to heavy tanks drives across it while a factory deploys on
 * their routes. Fails when a hull gets inside a building, when vehicle paths cross one, or when a trained unit cannot
 * leave its building. Then Panzer I harvesters work fields outside the base and must unload at the HQ, refinery and
 * metal depot cranes twice, driving back out of the bay to harvest in between; last, the HQ packs up. Optional -VehicleBaseNavAt=X,Y. Log lines RTS_VEHICLE_BASE_NAV; exit code 1 on failure.
 */
UCLASS()
class RTS_SURVIVAL_API UVehicleBaseNavTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EVehicleBaseNavTestStage M_Stage = EVehicleBaseNavTestStage::WaitingForStart;
	float M_BootSeconds = -1.f;
	float M_StageSeconds = 0.f;
	float M_StageGameSeconds = 0.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	bool bM_StageActionDone = false;
	bool bM_FactoryDeployOrdered = false;
	bool bM_FactoryDeployed = false;
	bool bM_FactoryFootprintChecked = false;
	// Game seconds into the drive at which the factory finished deploying; its tiles rebuild after that.
	float M_FactoryDeployedSeconds = 0.f;
	FVector M_Anchor = FVector::ZeroVector;

	UPROPERTY()
	TArray<TWeakObjectPtr<ANomadicVehicle>> M_Nomadics;

	// Labels of M_Nomadics, same order.
	TArray<FString> M_NomadicLabels;

	// Placement preview markers of M_Nomadics, same order.
	TArray<FVehicleBaseNavTestPreviewMarkers> M_PreviewMarkers;

	bool bM_PreviewMarkerShotRequested = false;
	bool bM_PreviewMarkersRotated = false;
	// Stage time at which shaders and textures were flushed for the preview marker shot; negative until then.
	float M_PreviewShotPreparedAt = -1.f;
	// The markers the preview marker shot shows, to check where its components land.
	FNomadicPreviewAttachments M_PreviewShotAttachments;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Hq;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Factory;

	UPROPERTY()
	TArray<TWeakObjectPtr<ABuildingExpansion>> M_Expansions;

	TArray<FVehicleBaseNavTestObstacle> M_Obstacles;
	TArray<FVehicleBaseNavTestVehicle> M_Vehicles;
	TArray<FVehicleBaseNavTestTrainer> M_Trainers;
	TArray<FVehicleBaseNavTestHarvester> M_Harvesters;
	// Every tank on the map before training starts; a tank not in here was trained.
	TSet<TWeakObjectPtr<AActor>> M_KnownTanks;

	// Ground the HQ and its expansions blocked before the pack-up: it must be open to vehicles once the HQ is a truck.
	TArray<FVector> M_HqPackUpProbes;

	UPROPERTY()
	TArray<TWeakObjectPtr<ABuildingExpansion>> M_HqPackUpExpansions;

	// Real time at which the HQ became a truck; -1 until then. The navmesh rebuilds in real time.
	float M_HqTruckSeconds = -1.f;

	void TickWaitingForStart();
	void TickWaitingForTrucks();
	void TickPreviewMarkerShot();
	/** @brief Checks the shown marker components sit at the preview pose times their marker, on the ground. */
	void CheckRenderedPreviewMarkers(const class ACPPConstructionPreview& Preview, float PreviewYaw);
	void CheckRenderedPreviewMarkerRoot(const USceneComponent* Root, const FTransform& PreviewPose,
	                                    const FVector2D& ExpectedLocation, float ExpectedYaw, const FString& Name);
	void TickWaitingForDeploy();
	void TickWaitingForSocketBxpLoaded();
	void TickWaitingForExpansionsBuilt();
	void TickWaitingForNavRebuild();
	void TickWaitingForFleetReady();
	void TickFleetDriving(float DeltaTime);
	void TickWaitingForHqPackUp();

	// ----- Base setup -----
	bool FindTestArea(FVector& OutAnchor) const;
	bool GetIsOpenTestArea(const FVector2D& Candidate, FVector& OutAnchor) const;
	bool GetOpenGroundZ(const FVector2D& Location, float& OutGroundZ) const;
	FVector GetGroundPoint(const FVector2D& OffsetFromAnchor) const;
	void SpawnTrucks();
	void RequestNomadicSpawn(uint8 NomadicSubtype, const FVector2D& Offset, float Yaw, const FString& Label);
	void SpawnNomadicFromClass(const TCHAR* ClassPath, const FVector2D& Offset, float Yaw, const FString& Label);
	bool TryDeployNomadic(ANomadicVehicle& Nomadic) const;

	// ----- Placement preview markers (drop-off areas, training exit arrow) -----
	void CapturePreviewMarkers(int32 NomadicIndex);
	void CheckPreviewMarkers();
	void CheckPreviewTrainingExit(int32 NomadicIndex);
	void CheckPreviewDropOffAreas(int32 NomadicIndex);
	/** @brief At the start of each crane unload: the docked hull must stand in a drop-off area the preview showed. */
	void CheckDockedHullInPreviewDropOffArea(const FVehicleBaseNavTestHarvester& TestHarvester);
	/**
	 * @return How far the points reach past the preview drop-off area that holds the first point (cm, <= 0 = inside);
	 * a large positive value when no area holds it.
	 */
	float GetOverhangPastPreviewDropOffArea(int32 NomadicIndex, const TArray<FVector>& Points) const;
	int32 GetNomadicIndexOfDropOff(const UResourceDropOff* DropOff) const;
	void SetFogDarkeningEnabled(bool bEnabled) const;
	void ClickHqPlatformOption();
	void SpawnFieldDefense(const TCHAR* ClassPath, const FVector2D& Offset, float Yaw, const FString& Label);
	void CollectObstacles();
	void AddObstacle(UPrimitiveComponent* Mesh, const FString& Label);

	// ----- Static navmesh checks -----
	void RunStaticChecks();
	void CheckFootprints();
	void CheckFootprintPiecesBlocked(const AActor& Building, const FString& Label);
	void CheckRoutePaths();
	void CheckRoutePath(ERTSNavAgents Agent, const FVector& Start, const FVector& Goal, const FString& Label);
	void CheckTrainingExits();
	void CheckDropOffs();

	/**
	 * @brief Every bay of every unload crane in the base (HQ, refinery, metal depot) must be open ground for the
	 * harvester navmeshes from under the docked hopper to past the approach point: not blocked, at the default area cost.
	 */
	void CheckUnloadBays();

	/**
	 * @param StationTransform The crane's frame (building mesh location and rotation).
	 * @param Bay The bay as authored on the crane class.
	 * @param Label Building and bay index for the log.
	 */
	void CheckUnloadBay(const FTransform& StationTransform, const FUnloadBaySettings& Bay, const FString& Label);

	/**
	 * @brief Every expansion and field defence Blueprint: its building mesh, standing on flat ground, must give a
	 * footprint. A mesh whose simple collision all starts high above the ground blocks nothing.
	 */
	void CheckEveryExpansionClassFootprint();

	/**
	 * @brief Reads the building mesh an expansion Blueprint stands with.
	 * @param Blueprint Asset registry entry of a Blueprint.
	 * @param OutClassName Name of the generated class, for the log.
	 * @param OutMesh Receives the building mesh.
	 * @param OutScale Receives the building mesh component's scale.
	 * @return False when the Blueprint is no building expansion or has no building mesh.
	 */
	bool GetExpansionBuildingMesh(const FAssetData& Blueprint, FString& OutClassName, UStaticMesh*& OutMesh,
	                              FVector& OutScale) const;

	/**
	 * @brief Builds the unpadded footprint pieces of a mesh standing with its origin on the ground.
	 * @param Mesh Building mesh.
	 * @param Scale Building mesh component scale.
	 * @param OutPieces Receives the pieces.
	 * @return Bounds of the mesh standing there.
	 */
	FBox BuildMeshFootprintPieces(UStaticMesh& Mesh, const FVector& Scale, TArray<FRTSNavFootprintPiece>& OutPieces);

	// ----- HQ pack-up -----

	/** @brief Records the ground the HQ and its expansions block, then packs the HQ up. */
	void StartHqPackUp();

	/**
	 * @brief Adds a probe at the centre of every large footprint piece of a building.
	 * @param Building Building whose footprint is probed.
	 */
	void AddPackUpProbes(const AActor& Building);

	/** @brief Once the HQ is a truck, its expansions are gone and every probe is open to every vehicle navmesh. */
	void CheckGroundOpenAfterHqPackUp();

	/** @return Footprint pieces of every building still standing. */
	TArray<FRTSNavFootprintPiece> GetStandingFootprintPieces() const;

	/**
	 * @brief Vehicle paths are planned on one navmesh per hull size with that size's filter, as the game does.
	 * @return The path, or null when no navigation data serves the agent.
	 */
	FNavPathSharedPtr FindAgentPath(ERTSNavAgents Agent, const FVector& Start, const FVector& Goal) const;
	ANavigationData* GetAgentNavData(ERTSNavAgents Agent) const;
	bool ProjectForAgent(ERTSNavAgents Agent, const FVector& Point, const FVector& Extent, FVector& OutPoint) const;
	/** @return Label of the building the sphere touches, or empty. */
	FString FindObstacleTouchingSphere(const FVector& Center, float Radius) const;

	// ----- Fleet -----
	void SpawnFleet();
	void SpawnFleetVehicle(const TCHAR* ClassPath, const FVector& Start, const FVector& Goal, const FString& Label);
	void OrderFleet();
	void QueueTraining();
	void QueueTrainerUnit(ANomadicVehicle& Nomadic, const FString& Label);
	void DeployFactoryOnRoutes();
	void OnFactoryDeployed();
	void SampleFleet();
	void SampleVehicleClip(FVehicleBaseNavTestVehicle& TestVehicle) const;
	void SampleTrainedUnits();
	void SampleTrainedUnit(FVehicleBaseNavTestTrainer& TestTrainer);
	static bool GetIsOnOwnNavMesh(const ATankMaster& Tank);
	/** @return What the vehicle's driving code was doing: speed, avoidance push and mode, distance from its path. */
	FString DescribeDrivingState(const ATankMaster& Tank) const;
	/** Keeps a short driving history per vehicle and prints it when the hull first touches a building. */
	void RecordDrivingHistory(FVehicleBaseNavTestVehicle& TestVehicle, float ClipDepthBefore) const;
	/** @return How often the fleet replanned because the line to its next path point crossed a building. */
	int32 CountNavLineRepaths() const;
	void AssignTrainedUnit(AActor& Unit);
	bool GetIsFleetDone() const;
	void EvaluateFleet();
	void EvaluateTraining();

	/**
	 * @brief The test's oracle: the hull box, shrunk on every side, overlapped against one building's collision.
	 * @param Tank Vehicle whose chassis gives the hull box.
	 * @param Footprint Rectangle of the hull.
	 * @param Obstacle Building collision to test.
	 * @return The largest shrink (cm) at which the hull still overlaps; -1 when it does not touch at all.
	 */
	static float GetHullClipDepth(const ATankMaster& Tank, const FRTSVehicleFootprint& Footprint,
	                              const UPrimitiveComponent& Obstacle);

	// ----- Harvest loop -----
	/** @brief Fields outside the base, one Panzer I per field; the drop-offs are emptied so every load fits. */
	void StartHarvestLoop();

	/**
	 * @brief Spawns a resource field and a harvester near it.
	 * @param FieldClassPath Resource Blueprint class.
	 * @param FieldOffset Field location from the base anchor.
	 * @param ExpectedBuilding Label of the building whose crane the harvester should use.
	 * @param Label Harvester label for the log.
	 */
	void SpawnHarvesterAtField(const TCHAR* FieldClassPath, const FVector2D& FieldOffset,
	                           const FString& ExpectedBuilding, const FString& Label);

	void EmptyDropOffStores() const;
	void TickHarvestLoop();
	void SampleHarvester(FVehicleBaseNavTestHarvester& TestHarvester);
	bool GetIsHarvestLoopDone() const;
	void EvaluateHarvestLoop();
	/** @return Label of the base building that owns the drop-off, or "unknown". */
	FString GetDropOffBuildingLabel(const UResourceDropOff* DropOff) const;

	// ----- Helpers -----
	bool StartGameAndGetIsReady() const;
	void GivePlayerResources() const;
	ACPPController* GetPlayerController() const;
	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void EnterStage(EVehicleBaseNavTestStage NewStage);
	float GetNow() const;
	float GetGameNow() const;
	float GetStageElapsed() const;
	float GetStageGameElapsed() const;
	void FailAndFinish(const FString& Description, const FString& Details = FString());
	void Finish();
};
