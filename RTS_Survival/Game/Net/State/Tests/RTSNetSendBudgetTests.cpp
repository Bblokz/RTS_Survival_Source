// Copyright (C) Bas Blokzijl - All rights reserved.

// QA for FRTSNetSendBudget: what the buckets hold, how they refill, that a refused send takes nothing, that
// movement stops at its own limit while events still get through, and that the bytes let through over time are
// the rates.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include <limits>

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Net/State/RTSNetSendBudget.h"

namespace RTSNetSendBudgetTestsPrivate
{
	constexpr double Tolerance = 1.e-6;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSendBudgetRefillTest, "RTS.Net.State.Budget.TakeAndRefill",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSendBudgetRefillTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSendBudgetTestsPrivate;
	// Values from the independent Python model (scratchpad netstate_model.py): 1000 bytes/s, a burst of 0.1 s
	// and a largest send of 50 bytes give a bucket of 100 bytes. Movement has the same rate here, so only the
	// total decides. The times are whole multiples of 1/64 s, which a double holds exactly: a refill then gives
	// exactly the bytes named, and a send of just that size is not refused over a last bit.
	FRTSNetSendBudget Budget;
	Budget.SetRate(1000.0, 1000.0, 50);
	TestEqual(TEXT("Bucket size"), Budget.GetCapacityBytes(), 100.0, Tolerance);
	TestEqual(TEXT("The bucket starts full"), Budget.GetAvailableBytes(), 100.0, Tolerance);
	Budget.Refill(16.0);
	TestEqual(TEXT("The first refill only sets the time"), Budget.GetAvailableBytes(), 100.0, Tolerance);

	TestTrue(TEXT("60 bytes fit"), Budget.TryTake(ERTSNetSendClass::Events, 60, true) == ERTSNetSendBudgetResult::Taken);
	TestEqual(TEXT("40 bytes are left"), Budget.GetAvailableBytes(), 40.0, Tolerance);
	TestTrue(TEXT("60 more do not fit"),
	         Budget.TryTake(ERTSNetSendClass::Events, 60, true) == ERTSNetSendBudgetResult::OverBudget);
	TestEqual(TEXT("A refused send takes nothing"), Budget.GetAvailableBytes(), 40.0, Tolerance);

	Budget.Refill(16.03125);
	TestEqual(TEXT("A 32nd of a second gives 31.25 bytes"), Budget.GetAvailableBytes(), 71.25, Tolerance);
	TestTrue(TEXT("60 bytes fit again"),
	         Budget.TryTake(ERTSNetSendClass::Heartbeat, 60, true) == ERTSNetSendBudgetResult::Taken);
	TestTrue(TEXT("12 bytes are more than the 11.25 left"),
	         Budget.TryTake(ERTSNetSendClass::Heartbeat, 12, true) == ERTSNetSendBudgetResult::OverBudget);
	TestTrue(TEXT("11 bytes fit"), Budget.TryTake(ERTSNetSendClass::Heartbeat, 11, true) == ERTSNetSendBudgetResult::Taken);
	Budget.Refill(16.046875);
	TestEqual(TEXT("A 64th of a second gives 15.625 bytes"), Budget.GetAvailableBytes(), 15.875, Tolerance);
	TestTrue(TEXT("Take all but the fraction"),
	         Budget.TryTake(ERTSNetSendClass::Heartbeat, 15, true) == ERTSNetSendBudgetResult::Taken);
	// The budget counts in fractions of a byte; a send is whole bytes.
	TestEqual(TEXT("Less than a byte is left"), Budget.GetAvailableBytes(), 0.875, Tolerance);
	TestTrue(TEXT("One byte is too many for a bucket with less than one"),
	         Budget.TryTake(ERTSNetSendClass::Heartbeat, 1, true) == ERTSNetSendBudgetResult::OverBudget);
	TestTrue(TEXT("Zero bytes always fit"),
	         Budget.TryTake(ERTSNetSendClass::Heartbeat, 0, true) == ERTSNetSendBudgetResult::Taken);

