// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SellModeTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include <atomic>

#include "Misc/OutputDevice.h"
#include "Misc/ScopeLock.h"

/**
 * @brief Counts error lines that other code logs while the sell test runs; the test's own FAIL lines are left out.
 * The sale checks read the count of new kinds: an error text the run has not logged before. Map noise that repeats
 * all run (an enemy AI without its decision tree) then cannot fail a sale that merely runs at the same time.
 */
class FSellModeTestErrorCounter final : public FOutputDevice
{
public:
	explicit FSellModeTestErrorCounter(const FName InIgnoredCategory)
		: M_IgnoredCategory(InIgnoredCategory)
	{
	}

	virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		if ((Verbosity & ELogVerbosity::VerbosityMask) != ELogVerbosity::Error || Category == M_IgnoredCategory)
		{
			return;
		}
		++M_ErrorCount;
		FScopeLock SeenMessagesLock(&M_SeenMessagesSection);
		bool bWasSeenBefore = false;
		M_SeenMessages.Add(FString(Message), &bWasSeenBefore);
		if (not bWasSeenBefore)
		{
			++M_NewErrorKindCount;
		}
	}

	virtual bool CanBeUsedOnAnyThread() const override { return true; }

	int32 GetErrorCount() const { return M_ErrorCount.load(); }
	int32 GetNewErrorKindCount() const { return M_NewErrorKindCount.load(); }

private:
	FName M_IgnoredCategory;
	std::atomic<int32> M_ErrorCount{0};
	std::atomic<int32> M_NewErrorKindCount{0};
	FCriticalSection M_SeenMessagesSection;
	TSet<FString> M_SeenMessages;
};

#if RTS_WITH_MAP_TESTS

#include "UnrealClient.h"
#include "EngineUtils.h"
#include "Components/MeshComponent.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMeshSocket.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Slate/SceneViewport.h"
#include "Widgets/SViewport.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/FieldTrench/FieldTrenchLayout.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BXPConstructionRules/BXPConstructionRules.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/GlassButtons/W_GlassIconButton.h"
#include "RTS_Survival/GameUI/SellMode/W_SellConfirmDialog.h"
#include "RTS_Survival/GameUI/SellMode/W_SellCursorTooltip.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/Player/SellMode/SellModeComponent.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/UnitData/NomadicVehicleData.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSSellModeTest, Log, All);

namespace SellModeTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("SellModeValidate");
	const TCHAR* const AnchorXSwitch = TEXT("SellModeAnchorX=");
	const TCHAR* const AnchorYSwitch = TEXT("SellModeAnchorY=");
	const TCHAR* const ShotFolderName = TEXT("SellModeTest");
	// Slate moves the viewport cursor back to the machine's cursor after input unless this is off.
	const TCHAR* const SyntheticCursorMovesCVar = TEXT("Slate.EnableSyntheticCursorMoves");
	// UMainGameUI constructs the minimap's sell button under this name.
	const FName SellButtonName(TEXT("M_SellButton"));
	// The confirm dialog's Sell button handler (UW_SellConfirmDialog::OnSellClicked).
	const FName ConfirmSellFunctionName(TEXT("OnSellClicked"));

	constexpr float StartDelaySeconds = 4.f;
	constexpr float CameraTraceLength = 500000.f;
	// Speeds up building the expansions; the deploys are fast-forwarded. Back to 1 before the sell mode starts.
	constexpr float TestTimeDilation = 10.f;
	constexpr float FastForwardDelaySeconds = 1.f;
	constexpr float SpawnTimeoutSeconds = 30.f;
	constexpr float DeployTimeoutSeconds = 60.f;
	constexpr float BxpLoadTimeoutSeconds = 30.f;
	constexpr float BuildTimeoutSeconds = 90.f;
	// Real seconds: the camera glides to the structure and the cursor plate fades in.
	constexpr float HoverSettleSeconds = 2.f;
	constexpr float HoverTimeoutSeconds = 8.f;
	constexpr float DialogSettleSeconds = 1.f;
	// Past UW_SellConfirmDialog's input grace (0.35 s real time), which swallows the rest of a double click.
	constexpr float DialogInputGraceWaitSeconds = 0.6f;
	constexpr float AfterShotSeconds = 0.5f;
	constexpr float AfterSaleSeconds = 1.f;
	// Shots of the sale's sink and smoke ring (RTSSellTeardownFx), in real seconds after the sale.
	constexpr float SinkStartShotSeconds = 0.5f;
	constexpr float SinkMidShotSeconds = 2.f;
	// RTSSellTeardownFx names the root of its sinking copy so.
	const TCHAR* const SellSinkRootName = TEXT("SellSinkRoot");
	// A second into the sink the copy has gone down at least this far.
	constexpr float MinSinkDropAfterOneSecondCm = 100.f;
	// A screenshot is written a frame after it is requested.
	constexpr int32 ExitFramesAfterLastShot = 5;

	constexpr int32 TestResourceAmount = 1000000;
	// CheatAddStorage adds storage and stock alike; this much stock is taken off again so refunds fit in storage.
	constexpr int32 StorageHeadroomAmount = 2 * TestResourceAmount;
	constexpr int32 FallbackFieldDefenseRadixite = 200;

	constexpr int32 HqIndex = 0;
	constexpr int32 SoldBuildingIndex = 1;
	constexpr int32 BuildingCount = 2;
	constexpr int32 FirstSlotIndex = 0;
	constexpr int32 TankSpawnId = 100;
	constexpr float HqDeployYaw = 90.f;
	constexpr float SoldBuildingDeployYaw = 0.f;
	// FRTSOutlineHelpers: the SellTarget outline shares the VehicleParts stencil value.
	constexpr int32 SellOutlineStencilValue = 5;
	// The paid trench: its price per piece refunds without rounding (40 x 0.75 = 30), it digs fast, the middle piece
	// is hovered, and selling the rest is stopped if it never ends.
	constexpr int32 TrenchRadixitePerPiece = 40;
	constexpr float TrenchDigSecondsPerMetre = 0.02f;
	constexpr float TrenchDigTimeoutSeconds = 30.f;
	constexpr int32 TrenchHoveredPieceIndex = 2;
	constexpr int32 MaxTrenchSales = 20;
	const EFieldTrenchPiece PaidTrenchStraights[] = {
		EFieldTrenchPiece::Straight_500_A, EFieldTrenchPiece::Straight_500_A, EFieldTrenchPiece::Straight_500_A
	};
	constexpr ENomadicSubtype SoldBuildingSubtype = ENomadicSubtype::Nomadic_GerMedTankFactory;
	constexpr EBuildingExpansionType FieldDefenseType = EBuildingExpansionType::BTX_GerPak40Pit;
	constexpr ETankSubtype TankSubtype = ETankSubtype::Tank_Pz38t;

	// Spots beside the HQ for the sold building, the pit and the tank, in this order. -Y of the redeploy test's
	// anchor on RTS_ToCopySmall has enemies close by, so it comes last.
	const FVector SideOffsets[] = {
		FVector(4500.f, 0.f, 0.f), FVector(-4500.f, 0.f, 0.f), FVector(0.f, 4500.f, 0.f), FVector(0.f, -4000.f, 0.f)
	};
	// The pit stands +Y of the HQ, away from the enemies toward -X; the tank only serves the instant unit check.
	constexpr int32 FieldDefenseSpotIndex = 2;
	constexpr int32 TankSpotIndex = 1;

	const TArray<ERTSResourceType>& GetTestResourceTypes()
	{
		static const TArray<ERTSResourceType> ResourceTypes = {
			ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal,
			ERTSResourceType::Resource_VehicleParts, ERTSResourceType::Resource_Fuel, ERTSResourceType::Resource_Ammo,
			ERTSResourceType::Resource_Intel, ERTSResourceType::Blueprint_Weapon, ERTSResourceType::Blueprint_Vehicle,
			ERTSResourceType::Blueprint_Energy, ERTSResourceType::Blueprint_Construction,
		};
		return ResourceTypes;
	}

	FString ResourceMapText(const TMap<ERTSResourceType, int32>& Resources)
	{
		FString Text;
		for (const TPair<ERTSResourceType, int32>& Pair : Resources)
		{
			Text += FString::Printf(TEXT("%s%s=%d"), Text.IsEmpty() ? TEXT("") : TEXT(" "),
			                        *Global_GetResourceTypeAsString(Pair.Key), Pair.Value);
		}
		return Text;
	}

	FString QuoteText(const FRTSSellQuote& Quote)
	{
		return FString::Printf(
			TEXT("kind=%s refusal=%s sellable=%d confirm=%d expansions=%d refund=[%s] training=[%s] "
				"lost_to_storage=[%s] stored_lost=[%s]"),
			*UEnum::GetValueAsString(Quote.Kind), *UEnum::GetValueAsString(Quote.Refusal),
			Quote.GetIsSellable() ? 1 : 0, Quote.GetNeedsConfirm() ? 1 : 0, Quote.IncludedExpansionCount,
			*ResourceMapText(Quote.Refund), *ResourceMapText(Quote.TrainingRefund),
			*ResourceMapText(Quote.RefundLostToFullStorage), *ResourceMapText(Quote.StoredResourcesLost));
	}

	void AddCosts(TMap<ERTSResourceType, int32>& InOutTotal, const TMap<ERTSResourceType, int32>& Cost)
	{
		for (const TPair<ERTSResourceType, int32>& Pair : Cost)
		{
			InOutTotal.FindOrAdd(Pair.Key) += Pair.Value;
		}
	}

	/** @return The refund the sell rules must quote for this price: the share per resource, rounded down. */
	TMap<ERTSResourceType, int32> ScaleToRefund(const TMap<ERTSResourceType, int32>& Price)
	{
		TMap<ERTSResourceType, int32> Refund;
		for (const TPair<ERTSResourceType, int32>& Pair : Price)
		{
			const int32 Amount = FMath::FloorToInt32(static_cast<float>(Pair.Value) * RTSSellRules::RefundFraction);
			if (Amount > 0)
			{
				Refund.Add(Pair.Key, Amount);
			}
		}
		return Refund;
	}

	/** @return Whether both maps hold the same amount per resource (a missing entry counts as zero). */
	bool GetAreResourceMapsEqual(const TMap<ERTSResourceType, int32>& Left, const TMap<ERTSResourceType, int32>& Right)
	{
		for (const TPair<ERTSResourceType, int32>& Pair : Left)
		{
			if (Right.FindRef(Pair.Key) != Pair.Value)
			{
				return false;
			}
		}
		for (const TPair<ERTSResourceType, int32>& Pair : Right)
		{
			if (Left.FindRef(Pair.Key) != Pair.Value)
			{
				return false;
			}
		}
		return true;
	}

	bool GetHasPositiveAmount(const TMap<ERTSResourceType, int32>& Resources)
	{
		for (const TPair<ERTSResourceType, int32>& Pair : Resources)
		{
			if (Pair.Value > 0)
			{
				return true;
			}
		}
		return false;
	}

	bool GetIsActorOutlined(const AActor& Actor)
	{
		TArray<UPrimitiveComponent*> PrimitiveComponents;
		Actor.GetComponents<UPrimitiveComponent>(PrimitiveComponents);
		for (const UPrimitiveComponent* Component : PrimitiveComponents)
		{
			if (IsValid(Component) && Component->bRenderCustomDepth
				&& Component->CustomDepthStencilValue == SellOutlineStencilValue)
			{
				return true;
			}
		}
		return false;
	}

	void AddDropOffCapacity(const UResourceDropOff* DropOff, TMap<ERTSResourceType, int32>& InOutRemoved)
	{
		if (not IsValid(DropOff) || not DropOff->GetIsOwnedByHumanPlayer())
		{
			return;
		}
		for (const TPair<ERTSResourceType, FHarvesterCargoSlot>& Slot : DropOff->GetResourceDropOffCapacity())
		{
			InOutRemoved.FindOrAdd(Slot.Key) += Slot.Value.MaxCapacity;
		}
	}

	/** @brief Extra storage an expansion added to a drop off other than its building's own one leaves with it. */
	void AddExpansionExtraStorage(const ABuildingExpansion* Expansion, const UResourceDropOff* OwnDropOff,
	                              TMap<ERTSResourceType, int32>& InOutRemoved)
	{
		if (not IsValid(Expansion))
		{
			return;
		}
		const UResourceDropOff* ExtraDropOff = Expansion->GetExtraStorageDropOff();
		if (not IsValid(ExtraDropOff) || ExtraDropOff == OwnDropOff || not ExtraDropOff->GetIsOwnedByHumanPlayer())
		{
			return;
		}
		AddCosts(InOutRemoved, Expansion->GetExtraResourceStorage());
	}

	FSceneViewport* GetGameSceneViewport()
	{
		return GEngine != nullptr && IsValid(GEngine->GameViewport) ? GEngine->GameViewport->GetGameViewport() : nullptr;
	}

	/**
	 * The test map runs enemy AI and strafing planes; at the test's time dilation they can kill the HQ or an
	 * expansion before its rules are checked. bIsInvulnerable is an edit-only property, so the test sets it through reflection.
	 */
	void MakeInvulnerable(const AActor* Actor)
	{
		UHealthComponent* HealthComponent = IsValid(Actor) ? Actor->FindComponentByClass<UHealthComponent>() : nullptr;
		const FBoolProperty* InvulnerableProperty = FindFProperty<FBoolProperty>(
			UHealthComponent::StaticClass(), TEXT("bIsInvulnerable"));
		if (not IsValid(HealthComponent) || InvulnerableProperty == nullptr)
		{
			return;
		}
		InvulnerableProperty->SetPropertyValue_InContainer(HealthComponent, true);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Subsystem lifetime and bookkeeping
// ---------------------------------------------------------------------------------------------------------------

bool USellModeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), SellModeTestPrivate::ValidateSwitch);
}

void USellModeTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// Error dialogs are answered automatically in unattended runs, but each one stalls a frame; log them instead,
	// so the error counter below sees them.
	RTSFunctionLibrary::PushModalDialogSuppression();
	bM_IsSuppressingErrorDialogs = true;
	M_ErrorCounter = MakeShared<FSellModeTestErrorCounter>(LogRTSSellModeTest.GetCategoryName());
	if (GLog != nullptr)
	{
		GLog->AddOutputDevice(M_ErrorCounter.Get());
	}
	LogInfo(TEXT("started"));
}

void USellModeTestSubsystem::Deinitialize()
{
	if (M_ErrorCounter.IsValid() && GLog != nullptr)
	{
		GLog->RemoveOutputDevice(M_ErrorCounter.Get());
	}
	M_ErrorCounter.Reset();
	if (bM_IsSuppressingErrorDialogs)
	{
		RTSFunctionLibrary::PopModalDialogSuppression();
		bM_IsSuppressingErrorDialogs = false;
	}
	SetSyntheticCursorMovesEnabled(true);
	Super::Deinitialize();
}

TStatId USellModeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USellModeTestSubsystem, STATGROUP_Tickables);
}

void USellModeTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	HoldCameraStill();
	switch (M_Stage)
	{
	case ESellModeTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case ESellModeTestStage::WaitingForTrucks:
		TickWaitingForTrucks();
		return;
	case ESellModeTestStage::WaitingForDeploys:
		TickWaitingForDeploys();
		return;
	case ESellModeTestStage::WaitingForBxpLoaded:
		TickWaitingForBxpLoaded();
		return;
	case ESellModeTestStage::WaitingForBuilt:
		TickWaitingForBuilt();
		return;
	case ESellModeTestStage::ShotSellButton:
		TickShotSellButton();
		return;
	case ESellModeTestStage::ShotSellableHover:
		TickShotSellableHover();
		return;
	case ESellModeTestStage::ShotHeadquartersHover:
		TickShotHeadquartersHover();
		return;
	case ESellModeTestStage::ConfirmDialog:
		TickConfirmDialog();
		return;
	case ESellModeTestStage::WaitingAfterBuildingSale:
		TickWaitingAfterBuildingSale();
		return;
	case ESellModeTestStage::WaitingAfterFieldDefenseSale:
		TickWaitingAfterFieldDefenseSale();
		return;
	case ESellModeTestStage::DiggingPaidTrench:
		TickDiggingPaidTrench();
		return;
	case ESellModeTestStage::ShotTrenchPieceHover:
		TickShotTrenchPieceHover();
		return;
	case ESellModeTestStage::SellingTrenchRest:
		TickSellingTrenchRest();
		return;
	case ESellModeTestStage::ExitPending:
		TickExitPending();
		return;
	case ESellModeTestStage::Finished:
		return;
	}
}

void USellModeTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
		UE_LOG(LogRTSSellModeTest, Display, TEXT("RTS_SELL_TEST PASS %s %s"), *Description, *Details);
		return;
	}
	++M_FailedCheckCount;
	UE_LOG(LogRTSSellModeTest, Error, TEXT("RTS_SELL_TEST FAIL %s %s"), *Description, *Details);
}

void USellModeTestSubsystem::LogInfo(const FString& Text) const
{
	UE_LOG(LogRTSSellModeTest, Display, TEXT("RTS_SELL_TEST INFO %s"), *Text);
}

float USellModeTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	// Real time: the test dilates game time while the expansions build.
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

float USellModeTestSubsystem::GetStageElapsed() const
{
	return GetNow() - M_StageSeconds;
}

float USellModeTestSubsystem::GetStepElapsed() const
{
	return GetNow() - M_StepSeconds;
}

void USellModeTestSubsystem::EnterStage(const ESellModeTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageSeconds = GetNow();
	M_StepSeconds = M_StageSeconds;
	M_StageStep = 0;
	UE_LOG(LogRTSSellModeTest, Display, TEXT("RTS_SELL_TEST STAGE %s"), *UEnum::GetValueAsString(NewStage));
}

void USellModeTestSubsystem::AdvanceStep()
{
	++M_StageStep;
	M_StepSeconds = GetNow();
}

void USellModeTestSubsystem::FailAndFinish(const FString& Description, const FString& Details)
{
	Check(false, Description, Details);
	Finish();
}

void USellModeTestSubsystem::Finish()
{
	if (M_Stage == ESellModeTestStage::ExitPending || M_Stage == ESellModeTestStage::Finished)
	{
		return;
	}
	LogInfo(FString::Printf(TEXT("errors_logged_during_run=%d error_kinds=%d"), GetErrorCount(),
	                        GetNewErrorKindCount()));
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	SetSyntheticCursorMovesEnabled(true);
	if (USellModeComponent* SellMode = GetSellModeComponent())
	{
		SellMode->ExitSellMode();
	}
	UE_LOG(LogRTSSellModeTest, Display, TEXT("RTS_SELL_TEST SUMMARY passed=%d failed=%d"), M_PassedCheckCount,
	       M_FailedCheckCount);
	M_ExitFramesLeft = SellModeTestPrivate::ExitFramesAfterLastShot;
	EnterStage(ESellModeTestStage::ExitPending);
}

void USellModeTestSubsystem::TickExitPending()
{
	// Lets the last requested screenshot be written before the exit.
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	EnterStage(ESellModeTestStage::Finished);
	FPlatformMisc::RequestExit(false, TEXT("SellModeValidate"));
}

int32 USellModeTestSubsystem::GetErrorCount() const
{
	return M_ErrorCounter.IsValid() ? M_ErrorCounter->GetErrorCount() : 0;
}

int32 USellModeTestSubsystem::GetNewErrorKindCount() const
{
	return M_ErrorCounter.IsValid() ? M_ErrorCounter->GetNewErrorKindCount() : 0;
}

ACPPController* USellModeTestSubsystem::GetPlayerController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

USellModeComponent* USellModeTestSubsystem::GetSellModeComponent() const
{
	const ACPPController* Controller = GetPlayerController();
	return IsValid(Controller) ? Controller->GetSellModeComponent() : nullptr;
}

ANomadicVehicle* USellModeTestSubsystem::GetBuildingTruck(const int32 BuildingIndex) const
{
	return M_Buildings.IsValidIndex(BuildingIndex) ? M_Buildings[BuildingIndex].Truck.Get() : nullptr;
}

// ---------------------------------------------------------------------------------------------------------------
// Start, spawn and deploy
// ---------------------------------------------------------------------------------------------------------------

void USellModeTestSubsystem::TickWaitingForStart()
{
	using namespace SellModeTestPrivate;
	if (not StartGameAndGetIsReady())
	{
		return;
	}
	if (M_BootSeconds < 0.f)
	{
		M_BootSeconds = GetNow();
		return;
	}
	if (GetNow() - M_BootSeconds < StartDelaySeconds)
	{
		return;
	}
	if (not FindAnchor(M_Anchor))
	{
		FailAndFinish(TEXT("found_ground_anchor"));
		return;
	}
	GivePlayerResources();
	if (not SetupBuildings())
	{
		FailAndFinish(TEXT("found_ground_beside_anchor_for_second_building"), M_Anchor.ToCompactString());
		return;
	}
	RequestTruckSpawns();
}

bool USellModeTestSubsystem::StartGameAndGetIsReady() const
{
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller))
	{
		return false;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

bool USellModeTestSubsystem::FindAnchor(FVector& OutAnchor) const
{
	using namespace SellModeTestPrivate;
	// FParse::Value stops at commas, so the anchor comes as two values.
	float AnchorX = 0.f;
	float AnchorY = 0.f;
	if (FParse::Value(FCommandLine::Get(), AnchorXSwitch, AnchorX)
		&& FParse::Value(FCommandLine::Get(), AnchorYSwitch, AnchorY))
	{
		return GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(AnchorX, AnchorY, 0.f), OutAnchor);
	}
	const UWorld* World = GetWorld();
	const APlayerController* Controller = GetPlayerController();
	if (not IsValid(Controller) || not IsValid(Controller->PlayerCameraManager))
	{
		return false;
	}
	const FVector CameraLocation = Controller->PlayerCameraManager->GetCameraLocation();
	const FVector CameraForward = Controller->PlayerCameraManager->GetCameraRotation().Vector();
	FHitResult GroundHit;
	if (not World->LineTraceSingleByChannel(GroundHit, CameraLocation, CameraLocation + CameraForward * CameraTraceLength,
	                                        ECC_Visibility))
	{
		return false;
	}
	return GlobalAbilityHelpers::TryFindGroundLocation(this, GroundHit.Location, OutAnchor);
}

void USellModeTestSubsystem::GivePlayerResources() const
{
	using namespace SellModeTestPrivate;
	const ACPPController* Controller = GetPlayerController();
	UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (not IsValid(Resources))
	{
		return;
	}
	for (const ERTSResourceType ResourceType : GetTestResourceTypes())
	{
		// Full storage would swallow the refunds (RefundLostToFullStorage) and the checks would compare zeros.
		Resources->CheatAddStorage(ResourceType, StorageHeadroomAmount);
		Resources->SubtractResource(ResourceType, TestResourceAmount);
	}
}

bool USellModeTestSubsystem::SetupBuildings()
{
	using namespace SellModeTestPrivate;
	TArray<FVector> FreeSpots;
	for (const FVector& Offset : SideOffsets)
	{
		FVector Ground;
		if (GlobalAbilityHelpers::TryFindGroundLocation(this, M_Anchor + Offset, Ground))
		{
			FreeSpots.Add(Ground);
		}
	}
	if (FreeSpots.IsEmpty())
	{
		return false;
	}
	M_Buildings.SetNum(BuildingCount);
	M_Buildings[HqIndex].Subtype = ENomadicSubtype::Nomadic_GerHq;
	M_Buildings[HqIndex].Label = TEXT("hq");
	M_Buildings[HqIndex].Location = M_Anchor;
	M_Buildings[HqIndex].DeployYaw = HqDeployYaw;
	M_Buildings[SoldBuildingIndex].Subtype = SoldBuildingSubtype;
	M_Buildings[SoldBuildingIndex].Label = TEXT("building");
	M_Buildings[SoldBuildingIndex].Location = FreeSpots[0];
	M_Buildings[SoldBuildingIndex].DeployYaw = SoldBuildingDeployYaw;
	bM_FieldDefenseSkipped = not FreeSpots.IsValidIndex(FieldDefenseSpotIndex);
	M_FieldDefenseLocation = bM_FieldDefenseSkipped ? FVector::ZeroVector : FreeSpots[FieldDefenseSpotIndex];
	bM_HasTankSpot = FreeSpots.IsValidIndex(TankSpotIndex);
	M_TankLocation = bM_HasTankSpot ? FreeSpots[TankSpotIndex] : FVector::ZeroVector;
	LogInfo(FString::Printf(TEXT("anchor=%s building=%s pit=%s tank=%s"), *M_Anchor.ToCompactString(),
	                        *FreeSpots[0].ToCompactString(), *M_FieldDefenseLocation.ToCompactString(),
	                        *M_TankLocation.ToCompactString()));
	return true;
}

