// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "NiagaraSystem.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "RTS_Survival/UnitData/UnitCost.h"
#include "FieldConstructionData/FieldConstructionData.h"
#include "FieldConstructionTypes/FieldConstructionTypes.h"
#include "FieldConstructionAbilityComponent.generated.h"

class ASquadController;
class ASquadUnit;
class USquadUnitAnimInstance;
class AStaticPreviewMesh;
class AFieldConstruction;
class UNiagaraComponent;
class UStaticMeshComponent;
class URTSTimedProgressBarManager;
struct FUnitAbilityEntry;


USTRUCT(Blueprintable)
struct FFieldConstructionAbilitySettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EFieldConstructionType FieldConstructionType = EFieldConstructionType::DefaultGerHedgeHog;

	// Attempts to add the abilty to this index of the Unit's Ability Array.
	// Reverts to first empty index if negative or already occupied.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 PreferredAbilityIndex = INDEX_NONE;

	// How long the ability is on cooldown after use. (does not affect behaviour duration)
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 Cooldown = 0;

	// Resources paid when the field construction command is queued.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FUnitCost Costs = FUnitCost();

	// How long the field construction takes.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ConstructionTime = 15.f;

	// To spawn to actor to construct.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TSubclassOf<AFieldConstruction> FieldConstructionClass;

	// Mesh used for previewing the placement of the field construction.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<UStaticMesh> PreviewMesh;

	// Defines rules about how the field construction is built.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FFieldConstructionData FieldConstructionData;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ConstructionBarSizeMlt = 1.f;

	// One-shot effect that will play at the location of the construction when it completes.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Effect")
	TObjectPtr<UNiagaraSystem> OnCompletionEffect;
};

// The work animation the squad loops while it builds; set it together with the matching equipment mesh.
UENUM(BlueprintType)
enum class EFieldConstructionWorkAnimation : uint8
{
	Welding,
	// Digging with a shovel, for constructions that are dug in such as mines.
	Shovelling
};

USTRUCT(Blueprintable)
struct FFieldConstructionEquipmentData
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Effect")
	EFieldConstructionWorkAnimation WorkAnimation = EFieldConstructionWorkAnimation::Welding;

	// The equipment that the scavenger uses.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Effect")
	TObjectPtr<UStaticMesh> FieldConstructEquipment;

	// The socket to which the ScavengeEquipment can be attached.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Effect")
	FName FieldConstructSocketName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Effect")
	TObjectPtr<UNiagaraSystem> FieldConstructEffect;

	// The name of the socket on the equipment mesh to attach the effect to.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Effect")
	FName FieldConstructEffectSocketName;
};

UENUM()
enum class EFieldConstructionAbilityPhase : uint8
{
	None,
	MovingToLocation,
	Constructing,
	Completed
};

USTRUCT()
struct FFieldConstructionUnitEquipmentState
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ASquadUnit> M_SquadUnit = nullptr;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_EquipmentMesh = nullptr;

	UPROPERTY()
	TObjectPtr<UNiagaraComponent> M_EquipmentEffect = nullptr;
};

USTRUCT()
struct FFieldConstructionActiveState
{
	GENERATED_BODY()

	void Reset()
	{
		M_PreviewActor = nullptr;
		M_SpawnedConstruction = nullptr;
		M_TargetLocation = FVector::ZeroVector;
		M_TargetRotation = FRotator::ZeroRotator;
		M_ConstructionDuration = 0.f;
		M_ProgressBarActivationID = 0;
		M_CurrentPhase = EFieldConstructionAbilityPhase::None;
		M_ConstructionType = EFieldConstructionType::DefaultGerHedgeHog;
	}

	UPROPERTY()
	TWeakObjectPtr<AStaticPreviewMesh> M_PreviewActor = nullptr;

	UPROPERTY()
	TWeakObjectPtr<AFieldConstruction> M_SpawnedConstruction = nullptr;

