#include "SkirmishLobbyTestLaunch.h"

#if RTS_WITH_MAP_TESTS
#include "Misc/PackageName.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

const USkirmishMapDefinition* SkirmishLobbyTestLaunch::FindMapDefinition(const FString& MapShortName)
{
	const TArray<USkirmishMapDefinition*> Maps = USkirmishLauncher::GetSkirmishMaps();
	USkirmishMapDefinition* const* Found = Maps.FindByPredicate(
		[&MapShortName](const USkirmishMapDefinition* Definition)
		{
			return IsValid(Definition)
				&& FPackageName::GetShortName(Definition->Map.ToSoftObjectPath().GetLongPackageName())
				.Equals(MapShortName, ESearchCase::IgnoreCase);
		});
	if (Found)
	{
		return *Found;
	}
	const FString DefinitionBesideMap = FString::Printf(
		TEXT("/Game/RTS_Survival/Maps/Skirmish/%s/DA_%s_Skirmish.DA_%s_Skirmish"), *MapShortName, *MapShortName,
		*MapShortName);
	// Not every map has one: a plain LoadObject would report the missing asset as an error.
	if (not FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(DefinitionBesideMap)))
	{
		return nullptr;
	}
	return LoadObject<USkirmishMapDefinition>(nullptr, *DefinitionBesideMap);
}

bool SkirmishLobbyTestLaunch::TryStoreLobbySetup(const UObject& WorldContext, const USkirmishMapDefinition& Definition,
	const ESkirmishPersonality Personality, FString& OutMapPackageName, const bool bUseShieldRails)
{
	URTSGameInstance* const GameInstance = FRTS_Statics::GetRTSGameInstance(&WorldContext);
	if (not IsValid(GameInstance))
	{
		return false;
	}
	FSkirmishMatchSetup Setup = Definition.MakeDefaultSetup();
	for (FSkirmishSlotSetup& Slot : Setup.Slots)
	{
		if (Slot.Occupant == ESkirmishSlotOccupant::AI)
		{
			Slot.AIFaction = bUseShieldRails ? ESkirmishAIFaction::SovietShieldRails : ESkirmishAIFaction::Soviet;
			Slot.Personality = Personality;
			Slot.BuildFocus = ESkirmishBuildFocus::Normal;
		}
	}
	GameInstance->SetSkirmishMatchSetup(Setup);
	OutMapPackageName = Setup.MapPackageName;
	return true;
}
#endif