void USellModeTestSubsystem::RequestTruckSpawns()
{
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		FailAndFinish(TEXT("async_spawner_found"));
		return;
	}
	TWeakObjectPtr<USellModeTestSubsystem> WeakThis(this);
	// The spawn id is the building's index in M_Buildings.
	const auto OnTruckSpawned = [WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnId)
	{
		if (not WeakThis.IsValid() || not WeakThis->M_Buildings.IsValidIndex(SpawnId))
		{
			return;
		}
		WeakThis->M_Buildings[SpawnId].Truck = Cast<ANomadicVehicle>(SpawnedActor);
	};
	for (int32 BuildingIndex = 0; BuildingIndex < M_Buildings.Num(); ++BuildingIndex)
	{
		const FSellModeTestBuilding& Building = M_Buildings[BuildingIndex];
		const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
			FTrainingOption(EAllUnitType::UNType_Nomadic, static_cast<uint8>(Building.Subtype)),
			Building.Location, this, BuildingIndex, OnTruckSpawned, FRotator(0.f, Building.DeployYaw, 0.f));
		Check(bRequested, Building.Label + TEXT("_truck_spawn_requested"), Building.Location.ToCompactString());
		if (not bRequested)
		{
			Finish();
			return;
		}
	}
	EnterStage(ESellModeTestStage::WaitingForTrucks);
}

void USellModeTestSubsystem::TickWaitingForTrucks()
{
	using namespace SellModeTestPrivate;
	const bool bAllSpawned = not M_Buildings.ContainsByPredicate([](const FSellModeTestBuilding& Building)
	{
		return not Building.Truck.IsValid();
	});
	if (not bAllSpawned)
	{
		if (GetStageElapsed() > SpawnTimeoutSeconds)
		{
			FailAndFinish(TEXT("trucks_spawned"));
		}
		return;
	}
	for (const FSellModeTestBuilding& Building : M_Buildings)
	{
		Check(true, Building.Label + TEXT("_truck_spawned"), Building.Truck->GetName());
		MakeInvulnerable(Building.Truck.Get());
	}
	UGameplayStatics::SetGlobalTimeDilation(this, TestTimeDilation);
	EnterStage(ESellModeTestStage::WaitingForDeploys);
}

void USellModeTestSubsystem::TickWaitingForDeploys()
{
	using namespace SellModeTestPrivate;
	const float StageElapsed = GetStageElapsed();
	bool bAllDeployed = true;
	for (FSellModeTestBuilding& Building : M_Buildings)
	{
		Building.bIsDeployed = Building.bIsDeployed || TickDeployAndGetIsBuilding(Building, StageElapsed);
		bAllDeployed &= Building.bIsDeployed;
	}
	if (not bAllDeployed)
	{
		if (StageElapsed > DeployTimeoutSeconds)
		{
			FailAndFinish(TEXT("buildings_deployed"));
		}
		return;
	}
	for (const FSellModeTestBuilding& Building : M_Buildings)
	{
		Check(true, Building.Label + TEXT("_deployed"));
	}
	PickExpansionOptions();
}

bool USellModeTestSubsystem::TickDeployAndGetIsBuilding(FSellModeTestBuilding& Building, const float StageElapsed)
{
	ANomadicVehicle* Truck = Building.Truck.Get();
	if (not IsValid(Truck))
	{
		return false;
	}
	if (Truck->GetNomadicStatus() == ENomadStatus::Building)
	{
		return true;
	}
	if (not Building.bDeployOrdered && Truck->GetNomadicStatus() == ENomadStatus::Truck)
	{
		// The convert order of the command card, on the truck's own spot.
		const ECommandQueueError Error = Truck->CreateBuildingAtLocation(
			Truck->GetActorLocation(), FRotator(0.f, Building.DeployYaw, 0.f), true);
		Building.bDeployOrdered = Error == ECommandQueueError::NoError;
		return false;
	}
	if (Building.bDeployOrdered && StageElapsed > SellModeTestPrivate::FastForwardDelaySeconds)
	{
		// Skips the truck rotation, the truck montage and the deploy animation, which wait on rendering headless.
		return Truck->ShippingTest_ForceFinishConversionToBuilding();
	}
	return false;
}

// ---------------------------------------------------------------------------------------------------------------
// Expansions, pit and tank
// ---------------------------------------------------------------------------------------------------------------

void USellModeTestSubsystem::PickExpansionOptions()
{
	using namespace SellModeTestPrivate;
	for (FSellModeTestBuilding& Building : M_Buildings)
	{
		const ANomadicVehicle* Truck = Building.Truck.Get();
		const int32 SlotCount = IsValid(Truck) ? Truck->GetBuildingExpansions().Num() : 0;
		Building.SlotIndex = FirstSlotIndex;
		Building.bHasOption = SlotCount > FirstSlotIndex && PickPlaceableOption(*Truck, Building.Option);
		LogInfo(FString::Printf(TEXT("%s slots=%d picked=%s rules=%s"), *Building.Label, SlotCount,
		                        Building.bHasOption ? *UEnum::GetValueAsString(Building.Option.ExpansionType) : TEXT("none"),
		                        *Global_GetBxpConstructionTypeEnumAsString(
			                        Building.Option.BxpConstructionRules.ConstructionType)));
	}
	const bool bSoldBuildingHasOption = M_Buildings[SoldBuildingIndex].bHasOption;
	Check(bSoldBuildingHasOption, TEXT("building_offers_a_placeable_expansion"),
	      UEnum::GetValueAsString(SoldBuildingSubtype));
	if (not bSoldBuildingHasOption)
	{
		Finish();
		return;
	}
	if (not M_Buildings[HqIndex].bHasOption)
	{
		LogInfo(TEXT("SKIP hq_expansion reason=the HQ offers no origin or socket expansion"));
	}
	StartPlacingNextBxp(0);
}

bool USellModeTestSubsystem::PickPlaceableOption(const ANomadicVehicle& Truck, FBxpOptionData& OutOption)
{
	using namespace SellModeTestPrivate;
	const TArray<FBxpOptionData> Options = Truck.GetUnlockedBuildingExpansionTypes();
	// Origin first: it needs no free socket. Free placement expansions are left out (they need a picked spot).
	const FBxpOptionData* OriginOption = Options.FindByPredicate([](const FBxpOptionData& Option)
	{
		return Option.BxpConstructionRules.ConstructionType == EBxpConstructionType::AtBuildingOrigin;
	});
	if (OriginOption != nullptr)
	{
		OutOption = *OriginOption;
		return true;
	}
	const FBxpOptionData* SocketOption = Options.FindByPredicate([](const FBxpOptionData& Option)
	{
		return Option.BxpConstructionRules.ConstructionType == EBxpConstructionType::Socket;
	});
	if (SocketOption == nullptr || Truck.GetFreeSocketList(FirstSlotIndex).IsEmpty())
	{
		return false;
	}
	OutOption = *SocketOption;
	return true;
}

void USellModeTestSubsystem::StartPlacingNextBxp(const int32 FromBuildingIndex)
{
	int32 NextIndex = FromBuildingIndex;
	while (M_Buildings.IsValidIndex(NextIndex) && not M_Buildings[NextIndex].bHasOption)
	{
		++NextIndex;
	}
	if (not M_Buildings.IsValidIndex(NextIndex))
	{
		RequestFieldDefenseAndTank();
		EnterStage(ESellModeTestStage::WaitingForBuilt);
		return;
	}
	ACPPController* Controller = GetPlayerController();
	ANomadicVehicle* Truck = GetBuildingTruck(NextIndex);
	if (not IsValid(Controller) || not IsValid(Truck))
	{
		FailAndFinish(TEXT("controller_and_building_valid_for_option_click"));
		return;
	}
	M_PlacingBuildingIndex = NextIndex;
	TScriptInterface<IBuildingExpansionOwner> Owner;
	Owner.SetObject(Truck);
	Owner.SetInterface(static_cast<IBuildingExpansionOwner*>(Truck));
	const FSellModeTestBuilding& Building = M_Buildings[NextIndex];
	// What the option button does when the player clicks it for this slot.
	Controller->ExpandBuildingWithBxpAndStartPreview(Building.Option, Owner, Building.SlotIndex, false);
	EnterStage(ESellModeTestStage::WaitingForBxpLoaded);
}

void USellModeTestSubsystem::TickWaitingForBxpLoaded()
{
	using namespace SellModeTestPrivate;
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller) || not Controller->MapTest_GetIsBxpWaitingForPlacement())
	{
		if (GetStageElapsed() > BxpLoadTimeoutSeconds)
		{
			OnBxpPlacementFailed(TEXT("bxp_loaded_for_placement"));
		}
		return;
	}
	FSellModeTestBuilding& Building = M_Buildings[M_PlacingBuildingIndex];
	FVector ClickLocation;
	if (not GetPlacementClickLocation(Building, ClickLocation) || not IsValid(Controller->CPPConstructionPreviewRef))
	{
		OnBxpPlacementFailed(TEXT("found_placement_click_location"));
		return;
	}
	// The preview tick snaps to the socket or origin under the cursor; headless there is no cursor, so prime it.
	Controller->CPPConstructionPreviewRef->ShippingTest_PrimeBxpPlacementAtLocation(ClickLocation);
	if (not Controller->MapTest_PlaceLoadedBxpAtLocation(ClickLocation))
	{
		OnBxpPlacementFailed(TEXT("bxp_placed_by_click"));
		return;
	}
	const ANomadicVehicle* Truck = Building.Truck.Get();
	Building.Expansion = IsValid(Truck) ? Truck->GetBuildingExpansionAtIndex(Building.SlotIndex) : nullptr;
	SellModeTestPrivate::MakeInvulnerable(Building.Expansion.Get());
	Check(Building.Expansion.IsValid(), Building.Label + TEXT("_bxp_placed_by_click"),
	      UEnum::GetValueAsString(Building.Option.ExpansionType));
	StartPlacingNextBxp(M_PlacingBuildingIndex + 1);
}

bool USellModeTestSubsystem::GetPlacementClickLocation(const FSellModeTestBuilding& Building,
                                                       FVector& OutLocation) const
{
	const ANomadicVehicle* Truck = Building.Truck.Get();
	const UStaticMeshComponent* AttachMesh = IsValid(Truck) ? Truck->GetAttachToMeshComponent() : nullptr;
	if (not IsValid(AttachMesh))
	{
		return false;
	}
	if (Building.Option.BxpConstructionRules.ConstructionType != EBxpConstructionType::Socket)
	{
		OutLocation = AttachMesh->GetComponentLocation();
		return true;
	}
	const TArray<UStaticMeshSocket*> FreeSockets = Truck->GetFreeSocketList(Building.SlotIndex);
	if (FreeSockets.IsEmpty() || FreeSockets[0] == nullptr)
	{
		return false;
	}
	OutLocation = AttachMesh->GetSocketLocation(FreeSockets[0]->SocketName);
	return true;
}

void USellModeTestSubsystem::OnBxpPlacementFailed(const FString& Description)
{
	FSellModeTestBuilding& Building = M_Buildings[M_PlacingBuildingIndex];
	Check(false, Building.Label + TEXT("_") + Description, UEnum::GetValueAsString(Building.Option.ExpansionType));
	if (M_PlacingBuildingIndex == SellModeTestPrivate::SoldBuildingIndex)
	{
		Finish();
		return;
	}
	// The HQ's expansion only serves the HQ expansion quote check; the rest of the test goes on without it.
	Building.bHasOption = false;
	StartPlacingNextBxp(M_PlacingBuildingIndex + 1);
}

