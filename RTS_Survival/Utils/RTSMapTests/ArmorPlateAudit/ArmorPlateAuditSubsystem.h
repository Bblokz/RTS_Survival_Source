// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/RTSComponents/ArmorComponent/Armor.h"

#include "ArmorPlateAuditSubsystem.generated.h"

class ACPPController;
class ATankMaster;
class UArmorCalculation;
class UMeshComponent;

enum class EArmorPlateAuditStep : uint8
{
	WaitingForGameStart,
	SpawnNext,
	WaitingForModules,
	Done
};

/** The side of the vehicle a probe shell comes from, in actor space. */
enum class EArmorPlateAuditSide : uint8
{
	Left,
	Right,
	Front,
	Rear
};

/** One probe shell: where it came from, where it hit and the plate the armour calculation resolved. */
struct FArmorPlateAuditProbe
{
	EArmorPlateAuditSide Side = EArmorPlateAuditSide::Left;
	// Offset along the side, as a fraction of the vehicle's length (sides) or width (front and rear).
	float AlongFraction = 0.f;
	float HeightFraction = 0.f;
	bool bHitMesh = false;
	FString HitMeshName;
	FVector ActorSpaceHit = FVector::ZeroVector;
	EArmorPlate PlateHit = EArmorPlate::Plate_Front;
	float RawArmor = 0.f;
	int32 PlateRegistrationId = INDEX_NONE;
};

/** What a shell probe found. */
enum class EArmorPlateAuditShellVerdict : uint8
{
	Ok,
	Bounce,
	// The resolved plate faces away from the surface the shell hit (a front face read as side or rear armour).
	WrongFace,
	// The shell hit a component of the vehicle that has no armour registration.
	Unregistered,
	// The shell missed the vehicle while flying through one of the points the game aims at.
	Ghost,
	Miss
};

/** Shared inputs of one vehicle's shell probes. */
struct FArmorPlateAuditShellContext
{
	FString VehicleName;
	int32 ShooterPlayer = INDEX_NONE;
	TArray<UMeshComponent*> Meshes;
	TArray<const AActor*> IgnoredActors;
};

struct FArmorPlateAuditShellCounts
{
	int32 Shells = 0;
	// Ghosts for aim-point shells; plain misses for the turret grid.
	int32 Ghosts = 0;
	int32 WrongFace = 0;
	int32 Unregistered = 0;

	void Add(const EArmorPlateAuditShellVerdict Verdict)
	{
		++Shells;
		Ghosts += Verdict == EArmorPlateAuditShellVerdict::Ghost || Verdict == EArmorPlateAuditShellVerdict::Miss ? 1 : 0;
		WrongFace += Verdict == EArmorPlateAuditShellVerdict::WrongFace ? 1 : 0;
		Unregistered += Verdict == EArmorPlateAuditShellVerdict::Unregistered ? 1 : 0;
	}
};

