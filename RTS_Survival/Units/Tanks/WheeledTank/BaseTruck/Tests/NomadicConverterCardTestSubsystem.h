// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "NomadicConverterCardTestSubsystem.generated.h"

class ACPPController;
class ANomadicVehicle;
class UResourceConverterComponent;
struct FUnitAbilityEntry;

UENUM()
enum class ENomadicConverterCardTestStage : uint8
{
	WaitingForStart,
	WaitingForTruckSpawn,
	WaitingForDeploy,
	WaitingForBxpLoaded,
	WaitingForBxpsBuilt,
	WaitingAfterCardClick,
	WaitingAfterSingleToggle,
	WaitingAfterSecondCardClick,
	WaitingForPackUp,
	WaitingForRedeploy,
	WaitingForReplacedConverters,
	WaitingAfterFirstDestroy,
	WaitingAfterSecondDestroy,
	Finished
};

/**
 * @brief -NomadicConverterCardValidate: spawns a German refinery truck, deploys it and builds two refinery converters
 * through the real option and placement clicks. Checks the refinery's own card carries one conversion button for both,
 * that clicking it (ActivateActionButton) toggles both, that a mixed state offers Enable, and that pack-up removes the
 * button; after a redeploy the returned converters show the saved state again, and destroying them removes the
 * button. Optional -ConverterCardAnchorX= / -ConverterCardAnchorY=. Log lines RTS_CONVERTER_CARD_TEST; not in shipping.
 */
UCLASS()
class UNomadicConverterCardTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	ENomadicConverterCardTestStage M_Stage = ENomadicConverterCardTestStage::WaitingForStart;
	float M_BootSeconds = -1.f;
	float M_StageSeconds = 0.f;
	int32 M_PassedCheckCount = 0;
	int32 M_FailedCheckCount = 0;
	int32 M_PlacingIndex = 0;
	// Clicks spent turning converters that started off back off before the mixed-state step.
	int32 M_ExtraClickCount = 0;
	float M_LastProgressLogSeconds = 0.f;
	bool bM_StageActionDone = false;
	FVector M_Anchor = FVector::ZeroVector;

	// Expansion slots the converters are placed in.
	TArray<int32> M_ConverterSlots;

	UPROPERTY()
	TWeakObjectPtr<ANomadicVehicle> M_Refinery;

	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	float GetStageElapsed() const;
	void EnterStage(ENomadicConverterCardTestStage NewStage);
	void FailAndFinish(const FString& Description, const FString& Details = FString());
	void Finish();
	ACPPController* GetPlayerController() const;

	void TickWaitingForStart();
	bool FindAnchor(FVector& OutAnchor) const;
	void GivePlayerResources() const;
	void SpawnRefineryTruck();
	void TickWaitingForTruckSpawn();
	void TickWaitingForDeploy();
	bool PickConverterSlots();
	void StartPlacingConverter(int32 PlacingIndex);
	void ClickConverterOption();
	void TickWaitingForBxpLoaded();
	void TickWaitingForBxpsBuilt();
	void TickWaitingAfterCardClick();
	void TickWaitingAfterSingleToggle();
	void TickWaitingAfterSecondCardClick();
	void TickWaitingForPackUp();
	void TickWaitingForRedeploy();
	void TickWaitingForReplacedConverters();
	void TickWaitingAfterFirstDestroy();
	void TickWaitingAfterSecondDestroy();
	/** @return Whether the refinery is a building again; only the initial setup is fast-forwarded. */
	bool TickDeployAndGetIsBuilding();
	void FreezeConversionVisuals(const ANomadicVehicle& Refinery);
	bool bM_FrozePackUp = false;
	bool bM_FrozeTruckMontage = false;
	bool bM_FrozeDeploy = false;
	bool bM_ChassisTickWasEnabled = false;
	/** @return Whether a built converter's expansion was destroyed (the script-removal path through EndPlay). */
	bool DestroyFirstBuiltConverter();

	TArray<UResourceConverterComponent*> GetBuiltConverters() const;
	TArray<FUnitAbilityEntry> GetRefineryConversionEntries() const;
	FString DescribeConversionState() const;
	void LogWaitProgress();

	/**
	 * @brief The card must hold exactly one conversion button for all converters, of their type and showing the
	 * ability that matches their requested state.
	 * @param CheckName Prefix of the check lines.
	 * @param bExpectDisableButton Whether the button must offer Disable (all converters requested) or Enable.
	 */
	void CheckSingleConversionButton(const FString& CheckName, bool bExpectDisableButton);
	/** @return Whether the refinery's conversion button was clicked through ACPPController::ActivateActionButton. */
	bool ClickRefineryConversionButton();
};
