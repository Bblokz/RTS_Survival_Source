// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishLauncher.h"

#include "Blueprint/UserWidget.h"
// RTS_Statics pulls in RTSDamageTypes.h, which needs UDamageType declared first when this file compiles alone.
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCustomMaps.h"
#include "SkirmishMapDefinition.h"
#include "UI/W_SkirmishSetupMenu.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkirmishLauncher, Log, All);

namespace SkirmishLauncherConstants
{
	const TCHAR* FactionSelectionMap = TEXT("/Game/RTS_Survival/FactionSelection/RTS_FactionSelection");
	const TCHAR* MapCatalogPath = TEXT("/Game/RTS_Survival/Skirmish/DA_SkirmishMaps.DA_SkirmishMaps");
	constexpr int32 SetupMenuZOrder = 50;
}

void USkirmishLauncher::OpenSkirmishSetup(const UObject* WorldContextObject)
{
	const TArray<USkirmishMapDefinition*> Maps = GetSkirmishMaps();
	if (Maps.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("OpenSkirmishSetup: DA_SkirmishMaps lists no skirmish map."));
		return;
	}
	const FSkirmishMatchSetup Setup = GetLobbyStartSetup(WorldContextObject, Maps);
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(WorldContextObject, 0);
	UW_SkirmishSetupMenu* Menu = IsValid(PlayerController)
		                             ? CreateWidget<UW_SkirmishSetupMenu>(PlayerController, UW_SkirmishSetupMenu::StaticClass())
		                             : nullptr;
	if (not IsValid(Menu))
	{
		RTSFunctionLibrary::ReportError(TEXT("OpenSkirmishSetup: could not create the skirmish lobby."));
		return;
	}
	Menu->AddToViewport(SkirmishLauncherConstants::SetupMenuZOrder);
	Menu->InitSetupMenu(Maps, Setup);
}

bool USkirmishLauncher::LaunchSkirmish(const UObject* WorldContextObject, const FSkirmishMatchSetup& Setup)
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
	GameInstance->SetPreGameLaunchRequest(ERTSPreGameSetupFlow::FactionAndDifficulty, Map->Map);
	GameInstance->SetAllowUnitVariantSelection(true);
	UE_LOG(LogSkirmishLauncher, Display, TEXT("RTS_SKIRMISH_MENU launch map=%s players=%d match=%s"),
	       *Stored.MapPackageName, Players.Num(), *FSkirmishMatchSetup::GetMatchLabel(Players).ToString());
	UGameplayStatics::OpenLevel(WorldContextObject, FName(SkirmishLauncherConstants::FactionSelectionMap));
	return true;
}

TArray<USkirmishMapDefinition*> USkirmishLauncher::GetSkirmishMaps()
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
	UWorldBuilderCustomMaps::AppendSkirmishMaps(Maps);
	return Maps;
}

FString USkirmishLauncher::GetFactionSelectionMapShortName()
{
	return FPackageName::GetShortName(SkirmishLauncherConstants::FactionSelectionMap);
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