void USellModeTestSubsystem::RequestFieldDefenseAndTank()
{
	RequestFieldDefense();
	RequestTank();
}

void USellModeTestSubsystem::RequestFieldDefense()
{
	using namespace SellModeTestPrivate;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (bM_FieldDefenseSkipped || not IsValid(Spawner))
	{
		bM_FieldDefenseSkipped = true;
		LogInfo(TEXT("SKIP field_defense reason=no free ground beside the base or no async spawner"));
		return;
	}
	bool bIsValidData = false;
	const FBxpData BxpData = FRTS_Statics::BP_GetPlayerBxpData(FieldDefenseType, this, bIsValidData);
	M_FieldDefensePaidCost = bIsValidData ? BxpData.Cost.ResourceCosts : TMap<ERTSResourceType, int32>();
	if (not GetHasPositiveAmount(M_FieldDefensePaidCost))
	{
		M_FieldDefensePaidCost.Reset();
		M_FieldDefensePaidCost.Add(ERTSResourceType::Resource_Radixite, FallbackFieldDefenseRadixite);
	}
	TWeakObjectPtr<USellModeTestSubsystem> WeakThis(this);
	// The spawn the HQ's training queue uses for a field defense whose turn has come.
	const bool bRequested = Spawner->AsyncSpawnFieldDefenseExpansion(
		FieldDefenseType, [WeakThis](ABuildingExpansion* SpawnedExpansion)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnFieldDefenseSpawned(SpawnedExpansion);
			}
			else if (IsValid(SpawnedExpansion))
			{
				SpawnedExpansion->Destroy();
			}
		});
	bM_FieldDefenseSkipped = not bRequested;
	if (not bRequested)
	{
		LogInfo(TEXT("SKIP field_defense reason=the Pak 40 pit spawn was not accepted"));
	}
}

void USellModeTestSubsystem::OnFieldDefenseSpawned(ABuildingExpansion* SpawnedExpansion)
{
	if (not IsValid(SpawnedExpansion))
	{
		bM_FieldDefenseSkipped = true;
		LogInfo(TEXT("SKIP field_defense reason=the Pak 40 pit failed to spawn"));
		return;
	}
	URTSComponent* RTSComponent = SpawnedExpansion->GetRTSComponent();
	if (IsValid(RTSComponent) && RTSComponent->GetOwningPlayer() != RTSPlayers::HumanPlayer)
	{
		RTSComponent->SetOwningPlayerRuntime(static_cast<uint8>(RTSPlayers::HumanPlayer));
	}
	// What the trainer does for a planned pit: build it at its spot, then finish it with the item's paid price.
	SpawnedExpansion->StartFieldDefenseConstruction(M_FieldDefenseLocation, FRotator::ZeroRotator);
	SpawnedExpansion->SetPaidFieldDefenseCost(M_FieldDefensePaidCost);
	SpawnedExpansion->FinishFieldDefenseConstruction();
	M_FieldDefense = SpawnedExpansion;
	SellModeTestPrivate::MakeInvulnerable(SpawnedExpansion);
	LogInfo(FString::Printf(TEXT("field_defense spawned=%s paid=[%s] status=%s"), *SpawnedExpansion->GetName(),
	                        *SellModeTestPrivate::ResourceMapText(M_FieldDefensePaidCost),
	                        *UEnum::GetValueAsString(SpawnedExpansion->GetStatus())));
}

void USellModeTestSubsystem::RequestTank()
{
	using namespace SellModeTestPrivate;
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not bM_HasTankSpot || not IsValid(Spawner))
	{
		bM_HasTankSpot = false;
		LogInfo(TEXT("tank not spawned (no free ground); the unit check uses the camera pawn"));
		return;
	}
	TWeakObjectPtr<USellModeTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(TankSubtype)), M_TankLocation, this,
		TankSpawnId, [WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->M_Tank = Cast<APawn>(SpawnedActor);
			}
		},
		FRotator::ZeroRotator);
	bM_HasTankSpot = bRequested;
}

void USellModeTestSubsystem::TickWaitingForBuilt()
{
	using namespace SellModeTestPrivate;
	const bool bTankSettled = M_Tank.IsValid() || not bM_HasTankSpot || GetStageElapsed() > SpawnTimeoutSeconds;
	if (GetAreExpansionsBuilt() && GetIsFieldDefenseSettled() && bTankSettled)
	{
		Check(true, TEXT("expansions_built"));
		ProceedToRuleChecks();
		return;
	}
	if (GetStageElapsed() > BuildTimeoutSeconds)
	{
		CheckBuiltStateAfterTimeout();
	}
}

bool USellModeTestSubsystem::GetAreExpansionsBuilt() const
{
	for (const FSellModeTestBuilding& Building : M_Buildings)
	{
		const ABuildingExpansion* Expansion = Building.Expansion.Get();
		const bool bIsBuilt = IsValid(Expansion)
			&& Expansion->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built;
		if (Building.bHasOption && not bIsBuilt)
		{
			return false;
		}
	}
	return true;
}

bool USellModeTestSubsystem::GetIsFieldDefenseSettled() const
{
	if (bM_FieldDefenseSkipped)
	{
		return true;
	}
	const ABuildingExpansion* FieldDefense = M_FieldDefense.Get();
	return IsValid(FieldDefense) && FieldDefense->GetStatus() == EBuildingExpansionStatus::BXS_Built;
}

void USellModeTestSubsystem::CheckBuiltStateAfterTimeout()
{
	using namespace SellModeTestPrivate;
	for (FSellModeTestBuilding& Building : M_Buildings)
	{
		const ABuildingExpansion* Expansion = Building.Expansion.Get();
		const bool bIsBuilt = IsValid(Expansion)
			&& Expansion->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built;
		Check(not Building.bHasOption || bIsBuilt, Building.Label + TEXT("_bxp_built"),
		      IsValid(Expansion) ? UEnum::GetValueAsString(Expansion->GetBuildingExpansionStatus()) : FString(TEXT("gone")));
	}
	if (not GetIsFieldDefenseSettled())
	{
		const ABuildingExpansion* FieldDefense = M_FieldDefense.Get();
		Check(false, TEXT("field_defense_built"),
		      IsValid(FieldDefense) ? UEnum::GetValueAsString(FieldDefense->GetStatus()) : FString(TEXT("not spawned")));
		bM_FieldDefenseSkipped = true;
	}
	const ABuildingExpansion* SoldExpansion = M_Buildings[SoldBuildingIndex].Expansion.Get();
	if (not IsValid(SoldExpansion) || SoldExpansion->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_Built)
	{
		Finish();
		return;
	}
	ProceedToRuleChecks();
}

void USellModeTestSubsystem::ProceedToRuleChecks()
{
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	RunRuleChecks();
	EnterSellModeForShots();
}

// ---------------------------------------------------------------------------------------------------------------
// Rule checks
// ---------------------------------------------------------------------------------------------------------------

void USellModeTestSubsystem::RunRuleChecks()
{
	CheckHeadquartersQuotes();
	CheckUnitsAreNoTargets();
	CheckBuildingQuote();
	CheckBuildingExpansionQuote();
	CheckFieldDefenseQuote();
}

void USellModeTestSubsystem::CheckHeadquartersQuotes()
{
	using namespace SellModeTestPrivate;
	ANomadicVehicle* Hq = GetBuildingTruck(HqIndex);
	if (not IsValid(Hq))
	{
		Check(false, TEXT("hq_valid_for_rule_checks"));
		return;
	}
	Check(RTSSellRules::ResolveSellTarget(Hq) == Hq, TEXT("hq_resolves_to_itself"));
	const FRTSSellQuote HqQuote = RTSSellRules::MakeQuote(Hq);
	Check(HqQuote.Refusal == ERTSSellRefusal::Headquarters && not HqQuote.GetIsSellable()
	      && HqQuote.GetIsPlayerStructure(), TEXT("hq_quote_refused_as_headquarters"), QuoteText(HqQuote));
	ABuildingExpansion* HqExpansion = M_Buildings[HqIndex].Expansion.Get();
	if (not IsValid(HqExpansion))
	{
		LogInfo(TEXT("SKIP hq_expansion_quote reason=no expansion stands on the HQ"));
		return;
	}
	Check(RTSSellRules::ResolveSellTarget(HqExpansion) == HqExpansion, TEXT("hq_expansion_resolves_to_itself"));
	const FRTSSellQuote ExpansionQuote = RTSSellRules::MakeQuote(HqExpansion);
	// The HQ itself is refused, its expansions are not: selling one frees its socket for another expansion.
	const bool bExpansionBuilt = HqExpansion->GetStatus() == EBuildingExpansionStatus::BXS_Built;
	Check(ExpansionQuote.Kind == ERTSSellTargetKind::BuildingExpansion
	      && ExpansionQuote.GetIsSellable() == bExpansionBuilt && ExpansionQuote.GetNeedsConfirm(),
	      TEXT("hq_expansion_quote_sellable_when_built"), QuoteText(ExpansionQuote));
}

void USellModeTestSubsystem::CheckUnitsAreNoTargets()
{
	TArray<APawn*> Units;
	if (APawn* Tank = M_Tank.Get())
	{
		Units.Add(Tank);
	}
	else
	{
		LogInfo(TEXT("tank did not spawn; the unit check uses the camera pawn only"));
	}
	const ACPPController* Controller = GetPlayerController();
	APawn* CameraPawn = IsValid(Controller) ? Controller->GetPawn() : nullptr;
	if (IsValid(CameraPawn) && not CameraPawn->IsA<ANomadicVehicle>())
	{
		Units.Add(CameraPawn);
	}
	Check(not Units.IsEmpty(), TEXT("found_unit_pawn_for_target_check"));
	for (APawn* Unit : Units)
	{
		const FRTSSellQuote Quote = RTSSellRules::MakeQuote(Unit);
		Check(RTSSellRules::ResolveSellTarget(Unit) == nullptr && not Quote.GetIsPlayerStructure(),
		      TEXT("unit_is_no_sell_target"), Unit->GetName());
	}
}

void USellModeTestSubsystem::CheckBuildingQuote()
{
	using namespace SellModeTestPrivate;
	ANomadicVehicle* Building = GetBuildingTruck(SoldBuildingIndex);
	if (not IsValid(Building))
	{
		Check(false, TEXT("building_valid_for_rule_checks"));
		return;
	}
	int32 BuiltCount = 0;
	const TMap<ERTSResourceType, int32> Price = GetExpectedBuildingPrice(*Building, BuiltCount);
	const TMap<ERTSResourceType, int32> ExpectedRefund = ScaleToRefund(Price);
	const FRTSSellQuote Quote = RTSSellRules::MakeQuote(Building);
	const FString QuoteDetails = QuoteText(Quote);
	Check(RTSSellRules::ResolveSellTarget(Building) == Building, TEXT("building_resolves_to_itself"));
	Check(Quote.GetIsSellable() && Quote.Kind == ERTSSellTargetKind::NomadicBuilding,
	      TEXT("building_quote_sellable_as_nomadic_building"), QuoteDetails);
	Check(Quote.GetNeedsConfirm(), TEXT("building_quote_needs_confirm"));
	Check(Quote.IncludedExpansionCount >= 1 && Quote.IncludedExpansionCount == BuiltCount,
	      TEXT("building_quote_includes_built_expansions"),
	      FString::Printf(TEXT("included=%d built=%d"), Quote.IncludedExpansionCount, BuiltCount));
	Check(GetAreResourceMapsEqual(Quote.Refund, ExpectedRefund),
	      TEXT("building_refund_is_75_percent_of_truck_and_expansions"),
	      FString::Printf(TEXT("quote=[%s] expected=[%s] price=[%s]"), *ResourceMapText(Quote.Refund),
	                      *ResourceMapText(ExpectedRefund), *ResourceMapText(Price)));
	Check(Quote.RefundLostToFullStorage.IsEmpty(), TEXT("building_refund_fits_in_storage"),
	      ResourceMapText(Quote.RefundLostToFullStorage));
	Check(GetHasPositiveAmount(RTSSellRules::GetGrantedResources(Quote)), TEXT("building_sale_grants_resources"),
	      ResourceMapText(RTSSellRules::GetGrantedResources(Quote)));
}

