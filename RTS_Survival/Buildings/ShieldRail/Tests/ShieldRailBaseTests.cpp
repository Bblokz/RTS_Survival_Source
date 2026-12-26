// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBaseState.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSites.h"
#include "ShieldRailTestHelpers.h"

namespace ShieldRailBaseTests
{
	constexpr double LongTime = 1000.0;

	/** @return Settings with known numbers, so that a change of the balance does not break the tests. */
	UShieldRailSettings* MakeSettings()
	{
		UShieldRailSettings* Settings = NewObject<UShieldRailSettings>();
		Settings->OutageRule = EShieldRailOutageRule::NoRouteToHQ;
		Settings->TrackMetresPerSecond = 10.f;
		Settings->SectionHealth = 500.f;
		Settings->SmallestBlastDamage = 50.f;
		Settings->ForgetDamageSeconds = 30.f;
		Settings->RepairSeconds = 5.f;
		Settings->RepairAfterHitSeconds = 3.f;
		return Settings;
	}

	FShieldRailBaseState MakeState(const FShieldRailRegion& HQ)
	{
		FShieldRailBaseState State;
		State.SetHeadquarters({HQ, 0.0});
		return State;
	}

	bool TryAddRegion(FShieldRailBaseState& InOutState, FShieldRailRegion Region)
	{
		Region.Id = InOutState.GetNextRegionId();
		return InOutState.Commit(InOutState.PlanRegion({Region, 0.0}, FShieldRailTerrain()));
	}

	/** @return A base with one region beside the HQ and one island, with all its track laid. */
	FShieldRailBaseState MakeLaidBase(const UShieldRailSettings& Settings)
	{
		const TArray<FShieldRailRegion> Regions = ShieldRailTestHelpers::MakeRegionsWithIsland();
		FShieldRailBaseState State = MakeState(Regions[0]);
		TryAddRegion(State, Regions[1]);
		TryAddRegion(State, Regions[2]);
		State.Advance(LongTime, Settings);
		return State;
	}

	const FShieldRailTrack* FindLink(const FShieldRailBaseState& State)
	{
		return State.GetNetwork().GetTracks().FindByPredicate([](const FShieldRailTrack& Track)
		{
			return Track.Source == EShieldRailTrackSource::Link;
		});
	}

	/** @return The middle of the link to the island. */
	FShieldRailSectionId GetMiddleOfLink(const FShieldRailBaseState& State)
	{
		const FShieldRailTrack* Link = FindLink(State);
		return Link == nullptr ? FShieldRailSectionId() : FShieldRailSectionId{Link->Id, Link->GetSectionCount() / 2};
	}

