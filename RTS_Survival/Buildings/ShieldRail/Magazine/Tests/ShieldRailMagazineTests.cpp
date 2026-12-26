// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailMagazineRig.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailMagazineSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailShellRules.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailDepot.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailMenus.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSites.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSpur.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "ShieldRailMagazineCheck.h"

namespace ShieldRailMagazineTests
{
	using FCycle = FShieldRailMagazineCycle;
	using EKind = EShieldRailShellKind;
	using EBuilding = EBuildingExpansionType;

	constexpr double StepSeconds = 1.0 / 30.0;
	constexpr EKind Kinds[] = {EKind::ArmourPiercing, EKind::HighExplosive, EKind::Radixite};
	const FVector2D Cart(ShieldRailMagazineLayout::CartX, 0.0);

	/** Lets time pass and looks at every step. @return The seconds until it was done; unset when it took too long. */
	TOptional<double> Run(FAutomationTestBase& Test, FCycle& Cycle, const double Longest, TFunctionRef<bool()> GetIsDone)
	{
		FShieldRailMagazinePose Before = Cycle.GetPose();
		for (double Seconds = 0.0; Seconds < Longest; Seconds += StepSeconds)
		{
			if (GetIsDone())
			{
				return Seconds;
			}
			Cycle.Advance(StepSeconds);
			if (const TCHAR* Fault = ShieldRailMagazineCheck::FindFault(Before, Cycle.GetPose()))
			{
				Test.AddError(FString::Printf(TEXT("After %.2f s: %s"), Seconds, Fault));
				return {};
			}
			Before = Cycle.GetPose();
		}
		return {};
	}