void USellModeTestSubsystem::CheckBuildingExpansionQuote()
{
	using namespace SellModeTestPrivate;
	ABuildingExpansion* Expansion = M_Buildings[SoldBuildingIndex].Expansion.Get();
	if (not IsValid(Expansion))
	{
		Check(false, TEXT("building_expansion_valid_for_rule_checks"));
		return;
	}
	const TMap<ERTSResourceType, int32> ExpectedRefund = ScaleToRefund(GetExpectedExpansionPrice(*Expansion));
	const FRTSSellQuote Quote = RTSSellRules::MakeQuote(Expansion);
	Check(RTSSellRules::ResolveSellTarget(Expansion) == Expansion, TEXT("building_expansion_resolves_to_itself"));
	Check(Quote.GetIsSellable() && Quote.Kind == ERTSSellTargetKind::BuildingExpansion && Quote.GetNeedsConfirm(),
	      TEXT("building_expansion_quote_sellable_with_confirm"), QuoteText(Quote));
	Check(GetAreResourceMapsEqual(Quote.Refund, ExpectedRefund), TEXT("building_expansion_refund_is_75_percent"),
	      FString::Printf(TEXT("quote=[%s] expected=[%s]"), *ResourceMapText(Quote.Refund),
	                      *ResourceMapText(ExpectedRefund)));
}

void USellModeTestSubsystem::CheckFieldDefenseQuote()
{
	using namespace SellModeTestPrivate;
	ABuildingExpansion* FieldDefense = M_FieldDefense.Get();
	if (bM_FieldDefenseSkipped || not IsValid(FieldDefense))
	{
		LogInfo(TEXT("SKIP field_defense_quote reason=no standalone pit was built"));
		return;
	}
	const TMap<ERTSResourceType, int32> ExpectedRefund = ScaleToRefund(M_FieldDefensePaidCost);
	const FRTSSellQuote Quote = RTSSellRules::MakeQuote(FieldDefense);
	LogInfo(FString::Printf(TEXT("field_defense alive=%d owner=%d status=%s"), FieldDefense->IsUnitAlive() ? 1 : 0,
	                        FRTSPlayers::GetOwningPlayerOfActor(FieldDefense),
	                        *UEnum::GetValueAsString(FieldDefense->GetStatus())));
	Check(RTSSellRules::ResolveSellTarget(FieldDefense) == FieldDefense, TEXT("field_defense_resolves_to_itself"));
	Check(Quote.GetIsSellable() && Quote.Kind == ERTSSellTargetKind::FieldDefense && not Quote.GetNeedsConfirm(),
	      TEXT("field_defense_quote_sellable_without_confirm"), QuoteText(Quote));
	Check(GetAreResourceMapsEqual(Quote.Refund, ExpectedRefund), TEXT("field_defense_refund_is_75_percent_of_paid"),
	      FString::Printf(TEXT("quote=[%s] expected=[%s]"), *ResourceMapText(Quote.Refund),
	                      *ResourceMapText(ExpectedRefund)));
}

TMap<ERTSResourceType, int32> USellModeTestSubsystem::GetExpectedBuildingPrice(const ANomadicVehicle& Building,
                                                                               int32& OutBuiltCount) const
{
	using namespace SellModeTestPrivate;
	TMap<ERTSResourceType, int32> Price;
	bool bIsValidData = false;
	const FNomadicData NomadicData = FRTS_Statics::BP_GetNomadicDataOfPlayer(
		RTSPlayers::HumanPlayer, M_Buildings[SoldBuildingIndex].Subtype, this, bIsValidData);
	if (bIsValidData)
	{
		AddCosts(Price, NomadicData.Cost.ResourceCosts);
	}
	else
	{
		LogInfo(TEXT("no player nomadic data for the sold building; its price counts as zero"));
	}
	for (const FBuildingExpansionItem& Item : Building.GetBuildingExpansions())
	{
		if (not IsValid(Item.Expansion) || Item.ExpansionStatus != EBuildingExpansionStatus::BXS_Built)
		{
			continue;
		}
		AddCosts(Price, GetExpectedExpansionPrice(*Item.Expansion));
		++OutBuiltCount;
	}
	return Price;
}

TMap<ERTSResourceType, int32> USellModeTestSubsystem::GetExpectedExpansionPrice(
	const ABuildingExpansion& Expansion) const
{
	if (Expansion.GetPaidFieldDefenseCost().Num() > 0)
	{
		return Expansion.GetPaidFieldDefenseCost();
	}
	bool bIsValidData = false;
	const FBxpData BxpData = FRTS_Statics::BP_GetPlayerBxpData(Expansion.GetBuildingExpansionType(), this,
	                                                            bIsValidData);
	return bIsValidData ? BxpData.Cost.ResourceCosts : TMap<ERTSResourceType, int32>();
}

// ---------------------------------------------------------------------------------------------------------------
// Hover screenshots
// ---------------------------------------------------------------------------------------------------------------

void USellModeTestSubsystem::EnterSellModeForShots()
{
	ACPPController* Controller = GetPlayerController();
	const USellModeComponent* SellMode = GetSellModeComponent();
	const ANomadicVehicle* Building = GetBuildingTruck(SellModeTestPrivate::SoldBuildingIndex);
	if (not IsValid(Controller) || not IsValid(SellMode) || not IsValid(Building))
	{
		FailAndFinish(TEXT("controller_sell_mode_and_building_valid_for_shots"));
		return;
	}
	SetSyntheticCursorMovesEnabled(false);
	// What the minimap's sell button does on a click.
	Controller->ToggleSellMode();
	Check(SellMode->GetIsSellModeActive() && Controller->GetIsSellModeActive(), TEXT("sell_button_toggle_enters_sell_mode"));
	FocusCamera(Building->GetActorLocation());
	EnterStage(ESellModeTestStage::ShotSellButton);
}

void USellModeTestSubsystem::TickShotSellButton()
{
	using namespace SellModeTestPrivate;
	if (GetStageElapsed() < HoverSettleSeconds)
	{
		return;
	}
	if (M_StageStep == 0)
	{
		const USellModeComponent* SellMode = GetSellModeComponent();
		Check(IsValid(SellMode) && SellMode->GetIsSellModeActive(), TEXT("sell_mode_still_on_for_button_shot"));
		CheckSellButtonShown();
		TakeShot(TEXT("d_sell_button_latched"));
		AdvanceStep();
		return;
	}
	if (GetStepElapsed() < AfterShotSeconds)
	{
		return;
	}
	EnterStage(ESellModeTestStage::ShotSellableHover);
}

void USellModeTestSubsystem::TickShotSellableHover()
{
	using namespace SellModeTestPrivate;
	if (not TickHoverAndShoot(GetBuildingTruck(SoldBuildingIndex), TEXT("a_hover_sellable_building"), true))
	{
		return;
	}
	const ANomadicVehicle* Hq = GetBuildingTruck(HqIndex);
	if (IsValid(Hq))
	{
		FocusCamera(Hq->GetActorLocation());
	}
	EnterStage(ESellModeTestStage::ShotHeadquartersHover);
}

void USellModeTestSubsystem::TickShotHeadquartersHover()
{
	using namespace SellModeTestPrivate;
	if (not TickHoverAndShoot(GetBuildingTruck(HqIndex), TEXT("b_hover_refused_hq"), false))
	{
		return;
	}
	const ANomadicVehicle* Building = GetBuildingTruck(SoldBuildingIndex);
	if (IsValid(Building))
	{
		// The confirm shot shows the outlined building behind the dimmed screen.
		FocusCamera(Building->GetActorLocation());
	}
	EnterStage(ESellModeTestStage::ConfirmDialog);
}

bool USellModeTestSubsystem::TickHoverAndShoot(AActor* Target, const FString& ShotName, const bool bExpectOutline)
{
	using namespace SellModeTestPrivate;
	if (not IsValid(Target))
	{
		Check(false, ShotName + TEXT("_target_valid"));
		return true;
	}
	FVector BoundsOrigin;
	FVector BoundsExtent;
	Target->GetActorBounds(true, BoundsOrigin, BoundsExtent);
	// Every tick: the controller's own tick traces under this cursor and feeds the hit to the sell mode.
	const bool bCursorOnScreen = MoveViewportCursorTo(BoundsOrigin);
	if (M_StageStep > 0)
	{
		return GetStepElapsed() >= AfterShotSeconds;
	}
	const bool bOutlined = GetIsActorGroupOutlined(*Target);
	const bool bHoverLanded = bOutlined == bExpectOutline && GetIsCursorTooltipShown();
	const float Elapsed = GetStageElapsed();
	if (Elapsed < HoverSettleSeconds || (not bHoverLanded && Elapsed < HoverTimeoutSeconds))
	{
		return false;
	}
	FIntPoint ViewportCursor = FIntPoint::ZeroValue;
	if (FSceneViewport* SceneViewport = GetGameSceneViewport())
	{
		SceneViewport->GetMousePos(ViewportCursor);
	}
	const FString CursorDetails = FString::Printf(TEXT("viewport_cursor=%s"), *ViewportCursor.ToString());
	Check(bCursorOnScreen, ShotName + TEXT("_cursor_on_structure"), CursorDetails);
	Check(bOutlined == bExpectOutline,
	      ShotName + (bExpectOutline ? TEXT("_hover_outlines_structure") : TEXT("_hover_leaves_structure_dark")),
	      CursorDetails);
	Check(GetIsCursorTooltipShown(), ShotName + TEXT("_cursor_plate_shown"));
	TakeShot(ShotName);
	AdvanceStep();
	return false;
}

void USellModeTestSubsystem::FocusCamera(const FVector& FocusLocation) const
{
	const ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller))
	{
		return;
	}
	// The camera is held still every tick; it only moves while it is free.
	Controller->SetCameraMovementDisabled(false);
	Controller->FocusCameraOnLocation(FocusLocation);
	Controller->SetCameraMovementDisabled(true);
}

void USellModeTestSubsystem::HoldCameraStill() const
{
	if (M_Stage == ESellModeTestStage::WaitingForStart || M_Stage == ESellModeTestStage::Finished)
	{
		return;
	}
	// Edge scrolling reads the machine's cursor even offscreen and would move the camera off the structures.
	// Held every tick because starting the game turns camera movement back on.
	const ACPPController* Controller = GetPlayerController();
	if (IsValid(Controller))
	{
		Controller->SetCameraMovementDisabled(true);
	}
}

bool USellModeTestSubsystem::MoveViewportCursorTo(const FVector& WorldLocation)
{
	const ACPPController* Controller = GetPlayerController();
	FSceneViewport* SceneViewport = SellModeTestPrivate::GetGameSceneViewport();
	const TSharedPtr<SViewport> ViewportWidget = GEngine != nullptr && IsValid(GEngine->GameViewport)
		                                             ? GEngine->GameViewport->GetGameViewportWidget()
		                                             : nullptr;
	// A viewport that holds the mouse (a visible window) would put the machine's cursor back; never touch it then.
	if (not IsValid(Controller) || SceneViewport == nullptr || not ViewportWidget.IsValid()
		|| ViewportWidget->HasMouseCapture() || not FSlateApplication::IsInitialized())
	{
		return false;
	}
	FVector2D ViewportPosition;
	if (not Controller->ProjectWorldLocationToScreen(WorldLocation, ViewportPosition, false))
	{
		return false;
	}
	// The event goes straight to the game's viewport, which keeps its own cursor; the machine's cursor stays put.
	const FGeometry& ViewportGeometry = SceneViewport->GetCachedGeometry();
	M_CursorAbsolutePosition = FVector2D(ViewportGeometry.LocalToAbsolute(ViewportPosition / ViewportGeometry.Scale));
	const FPointerEvent MouseMove(
		FSlateApplication::Get().GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex,
		M_CursorAbsolutePosition, M_CursorAbsolutePosition, TSet<FKey>(), EKeys::Invalid, 0, FModifierKeysState());
	(void)SceneViewport->OnMouseMove(ViewportGeometry, MouseMove);
	return true;
}

