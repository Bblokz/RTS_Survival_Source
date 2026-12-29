// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Missions/Velbert/Parts/VelbertInfantryRingPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace VelbertInfantryRingTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Own = 1;
	constexpr int32 Enemy = 2;

	FVelbertSoldierFacts MakeSoldier(const int32 Owner)
	{
		FVelbertSoldierFacts Soldier;
		Soldier.Owner = Owner;
		Soldier.bIsAlive = true;
		return Soldier;
	}

	FVelbertInfantryRingSwitches MakeSwitches()
	{
		FVelbertInfantryRingSwitches Switches;
		Switches.Viewer = Own;
		Switches.bIsOn = true;
		return Switches;
	}

	/** A soldier's selection component with its decal, without a soldier. The four looks are only told apart, never drawn. */
	struct FRingBench
	{
		UMaterialInterface* Selected = UMaterial::GetDefaultMaterial(MD_Surface);
		UMaterialInterface* Usual = UMaterial::GetDefaultMaterial(MD_DeferredDecal);
		UMaterialInterface* Quiet = UMaterial::GetDefaultMaterial(MD_PostProcess);
		UMaterialInterface* Hostile = UMaterial::GetDefaultMaterial(MD_LightFunction);
		USelectionComponent* Selection = NewObject<USelectionComponent>();
		UDecalComponent* Decal = NewObject<UDecalComponent>();

		bool Start()
		{
			Selection->UpdateSelectionMaterials(Selected, Usual);
			// Protected; a Blueprint calls it the same way.
			UFunction* const Init = Selection->FindFunction(TEXT("InitSelectionComponent"));
			const FObjectProperty* const Marker = FindFProperty<FObjectProperty>(USelectionComponent::StaticClass(), TEXT("HostileMarkerMaterial"));
			if (Init == nullptr || Marker == nullptr)
			{
				return false;
			}
			Marker->SetObjectPropertyValue_InContainer(Selection, Hostile);
			struct
			{
				UBoxComponent* Area;
				UDecalComponent* Decal;
			} Parameters{NewObject<UBoxComponent>(), Decal};
			Selection->ProcessEvent(Init, &Parameters);
			Selection->SetDeselectedDecalSetting(false);
			return Selection->GetSelectedDecal() == Decal;
		}

		/** @return The material on the ground, or null when nothing is drawn. */
		const UMaterialInterface* GetSeen() const
		{
			return Decal->GetVisibleFlag() && not Decal->bHiddenInGame ? Decal->GetDecalMaterial() : nullptr;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertInfantryRingRuleTest, "RTS.Velbert.InfantryRing.WhoGetsOne", VelbertInfantryRingTestsPrivate::Flags)

bool FVelbertInfantryRingRuleTest::RunTest(const FString&)
{
	using namespace VelbertInfantryRingTestsPrivate;
	const FVelbertInfantryRingSwitches On = MakeSwitches();
	TestTrue(TEXT("own soldier"), FVelbertInfantryRingRule::GetHasRing(MakeSoldier(Own), On));
	TestFalse(TEXT("enemy soldier"), FVelbertInfantryRingRule::GetHasRing(MakeSoldier(Enemy), On));
	TestFalse(TEXT("soldier of nobody"), FVelbertInfantryRingRule::GetHasRing(MakeSoldier(INDEX_NONE), On));

	FVelbertSoldierFacts Dead = MakeSoldier(Own);
	Dead.bIsAlive = false;
	TestFalse(TEXT("own body"), FVelbertInfantryRingRule::GetHasRing(Dead, On));
	FVelbertSoldierFacts Seated = MakeSoldier(Own);
	Seated.bIsSeated = true;
	TestFalse(TEXT("own soldier in a bunker"), FVelbertInfantryRingRule::GetHasRing(Seated, On));

	FVelbertInfantryRingSwitches Off = On;
	Off.bIsOn = false;
	TestFalse(TEXT("switched off in the tuning"), FVelbertInfantryRingRule::GetHasRing(MakeSoldier(Own), Off));
	FVelbertInfantryRingSwitches Option = On;
	Option.bIsPlayersOptionOn = true;
	TestFalse(TEXT("the player's option goes first"), FVelbertInfantryRingRule::GetHasRing(MakeSoldier(Own), Option));
	const FVelbertInfantryRingSwitches Nobody;
	TestFalse(TEXT("no viewer, no owner"), FVelbertInfantryRingRule::GetHasRing(FVelbertSoldierFacts(), Nobody));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertInfantryRingSelectTest, "RTS.Velbert.InfantryRing.SelectAndDeselect", VelbertInfantryRingTestsPrivate::Flags)

bool FVelbertInfantryRingSelectTest::RunTest(const FString&)
{
	using namespace VelbertInfantryRingTestsPrivate;
	FRingBench Bench;
	if (not TestTrue(TEXT("the selection component takes a decal"), Bench.Start()))
	{
		return false;
	}
	TestTrue(TEXT("nothing before"), Bench.GetSeen() == nullptr);
	VelbertInfantryRing::Show(*Bench.Selection, *Bench.Quiet);
	TestTrue(TEXT("quiet ring"), Bench.GetSeen() == Bench.Quiet);
	TestTrue(TEXT("and it says so"), VelbertInfantryRing::GetIsShown(*Bench.Selection, *Bench.Quiet));
	Bench.Selection->SetUnitSelected();
	TestTrue(TEXT("selected ring"), Bench.GetSeen() == Bench.Selected);
	VelbertInfantryRing::Show(*Bench.Selection, *Bench.Quiet);
	TestTrue(TEXT("a selected soldier keeps his look"), Bench.GetSeen() == Bench.Selected);
	Bench.Selection->SetUnitDeselected();
	TestTrue(TEXT("quiet ring again"), Bench.GetSeen() == Bench.Quiet);

	// What a new soldier does when he reads the player's option late.
	Bench.Selection->SetDeselectedDecalSetting(false);
	TestFalse(TEXT("the loss is noticed"), VelbertInfantryRing::GetIsShown(*Bench.Selection, *Bench.Quiet));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertInfantryRingBackTest, "RTS.Velbert.InfantryRing.GivenBack", VelbertInfantryRingTestsPrivate::Flags)

bool FVelbertInfantryRingBackTest::RunTest(const FString&)
{
	using namespace VelbertInfantryRingTestsPrivate;
	constexpr bool bIsAlive = true;
	constexpr bool bIsOptionOn = true;
	FRingBench Bench;
	if (not TestTrue(TEXT("the selection component takes a decal"), Bench.Start()))
	{
		return false;
	}
	VelbertInfantryRing::Show(*Bench.Selection, *Bench.Quiet);
	VelbertInfantryRing::GiveBack(*Bench.Selection, Bench.Usual, bIsAlive, bIsOptionOn);
	TestTrue(TEXT("the player's option shows its own ring"), Bench.GetSeen() == Bench.Usual);
	VelbertInfantryRing::GiveBack(*Bench.Selection, Bench.Usual, bIsAlive, not bIsOptionOn);
	TestTrue(TEXT("nothing, as on every other map"), Bench.GetSeen() == nullptr);

	VelbertInfantryRing::Show(*Bench.Selection, *Bench.Quiet);
	Bench.Selection->SetShowHostileMarker(true);
	TestTrue(TEXT("red goes first when he is an enemy"), Bench.GetSeen() == Bench.Hostile);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVelbertInfantryRingDeathTest, "RTS.Velbert.InfantryRing.NoneUnderABody", VelbertInfantryRingTestsPrivate::Flags)

bool FVelbertInfantryRingDeathTest::RunTest(const FString&)
{
	using namespace VelbertInfantryRingTestsPrivate;
	constexpr bool bIsAlive = true;
	constexpr bool bIsOptionOn = true;
	FRingBench Bench;
	if (not TestTrue(TEXT("the selection component takes a decal"), Bench.Start()))
	{
		return false;
	}
	VelbertInfantryRing::Show(*Bench.Selection, *Bench.Quiet);
	Bench.Selection->SetUnitSelected();
	// What ASquadUnit does when he dies; he still counts as selected.
	Bench.Selection->HideDecals();
	VelbertInfantryRing::GiveBack(*Bench.Selection, Bench.Usual, not bIsAlive, bIsOptionOn);
	TestTrue(TEXT("nothing under a body that was selected"), Bench.GetSeen() == nullptr);
	Bench.Selection->SetUnitDeselected();
	TestTrue(TEXT("nor when it leaves the selection later"), Bench.GetSeen() == nullptr);
	return true;
}

#endif
