#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR && WITH_EDITORONLY_DATA

#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeCatalog.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/UI/PDMergePanel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeImportedTable, "RTS.PDMerge.Content.ImportedTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeImportedTable::RunTest(const FString& /*Parameters*/)
{
	const UDataTable* Table = LoadObject<UDataTable>(nullptr, PDMerge::Catalog::AssetPath, nullptr, LOAD_NoWarn);
	if (not TestNotNull(PDMerge::Catalog::AssetPath, Table))
	{
		return false;
	}
	PDMerge::Catalog::FResolved Rules;
	Rules.Load(Table, true);
	FPDMergeSettings RamSettings;
	FPDMergeSettings Walker;
	TestTrue(TEXT("Imported Ram delivery resolves to Breach fan"),
		Rules.Get(PDMerge::Ram, RamSettings) && RamSettings.Shape == EPDGiftShape::Fan);
	TestTrue(TEXT("Imported Walker delivery resolves to Tripwire"),
		Rules.Get(PDMerge::QuillWalker, Walker) && Walker.Shape == EPDGiftShape::Wire);
	AddInfo(FString::Printf(TEXT("DT_PDMerge digest=%08x rows=%d"), Rules.GetDigest(), Table->GetRowNames().Num()));
	return not HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergeImportedCards, "RTS.PDMerge.Content.ImportedCards",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDMergeImportedCards::RunTest(const FString& /*Parameters*/)
{
	using PDMergeUI::EIconMark;
	const auto CheckIcon = [this](const TCHAR* Name, const EPDGiftShape Shape, const EIconMark Mark)
	{
		const EAbilityID Ability = Shape == EPDGiftShape::None ? EAbilityID::IdPDMerge : EAbilityID::IdPDGift;
		const UTexture2D* Icon = PDMergeUI::CardIcon(Ability, Shape, Mark);
		if (TestNotNull(Name, Icon))
		{
			TestEqual(Name, Icon->GetName(), FString(Name));
			TestTrue(FString::Printf(TEXT("%s has a 128 px square UI source"), Name),
				Icon->LODGroup == TEXTUREGROUP_UI && Icon->Source.IsValid()
				&& Icon->Source.GetSizeX() == 128 && Icon->Source.GetSizeY() == 128);
		}
	};
	CheckIcon(TEXT("T_PDMerge_Merge"), EPDGiftShape::None, EIconMark::Ordinary);
	CheckIcon(TEXT("T_PDMerge_Barred"), EPDGiftShape::None, EIconMark::Barred);
	CheckIcon(TEXT("T_PDMerge_BreachFan"), EPDGiftShape::Fan, EIconMark::Ordinary);
	CheckIcon(TEXT("T_PDMerge_BreachFan_Trial"), EPDGiftShape::Fan, EIconMark::Trial);
	CheckIcon(TEXT("T_PDMerge_BreachFan_Spent"), EPDGiftShape::Fan, EIconMark::Spent);
	CheckIcon(TEXT("T_PDMerge_Tripwire"), EPDGiftShape::Wire, EIconMark::Ordinary);
	CheckIcon(TEXT("T_PDMerge_Tripwire_Trial"), EPDGiftShape::Wire, EIconMark::Trial);
	CheckIcon(TEXT("T_PDMerge_Tripwire_Spent"), EPDGiftShape::Wire, EIconMark::Spent);
	return not HasAnyErrors();
}

#endif
