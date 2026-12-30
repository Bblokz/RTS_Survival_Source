// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Texture2D.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/ExperienceLevelBehaviour/DefenseExperienceBehaviour.h"
#include "RTS_Survival/Behaviours/Icons/BehaviourIconStyleDataAsset.h"
#include "RTS_Survival/Behaviours/ProjectSettings/BehaviourButtonSettings.h"
#include "RTS_Survival/Behaviours/UI/BehaviourUIData.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"

namespace BehaviourSovietIconTests
{
	bool GetUsesSovietIcons(const EAllUnitType UnitType, const ETankSubtype Tank, const ESquadSubtype Squad)
	{
		AActor* const Unit = NewObject<AActor>(GetTransientPackage());
		URTSComponent* const Identity = NewObject<URTSComponent>(Unit);
		Unit->AddOwnedComponent(Identity);
		Identity->SetUnitType(UnitType);
		Identity->SetUnitSubtype(ENomadicSubtype::Nomadic_None, Tank, Squad);
		Unit->AddOwnedComponent(NewObject<URTSExperienceComp>(Unit));
		UBehaviourComp* const Behaviours = NewObject<UBehaviourComp>(Unit);
		Unit->AddOwnedComponent(Behaviours);
		UBehaviour* const Rank = NewObject<UDefenseExperienceLvl1Behaviour>(Behaviours);
		Rank->InitializeBehaviour(Behaviours);
		return Rank->GetUIData().bUsesSovietRankIcons;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBehaviourSovietRankIconsTest, "RTS.Veterancy.Icons.Behaviours",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBehaviourSovietRankIconsTest::RunTest(const FString& Parameters)
{
	using namespace BehaviourSovietIconTests;
	TestTrue(TEXT("T-34/76 is Soviet"), GetUsesSovietIcons(
		         EAllUnitType::UNType_Tank, ETankSubtype::Tank_T34_76, ESquadSubtype::Squad_None));
	TestTrue(TEXT("Mosin squad is Soviet"), GetUsesSovietIcons(
		         EAllUnitType::UNType_Squad, ETankSubtype::Tank_None, ESquadSubtype::Squad_Rus_Mosin));
	TestFalse(TEXT("Panther is German"), GetUsesSovietIcons(
		          EAllUnitType::UNType_Tank, ETankSubtype::Tank_PantherG, ESquadSubtype::Squad_None));

	const UBehaviourButtonSettings* const Settings = UBehaviourButtonSettings::Get();
	// The level 5 infantry medal is the vehicle one, as in DT_VeterancyIcons.
	const TMap<EBehaviourIcon, FString> SovietTextures =
	{
		{EBehaviourIcon::TankVeterancy1, TEXT("T_Rus_Rank_1")}, {EBehaviourIcon::TankVeterancy2, TEXT("T_Rus_Rank_2")},
		{EBehaviourIcon::TankVeterancy3, TEXT("T_Rus_Rank_3")}, {EBehaviourIcon::TankVeterancy4, TEXT("T_Rus_Rank_4")},
		{EBehaviourIcon::TankVeterancy5, TEXT("T_Rus_Rank_5")},
		{EBehaviourIcon::InfVeterancy1, TEXT("T_Rus_InfantryRank_1")},
		{EBehaviourIcon::InfVeterancy2, TEXT("T_Rus_InfantryRank_2")},
		{EBehaviourIcon::InfVeterancy3, TEXT("T_Rus_InfantryRank_3")},
		{EBehaviourIcon::InfVeterancy4, TEXT("T_Rus_InfantryRank_4")},
		{EBehaviourIcon::InfVeterancy5, TEXT("T_Rus_Rank_5")},
	};
	for (const TPair<EBehaviourIcon, FString>& Expected : SovietTextures)
	{
		const FBehaviourIconWidgetStyle* const Style = Settings->FindSovietIconStyle(Expected.Key);
		TestEqual(UEnum::GetValueAsString(Expected.Key), Style ? GetNameSafe(Style->IconTexture) : FString(), Expected.Value);
	}
	TestNull(TEXT("Other behaviours keep the shared icon"), Settings->FindSovietIconStyle(EBehaviourIcon::Repairing));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
