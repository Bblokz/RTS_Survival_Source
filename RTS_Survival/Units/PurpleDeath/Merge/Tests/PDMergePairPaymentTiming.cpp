#include "PDMergePairPaymentTiming.h"

#if RTS_WITH_MAP_TESTS
namespace PDMergePairTiming
{
	void FPaymentTiming::Contact(const int32 Ordinal, const FDonor& Donor)
	{
		if (Donor.Lane < 0 || Donor.Lane >= Lanes || Ordinal < 1 || Ordinal > PaymentsPerLane
			|| not Donor.Host || not Donor.Source || not Donor.Squad || not Donor.Generation)
		{
			bM_ConflictingIdentity = true;
			return;
		}
		FCredit& Credit = M_Credits[Donor.Lane][Ordinal - 1];
		if (Credit.PaidUs.IsSet() && Credit.Donor.IsSet() && Credit.Donor.GetValue() != Donor)
		{
			bM_ConflictingIdentity = true;
			return;
		}
		// A new contact before payment can supersede an interrupted attempt at the same ordinal.
		Credit.Donor = Donor;
	}

	void FPaymentTiming::Paid(const int32 Lane, const int32 Total, const int64 NowUs)
	{
		if (Lane < 0 || Lane >= Lanes || Total < 0 || Total > PaymentsPerLane)
		{
			bM_ConflictingIdentity = true;
			return;
		}
		// Duplicate or reordered totals cannot move the first presentation edge for an ordinal.
		for (int32 Index = M_Paid[Lane]; Index < Total; ++Index)
		{
			M_Credits[Lane][Index].PaidUs = NowUs;
		}
		M_Paid[Lane] = FMath::Max(M_Paid[Lane], Total);
	}

	void FPaymentTiming::Removed(const FDonor& Donor, const int64 NowUs)
	{
		if (not M_Removals.ContainsByPredicate([&Donor](const FRemoval& Entry) { return Entry.Donor == Donor; }))
		{
			M_Removals.Add({Donor, NowUs, false});
		}
	}

	void FPaymentTiming::ConfirmAbsent(const FDonor& Donor)
	{
		if (FRemoval* Entry = M_Removals.FindByPredicate([&Donor](const FRemoval& Item) { return Item.Donor == Donor; }))
		{
			Entry->bAbsent = true;
		}
	}

	FReport FPaymentTiming::Report(const int32 ExpectedPerLane) const
	{
		FReport Out;
		const int32 Expected = FMath::Clamp(ExpectedPerLane, 0, PaymentsPerLane);
		Out.Expected = Expected * Lanes;
		Out.bConflictingIdentity = bM_ConflictingIdentity;
		TArray<FDonor> Credited;
		for (int32 Lane = 0; Lane < Lanes; ++Lane)
		{
			for (int32 Index = 0; Index < Expected; ++Index)
			{
				const FCredit& Credit = M_Credits[Lane][Index];
				if (not Credit.PaidUs.IsSet())
				{
					++Out.MissingPayments;
					continue;
				}
				if (not Credit.Donor.IsSet())
				{
					++Out.MissingDonors;
					continue;
				}
				const FDonor& Donor = Credit.Donor.GetValue();
				if (Credited.Contains(Donor))
				{
					Out.bConflictingIdentity = true;
					continue;
				}
				Credited.Add(Donor);
				const FRemoval* Removal = M_Removals.FindByPredicate([&Donor](const FRemoval& Entry) { return Entry.Donor == Donor; });
				if (not Removal || not Removal->bAbsent)
				{
					++Out.MissingRemovals;
					continue;
				}
				++Out.Samples;
				const int64 GapUs = FMath::Max<int64>(0, Removal->RemovedUs - Credit.PaidUs.GetValue());
				Out.Matched.Add({Donor, Index + 1, Credit.PaidUs.GetValue(), Removal->RemovedUs, GapUs});
				if (not Out.Worst.IsSet() || GapUs > Out.MaxGapUs)
				{
					Out.MaxGapUs = GapUs;
					Out.Worst = Donor;
					Out.WorstPaid = Index + 1;
				}
			}
		}
		for (const FRemoval& Removal : M_Removals)
		{
			Out.UnexpectedRemovals += not Credited.Contains(Removal.Donor);
		}
		return Out;
	}
}
#endif
