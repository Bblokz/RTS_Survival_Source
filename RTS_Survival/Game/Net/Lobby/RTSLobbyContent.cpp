#include "RTSCoopMatchSetup.h"
#include "Engine/DataTable.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/CommanderSettings.h"
#include "RTS_Survival/Units/Variants/UnitVariantSettings.h"
#include "RTS_Survival/Units/Variants/UnitVariantDataAsset.h"

namespace RTSLobby
{
	static bool HasCard(const UDataTable& Table, const ERTSCard Card)
	{
		const FString Key = StaticEnum<ERTSCard>()->GetNameStringByValue(int64(Card));
		return Table.GetRowMap().Contains(FName(*Key));
	}

	static bool Resolve(const FRTSCoopChoices& Choices, const UDataTable& Table, const UUnitVariantDataAsset& Variants)
	{
		const auto* const Commander = UCommanderSettings::Get()->CommanderSettingsByType.Find(Choices.Commander);
		for (const auto& Entry : Choices.Variants)
		{
			if (not Variants.GetIsVariantImplemented(Entry.Unit, Entry.Variant)
				|| Variants.FindVariantClass(Entry.Unit, Entry.Variant).IsNull())
			{
				return false;
			}
		}
		return Commander && Commander->GlobalAbilities.Num() == RTSCommanderConstants::AbilitySlotsPerCommander
			&& HasCard(Table, Choices.Support) && HasCard(Table, Choices.Armour);
	}
}

bool FRTSCoopShared::Installed() const
{
	return FPackageName::DoesPackageExist(Package()) && (Map != ERTSCoopMap::Custom || Custom.GetIsInstalled());
}

bool FRTSCoopMatchSetup::HasContent() const
{
	if (not Legal() || not Shared.Installed())
	{
		return false;
	}
	constexpr auto Cards = TEXT("/Game/RTS_Survival/Blueprints/CardSystem/ProfileCardUI/Cards/DT_RTSCards.DT_RTSCards");
	const auto* const Variants = UUnitVariantSettings::Get()->LoadVariantDataAsset();
	const auto* const Table = LoadObject<UDataTable>(nullptr, Cards, nullptr, LOAD_NoWarn);
	return IsValid(Variants) && IsValid(Table) && RTSLobby::Resolve(Host.Choices, *Table, *Variants)
		&& RTSLobby::Resolve(Guest.Choices, *Table, *Variants);
}
