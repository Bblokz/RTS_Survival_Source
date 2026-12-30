// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishLauncher.h"

#include "Blueprint/UserWidget.h"
// RTS_Statics pulls in RTSDamageTypes.h, which needs UDamageType declared first when this file compiles alone.
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Game/Difficulty/GameDifficultySettings/RTSGameDifficultySettings.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Game/UserSettings/LobbyProfile/RTSLobbyProfile.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCustomMaps.h"
#include "SkirmishMapDefinition.h"
#include "UI/W_SkirmishLobby.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkirmishLauncher, Log, All);

namespace SkirmishLauncherConstants
{
	const TCHAR* MapCatalogPath = TEXT("/Game/RTS_Survival/Skirmish/DA_SkirmishMaps.DA_SkirmishMaps");
}

namespace SkirmishLauncherPrivate
{
	/** What the faction, commander and difficulty screens set for the other modes. */
	void SetArmy(URTSGameInstance& GameInstance, const bool bUsesShieldRails)
	{
		const FRTSLobbyProfile& Profile = RTSLobbyProfile::Get();
		// What asks for the player's faction only knows German ones; the lobby slot decides about the rail base.
		GameInstance.SetPlayerChosenFaction(bUsesShieldRails ? ERTSFaction::GerStrikeDivision : Profile.Faction);
		GameInstance.SetPlayerCommander(bUsesShieldRails ? ERTSCommander::NoCommander : Profile.Commander);
		GameInstance.SetPlayerTeamColor(RTSLobbyProfile::Colour(Profile));
	}

	void SetDifficulty(URTSGameInstance& GameInstance, const ERTSGameDifficulty Level)
	{
		const int32* const Percentage = GetDefault<URTSGameDifficultySettings>()->DifficultyPercentageByLevel.Find(Level);
		if (not Percentage)
		{
			RTSFunctionLibrary::ReportError(TEXT("LaunchSkirmish: no difficulty percentage for ") + UEnum::GetValueAsString(Level));
			return;
		}
		FRTSGameDifficulty Difficulty;
		Difficulty.DifficultyLevel = Level;
		Difficulty.DifficultyPercentage = *Percentage;
		Difficulty.bIsInitialized = true;
		GameInstance.SetSelectedGameDifficulty(Difficulty);
	}
}

void USkirmishLauncher::OpenSkirmishSetup(const UObject* WorldContextObject)
{
	ReopenSkirmishSetup(WorldContextObject, FText::GetEmpty());
}

void USkirmishLauncher::ReopenSkirmishSetup(const UObject* WorldContextObject, const FText& Notice)
{
	const TArray<USkirmishMapDefinition*> Maps = GetSkirmishMaps();
	if (Maps.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("OpenSkirmishSetup: DA_SkirmishMaps lists no skirmish map."));
		return;
	}
	const FSkirmishMatchSetup Setup = GetLobbyStartSetup(WorldContextObject, Maps);
	APlayerController* const Player = UGameplayStatics::GetPlayerController(WorldContextObject, 0);
	constexpr bool bCanOpenToLan = true;
	UW_SkirmishLobby* const Lobby = UW_SkirmishLobby::Show(Player, Maps, Setup, bCanOpenToLan);
	if (not IsValid(Lobby))
	{
		RTSFunctionLibrary::ReportError(TEXT("OpenSkirmishSetup: could not create the skirmish lobby."));
		return;
	}
	Lobby->ShowNotice(Notice);
}

void USkirmishLauncher::RememberSetup(const UObject* WorldContextObject, const FSkirmishMatchSetup& Setup,
                                      const ERTSGameDifficulty Difficulty, const ERTSVehicleBalance Balance)
{
	URTSGameInstance* const GameInstance = FRTS_Statics::GetRTSGameInstance(WorldContextObject);
	if (not IsValid(GameInstance))
	{
		return;
	}
	GameInstance->SetSkirmishMatchSetup(Setup);
	GameInstance->DeactivateSkirmishMatch();
	SkirmishLauncherPrivate::SetDifficulty(*GameInstance, Difficulty);
	GameInstance->SetVehicleBalance(Balance);
}

