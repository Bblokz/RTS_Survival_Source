// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTryOutTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCustomMaps.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerLog.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "WorldBuilderTestChecks.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldBuilderTryTest, Log, All);

namespace WorldBuilderTryOutTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("RTSWorldBuilderTryOutTest");
	const TCHAR* const MapName = TEXT("WB automatic mission");

	constexpr double SettleSeconds = 4.0;
	constexpr double LongestStageSeconds = 100.0;
	// The match would run the chosen trigger by itself only after this time.
	constexpr float LateSeconds = 40.f;

	enum class EStage : uint8
	{
		EmptyBuilder,
		Builder,
		FactionSelection,
		Match,
		MatchAgain,
		Menu,
		BuilderAgain,
		Done
	};

	const TCHAR* const StageNames[] = {
		TEXT("empty_builder"), TEXT("play_from_a_trigger"), TEXT("faction_selection"), TEXT("match_runs_the_chosen_trigger"),
		TEXT("restarted_match_runs_it_again"), TEXT("main_menu"), TEXT("builder_opens_again"), TEXT("done")
	};

	// Every level has its own subsystem, so the progress lives here.
	EStage GStage = EStage::EmptyBuilder;
	int32 GFailedChecks = 0;
	int32 GChosenTrigger = INDEX_NONE;
	TSharedPtr<FWorldBuilderTriggerLog> GFirstLog;

	/** @return A trigger that waits for a late moment of the match, or null. */
	const FWorldBuilderTrigger* FindLateTrigger(const FWorldBuilderMission& Mission)
	{
		constexpr float SecondsPerMinute = 60.f;
		return Mission.Triggers.FindByPredicate([](const FWorldBuilderTrigger& Trigger)
		{
			return not Trigger.bIsForObjective && Trigger.Events.Num() == 1
				&& Trigger.Events[0].Kind == EWorldBuilderStatementKind::TimePassed
				&& Trigger.Events[0].Minutes * SecondsPerMinute >= LateSeconds;
		});
	}

	TSharedPtr<FWorldBuilderTriggerLog> GetNewestLog(const UObject& Context)
	{
		const UWorldBuilderSession* const Session = UWorldBuilderSession::Get(&Context);
		return IsValid(Session) ? Session->GetTestMatch().GetNewest() : nullptr;
	}
}

bool UWorldBuilderTryOutTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), WorldBuilderTryOutTestPrivate::TestSwitch);
}

TStatId UWorldBuilderTryOutTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderTryOutTestSubsystem, STATGROUP_Tickables);
}

void UWorldBuilderTryOutTestSubsystem::Tick(const float DeltaTime)
{
	using namespace WorldBuilderTryOutTestPrivate;
	if (bM_IsLeft || not GetWorld()->HasBegunPlay())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	M_FirstTickSeconds = M_FirstTickSeconds > 0.0 ? M_FirstTickSeconds : Now;
	if (Now - M_FirstTickSeconds < SettleSeconds)
	{
		return;
	}
	const bool bIsDone = TryStage();
	if (not bIsDone && Now - M_FirstTickSeconds < LongestStageSeconds)
	{
		return;
	}
	bM_IsLeft = true;
	Check(bIsDone, StageNames[static_cast<int32>(GStage)]);
	if (not bIsDone)
	{
		Finish();
		return;
	}
	LeaveStage();
}

bool UWorldBuilderTryOutTestSubsystem::TryStage()
{
	using namespace WorldBuilderTryOutTestPrivate;
	switch (GStage)
	{
	case EStage::EmptyBuilder:
	case EStage::BuilderAgain:
		return FindBuilder() != nullptr;
	case EStage::Builder:
		return TryPlayFromBuilder();
	case EStage::FactionSelection:
		return FPackageName::GetShortName(GetWorld()->GetOutermost()->GetName()).Equals(
			USkirmishLauncher::GetFactionSelectionMapShortName(), ESearchCase::IgnoreCase);
	case EStage::Match:
	case EStage::MatchAgain:
		WorldBuilderTestChecks::StartGame(*GetWorld());
		return GetHasChosenTriggerRun();
	default:
		return true;
	}
}

void UWorldBuilderTryOutTestSubsystem::LeaveStage()
{
	using namespace WorldBuilderTryOutTestPrivate;
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	const TSharedPtr<FWorldBuilderDocument> Map = GStage == EStage::EmptyBuilder
		                                              ? WorldBuilderTestChecks::LoadMapNamed(MapName) : Session->GetDocument();
	const EStage Left = GStage;
	GStage = static_cast<EStage>(static_cast<uint8>(GStage) + 1);
	switch (Left)
	{
	case EStage::Menu:
		UWorldBuilderSession::OpenWorldBuilder(this);
		return;
	case EStage::EmptyBuilder:
		Check(Map.IsValid() && Session->OpenBuilder(Map.ToSharedRef()), TEXT("map_opens"));
		return;
	case EStage::Builder:
		OpenLobbyMap();
		return;
	case EStage::Match:
		GFirstLog = GetNewestLog(*this);
		OpenMatch();
		return;
	case EStage::FactionSelection:
		OpenMatch();
		return;
	case EStage::MatchAgain:
		Session->ReturnToMainMenu();
		return;
	default:
		CheckBuilderAgain();
		Finish();
	}
}