/**
 * @brief Audits the armour boxes of many vehicle Blueprints in one offscreen game run: started with -ArmorPlateAudit
 * (Tools/ArmorPlateAudit/run_armor_audit.sh). Spawns each class in turn, logs its module state, every registered plate
 * box in actor space and the plates that shells from the left, right, front and rear resolve; grep RTS_ARMOR_AUDIT.
 * -ArmorPlateAuditList=<file> names one class path per line. -ArmorPlateAuditAsDrawn also probes each vehicle again with
 * its boxes re-registered at the size the debug draw shows (unit scale), to preview that migration. Not created in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UArmorPlateAuditSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	EArmorPlateAuditStep M_Step = EArmorPlateAuditStep::WaitingForGameStart;
	double M_StepStartRealSeconds = 0.0;
	float M_StepStartGameSeconds = 0.f;

	TArray<FString> M_VehicleClassPaths;
	int32 M_NextVehicleIndex = 0;
	int32 M_VehiclesWithWrongPlates = 0;
	int32 M_VehiclesWithoutModules = 0;

	TWeakObjectPtr<ACPPController> M_PlayerController;
	TWeakObjectPtr<ATankMaster> M_Tank;
	TWeakObjectPtr<UArmorCalculation> M_Armor;
	FVector M_BaseLocation = FVector::ZeroVector;
	bool bM_IsSuppressingErrorDialogs = false;
	bool bM_RunAsDrawn = false;
	// -ArmorPlateAuditWhatIf=<file>: per vehicle, edits (aim points, plate boxes) probed again as "<name>@whatif".
	TMap<FString, TArray<FString>> M_WhatIfByVehicle;

	bool LoadWhatIfFile();

	/**
	 * @brief Re-registers the vehicle's plates with the what-if edits, in the values a Blueprint authors (box before
	 * the registration multiplies it by the scale), so a passing what-if can be copied into the Blueprint as is.
	 * @param VehicleName Name used in the log lines.
	 * @param Operations The what-if lines of this vehicle, without the vehicle name.
	 */
	void ApplyWhatIf(const FString& VehicleName, const TArray<FString>& Operations) const;

	void EnterStep(EArmorPlateAuditStep NewStep);
	float GetGameSecondsInStep() const;
	bool TryStartGame();
	void KeepGameRunning() const;
	bool LoadVehicleList();
	void FindBaseLocation();

	void SpawnNextVehicle();
	void AuditCurrentVehicle();
	void LogModules(const FString& VehicleName) const;
	void LogPlateBoxes(const FString& VehicleName) const;

	/**
	 * @brief Collects the registered armour meshes with their actor-space bounds, which place the probe shells.
	 * @param OutMeshes Registered meshes of the current vehicle.
	 * @return Actor-space bounds of all registered meshes; invalid when nothing is registered.
	 */
	FBox GetRegisteredMeshes(TArray<UMeshComponent*>& OutMeshes) const;

	/**
	 * @brief Fires the probe pattern at the current vehicle and logs each resolved plate with a verdict.
	 * @param VehicleName Name used in the log lines.
	 * @return The number of probes that resolved a plate on the opposite side.
	 */
	int32 RunProbes(const FString& VehicleName) const;

	/**
	 * @brief The probe pattern on one set of meshes inside the given actor-space bounds (whole vehicle or one turret).
	 * @param VehicleName Name used in the log lines.
	 * @param ActorBounds Actor-space box the probes are placed on.
	 * @param Meshes Meshes the probes trace.
	 * @return The number of probes that resolved a plate on the opposite side.
	 */
	int32 RunProbePattern(const FString& VehicleName, const FBox& ActorBounds, const TArray<UMeshComponent*>& Meshes) const;

	/**
	 * @brief What-if for the unit-scale migration: legacy boxes cover extent * scale^2, the debug draw shows
	 * extent * scale. Re-registers every plate at the drawn size with unit scale; only for the audited copy.
	 */
	void ReRegisterPlatesAtDrawnSize() const;

	FArmorPlateAuditProbe ResolveProbe(EArmorPlateAuditSide Side, float AlongFraction, float HeightFraction,
	                                   const FBox& ActorBounds, const TArray<UMeshComponent*>& Meshes) const;

	/**
	 * @brief Fires world traces the way a hostile projectile does (its weapon channel, simple collision): from a ring of
	 * shooters at the vehicle's aim points, and a grid at each turret's front arc. Map actors are ignored.
	 * @param VehicleName Name used in the log lines.
	 */
	void RunShellProbes(const FString& VehicleName) const;

	/**
	 * @brief A grid of shells across one mesh's front (width x height), from its front arc, so front and corner faces
	 * that resolve side or rear plates show up.
	 * @param Context Shooter, registered meshes and the actors the shell ignores.
	 * @param TurretMesh The hull or a turret; the grid uses its own bounds and forward axis.
	 * @param GridName Log label of the grid ("front" for the hull, "turret").
	 * @param AzimuthsDegrees Shooter directions around the mesh's forward axis.
	 */
	void RunFrontShellGrid(const FArmorPlateAuditShellContext& Context, UMeshComponent* TurretMesh,
	                       const TCHAR* GridName, const TArray<float>& AzimuthsDegrees) const;

	void LogVehicleComponents(const FString& VehicleName, int32 ShooterPlayer,
	                          const TArray<UMeshComponent*>& Meshes) const;

	void CollectActorsOtherThanVehicle(TArray<const AActor*>& OutActors) const;

	/**
	 * @brief One shell from a shooter at this azimuth around the reference frame's forward axis towards a target.
	 * @param Context Shooter, registered meshes and the actors the shell ignores.
	 * @param Label Log label of this shell.
	 * @param ReferenceTransform Frame the azimuth is measured in (the vehicle, or a turret).
	 * @param AzimuthDegrees Shooter direction around the frame's up axis; 0 is straight ahead.
	 * @param WorldTarget Point the shell flies through.
	 * @param bMissIsGhost Whether a shell that misses the vehicle is a ghost (an aim point the game shoots at).
	 * @return The verdict: resolved plate, wrong face, unregistered component, or no hit.
	 */
	EArmorPlateAuditShellVerdict FireShellProbe(const FArmorPlateAuditShellContext& Context, const FString& Label,
	                                            const FTransform& ReferenceTransform, float AzimuthDegrees,
	                                            const FVector& WorldTarget, bool bMissIsGhost) const;
	void Finish();
};
