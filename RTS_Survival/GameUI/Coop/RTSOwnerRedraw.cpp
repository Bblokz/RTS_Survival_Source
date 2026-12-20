#include "RTSOwnerRedraw.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSOwnerRedrawTest, "RTS.Net.Owner.RedrawOrderAndFrameLimit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSOwnerRedrawTest::RunTest(const FString& Parameters)
{
	FRTSOwnerRedraw Queue;
	constexpr uint64 Limit = FRTSOwnerRedraw::RowsPerFrame;
	for (uint64 Address = 1; Address <= Limit + 2; ++Address)
	{
		Queue.Enqueue({EOwnerField::Choice, Address});
		Queue.Enqueue({EOwnerField::Choice, Address});
	}
	FOwnerKey Row;
	for (uint64 Address = 1; Address <= Limit; ++Address)
	{
		TestTrue(TEXT("Available row"), Queue.Take(1, 0., false, Row));
		TestEqual(TEXT("First invalidation order"), Row.Address, Address);
	}
	TestFalse(TEXT("Same-frame packet shares limit"), Queue.Take(1, 0., false, Row));
	TestTrue(TEXT("Continue next frame"), Queue.Take(2, 0., false, Row));
	TestEqual(TEXT("Oldest outstanding"), Row.Address, Limit + 1);
	Queue.Spent = FRTSOwnerRedraw::SliceSeconds;
	TestFalse(TEXT("Earlier drain used time slice"), Queue.Take(2, 0., false, Row));
	TestTrue(TEXT("Restore drains synchronously"), Queue.Take(2, 0., true, Row));
	TestEqual(TEXT("No dropped rows"), Row.Address, Limit + 2);
	TestTrue(TEXT("No redundant rows"), Queue.IsEmpty());
	Queue.Enqueue(Row);
	Queue.ClearPending();
	TestFalse(TEXT("Replacement invalidates pending work"), Queue.Take(3, 0., false, Row));
	return true;
}
#endif