	Budget.Refill(21.046875);
	TestEqual(TEXT("A long pause fills the bucket and no more"), Budget.GetAvailableBytes(), 100.0, Tolerance);
	TestTrue(TEXT("Empty the bucket"), Budget.TryTake(ERTSNetSendClass::Events, 100, true) == ERTSNetSendBudgetResult::Taken);
	Budget.Refill(14.0);
	TestEqual(TEXT("A time that ran back adds nothing"), Budget.GetAvailableBytes(), 0.0, Tolerance);
	Budget.Refill(21.0625);
	TestEqual(TEXT("Time counts on from the latest time seen"), Budget.GetAvailableBytes(), 15.625, Tolerance);
	Budget.Refill(std::numeric_limits<double>::quiet_NaN());
	TestEqual(TEXT("A time that is not a number adds nothing"), Budget.GetAvailableBytes(), 15.625, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSendBudgetNotReadyTest, "RTS.Net.State.Budget.ConnectionNotReady",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSendBudgetNotReadyTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSendBudgetTestsPrivate;
	FRTSNetSendBudget Budget;
	Budget.SetRate(1000.0, 1000.0, 50);
	TestTrue(TEXT("A connection without room refuses the send"),
	         Budget.TryTake(ERTSNetSendClass::Movement, 10, false) == ERTSNetSendBudgetResult::ConnectionNotReady);
	TestEqual(TEXT("And the budget is as before"), Budget.GetAvailableBytes(), 100.0, Tolerance);
	TestEqual(TEXT("And the movement share is as before"), Budget.GetMovementAvailableBytes(), 100.0, Tolerance);
	// The connection is asked first: a send that fits neither is reported as the connection's refusal.
	TestTrue(TEXT("The connection's refusal comes before the budget's"),
	         Budget.TryTake(ERTSNetSendClass::Events, 5000, false) == ERTSNetSendBudgetResult::ConnectionNotReady);
	TestTrue(TEXT("The same send with room on the connection"),
	         Budget.TryTake(ERTSNetSendClass::Movement, 10, true) == ERTSNetSendBudgetResult::Taken);
	TestEqual(TEXT("Now the bytes are gone"), Budget.GetAvailableBytes(), 90.0, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSendBudgetMovementLimitTest, "RTS.Net.State.Budget.MovementLimitLeavesRoom",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSendBudgetMovementLimitTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSendBudgetTestsPrivate;
	// 9000 bytes/s in all, 6000 of them for movement: buckets of 900 and 600 bytes.
	FRTSNetSendBudget Budget;
	Budget.SetRate(9000.0, 6000.0, 100);
	Budget.Refill(1.0);
	TestEqual(TEXT("Total bucket"), Budget.GetCapacityBytes(), 900.0, Tolerance);
	TestEqual(TEXT("Movement bucket"), Budget.GetMovementCapacityBytes(), 600.0, Tolerance);

	TestTrue(TEXT("Movement takes its whole share"),
	         Budget.TryTake(ERTSNetSendClass::Movement, 600, true) == ERTSNetSendBudgetResult::Taken);
	TestEqual(TEXT("Movement counts against the total too"), Budget.GetAvailableBytes(), 300.0, Tolerance);
	TestTrue(TEXT("More movement is refused by its own limit though the total has room"),
	         Budget.TryTake(ERTSNetSendClass::Movement, 100, true) == ERTSNetSendBudgetResult::OverClassLimit);
	TestEqual(TEXT("The refused movement took nothing from the total"), Budget.GetAvailableBytes(), 300.0, Tolerance);
	TestEqual(TEXT("Nor from its share"), Budget.GetMovementAvailableBytes(), 0.0, Tolerance);
	TestTrue(TEXT("An event of the same size gets through"),
	         Budget.TryTake(ERTSNetSendClass::Events, 100, true) == ERTSNetSendBudgetResult::Taken);
	TestTrue(TEXT("So does a heartbeat"),
	         Budget.TryTake(ERTSNetSendClass::Heartbeat, 100, true) == ERTSNetSendBudgetResult::Taken);
	TestEqual(TEXT("Events and heartbeats leave the movement share alone"), Budget.GetMovementAvailableBytes(), 0.0,
	          Tolerance);
	TestEqual(TEXT("What is left of the total"), Budget.GetAvailableBytes(), 100.0, Tolerance);

	// Events may use the whole total; movement is then refused by the total, not by its share.
	Budget.Refill(1.0625);
	TestEqual(TEXT("A 16th of a second gives movement 375 bytes"), Budget.GetMovementAvailableBytes(), 375.0, Tolerance);
	TestEqual(TEXT("A 16th of a second gives the total 562.5 bytes"), Budget.GetAvailableBytes(), 662.5, Tolerance);
	TestTrue(TEXT("Events use the total up"),
	         Budget.TryTake(ERTSNetSendClass::Events, 600, true) == ERTSNetSendBudgetResult::Taken);
	TestTrue(TEXT("Movement within its share is refused by the total"),
	         Budget.TryTake(ERTSNetSendClass::Movement, 100, true) == ERTSNetSendBudgetResult::OverBudget);
	TestEqual(TEXT("A send refused by the total keeps its share"), Budget.GetMovementAvailableBytes(), 375.0, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSendBudgetRateRulesTest, "RTS.Net.State.Budget.RateRules",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSendBudgetRateRulesTest::RunTest(const FString& Parameters)
{
	using namespace RTSNetSendBudgetTestsPrivate;
	FRTSNetSendBudget Budget;
	TestEqual(TEXT("A new budget has the default rate"), Budget.GetBytesPerSecond(), 90000.0, Tolerance);
	TestEqual(TEXT("A new budget has the default movement rate"), Budget.GetMovementBytesPerSecond(), 60000.0, Tolerance);
	TestEqual(TEXT("A new budget holds a tenth of a second"), Budget.GetCapacityBytes(), 9000.0, Tolerance);
	TestEqual(TEXT("A new movement share holds a tenth of a second"), Budget.GetMovementCapacityBytes(), 6000.0, Tolerance);

	Budget.SetRate(0.0, 0.0, 916);
	TestEqual(TEXT("Rate zero means the default"), Budget.GetBytesPerSecond(), 90000.0, Tolerance);
	TestEqual(TEXT("Movement rate zero means its default"), Budget.GetMovementBytesPerSecond(), 60000.0, Tolerance);
	TestEqual(TEXT("Default bucket"), Budget.GetCapacityBytes(), 9000.0, Tolerance);
	Budget.SetRate(-5.0, -5.0, 916);
	TestEqual(TEXT("A negative rate means the default"), Budget.GetBytesPerSecond(), 90000.0, Tolerance);
	Budget.SetRate(40000.0, 0.0, 916);
	TestEqual(TEXT("A rate in range is taken as given"), Budget.GetBytesPerSecond(), 40000.0, Tolerance);
	TestEqual(TEXT("The movement share is never above the total"), Budget.GetMovementBytesPerSecond(), 40000.0, Tolerance);
	TestEqual(TEXT("SetRate fills the bucket"), Budget.GetAvailableBytes(), 4000.0, Tolerance);
	Budget.SetRate(40000.0, 25000.0, 916);
	TestEqual(TEXT("A movement rate in range is taken as given"), Budget.GetMovementBytesPerSecond(), 25000.0, Tolerance);
	TestEqual(TEXT("SetRate fills the movement share"), Budget.GetMovementAvailableBytes(), 2500.0, Tolerance);

	Budget.SetRate(10.0, 10.0, 916);
	TestEqual(TEXT("A rate too low for heartbeats is raised"), Budget.GetBytesPerSecond(), 1000.0, Tolerance);
	// No bucket is smaller than the largest send, or that send could never go out.
	TestEqual(TEXT("The bucket holds the largest send"), Budget.GetCapacityBytes(), 916.0, Tolerance);
	TestEqual(TEXT("The movement share holds the largest send"), Budget.GetMovementCapacityBytes(), 916.0, Tolerance);
	TestTrue(TEXT("The largest send fits full buckets"),
	         Budget.TryTake(ERTSNetSendClass::Movement, 916, true) == ERTSNetSendBudgetResult::Taken);
	Budget.SetRate(std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN(), 916);
	TestEqual(TEXT("A rate that is not a number gives the lowest rate"), Budget.GetBytesPerSecond(), 1000.0, Tolerance);
	TestEqual(TEXT("A movement rate that is not a number gives the lowest rate"), Budget.GetMovementBytesPerSecond(),
	          1000.0, Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSNetSendBudgetSustainedRateTest, "RTS.Net.State.Budget.SustainedRates",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSNetSendBudgetSustainedRateTest::RunTest(const FString& Parameters)
{
	// Movement always has a full batch waiting and is asked first; events take what is left. At frame rates
	// from 20 to 120, over ten seconds: movement gets its 60,000 bytes/s and no more, events get the 30,000
	// that are left, and together they stay inside the 90,000. Each may be over by the bucket it started with
	// and under by one batch that is still waiting.
	constexpr int32 BatchBytes = 916;
	constexpr double RunSeconds = 10.0;
	const double FrameRates[] = {20.0, 60.0, 120.0};
	for (const double FrameRate : FrameRates)
	{
		FRTSNetSendBudget Budget;
		Budget.SetRate(FRTSNetSendBudget::DefaultBytesPerSecond, FRTSNetSendBudget::DefaultMovementBytesPerSecond,
		               BatchBytes);
		double MovementBytes = 0.0;
		double EventBytes = 0.0;
		const int32 Frames = static_cast<int32>(RunSeconds * FrameRate);
		for (int32 Frame = 0; Frame <= Frames; ++Frame)
		{
			Budget.Refill(500.0 + Frame / FrameRate);
			while (Budget.TryTake(ERTSNetSendClass::Movement, BatchBytes, true) == ERTSNetSendBudgetResult::Taken)
			{
				MovementBytes += BatchBytes;
			}
			while (Budget.TryTake(ERTSNetSendClass::Events, BatchBytes, true) == ERTSNetSendBudgetResult::Taken)
			{
				EventBytes += BatchBytes;
			}
		}
		const double MovementRateBytes = FRTSNetSendBudget::DefaultMovementBytesPerSecond * RunSeconds;
		const double TotalRateBytes = FRTSNetSendBudget::DefaultBytesPerSecond * RunSeconds;
		const bool bIsMovementInRange = MovementBytes <= MovementRateBytes + Budget.GetMovementCapacityBytes()
			&& MovementBytes >= MovementRateBytes - BatchBytes;
		const double TotalBytes = MovementBytes + EventBytes;
		const bool bIsTotalInRange = TotalBytes <= TotalRateBytes + Budget.GetCapacityBytes()
			&& TotalBytes >= TotalRateBytes - BatchBytes;
		// What movement may not use really reaches the events.
		const bool bHaveEventsRoom = EventBytes >= TotalRateBytes - MovementRateBytes - 2.0 * BatchBytes;
		if (not bIsMovementInRange || not bIsTotalInRange || not bHaveEventsRoom)
		{
			AddError(FString::Printf(
				TEXT("At %.0f fps in %.0f s: movement %.0f bytes (rate gives %.0f), events %.0f, total %.0f (rate gives %.0f)"),
				FrameRate, RunSeconds, MovementBytes, MovementRateBytes, EventBytes, TotalBytes, TotalRateBytes));
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