void USellModeTestSubsystem::SetSyntheticCursorMovesEnabled(const bool bEnabled)
{
	IConsoleVariable* SyntheticMoves = IConsoleManager::Get().FindConsoleVariable(
		SellModeTestPrivate::SyntheticCursorMovesCVar);
	if (SyntheticMoves != nullptr)
	{
		SyntheticMoves->Set(bEnabled);
	}
}

void USellModeTestSubsystem::CheckSellButtonShown()
{
	TArray<UUserWidget*> Buttons;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Buttons, UW_GlassIconButton::StaticClass(), false);
	UUserWidget* const* SellButton = Buttons.FindByPredicate([](const UUserWidget* Button)
	{
		return IsValid(Button) && Button->GetFName() == SellModeTestPrivate::SellButtonName;
	});
	const FSceneViewport* SceneViewport = SellModeTestPrivate::GetGameSceneViewport();
	if (SellButton == nullptr || SceneViewport == nullptr)
	{
		Check(false, TEXT("sell_button_on_minimap_found"));
		return;
	}
	// In viewport pixels, so shot d can be cropped to the button.
	const FGeometry& ButtonGeometry = (*SellButton)->GetCachedGeometry();
	const FGeometry& ViewportGeometry = SceneViewport->GetCachedGeometry();
	const FVector2D TopLeft = FVector2D(ViewportGeometry.AbsoluteToLocal(
		ButtonGeometry.GetAbsolutePositionAtCoordinates(FVector2D::ZeroVector))) * ViewportGeometry.Scale;
	const FVector2D BottomRight = FVector2D(ViewportGeometry.AbsoluteToLocal(
		ButtonGeometry.GetAbsolutePositionAtCoordinates(FVector2D::UnitVector))) * ViewportGeometry.Scale;
	const FVector2D Size = BottomRight - TopLeft;
	UE_LOG(LogRTSSellModeTest, Display, TEXT("RTS_SELL_TEST SELL_BUTTON x=%.0f y=%.0f w=%.0f h=%.0f"), TopLeft.X,
	       TopLeft.Y, Size.X, Size.Y);
	Check((*SellButton)->IsVisible() && Size.X > 0.f && Size.Y > 0.f, TEXT("sell_button_on_minimap_shown"));
}

void USellModeTestSubsystem::TakeShot(const FString& ShotName) const
{
	const FString Directory = FPaths::ProjectSavedDir() / SellModeTestPrivate::ShotFolderName;
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString ShotPath = FPaths::ConvertRelativePathToFull(Directory / (ShotName + TEXT(".png")));
	// With the UI: the cursor plate, the dialog and the sell button are what the shots are for.
	FScreenshotRequest::RequestScreenshot(ShotPath, true, false);
	UE_LOG(LogRTSSellModeTest, Display, TEXT("RTS_SELL_TEST SHOT %s"), *ShotPath);
}

// ---------------------------------------------------------------------------------------------------------------
// Confirm and sales
// ---------------------------------------------------------------------------------------------------------------

void USellModeTestSubsystem::TickConfirmDialog()
{
	using namespace SellModeTestPrivate;
	USellModeComponent* SellMode = GetSellModeComponent();
	if (not IsValid(SellMode))
	{
		FailAndFinish(TEXT("sell_mode_component_valid_for_confirm"));
		return;
	}
	if (M_StageStep == 0)
	{
		ConfirmDialog_Click(*SellMode);
		return;
	}
	if (M_StageStep == 1)
	{
		if (GetStepElapsed() < DialogSettleSeconds)
		{
			return;
		}
		TakeShot(TEXT("c_confirm_dialog"));
		AdvanceStep();
		return;
	}
	if (M_StageStep == 2)
	{
		if (GetStepElapsed() < AfterShotSeconds)
		{
			return;
		}
		ConfirmDialog_Escape(*SellMode);
		return;
	}
	if (M_StageStep == 3)
	{
		ReopenConfirmForSale(*SellMode);
		return;
	}
	if (GetStepElapsed() < DialogInputGraceWaitSeconds)
	{
		return;
	}
	SellBuildingThroughConfirm(*SellMode);
}

void USellModeTestSubsystem::ReopenConfirmForSale(USellModeComponent& SellMode)
{
	ANomadicVehicle* Building = GetBuildingTruck(SellModeTestPrivate::SoldBuildingIndex);
	if (not IsValid(Building) || not SellMode.GetIsSellModeActive())
	{
		FailAndFinish(TEXT("sell_mode_on_and_building_valid_before_sale"));
		return;
	}
	(void)SellMode.TryHandlePrimaryClick(Building);
	// A press in the same moment is the second click of a double click: the dialog must ignore it.
	(void)PressConfirmDialogSell();
	Check(GetIsConfirmDialogOpen() && IsValid(Building) && not Building->GetIsBeingSold(),
	      TEXT("confirm_ignores_press_during_double_click_grace"));
	AdvanceStep();
}

void USellModeTestSubsystem::ConfirmDialog_Click(USellModeComponent& SellMode)
{
	ANomadicVehicle* Building = GetBuildingTruck(SellModeTestPrivate::SoldBuildingIndex);
	if (not IsValid(Building) || not SellMode.GetIsSellModeActive())
	{
		FailAndFinish(TEXT("sell_mode_on_and_building_valid_before_click"),
		              FString::Printf(TEXT("sell_mode=%d"), SellMode.GetIsSellModeActive() ? 1 : 0));
		return;
	}
	const bool bTaken = SellMode.TryHandlePrimaryClick(Building);
	Check(bTaken, TEXT("building_click_taken_by_sell_mode"));
	Check(IsValid(Building) && not Building->GetIsBeingSold(), TEXT("building_click_does_not_sell_before_confirm"));
	Check(GetIsConfirmDialogOpen(), TEXT("building_click_opens_confirm_dialog"));
	AdvanceStep();
}

void USellModeTestSubsystem::ConfirmDialog_Escape(USellModeComponent& SellMode)
{
	const bool bHandled = SellMode.TryHandleEscape();
	Check(bHandled, TEXT("escape_taken_by_sell_mode"));
	Check(not GetIsConfirmDialogOpen(), TEXT("escape_closes_confirm_dialog"));
	Check(SellMode.GetIsSellModeActive(), TEXT("escape_in_confirm_keeps_sell_mode_on"));
	Check(IsValid(GetBuildingTruck(SellModeTestPrivate::SoldBuildingIndex)), TEXT("escape_keeps_building"));
	AdvanceStep();
}

void USellModeTestSubsystem::SellBuildingThroughConfirm(USellModeComponent& SellMode)
{
	ANomadicVehicle* Building = GetBuildingTruck(SellModeTestPrivate::SoldBuildingIndex);
	if (not IsValid(Building) || not SellMode.GetIsSellModeActive())
	{
		FailAndFinish(TEXT("sell_mode_on_and_building_valid_before_sale"));
		return;
	}
	RecordBeforeSale(*Building);
	M_Sale.ExpectedStorageRemoved = GetStorageRemovedWithBuilding(*Building);
	const bool bPressed = PressConfirmDialogSell();
	Check(bPressed, TEXT("confirm_dialog_sell_pressed"));
	if (not bPressed)
	{
		// Still sells, so the refund checks below run; the failed check above reports the dialog.
		FRTSSellQuote PaidQuote;
		(void)RTSSellRules::ExecuteSale(Building, PaidQuote);
	}
	// Read in the same frame as the sale: income and enemies cannot move the numbers in between.
	RecordAfterSale();
	Check(SellMode.GetIsSellModeActive(), TEXT("confirmed_building_sale_keeps_sell_mode_on"));
	Check(not GetIsConfirmDialogOpen(), TEXT("confirm_dialog_closed_after_sale"));
	EnterStage(ESellModeTestStage::WaitingAfterBuildingSale);
}

bool USellModeTestSubsystem::PressConfirmDialogSell() const
{
	UW_SellConfirmDialog* Dialog = FindConfirmDialog();
	if (not IsValid(Dialog) || not Dialog->GetIsOpen())
	{
		return false;
	}
	// The dialog's Sell button handler: closes the plate, then answers the sell mode.
	UFunction* SellClicked = Dialog->FindFunction(SellModeTestPrivate::ConfirmSellFunctionName);
	if (SellClicked != nullptr)
	{
		Dialog->ProcessEvent(SellClicked, nullptr);
		return true;
	}
	return Dialog->OnConfirmed.ExecuteIfBound();
}

void USellModeTestSubsystem::TickWaitingAfterBuildingSale()
{
	using namespace SellModeTestPrivate;
	const float StageElapsed = GetStageElapsed();
	if (M_StageStep == 0 && StageElapsed >= SinkStartShotSeconds)
	{
		CheckSellSinkCopy(TEXT("building_sale_spawns_sinking_copy"), 0.f);
		TakeShot(TEXT("e_sale_sink_start"));
		AdvanceStep();
		return;
	}
	if (M_StageStep == 1 && StageElapsed >= AfterSaleSeconds)
	{
		CheckBuildingSaleResults();
		CheckSellSinkCopy(TEXT("building_sale_copy_sinks"), MinSinkDropAfterOneSecondCm);
		AdvanceStep();
		return;
	}
	if (M_StageStep == 2 && StageElapsed >= SinkMidShotSeconds)
	{
		TakeShot(TEXT("f_sale_sink_mid"));
		AdvanceStep();
		return;
	}
	if (M_StageStep == 3 && GetStepElapsed() >= AfterShotSeconds)
	{
		StartFieldDefenseSale();
	}
}

void USellModeTestSubsystem::CheckBuildingSaleResults()
{
	CheckSoldActorsGone(TEXT("building"));
	CheckSaleResourceDeltas(TEXT("building"));
	CheckSaleStorageDelta(TEXT("building"));
	const int32 NewErrors = GetNewErrorKindCount() - M_Sale.ErrorsBefore;
	Check(NewErrors == 0, TEXT("building_sale_logs_no_errors"), FString::Printf(TEXT("new_errors=%d"), NewErrors));
}

AActor* USellModeTestSubsystem::FindSellSinkCopy() const
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return nullptr;
	}
	for (TActorIterator<AActor> ActorIt(World); ActorIt; ++ActorIt)
	{
		const USceneComponent* const Root = ActorIt->GetRootComponent();
		if (IsValid(Root) && Root->GetFName() == FName(SellModeTestPrivate::SellSinkRootName))
		{
			return *ActorIt;
		}
	}
	return nullptr;
}

void USellModeTestSubsystem::CheckSellSinkCopy(const FString& CheckName, const float MinDropCm)
{
	const AActor* const SinkCopy = FindSellSinkCopy();
	if (not IsValid(SinkCopy))
	{
		Check(false, CheckName, TEXT("no sinking copy"));
		return;
	}
	TInlineComponentArray<UMeshComponent*> Meshes(SinkCopy);
	const float Drop = M_Sale.TargetLocation.Z - SinkCopy->GetActorLocation().Z;
	Check(Meshes.Num() > 0 && Drop >= MinDropCm, CheckName,
	      FString::Printf(TEXT("meshes=%d drop=%.0f"), Meshes.Num(), Drop));
}

void USellModeTestSubsystem::StartFieldDefenseSale()
{
	ABuildingExpansion* FieldDefense = M_FieldDefense.Get();
	USellModeComponent* SellMode = GetSellModeComponent();
	if (bM_FieldDefenseSkipped || not IsValid(FieldDefense) || not IsValid(SellMode))
	{
		LogInfo(TEXT("SKIP field_defense_sale reason=no standalone pit was built"));
		Finish();
		return;
	}
	// The building sale left the mode on; the player clicks the pit next without touching the button.
	Check(SellMode->GetIsSellModeActive(), TEXT("sell_mode_still_on_for_field_defense"));
	RecordBeforeSale(*FieldDefense);
	if (IsValid(FieldDefense->GetExtraStorageDropOff()))
	{
		M_Sale.ExpectedStorageRemoved = FieldDefense->GetExtraResourceStorage();
	}
	const bool bTaken = SellMode->TryHandlePrimaryClick(FieldDefense);
	RecordAfterSale();
	Check(bTaken, TEXT("field_defense_click_taken_by_sell_mode"));
	Check(not GetIsConfirmDialogOpen(), TEXT("field_defense_sold_without_confirm"));
	Check(not IsValid(FieldDefense), TEXT("field_defense_sold_at_once"));
	Check(SellMode->GetIsSellModeActive(), TEXT("field_defense_sale_keeps_sell_mode_on"));
	EnterStage(ESellModeTestStage::WaitingAfterFieldDefenseSale);
}

