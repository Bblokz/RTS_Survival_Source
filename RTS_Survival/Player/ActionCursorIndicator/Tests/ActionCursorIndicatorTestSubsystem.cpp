// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "ActionCursorIndicatorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "Blueprint/WidgetTree.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Image.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/ActionCursorIndicator/W_ActionCursorIndicator.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ActionCursorIndicator/ActionCursorIndicatorComponent.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

#if RTS_WITH_MAP_TESTS

DEFINE_LOG_CATEGORY_STATIC(LogRTSActionCursorTest, Log, All);

namespace ActionCursorIndicatorTestPrivate
{
	const TCHAR* const Switch = TEXT("ActionCursorIndicatorValidate");
	constexpr double StartDelaySeconds = 6.0;
	constexpr double TankTimeoutSeconds = 20.0;
	// Real seconds between arming and checking; the badge appears on the controller's next tick.
	constexpr double SettleSeconds = 0.6;
	constexpr double ScreenshotSeconds = 1.2;
	constexpr uint8 HumanPlayer = 1;
	constexpr float GroundTraceHalfHeight = 100000.f;
	constexpr float TankSpawnLiftCm = 100.f;
	// Viewport pixels the badge is pinned to for the screenshot; the OS mouse may sit outside the test window.
	const FVector2D ScreenshotCursorPixel(640.0, 420.0);
	const TCHAR* const TankClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476."
		"Rus_Vehicle_T3476_C");
	const FName IndicatorIconName = TEXT("M_IndicatorIcon");
}

bool UActionCursorIndicatorTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), ActionCursorIndicatorTestPrivate::Switch);
}

TStatId UActionCursorIndicatorTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UActionCursorIndicatorTestSubsystem, STATGROUP_Tickables);
}

void UActionCursorIndicatorTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	ACPPController* const Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	if (M_PhaseStartSeconds < 0.0)
	{
		M_PhaseStartSeconds = World->GetRealTimeSeconds();
		return;
	}
	switch (M_Phase)
	{
	case EPhase::WaitingForStart:
		TickWaitingForStart(*Controller);
		break;
	case EPhase::WaitingForTank:
		TickWaitingForTank(*Controller);
		break;
	case EPhase::ArmedFirst:
		TickArmedFirst(*Controller);
		break;
	case EPhase::ArmedSecond:
		TickArmedSecond(*Controller);
		break;
	case EPhase::Cancelled:
		TickCancelled(*Controller);
		break;
	case EPhase::Finished:
		break;
	}
}

void UActionCursorIndicatorTestSubsystem::SetPhase(const EPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetWorld()->GetRealTimeSeconds();
}

double UActionCursorIndicatorTestSubsystem::GetPhaseSeconds() const
{
	return GetWorld()->GetRealTimeSeconds() - M_PhaseStartSeconds;
}

void UActionCursorIndicatorTestSubsystem::TickWaitingForStart(ACPPController& Controller)
{
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller.FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller.GetIsGameOnPause())
	{
		Controller.PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (GetPhaseSeconds() < ActionCursorIndicatorTestPrivate::StartDelaySeconds)
	{
		return;
	}
	Check(FindIndicatorWidget() != nullptr, TEXT("indicator_widget_created"));
	Check(Controller.CurrentMouseCursor == EMouseCursor::Default, TEXT("cursor_default_before_arming"));
	SpawnTank();
	SetPhase(EPhase::WaitingForTank);
}

void UActionCursorIndicatorTestSubsystem::SpawnTank()
{
	using namespace ActionCursorIndicatorTestPrivate;
	UClass* const TankClass = TSoftClassPtr<AActor>(FSoftObjectPath(TankClassPath)).LoadSynchronous();
	const ACPPController* const Controller = FRTS_Statics::GetRTSController(GetWorld());
	const FVector CameraLocation = IsValid(Controller) && IsValid(Controller->PlayerCameraManager)
		                               ? Controller->PlayerCameraManager->GetCameraLocation()
		                               : FVector::ZeroVector;
	FVector Ground;
	if (not IsValid(TankClass) || not FindGround(FVector2D(CameraLocation), Ground))
	{
		Check(false, TEXT("tank_spawned"), TEXT("no class or ground"));
		return;
	}
	const FTransform Transform(FRotator::ZeroRotator, Ground + FVector::UpVector * TankSpawnLiftCm);
	M_Tank = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), TankClass, Transform, HumanPlayer);
}

