// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "RTS_Survival/Behaviours/Icons/BehaviourIcon.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInType/DigInType.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/ModeAbilityTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGermanDeployEnumKeysTest, "RTS.Units.GermanDeploy.EnumKeys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FGermanDeployEnumKeysTest::RunTest(const FString& Parameters)
{
	// Blueprints store these numbers; a value put in the middle would silently change them.
	TestEqual(TEXT("GerPz3MSkirtScreen"), static_cast<int32>(EDigInType::GerPz3MSkirtScreen), 10);
	TestEqual(TEXT("GerRoadBoltShields"), static_cast<int32>(EDigInType::GerRoadBoltShields), 11);
	TestEqual(TEXT("GerMoebelwagenWalls"), static_cast<int32>(EDigInType::GerMoebelwagenWalls), 12);
	TestEqual(TEXT("GerAssaultDoorsScreen"), static_cast<int32>(EDigInType::GerAssaultDoorsScreen), 13);
	TestEqual(TEXT("GerTentPostScreen"), static_cast<int32>(EDigInType::GerTentPostScreen), 14);
	TestEqual(TEXT("GerSturmtorGate"), static_cast<int32>(EDigInType::GerSturmtorGate), 15);
	TestEqual(TEXT("Sdkfz251HowitzerDeploy"), static_cast<int32>(EModeAbilityType::Sdkfz251HowitzerDeploy), 5);
	TestEqual(TEXT("RollingShields"), static_cast<int32>(EModeAbilityType::RollingShields), 6);
	TestEqual(TEXT("ForwardObserver"), static_cast<int32>(EBehaviourIcon::ForwardObserver), 102);
	TestEqual(TEXT("RailCharge"), static_cast<int32>(EBehaviourIcon::RailCharge), 103);
	TestEqual(TEXT("RailDrumSwap"), static_cast<int32>(EBehaviourIcon::RailDrumSwap), 104);
	TestEqual(TEXT("MinePloughDown"), static_cast<int32>(EBehaviourIcon::MinePloughDown), 105);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
