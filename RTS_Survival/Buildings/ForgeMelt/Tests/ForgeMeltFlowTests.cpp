// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "ForgeMeltTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/ForgeMelt/ForgeMeltFlow.h"

namespace ForgeMeltFlowTestsPrivate
{
	constexpr double LengthTolerance = 1.0;
	constexpr double HeatTolerance = 0.01;

	double GetWetLength(const FForgeMeltFlow& Flow, const int32 ChannelId)
	{
		const FForgeMeltChannelFlow* ChannelFlow = Flow.Find(ChannelId);
		return ChannelFlow == nullptr ? 0.0 : ChannelFlow->WetLength;
	}

	double GetHeat(const FForgeMeltFlow& Flow, const int32 ChannelId)
	{
		const FForgeMeltChannelFlow* ChannelFlow = Flow.Find(ChannelId);
		return ChannelFlow == nullptr ? -1.0 : ChannelFlow->Heat;
	}

	void AdvanceInSteps(
		FForgeMeltFlow& InOutFlow, const FForgeMeltNetwork& Network, const double Seconds, const int32 StepCount)
	{
		for (int32 StepIndex = 0; StepIndex < StepCount; ++StepIndex)
		{
			InOutFlow.Advance(Network, Seconds / StepCount);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltFlowSpeedTest, "RTS.ForgeMelt.Flow.RunsDownTheTree",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltFlowSpeedTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltFlowTestsPrivate;
	int32 FirstId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(6000.0, FirstId);
	const int32 PoolId = GetEndNodeId(Network, FirstId);
	const int32 SecondId = AddFlow(Network, PoolId, FVector2D(12000.0, 0.0));
	FForgeMeltFlow Flow;
	Flow.Advance(Network, 5.0);
	TestTrue(TEXT("Metal runs 600 a second"), FMath::IsNearlyEqual(GetWetLength(Flow, FirstId), 3000.0, LengthTolerance));
	TestTrue(TEXT("The next channel is dry"), Flow.Find(SecondId) == nullptr);
	TestFalse(TEXT("The pool has none yet"), Flow.GetIsNodeFed(Network, PoolId));
	Flow.Advance(Network, 7.5);
	TestTrue(TEXT("It goes on into the next channel"),
	         FMath::IsNearlyEqual(GetWetLength(Flow, SecondId), 1500.0, LengthTolerance));
	TestTrue(TEXT("The pool is fed"), Flow.GetIsNodeFed(Network, PoolId));
	TestTrue(TEXT("It is still moving"), Flow.GetIsMoving());
	Flow.Advance(Network, 7.6);
	TestTrue(TEXT("The end is fed"), Flow.GetIsNodeFed(Network, GetEndNodeId(Network, SecondId)));
	TestFalse(TEXT("Nothing changes any more"), Flow.GetIsMoving());

	FForgeMeltFlow SmallSteps;
	AdvanceInSteps(SmallSteps, Network, 12.5, 250);
	TestTrue(TEXT("Small time steps give the same"),
	         FMath::IsNearlyEqual(GetWetLength(SmallSteps, SecondId), 1500.0, LengthTolerance));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltFlowStairTest, "RTS.ForgeMelt.Flow.ClimbsStepByStep",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltFlowStairTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltFlowTestsPrivate;
	constexpr int32 StepCount = 5;
	int32 FlowId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(3000.0, FlowId);
	const int32 StairId = AddPart(
		Network, GetEndNodeId(Network, FlowId), MakeStairPart(FVector2D(3000.0, 0.0), 0.0, StepCount, 40.0));
	const FForgeMeltChannel* Stair = Network.FindChannel(StairId);
	if (not TestNotNull(TEXT("The stair is there"), Stair))
	{
		return false;
	}
	const double SecondsToFirstStep = 5.0 + Stair->GetPartRange(0).X / 600.0;
	FForgeMeltFlow Flow;
	Flow.Advance(Network, SecondsToFirstStep + 6.0);
	TestTrue(TEXT("Two steps are full after two half cycles"),
	         FMath::IsNearlyEqual(GetWetLength(Flow, StairId), Stair->GetPartRange(1).Y, LengthTolerance));

	Network.SetPumpBroken(StairId, true);
	Flow.Advance(Network, 1.0);
	TestTrue(TEXT("Without its pump the metal stays"),
	         FMath::IsNearlyEqual(GetWetLength(Flow, StairId), Stair->GetPartRange(1).Y, LengthTolerance));
	const double HeatWithoutPump = GetHeat(Flow, StairId);
	TestTrue(TEXT("It cools"), HeatWithoutPump > 0.0 && HeatWithoutPump < 1.0);
	Network.SetPumpBroken(StairId, false);
	Flow.Advance(Network, 60.0);
	TestTrue(TEXT("With the pump it reaches the head"), Flow.GetIsNodeFed(Network, Stair->EndNodeId));
	Network.SetPartBroken(StairId, 3, true);
	Flow.Advance(Network, 0.1);
	TestTrue(TEXT("The steps below a destroyed one stay full"),
	         FMath::IsNearlyEqual(GetWetLength(Flow, StairId), Stair->GetPartRange(3).X, LengthTolerance));
	TestFalse(TEXT("The head is not fed"), Flow.GetIsNodeFed(Network, Stair->EndNodeId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltFlowHeatTest, "RTS.ForgeMelt.Flow.CoolsAndMelts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltFlowHeatTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltFlowTestsPrivate;
	int32 FirstId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(3000.0, FirstId);
	const int32 SecondId = AddFlow(Network, GetEndNodeId(Network, FirstId), FVector2D(9000.0, 0.0));
	FForgeMeltFlow Flow;
	Flow.Advance(Network, 10.0);
	Network.SetGateOpen(SecondId, false);
	Flow.Advance(Network, 12.5);
	TestTrue(TEXT("Half cold after half the time"), FMath::IsNearlyEqual(GetHeat(Flow, SecondId), 0.5, HeatTolerance));
	TestTrue(TEXT("Before the gate it stays hot"), FMath::IsNearlyEqual(GetHeat(Flow, FirstId), 1.0, HeatTolerance));
	Flow.Advance(Network, 20.0);
	TestTrue(TEXT("Set hard"), FMath::IsNearlyEqual(GetHeat(Flow, SecondId), 0.0, HeatTolerance));
	TestTrue(TEXT("It stays lying there"), FMath::IsNearlyEqual(GetWetLength(Flow, SecondId), 3000.0, LengthTolerance));
	TestFalse(TEXT("Nothing changes any more"), Flow.GetIsMoving());

	Network.SetGateOpen(SecondId, true);
	Flow.Advance(Network, 2.0);
	TestTrue(TEXT("Half molten"), FMath::IsNearlyEqual(GetHeat(Flow, SecondId), 0.5, HeatTolerance));
	TestTrue(TEXT("It does not run yet"), FMath::IsNearlyEqual(GetWetLength(Flow, SecondId), 3000.0, LengthTolerance));
	Flow.Advance(Network, 4.0);
	TestTrue(TEXT("Then it runs on"), FMath::IsNearlyEqual(GetWetLength(Flow, SecondId), 4200.0, LengthTolerance));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltFlowBreakTest, "RTS.ForgeMelt.Flow.BreakLosesMetal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltFlowBreakTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltFlowTestsPrivate;
	int32 FirstId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(8000.0, FirstId);
	const int32 SecondId = AddFlow(Network, GetEndNodeId(Network, FirstId), FVector2D(12000.0, 0.0));
	FForgeMeltFlow Flow;
	Flow.FillAll(Network);
	TestTrue(TEXT("All is full at once"), FMath::IsNearlyEqual(GetWetLength(Flow, SecondId), 4000.0, LengthTolerance));
	TestFalse(TEXT("A full network does not move"), Flow.GetIsMoving());

	Network.SetPartBroken(FirstId, 4, true);
	Flow.Advance(Network, 5.0);
	TestTrue(TEXT("The metal ends at the break"),
	         FMath::IsNearlyEqual(GetWetLength(Flow, FirstId), 3200.0, LengthTolerance));
	TestTrue(TEXT("It stays hot there"), FMath::IsNearlyEqual(GetHeat(Flow, FirstId), 1.0, HeatTolerance));
	TestTrue(TEXT("Downstream it cools"), FMath::IsNearlyEqual(GetHeat(Flow, SecondId), 0.8, HeatTolerance));
	TestTrue(TEXT("Downstream it stays"), FMath::IsNearlyEqual(GetWetLength(Flow, SecondId), 4000.0, LengthTolerance));

	Network.SetPartBroken(FirstId, 4, false);
	Flow.Advance(Network, 60.0);
	TestTrue(TEXT("Repaired, it runs to the end again"),
	         Flow.GetIsNodeFed(Network, GetEndNodeId(Network, SecondId)));
	Network.SetPartBroken(FirstId, 0, true);
	Flow.Advance(Network, 1.0);
	TestTrue(TEXT("Broken at its start it is dry"), Flow.Find(FirstId) == nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FForgeMeltFlowNetworkChangeTest, "RTS.ForgeMelt.Flow.KeepsMetalInNewNetwork",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FForgeMeltFlowNetworkChangeTest::RunTest(const FString& Parameters)
{
	using namespace ForgeMeltTestHelpers;
	using namespace ForgeMeltFlowTestsPrivate;
	int32 MainId = INDEX_NONE;
	FForgeMeltNetwork Network = MakeStraightNetwork(9000.0, MainId);
	FForgeMeltFlow Flow;
	Flow.FillAll(Network);
	const int32 PoolId = Network.InsertPool(MainId, 4000.0);
	const TArray<int32> SecondHalf = Network.GetChannelsFrom(PoolId);
	if (not TestEqual(TEXT("The pool has one channel out of it"), SecondHalf.Num(), 1))
	{
		return false;
	}
	FForgeMeltRoute Branch;
	Branch.Parts.Add(MakeFlowPart(FVector2D(4000.0, 0.0), FVector2D(4000.0, 4000.0)));
	TArray<int32> BranchIds;
	Network.AddRoute(PoolId, Branch, EForgeMeltNodeKind::OpenEnd, BranchIds);
	if (not TestEqual(TEXT("The branch is accepted"), BranchIds.Num(), 1))
	{
		return false;
	}
	Flow.Advance(Network, 0.1);
	TestTrue(TEXT("The first half is full"), FMath::IsNearlyEqual(GetWetLength(Flow, MainId), 4000.0, LengthTolerance));
	TestTrue(TEXT("The second half kept its metal"),
	         FMath::IsNearlyEqual(GetWetLength(Flow, SecondHalf[0]), 5000.0, LengthTolerance));
	TestTrue(TEXT("The planned branch is dry"), Flow.Find(BranchIds[0]) == nullptr);
	TestFalse(TEXT("A planned branch changes nothing"), Flow.GetIsMoving());
	Network.SetChannelBuilt(BranchIds[0], true);
	Flow.Advance(Network, 1.0);
	TestTrue(TEXT("Once built it fills"), FMath::IsNearlyEqual(GetWetLength(Flow, BranchIds[0]), 600.0, LengthTolerance));
	Network.RemoveChannel(BranchIds[0]);
	Flow.Advance(Network, 1.0);
	TestTrue(TEXT("A removed channel is forgotten"), Flow.Find(BranchIds[0]) == nullptr);
	return true;
}

#endif