UW_WorldBuilder* UWorldBuilderTryOutTestSubsystem::FindBuilder() const
{
	const AWorldBuilderController* const Controller = Cast<AWorldBuilderController>(GetWorld()->GetFirstPlayerController());
	const bool bIsReady = IsValid(Controller) && IsValid(Controller->GetEditor()) && Controller->GetEditor()->GetIsReady();
	return bIsReady ? Controller->GetBuilderWidget() : nullptr;
}

bool UWorldBuilderTryOutTestSubsystem::TryPlayFromBuilder()
{
	using namespace WorldBuilderTryOutTestPrivate;
	UW_WorldBuilder* const Builder = FindBuilder();
	const TSharedPtr<FWorldBuilderDocument> Map = UWorldBuilderSession::Get(this)->GetDocument();
	const FWorldBuilderTrigger* const Late = Map.IsValid() ? FindLateTrigger(Map->Mission) : nullptr;
	if (not IsValid(Builder) || not Late)
	{
		return false;
	}
	GChosenTrigger = Late->Id;
	UE_LOG(LogRTSWorldBuilderTryTest, Display, TEXT("RTS_WORLDBUILDER_TRY_TEST starts with \"%s\""), *Late->Name);
	Builder->TestPlay(GChosenTrigger);
	Check(not GetNewestLog(*this).IsValid(), TEXT("no_log_before_the_match"));
	return true;
}

void UWorldBuilderTryOutTestSubsystem::OpenLobbyMap()
{
	const FGuid Id = UWorldBuilderSession::Get(this)->GetDocument()->Header.Id;
	const TArray<USkirmishMapDefinition*> Maps = USkirmishLauncher::GetSkirmishMaps();
	USkirmishMapDefinition* const* const Found = Maps.FindByPredicate([&Id](const USkirmishMapDefinition* Map)
	{
		const UWorldBuilderMapDefinition* const Custom = Cast<UWorldBuilderMapDefinition>(Map);
		return Custom && Custom->MapId == Id;
	});
	Check(Found && USkirmishLauncher::LaunchSkirmish(this, (*Found)->MakeDefaultSetup()), TEXT("lobby_starts_the_map"));
}

void UWorldBuilderTryOutTestSubsystem::OpenMatch() const
{
	URTSGameInstance* const GameInstance = GetWorld()->GetGameInstance<URTSGameInstance>();
	if (not GameInstance->GetHasPlayerFaction())
	{
		GameInstance->SetPlayerFaction(ERTSFaction::GerStrikeDivision);
	}
	UGameplayStatics::OpenLevel(this, FName(*GameInstance->GetSkirmishMatchSetup().MapPackageName));
}

bool UWorldBuilderTryOutTestSubsystem::GetHasChosenTriggerRun() const
{
	using namespace WorldBuilderTryOutTestPrivate;
	const TSharedPtr<FWorldBuilderTriggerLog> Log = GetNewestLog(*this);
	if (not Log.IsValid() || Log == GFirstLog)
	{
		return false;
	}
	return Log->GetLines().ContainsByPredicate([&Log](const FWorldBuilderTriggerLogLine& Line)
	{
		const FWorldBuilderTrigger* const Trigger = Log->FindTrigger(Line);
		return Trigger && Trigger->Id == GChosenTrigger && Line.Kind == EWorldBuilderTriggerLogKind::Ran && Line.Seconds < LateSeconds;
	});
}

void UWorldBuilderTryOutTestSubsystem::CheckBuilderAgain()
{
	UW_WorldBuilder* const Builder = FindBuilder();
	Cast<AWorldBuilderController>(GetWorld()->GetFirstPlayerController())->GetEditor()->GetSettings().Tool = EWorldBuilderTool::Triggers;
	Builder->UpdateWidgets();
	const UW_WorldBuilderTriggers* const Screen = Builder->GetTriggerScreen();
	const FWorldBuilderTriggerLog* const Log = IsValid(Screen) ? Screen->FindLog() : nullptr;
	Check(Log != nullptr, TEXT("trigger_screen_has_the_log"));
	Check(Log && Log == WorldBuilderTryOutTestPrivate::GetNewestLog(*this).Get(), TEXT("log_is_of_the_second_match"),
	      Log ? FString::Printf(TEXT("%d lines"), Log->GetLines().Num()) : FString());
}

void UWorldBuilderTryOutTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Details)
{
	WorldBuilderTryOutTestPrivate::GFailedChecks += bCondition ? 0 : 1;
	UE_LOG(LogRTSWorldBuilderTryTest, Display, TEXT("RTS_WORLDBUILDER_TRY_TEST check %s %s | %s"),
	       bCondition ? TEXT("ok") : TEXT("FAILED"), *Name, *Details);
}

void UWorldBuilderTryOutTestSubsystem::Finish()
{
	using namespace WorldBuilderTryOutTestPrivate;
	GFirstLog.Reset();
	const bool bIsPassed = GFailedChecks == 0 && GStage == EStage::Done;
	UE_LOG(LogRTSWorldBuilderTryTest, Display, TEXT("RTS_WORLDBUILDER_TRY_TEST RESULT %s failed_checks=%d"),
	       bIsPassed ? TEXT("PASS") : TEXT("FAIL"), GFailedChecks);
	FPlatformMisc::RequestExit(false);
}

#else

bool UWorldBuilderTryOutTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UWorldBuilderTryOutTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UWorldBuilderTryOutTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderTryOutTestSubsystem, STATGROUP_Tickables);
}

#endif
