// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/GameUI/BuildingExpansion/WidgetBxpOptionState/BxpOptionData.h"
#include "RTS_Survival/Player/SellMode/RTSSellTypes.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "SellModeTestSubsystem.generated.h"

class ABuildingExpansion;
class ARTSFieldTrench;
struct FFieldTrenchPieceSale;
class ACPPController;
class ANomadicVehicle;
class USellModeComponent;
class UW_SellConfirmDialog;
class FSellModeTestErrorCounter;

UENUM()
enum class ESellModeTestStage : uint8
{
	WaitingForStart,
	WaitingForTrucks,
	WaitingForDeploys,
	WaitingForBxpLoaded,
	// The placed expansions build; the Pak 40 pit and the tank spawn meanwhile.
	WaitingForBuilt,
	ShotSellButton,
	ShotSellableHover,
	ShotHeadquartersHover,
	ConfirmDialog,
	WaitingAfterBuildingSale,
	WaitingAfterFieldDefenseSale,
	// A paid field trench is dug where the pit stood; its pieces are then sold one by one.
	DiggingPaidTrench,
	ShotTrenchPieceHover,
	SellingTrenchRest,
	ExitPending,
	Finished
};

/** @brief One base building of the sell test: its truck, its deploy and the expansion placed on it. */
USTRUCT()
struct FSellModeTestBuilding
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> Truck;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> Expansion;

	ENomadicSubtype Subtype = ENomadicSubtype::Nomadic_None;
	FString Label;
	FVector Location = FVector::ZeroVector;
	float DeployYaw = 0.f;
	bool bDeployOrdered = false;
	bool bIsDeployed = false;

	// The expansion option picked for slot SlotIndex; false when the building offers nothing the test can place.
	FBxpOptionData Option;
	bool bHasOption = false;
	int32 SlotIndex = INDEX_NONE;
};

/** @brief What the sell test read just before and just after a sale, so the refund can be checked exactly. */
struct FSellModeTestSaleRecord
{
	FRTSSellQuote Quote;
	TMap<ERTSResourceType, int32> AmountsBefore;
	TMap<ERTSResourceType, int32> AmountsAfter;
	TMap<ERTSResourceType, int32> StorageBefore;
	TMap<ERTSResourceType, int32> StorageAfter;
	// The storage capacity the sold structure takes along (its drop off and its expansions' extra storage).
	TMap<ERTSResourceType, int32> ExpectedStorageRemoved;
	// The structure and the expansions sold with it, and the non-unit actors attached to them (turrets, parts).
	TArray<TWeakObjectPtr<AActor>> SoldActors;
	TArray<TWeakObjectPtr<AActor>> AttachedParts;
	// Error kinds the run had logged before the sale: a sale fails only on an error text not seen before it.
	int32 ErrorsBefore = 0;
	// Where the sold structure stood; the sinking copy of it must go down from here.
	FVector TargetLocation = FVector::ZeroVector;
};

/**
 * @brief -SellModeValidate: deploys a German HQ and a Medium Tank Factory, places an expansion on each through the real
 * option + placement clicks and builds a standalone Pak 40 pit. Checks the sell rules (HQ refused, units no target,
 * refunds), hovers the structures in sell mode for screenshots, opens and escapes the confirm, sells the factory through
 * the confirm and the pit at once, and checks the paid resources. Optional -SellModeAnchorX= / -SellModeAnchorY=.
 * Log lines RTS_SELL_TEST, screenshots in Saved/SellModeTest; run with -RenderOffscreen; not in shipping builds.
 */
