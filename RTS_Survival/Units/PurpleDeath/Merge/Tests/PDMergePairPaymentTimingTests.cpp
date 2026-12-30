#include "PDMergePairPaymentTiming.h"

#if RTS_WITH_MAP_TESTS && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace PDMergePairTimingTests
{
	using namespace PDMergePairTiming;
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FDonor RamFirst{0, 100, 200, 21, 17, 3};
	const FDonor RamSecond{0, 100, 200, 21, 22, 7};
	const FDonor WalkerFirst{1, 101, 201, 22, 19, 3};
	const FDonor WalkerSecond{1, 101, 201, 22, 19, 9};

	void Remove(FPaymentTiming& Timing, const FDonor& Donor, const int64 AtUs)
	{
		Timing.Removed(Donor, AtUs);
		Timing.ConfirmAbsent(Donor);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergePairRemovalThreshold, "RTS.PDMerge.Pair.PaymentRemoval.Threshold",
	PDMergePairTimingTests::Flags)

bool FPDMergePairRemovalThreshold::RunTest(const FString& Parameters)
{
	using namespace PDMergePairTimingTests;
	for (const int64 Gap : {LimitUs, LimitUs + 1})
	{
		FPaymentTiming Timing;
		Timing.Contact(1, RamFirst);
		Timing.Contact(1, WalkerFirst);
		Timing.Paid(0, 1, 1000000);
		Timing.Paid(1, 1, 1000000);
		Remove(Timing, RamFirst, 1000000 + Gap);
		Remove(Timing, WalkerFirst, 1010000);
		const auto Report = Timing.Report(1);
		TestEqual(TEXT("Two actual credited original removals"), Report.Samples, 2);
		TestEqual(TEXT("Maximum preserves microseconds"), Report.MaxGapUs, Gap);
		TestTrue(TEXT("Maximum identifies host, lane and exact original"), Report.Worst.IsSet() && Report.Worst.GetValue() == RamFirst);
		TestEqual(TEXT("300 ms passes and 300.001 ms fails"), Report.Passed(), Gap == LimitUs);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergePairRemovalReordered, "RTS.PDMerge.Pair.PaymentRemoval.Reordered",
	PDMergePairTimingTests::Flags)

bool FPDMergePairRemovalReordered::RunTest(const FString& Parameters)
{
	using namespace PDMergePairTimingTests;
	FPaymentTiming Timing;
	Remove(Timing, RamFirst, 1900000);
	Timing.Paid(0, 1, 2000000);
	Timing.Contact(1, RamFirst);
	Timing.Contact(1, WalkerFirst);
	Timing.Paid(1, 1, 2050000);
	Timing.Paid(1, 0, 2060000);
	Timing.Paid(1, 1, 2070000);
	Remove(Timing, WalkerFirst, 2250000);
	const auto Report = Timing.Report(1);
	TestTrue(TEXT("Early removal and late identity correlate by exact original"), Report.Passed());
	TestEqual(TEXT("Early removal is a zero-lead sample"), Report.Matched.Num() ? Report.Matched[0].GapUs : -1, int64(0));
	TestEqual(TEXT("Old and duplicate totals preserve the first paid edge"), Report.MaxGapUs, int64(200000));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergePairRemovalMultiCredit, "RTS.PDMerge.Pair.PaymentRemoval.MultiCredit",
	PDMergePairTimingTests::Flags)

bool FPDMergePairRemovalMultiCredit::RunTest(const FString& Parameters)
{
	using namespace PDMergePairTimingTests;
	FPaymentTiming Timing;
	Timing.Contact(1, RamFirst);
	Timing.Contact(2, RamSecond);
	Timing.Paid(0, 2, 3000000);
	Timing.Paid(1, 2, 3000000);
	Timing.Contact(1, WalkerFirst);
	Remove(Timing, WalkerSecond, 3100000);
	Remove(Timing, RamSecond, 3200000);
	Remove(Timing, RamFirst, 3100000);
	Remove(Timing, WalkerFirst, 3100000);
	TestEqual(TEXT("A jump does not assign an unobserved contact from the removal list"), Timing.Report(2).MissingDonors, 1);
	TestFalse(TEXT("Coalesced payment without its donor evidence fails"), Timing.Report(2).Passed());
	Timing.Contact(2, WalkerSecond);
	const auto Report = Timing.Report(2);
	TestTrue(TEXT("Two credits at one guest time keep distinct donor identities"), Report.Passed());
	TestEqual(TEXT("Both credits in both lanes were measured"), Report.Samples, 4);
	TestEqual(TEXT("Removal order does not change the maximum"), Report.MaxGapUs, int64(200000));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDMergePairRemovalMissing, "RTS.PDMerge.Pair.PaymentRemoval.MissingOrSubstituted",
	PDMergePairTimingTests::Flags)

bool FPDMergePairRemovalMissing::RunTest(const FString& Parameters)
{
	using namespace PDMergePairTimingTests;
	FPaymentTiming Timing;
	Timing.Contact(1, RamFirst);
	Timing.Contact(1, WalkerFirst);
	Timing.Paid(0, 1, 4000000);
	Timing.Paid(1, 1, 4000000);
	Timing.ConfirmAbsent(RamFirst);
	Timing.Removed(WalkerFirst, 4050000);
	TestEqual(TEXT("Roster absence alone and unconfirmed destruction are both missing"), Timing.Report(1).MissingRemovals, 2);
	FDonor Replacement = RamFirst;
	++Replacement.Generation;
	Remove(Timing, Replacement, 4050000);
	Timing.ConfirmAbsent(WalkerFirst);
	TestEqual(TEXT("Same slot with another generation cannot discharge the original"), Timing.Report(1).MissingRemovals, 1);
	TestEqual(TEXT("Removal of a substitute is unexpected"), Timing.Report(1).UnexpectedRemovals, 1);
	Timing.Contact(1, Replacement);
	TestTrue(TEXT("A paid ordinal cannot be rebound to a different donor"), Timing.Report(1).bConflictingIdentity);
	TestFalse(TEXT("Incomplete or conflicting evidence cannot pass"), Timing.Report(1).Passed());
	return true;
}
#endif
