// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "BridgeLayerTypes.h"
#include "BridgeLaunchChoreography.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionAbilityComponent.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "BridgeLayerComponent.generated.h"

struct FBridgeSite;
class ALaidAssaultBridge;
class ATrackedTankMaster;

/** The moving parts on the vehicle, found by their component tags. */
USTRUCT(BlueprintType)
struct FBridgeLayerParts
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USceneComponent> Arm;
	UPROPERTY()
	TObjectPtr<USceneComponent> Head;
	UPROPERTY()
	TObjectPtr<USceneComponent> RamCylinder;
	UPROPERTY()
	TObjectPtr<USceneComponent> RamRod;
	UPROPERTY()
	TObjectPtr<USceneComponent> Bridge;
	UPROPERTY()
	TObjectPtr<USceneComponent> BarFront;
	UPROPERTY()
	TObjectPtr<USceneComponent> BarRear;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnBridgeLayerEvent, AActor*, BridgeLayer, ALaidAssaultBridge*, Bridge);

/**
 * @brief Lets a tracked tank lay a bridge and take it back. The lay order is a normal field construction order, so the
 * button, preview, order queue and two-player sending are reused; only the work itself is replaced.
 * @note Once the bridge moves the tank finishes first; new orders wait behind it.
 * @note SET IN BP: the component tags of BridgeLayerConstants on the moving parts.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class UBridgeLayerComponent : public UFieldConstructionAbilityComponent
{
	GENERATED_BODY()

public:
	UBridgeLayerComponent();

	// ---- Mission Blueprint
	UFUNCTION(BlueprintCallable, Category = "Bridge")
	void SetMissionOptions(const FAssaultBridgeMissionOptions& NewOptions);

	/** @brief Puts a new, undamaged bridge on a vehicle that has none, for missions with a supply point. */
	UFUNCTION(BlueprintCallable, Category = "Bridge")
	bool GiveNewBridge();

	UFUNCTION(BlueprintPure, Category = "Bridge")
	EBridgeLayerPhase GetPhase() const { return M_Phase; }

	UPROPERTY(BlueprintAssignable, Category = "Bridge")
	FOnBridgeLayerEvent OnBridgeLaid;
	UPROPERTY(BlueprintAssignable, Category = "Bridge")
	FOnBridgeLayerEvent OnBridgePickedUp;

	// ---- Orders, called by ATrackedTankMaster
	virtual void ExecuteFieldConstruction(const FVector& ConstructionLocation, const FRotator& ConstructionRotation,
	                                      AStaticPreviewMesh* StaticPreviewActor) override;
	virtual void TerminateFieldConstructionCommand(AActor* StaticPreviewActor) override;
	void ExecutePickUp();
	void TerminatePickUp();

	void OnDriveFinished(uint64 CommandExecutionSerial);
	void OnTurnFinished();
	void OnOwnerDied();

	/** @return True from the first movement of the bridge until the vehicle has let go of it or holds it again. */
	bool GetMustFinish() const;
	bool GetIsAnchoring() const { return bM_IsAnchored; }
	virtual FText GetPlacementRefusal(const FVector& Location, float Yaw) const override;
	virtual bool GetChecksOwnGround() const override { return true; }
	EBridgeSiteIssue GetSiteIssue(const FVector& Centre, float Yaw) const;

	// ---- Second player
	int32 NetCopy_Read(TArrayView<uint8> Out) const;
	void NetCopy_Apply(TConstArrayView<uint8> Bytes, float LateSeconds);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bridge")
	FAssaultBridgeMissionOptions MissionOptions;

	// Spawned when the vehicle dies with the bridge on it or half laid.
	UPROPERTY(EditDefaultsOnly, Category = "Bridge")
	TSubclassOf<AActor> BrokenBridgeClass;

	// Limits of the cab MG under the carried bridge and without it.
	UPROPERTY(EditDefaultsOnly, Category = "Bridge|Weapon")
	FHullWeaponSettings GunLimitsCarrying;
	UPROPERTY(EditDefaultsOnly, Category = "Bridge|Weapon")
	FHullWeaponSettings GunLimitsEmpty;

	// How far a bridge that this vehicle did not lay may be away to be found by the pick-up button.
	UPROPERTY(EditDefaultsOnly, Category = "Bridge")
	float PickUpSearchRadius = 3000.f;

	UFUNCTION(BlueprintImplementableEvent, Category = "Bridge")
	void BP_OnPhaseChanged(EBridgeLayerPhase NewPhase);

