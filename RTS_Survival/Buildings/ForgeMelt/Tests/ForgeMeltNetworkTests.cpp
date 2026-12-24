// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "ForgeMeltTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ForgeMelt/ForgeMeltFlow.h"

namespace ForgeMeltNetworkTestsPrivate
{
	constexpr double SnapDistance = 600.0;

	FForgeMeltPlan PlanOnFlatGround(const FForgeMeltNetwork& Network, const TArray<FVector2D>& Points)
	{
		return ForgeMeltPlanner::PlanLine(
			Network, Points, FForgeMeltTerrain(), EForgeMeltNodeKind::OpenEnd, SnapDistance);
	}

	/** @return The first new channel of a plan, or null when it was refused. */
	const FForgeMeltChannel* GetFirstNewChannel(const FForgeMeltPlan& Plan)
	{
		return Plan.NewChannelIds.IsEmpty() ? nullptr : Plan.Network.FindChannel(Plan.NewChannelIds[0]);
	}

	/** @return The place where the first new channel of a plan starts, or zero when it was refused. */
	FVector2D GetStartPoint(const FForgeMeltPlan& Plan)
	{
		const FForgeMeltChannel* Channel = GetFirstNewChannel(Plan);
		return Channel == nullptr ? FVector2D::ZeroVector : Channel->Curve.GetPoint(0.0);
	}

	double GetStartDegrees(const FForgeMeltPlan& Plan)
	{
		const FForgeMeltChannel* Channel = GetFirstNewChannel(Plan);
		return Channel == nullptr ? 0.0 : FMath::RadiansToDegrees(Channel->Curve.GetYawAt(0.0));
	}