	FShieldRailChanges Hit(FShieldRailBaseState& InOutState, const FShieldRailSectionId& Section, const double Damage,
	                       const UShieldRailSettings& Settings)
	{
		return InOutState.ApplyBlast({FVector2D(InOutState.GetSectionLocation(Section)), 300.0, Damage}, Settings);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailBuildingPlateTest, "RTS.ShieldRail.Base.BuildingPlates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailBuildingPlateTest::RunTest(const FString& Parameters)
{
	for (const FShieldRailBuilding& Building : ShieldRailBuildings::GetAll())
	{
		const FString Name = Building.Asset;
		TestNotNull(Name + TEXT(" can be loaded"), LoadClass<ABuildingExpansion>(nullptr, *Building.GetClassPath()));
		const FVector2D ActorLocation(1200.0, -700.0);
		const double Yaw = 90.0;
		const FShieldRailRegion Region = Building.MakeRegion(5, ActorLocation, Yaw);
		TestTrue(Name + TEXT(": the actor is found back from its platform"),
		         Building.GetActorLocation(Region.Centre, Yaw).Equals(ActorLocation, 0.1));
		const FVector2D FootprintCentre = ActorLocation + Building.FootprintCentre.GetRotated(Yaw);
		TestTrue(Name + TEXT(": the building is where the platform thinks it is"),
		         Region.GetBuildingOutline().BoundsCentre.Equals(FootprintCentre, 0.1));
		const FShieldRailObstacle Outline = Region.GetOutline();
		for (const FVector2D& Corner : Region.GetBuildingOutline().Corners)
		{
			TestTrue(Name + TEXT(": the building stands on its platform"), Outline.GetDistance(Corner) <= 0.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailSitesTest, "RTS.ShieldRail.Base.Sites",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailSitesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailBaseTests;
	const UShieldRailSettings* Settings = MakeSettings();
	FShieldRailBaseState State = MakeState(ShieldRailBuildings::MakeHQRegion(1, FVector2D::ZeroVector, 0.0));
	for (const FShieldRailBuilding& Building : ShieldRailBuildings::GetAll())
	{
		const FString Name = Building.Asset;
		FShieldRailSiteQuery Query;
		Query.RegionId = State.GetNextRegionId();
		const TArray<FShieldRailSite> Sites = ShieldRailSites::GetSites(Building, State.GetRegions(), Query);
		TestTrue(Name + TEXT(" has places"), not Sites.IsEmpty());
		// Open ground has to take every building of the build order, one after another.
		constexpr int32 LargestTryCount = 12;
		bool bIsPlaced = false;
		const int32 Step = FMath::Max(1, Sites.Num() / LargestTryCount);
		for (int32 Index = 0; Index < Sites.Num() && not bIsPlaced; Index += Step)
		{
			bIsPlaced = State.Commit(State.PlanRegion({Sites[Index].Region, 0.0}, FShieldRailTerrain()));
		}
		TestTrue(Name + TEXT(" can be placed in the base"), bIsPlaced);
		State.Advance(LongTime, *Settings);
	}
	TestFalse(TEXT("No junction is bad"), ShieldRailTestHelpers::GetHasBadJunction(State.GetNetwork()));
	for (const FShieldRailPlatform& Platform : State.GetPlatforms())
	{
		TestTrue(FString::Printf(TEXT("Region %d has supply"), Platform.Region.Id),
		         State.GetHasSupply(Platform.Region.Id, *Settings));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailBuyRegionTest, "RTS.ShieldRail.Base.BuyRegion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailBuyRegionTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailBaseTests;
	const UShieldRailSettings* Settings = MakeSettings();
	const TArray<FShieldRailRegion> Regions = ShieldRailTestHelpers::MakeRegionsWithIsland();
	FShieldRailBaseState State = MakeState(Regions[0]);
	const FShieldRailPurchase Plan = State.PlanRegion({Regions[1], 0.0}, FShieldRailTerrain());
	TestTrue(TEXT("A region beside the HQ is allowed"), Plan.GetIsAllowed());
	TestTrue(TEXT("It costs track"), Plan.NewTrackLength > 0.0);
	TestEqual(TEXT("A plan changes nothing"), State.GetPlatforms().Num(), 1);
	TestTrue(TEXT("It can be bought"), State.Commit(Plan));
	TestFalse(TEXT("An old plan cannot be bought"), State.Commit(Plan));
	TestEqual(TEXT("Nothing is laid at once"), State.GetBuiltTrackLength(), 0.0);
	State.Advance(1.0, *Settings);
	const double Early = State.GetBuiltTrackLength();
	State.Advance(LongTime, *Settings);
	TestTrue(TEXT("The track is laid in time"), State.GetBuiltTrackLength() > Early);

	FShieldRailTerrain Blocked;
	Blocked.BlockedAreas.Add(FShieldRailObstacle::MakeBox(Regions[2].Centre, 0.0, FVector2D(200.0, 200.0)));
	FShieldRailRegion Island = Regions[2];
	Island.Id = State.GetNextRegionId();
	TestTrue(TEXT("A rock in a region refuses it"),
	         State.PlanRegion({Island, 0.0}, Blocked).Refusal == EShieldRailRefusal::Blocked);
	TestTrue(TEXT("The free place is allowed"), State.Commit(State.PlanRegion({Island, 0.0}, FShieldRailTerrain())));
	const FShieldRailObstacle OnIsland = FShieldRailObstacle::MakeBox(Island.Centre, 0.0, FVector2D(100.0, 100.0));
	const FShieldRailObstacle FarAway = FShieldRailObstacle::MakeBox(FVector2D(-20000.0, 0.0), 0.0, FVector2D(100.0, 100.0));
	TestTrue(TEXT("A platform is reserved"), State.GetIsReserved(OnIsland, 0.0));
	TestFalse(TEXT("Open ground is not"), State.GetIsReserved(FarAway, 0.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailCutAndRepairTest, "RTS.ShieldRail.Base.CutAndRepair",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailCutAndRepairTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailBaseTests;
	UShieldRailSettings* Settings = MakeSettings();
	FShieldRailBaseState State = MakeLaidBase(*Settings);
	const FShieldRailSectionId Section = GetMiddleOfLink(State);
	const int32 IslandId = 3;
	if (not TestTrue(TEXT("The island has a link"), Section.TrackId != INDEX_NONE))
	{
		return false;
	}
	TestTrue(TEXT("The island has supply"), State.GetHasSupply(IslandId, *Settings));
	TestFalse(TEXT("A small blast does nothing"), Hit(State, Section, 40.0, *Settings).GetHasAny());
	TestFalse(TEXT("One shell does not cut"), Hit(State, Section, 300.0, *Settings).GetHasAny());
	State.Advance(40.0, *Settings);
	TestFalse(TEXT("Old damage is forgotten"), Hit(State, Section, 300.0, *Settings).GetHasAny());
	TestTrue(TEXT("The second shell cuts"), Hit(State, Section, 300.0, *Settings).Cut.Contains(Section));
	TestFalse(TEXT("The island is cut off"), State.GetHasSupply(IslandId, *Settings));
	TestTrue(TEXT("The region at the HQ is not"), State.GetHasSupply(2, *Settings));
	TestTrue(TEXT("The way back is that one repair"),
	         State.GetCutsOnRouteToHQ(IslandId) == TArray<FShieldRailSectionId>({Section}));
	TestTrue(TEXT("A click finds the cut"),
	         State.FindCutNear(FVector2D(State.GetSectionLocation(Section)), 500.0) == Section);

	TestFalse(TEXT("No repair under fire"), State.StartRepair(Section, *Settings));
	State.Advance(4.0, *Settings);
	TestTrue(TEXT("The repair starts"), State.StartRepair(Section, *Settings));
	TestFalse(TEXT("It is not paid twice"), State.StartRepair(Section, *Settings));
	State.Advance(2.0, *Settings);
	Hit(State, Section, 100.0, *Settings);
	State.Advance(10.0, *Settings);
	TestFalse(TEXT("A hit breaks the repair off"), State.GetHasSupply(IslandId, *Settings));
	State.StartRepair(Section, *Settings);
	TestTrue(TEXT("The repair ends"), State.Advance(6.0, *Settings).Repaired.Contains(Section));
	TestTrue(TEXT("The island has supply again"), State.GetHasSupply(IslandId, *Settings));
	TestTrue(TEXT("No cut is left"), State.GetCuts().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRepairDuringPlanTest, "RTS.ShieldRail.Base.RepairDuringPlan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRepairDuringPlanTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailBaseTests;
	UShieldRailSettings* Settings = MakeSettings();
	FShieldRailBaseState State = MakeLaidBase(*Settings);
	const FShieldRailSectionId Section = GetMiddleOfLink(State);
	Hit(State, Section, 600.0, *Settings);
	TestFalse(TEXT("The link is cut"), State.GetCuts().IsEmpty());

	const TArray<FShieldRailRegion> Regions = ShieldRailTestHelpers::MakeRegionsWithIsland();
	FShieldRailRegion Added = Regions[2];
	Added.Id = State.GetNextRegionId();
	FShieldRailPurchase Purchase;
	constexpr int32 SideCount = 12;
	for (int32 Side = 1; Side < SideCount; ++Side)
	{
		Added.Centre = Regions[0].Centre + (Regions[2].Centre - Regions[0].Centre).GetRotated(360.0 / SideCount * Side);
		Purchase = State.PlanRegion({Added, 0.0}, FShieldRailTerrain());
		if (Purchase.GetIsAllowed())
		{
			break;
		}
	}
	State.Advance(4.0, *Settings);
	TestTrue(TEXT("The repair starts"), State.StartRepair(Section, *Settings));
	State.Advance(6.0, *Settings);
	TestTrue(TEXT("The cut is repaired"), State.GetCuts().IsEmpty());
	TestTrue(TEXT("The older plan is still good"), State.Commit(Purchase));
	TestTrue(TEXT("The older plan brings no cut back"), State.GetCuts().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailOutageRulesTest, "RTS.ShieldRail.Base.OutageRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailOutageRulesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailBaseTests;
	UShieldRailSettings* Settings = MakeSettings();
	FShieldRailBaseState State = MakeLaidBase(*Settings);
	// A side of the loop round region 2: there is always the other way round.
	const FShieldRailAnchor* Anchor = State.GetNetwork().GetAnchors().FindByPredicate(
		[](const FShieldRailAnchor& Candidate) { return Candidate.RegionId == 2; });
	const FShieldRailStretch* Stretch = Anchor == nullptr ? nullptr : State.GetNetwork().GetStretches().FindByPredicate(
		[&](const FShieldRailStretch& Candidate)
		{
			const FShieldRailTrack* Track = State.GetNetwork().FindTrack(Candidate.TrackId);
			return Anchor->NodeIds.Contains(Candidate.StartNodeId) && Track != nullptr &&
				Track->Source == EShieldRailTrackSource::Loop;
		});
	if (not TestNotNull(TEXT("There is a loop at the region"), Stretch))
	{
		return false;
	}
	const FShieldRailSectionId Section{
		Stretch->TrackId,
		State.GetNetwork().GetSectionAt(Stretch->TrackId, Stretch->TrackStart + Stretch->Curve.GetLength() * 0.5)
	};
	TestTrue(TEXT("The loop is cut"), Hit(State, Section, 2000.0, *Settings).GetHasAny());
	TestTrue(TEXT("There is another way round"), State.GetHasSupply(2, *Settings));
	Settings->OutageRule = EShieldRailOutageRule::AnyCutAtRegion;
	TestFalse(TEXT("The hard rule counts every cut"), State.GetHasSupply(2, *Settings));
	Settings->OutageRule = EShieldRailOutageRule::Never;
	TestTrue(TEXT("The soft rule counts none"), State.GetHasSupply(2, *Settings));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRemoveRegionTest, "RTS.ShieldRail.Base.RemoveRegion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRemoveRegionTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailBaseTests;
	const UShieldRailSettings* Settings = MakeSettings();
	FShieldRailBaseState State = MakeLaidBase(*Settings);
	const double FullLength = State.GetBuiltTrackLength();
	const TArray<FShieldRailPlatform> Platforms = State.GetPlatforms();
	TestFalse(TEXT("The HQ stays"), State.RemoveRegion(State.FindHQ()->Region.Id, FShieldRailTerrain()));
	const FShieldRailRegion Island = Platforms.Last().Region;
	TestEqual(TEXT("The island is found by a click"), State.FindRegionAt(Island.Centre), Island.Id);
	TestTrue(TEXT("The island can go"), State.RemoveRegion(Island.Id, FShieldRailTerrain()));
	State.Advance(LongTime, *Settings);
	TestEqual(TEXT("One platform less"), State.GetPlatforms().Num(), Platforms.Num() - 1);
	TestNull(TEXT("Its link is gone"), FindLink(State));
	TestTrue(TEXT("There is less track"), State.GetBuiltTrackLength() < FullLength);
	for (const FShieldRailPlatform& Platform : State.GetPlatforms())
	{
		TestTrue(TEXT("The others keep their supply"), State.GetHasSupply(Platform.Region.Id, *Settings));
	}
	TestTrue(TEXT("The place can be bought again"), TryAddRegion(State, Island));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailRouteChoiceTest, "RTS.ShieldRail.Base.RouteChoice",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailRouteChoiceTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailBaseTests;
	const UShieldRailSettings* Settings = MakeSettings();
	const TArray<FShieldRailRegion> Regions = ShieldRailTestHelpers::MakeRegionsWithIsland();
	FShieldRailBaseState State = MakeState(Regions[0]);
	TryAddRegion(State, Regions[1]);
	FShieldRailPlatform Island{Regions[2], 0.0};
	Island.Region.Id = State.GetNextRegionId();
	FShieldRailPlanOptions Options;
	Options.WantedRouteCount = 3;
	const FShieldRailPurchase Best = State.PlanRegion(Island, FShieldRailTerrain(), Options);
	TestTrue(TEXT("There is more than one way"), Best.GetIsAllowed() && Best.RouteCount > 1);
	Options.RouteIndex = 1;
	const FShieldRailPurchase Second = State.PlanRegion(Island, FShieldRailTerrain(), Options);
	TestTrue(TEXT("The second way is allowed"), Second.GetIsAllowed());
	TestFalse(TEXT("It is another way"), FMath::IsNearlyEqual(Best.NewTrackLength, Second.NewTrackLength, 1.0));
	Options.RouteIndex = Best.RouteCount;
	TestTrue(TEXT("After the last comes the first"), FMath::IsNearlyEqual(
		State.PlanRegion(Island, FShieldRailTerrain(), Options).NewTrackLength, Best.NewTrackLength, 1.0));
	Options.RouteIndex = 0;
	Options.LargestNewTrackLength = Best.NewTrackLength - 100.0;
	TestTrue(TEXT("A link can be too long"),
	         State.PlanRegion(Island, FShieldRailTerrain(), Options).Refusal == EShieldRailRefusal::TooFarForLink);
	State.Commit(Second);
	State.Advance(LongTime, *Settings);
	TestEqual(TEXT("An island on one link has one route"), State.GetRouteCount(Island.Region.Id), 1);
	TestEqual(TEXT("A region on the loop has more"), State.GetRouteCount(2), 2);
	Hit(State, GetMiddleOfLink(State), 2000.0, *Settings);
	TestEqual(TEXT("Behind a cut there is none"), State.GetRouteCount(Island.Region.Id), 0);
	const FShieldRailRemoval Removal = State.PlanRemoval(2, FShieldRailTerrain());
	TestTrue(TEXT("The region in between can go"), Removal.bIsPossible);
	TestEqual(TEXT("A plan takes nothing away"), State.GetPlatforms().Num(), 3);
	TestTrue(TEXT("It goes"), State.CommitRemoval(Removal));
	TestFalse(TEXT("Only once"), State.CommitRemoval(Removal));
	return true;
}

#endif