	FVector M_TargetLocation = FVector::ZeroVector;
	FRotator M_TargetRotation = FRotator::ZeroRotator;
	float M_ConstructionDuration = 0.f;
	uint64 M_ProgressBarActivationID = 0;
	EFieldConstructionAbilityPhase M_CurrentPhase = EFieldConstructionAbilityPhase::None;
	EFieldConstructionType M_ConstructionType = EFieldConstructionType::DefaultGerHedgeHog;
};

/**
 * @brief Component that lets squads place and build field constructions including visuals and equipment handling.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UFieldConstructionAbilityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UFieldConstructionAbilityComponent();

	void AddStaticPreviewWaitingForConstruction(AStaticPreviewMesh* StaticPreview);

	UStaticMesh* GetPreviewMesh() const { return FieldConstructionAbilitySettings.PreviewMesh; }

	FFieldConstructionData GetFieldConstructionData() const
	{
		return FieldConstructionAbilitySettings.FieldConstructionData;
	}

	EFieldConstructionType GetConstructionType() const
	{
		return FieldConstructionAbilitySettings.FieldConstructionType;
	}

	/**
	 * @brief Starts the field construction command for this component's construction type.
	 * @param ConstructionLocation Target build location.
	 * @param ConstructionRotation Rotation for the construction actor.
	 * @param StaticPreviewActor Preview actor placed by the player.
	 */
	virtual void ExecuteFieldConstruction(const FVector& ConstructionLocation, const FRotator& ConstructionRotation,
	                                      AStaticPreviewMesh* StaticPreviewActor);
	/**
	 * @brief Terminates the active field construction command and cleans up visuals.
	 * @param StaticPreviewActor Preview actor cached on the command queue.
	 */
	virtual void TerminateFieldConstructionCommand(AActor* StaticPreviewActor);

	/**
	 * @brief Extra rule of the builder for a spot, asked by the preview and by the host's order check.
	 * @param Location Spot the player points at.
	 * @param Yaw Direction of the preview.
	 * @return Why the spot does not do; empty when the builder has nothing against it.
	 */
	virtual FText GetPlacementRefusal(const FVector& Location, float Yaw) const { return FText::GetEmpty(); }

	/** @return True when GetPlacementRefusal replaces the check for things standing on the preview's tiles. */
	virtual bool GetChecksOwnGround() const { return false; }

	/**
	 * @brief Speeds up construction for research such as Tech_Pioneer_Entrenching; stacks by multiplying.
	 * @param SpeedMultiplier Positive factor; 1.35 builds 35% faster (duration divided by it).
	 */
	void ApplyConstructionSpeedMultiplier(const float SpeedMultiplier);
	// ----------------------------- Networked match: the tool in a soldier's hands -----------------------------
	/** @return Which of the squad's field constructions this soldier holds the tool of; INDEX_NONE for none. */
	static int32 Net_FindTool(const ASquadUnit& Soldier);
	/** @return The squad's field construction with this index, in the same order on host and client; or null. */
	static UFieldConstructionAbilityComponent* Net_GetByIndex(const ASquadUnit& Soldier, int32 Index);
	/** @brief Client: puts this ability's tool in the soldier's hands and starts the work animation. */
	void NetCopy_StartWork(ASquadUnit& Soldier);
	/** @brief Client: takes the tool away; the soldier stops its own animation. */
	void NetCopy_TakeTool(ASquadUnit& Soldier);

	float GetConstructionSpeedMultiplier() const { return M_ConstructionSpeedMultiplier; }
	// The build time with the full squad alive, after technologies.
	float GetFullSquadConstructionDurationSeconds() const;

protected:
	// Called when the game starts
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings")
	FFieldConstructionAbilitySettings FieldConstructionAbilitySettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Settings|Effects")
	FFieldConstructionEquipmentData FieldConstructionEquipmentSettings;

	/** @return The build button as the settings describe it. */
	FUnitAbilityEntry MakeAbilityEntry() const;