void UActionCursorIndicatorTestSubsystem::TickWaitingForTank(ACPPController& Controller)
{
	using namespace ActionCursorIndicatorTestPrivate;
	if (not M_Tank.IsValid() || GetPhaseSeconds() < 2.0)
	{
		if (GetPhaseSeconds() > TankTimeoutSeconds)
		{
			Check(false, TEXT("tank_spawned"));
			Evaluate();
		}
		return;
	}
	Controller.SelectSingleUnitFromUI(M_Tank.Get());
	M_FirstButtonIndex = FindButtonIndex(EAbilityID::IdRotateTowards);
	M_SecondButtonIndex = FindButtonIndex(EAbilityID::IdAttack);
	if (M_SecondButtonIndex == INDEX_NONE)
	{
		M_SecondButtonIndex = FindButtonIndex(EAbilityID::IdMove);
	}
	Check(M_FirstButtonIndex != INDEX_NONE && M_SecondButtonIndex != INDEX_NONE, TEXT("tank_card_has_buttons"),
	      FString::Printf(TEXT("rotate=%d second=%d"), M_FirstButtonIndex, M_SecondButtonIndex));
	if (M_FirstButtonIndex == INDEX_NONE || M_SecondButtonIndex == INDEX_NONE)
	{
		Evaluate();
		return;
	}
	Controller.ActivateActionButton(M_FirstButtonIndex);
	SetPhase(EPhase::ArmedFirst);
}

void UActionCursorIndicatorTestSubsystem::TickArmedFirst(ACPPController& Controller)
{
	using namespace ActionCursorIndicatorTestPrivate;
	UActionCursorIndicatorComponent* const Component = Controller.FindComponentByClass<
		UActionCursorIndicatorComponent>();
	if (IsValid(Component))
	{
		// Ticks after the controller, so the screenshot shows the badge in view whatever the OS mouse does.
		Component->UpdateIndicator(true, ScreenshotCursorPixel);
	}
	if (GetPhaseSeconds() < SettleSeconds)
	{
		return;
	}
	if (not bM_ScreenshotRequested)
	{
		bM_ScreenshotRequested = true;
		CheckBadgeShowsButton(Controller, M_FirstButtonIndex, TEXT("rotate_towards_armed"));
		const FString ShotPath = FPaths::ProjectSavedDir() / TEXT("ActionCursorIndicatorTest")
			/ TEXT("armed_rotate_towards.png");
		FScreenshotRequest::RequestScreenshot(ShotPath, true, false);
		return;
	}
	if (GetPhaseSeconds() < ScreenshotSeconds)
	{
		return;
	}
	// Arming another ability while one is armed must swap the badge to the new button's icon.
	Controller.ActivateActionButton(M_SecondButtonIndex);
	SetPhase(EPhase::ArmedSecond);
}

void UActionCursorIndicatorTestSubsystem::TickArmedSecond(ACPPController& Controller)
{
	if (GetPhaseSeconds() < ActionCursorIndicatorTestPrivate::SettleSeconds)
	{
		return;
	}
	CheckBadgeShowsButton(Controller, M_SecondButtonIndex, TEXT("second_ability_swapped"));
	Controller.OnHitEscape();
	SetPhase(EPhase::Cancelled);
}

void UActionCursorIndicatorTestSubsystem::TickCancelled(const ACPPController& Controller)
{
	if (GetPhaseSeconds() < ActionCursorIndicatorTestPrivate::SettleSeconds)
	{
		return;
	}
	const UW_ActionCursorIndicator* const Indicator = FindIndicatorWidget();
	Check(not Controller.bM_IsActionButtonActive, TEXT("escape_disarmed_action"));
	Check(IsValid(Indicator) && not Indicator->IsVisible(), TEXT("escape_hid_badge"));
	Check(Controller.CurrentMouseCursor == EMouseCursor::Default, TEXT("cursor_default_after_cancel"));
	Evaluate();
}

int32 UActionCursorIndicatorTestSubsystem::FindButtonIndex(const EAbilityID AbilityId) const
{
	ICommands* const Commands = Cast<ICommands>(M_Tank.Get());
	if (Commands == nullptr)
	{
		return INDEX_NONE;
	}
	const TArray<FUnitAbilityEntry> Entries = Commands->GetUnitAbilityEntries();
	return Entries.IndexOfByPredicate([AbilityId](const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == AbilityId;
	});
}

