// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawCampaignTestSubsystem.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/FactionSystem/FactionSelection/FactionPlayerController.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Game/RTSGameInstance/GameInstCampaignGenerationSettings/GameInstCampaignGenerationSettings.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GlobalAbilitySystem/RTSCommanders/RTSCommander.h"
#include "RTS_Survival/Missions/MissionDebrief/W_MissionEnd.h"
#include "RTS_Survival/Missions/Warsaw/Director/WarsawDirector.h"
#include "RTS_Survival/WorldCampaign/CampaignGeneration/Enums/Enum_MapMission.h"
#include "RTS_Survival/WorldCampaign/DeveloperSettings/WorldCampaignMapContentSettings.h"
#include "RTS_Survival/WorldCampaign/WorldMapObjects/Objects/WorldMissionObject/WorldMissionObject.h"
#include "RTS_Survival/WorldCampaign/WorldPlayer/Controller/WorldPlayerController.h"

namespace WarsawCampaignTestPrivate
{
	const TCHAR* const Switch = TEXT("WarsawCampaign=");
	const TCHAR* const SaveSlotSwitch = TEXT("RTSWorldCampaignSaveSlot=");
	const FName FactionMap = TEXT("/Game/RTS_Survival/FactionSelection/RTS_FactionSelection");
	const TCHAR* const WarsawMap = TEXT("/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau.Ger_Warschau");
	// The place on the world map that this test borrows.
	constexpr EMapMission Borrowed = EMapMission::Berlin;
	// Slow enough for a screen to open before its answer comes.
	constexpr float StepSeconds = 4.f;
	constexpr float SettleSeconds = 12.f;
	constexpr float GiveUpSeconds = 1100.f;
	constexpr int32 Seed = 11;
	constexpr int32 DifficultyPercentage = 100;
	constexpr int32 ChoicesBeforeFail = 12;
}

bool UWarsawCampaignTestSubsystem::ShouldCreateSubsystem(UObject* const Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	FString Doctrine;
	return Super::ShouldCreateSubsystem(Outer)
		&& FParse::Value(FCommandLine::Get(), WarsawCampaignTestPrivate::Switch, Doctrine);
#endif
}

void UWarsawCampaignTestSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	using namespace WarsawCampaignTestPrivate;
	Super::Initialize(Collection);
	FString SaveSlot;
	if (not FParse::Value(FCommandLine::Get(), SaveSlotSwitch, SaveSlot) || SaveSlot.IsEmpty())
	{
		Quit(TEXT("FAILED: pass -RTSWorldCampaignSaveSlot=<name>"));
		return;
	}
	(void)FParse::Value(FCommandLine::Get(), Switch, M_Doctrine);
	// Only in the memory of this process; never saved.
	GetMutableDefault<UWorldCampaignMapContentSettings>()->MissionMaps.Add(Borrowed, FSoftObjectPath(WarsawMap));
	M_Handle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UWarsawCampaignTestSubsystem::Tick), StepSeconds);
}

void UWarsawCampaignTestSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(M_Handle);
	Super::Deinitialize();
}

bool UWarsawCampaignTestSubsystem::Tick(const float Seconds)
{
	using namespace WarsawCampaignTestPrivate;
	const UWorld* const World = GetGameInstance()->GetWorld();
	M_SecondsInAll += StepSeconds;
	if (M_SecondsInAll > GiveUpSeconds)
	{
		Quit(TEXT("FAILED: took too long"));
		return false;
	}
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return true;
	}
	if (not bM_HasOpenedFactionMap)
	{
		OpenFactionMap(*World);
		return true;
	}
	if (AFactionPlayerController* const Faction = Cast<AFactionPlayerController>(World->GetFirstPlayerController()))
	{
		ChooseNext(*Faction);
		return true;
	}
	if (AWorldPlayerController* const Campaign = Cast<AWorldPlayerController>(World->GetFirstPlayerController()))
	{
		OnWorldMap(*Campaign);
		return true;
	}
	OnMission(*World);
	return true;
}

void UWarsawCampaignTestSubsystem::OpenFactionMap(const UWorld& World)
{
	bM_HasOpenedFactionMap = true;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW campaign opens the faction map"));
	UGameplayStatics::OpenLevel(&World, WarsawCampaignTestPrivate::FactionMap);
}

