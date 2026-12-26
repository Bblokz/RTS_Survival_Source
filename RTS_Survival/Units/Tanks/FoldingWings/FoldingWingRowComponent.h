// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "RTS_Survival/Units/Tanks/FoldingWings/VehicleStandStill.h"
#include "RTS_Survival/Units/Tanks/VehicleOrderHold.h"
#include "FoldingWingRowComponent.generated.h"

class ACPPTurretsMaster;
class ATrackedTankMaster;
class UAddOnArmorPanelsComponent;
class UAnimSequence;
class UModeAbilityComponent;
class USceneComponent;
class USkeletalMeshComponent;

/** @brief Wing index in M_Wings; whether its plate is on the vehicle now. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnFoldingWingIntactChanged, int32 /*WingIndex*/, bool /*bIsIntact*/);

/** @brief What makes the row fold out. */
UENUM(BlueprintType)
enum class EFoldingWingTrigger : uint8
{
	// From the start of digging in until the vehicle breaks cover.
	DigIn,
	// While the vehicle's mode ability is on.
	ModeAbility,
	// Some seconds after the vehicle stopped, until it drives or turns.
	StandingStill,
	// Only through SetDeployed.
	External
};

/** @brief One hinged part: its meshes, its swing, the add-on panel it stands for and who shelters behind it. */
USTRUCT(BlueprintType)
struct FFoldingWingSettings
{
	GENERATED_BODY()

	// Component tag of the part, pivot on the hinge, placed folded.
	UPROPERTY(EditDefaultsOnly, Category = "Wing")
	FName WingTag;

	// Turn from folded to open in the part's own axes; more than half a turn keeps its direction.
	UPROPERTY(EditDefaultsOnly, Category = "Wing")
	FRotator OpenRotation = FRotator::ZeroRotator;

	// Share of the swing in which this part moves, so that one part can wait for another. X start, Y end.
	UPROPERTY(EditDefaultsOnly, Category = "Wing")
	FVector2D MoveWindow = FVector2D(0.0, 1.0);

	// Panel of the hull's add-on armour layout that this plate is; INDEX_NONE for a part that cannot be shot off.
	UPROPERTY(EditDefaultsOnly, Category = "Wing")
	int32 PanelIndex = INDEX_NONE;

	// Feet of each soldier behind the open plate, looking outward, in vehicle space. Only for AShootOffScreenWall.
	UPROPERTY(EditDefaultsOnly, Category = "Wing")
	TArray<FTransform> CoverStands;

	// Middle of the plate in the plate's own space: hits are charged to the nearest plate and its debris starts here.
	UPROPERTY(EditDefaultsOnly, Category = "Wing")
	FVector PlateCentre = FVector::ZeroVector;

	// Optional ram: barrel tag and rod tag; both are aimed at each other while the wing swings.
	UPROPERTY(EditDefaultsOnly, Category = "Wing|Ram")
	FName RamBarrelTag;

	UPROPERTY(EditDefaultsOnly, Category = "Wing|Ram")
	FName RamRodTag;

	// Where the rod's eye is bolted to the plate, in the plate's own space.
	UPROPERTY(EditDefaultsOnly, Category = "Wing|Ram")
	FVector RamLug = FVector::ZeroVector;
};

/** @brief A tagged skeletal mesh whose one animation runs from folded (first frame) to open (last frame). */
USTRUCT(BlueprintType)
struct FFoldingAnimationSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	FName MeshTag;

	// Folding in plays it backwards.
	UPROPERTY(EditDefaultsOnly, Category = "Animation")
	TObjectPtr<UAnimSequence> OpenAnimation = nullptr;
};

/** @brief Runtime side of FFoldingWingSettings, same index. */
USTRUCT()
struct FFoldingWingState
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USceneComponent> Wing = nullptr;

	UPROPERTY()
	TObjectPtr<USceneComponent> RamBarrel = nullptr;

	UPROPERTY()
	TObjectPtr<USceneComponent> RamRod = nullptr;

	FQuat FoldedRotation = FQuat::Identity;
	bool bIsIntact = true;
};