	bool GetIsBrokenAt(const FForgeMeltChannel& Channel, const double Distance)
	{
		return Channel.BrokenParts.Contains(Channel.GetPartAt(Distance));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltNetworkPartsTest, "RTS.ForgeMelt.Network.Parts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltNetworkPartsTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	int32 FlowId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(8000.0, FlowId);
	const int32 StairId = AddPart(
		Network, GetEndNodeId(Network, FlowId), MakeStairPart(FVector2D(8000.0, 0.0), 0.0, 4, 50.0));
	const FForgeMeltChannel* Flow = Network.FindChannel(FlowId);
	const FForgeMeltChannel* Stair = Network.FindChannel(StairId);
	if (not TestNotNull(TEXT("The channel is there"), Flow) || not TestNotNull(TEXT("The stair is there"), Stair))
	{
		return false;
	}
	TestEqual(TEXT("The tree is right"), GetTreeProblem(Network), FString());
	TestEqual(TEXT("80 metres have ten sections"), Flow->GetPartCount(), 10);
	TestEqual(TEXT("A stair has its steps"), Stair->GetPartCount(), 4);
	// Foot pool, foot and half a step, as in ForgeMeltKit.md.
	TestTrue(TEXT("The first step is centred where the kit says"), FMath::IsNearlyEqual(
		         (Stair->GetPartRange(0).X + Stair->GetPartRange(0).Y) * 0.5, 620.0, 0.1));
	for (const FForgeMeltChannel* Channel : {Flow, Stair})
	{
		for (int32 PartIndex = 0; PartIndex < Channel->GetPartCount(); ++PartIndex)
		{
			const FVector2D Range = Channel->GetPartRange(PartIndex);
			TestEqual(TEXT("A part is found again at its middle"), Channel->GetPartAt((Range.X + Range.Y) * 0.5), PartIndex);
		}
	}
	TestEqual(TEXT("Before the stair is its first step"), Stair->GetPartAt(-100.0), 0);
	TestEqual(TEXT("Past the stair is its last step"), Stair->GetPartAt(9999.0), 3);
	TestTrue(TEXT("The head of the stair is a pool"),
	         Network.FindNode(Stair->EndNodeId)->Kind == EForgeMeltNodeKind::Pool);
	TestTrue(TEXT("It lies four steps higher"), FMath::IsNearlyEqual(
		         Network.FindNode(Stair->EndNodeId)->Location.Z, 200.0, 0.1));
	Network.SetPartBroken(FlowId, 10, true);
	TestTrue(TEXT("A part that is not there cannot break"), Flow->BrokenParts.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltNetworkRefusedRoutesTest, "RTS.ForgeMelt.Network.RefusedRoutes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltNetworkRefusedRoutesTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	FForgeMeltNetwork Network = MakeTapNetwork();
	const int32 TapId = GetTapId(Network);
	TArray<int32> ChannelIds;
	const auto TryAdd = [&Network, &ChannelIds](
		const int32 NodeId, const FForgeMeltRoutePart& Part, const EForgeMeltNodeKind EndKind)
	{
		FForgeMeltRoute Route;
		Route.Parts.Add(Part);
		return Network.AddRoute(NodeId, Route, EndKind, ChannelIds);
	};
	constexpr EForgeMeltNodeKind OpenEnd = EForgeMeltNodeKind::OpenEnd;
	const FVector2D Origin = FVector2D::ZeroVector;
	TestTrue(TEXT("The tap only pours its own way"),
	         TryAdd(TapId, MakeFlowPart(Origin, FVector2D(0.0, 4000.0)), OpenEnd) == EForgeMeltRefusal::NoRoomForPool);
	TestTrue(TEXT("A stair needs a pool at its foot"),
	         TryAdd(TapId, MakeStairPart(Origin, 0.0, 4, 50.0), OpenEnd) == EForgeMeltRefusal::NoRoomForPool);
	TestTrue(TEXT("A node that is not there"),
	         TryAdd(999, MakeFlowPart(Origin, FVector2D(4000.0, 0.0)), OpenEnd) == EForgeMeltRefusal::NotConnected);
	TestTrue(TEXT("A route has to start at its node"),
	         TryAdd(TapId, MakeFlowPart(FVector2D(500.0, 0.0), FVector2D(4000.0, 0.0)), OpenEnd) ==
	         EForgeMeltRefusal::NotConnected);
	TestEqual(TEXT("Refused routes add nothing"), Network.GetNodes().Num(), 1);

	const int32 MainId = AddFlow(Network, TapId, FVector2D(4000.0, 0.0));
	const int32 PoolId = GetEndNodeId(Network, MainId);
	TestTrue(TEXT("The tap has one arm"),
	         TryAdd(TapId, MakeFlowPart(Origin, FVector2D(4000.0, 0.0)), OpenEnd) == EForgeMeltRefusal::NoRoomForPool);
	const FVector2D Pool(4000.0, 0.0);
	TestTrue(TEXT("An arm next to another is refused"),
	         TryAdd(PoolId, MakeFlowPart(Pool, FVector2D(1000.0, 1500.0)), OpenEnd) == EForgeMeltRefusal::NoRoomForPool);
	TestTrue(TEXT("A stair cannot end in a mould"),
	         TryAdd(PoolId, MakeStairPart(Pool, 0.0, 4, 50.0), EForgeMeltNodeKind::Mould) == EForgeMeltRefusal::TooShort);
	for (const double Degrees : {-108.0, -36.0, 36.0, 108.0})
	{
		const FVector2D End = Pool + ForgeMeltMath::GetDirection(FMath::DegreesToRadians(Degrees)) * 3000.0;
		TestTrue(TEXT("Five arms fit"), AddFlow(Network, PoolId, End, EForgeMeltNodeKind::Mould) != INDEX_NONE);
	}
	TestTrue(TEXT("A sixth does not"),
	         TryAdd(PoolId, MakeFlowPart(Pool, FVector2D(8000.0, 0.0)), OpenEnd) == EForgeMeltRefusal::NoRoomForPool);
	const int32 MouldId = Network.GetNodes().Last().Id;
	const FVector2D Mould(Network.GetNodes().Last().Location);
	TestTrue(TEXT("Nothing leaves a mould"),
	         TryAdd(MouldId, MakeFlowPart(Mould, Mould - FVector2D(4000.0, 0.0)), OpenEnd) != EForgeMeltRefusal::None);
	TestEqual(TEXT("The tree is right"), GetTreeProblem(Network), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltNetworkInsertPoolTest, "RTS.ForgeMelt.Network.InsertPool",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltNetworkInsertPoolTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltNetworkTestsPrivate;
	constexpr double PoolDistance = 5100.0;
	FForgeMeltNetwork Network = MakeTapNetwork();
	const int32 MainId = AddPart(
		Network, GetTapId(Network), MakeFlowPart(FVector2D::ZeroVector, FVector2D(12000.0, 0.0), 0.0, -120.0));
	Network.SetLids(MainId, {9000.0, 2000.0});
	Network.SetGateOpen(MainId, false);
	// Around 2800 and 10000.
	Network.SetPartBroken(MainId, 3, true);
	Network.SetPartBroken(MainId, 12, true);
	const int32 OldEndId = GetEndNodeId(Network, MainId);
	TestEqual(TEXT("No room under a lid"), Network.InsertPool(MainId, 2100.0), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("No room near the start"), Network.InsertPool(MainId, 900.0), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("No room near the end"), Network.InsertPool(MainId, 11100.0), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("Nothing was split"), Network.GetChannels().Num(), 1);

	const int32 PoolId = Network.InsertPool(MainId, PoolDistance);
	const FForgeMeltNode* Pool = Network.FindNode(PoolId);
	const FForgeMeltChannel* First = Network.FindChannelInto(PoolId);
	const TArray<int32> OutIds = Network.GetChannelsFrom(PoolId);
	if (not TestNotNull(TEXT("The pool is there"), Pool) || not TestNotNull(TEXT("A channel ends in it"), First) ||
		not TestEqual(TEXT("One channel leaves it"), OutIds.Num(), 1))
	{
		return false;
	}
	const FForgeMeltChannel& Second = *Network.FindChannel(OutIds[0]);
	TestEqual(TEXT("The tree is right"), GetTreeProblem(Network), FString());
	TestEqual(TEXT("The first half keeps its id"), First->Id, MainId);
	TestEqual(TEXT("The second half ends where the channel did"), Second.EndNodeId, OldEndId);
	TestTrue(TEXT("The bed keeps its level"), FMath::IsNearlyEqual(Pool->Location.Z, -51.0, 0.1));
	TestTrue(TEXT("Both halves are built"), First->bIsBuilt && Second.bIsBuilt);
	TestTrue(TEXT("The gate stays at the start"), not First->bIsGateOpen && Second.bIsGateOpen);
	TestTrue(TEXT("The first lid stays"), First->LidCentres.Num() == 1 &&
	         FMath::IsNearlyEqual(First->LidCentres[0], 2000.0, 0.1));
	TestTrue(TEXT("The second lid stays"), Second.LidCentres.Num() == 1 &&
	         FMath::IsNearlyEqual(Second.LidCentres[0], 9000.0 - PoolDistance, 0.1));
	TestTrue(TEXT("The first break stays"), First->BrokenParts.Num() == 1 && GetIsBrokenAt(*First, 2800.0));
	TestTrue(TEXT("The second break stays"),
	         Second.BrokenParts.Num() == 1 && GetIsBrokenAt(Second, 10000.0 - PoolDistance));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltNetworkBreakSurvivesSplitTest, "RTS.ForgeMelt.Network.BreakSurvivesSplit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltNetworkBreakSurvivesSplitTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	for (int32 BrokenPart = 0; BrokenPart < 6; ++BrokenPart)
	{
		for (double Distance = 1000.0; Distance <= 3800.0; Distance += 200.0)
		{
			int32 MainId = INDEX_NONE;
			FForgeMeltNetwork Network = MakeStraightNetwork(4800.0, MainId);
			Network.SetPartBroken(MainId, BrokenPart, true);
			const int32 EndId = GetEndNodeId(Network, MainId);
			Network.InsertPool(MainId, Distance);
			int32 BrokenCount = 0;
			for (const FForgeMeltChannel& Channel : Network.GetChannels())
			{
				BrokenCount += Channel.BrokenParts.Num();
			}
			const FString Case = FString::Printf(TEXT("Part %d, pool at %.0f"), BrokenPart, Distance);
			TestTrue(Case + TEXT(" stays broken"), BrokenCount >= 1 && BrokenCount <= 2);
			TestFalse(Case + TEXT(" lets nothing through"), Network.GetFedNodes().Contains(EndId));
			TestEqual(Case + TEXT(" keeps the tree right"), GetTreeProblem(Network), FString());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltNetworkRemoveChannelTest, "RTS.ForgeMelt.Network.RemoveChannel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltNetworkRemoveChannelTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	int32 MainId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(4000.0, MainId);
	const int32 PoolId = GetEndNodeId(Network, MainId);
	const int32 BranchId = AddFlow(Network, PoolId, FVector2D(4000.0, 4000.0));
	const int32 FurtherId = AddFlow(Network, GetEndNodeId(Network, BranchId), FVector2D(4000.0, 8000.0));
	TestTrue(TEXT("The end became a pool"), Network.FindNode(PoolId)->Kind == EForgeMeltNodeKind::Pool);
	Network.RemoveChannel(BranchId);
	TestTrue(TEXT("What lies downstream is gone too"), Network.FindChannel(FurtherId) == nullptr);
	TestEqual(TEXT("Two nodes are left"), Network.GetNodes().Num(), 2);
	TestTrue(TEXT("The pool is an open end again"), Network.FindNode(PoolId)->Kind == EForgeMeltNodeKind::OpenEnd);
	TestEqual(TEXT("The tree is right"), GetTreeProblem(Network), FString());
	const int32 NewId = AddFlow(Network, PoolId, FVector2D(8000.0, 0.0));
	TestTrue(TEXT("Ids are not used again"), NewId > FurtherId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltNetworkFedNodesTest, "RTS.ForgeMelt.Network.FedNodes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltNetworkFedNodesTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	int32 MainId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(4000.0, MainId);
	const int32 TapId = GetTapId(Network);
	const int32 PoolId = GetEndNodeId(Network, MainId);
	const int32 BranchId = AddFlow(Network, PoolId, FVector2D(4000.0, 4000.0));
	const int32 BranchEndId = GetEndNodeId(Network, BranchId);
	const int32 StairId = AddPart(Network, PoolId, MakeStairPart(FVector2D(4000.0, 0.0), 0.0, 4, 50.0));
	const int32 HeadId = GetEndNodeId(Network, StairId);
	const TArray<int32> All = {TapId, PoolId, BranchEndId, HeadId};
	const TArray<int32> WithoutHead = {TapId, PoolId, BranchEndId};
	const TArray<int32> WithoutBranch = {TapId, PoolId, HeadId};
	TestTrue(TEXT("All are fed"), Network.GetFedNodes() == All);
	Network.SetPumpBroken(StairId, true);
	TestTrue(TEXT("A broken pump stops the stair"), Network.GetFedNodes() == WithoutHead);
	Network.SetPumpBroken(StairId, false);
	Network.SetPartBroken(StairId, 2, true);
	TestTrue(TEXT("A broken step stops the stair"), Network.GetFedNodes() == WithoutHead);
	Network.SetPartBroken(StairId, 2, false);
	Network.SetGateOpen(BranchId, false);
	TestTrue(TEXT("A closed gate stops the branch"), Network.GetFedNodes() == WithoutBranch);
	Network.SetGateOpen(BranchId, true);
	Network.SetChannelBuilt(BranchId, false);
	TestTrue(TEXT("A planned channel carries nothing"), Network.GetFedNodes() == WithoutBranch);
	TestFalse(TEXT("Its end is planned"), Network.FindNode(BranchEndId)->bIsBuilt);
	TestTrue(TEXT("Its pool has other built channels"), Network.FindNode(PoolId)->bIsBuilt);
	Network.SetChannelBuilt(BranchId, true);
	Network.SetPartBroken(MainId, 1, true);
	TestTrue(TEXT("A break near the tap stops everything"), Network.GetFedNodes() == TArray<int32>({TapId}));

	double Distance = 0.0;
	double Gap = 0.0;
	TestEqual(TEXT("The nearest channel"), Network.FindNearestChannel(FVector2D(4100.0, 3000.0), Distance, Gap), BranchId);
	TestTrue(TEXT("Its distance and gap"),
	         FMath::IsNearlyEqual(Distance, 3000.0, 0.1) && FMath::IsNearlyEqual(Gap, 100.0, 0.1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltPlanStartsTest, "RTS.ForgeMelt.Plan.WhereLinesStart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltPlanStartsTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltNetworkTestsPrivate;
	const FForgeMeltPlan FromTap = PlanOnFlatGround(
		MakeTapNetwork(), {FVector2D(80.0, 60.0), FVector2D(4000.0, 0.0), FVector2D(8000.0, 0.0)});
	TestTrue(TEXT("A line from the tap is accepted"), FromTap.GetIsAllowed());
	TestEqual(TEXT("Its tree is right"), GetTreeProblem(FromTap.Network), FString());
	TestTrue(TEXT("It starts on the tap"), GetStartPoint(FromTap).Size() < 1.0);
	TestTrue(TEXT("It leaves in the tap's direction"), FMath::IsNearlyZero(GetStartDegrees(FromTap), 0.1));
	TestTrue(TEXT("All of it lies on the ground"), FromTap.Amounts.RaisedLength < 1.0 &&
	         FMath::IsNearlyEqual(FromTap.Amounts.GroundLength, FromTap.Curve.GetLength(), 1.0));

	int32 MainId = INDEX_NONE;
	const FForgeMeltNetwork Network = MakeStraightNetwork(8000.0, MainId);
	const FForgeMeltPlan FromMiddle = PlanOnFlatGround(Network, {FVector2D(4000.0, 100.0), FVector2D(4000.0, 6000.0)});
	TestTrue(TEXT("A line from the middle is accepted"), FromMiddle.GetIsAllowed());
	TestEqual(TEXT("Its tree is right"), GetTreeProblem(FromMiddle.Network), FString());
	TestTrue(TEXT("It starts on the channel"), FVector2D::Distance(GetStartPoint(FromMiddle), FVector2D(4000.0, 0.0)) < 1.0);
	TestEqual(TEXT("It needs one new pool"), FromMiddle.Amounts.NewPoolCount, 1);
	TestEqual(TEXT("The old network is not changed"), Network.GetChannels().Num(), 1);

	const FForgeMeltPlan FromTapAgain = PlanOnFlatGround(Network, {FVector2D(0.0, 0.0), FVector2D(0.0, 6000.0)});
	TestTrue(TEXT("A second line from the tap is accepted"), FromTapAgain.GetIsAllowed());
	TestTrue(TEXT("It starts at the first pool"),
	         FMath::IsNearlyEqual(GetStartPoint(FromTapAgain).X, ForgeMeltRules::ShortestFlowChannel, 1.0));

	const FForgeMeltPlan NearEnd = PlanOnFlatGround(Network, {FVector2D(7300.0, 0.0), FVector2D(7600.0, 6000.0)});
	TestTrue(TEXT("Near the end it uses the end"), FVector2D::Distance(GetStartPoint(NearEnd), FVector2D(8000.0, 0.0)) < 1.0);

	FForgeMeltNetwork WithLid = Network;
	WithLid.SetLids(MainId, {4000.0});
	const FForgeMeltPlan AtLid = PlanOnFlatGround(WithLid, {FVector2D(4100.0, 0.0), FVector2D(4100.0, 6000.0)});
	TestTrue(TEXT("At a lid it starts beside it"), AtLid.GetIsAllowed() && GetStartPoint(AtLid).X > 4800.0);

	const FForgeMeltPlan FarAway = PlanOnFlatGround(Network, {FVector2D(4000.0, 3000.0), FVector2D(4000.0, 9000.0)});
	TestTrue(TEXT("Away from the channels it is not connected"), FarAway.Refusal == EForgeMeltRefusal::NotConnected);
	TestTrue(TEXT("The preview still has its curve and route"),
	         FarAway.Curve.GetLength() > 5000.0 && not FarAway.Route.Parts.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltPlanGoesOnTest, "RTS.ForgeMelt.Plan.GoesOnFromEnds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltPlanGoesOnTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltNetworkTestsPrivate;
	int32 MainId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(5000.0, MainId);
	const int32 EndId = GetEndNodeId(Network, MainId);
	const FForgeMeltPlan StraightOn = PlanOnFlatGround(Network, {FVector2D(5050.0, 30.0), FVector2D(12000.0, 1200.0)});
	TestTrue(TEXT("Going on is accepted"), StraightOn.GetIsAllowed());
	TestTrue(TEXT("It has no kink"), FMath::IsNearlyZero(GetStartDegrees(StraightOn), 0.1));
	const FForgeMeltNode* End = StraightOn.Network.FindNode(EndId);
	TestTrue(TEXT("The end became a pool"), End != nullptr && End->Kind == EForgeMeltNodeKind::Pool);

	// The first points wobble about inside the pool.
	const FForgeMeltPlan Wobbly = PlanOnFlatGround(Network, {
		FVector2D(5000.0, 0.0), FVector2D(5040.0, -80.0), FVector2D(4950.0, 60.0), FVector2D(5000.0, 250.0),
		FVector2D(5000.0, 6000.0)
	});
	TestTrue(TEXT("Points inside the pool do no harm"), Wobbly.GetIsAllowed());
	TestTrue(TEXT("They do not turn the line"), FMath::IsNearlyEqual(GetStartDegrees(Wobbly), 90.0, 1.0));

	const int32 StairId = AddPart(Network, EndId, MakeStairPart(FVector2D(5000.0, 0.0), 0.0, 10, 40.0));
	const FVector2D Head(Network.FindNode(GetEndNodeId(Network, StairId))->Location);
	const FForgeMeltPlan FromStair = PlanOnFlatGround(Network, {FVector2D(7500.0, 0.0), FVector2D(7500.0, 7000.0)});
	const FVector2D StairStart = GetStartPoint(FromStair);
	TestTrue(TEXT("A line from a stair starts at its nearer pool"),
	         FromStair.GetIsAllowed() && FVector2D::Distance(StairStart, Head) < 1.0);
	TestEqual(TEXT("The stair is still one"), Network.GetChannels().Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltPlanArmsTest, "RTS.ForgeMelt.Plan.ArmsOfAPool",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltPlanArmsTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltNetworkTestsPrivate;
	int32 MainId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(4000.0, MainId);
	const int32 PoolId = GetEndNodeId(Network, MainId);
	const FVector2D Pool(4000.0, 0.0);
	const auto AddArm = [&Network, &Pool, PoolId](const double Degrees)
	{
		return AddFlow(Network, PoolId, Pool + ForgeMeltMath::GetDirection(FMath::DegreesToRadians(Degrees)) * 3000.0);
	};
	for (const double Degrees : {-108.0, -36.0, 108.0})
	{
		TestTrue(TEXT("The arm fits"), AddArm(Degrees) != INDEX_NONE);
	}
	const FVector2D DrawnEnd = Pool + ForgeMeltMath::GetDirection(FMath::DegreesToRadians(20.0)) * 6000.0;
	const FForgeMeltPlan Shifted = PlanOnFlatGround(Network, {Pool, DrawnEnd});
	TestTrue(TEXT("A line too near an arm leaves beside it"), Shifted.GetIsAllowed());
	TestTrue(TEXT("It takes the nearest free direction"), FMath::IsNearlyEqual(GetStartDegrees(Shifted), 36.0, 1.0));
	TestEqual(TEXT("Its tree is right"), GetTreeProblem(Shifted.Network), FString());

	TestTrue(TEXT("The fifth arm fits"), AddArm(36.0) != INDEX_NONE);
	const FForgeMeltPlan Full = PlanOnFlatGround(Network, {Pool, FVector2D(10000.0, 0.0)});
	TestTrue(TEXT("A full pool takes no more"), Full.Refusal == EForgeMeltRefusal::NoRoomForPool);
	TestTrue(TEXT("The preview still has its curve"), Full.Curve.GetLength() > 5000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltPlanRefusalsTest, "RTS.ForgeMelt.Plan.Refusals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltPlanRefusalsTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltNetworkTestsPrivate;
	int32 MainId = INDEX_NONE;
	const FForgeMeltNetwork Network = MakeStraightNetwork(8000.0, MainId);
	const FForgeMeltPlan Crossing = PlanOnFlatGround(Network, {
		FVector2D(3000.0, 0.0), FVector2D(3000.0, 4000.0), FVector2D(6500.0, 4000.0), FVector2D(6500.0, -4000.0)
	});
	TestTrue(TEXT("Crossing a channel is refused"), Crossing.Refusal == EForgeMeltRefusal::CrossesChannel);
	TestTrue(TEXT("Only the crossing is to blame"), Crossing.Route.Failures.Num() == 1 &&
	         Crossing.Route.Failures[0].StartDistance > 6000.0);
	TestTrue(TEXT("A refused plan has no network"), Crossing.Network.GetNodes().IsEmpty());

	const FForgeMeltPlan Beside = PlanOnFlatGround(Network, {
		FVector2D(3000.0, 0.0), FVector2D(3000.0, 1800.0), FVector2D(5000.0, 400.0), FVector2D(9000.0, 400.0)
	});
	TestFalse(TEXT("Four metres beside a channel is too near"), Beside.GetIsAllowed());

	FForgeMeltTerrain Terrain;
	Terrain.BlockedAreas.Add(FForgeMeltObstacle::MakeBox(FVector2D(3000.0, 4000.0), 0.0, FVector2D(300.0, 300.0)));
	const FForgeMeltPlan Blocked = ForgeMeltPlanner::PlanLine(
		Network, {FVector2D(3000.0, 0.0), FVector2D(3000.0, 8000.0)}, Terrain, EForgeMeltNodeKind::OpenEnd, SnapDistance);
	TestTrue(TEXT("A building in the way blocks it"), Blocked.Refusal == EForgeMeltRefusal::Blocked);

	FForgeMeltTerrain WithFoundry;
	WithFoundry.BlockedAreas.Add(FForgeMeltObstacle::MakeBox(FVector2D(-1500.0, 0.0), 0.0, FVector2D(1500.0, 1200.0)));
	const FForgeMeltPlan PastFoundry = ForgeMeltPlanner::PlanLine(
		MakeTapNetwork(), {FVector2D(0.0, 0.0), FVector2D(6000.0, 0.0)}, WithFoundry, EForgeMeltNodeKind::OpenEnd,
		SnapDistance);
	TestTrue(TEXT("The foundry does not block its own tap"), PastFoundry.GetIsAllowed());

	const FForgeMeltPlan Short = PlanOnFlatGround(Network, {FVector2D(3000.0, 0.0), FVector2D(3000.0, 700.0)});
	TestTrue(TEXT("Seven metres is too short"), Short.Refusal == EForgeMeltRefusal::TooShort);
	TestFalse(TEXT("One point is no line"), PlanOnFlatGround(Network, {FVector2D(3000.0, 0.0)}).GetIsAllowed());
	TestFalse(TEXT("No point is no line"), PlanOnFlatGround(Network, {}).GetIsAllowed());
	TestTrue(TEXT("Without a tap nothing connects"),
	         PlanOnFlatGround(FForgeMeltNetwork(), {FVector2D(0.0, 0.0), FVector2D(5000.0, 0.0)}).Refusal ==
	         EForgeMeltRefusal::NotConnected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltPlanUphillTest, "RTS.ForgeMelt.Plan.ClimbsAHill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltPlanUphillTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltNetworkTestsPrivate;
	FForgeMeltTerrain Terrain;
	Terrain.GroundHeight = [](const FVector2D& Point) { return FMath::Clamp((Point.X - 4000.0) * 0.15, 0.0, 600.0); };
	const TArray<FVector2D> Points = {FVector2D(0.0, 0.0), FVector2D(14000.0, 0.0)};
	const FForgeMeltPlan Plan = ForgeMeltPlanner::PlanLine(
		MakeTapNetwork(), Points, Terrain, EForgeMeltNodeKind::Mould, SnapDistance);
	TestTrue(TEXT("A slight hill is accepted"), Plan.GetIsAllowed());
	TestEqual(TEXT("The tree is right"), GetTreeProblem(Plan.Network), FString());
	TestTrue(TEXT("It has a stair"), Plan.Amounts.StairCount >= 1 && Plan.Amounts.StepCount >= 2);
	TestTrue(TEXT("It ends in a mould"), not Plan.Network.GetNodes().IsEmpty() &&
	         Plan.Network.GetNodes().Last().Kind == EForgeMeltNodeKind::Mould);
	// Here a stair would like to stand right at the tap, which has no pool for its foot.
	FForgeMeltTerrain HillNearTap;
	HillNearTap.GroundHeight = [](const FVector2D& Point) { return FMath::Clamp((Point.X - 1800.0) * 0.15, 0.0, 300.0); };
	const FForgeMeltPlan NearTap = ForgeMeltPlanner::PlanLine(
		MakeTapNetwork(), {FVector2D(0.0, 0.0), FVector2D(9000.0, 0.0)}, HillNearTap, EForgeMeltNodeKind::OpenEnd,
		SnapDistance);
	const FForgeMeltChannel* FirstNearTap = GetFirstNewChannel(NearTap);
	TestTrue(TEXT("Near the tap it starts with a flow channel"), NearTap.GetIsAllowed() && FirstNearTap != nullptr &&
	         FirstNearTap->Kind == EForgeMeltChannelKind::Flow);
	// The raised tap is what makes a slope possible that starts right at it.
	FForgeMeltTerrain SlopeAtTap;
	SlopeAtTap.GroundHeight = [](const FVector2D& Point) { return Point.X * 0.05; };
	FForgeMeltNetwork RaisedTap;
	RaisedTap.SetTap(FVector(0.0, 0.0, ForgeMeltKit::TapLift), 0.0, 0.0);
	TestTrue(TEXT("A slope of 5 percent from the raised tap is accepted"), ForgeMeltPlanner::PlanLine(
		RaisedTap, {FVector2D(0.0, 0.0), FVector2D(12000.0, 0.0)}, SlopeAtTap, EForgeMeltNodeKind::OpenEnd,
		SnapDistance).GetIsAllowed());
	const FForgeMeltPlan Again = ForgeMeltPlanner::PlanLine(
		MakeTapNetwork(), Points, Terrain, EForgeMeltNodeKind::Mould, SnapDistance);
	TestEqual(TEXT("The same line gives the same plan"), Describe(Again.Network), Describe(Plan.Network));
	return true;
}

namespace ForgeMeltNetworkTestsPrivate
{
	/** @brief Makes changes by chance; the same seed always makes the same ones. */
	struct FRandomChanges
	{
		explicit FRandomChanges(const int32 Seed)
			: Random(Seed)
		{
			Terrain.GroundHeight = [](const FVector2D& Point)
			{
				// The tap lies on a top: a stair cannot start right at it.
				return 250.0 * FMath::Cos(Point.X / 2500.0) + 250.0 * FMath::Cos(Point.Y / 2500.0);
			};
			Network.SetTap(FVector(0.0, 0.0, Terrain.GetGroundHeight(FVector2D::ZeroVector) + ForgeMeltKit::TapLift), 0.0,
			               Terrain.GetGroundHeight(FVector2D::ZeroVector));
		}

		FRandomStream Random;
		FForgeMeltTerrain Terrain;
		FForgeMeltNetwork Network;
		int32 AcceptedLineCount = 0;
		FString Operation;

		void ChangeSomething();

	private:
		int32 GetRandomChannelId();
		void DrawLine();
		void ChangeState(int32 ChannelId);
	};

	int32 FRandomChanges::GetRandomChannelId()
	{
		const TArray<FForgeMeltChannel>& Channels = Network.GetChannels();
		return Channels.IsEmpty() ? INDEX_NONE : Channels[Random.RandRange(0, Channels.Num() - 1)].Id;
	}

	void FRandomChanges::DrawLine()
	{
		FVector2D Point = FVector2D::ZeroVector;
		if (const FForgeMeltChannel* Channel = Network.FindChannel(GetRandomChannelId()))
		{
			Point = Channel->Curve.GetPoint(Random.FRandRange(0.0, Channel->GetLength()));
		}
		double Yaw = Network.GetChannels().IsEmpty() ? 0.0 : Random.FRandRange(-UE_DOUBLE_PI, UE_DOUBLE_PI);
		TArray<FVector2D> Points = {Point};
		const int32 PointCount = Random.RandRange(1, 3);
		for (int32 PointIndex = 0; PointIndex < PointCount; ++PointIndex)
		{
			Point += ForgeMeltMath::GetDirection(Yaw) * Random.FRandRange(1500.0, 6000.0);
			Yaw += Random.FRandRange(-1.0, 1.0);
			Points.Add(Point);
		}
		const EForgeMeltNodeKind EndKind =
			Random.RandRange(0, 3) == 0 ? EForgeMeltNodeKind::Mould : EForgeMeltNodeKind::OpenEnd;
		const FForgeMeltPlan Plan = ForgeMeltPlanner::PlanLine(Network, Points, Terrain, EndKind, SnapDistance);
		Operation = FString::Printf(TEXT("line with result %d"), static_cast<int32>(Plan.Refusal));
		if (not Plan.GetIsAllowed())
		{
			return;
		}
		++AcceptedLineCount;
		Network = Plan.Network;
		if (Random.RandRange(0, 3) > 0)
		{
			Network.SetAllBuilt();
		}
	}

	void FRandomChanges::ChangeState(const int32 ChannelId)
	{
		const FForgeMeltChannel* Channel = Network.FindChannel(ChannelId);
		if (Channel == nullptr)
		{
			return;
		}
		const int32 PartIndex = Random.RandRange(0, Channel->GetPartCount() - 1);
		const bool bIsOn = Random.RandRange(0, 1) == 0;
		switch (Random.RandRange(0, 3))
		{
		case 0:
			Network.SetGateOpen(ChannelId, bIsOn);
			break;
		case 1:
			Network.SetPumpBroken(ChannelId, bIsOn);
			break;
		default:
			Network.SetPartBroken(ChannelId, PartIndex, bIsOn);
			break;
		}
		Operation = TEXT("state change");
	}

	void FRandomChanges::ChangeSomething()
	{
		constexpr int32 LargestChannelCount = 30;
		const int32 Choice = Random.RandRange(0, 9);
		const int32 ChannelId = GetRandomChannelId();
		if (Network.GetChannels().Num() > LargestChannelCount || Choice == 0)
		{
			Operation = TEXT("removal");
			Network.RemoveChannel(ChannelId);
			return;
		}
		if (Choice == 1 && ChannelId != INDEX_NONE)
		{
			Operation = TEXT("new pool");
			Network.InsertPool(ChannelId, Random.FRandRange(0.0, Network.FindChannel(ChannelId)->GetLength()));
			return;
		}
		if (Choice <= 4)
		{
			ChangeState(ChannelId);
			return;
		}
		DrawLine();
	}

	int32 GetLargestId(const FForgeMeltNetwork& Network)
	{
		const int32 LargestNodeId = Network.GetNodes().IsEmpty() ? 0 : Network.GetNodes().Last().Id;
		return Network.GetChannels().IsEmpty() ? LargestNodeId : FMath::Max(LargestNodeId, Network.GetChannels().Last().Id);
	}

	TSet<int32> GetAllIds(const FForgeMeltNetwork& Network)
	{
		TSet<int32> Ids;
		for (const FForgeMeltNode& Node : Network.GetNodes())
		{
			Ids.Add(Node.Id);
		}
		for (const FForgeMeltChannel& Channel : Network.GetChannels())
		{
			Ids.Add(Channel.Id);
		}
		return Ids;
	}

	/** @return Whether each entry of the flow belongs to a built channel and lies within it. */
	bool GetIsFlowValid(const FForgeMeltFlow& Flow, const FForgeMeltNetwork& Network)
	{
		constexpr double Tolerance = 0.1;
		for (const FForgeMeltChannel& Channel : Network.GetChannels())
		{
			const FForgeMeltChannelFlow* ChannelFlow = Flow.Find(Channel.Id);
			if (ChannelFlow == nullptr)
			{
				continue;
			}
			const bool bIsHeatValid = ChannelFlow->Heat >= 0.0 && ChannelFlow->Heat <= 1.0;
			const double Largest = Channel.BrokenParts.IsEmpty()
				                       ? Channel.GetLength()
				                       : Channel.GetPartRange(Channel.BrokenParts[0]).X;
			if (not Channel.bIsBuilt || not bIsHeatValid || ChannelFlow->WetLength > Largest + Tolerance)
			{
				return false;
			}
		}
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltNetworkRandomChangesTest, "RTS.ForgeMelt.Network.RandomChanges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltNetworkRandomChangesTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltNetworkTestsPrivate;
	constexpr int32 OperationCount = 400;
	constexpr int32 Seed = 20261223;
	FRandomChanges Changes(Seed);
	FRandomChanges SameChanges(Seed);
	FForgeMeltFlow Flow;
	int32 LargestId = GetLargestId(Changes.Network);
	for (int32 OperationIndex = 0; OperationIndex < OperationCount; ++OperationIndex)
	{
		const TSet<int32> IdsBefore = GetAllIds(Changes.Network);
		Changes.ChangeSomething();
		SameChanges.ChangeSomething();
		Flow.Advance(Changes.Network, 2.0);
		const FString Case = FString::Printf(TEXT("Operation %d (%s)"), OperationIndex, *Changes.Operation);
		bool bAreNewIdsNew = true;
		for (const int32 Id : GetAllIds(Changes.Network))
		{
			bAreNewIdsNew &= IdsBefore.Contains(Id) || Id > LargestId;
		}
		LargestId = FMath::Max(LargestId, GetLargestId(Changes.Network));
		const bool bIsFine =
			TestEqual(Case + TEXT(" keeps the tree right"), GetTreeProblem(Changes.Network), FString()) &&
			TestTrue(Case + TEXT(" uses no id again"), bAreNewIdsNew) &&
			TestTrue(Case + TEXT(" keeps the flow right"), GetIsFlowValid(Flow, Changes.Network)) &&
			TestEqual(Case + TEXT(" gives the same again"), Describe(SameChanges.Network), Describe(Changes.Network));
		if (not bIsFine)
		{
			// What follows would only repeat it.
			return false;
		}
	}
	TestTrue(TEXT("Enough lines were accepted to mean something"), Changes.AcceptedLineCount >= 20);
	return true;
}

#endif
