// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Sound/SoundWave.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/DataTable.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpVatLoop/BxpVatLoopMeshes.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailDepot.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailMenus.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/Works/ShieldRailWorksClock.h"
#include "RTS_Survival/Buildings/ShieldRail/Works/ShieldRailWorksComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Works/ShieldRailWorksSettings.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutDataAsset.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"

namespace ShieldRailWorksTests
{
	using EBuilding = EBuildingExpansionType;
	constexpr EBuilding Types[] = {EBuilding::BTX_RusRailGunWorks, EBuilding::BTX_RusRailGuardsHouse};
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** @return Every unit the game can spawn, as text: "(SquadSubtype=Name,UnitClass=...)". */
	FString DescribeSpawner()
	{
		const UClass* Class = Cast<UClass>(FSoftObjectPath(TEXT(
			"/Game/RTS_Survival/Blueprints/Player/RTS_BP_RTSAsyncSpawner.RTS_BP_RTSAsyncSpawner_C")).TryLoad());
		FString Text;
		if (not IsValid(Class))
		{
			return Text;
		}
		const UObject* Spawner = Class->GetDefaultObject();
		for (TFieldIterator<FArrayProperty> Property(Class); Property; ++Property)
		{
			Property->ExportTextItem_Direct(Text, Property->ContainerPtrToValuePtr<void>(Spawner), nullptr, nullptr, PPF_None);
		}
		return Text;
	}

	/** @return The name of the unit in a slot of a menu; empty for an empty slot. */
	FString GetUnitName(const FTrainingLayoutSlot& Slot)
	{
		if (Slot.UnitType == EAllUnitType::UNType_Squad)
		{
			return StaticEnum<ESquadSubtype>()->GetNameStringByValue(static_cast<int64>(Slot.SquadSubtype));
		}
		if (Slot.UnitType == EAllUnitType::UNType_Tank)
		{
			return StaticEnum<ETankSubtype>()->GetNameStringByValue(static_cast<int64>(Slot.TankSubtype));
		}
		return FString();
	}

	/** @return The machines that move only at work, as the Blueprint has them. */
	TArray<const UStaticMeshComponent*> FindMachines(const FShieldRailBuilding& Building)
	{
		TArray<const UStaticMeshComponent*> Machines;
		const UBlueprintGeneratedClass* Class =
			Cast<UBlueprintGeneratedClass>(FSoftObjectPath(Building.GetClassPath()).TryLoad());
		if (not IsValid(Class) || not IsValid(Class->SimpleConstructionScript))
		{
			return Machines;
		}
		for (const USCS_Node* Node : Class->SimpleConstructionScript->GetAllNodes())
		{
			const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Node->ComponentTemplate);
			if (IsValid(Mesh) && Mesh->ComponentHasTag(ShieldRailWorks::WorkTag))
			{
				Machines.Add(Mesh);
			}
		}
		return Machines;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShieldRailWorksClockTest, "RTS.ShieldRail.Works.Clock", ShieldRailWorksTests::Flags)

bool FShieldRailWorksClockTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailWorksClock;
	constexpr float Loop = 24.f;
	// Began at 100: a quarter of the loop later it is stopped, and much later it goes on.
	const float Stopped = Stop(100.f, 106.0, Loop);
	TestTrue(TEXT("It stands still"), Stopped < 0.f);
	TestEqual(TEXT("Where it was"), GetPhase(Stopped, 500.0, Loop), 0.25f, 0.001f);
	TestEqual(TEXT("Stopping twice changes nothing"), Stop(Stopped, 300.0, Loop), Stopped);
	const float Runs = Run(Stopped, 500.0, Loop);
	TestEqual(TEXT("It goes on from there"), GetPhase(Runs, 500.0, Loop), 0.25f, 0.001f);
	TestEqual(TEXT("And moves"), GetPhase(Runs, 506.0, Loop), 0.5f, 0.001f);
	TestEqual(TEXT("Running on changes nothing"), Run(Runs, 510.0, Loop), Runs);
	TestEqual(TEXT("At the first moment it is at the start"), GetPhase(Stop(100.f, 100.0, Loop), 0.0, Loop), 0.f, 0.001f);
	TestTrue(TEXT("Never before the world began"), Run(-1.9f, 1.0, Loop) >= 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShieldRailWorksMenuTest, "RTS.ShieldRail.Works.Menus", ShieldRailWorksTests::Flags)

bool FShieldRailWorksMenuTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Saved number of the Gun Works"), static_cast<int32>(EBuildingExpansionType::BTX_RusRailGunWorks), 155);
	TestEqual(TEXT("Saved number of the Guards House"),
	          static_cast<int32>(EBuildingExpansionType::BTX_RusRailGuardsHouse), 156);
	const TArray<EBuildingExpansionType> Entries = ShieldRailMenus::GetDepotEntries();
	const FIntPoint MostStored(1000, 500);
	for (const EBuildingExpansionType Type : ShieldRailWorksTests::Types)
	{
		const FString Name = Global_GetBxpTypeEnumAsString(Type);
		TestTrue(*(Name + TEXT(" is sold")), Entries.Contains(Type));
		TestTrue(*(Name + TEXT(" is a building")), ShieldRailDepot::GetItem(Type) == EShieldRailDepotItem::Building);
		TMap<ERTSResourceType, int32> Costs;
		TestTrue(*(Name + TEXT(" has a price")), ShieldRailDepot::TryGetCosts(Type, Costs));
		TestTrue(*(Name + TEXT(" fits in the storage")),
		         Costs.FindRef(ERTSResourceType::Resource_Radixite) <= MostStored.X &&
		         Costs.FindRef(ERTSResourceType::Resource_Metal) <= MostStored.Y);
		TestNotNull(*(Name + TEXT(" needs something first")), ShieldRailMenus::CreateRequirement(
			            FTrainingOption(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Type)), GetTransientPackage()));
		const FTrainingLayoutBuilding* Menu = ShieldRailMenus::FindProductionLayout(Type);
		if (not TestNotNull(*(Name + TEXT(" trains")), Menu))
		{
			continue;
		}
		TestTrue(*(Name + TEXT(" has five units or more")), Menu->SubSections[0].Slots.FilterByPredicate(
			         [](const FTrainingLayoutSlot& Slot) { return Slot.UnitType != EAllUnitType::UNType_None; }).Num() >= 5);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShieldRailWorksUnitsTest, "RTS.ShieldRail.Works.Units", ShieldRailWorksTests::Flags)

bool FShieldRailWorksUnitsTest::RunTest(const FString& Parameters)
{
	const FString Spawner = ShieldRailWorksTests::DescribeSpawner();
	const UDataTable* Texts = LoadObject<UDataTable>(
		nullptr, TEXT("/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/UI/DT_ShieldRailTrainingOptions"));
	if (not TestNotNull(TEXT("Texts of the menus"), Texts))
	{
		return false;
	}
	for (const EBuildingExpansionType Type : ShieldRailWorksTests::Types)
	{
		TestTrue(*(Global_GetBxpTypeEnumAsString(Type) + TEXT(" has a text")),
		         Texts->GetRowMap().Contains(FName(TEXT("Train_") + Global_GetBxpTypeEnumAsString(Type))));
		for (const FTrainingLayoutSubSection& Tab : ShieldRailMenus::FindProductionLayout(Type)->SubSections)
		{
			for (const FTrainingLayoutSlot& Slot : Tab.Slots)
			{
				const FString Unit = ShieldRailWorksTests::GetUnitName(Slot);
				TestTrue(*(Unit + TEXT(" can be spawned")),
				         Unit.IsEmpty() || Spawner.Contains(TEXT("Subtype=") + Unit + TEXT(",")));
				TestTrue(*(Unit + TEXT(" has a text and a picture")),
				         Unit.IsEmpty() || Texts->GetRowMap().Contains(FName(TEXT("Train_") + Unit)));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShieldRailWorksAssetsTest, "RTS.ShieldRail.Works.Assets", ShieldRailWorksTests::Flags)

bool FShieldRailWorksAssetsTest::RunTest(const FString& Parameters)
{
	const UShieldRailWorksSettings& Settings = *GetDefault<UShieldRailWorksSettings>();
	const TArray<FSoftObjectPath> Listed = GetDefault<UShieldRailSettings>()->GetAssets();
	for (const FSoftObjectPath& Path : Settings.GetAssets())
	{
		TestNotNull(*Path.ToString(), Path.TryLoad());
		TestTrue(*(Path.ToString() + TEXT(" is in the list of the rail base")), Listed.Contains(Path));
	}
	for (const EBuildingExpansionType Type : ShieldRailWorksTests::Types)
	{
		const FString Name = Global_GetBxpTypeEnumAsString(Type);
		const FShieldRailWorksDesign* Design = Settings.FindDesign(Type);
		const FShieldRailBuilding* Building = ShieldRailBuildings::Find(Type);
		if (not TestNotNull(*(Name + TEXT(" has a design")), Design) || not TestNotNull(*(Name + TEXT(" has a place")), Building))
		{
			continue;
		}
		const USoundWave* Sound = Cast<USoundWave>(Design->WorkSound.LoadSynchronous());
		TestTrue(*(Name + TEXT(" sounds as long as it moves")),
		         IsValid(Sound) && FMath::IsNearlyEqual(Sound->Duration, Design->WorkSeconds, 0.01f) && Sound->bLooping);
		const TArray<const UStaticMeshComponent*> Machines = ShieldRailWorksTests::FindMachines(*Building);
		TestEqual(*(Name + TEXT(" has its machines")), Machines.Num(), 1);
		for (const UStaticMeshComponent* Machine : Machines)
		{
			TestTrue(*(Name + TEXT(" is shown by the building")), Machine->ComponentHasTag(BxpVatLoopPrimitiveData::ComponentTag));
			float Seconds = 0.f;
			const UMaterialInterface* Material = Machine->GetMaterial(0);
			TestTrue(*(Name + TEXT(" has a loop")), IsValid(Material) && Material->GetScalarParameterValue(
				         FHashedMaterialParameterInfo(FName(BxpVatLoopPrimitiveData::LoopSecondsParameter)), Seconds));
			TestEqual(*(Name + TEXT(" counts the same seconds")), Seconds, Design->WorkSeconds, 0.01f);
		}
	}
	return true;
}

#endif