/**
 * @brief Folds parts of a tracked vehicle out and in: hinged plates, flaps, spades and animated walls or decks. Plates
 * that name an add-on armour panel can be shot off one by one; the panels decide which plates are there, so damage,
 * death, repairs and loaded saves follow one state. A vehicle can have several rows with their own triggers.
 * @note Clients of a networked match follow the dig-in phase and the deployed parts of the tank; the host decides.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UFoldingWingRowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFoldingWingRowComponent();

	/** @return The row that folds out with the dig-in of the vehicle, or null. */
	static UFoldingWingRowComponent* FindDigInRow(const AActor* Vehicle);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	const TArray<FFoldingWingSettings>& GetWings() const { return M_Wings; }
	FOnFoldingWingIntactChanged& GetOnWingIntactChanged() { return M_OnWingIntactChanged; }

	bool GetIsWingIntact(int32 WingIndex) const;
	/** @return False when the row has plates and every one is gone; digging in then gives no cover. */
	bool GetHasAnyIntactWing() const;

	/** @return The intact wing whose plate centre is closest, or INDEX_NONE when all are gone. */
	int32 FindIntactWingClosestTo(const FVector& WorldLocation) const;

	/**
	 * @brief Takes one plate off through the add-on armour, so its zone, debris and repairs stay in step.
	 * @param WingIndex Plate to lose; nothing happens when it is already gone or has no panel.
	 */
	void KnockOffWing(int32 WingIndex);

	/** @return 0 folded, 1 fully open. */
	UFUNCTION(BlueprintPure, Category = "Folding Wings")
	float GetDeployAlpha() const { return M_DeployAlpha; }

	bool GetIsFoldedIn() const { return M_DeployAlpha <= 0.f && M_TargetAlpha <= 0.f; }
	bool GetIsFoldingIn() const { return M_DeployAlpha > 0.f && M_TargetAlpha <= 0.f; }
	bool GetDoesRefuseWhileTowing() const { return bM_RefusesWhileTowing; }

	/** @brief For rows with the External trigger; ignored on clients, which hear it from the host. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Folding Wings")
	void SetDeployed(const bool bIsDeployed);

	/** @brief Keeps the vehicle's orders waiting until the parts are in; called by the tank while they fold in. */
	void HoldOrdersUntilFoldedIn();

	/**
	 * @brief Lets the parts come in before the hull drives or turns, for rows with bM_FoldsInBeforeDriving.
	 * @param bIsOrder True for an order of the queue, which then waits; other turns are dropped and asked again.
	 * @return Whether the hull must not move yet.
	 */
	bool FoldInBeforeMovement(bool bIsOrder);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings")
	EFoldingWingTrigger M_Trigger = EFoldingWingTrigger::DigIn;

	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings")
	TArray<FFoldingWingSettings> M_Wings;

	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings")
	TArray<FFoldingAnimationSettings> M_Animations;

	// With the DigIn trigger the same as the dig-in time of the vehicle's EDigInType, so the plates stop when they
	// start to stop shots.
	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings", meta = (ClampMin = "0.1", Units = "Seconds"))
	float M_SwingOutSeconds = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings", meta = (ClampMin = "0.1", Units = "Seconds"))
	float M_SwingInSeconds = 1.5f;

	// Only for the StandingStill trigger.
	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings", meta = (ClampMin = "0.0", Units = "Seconds"))
	float M_SecondsStillBeforeOpening = 1.5f;

	// Refuses the dig-in order while the vehicle is in tow, and hitching while the parts are out.
	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings")
	bool bM_RefusesWhileTowing = false;

	// The hull stays put while the parts are out. Not needed with the DigIn trigger, which does so itself.
	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings")
	bool bM_HoldsVehicleInPlace = false;

	// Only for the StandingStill trigger: a drive or turn order first folds the parts in and then starts. The host then
	// tells its clients when the parts move, through the same channel as the External trigger; one such row per vehicle.
	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings")
	bool bM_FoldsInBeforeDriving = false;

	// Tag of a collision mesh in the shape of the folded parts; it stops shots only while they are fully folded.
	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings")
	FName M_FoldedCollisionTag;

	// Tag of the child actor component whose turret is drawn higher while the parts stand up around it.
	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings|Turret")
	FName M_TurretTag;

	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings|Turret", meta = (Units = "Degrees"))
	float M_TurretMinPitchFolded = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings|Turret", meta = (Units = "Degrees"))
	float M_TurretMinPitchOpen = 0.f;

	// The turret aims but does not fire until the parts are fully out. Needs M_TurretTag.
	UPROPERTY(EditDefaultsOnly, Category = "Folding Wings|Turret")
	bool bM_HoldsFireUntilOpen = false;

	/** @brief Called on the host and on clients when the row starts to fold out or in. */
	virtual void SetIsOpening(bool bIsOpening);

	ATrackedTankMaster* GetTank() const { return M_Tank.Get(); }