UCLASS()
class RTS_SURVIVAL_API USellModeTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	ESellModeTestStage M_Stage = ESellModeTestStage::WaitingForStart;
	float M_BootSeconds = -1.f;
	float M_StageSeconds = 0.f;
	// Steps within a stage (click, shot, escape) and the real time the last step was taken.
	int32 M_StageStep = 0;
	float M_StepSeconds = 0.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	int32 M_PlacingBuildingIndex = INDEX_NONE;
	int32 M_ExitFramesLeft = 0;
	bool bM_IsSuppressingErrorDialogs = false;
	bool bM_FieldDefenseSkipped = false;
	bool bM_HasTankSpot = false;
	FVector M_Anchor = FVector::ZeroVector;
	FVector M_FieldDefenseLocation = FVector::ZeroVector;
	FVector M_TankLocation = FVector::ZeroVector;
	// Where the hover put the viewport cursor, in Slate's absolute coordinates.
	FVector2D M_CursorAbsolutePosition = FVector2D::ZeroVector;

	// Index 0: the HQ, index 1: the non-HQ building that is sold.
	UPROPERTY()
	TArray<FSellModeTestBuilding> M_Buildings;

	UPROPERTY()
	TWeakObjectPtr<ABuildingExpansion> M_FieldDefense;

	// What the pit's queue item would have cost; set on the pit as its paid price.
	TMap<ERTSResourceType, int32> M_FieldDefensePaidCost;

	UPROPERTY()
	TWeakObjectPtr<APawn> M_Tank;

	FSellModeTestSaleRecord M_Sale;

	// The paid trench of the trench stages, what digging it cost and what its sales paid back.
	TWeakObjectPtr<ARTSFieldTrench> M_PaidTrench;
	int32 M_TrenchRadixiteBeforeDig = 0;
	int32 M_TrenchPaidRadixite = 0;
	int32 M_TrenchRefundedRadixite = 0;
	int32 M_TrenchSaleCount = 0;

	// Shared, not unique: the counter class lives in the .cpp, and a shared pointer deletes an incomplete type safely.
	TSharedPtr<FSellModeTestErrorCounter> M_ErrorCounter;

	// ---- Bookkeeping ----
	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void LogInfo(const FString& Text) const;
	float GetNow() const;
	float GetStageElapsed() const;
	float GetStepElapsed() const;
	void EnterStage(ESellModeTestStage NewStage);
	void AdvanceStep();
	void FailAndFinish(const FString& Description, const FString& Details = FString());
	void Finish();
	void TickExitPending();
	int32 GetErrorCount() const;
	int32 GetNewErrorKindCount() const;
	ACPPController* GetPlayerController() const;
	USellModeComponent* GetSellModeComponent() const;
	ANomadicVehicle* GetBuildingTruck(int32 BuildingIndex) const;

	// ---- Start, spawn and deploy ----
	void TickWaitingForStart();
	bool StartGameAndGetIsReady() const;
	bool FindAnchor(FVector& OutAnchor) const;
	void GivePlayerResources() const;
	bool SetupBuildings();
	void RequestTruckSpawns();
	void TickWaitingForTrucks();
	void TickWaitingForDeploys();
	bool TickDeployAndGetIsBuilding(FSellModeTestBuilding& Building, float StageElapsed);

	// ---- Expansions, pit and tank ----
	void PickExpansionOptions();
	static bool PickPlaceableOption(const ANomadicVehicle& Truck, FBxpOptionData& OutOption);
	void StartPlacingNextBxp(int32 FromBuildingIndex);
	void TickWaitingForBxpLoaded();
	bool GetPlacementClickLocation(const FSellModeTestBuilding& Building, FVector& OutLocation) const;
	void OnBxpPlacementFailed(const FString& Description);
	void RequestFieldDefenseAndTank();
	void RequestFieldDefense();
	void OnFieldDefenseSpawned(ABuildingExpansion* SpawnedExpansion);
	void RequestTank();
	void TickWaitingForBuilt();
	bool GetAreExpansionsBuilt() const;
	bool GetIsFieldDefenseSettled() const;
	void CheckBuiltStateAfterTimeout();
	void ProceedToRuleChecks();

	// ---- Rule checks ----
	void RunRuleChecks();
	void CheckHeadquartersQuotes();
	void CheckUnitsAreNoTargets();
	void CheckBuildingQuote();
	void CheckBuildingExpansionQuote();
	void CheckFieldDefenseQuote();
	TMap<ERTSResourceType, int32> GetExpectedBuildingPrice(const ANomadicVehicle& Building, int32& OutBuiltCount) const;
	TMap<ERTSResourceType, int32> GetExpectedExpansionPrice(const ABuildingExpansion& Expansion) const;

	// ---- Hover screenshots ----
	void EnterSellModeForShots();
	void TickShotSellButton();
	void TickShotSellableHover();
	void TickShotHeadquartersHover();

	/**
	 * @brief Keeps the viewport cursor on the structure so the controller's tick feeds it to the sell mode, then
	 * checks the outline and the cursor plate and takes the screenshot.
	 * @param Target The structure hovered.
	 * @param ShotName File name of the screenshot.
	 * @param bExpectOutline True when the hover must outline it (sellable), false when it must not (refused).
	 * @return True once the shot was taken and the next stage may start.
	 */
	bool TickHoverAndShoot(AActor* Target, const FString& ShotName, bool bExpectOutline);
	void FocusCamera(const FVector& FocusLocation) const;
	void HoldCameraStill() const;
	bool MoveViewportCursorTo(const FVector& WorldLocation);
	static void SetSyntheticCursorMovesEnabled(bool bEnabled);
	void CheckSellButtonShown();
	void TakeShot(const FString& ShotName) const;

	// ---- Confirm and sales ----
	void TickConfirmDialog();
	void ConfirmDialog_Click(USellModeComponent& SellMode);
	void ConfirmDialog_Escape(USellModeComponent& SellMode);
	void ReopenConfirmForSale(USellModeComponent& SellMode);
	void SellBuildingThroughConfirm(USellModeComponent& SellMode);
	/** @return Whether the open confirm dialog was answered with Sell the way its button does. */
	bool PressConfirmDialogSell() const;
	void TickWaitingAfterBuildingSale();
	void CheckBuildingSaleResults();
	/** @return The temporary actor RTSSellTeardownFx sinks in place of the sold structure, or null. */
	AActor* FindSellSinkCopy() const;
	void CheckSellSinkCopy(const FString& CheckName, const float MinDropCm);
	void StartFieldDefenseSale();
	void TickWaitingAfterFieldDefenseSale();

	// ---- Paid field trench ----
	/** @brief Digs a paid trench of the player where the pit stood, pointing away from the base. */
	void StartPaidTrench();
	void TickDiggingPaidTrench();
	/** @brief The cursor hovers a middle piece: exactly the pieces its sale removes are outlined; then it is clicked. */
	void TickShotTrenchPieceHover();
	/** @brief Sells the first piece until the trench is gone; the refunds never pass the share of what was paid. */
	void TickSellingTrenchRest();
	/**
	 * @brief Clicks the piece in sell mode as the controller does with the cursor hit, and checks the sale.
	 * @return Whether the click sold it.
	 */
	bool SellTrenchPieceByClick(ARTSFieldTrench& Trench, int32 PieceIndex, const FString& Label);
	/** @return Whether the outlined pieces of the trench are exactly those the sale removes; details name the misses. */
	static bool GetIsTrenchOutlineExact(const ARTSFieldTrench& Trench, const FFieldTrenchPieceSale& Sale,
	                                    FString& OutDetails);
	int32 ReadRadixite() const;
	void RecordBeforeSale(AActor& Target);
	void RecordAfterSale();
	void CheckSaleResourceDeltas(const FString& Context);
	void CheckSaleStorageDelta(const FString& Context);
	void CheckSoldActorsGone(const FString& Context);
	UW_SellConfirmDialog* FindConfirmDialog() const;
	bool GetIsConfirmDialogOpen() const;
	bool GetIsCursorTooltipShown() const;
	static bool GetIsActorGroupOutlined(AActor& Target);
	/**
	 * @brief What a sale of the target takes along, as the sell mode outlines it.
	 * @param Target The sold structure.
	 * @param OutStructureActors The target and, for a base building, its expansions.
	 * @param OutAttachedParts The non-unit actors attached to those (turrets, building attachments).
	 */
	static void GatherStructureActors(AActor& Target, TArray<AActor*>& OutStructureActors,
	                                  TArray<AActor*>& OutAttachedParts);
	static TMap<ERTSResourceType, int32> GetStorageRemovedWithBuilding(const ANomadicVehicle& Building);
	TMap<ERTSResourceType, int32> ReadResourceAmounts() const;
	TMap<ERTSResourceType, int32> ReadResourceStorage() const;
};
