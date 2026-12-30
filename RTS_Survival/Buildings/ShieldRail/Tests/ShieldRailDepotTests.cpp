// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailCarQueue.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailDepot.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailMenus.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutDataAsset.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Requirement/RTSRequirement.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

using EBuilding = EBuildingExpansionType;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailDepotMenuTest, "RTS.ShieldRail.Depot.Menu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailDepotMenuTest::RunTest(const FString& Parameters)
{
	const FTrainingLayoutBuilding& Menu = ShieldRailMenus::GetHeadquartersLayout();
	TestEqual(TEXT("Tabs"), Menu.SubSections.Num(), 5);
	TestFalse(TEXT("This side has no cards"), Menu.bRequiresUnitCards);
	for (const FTrainingLayoutSubSection& Tab : Menu.SubSections)
	{
		TestEqual(*FString::Printf(TEXT("Slots of %s"), *Tab.DisplayName.ToString()), Tab.Slots.Num(),
		          TrainingLayoutConstants::SlotsPerSubSection);
	}
	for (const EBuilding Building : {EBuilding::BTX_RusBarracks, EBuilding::BTX_RusFactory, EBuilding::BTX_RusAssemblyYard})
	{
		const FTrainingLayoutBuilding* Production = ShieldRailMenus::FindProductionLayout(Building);
		TestTrue(TEXT("The building trains something"), Production != nullptr && not Production->SubSections.IsEmpty());
	}
	TestNull(TEXT("A refinery trains nothing"), ShieldRailMenus::FindProductionLayout(EBuilding::BTX_RusIndustrialRefinery));
	const TArray<EBuilding> Entries = ShieldRailMenus::GetDepotEntries();
	TestTrue(TEXT("The empty plate is sold"), Entries.Contains(EBuilding::BTX_RusRailPlate));
	TestFalse(TEXT("The wire line keeps its own entry"), Entries.Contains(EBuilding::BTX_GerBarbedWireLine));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailDepotItemsTest, "RTS.ShieldRail.Depot.Items",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailDepotItemsTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Barracks"), ShieldRailDepot::GetItem(EBuilding::BTX_RusBarracks) == EShieldRailDepotItem::Building);
	TestTrue(TEXT("Plate"), ShieldRailDepot::GetItem(EBuilding::BTX_RusRailPlate) == EShieldRailDepotItem::Plate);
	TestTrue(TEXT("Track"), ShieldRailDepot::GetItem(EBuilding::BTX_RusRailTrack) == EShieldRailDepotItem::Track);
	TestTrue(TEXT("Gun"), ShieldRailDepot::GetItem(EBuilding::BTX_RusRailGunCarAuto) == EShieldRailDepotItem::GunCar);
	// These keep the placement they have.
	TestTrue(TEXT("Pit"), ShieldRailDepot::GetItem(EBuilding::BTX_RusDShKPit) == EShieldRailDepotItem::None);
	TestTrue(TEXT("Wire"), ShieldRailDepot::GetItem(EBuilding::BTX_GerBarbedWireLine) == EShieldRailDepotItem::None);
	for (const EBuilding Type : {
		     EBuilding::BTX_RusRailPlate, EBuilding::BTX_RusRailTrack, EBuilding::BTX_RusRailGunCar50MM,
		     EBuilding::BTX_RusRailGunCarAuto, EBuilding::BTX_RusRailGunCar100MM, EBuilding::BTX_RusRailPassingBay,
		     EBuilding::BTX_RusRailSiding
	     })
	{
		TMap<ERTSResourceType, int32> Costs;
		TestTrue(TEXT("It has a price"), ShieldRailDepot::TryGetCosts(Type, Costs));
		TestTrue(TEXT("It costs metal"), Costs.FindRef(ERTSResourceType::Resource_Metal) > 0);
	}
	TMap<ERTSResourceType, int32> German;
	TestFalse(TEXT("Prices of others stay"), ShieldRailDepot::TryGetCosts(EBuilding::BTX_GerPak40Pit, German));
	const FShieldRailBuilding& Plate = ShieldRailBuildings::GetEmptyPlate();
	TestTrue(TEXT("An empty plate has room"), Plate.GetActorLocation(FVector2D(500.0, 0.0), 0.0).X != 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailCarQueueTest, "RTS.ShieldRail.Depot.CarQueue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailCarQueueTest::RunTest(const FString& Parameters)
{
	const auto MakeOption = [](const EBuilding Building)
	{
		return FTrainingOption(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Building));
	};
	for (const EBuilding Car : {
		     EBuilding::BTX_RusRailGunCar50MM, EBuilding::BTX_RusRailGunCarAuto, EBuilding::BTX_RusRailGunCar100MM,
		     EBuilding::BTX_RusRailDropCart, EBuilding::BTX_RusRailWheelCart, EBuilding::BTX_RusRailShellCart
	     })
	{
		TestTrue(TEXT("Cars wait in the queue"), ShieldRailCarQueue::GetIsCar(MakeOption(Car)));
		TestTrue(TEXT("They take time"), ShieldRailDepot::GetBuildSeconds(Car) >= 3.f);
	}
	TestFalse(TEXT("A bay has a place"), ShieldRailCarQueue::GetIsCar(MakeOption(EBuilding::BTX_RusRailRepairBay)));
	TestFalse(TEXT("Track is laid"), ShieldRailCarQueue::GetIsCar(MakeOption(EBuilding::BTX_RusRailTrack)));
	TestFalse(TEXT("A pit is placed"), ShieldRailCarQueue::GetIsCar(MakeOption(EBuilding::BTX_RusDShKPit)));
	// Subtypes of different kinds share their numbers.
	TestFalse(TEXT("A tank is no car"), ShieldRailCarQueue::GetIsCar(FTrainingOption(
		          EAllUnitType::UNType_Tank, static_cast<uint8>(EBuilding::BTX_RusRailGunCar50MM))));
	const TMap<FTrainingOption, int32> Queue = {
		{MakeOption(EBuilding::BTX_RusRailGunCar50MM), 2}, {MakeOption(EBuilding::BTX_RusRailGunCar100MM), 1},
		{MakeOption(EBuilding::BTX_RusRailDropCart), 1}, {MakeOption(EBuilding::BTX_RusRailWheelCart), 0}
	};
	TestEqual(TEXT("All guns share a limit"), ShieldRailCarQueue::CountQueued(Queue, EShieldRailDepotItem::GunCar), 3);
	TestEqual(TEXT("Carts have their own"), ShieldRailCarQueue::CountQueued(Queue, EShieldRailDepotItem::DropCart), 1);
	TestEqual(TEXT("None queued"), ShieldRailCarQueue::CountQueued(Queue, EShieldRailDepotItem::WheelCart), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailDepotRequirementsTest, "RTS.ShieldRail.Depot.Requirements",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailDepotRequirementsTest::RunTest(const FString& Parameters)
{
	const auto Needs = [](const EAllUnitType Type, const uint8 Subtype)
	{
		return ShieldRailMenus::CreateRequirement(FTrainingOption(Type, Subtype), GetTransientPackage()) != nullptr;
	};
	const auto BuildingNeeds = [&Needs](const EBuilding Building)
	{
		return Needs(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Building));
	};
	TestFalse(TEXT("Barracks come first"), BuildingNeeds(EBuilding::BTX_RusBarracks));
	TestFalse(TEXT("So does the refinery"), BuildingNeeds(EBuilding::BTX_RusIndustrialRefinery));
	TestTrue(TEXT("The factory needs barracks"), BuildingNeeds(EBuilding::BTX_RusFactory));
	TestTrue(TEXT("The heavy gun needs a factory"), BuildingNeeds(EBuilding::BTX_RusRailGunCar100MM));
	TestTrue(TEXT("T-34/85"), Needs(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T34_85)));
	TestFalse(TEXT("T-34/76"), Needs(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_T34_76)));
	// Subtypes of different kinds share their numbers.
	TestFalse(TEXT("A tank is no factory"),
	          Needs(EAllUnitType::UNType_Tank, static_cast<uint8>(EBuilding::BTX_RusFactory)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailHumanSideTest, "RTS.ShieldRail.Depot.LobbySide",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailHumanSideTest::RunTest(const FString& Parameters)
{
	FSkirmishMatchSetup Setup;
	Setup.Slots.SetNum(2);
	Setup.Slots[0].Occupant = ESkirmishSlotOccupant::Human;
	Setup.Slots[1].Occupant = ESkirmishSlotOccupant::AI;
	Setup.Slots[1].AIFaction = ESkirmishAIFaction::Soviet;
	for (const bool bUsesRails : {false, true})
	{
		Setup.Slots[0].bHumanUsesShieldRails = bUsesRails;
		TArray<FSkirmishResolvedPlayer> Players;
		FText Error;
		if (not TestTrue(TEXT("The setup is a match"), Setup.Resolve(2, Players, Error)))
		{
			return false;
		}
		TestEqual(TEXT("The human gets what was picked"), Players[0].bUsesShieldRails, bUsesRails);
		TestFalse(TEXT("The AI does not"), Players[1].bUsesShieldRails);
	}
	return true;
}

#endif