bool USkirmishLauncher::LaunchSkirmish(const UObject* WorldContextObject, const FSkirmishMatchSetup& Setup,
                                       const ERTSGameDifficulty Difficulty, const ERTSVehicleBalance Balance)
{
	URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(WorldContextObject);
	const USkirmishMapDefinition* Map = Setup.MapDefinition.LoadSynchronous();
	if (not IsValid(GameInstance) || not IsValid(Map))
	{
		RTSFunctionLibrary::ReportError(TEXT("LaunchSkirmish: no RTS game instance or no map definition."));
		return false;
	}
	TArray<FSkirmishResolvedPlayer> Players;
	FText Error;
	if (not Setup.Resolve(Map->StartPositions.Num(), Players, Error))
	{
		RTSFunctionLibrary::ReportError(TEXT("LaunchSkirmish: ") + Error.ToString());
		return false;
	}
	FSkirmishMatchSetup Stored = Setup;
	Stored.MapPackageName = Map->Map.ToSoftObjectPath().GetLongPackageName();
	GameInstance->SetSkirmishMatchSetup(Stored);
	GameInstance->ResetPreGameLaunchRequest();
	SkirmishLauncherPrivate::SetArmy(*GameInstance, Setup.Slots[Setup.GetHumanSlotIndex()].bHumanUsesShieldRails);
	SkirmishLauncherPrivate::SetDifficulty(*GameInstance, Difficulty);
	GameInstance->SetVehicleBalance(Balance);
	UE_LOG(LogSkirmishLauncher, Display, TEXT("RTS_SKIRMISH_MENU launch map=%s players=%d match=%s"),
	       *Stored.MapPackageName, Players.Num(), *FSkirmishMatchSetup::GetMatchLabel(Players).ToString());
	UGameplayStatics::OpenLevelBySoftObjectPtr(WorldContextObject, Map->Map);
	return true;
}

TArray<USkirmishMapDefinition*> USkirmishLauncher::GetShippedMaps()
{
	TArray<USkirmishMapDefinition*> Maps;
	const USkirmishMapCatalog* Catalog = LoadObject<USkirmishMapCatalog>(nullptr, SkirmishLauncherConstants::MapCatalogPath);
	if (not IsValid(Catalog))
	{
		return Maps;
	}
	for (USkirmishMapDefinition* Map : Catalog->Maps)
	{
		if (IsValid(Map) && not Map->Map.IsNull() && Map->GetMaxPlayers() >= 2)
		{
			Maps.Add(Map);
		}
	}
	return Maps;
}

TArray<USkirmishMapDefinition*> USkirmishLauncher::GetSkirmishMaps()
{
	TArray<USkirmishMapDefinition*> Maps = GetShippedMaps();
	UWorldBuilderCustomMaps::AppendSkirmishMaps(Maps);
	return Maps;
}

FSkirmishMatchSetup USkirmishLauncher::GetLobbyStartSetup(const UObject* WorldContextObject,
                                                          const TArray<USkirmishMapDefinition*>& Maps)
{
	const URTSGameInstance* GameInstance = FRTS_Statics::GetRTSGameInstance(WorldContextObject);
	if (IsValid(GameInstance))
	{
		const FSkirmishMatchSetup& Last = GameInstance->GetSkirmishMatchSetup();
		const USkirmishMapDefinition* LastMap = Last.MapDefinition.Get();
		if (not LastMap)
		{
			LastMap = Last.MapDefinition.LoadSynchronous();
		}
		const bool bListed = Maps.ContainsByPredicate([LastMap](const USkirmishMapDefinition* Map) { return Map == LastMap; });
		if (IsValid(LastMap) && bListed && Last.Slots.Num() == LastMap->GetMaxPlayers())
		{
			FSkirmishMatchSetup Setup = Last;
			Setup.RandomSeed = FMath::Rand();
			return Setup;
		}
	}
	return Maps[0]->MakeDefaultSetup();
}