void UWarsawCampaignTestSubsystem::ChooseNext(AFactionPlayerController& Controller)
{
	using namespace WarsawCampaignTestPrivate;
	const bool bIsStrike = M_Doctrine.Equals(TEXT("Strike"), ESearchCase::IgnoreCase);
	FCampaignGenerationSettings Settings;
	Settings.GenerationSeed = Seed;
	Settings.bAreSettingsLoaded = true;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW campaign choice=%d doctrine=%s"), M_Choice, *M_Doctrine);
	switch (M_Choice++)
	{
	case 0:
		// The screen needs a moment to open.
		break;
	case 1:
		Controller.HandleLaunchCampaignRequested(
			bIsStrike ? ERTSFaction::GerStrikeDivision : ERTSFaction::GerBreakthroughDoctrine);
		break;
	case 2:
		Controller.HandleCommanderSelectionConfirmed(ERTSCommander::BalancedCommander);
		break;
	case 3:
		Controller.HandleFactionDifficultyChosen(DifficultyPercentage, ERTSGameDifficulty::Normal);
		break;
	case 4:
		Controller.HandleWorldGenerationSettingsGenerated(Settings);
		break;
	default:
		break;
	}
	if (M_Choice > ChoicesBeforeFail)
	{
		Quit(TEXT("FAILED: the faction map never opened the world map"));
	}
}

void UWarsawCampaignTestSubsystem::OnWorldMap(AWorldPlayerController& Controller)
{
	using namespace WarsawCampaignTestPrivate;
	M_SecondsOnWorldMap += StepSeconds;
	if (M_SecondsOnWorldMap < SettleSeconds)
	{
		return;
	}
	if (bM_WasInMission)
	{
		// The world map has logged the result by now: RTS_WORLDCAMPAIGN_SUMMARY moment=OperationResolved.
		Quit(bM_HasContinued ? TEXT("finished") : TEXT("FAILED: back without a result"));
		return;
	}
	for (TActorIterator<AWorldMissionObject> Mission(Controller.GetWorld()); Mission; ++Mission)
	{
		if (Mission->GetMissionType() == Borrowed)
		{
			UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW campaign launches %s"), *Mission->GetName());
			Controller.LaunchOperationForWorldObject(*Mission);
			return;
		}
	}
}

void UWarsawCampaignTestSubsystem::OnMission(const UWorld& World)
{
	const AWarsawDirector* const Director = AWarsawDirector::Get(&World);
	const URTSGameInstance* const Instance = Cast<URTSGameInstance>(GetGameInstance());
	if (not IsValid(Director) || not Director->GetIsReady() || not IsValid(Instance))
	{
		return;
	}
	if (not bM_WasInMission)
	{
		bM_WasInMission = true;
		M_SecondsOnWorldMap = 0.f;
		UE_LOG(LogWarsaw, Display,
		       TEXT("RTS_WARSAW campaign mission started operation=%d faction=%s commander=%s difficulty=%s/%d initialised=%d"),
		       Instance->GetIsCampaignOperation(), *UEnum::GetValueAsString(Instance->GetPlayerFaction()),
		       *UEnum::GetValueAsString(Instance->GetPlayerCommander()),
		       *UEnum::GetValueAsString(Instance->GetSelectedGameDifficulty().DifficultyLevel),
		       Instance->GetSelectedGameDifficulty().DifficultyPercentage, Instance->GetSelectedGameDifficulty().bIsInitialized);
	}
	TArray<UUserWidget*> Screens;
	constexpr bool bTopLevelOnly = false;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetGameInstance(), Screens, UW_MissionEnd::StaticClass(), bTopLevelOnly);
	const UW_MissionEnd* const Result = Screens.IsEmpty() ? nullptr : Cast<UW_MissionEnd>(Screens[0]);
	if (bM_HasContinued || not IsValid(Result) || not IsValid(Result->GetPrimaryButton()))
	{
		return;
	}
	bM_HasContinued = true;
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW campaign presses Continue"));
	Result->GetPrimaryButton()->OnClicked.Broadcast();
}

void UWarsawCampaignTestSubsystem::Quit(const TCHAR* const Why) const
{
	UE_LOG(LogWarsaw, Display, TEXT("RTS_WARSAW campaign %s"), Why);
	constexpr bool bIsForced = false;
	FPlatformMisc::RequestExit(bIsForced);
}