private:
	void BeginPlay_SetFieldTypeOnConstructionData();
	void BeginPlay_SetOwningSquadController();
	void BeginPlay_ValidateSettings() const;
	void BeginPlay_AddAbility();
	void BeginPlay_CacheTimedProgressBarManager();
	void AddAbilityToCommands();
	void AddAbilityToSquad(ASquadController* Squad);
	bool GetIsValidCommandsInterface() const;

	UPROPERTY()
	TArray<TObjectPtr<AStaticPreviewMesh>> M_StaticPreviewsWaitingForConstruction;

	UPROPERTY()
	TObjectPtr<ASquadController> M_OwningSquadController = nullptr;
	bool GetIsValidSquadController() const;
	bool GetIsValidPreviewActor() const;
	bool GetIsValidSpawnedConstruction() const;

	UPROPERTY()
	FTimerHandle M_FieldConstructionRangeCheckHandle;

	UPROPERTY()
	FTimerHandle M_FieldConstructionDurationHandle;

	UPROPERTY()
	FFieldConstructionActiveState M_ActiveConstructionState;

	UPROPERTY()
	TArray<FFieldConstructionUnitEquipmentState> M_FieldConstructionEquipment;

	UPROPERTY()
	TWeakObjectPtr<URTSTimedProgressBarManager> M_TimedProgressBarManager;
	bool GetIsValidTimedProgressBarManager() const;

	// Product of researched construction speed technologies.
	float M_ConstructionSpeedMultiplier = 1.f;

	void StartMovementToConstruction();
	void OnUnitCloseEnoughForConstruction();
	bool GetAnySquadUnitWithinConstructionRange() const;
	void StartConstructionPhase();
	AFieldConstruction* SpawnFieldConstructionActor();
	UStaticMeshComponent* GetPreviewMeshComponent(AActor* StaticPreviewActor) const;
	void SetupSpawnedConstruction(AFieldConstruction* SpawnedConstruction, UStaticMeshComponent* PreviewMeshComponent);
	void StartConstructionTimer();
	float CalculateConstructionDurationSeconds() const;
	int32 GetAliveSquadUnitCount() const;
	int32 GetMaxSquadUnitCount() const;
	void FinishConstruction();
	void SpawnCompletionEffect() const;
	void AddEquipmentToSquad();
	void GiveTool(ASquadUnit& SquadUnit);
	static void RemoveTool(FFieldConstructionUnitEquipmentState& EquipmentState);
	void PlayWork(USquadUnitAnimInstance& AnimInstance) const;
	void RemoveEquipmentFromSquad();
	void DisableSquadWeapons(const bool bDisable) const;
	void PlayConstructionAnimation() const;
	void StopConstructionAnimation() const;
	void DestroyPreviewActor(AActor* StaticPreviewActor) const;
	UFUNCTION()
	void OnConstructionActorDestroyed(AActor* DestroyedActor);
	void ResetConstructionState();
	void DestroyConstructionAtTerminateWhileConstructing();
	void StopConstructionRangeCheckTimer();
	void StopConstructionDurationTimer();
	void ReportError_InvalidConstructionState(const FString& ErrorContext) const;
	void TeleportSquadUnitsAroundConstructionSite();
	/**
     * @brief Attempts to teleport a squad unit to a safe ring position around the construction site.
     * @param SquadUnit Unit to teleport.
     * @param ConstructionCenter Center of the construction site.
     * @param TargetAngleRadians Angle around the center (radians) for the slot.
     * @param DesiredRadiusFromCenter Desired distance from the center.
     * @param MinimumTeleportZ Lowest acceptable Z for teleport placement.
     * @return True if the unit was successfully teleported.
     */
	bool TryTeleportSquadUnitToConstructionRing(ASquadUnit* SquadUnit, const FVector& ConstructionCenter,
	                                            float TargetAngleRadians, float DesiredRadiusFromCenter,
	                                            float MinimumTeleportZ) const;
	friend struct FFieldConstructionBarPlayer;
	void StartConstructionProgressBar(AFieldConstruction* SpawnedConstruction);
	void StopConstructionProgressBar();

	UPROPERTY()
	TObjectPtr<AFieldConstruction> M_FieldConstructionInProgress = nullptr;
};
