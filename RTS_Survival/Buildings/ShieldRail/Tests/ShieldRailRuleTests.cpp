// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/LineBatchComponent.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailDepot.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPathLines.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrackMask.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "ShieldRailTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailTrackMaskTest, "RTS.ShieldRail.Rules.NothingOnTrack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailTrackMaskTest::RunTest(const FString& Parameters)
{
	FShieldRailNetwork Network;
	ShieldRailTestHelpers::AddStraight(Network, FVector2D(0.0, 0.0), FVector2D(6000.0, 0.0));
	FShieldRailTrackMask Mask;
	Mask.AddNetwork(Network, FVector2D(3000.0, 0.0), 2000.0);
	const FVector2D Half(200.0, 200.0);
	const double Edge = ShieldRailKit::BedHalfWidthAtGround + Half.Y;
	TestTrue(TEXT("On the rails"), Mask.GetIsOnTrack(FVector2D(3000.0, 0.0), 0.0, Half));
	TestTrue(TEXT("On the edge of the bed"), Mask.GetIsOnTrack(FVector2D(3000.0, Edge - 20.0), 0.0, Half));
	TestFalse(TEXT("Beside the bed"), Mask.GetIsOnTrack(FVector2D(3000.0, Edge + 20.0), 0.0, Half));
	TestTrue(TEXT("A long one that reaches it"),
	         Mask.GetIsOnTrack(FVector2D(3000.0, 1200.0), 90.0, FVector2D(1000.0, 50.0)));
	TestFalse(TEXT("The same one along the track"),
	          Mask.GetIsOnTrack(FVector2D(3000.0, 1200.0), 0.0, FVector2D(1000.0, 50.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRadixiteTest, "RTS.ShieldRail.Rules.RadixitePrices",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRadixiteTest::RunTest(const FString& Parameters)
{
	using EType = EBuildingExpansionType;
	for (const EType Type : {EType::BTX_RusRailTrack, EType::BTX_RusRailGunCar50MM, EType::BTX_RusRailGunCarAuto,
	                         EType::BTX_RusRailGunCar100MM})
	{
		TMap<ERTSResourceType, int32> Costs;
		TestTrue(TEXT("It has a price"), ShieldRailDepot::TryGetCosts(Type, Costs));
		TestTrue(TEXT("It costs Radixite"), Costs.FindRef(ERTSResourceType::Resource_Radixite) > 0);
	}
	const double FreeLength = GetDefault<UShieldRailSettings>()->FreeTrackMetres * 100.0;
	TestTrue(TEXT("The free metres stay free"), AShieldRailBase::GetTrackCosts(FreeLength, false).IsEmpty());
	const TMap<ERTSResourceType, int32> Link = AShieldRailBase::GetTrackCosts(FreeLength + 10000.0, false);
	const TMap<ERTSResourceType, int32> HandLaid = AShieldRailBase::GetTrackCosts(FreeLength + 10000.0, true);
	for (const ERTSResourceType Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal})
	{
		TestTrue(TEXT("Track costs it"), Link.FindRef(Resource) > 0);
		TestTrue(TEXT("Hand-laid track costs more"), HandLaid.FindRef(Resource) > Link.FindRef(Resource));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailPathLinesTest, "RTS.ShieldRail.Rules.PathLines",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailPathLinesTest::RunTest(const FString& Parameters)
{
	FShieldRailWay Route;
	for (double Distance = 0.0; Distance <= 6000.0; Distance += 100.0)
	{
		Route.Points.Add(FVector(Distance, 0.0, 0.0));
		Route.Distances.Add(Distance);
	}
	TArray<FBatchedLine> Whole;
	ShieldRailPathLines::AddPath(Route, 0.0, FLinearColor::Blue, Whole);
	TArray<FBatchedLine> Half;
	ShieldRailPathLines::AddPath(Route, 3000.0, FLinearColor::Blue, Half);
	TArray<FBatchedLine> Arrived;
	ShieldRailPathLines::AddPath(Route, 5900.0, FLinearColor::Blue, Arrived);
	TestTrue(TEXT("There are many dots"), Whole.Num() > 30);
	TestTrue(TEXT("The line gets shorter on the way"), Half.Num() < Whole.Num() && not Half.IsEmpty());
	TestTrue(TEXT("It is gone at the end"), Arrived.IsEmpty());
	const bool bHasArrowAtEnd = Whole.ContainsByPredicate([](const FBatchedLine& Line)
	{
		return Line.Start.X > 5999.0 && FMath::Abs(Line.End.Y) > 50.0 && Line.End.X < Line.Start.X;
	});
	TestTrue(TEXT("An arrow points to the end"), bHasArrowAtEnd);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailLostHQTest, "RTS.ShieldRail.Rules.LostHQ",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailLostHQTest::RunTest(const FString& Parameters)
{
	constexpr double LongTime = 1000.0;
	constexpr double Reach = 1000.0;
	const UShieldRailSettings* Settings = GetDefault<UShieldRailSettings>();
	const TArray<FShieldRailRegion> Regions = ShieldRailTestHelpers::MakeRegionsWithIsland();
	FShieldRailBaseState State;
	State.SetHeadquarters({Regions[0], 0.0});
	State.Commit(State.PlanRegion({Regions[1], 0.0}, FShieldRailTerrain()));
	State.Commit(State.PlanRegion({Regions[2], 0.0}, FShieldRailTerrain()));
	State.Advance(LongTime, *Settings);
	TestTrue(TEXT("The island has supply"), State.GetHasSupply(3, *Settings));

	TestTrue(TEXT("Track goes with the HQ"), not State.LoseHeadquarters(Reach).Cut.IsEmpty());
	const FShieldRailObstacle Plate = Regions[0].GetOutline();
	int32 WholeCount = 0;
	for (const FShieldRailTrack& Track : State.GetNetwork().GetTracks())
	{
		for (int32 Section = 0; Section < Track.GetSectionCount(); ++Section)
		{
			const FVector2D Location(State.GetSectionLocation({Track.Id, Section}));
			const bool bIsCut = Track.CutSections.Contains(Section);
			WholeCount += bIsCut ? 0 : 1;
			TestTrue(TEXT("No whole track is left at the HQ"), bIsCut || Plate.GetDistance(Location) >= Reach);
		}
	}
	TestTrue(TEXT("Track farther away stays"), WholeCount > 0);
	TestFalse(TEXT("The island is cut off"), State.GetHasSupply(3, *Settings));
	TestFalse(TEXT("So is the plate at the HQ"), State.GetHasSupply(2, *Settings));
	TestTrue(TEXT("No repair is offered"), State.GetCutsOnRouteToHQ(3).IsEmpty());
	State.Advance(LongTime, *Settings);
	TestFalse(TEXT("Nothing can be repaired"), State.StartRepair(State.GetCuts()[0].Section, *Settings));
	TestTrue(TEXT("It happens once"), State.LoseHeadquarters(Reach).Cut.IsEmpty());
	FShieldRailRegion Late = Regions[2];
	Late.Id = State.GetNextRegionId();
	Late.Centre = FVector2D(0.0, 9500.0);
	TestFalse(TEXT("Nothing new is joined"), State.PlanRegion({Late, 0.0}, FShieldRailTerrain()).GetIsAllowed());
	return true;
}

#endif