void UActionCursorIndicatorTestSubsystem::CheckBadgeShowsButton(const ACPPController& Controller,
                                                                const int32 ButtonIndex, const FString& Name)
{
	const UW_ActionCursorIndicator* const Indicator = FindIndicatorWidget();
	const UMainGameUI* const MainGameUI = Controller.GetMainMenuUI();
	const UObject* const ButtonIcon = IsValid(MainGameUI) ? MainGameUI->GetActionButtonIconResource(ButtonIndex) : nullptr;
	const UObject* const BadgeIcon = IsValid(Indicator) ? GetBadgeIconResource(*Indicator) : nullptr;
	Check(Controller.bM_IsActionButtonActive, Name + TEXT("_is_armed"));
	Check(IsValid(Indicator) && Indicator->GetVisibility() == ESlateVisibility::HitTestInvisible,
	      Name + TEXT("_badge_visible_and_click_through"),
	      IsValid(Indicator) ? UEnum::GetValueAsString(Indicator->GetVisibility()) : TEXT("no widget"));
	Check(ButtonIcon != nullptr && BadgeIcon == ButtonIcon, Name + TEXT("_badge_uses_button_icon"),
	      FString::Printf(TEXT("button=%s badge=%s"), *GetNameSafe(ButtonIcon), *GetNameSafe(BadgeIcon)));
	Check(Controller.CurrentMouseCursor == EMouseCursor::Default, Name + TEXT("_cursor_stays_default"));
}

UW_ActionCursorIndicator* UActionCursorIndicatorTestSubsystem::FindIndicatorWidget() const
{
	for (TObjectIterator<UW_ActionCursorIndicator> It; It; ++It)
	{
		if (It->GetWorld() == GetWorld() && not It->IsTemplate())
		{
			return *It;
		}
	}
	return nullptr;
}

UObject* UActionCursorIndicatorTestSubsystem::GetBadgeIconResource(const UW_ActionCursorIndicator& Indicator) const
{
	const UImage* const Icon = IsValid(Indicator.WidgetTree)
		                           ? Cast<UImage>(Indicator.WidgetTree->FindWidget(
			                           ActionCursorIndicatorTestPrivate::IndicatorIconName))
		                           : nullptr;
	return IsValid(Icon) ? Icon->GetBrush().GetResourceObject() : nullptr;
}

void UActionCursorIndicatorTestSubsystem::Evaluate()
{
	if (M_Phase == EPhase::Finished)
	{
		return;
	}
	M_Lines.Add(FString::Printf(TEXT("SUMMARY %s failed=%d"), M_Failed == 0 ? TEXT("PASS") : TEXT("FAIL"), M_Failed));
	UE_LOG(LogRTSActionCursorTest, Display, TEXT("RTS_ACTION_CURSOR_TEST %s"), *M_Lines.Last());
	const FString ResultsPath = FPaths::ProjectSavedDir() / TEXT("ActionCursorIndicatorTest") / TEXT("results.txt");
	FFileHelper::SaveStringToFile(FString::Join(M_Lines, TEXT("\n")), *ResultsPath);
	SetPhase(EPhase::Finished);
	if (APlayerController* const Controller = GetWorld()->GetFirstPlayerController())
	{
		Controller->ConsoleCommand(TEXT("quit"));
	}
}

void UActionCursorIndicatorTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Detail)
{
	M_Lines.Add(FString::Printf(TEXT("%s %s %s"), bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name, *Detail));
	UE_LOG(LogRTSActionCursorTest, Display, TEXT("RTS_ACTION_CURSOR_TEST %s"), *M_Lines.Last());
	M_Failed += bCondition ? 0 : 1;
}

bool UActionCursorIndicatorTestSubsystem::FindGround(const FVector2D& XY, FVector& OutGround) const
{
	using namespace ActionCursorIndicatorTestPrivate;
	const FVector Top(XY.X, XY.Y, GroundTraceHalfHeight);
	const FVector Bottom(XY.X, XY.Y, -GroundTraceHalfHeight);
	FCollisionObjectQueryParams ObjectQuery;
	ObjectQuery.AddObjectTypesToQuery(ECC_WorldStatic);
	FHitResult Hit;
	if (not GetWorld()->LineTraceSingleByObjectType(Hit, Top, Bottom, ObjectQuery))
	{
		return false;
	}
	OutGround = Hit.ImpactPoint;
	return true;
}

#else

bool UActionCursorIndicatorTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

TStatId UActionCursorIndicatorTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UActionCursorIndicatorTestSubsystem, STATGROUP_Tickables);
}

void UActionCursorIndicatorTestSubsystem::Tick(const float DeltaTime)
{
}

#endif