private:
	UPROPERTY()
	TObjectPtr<ATrackedTankMaster> M_Tank;

	UPROPERTY()
	FBridgeLayerParts M_Parts;

	UPROPERTY()
	TObjectPtr<UHullWeaponComponent> M_CabGun;

	EBridgeLayerPhase M_Phase = EBridgeLayerPhase::Carrying;
	double M_PhaseStartSeconds = 0.0;

	// Order being carried out; IdNoAbility when the running phase has lost its order and only finishes its movement.
	EAbilityID M_OrderAbility = EAbilityID::IdNoAbility;
	FVector M_OrderCentre = FVector::ZeroVector;
	float M_OrderYaw = 0.f;
	int32 M_DriveAttempts = 0;

	// World pose the bridge ends on, or starts from when it is picked up.
	FTransform M_GroundPose = FTransform::Identity;
	UPROPERTY()
	TWeakObjectPtr<ALaidAssaultBridge> M_LaidBridge;
	// The ghost the player placed; it goes once the bridge itself comes down on the spot.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_PreviewActor;
	float M_BridgeHealth = 0.f;
	bool bM_IsAnchored = false;
	// Set from the spawn of the bridge until the mission has been told.
	bool bM_IsNewlyLaid = false;
	// An order was taken away while the bridge was moving: the queue waits until the movement has ended.
	bool bM_IsHoldingOrders = false;
	bool bM_IsOwnerDead = false;

	bool GetIsValidTank() const;
	bool GetHasAllParts() const;
	bool GetIsHost() const;
	double GetNowSeconds() const;
	void BeginPlay_FindParts();
	void BeginPlay_SetStartState();

	void SetPhase(EBridgeLayerPhase NewPhase);
	void SetAnchored(bool bAnchor);
	void RefreshButtons();
	void RefreshGunLimits();
	void RefuseOrder(EBridgeSiteIssue Reason);
	void TellOwner(EBridgeSiteIssue Reason) const;
	void FinishOrder();
	void AbortOrder();
	void TerminateOrder();
	void HoldOrdersUntilFinished();
	void ReleaseOrders();
	/** @return Whether this vehicle keeps the bridge closed because its arm is at it. */
	bool GetIsArmAtBridge() const;
	void DestroyPreview(AActor* OtherPreview = nullptr);

	// Laying
	void SnapOrderToZone();
	void ChooseNearSide();
	void DriveToStand();
	void OnStandReached();
	void TurnToOrderYaw();
	void StartLaunch();
	void FinishLaunch();
	bool SpawnLaidBridge();
	void SpawnBrokenBridge() const;
	void BackOff();
	void FinishBackingOff();

	// Picking up
	ALaidAssaultBridge* FindBridgeToPickUp() const;
	bool GetMayTakeBridge(ALaidAssaultBridge* Bridge) const;
	void StartClosingIn();
	void DriveUnderBridge();
	void OnUnderBridge();
	void StartLoweringArm();
	void StartRecovery();
	void FinishRecovery();

	/** @param Clearance How much further back than the place where the arm reaches the bridge. */
	FVector GetStandLocation(float Clearance) const;
	bool GetIsAt(const FVector& Stand, float ToleranceAlong, float ToleranceAcross) const;
	float GetStandClearance() const;
	FTransform GetBridgeCentreAhead() const;
	FBridgeSite FindReachableSite(const UWorld& World) const;

	// Pictures
	float GetPhaseSeconds() const;
	float GetTimedPhaseLength() const;
	void OnTimedPhaseEnded();
	void FinishRaisingArm();
	void ShowPhase(float Seconds);
	void ApplyPose(const FBridgeLaunchPose& Pose, bool bShowBridge);
	void NetCopy_ApplyGroundPose(TConstArrayView<uint8> Bytes);
};