void USellModeTestSubsystem::TickWaitingAfterFieldDefenseSale()
{
	if (GetStageElapsed() < SellModeTestPrivate::AfterSaleSeconds)
	{
		return;
	}
	CheckSoldActorsGone(TEXT("field_defense"));
	CheckSaleResourceDeltas(TEXT("field_defense"));
	CheckSaleStorageDelta(TEXT("field_defense"));
	const int32 NewErrors = GetNewErrorKindCount() - M_Sale.ErrorsBefore;
	Check(NewErrors == 0, TEXT("field_defense_sale_logs_no_errors"), FString::Printf(TEXT("new_errors=%d"), NewErrors));
	StartPaidTrench();
}

void USellModeTestSubsystem::StartPaidTrench()
{
	using namespace SellModeTestPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World) || bM_FieldDefenseSkipped)
	{
		LogInfo(TEXT("SKIP paid_trench reason=no free spot where the pit stood"));
		Finish();
		return;
	}
	// Away from the base, from where the pit stood.
	const FVector2D Away = FVector2D(M_FieldDefenseLocation - M_Anchor).GetSafeNormal();
	const float TrenchYaw = Away.IsNearlyZero() ? 0.f : FMath::RadiansToDegrees(FMath::Atan2(Away.Y, Away.X));
	TArray<FFieldTrenchPiecePlacement> Pieces;
	FFieldTrenchOpenPort OpenPort;
	OpenPort.Location = FVector2D(M_FieldDefenseLocation);
	// The start cap joins a port facing back out of the trench.
	OpenPort.Yaw = FRotator::NormalizeAxis(TrenchYaw + 180.f);
	FFieldTrenchOpenPort UnusedExit;
	FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), UnusedExit);
	OpenPort.Yaw = TrenchYaw;
	for (const EFieldTrenchPiece Straight : PaidTrenchStraights)
	{
		FieldTrenchLayout::PlacePieceOnPort(Straight, 0, OpenPort, Pieces.AddDefaulted_GetRef(), OpenPort);
	}
	FieldTrenchLayout::PlacePieceOnPort(EFieldTrenchPiece::End, 0, OpenPort, Pieces.AddDefaulted_GetRef(), UnusedExit);
	for (FFieldTrenchPiecePlacement& Piece : Pieces)
	{
		Piece.Location.Z = M_FieldDefenseLocation.Z;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARTSFieldTrench* Trench = World->SpawnActor<ARTSFieldTrench>(
		ARTSFieldTrench::StaticClass(), FTransform(M_FieldDefenseLocation), SpawnParameters);
	if (not IsValid(Trench))
	{
		FailAndFinish(TEXT("paid_trench_spawned"));
		return;
	}
	M_PaidTrench = Trench;
	M_Sale = FSellModeTestSaleRecord();
	M_Sale.ErrorsBefore = GetNewErrorKindCount();
	M_TrenchRadixiteBeforeDig = ReadRadixite();
	Trench->SetDigSecondsPerMetre(TrenchDigSecondsPerMetre);
	Trench->StartConstruction(Pieces, RTSPlayers::HumanPlayer,
	                          TMap<ERTSResourceType, int32>{{ERTSResourceType::Resource_Radixite, TrenchRadixitePerPiece}});
	LogInfo(FString::Printf(TEXT("paid_trench at=%s yaw=%.0f pieces=%d radixite_before=%d"),
	                        *M_FieldDefenseLocation.ToCompactString(), TrenchYaw, Pieces.Num(), M_TrenchRadixiteBeforeDig));
	EnterStage(ESellModeTestStage::DiggingPaidTrench);
}

void USellModeTestSubsystem::TickDiggingPaidTrench()
{
	using namespace SellModeTestPrivate;
	ARTSFieldTrench* Trench = M_PaidTrench.Get();
	if (not IsValid(Trench))
	{
		FailAndFinish(TEXT("paid_trench_alive_while_dug"));
		return;
	}
	const bool bDug = not Trench->GetHasUnbuiltPieces() && Trench->GetBuiltPieceCount() == Trench->GetPieceCount();
	if (not bDug)
	{
		if (GetStageElapsed() > TrenchDigTimeoutSeconds)
		{
			FailAndFinish(TEXT("paid_trench_dug"), FString::Printf(TEXT("built=%d of %d"),
			                                                      Trench->GetBuiltPieceCount(), Trench->GetPieceCount()));
		}
		return;
	}
	M_TrenchPaidRadixite = M_TrenchRadixiteBeforeDig - ReadRadixite();
	const int32 ExpectedPaid = TrenchRadixitePerPiece * Trench->GetPieceCount();
	Check(M_TrenchPaidRadixite == ExpectedPaid, TEXT("paid_trench_charged_every_piece"),
	      FString::Printf(TEXT("paid=%d expected=%d"), M_TrenchPaidRadixite, ExpectedPaid));
	const UPrimitiveComponent* Hovered = Trench->GetPieces().IsValidIndex(TrenchHoveredPieceIndex)
		                                     ? Trench->GetPieces()[TrenchHoveredPieceIndex].Component.Get()
		                                     : nullptr;
	if (not IsValid(Hovered))
	{
		FailAndFinish(TEXT("paid_trench_has_a_middle_piece"));
		return;
	}
	FocusCamera(Hovered->Bounds.Origin);
	EnterStage(ESellModeTestStage::ShotTrenchPieceHover);
}

void USellModeTestSubsystem::TickShotTrenchPieceHover()
{
	using namespace SellModeTestPrivate;
	ARTSFieldTrench* Trench = M_PaidTrench.Get();
	UPrimitiveComponent* Piece = IsValid(Trench) && Trench->GetPieces().IsValidIndex(TrenchHoveredPieceIndex)
		                             ? Trench->GetPieces()[TrenchHoveredPieceIndex].Component.Get()
		                             : nullptr;
	if (not IsValid(Piece))
	{
		FailAndFinish(TEXT("paid_trench_hovered_piece_valid"));
		return;
	}
	// Every tick: the controller's own tick traces under this cursor and feeds the hit to the sell mode.
	const bool bCursorOnScreen = MoveViewportCursorTo(Piece->Bounds.Origin);
	if (M_StageStep > 0)
	{
		if (GetStepElapsed() >= AfterShotSeconds)
		{
			SellTrenchPieceByClick(*Trench, TrenchHoveredPieceIndex, TEXT("trench_hovered_piece"));
			EnterStage(ESellModeTestStage::SellingTrenchRest);
		}
		return;
	}
	FFieldTrenchPieceSale Plan;
	FString OutlineDetails;
	const bool bPlanned = Trench->PlanPieceSale(TrenchHoveredPieceIndex, Plan);
	const bool bOutlineExact = bPlanned && GetIsTrenchOutlineExact(*Trench, Plan, OutlineDetails);
	const float Elapsed = GetStageElapsed();
	if (Elapsed < HoverSettleSeconds || (not (bOutlineExact && GetIsCursorTooltipShown()) && Elapsed < HoverTimeoutSeconds))
	{
		return;
	}
	Check(bCursorOnScreen, TEXT("trench_hover_cursor_on_piece"));
	Check(bOutlineExact, TEXT("trench_hover_outlines_only_the_pieces_that_go"),
	      FString::Printf(TEXT("planned=%d removed=%d %s"), bPlanned ? 1 : 0, Plan.GetRemovedPieceCount(), *OutlineDetails));
	Check(GetIsCursorTooltipShown(), TEXT("trench_hover_cursor_plate_shown"));
	TakeShot(TEXT("trench_piece_hover"));
	AdvanceStep();
}

void USellModeTestSubsystem::TickSellingTrenchRest()
{
	using namespace SellModeTestPrivate;
	if (GetStepElapsed() < AfterShotSeconds)
	{
		return;
	}
	ARTSFieldTrench* Trench = M_PaidTrench.Get();
	if (IsValid(Trench) && not Trench->IsActorBeingDestroyed())
	{
		if (M_TrenchSaleCount >= MaxTrenchSales || Trench->GetPieces().IsEmpty())
		{
			FailAndFinish(TEXT("paid_trench_sold_off_piece_by_piece"),
			              FString::Printf(TEXT("sales=%d pieces=%d"), M_TrenchSaleCount, Trench->GetPieceCount()));
			return;
		}
		SellTrenchPieceByClick(*Trench, 0, FString::Printf(TEXT("trench_rest_%d"), M_TrenchSaleCount));
		AdvanceStep();
		return;
	}
	const int32 MaxRefund = FMath::FloorToInt32(M_TrenchPaidRadixite * RTSSellRules::RefundFraction);
	const FString Totals = FString::Printf(TEXT("paid=%d refunded=%d max=%d sales=%d"), M_TrenchPaidRadixite,
	                                       M_TrenchRefundedRadixite, MaxRefund, M_TrenchSaleCount);
	Check(M_TrenchRefundedRadixite > 0, TEXT("paid_trench_sales_refund_something"), Totals);
	Check(M_TrenchRefundedRadixite <= MaxRefund, TEXT("paid_trench_refunds_at_most_the_share_paid"), Totals);
	const int32 NewErrors = GetNewErrorKindCount() - M_Sale.ErrorsBefore;
	Check(NewErrors == 0, TEXT("trench_sales_log_no_errors"), FString::Printf(TEXT("new_errors=%d"), NewErrors));
	Finish();
}

bool USellModeTestSubsystem::SellTrenchPieceByClick(ARTSFieldTrench& Trench, const int32 PieceIndex, const FString& Label)
{
	using namespace SellModeTestPrivate;
	USellModeComponent* SellMode = GetSellModeComponent();
	UPrimitiveComponent* Piece = Trench.GetPieces().IsValidIndex(PieceIndex)
		                             ? Trench.GetPieces()[PieceIndex].Component.Get()
		                             : nullptr;
	FFieldTrenchPieceSale Plan;
	if (not IsValid(SellMode) || not IsValid(Piece) || not Trench.PlanPieceSale(PieceIndex, Plan))
	{
		Check(false, Label + TEXT("_can_be_sold"));
		return false;
	}
	const FRTSSellQuote Quote = RTSSellRules::MakeQuote(&Trench, Piece);
	const int32 PiecesBefore = Trench.GetPieceCount();
	const int32 RadixiteBefore = ReadRadixite();
	const bool bTaken = SellMode->TryHandlePrimaryClick(&Trench, Piece);
	const int32 Refunded = ReadRadixite() - RadixiteBefore;
	M_TrenchRefundedRadixite += Refunded;
	++M_TrenchSaleCount;
	const int32 Expected = FMath::FloorToInt32(TrenchRadixitePerPiece * RTSSellRules::RefundFraction) *
		Plan.RefundedPieceCount;
	const bool bTrenchGone = not M_PaidTrench.IsValid() || Trench.IsActorBeingDestroyed();
	const int32 ExpectedPieces = PiecesBefore - Plan.GetRemovedPieceCount() + Plan.NewCaps.Num();
	Check(bTaken && not GetIsConfirmDialogOpen() && SellMode->GetIsSellModeActive(),
	      Label + TEXT("_click_sells_at_once_and_keeps_the_mode"));
	Check(Refunded == Expected && Quote.Refund.FindRef(ERTSResourceType::Resource_Radixite) == Expected,
	      Label + TEXT("_refund_is_the_share_of_the_paid_pieces"),
	      FString::Printf(TEXT("refunded=%d quoted=%d expected=%d paid_pieces=%d removed=%d"), Refunded,
	                      Quote.Refund.FindRef(ERTSResourceType::Resource_Radixite), Expected,
	                      Plan.RefundedPieceCount, Plan.GetRemovedPieceCount()));
	Check(Plan.bRemovesWholeTrench ? bTrenchGone : (not bTrenchGone && Trench.GetPieceCount() == ExpectedPieces),
	      Label + TEXT("_trench_closes_up"),
	      FString::Printf(TEXT("whole=%d gone=%d pieces=%d expected=%d"), Plan.bRemovesWholeTrench ? 1 : 0,
	                      bTrenchGone ? 1 : 0, bTrenchGone ? 0 : Trench.GetPieceCount(), ExpectedPieces));
	return bTaken;
}