private:
	UPROPERTY()
	TArray<FFoldingWingState> M_WingStates;

	// Same index as M_Animations; null entries were reported at BeginPlay.
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> M_AnimatedMeshes;

	UPROPERTY()
	TWeakObjectPtr<ATrackedTankMaster> M_Tank;

	UPROPERTY()
	TWeakObjectPtr<UModeAbilityComponent> M_ModeAbility;

	UPROPERTY()
	TWeakObjectPtr<UAddOnArmorPanelsComponent> M_ArmorPanels;
	bool GetIsValidArmorPanels() const;

	FOnFoldingWingIntactChanged M_OnWingIntactChanged;

	FTimerHandle M_StandStillTimer;
	FTimerHandle M_FirstTurretPitchTimer;
	FVehicleStandStill M_StandStill;

	float M_DeployAlpha = 0.f;
	float M_TargetAlpha = 0.f;
	FVehicleOrderHold M_OrderHold;
	// The vehicle's Blueprint sets the turret up shortly after BeginPlay; its pitch limits wait for that.
	bool bM_IsTurretReady = false;

	// What the folded collision had before it was switched off; the vehicle's Blueprint sets it up after BeginPlay.
	TEnumAsByte<ECollisionEnabled::Type> M_FoldedCollisionSetting = ECollisionEnabled::NoCollision;
	bool bM_IsFoldedCollisionOff = false;

	void BeginPlay_FindWings(const ATrackedTankMaster& Tank);
	void BeginPlay_FindAnimatedMeshes(const ATrackedTankMaster& Tank);
	void BeginPlay_FollowArmorPanels(const ATrackedTankMaster& Tank);
	void BeginPlay_FollowTrigger(ATrackedTankMaster& Tank);
	void BeginPlay_FollowModeAbility(ATrackedTankMaster& Tank);
	void BeginPlay_StartTimers();

	void OnDigInPhaseChanged(uint8 NewPhase);
	void OnModeActiveChanged(bool bIsModeActive);
	void OnDeployedPartsChanged();
	void CheckStandingStill();
	bool GetDoesHostShareOpening() const;
	/** @brief Host only, for rows whose clients cannot see in time that the vehicle is about to drive. */
	void ShareIsOpening(bool bIsOpening);

	void OnArmorPanelsChanged(int32 HiddenPanelMask, bool bThrowsDebris);
	void SetWingIntact(int32 WingIndex, bool bIsIntact);
	/** @brief The host tells its clients which plates are gone; a client's own guess may be another plate. */
	void ShareLostPlates() const;
	void NetCopy_ReadLostPlates();

	void ApplyDeployAlpha();
	void ApplyAnimations() const;
	void ApplyFoldedCollision();
	void OnTurretReady();
	void ApplyTurretMinPitch() const;
	void ApplyTurretHoldFire() const;
	/** @return The turret named by M_TurretTag, or null; it goes before the vehicle when the vehicle dies. */
	ACPPTurretsMaster* FindTurret() const;
	void AimRam(const FFoldingWingSettings& Settings, const FFoldingWingState& State) const;
	/** Debris of a plate that is lost while open must start where the plate is, not where it folds. */
	void UpdateDebrisStart(int32 WingIndex) const;

	void OnFoldedIn();
	void HoldHull();
	void ReleaseHull();
	/** @brief Lets the orders go on that waited for the parts. */
	void ReleaseOrders();
	bool GetIsLivingHostTank() const;
};
