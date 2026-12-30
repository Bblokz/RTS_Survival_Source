#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
namespace PDMergePairTiming
{
	inline constexpr int32 Lanes = 2;
	inline constexpr int32 PaymentsPerLane = 12;
	inline constexpr int64 LimitUs = 300000;

	struct FDonor
	{
		int32 Lane = INDEX_NONE;
		uint64 Host = 0;
		uint64 Source = 0;
		uint32 Squad = 0;
		uint32 Generation = 0;
		uint8 Slot = 0;
		bool operator==(const FDonor& Other) const = default;
	};

	struct FReport
	{
		struct FSample
		{
			FDonor Donor;
			int32 Paid = 0;
			int64 PaidUs = 0;
			int64 RemovedUs = 0;
			int64 GapUs = 0;
		};

		TArray<FSample> Matched;
		int32 Expected = 0;
		int32 Samples = 0;
		int32 MissingPayments = 0;
		int32 MissingDonors = 0;
		int32 MissingRemovals = 0;
		int32 UnexpectedRemovals = 0;
		bool bConflictingIdentity = false;
		int64 MaxGapUs = 0;
		int32 WorstPaid = 0;
		TOptional<FDonor> Worst;

		bool Passed() const
		{
			return Expected > 0 && Samples == Expected && not bConflictingIdentity && not MissingPayments && not MissingDonors && not MissingRemovals
				&& not UnexpectedRemovals && MaxGapUs <= LimitUs;
		}
	};

	/** @brief Matches presented credit ordinals to observed original identities and local destruction edges. */
	class FPaymentTiming
	{
	public:
		void Contact(int32 Ordinal, const FDonor& Donor);
		void Paid(int32 Lane, int32 Total, int64 NowUs);
		void Removed(const FDonor& Donor, int64 NowUs);
		void ConfirmAbsent(const FDonor& Donor);
		FReport Report(int32 ExpectedPerLane = PaymentsPerLane) const;

	private:
		struct FCredit
		{
			TOptional<FDonor> Donor;
			TOptional<int64> PaidUs;
		};
		struct FRemoval
		{
			FDonor Donor;
			int64 RemovedUs = 0;
			bool bAbsent = false;
		};

		FCredit M_Credits[Lanes][PaymentsPerLane];
		TArray<FRemoval> M_Removals;
		int32 M_Paid[Lanes] = {};
		bool bM_ConflictingIdentity = false;
	};
}
#endif