bool USellModeTestSubsystem::GetIsTrenchOutlineExact(const ARTSFieldTrench& Trench, const FFieldTrenchPieceSale& Sale,
                                                     FString& OutDetails)
{
	using namespace SellModeTestPrivate;
	bool bExact = true;
	const TArray<FFieldTrenchPieceRuntime>& Pieces = Trench.GetPieces();
	for (int32 PieceIndex = 0; PieceIndex < Pieces.Num(); ++PieceIndex)
	{
		const UPrimitiveComponent* Component = Pieces[PieceIndex].Component.Get();
		const bool bOutlined = IsValid(Component) && Component->bRenderCustomDepth &&
			Component->CustomDepthStencilValue == SellOutlineStencilValue;
		if (bOutlined != Sale.RemovedPieceIndices.Contains(PieceIndex))
		{
			bExact = false;
			OutDetails += FString::Printf(TEXT("piece%d_outlined=%d "), PieceIndex, bOutlined ? 1 : 0);
		}
	}
	return bExact;
}

int32 USellModeTestSubsystem::ReadRadixite() const
{
	const UPlayerResourceManager* Resources = FRTS_Statics::GetPlayerResourceManager(this);
	return IsValid(Resources) ? Resources->GetResourceAmount(ERTSResourceType::Resource_Radixite) : 0;
}

void USellModeTestSubsystem::RecordBeforeSale(AActor& Target)
{
	using namespace SellModeTestPrivate;
	M_Sale = FSellModeTestSaleRecord();
	M_Sale.Quote = RTSSellRules::MakeQuote(&Target);
	M_Sale.TargetLocation = Target.GetActorLocation();
	M_Sale.AmountsBefore = ReadResourceAmounts();
	M_Sale.StorageBefore = ReadResourceStorage();
	M_Sale.ErrorsBefore = GetNewErrorKindCount();
	TArray<AActor*> StructureActors;
	TArray<AActor*> AttachedParts;
	GatherStructureActors(Target, StructureActors, AttachedParts);
	M_Sale.SoldActors.Append(StructureActors);
	M_Sale.AttachedParts.Append(AttachedParts);
	LogInfo(FString::Printf(TEXT("sale target=%s %s granted=[%s] amounts_before=[%s] storage_before=[%s]"),
	                        *Target.GetName(), *QuoteText(M_Sale.Quote),
	                        *ResourceMapText(RTSSellRules::GetGrantedResources(M_Sale.Quote)),
	                        *ResourceMapText(M_Sale.AmountsBefore), *ResourceMapText(M_Sale.StorageBefore)));
}

void USellModeTestSubsystem::RecordAfterSale()
{
	M_Sale.AmountsAfter = ReadResourceAmounts();
	M_Sale.StorageAfter = ReadResourceStorage();
	LogInfo(FString::Printf(TEXT("sale amounts_after=[%s] storage_after=[%s]"),
	                        *SellModeTestPrivate::ResourceMapText(M_Sale.AmountsAfter),
	                        *SellModeTestPrivate::ResourceMapText(M_Sale.StorageAfter)));
}

void USellModeTestSubsystem::CheckSaleResourceDeltas(const FString& Context)
{
	using namespace SellModeTestPrivate;
	const TMap<ERTSResourceType, int32> Granted = RTSSellRules::GetGrantedResources(M_Sale.Quote);
	FString Mismatches;
	for (const ERTSResourceType ResourceType : GetTestResourceTypes())
	{
		// Stock held in the sold storage leaves with it; the rest of the change is the refund.
		const int32 Expected = Granted.FindRef(ResourceType) - M_Sale.Quote.StoredResourcesLost.FindRef(ResourceType);
		const int32 Actual = M_Sale.AmountsAfter.FindRef(ResourceType) - M_Sale.AmountsBefore.FindRef(ResourceType);
		if (Expected != Actual)
		{
			Mismatches += FString::Printf(TEXT("%s expected=%d actual=%d "), *Global_GetResourceTypeAsString(ResourceType),
			                              Expected, Actual);
		}
	}
	Check(Mismatches.IsEmpty(), Context + TEXT("_resource_delta_equals_granted_refund"),
	      Mismatches.IsEmpty() ? TEXT("granted=[") + ResourceMapText(Granted) + TEXT("]") : Mismatches);
	Check(GetHasPositiveAmount(Granted), Context + TEXT("_sale_paid_a_refund"), ResourceMapText(Granted));
}

void USellModeTestSubsystem::CheckSaleStorageDelta(const FString& Context)
{
	using namespace SellModeTestPrivate;
	FString Mismatches;
	for (const ERTSResourceType ResourceType : GetTestResourceTypes())
	{
		const int32 Expected = -M_Sale.ExpectedStorageRemoved.FindRef(ResourceType);
		const int32 Actual = M_Sale.StorageAfter.FindRef(ResourceType) - M_Sale.StorageBefore.FindRef(ResourceType);
		if (Expected != Actual)
		{
			Mismatches += FString::Printf(TEXT("%s expected=%d actual=%d "), *Global_GetResourceTypeAsString(ResourceType),
			                              Expected, Actual);
		}
	}
	Check(Mismatches.IsEmpty(), Context + TEXT("_storage_drops_by_sold_capacity"),
	      Mismatches.IsEmpty()
		      ? TEXT("removed=[") + ResourceMapText(M_Sale.ExpectedStorageRemoved) + TEXT("]")
		      : Mismatches);
}

void USellModeTestSubsystem::CheckSoldActorsGone(const FString& Context)
{
	FString Survivors;
	for (const TWeakObjectPtr<AActor>& SoldActor : M_Sale.SoldActors)
	{
		Survivors += SoldActor.IsValid() ? SoldActor->GetName() + TEXT(" ") : FString();
	}
	Check(not M_Sale.SoldActors.IsEmpty() && Survivors.IsEmpty(), Context + TEXT("_and_its_expansions_removed"),
	      FString::Printf(TEXT("sold=%d survivors=[%s]"), M_Sale.SoldActors.Num(), *Survivors));
	FString PartSurvivors;
	for (const TWeakObjectPtr<AActor>& Part : M_Sale.AttachedParts)
	{
		PartSurvivors += Part.IsValid() ? Part->GetName() + TEXT(" ") : FString();
	}
	Check(PartSurvivors.IsEmpty(), Context + TEXT("_attached_parts_removed"),
	      FString::Printf(TEXT("parts=%d survivors=[%s]"), M_Sale.AttachedParts.Num(), *PartSurvivors));
}

UW_SellConfirmDialog* USellModeTestSubsystem::FindConfirmDialog() const
{
	TArray<UUserWidget*> Dialogs;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Dialogs, UW_SellConfirmDialog::StaticClass(), false);
	UW_SellConfirmDialog* FirstDialog = nullptr;
	for (UUserWidget* Widget : Dialogs)
	{
		UW_SellConfirmDialog* Dialog = Cast<UW_SellConfirmDialog>(Widget);
		if (IsValid(Dialog) && Dialog->GetIsOpen())
		{
			return Dialog;
		}
		FirstDialog = IsValid(FirstDialog) ? FirstDialog : Dialog;
	}
	return FirstDialog;
}

bool USellModeTestSubsystem::GetIsConfirmDialogOpen() const
{
	const UW_SellConfirmDialog* Dialog = FindConfirmDialog();
	return IsValid(Dialog) && Dialog->GetIsOpen();
}

bool USellModeTestSubsystem::GetIsCursorTooltipShown() const
{
	TArray<UUserWidget*> Tooltips;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Tooltips, UW_SellCursorTooltip::StaticClass(), false);
	return Tooltips.ContainsByPredicate([](const UUserWidget* Tooltip)
	{
		return IsValid(Tooltip) && Tooltip->IsInViewport()
			&& Tooltip->GetVisibility() == ESlateVisibility::HitTestInvisible;
	});
}

bool USellModeTestSubsystem::GetIsActorGroupOutlined(AActor& Target)
{
	TArray<AActor*> StructureActors;
	TArray<AActor*> AttachedParts;
	GatherStructureActors(Target, StructureActors, AttachedParts);
	StructureActors.Append(AttachedParts);
	return StructureActors.ContainsByPredicate([](const AActor* Actor)
	{
		return IsValid(Actor) && SellModeTestPrivate::GetIsActorOutlined(*Actor);
	});
}

void USellModeTestSubsystem::GatherStructureActors(AActor& Target, TArray<AActor*>& OutStructureActors,
                                                   TArray<AActor*>& OutAttachedParts)
{
	OutStructureActors.AddUnique(&Target);
	if (const ANomadicVehicle* Nomadic = Cast<ANomadicVehicle>(&Target))
	{
		for (const FBuildingExpansionItem& Item : Nomadic->GetBuildingExpansions())
		{
			if (IsValid(Item.Expansion))
			{
				OutStructureActors.AddUnique(Item.Expansion);
			}
		}
	}
	for (AActor* StructureActor : OutStructureActors)
	{
		TArray<AActor*> Attached;
		StructureActor->GetAttachedActors(Attached, true, false);
		// Units sheltering in the structure are not part of the sale.
		// A pooled text popup hangs one component of the shared pool's owner on the structure; that owner is no part.
		Attached.RemoveAll([StructureActor](const AActor* AttachedActor)
		{
			return not IsValid(AttachedActor) || AttachedActor->IsA<APawn>() ||
				AttachedActor->GetAttachParentActor() != StructureActor;
		});
		for (AActor* AttachedActor : Attached)
		{
			OutAttachedParts.AddUnique(AttachedActor);
		}
	}
}

TMap<ERTSResourceType, int32> USellModeTestSubsystem::GetStorageRemovedWithBuilding(const ANomadicVehicle& Building)
{
	TMap<ERTSResourceType, int32> Removed;
	const UResourceDropOff* OwnDropOff = Building.GetResourceDropOff();
	SellModeTestPrivate::AddDropOffCapacity(OwnDropOff, Removed);
	for (const FBuildingExpansionItem& Item : Building.GetBuildingExpansions())
	{
		SellModeTestPrivate::AddExpansionExtraStorage(Item.Expansion, OwnDropOff, Removed);
	}
	return Removed;
}

TMap<ERTSResourceType, int32> USellModeTestSubsystem::ReadResourceAmounts() const
{
	TMap<ERTSResourceType, int32> Amounts;
	const UPlayerResourceManager* Resources = FRTS_Statics::GetPlayerResourceManager(this);
	if (not IsValid(Resources))
	{
		return Amounts;
	}
	for (const ERTSResourceType ResourceType : SellModeTestPrivate::GetTestResourceTypes())
	{
		Amounts.Add(ResourceType, Resources->GetResourceAmount(ResourceType));
	}
	return Amounts;
}

TMap<ERTSResourceType, int32> USellModeTestSubsystem::ReadResourceStorage() const
{
	TMap<ERTSResourceType, int32> Storage;
	const UPlayerResourceManager* Resources = FRTS_Statics::GetPlayerResourceManager(this);
	if (not IsValid(Resources))
	{
		return Storage;
	}
	for (const ERTSResourceType ResourceType : SellModeTestPrivate::GetTestResourceTypes())
	{
		Storage.Add(ResourceType, Resources->GetResourceStorage(ResourceType));
	}
	return Storage;
}

#else

bool USellModeTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void USellModeTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
}

void USellModeTestSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void USellModeTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId USellModeTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USellModeTestSubsystem, STATGROUP_Tickables);
}

#endif