	bool GetIsPutAway(const FCycle& Cycle)
	{
		bool bIsFull = true;
		for (int32 Kind = 0; Kind < ShieldRailMagazineLayout::KindCount; ++Kind)
		{
			bIsFull &= Cycle.GetPose().Trays[Kind][0] && Cycle.GetPose().Trays[Kind][1];
		}
		return Cycle.GetIsClosed() && bIsFull && not Cycle.GetPose().bIsHolding;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailReachableDeadEndTest, "RTS.ShieldRail.Magazine.EveryBoughtDeadEndIsReached",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailReachableDeadEndTest::RunTest(const FString& Parameters)
{
	constexpr double TopHeight = 12.0;
	constexpr double LongTime = 1000.0;
	constexpr int32 DirectionCount = 12;
	const UShieldRailSettings* Settings = NewObject<UShieldRailSettings>();
	const FVector2D HQ(2700.0, -20000.0);
	FShieldRailBaseState State;
	State.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, HQ, 0.0), TopHeight});
	// The base of the match in which a gun stood without a way to it.
	const TPair<EBuildingExpansionType, FVector2D> Bases[] = {
		{EBuildingExpansionType::BTX_RusBarracks, FVector2D(3800.0, -16300.0)},
		{EBuildingExpansionType::BTX_RusFactory, FVector2D(-2023.0, -19649.0)},
		{EBuildingExpansionType::BTX_RusRailMagazine, FVector2D(2700.0, -23750.0)}};
	for (const TPair<EBuildingExpansionType, FVector2D>& Base : Bases)
	{
		FShieldRailSiteQuery Query;
		Query.RegionId = State.GetNextRegionId();
		TArray<FShieldRailSite> Sites = ShieldRailSites::GetSites(*ShieldRailBuildings::Find(Base.Key), State.GetRegions(), Query);
		Sites.Sort([&Base](const FShieldRailSite& Left, const FShieldRailSite& Right)
		{
			return FVector2D::Distance(Left.ActorLocation, Base.Value) < FVector2D::Distance(Right.ActorLocation, Base.Value);
		});
		const bool bIsBought = Sites.ContainsByPredicate([&State](const FShieldRailSite& Site)
		{
			return State.Commit(State.PlanRegion({Site.Region, TopHeight}, FShieldRailTerrain()));
		});
		TestTrue(TEXT("The base stands"), bIsBought);
		State.Advance(LongTime, *Settings);
	}
	int32 AllowedCount = 0;
	int32 RefusedCount = 0;
	int32 NoRouteCount = 0;
	for (const EBuildingExpansionType Type : {EBuildingExpansionType::BTX_RusRailB4Mound, EBuildingExpansionType::BTX_RusRailMagazine})
	{
		const FShieldRailBuilding* Building = ShieldRailBuildings::Find(Type);
		for (int32 Index = 0; Index < DirectionCount * 3; ++Index)
		{
			const double Distance = 6500.0 + 1500.0 * (Index / DirectionCount);
			const FVector2D Centre = HQ + FVector2D(Distance, 0.0).GetRotated(360.0 / DirectionCount * Index);
			const FShieldRailRegion Region =
				Building->MakeRegion(State.GetNextRegionId(), Building->GetActorLocation(Centre, 0.0), 0.0);
			const FShieldRailPurchase Purchase = State.PlanRegion({Region, TopHeight}, FShieldRailTerrain());
			if (not Purchase.GetIsAllowed())
			{
				++RefusedCount;
				NoRouteCount += Purchase.Refusal == EShieldRailRefusal::NoRoute ? 1 : 0;
				continue;
			}
			++AllowedCount;
			FShieldRailBaseState Built = State;
			Built.Commit(Purchase);
			Built.Advance(LongTime, *Settings);
			TestTrue(*FString::Printf(TEXT("A car drives to %s"), *Centre.ToString()),
			         ShieldRailSpur::GetCanBeReached(Built.GetNetwork(), Region));
		}
	}
	AddInfo(FString::Printf(TEXT("allowed=%d refused=%d without_way=%d"), AllowedCount, RefusedCount, NoRouteCount));
	TestTrue(TEXT("There are places left for them"), AllowedCount >= DirectionCount);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPlateOnPlateTest, "RTS.ShieldRail.Magazine.NotOnAnotherPlate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPlateOnPlateTest::RunTest(const FString& Parameters)
{
	const FShieldRailBuilding* Factory = ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusFactory);
	const FShieldRailBuilding* Magazine = ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusRailMagazine);
	if (not TestNotNull(TEXT("A factory"), Factory) || not TestNotNull(TEXT("A magazine"), Magazine))
	{
		return true;
	}
	constexpr double TopHeight = 12.0;
	FShieldRailBaseState State;
	State.SetHeadquarters({ShieldRailBuildings::MakeHQRegion(1, FVector2D::ZeroVector, 0.0), TopHeight});
	FShieldRailSiteQuery Query;
	Query.RegionId = State.GetNextRegionId();
	bool bIsBuilt = false;
	for (const FShieldRailSite& Site : ShieldRailSites::GetSites(*Factory, State.GetRegions(), Query))
	{
		bIsBuilt = bIsBuilt || State.Commit(State.PlanRegion({Site.Region, TopHeight}, FShieldRailTerrain()));
	}
	TestTrue(TEXT("The factory stands"), bIsBuilt);
	int32 RefusedCount = 0;
	const FShieldRailRegion Taken = State.GetRegions().Last();
	const FVector2D Origin = Magazine->GetActorLocation(Taken.Centre, Taken.YawDegrees);
	for (const FVector2D& Offset : {FVector2D::ZeroVector, FVector2D(220.0, 250.0), FVector2D(-900.0, 600.0)})
	{
		const FShieldRailRegion Region = Magazine->MakeRegion(State.GetNextRegionId(), Origin + Offset, Taken.YawDegrees);
		RefusedCount += State.PlanRegion({Region, TopHeight}, FShieldRailTerrain()).GetIsAllowed() ? 0 : 1;
	}
	TestEqual(TEXT("Nothing is built on the plate of the factory"), RefusedCount, 3);
	Query.RegionId = State.GetNextRegionId();
	const bool bFitsBeside = ShieldRailSites::GetSites(*Magazine, State.GetRegions(), Query).ContainsByPredicate(
		[&State](const FShieldRailSite& Site)
		{
			return State.PlanRegion({Site.Region, TopHeight}, FShieldRailTerrain()).GetIsAllowed();
		});
	TestTrue(TEXT("It fits beside it"), bFitsBeside);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMagazineCycleTest, "RTS.ShieldRail.Magazine.Cycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMagazineCycleTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMagazineTests;
	for (const EKind Kind : Kinds)
	{
		FCycle Cycle;
		TestTrue(TEXT("At rest it is closed"), Cycle.GetIsClosed());
		Cycle.Open(Kind);
		TestTrue(TEXT("Everything comes up"), Run(*this, Cycle, 10.0, [&]() { return Cycle.GetPose().Mast > 0.999; }).IsSet());
		Cycle.StartLoad(Cart);
		const TOptional<double> Load = Run(*this, Cycle, 60.0, [&]() { return Cycle.GetIsLoadDone(); });
		TestTrue(TEXT("The cart gets four trays"), Load.IsSet() && Load.GetValue() < 30.0);
		TestTrue(TEXT("Of the kind that was asked"), Cycle.GetKind() == Kind);
		Cycle.StopLoad();
		Cycle.Close();
		TestTrue(TEXT("Everything goes underground again"),
		         Run(*this, Cycle, 12.0, [&]() { return GetIsPutAway(Cycle); }).IsSet());
	}
	FCycle Waiting;
	Waiting.Open(EKind::HighExplosive);
	Run(*this, Waiting, 20.0, []() { return false; });
	TestTrue(TEXT("It stays up as long as it is asked to"), Waiting.GetPose().Mast > 0.999);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMagazineUndergroundTest, "RTS.ShieldRail.Magazine.EverythingUnderTheHatches",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMagazineUndergroundTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMagazineTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ShieldRailMagazineTest"));
	if (not TestNotNull(TEXT("A world"), World))
	{
		return false;
	}
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	AActor* Building = World->SpawnActor<AActor>();
	UStaticMeshComponent* Bunker = NewObject<UStaticMeshComponent>(Building);
	Building->SetRootComponent(Bunker);
	Bunker->SetStaticMesh(GetDefault<UShieldRailMagazineSettings>()->Bunker.LoadSynchronous());
	Bunker->RegisterComponent();
	FShieldRailMagazineRig Rig;
	Rig.Create(*Building, *Bunker);
	for (const EKind Kind : Kinds)
	{
		FCycle Cycle;
		const auto CheckUnder = [&](const TCHAR* When)
		{
			Rig.Place(Cycle.GetPose(), Cycle.GetKind());
			const double Highest = Rig.GetHighestSinkingPart();
			AddInfo(FString::Printf(TEXT("%s: highest part %.1f, hatches from %.1f"), When, Highest, ShieldRailMagazineLayout::LeafBottom));
			// Above zero, or there were no meshes to look at.
			TestTrue(When, Highest > 0.0 && Highest < ShieldRailMagazineLayout::LeafBottom);
		};
		CheckUnder(TEXT("Closed before the load"));
		Cycle.Open(Kind);
		Cycle.StartLoad(Cart);
		Run(*this, Cycle, 60.0, [&]() { return Cycle.GetIsLoadDone(); });
		Rig.Place(Cycle.GetPose(), Cycle.GetKind());
		TestTrue(TEXT("Open it stands far above the roof"),
		         Rig.GetHighestSinkingPart() > ShieldRailMagazineLayout::RoofHeight + 200.0);
		Cycle.StopLoad();
		Cycle.Close();
		Run(*this, Cycle, 15.0, [&]() { return Cycle.GetIsClosed(); });
		CheckUnder(TEXT("Closed after the load"));
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMagazineAbortTest, "RTS.ShieldRail.Magazine.AbortEndsClosed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMagazineAbortTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMagazineTests;
	constexpr double TryEvery = 0.5;
	for (double AbortAt = 0.0; AbortAt < 40.0; AbortAt += TryEvery)
	{
		for (const bool bIsCartGone : {false, true})
		{
			FCycle Cycle;
			Cycle.Open(EKind::HighExplosive);
			Cycle.StartLoad(Cart);
			Run(*this, Cycle, AbortAt, []() { return false; });
			if (bIsCartGone)
			{
				Cycle.StopLoad();
			}
			Cycle.Close();
			const bool bIsClosed = Run(*this, Cycle, 15.0, [&]() { return GetIsPutAway(Cycle); }).IsSet();
			TestTrue(FString::Printf(TEXT("Broken off after %.1f s, cart gone %d: closed"), AbortAt, bIsCartGone), bIsClosed);
			// And it still works afterwards, with another kind and a cart that has a tray.
			Cycle.StopLoad();
			Cycle.Open(EKind::Radixite);
			Cycle.StartLoad(Cart, 1);
			TestTrue(TEXT("Works again"), Run(*this, Cycle, 60.0, [&]() { return Cycle.GetIsLoadDone(); }).IsSet());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMagazineKindTest, "RTS.ShieldRail.Magazine.KindOfLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMagazineKindTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMagazineTests;
	FCycle Early;
	Early.Open(EKind::ArmourPiercing);
	Early.StartLoad(Cart);
	Run(*this, Early, 4.0, []() { return false; });
	Early.Open(EKind::Radixite);
	Run(*this, Early, 60.0, [&]() { return Early.GetLoadedCount() > 0; });
	TestTrue(TEXT("Before the first tray the new kind counts"), Early.GetKind() == EKind::Radixite);
	Early.Open(EKind::HighExplosive);
	Run(*this, Early, 60.0, [&]() { return Early.GetIsLoadDone(); });
	TestTrue(TEXT("A cart with a tray gets no other kind"), Early.GetKind() == EKind::Radixite);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailShellRulesTest, "RTS.ShieldRail.Magazine.Shells",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailShellRulesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMagazineTests;
	using namespace ShieldRailShellRules;
	using EShell = EWeaponShellType;
	TestTrue(TEXT("Armour-piercing"), FindShellType(EKind::ArmourPiercing, EShell::Shell_APHE) == EShell::Shell_APCR);
	TestFalse(TEXT("Not from a howitzer"), FindShellType(EKind::ArmourPiercing, EShell::Shell_HE).IsSet());
	TestTrue(TEXT("High-explosive"), FindShellType(EKind::HighExplosive, EShell::Shell_AP) == EShell::Shell_HE);
	TestTrue(TEXT("Fire stays fire"), FindShellType(EKind::Radixite, EShell::Shell_Fire) == EShell::Shell_Fire);
	TestFalse(TEXT("Nothing without shells"), FindShellType(EKind::Radixite, EShell::Shell_None).IsSet());

	const UShieldRailMagazineSettings& Settings = *GetDefault<UShieldRailMagazineSettings>();
	TestEqual(TEXT("A slow gun gets a few shots"), GetSalvoShots(1), Settings.FewestShots);
	TestEqual(TEXT("A fast gun gets no more than the limit"), GetSalvoShots(500), Settings.MostShots);

	FShieldRailSalvo Salvo{3, 2};
	TestFalse(TEXT("First shot"), Salvo.Count(1));
	TestFalse(TEXT("Second shot"), Salvo.Count(0));
	TestFalse(TEXT("A reload is no shot"), Salvo.Count(2));
	TestTrue(TEXT("Third shot ends it"), Salvo.Count(1));

	FShieldRailShellChoice Far;
	Far.bWantsShells = Far.bHasWay = true;
	Far.DistanceToEnemy = 20000.0;
	FShieldRailShellChoice Near = Far;
	Near.DistanceToEnemy = 9000.0;
	FShieldRailShellChoice Loaded = Near;
	Loaded.DistanceToEnemy = 1000.0;
	Loaded.bWantsShells = false;
	FShieldRailShellChoice Taken = Near;
	Taken.bIsTaken = true;
	FShieldRailShellChoice CutOff = Near;
	CutOff.bHasWay = false;
	TestEqual(TEXT("The gun near the enemy"), FindBest({Far, Loaded, Near}), 2);
	TestEqual(TEXT("Not one that cannot take it"), FindBest({Loaded, Taken, CutOff, Far}), 3);
	TestEqual(TEXT("No gun"), FindBest({Loaded, Taken, CutOff}), static_cast<int32>(INDEX_NONE));
	FShieldRailShellChoice Heavy = Near;
	Heavy.bIsHeavy = true;
	Heavy.DistanceToEnemy = 40000.0;
	TestEqual(TEXT("A heavy gun comes first, also far from the enemy"), FindBest({Near, Heavy}), 1);
	const double Patience = GetDefault<UShieldRailMagazineSettings>()->CannonPatienceSeconds;
	FShieldRailShellChoice Busy = Heavy;
	Busy.bWantsShells = false;
	Busy.bWantsSoon = true;
	TestTrue(TEXT("It waits for a heavy gun whose own car is under way"), GetShouldWait({Near, Busy}, 0, 0.0));
	TestFalse(TEXT("But not for ever"), GetShouldWait({Near, Busy}, 0, Patience));
	TestFalse(TEXT("Nor when another heavy gun is ready"), GetShouldWait({Heavy, Busy}, 0, 0.0));
	TestFalse(TEXT("Nor for one that another cart serves"), [&]()
	{
		FShieldRailShellChoice Served = Busy;
		Served.bIsTaken = true;
		return GetShouldWait({Near, Served}, 0, 0.0);
	}());
	TestFalse(TEXT("Without heavy guns it goes at once"), GetShouldWait({Near, Far}, 0, 0.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMagazineEntryTest, "RTS.ShieldRail.Magazine.MenuAndPlate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMagazineEntryTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMagazineTests;
	TestTrue(TEXT("Cart"), ShieldRailDepot::GetItem(EBuilding::BTX_RusRailShellCart) == EShieldRailDepotItem::ShellCart);
	TestTrue(TEXT("Building"), ShieldRailDepot::GetItem(EBuilding::BTX_RusRailMagazine) == EShieldRailDepotItem::Building);
	constexpr int32 LargestRadixite = 1000;
	constexpr int32 LargestMetal = 500;
	for (const EBuilding Type : {EBuilding::BTX_RusRailShellCart, EBuilding::BTX_RusRailMagazine})
	{
		TMap<ERTSResourceType, int32> Costs;
		TestTrue(TEXT("Has a price"), ShieldRailDepot::TryGetCosts(Type, Costs));
		TestTrue(TEXT("That an HQ can store"), Costs.FindRef(ERTSResourceType::Resource_Radixite) <= LargestRadixite &&
		         Costs.FindRef(ERTSResourceType::Resource_Metal) <= LargestMetal);
		TestTrue(TEXT("Is in the menu of the HQ"), ShieldRailMenus::GetDepotEntries().Contains(Type));
	}
	const FShieldRailBuilding* Design = ShieldRailBuildings::Find(EBuilding::BTX_RusRailMagazine);
	if (not TestNotNull(TEXT("Has a plate"), Design))
	{
		return false;
	}
	TestTrue(TEXT("With a dead end, without an ammunition car of its own"),
	         Design->GetHasSpur() && not Design->GetHasOwnAmmoCar());
	const FBox2D Plate = Design->GetPlate();
	TestEqual(TEXT("33 m along the track"), Plate.GetSize().X, 3300.0, 1.0);
	TestEqual(TEXT("29 m across"), Plate.GetSize().Y, 2900.0, 1.0);
	const FShieldRailRegion Region = Design->MakeRegion(1, FVector2D(5000.0, 2000.0), 90.0);
	const FVector2D CartPlace = FVector2D(5000.0, 2000.0) + FVector2D(ShieldRailMagazineLayout::CartX, 0.0).GetRotated(90.0);
	constexpr double StandsClearOfBuffer = 540.0;
	TestTrue(TEXT("The cart stands on the dead end, clear of the buffer stop"),
	         FVector2D::Distance(ShieldRailSpur::GetInnerEnd(Region), CartPlace) >= StandsClearOfBuffer);
	// The loop runs this far from the edge of a plate.
	const double ToLoop = ShieldRailKit::PlatformOffset - ShieldRailKit::HalfGauge;
	const double Blast = GetDefault<UShieldRailMagazineSettings>()->BlastRadiusMetres * 100.0;
	for (const double WellX : ShieldRailMagazineLayout::WellX)
	{
		TestTrue(TEXT("The explosion does not reach a loop along the edge"), WellX - Blast > Plate.Min.X - ToLoop);
		TestTrue(TEXT("Nor along the side"), ShieldRailMagazineLayout::WellY - Blast > Plate.Min.Y - ToLoop);
	}
	return true;
}

#endif
