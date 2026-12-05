// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Misc/AutomationTest.h"
#include "RTS_Survival/WorldCampaign/FreezeChain/WorldFreezeChainRules.h"

namespace WorldFreezeChainTestData
{
	const FGuid Engine(1, 0, 0, 0);
	const FGuid Middle(2, 0, 0, 0);
	const FGuid Detour(3, 0, 0, 0);
	const FGuid NearHQ(4, 0, 0, 0);
	const FGuid PlayerHQ(5, 0, 0, 0);
	const FGuid Island(6, 0, 0, 0);

	FWorldFreezeChainRoad MakeRoad(const FGuid& KeyA, const FVector2D& LocationA, const FGuid& KeyB,
	                               const FVector2D& LocationB)
	{
		FWorldFreezeChainRoad Road;
		Road.AnchorKeyA = KeyA;
		Road.AnchorKeyB = KeyB;
		Road.LocationA = LocationA;
		Road.LocationB = LocationB;
		return Road;
	}

	/** Engine at 3000, HQ at 0, a straight road through Middle and NearHQ, and a longer way round by Detour. */
	TArray<FWorldFreezeChainRoad> MakeRoads()
	{
		const FVector2D EngineAt(3000.f, 0.f);
		const FVector2D MiddleAt(2000.f, 0.f);
		const FVector2D DetourAt(2000.f, 1500.f);
		const FVector2D NearHQAt(1000.f, 0.f);
		const FVector2D PlayerHQAt(0.f, 0.f);
		return {
			MakeRoad(Engine, EngineAt, Detour, DetourAt), MakeRoad(Detour, DetourAt, NearHQ, NearHQAt),
			MakeRoad(Middle, MiddleAt, Engine, EngineAt), MakeRoad(NearHQ, NearHQAt, Middle, MiddleAt),
			MakeRoad(NearHQ, NearHQAt, PlayerHQ, PlayerHQAt)
		};
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldFreezeChainRouteTest, "RTS.WorldCampaign.FreezeChain.Route",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldFreezeChainRouteTest::RunTest(const FString& Parameters)
{
	using namespace WorldFreezeChainTestData;
	TArray<FGuid> Route;
	WorldFreezeChainRules::BuildChainRoute(MakeRoads(), Engine, PlayerHQ, Route);
	const TArray<FGuid> ExpectedRoute = {Engine, Middle, NearHQ, PlayerHQ};
	TestTrue(TEXT("The chain takes the shortest roads, engine first"), Route == ExpectedRoute);
	TestEqual(TEXT("One relay slot on every road of the route"),
	          WorldFreezeChainRules::GetRelaySlotCount(Route.Num()), 3);

	WorldFreezeChainRules::BuildChainRoute(MakeRoads(), Engine, Island, Route);
	TestEqual(TEXT("No route to a place without a road"), Route.Num(), 0);
	WorldFreezeChainRules::BuildChainRoute(MakeRoads(), FGuid(), PlayerHQ, Route);
	TestEqual(TEXT("No route without an engine"), Route.Num(), 0);
	TestEqual(TEXT("A route of one place has no slot"), WorldFreezeChainRules::GetRelaySlotCount(1), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldFreezeChainGrowthTest, "RTS.WorldCampaign.FreezeChain.Growth",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldFreezeChainGrowthTest::RunTest(const FString& Parameters)
{
	constexpr int32 Slots = 9;
	constexpr int32 AllStages = 225;
	TestEqual(TEXT("No points, no relay"), WorldFreezeChainRules::GetRelaysBuilt(Slots, 0, AllStages), 0);
	TestEqual(TEXT("A third of the points builds a third of the chain"),
	          WorldFreezeChainRules::GetRelaysBuilt(Slots, 75, AllStages), 3);
	TestEqual(TEXT("One point short of the next relay"), WorldFreezeChainRules::GetRelaysBuilt(Slots, 99, AllStages), 3);
	TestEqual(TEXT("The chain is complete with the last stage"),
	          WorldFreezeChainRules::GetRelaysBuilt(Slots, AllStages, AllStages), Slots);
	TestEqual(TEXT("More points than all stages add nothing"),
	          WorldFreezeChainRules::GetRelaysBuilt(Slots, AllStages * 2, AllStages), Slots);
	TestEqual(TEXT("No route, no relay"), WorldFreezeChainRules::GetRelaysBuilt(0, 100, AllStages), 0);

	TestEqual(TEXT("A whole chain works to its last relay"),
	          WorldFreezeChainRules::GetWorkingRelayCount(5, INDEX_NONE), 5);
	TestEqual(TEXT("A destroyed relay stops the chain before it"),
	          WorldFreezeChainRules::GetWorkingRelayCount(5, 2), 2);
	TestEqual(TEXT("A destroyed slot the chain has not reached changes nothing"),
	          WorldFreezeChainRules::GetWorkingRelayCount(3, 6), 3);

	const FWorldFreezeChainPayment Partial = WorldFreezeChainRules::PayRebuildFirst(8, 20);
	TestEqual(TEXT("A rebuild takes the whole payment first"), Partial.PointsToFreeze, 0);
	TestEqual(TEXT("And the debt shrinks by it"), Partial.RebuildDebtAfter, 12);
	const FWorldFreezeChainPayment Finishing = WorldFreezeChainRules::PayRebuildFirst(8, 5);
	TestEqual(TEXT("What is left after the rebuild advances the freeze"), Finishing.PointsToFreeze, 3);
	TestEqual(TEXT("The relay stands again"), Finishing.RebuildDebtAfter, 0);
	TestEqual(TEXT("A whole chain pays everything into the freeze"),
	          WorldFreezeChainRules::PayRebuildFirst(8, 0).PointsToFreeze, 8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldFreezeChainFrozenGroundTest, "RTS.WorldCampaign.FreezeChain.FrozenGround",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldFreezeChainFrozenGroundTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> RouteLocations = {
		FVector2D(3000.f, 0.f), FVector2D(2000.f, 0.f), FVector2D(1000.f, 0.f), FVector2D(0.f, 0.f)
	};
	constexpr float HalfWidth = 300.f;
	TestTrue(TEXT("A place on the first road is frozen with one relay"),
	         WorldFreezeChainRules::GetIsLocationFrozen(FVector2D(2500.f, 100.f), RouteLocations, 1, HalfWidth));
	TestFalse(TEXT("The second road is not frozen with one relay"),
	          WorldFreezeChainRules::GetIsLocationFrozen(FVector2D(1500.f, 0.f), RouteLocations, 1, HalfWidth));
	TestTrue(TEXT("It is with two"),
	         WorldFreezeChainRules::GetIsLocationFrozen(FVector2D(1500.f, 0.f), RouteLocations, 2, HalfWidth));
	TestFalse(TEXT("A place beside the road outside the corridor stays unfrozen"),
	          WorldFreezeChainRules::GetIsLocationFrozen(FVector2D(2500.f, 400.f), RouteLocations, 3, HalfWidth));
	TestFalse(TEXT("Nothing is frozen without a working relay"),
	          WorldFreezeChainRules::GetIsLocationFrozen(FVector2D(2500.f, 0.f), RouteLocations, 0, HalfWidth));
	TestTrue(TEXT("More relays than roads freeze the whole route and nothing else"),
	         WorldFreezeChainRules::GetIsLocationFrozen(FVector2D(100.f, 0.f), RouteLocations, 99, HalfWidth));
	return true;
}

#endif
