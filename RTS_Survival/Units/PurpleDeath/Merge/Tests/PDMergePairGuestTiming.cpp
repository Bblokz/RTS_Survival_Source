#include "PDMergePair.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/PDMerge.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDMergePairTiming
{
	int64 GuestNowUs()
	{
		return FMath::RoundToInt64(FPlatformTime::Seconds() * 1000000.0);
	}
}

bool UPDMergePair::MeasuresGuestPayments() const
{
	return not bM_Host && (M_Case == TEXT("StartFeed") || M_Case == TEXT("Feed") || M_Case == TEXT("FeedReverse"));
}

bool UPDMergePair::BeginGuestPaymentTiming(ARTSNetStateChannel& Channel)
{
	const auto& Squads = Channel.GetClientSquads();
	const uint32 Anchor = Squads.GetMergeAnchorGeneration();
	if (not Anchor || not Squads.HasMergeRosterAnchor())
	{
		return false;
	}
	for (const FLane& Lane : M_Lanes)
	{
		for (const auto& Pack : Lane.Originals)
		{
			for (const FBody& Body : Pack)
			{
				AActor* Puppet = Body.Actor.Get();
				if (not IsValid(Puppet) || Puppet->IsActorBeingDestroyed())
				{
					UnbindGuestPaymentTiming();
					return false;
				}
				Puppet->OnDestroyed.AddUniqueDynamic(this, &UPDMergePair::ObserveGuestPuppetDestroyed);
			}
		}
	}
	M_TimingChannel = &Channel;
	M_TimingAnchor = Anchor;
	return true;
}

bool UPDMergePair::HasTimingAnchor() const
{
	const ARTSNetStateChannel* Channel = M_TimingChannel.Get();
	const FRTSMatchStart* Start = FRTSMatchStart::Find(GetWorld());
	return M_TimingAnchor && IsValid(Channel) && Start && Start->Channel.Get() == Channel
		&& Start->Barrier.Proposal.Epoch == M_Epoch && Channel->GetClientSquads().HasMergeRosterAnchor()
		&& Channel->GetClientSquads().GetMergeAnchorGeneration() == M_TimingAnchor;
}

PDMergePairTiming::FDonor UPDMergePair::TimingDonor(const int32 LaneIndex, const int32 Pack, const FBody& Body) const
{
	const FLane& Lane = M_Lanes[LaneIndex];
	return {LaneIndex, Lane.Keys[0], Lane.Keys[Pack + 1], Lane.SquadIds[Pack], Body.Generation, Body.Slot};
}

void UPDMergePair::ObserveGuestPresentation(const ARTSNetStateChannel& Channel, const AActor& Host,
	const FPDMergeSnapshot& Presented)
{
	UWorld* World = Channel.GetWorld();
	UPDMergePair* Pair = World ? World->GetSubsystem<UPDMergePair>() : nullptr;
	if (not IsValid(Pair) || Pair->bM_Finished || not Pair->MeasuresGuestPayments() || not Pair->M_TimingAnchor
		|| Pair->M_TimingChannel.Get() != &Channel)
	{
		return;
	}
	Pair->RecordGuestPresentation(Host, Presented);
}

void UPDMergePair::RecordGuestPresentation(const AActor& Host, const FPDMergeSnapshot& Presented)
{
	const int64 NowUs = PDMergePairTiming::GuestNowUs();
	const int32 LaneIndex = M_Lanes[0].Actors[0].Get() == &Host ? 0 : M_Lanes[1].Actors[0].Get() == &Host ? 1 : INDEX_NONE;
	if (LaneIndex == INDEX_NONE)
	{
		return;
	}
	if (not HasTimingAnchor())
	{
		bM_TimingAnchorLost = true;
		return;
	}
	FPDMergeSnapshot Applied;
	if (not PDMerge::Read(Host, Applied) || Applied.Revision != Presented.Revision || Applied.Paid != Presented.Paid)
	{
		return;
	}
	M_PaymentTiming.Paid(LaneIndex, Applied.Paid, NowUs);
	if (Applied.FeedEndSeconds <= 0.0)
	{
		return;
	}
	const ASquadUnit* Member = Applied.FeedingMember.Get();
	const FLane& Lane = M_Lanes[LaneIndex];
	const auto& Squads = M_TimingChannel->GetClientSquads();
	for (int32 Pack = 0; IsValid(Member) && Pack < UE_ARRAY_COUNT(Lane.Originals); ++Pack)
	{
		const FBody* Body = Lane.Originals[Pack].FindByPredicate([Member](const FBody& Original)
		{
			return Original.Actor.Get() == Member;
		});
		if (Body)
		{
			const FRTSNetSquadSlotId Slot{Lane.SquadIds[Pack], Body->Slot};
			if (Squads.GetMergeSlotGeneration(Slot) != Body->Generation)
			{
				bM_TimingUnknownDonor = true;
				return;
			}
			M_PaymentTiming.Contact(Applied.Paid + 1, TimingDonor(LaneIndex, Pack, *Body));
			return;
		}
	}
	bM_TimingUnknownDonor = true;
}

void UPDMergePair::ObserveGuestPuppetDestroyed(AActor* Puppet)
{
	if (bM_Finished || not M_TimingAnchor || not Puppet)
	{
		return;
	}
	const int64 NowUs = PDMergePairTiming::GuestNowUs();
	bM_TimingAnchorLost |= not HasTimingAnchor();
	const TWeakObjectPtr<AActor> Identity(Puppet);
	for (int32 LaneIndex = 0; LaneIndex < UE_ARRAY_COUNT(M_Lanes); ++LaneIndex)
	{
		const FLane& Lane = M_Lanes[LaneIndex];
		for (int32 Pack = 0; Pack < UE_ARRAY_COUNT(Lane.Originals); ++Pack)
		{
			const FBody* Body = Lane.Originals[Pack].FindByPredicate([&Identity](const FBody& Original)
			{
				return Original.Actor.HasSameIndexAndSerialNumber(Identity);
			});
			if (Body)
			{
				M_PaymentTiming.Removed(TimingDonor(LaneIndex, Pack, *Body), NowUs);
				return;
			}
		}
	}
}

void UPDMergePair::UnbindGuestPaymentTiming()
{
	if (not MeasuresGuestPayments())
	{
		return;
	}
	for (const FLane& Lane : M_Lanes)
	{
		for (const auto& Pack : Lane.Originals)
		{
			for (const FBody& Body : Pack)
			{
				if (AActor* Puppet = Body.Actor.Get(); IsValid(Puppet))
				{
					Puppet->OnDestroyed.RemoveDynamic(this, &UPDMergePair::ObserveGuestPuppetDestroyed);
				}
			}
		}
	}
}

const TCHAR* UPDMergePair::FinishGuestPaymentTiming()
{
	using namespace PDMergePairTiming;
	bM_TimingAnchorLost |= not HasTimingAnchor();
	if (not bM_TimingAnchorLost)
	{
		const auto& Squads = M_TimingChannel->GetClientSquads();
		for (int32 LaneIndex = 0; LaneIndex < UE_ARRAY_COUNT(M_Lanes); ++LaneIndex)
		{
			const FLane& Lane = M_Lanes[LaneIndex];
			for (int32 Pack = 0; Pack < UE_ARRAY_COUNT(Lane.Originals); ++Pack)
			{
				for (const FBody& Body : Lane.Originals[Pack])
				{
					const FRTSNetSquadSlotId Slot{Lane.SquadIds[Pack], Body.Slot};
					if (not Squads.GetRoster().GetHasSlot(Slot.SquadId, Slot.Slot) && Squads.GetTable().FindIndex(Slot) == INDEX_NONE)
					{
						// Roster absence corroborates a destruction edge. It cannot supply its time.
						M_PaymentTiming.ConfirmAbsent(TimingDonor(LaneIndex, Pack, Body));
					}
				}
			}
		}
	}
	const FReport Report = M_PaymentTiming.Report();
	for (const auto& Sample : Report.Matched)
	{
		const FDonor& Donor = Sample.Donor;
		Log(TEXT("payment_removal"), FString::Printf(TEXT("lane=%d host_key=%llu source_key=%llu paid=%d squad=%u slot=%u slot_gen=%u paid_us=%lld removed_us=%lld gap_ms=%.3f"),
			Donor.Lane, Donor.Host, Donor.Source, Sample.Paid, Donor.Squad, Donor.Slot, Donor.Generation,
			Sample.PaidUs, Sample.RemovedUs, double(Sample.GapUs) / 1000.0));
	}
	const FDonor Worst = Report.Worst.Get(FDonor{});
	Log(TEXT("payment_removal_summary"), FString::Printf(TEXT("samples=%d expected=%d max_gap_ms=%.3f lane=%d host_key=%llu source_key=%llu paid=%d squad=%u slot=%u slot_gen=%u missing_payments=%d missing_donors=%d missing_removals=%d unexpected_removals=%d conflicted=%d unknown_donor=%d anchor_lost=%d"),
		Report.Samples, Report.Expected, double(Report.MaxGapUs) / 1000.0, Worst.Lane, Worst.Host, Worst.Source,
		Report.WorstPaid, Worst.Squad, Worst.Slot, Worst.Generation, Report.MissingPayments, Report.MissingDonors,
		Report.MissingRemovals, Report.UnexpectedRemovals, Report.bConflictingIdentity, bM_TimingUnknownDonor, bM_TimingAnchorLost));
	if (Report.MaxGapUs > LimitUs)
	{
		return TEXT("guest_payment_leads_puppet_removal_over_300ms");
	}
	return Report.Passed() && not bM_TimingAnchorLost && not bM_TimingUnknownDonor
		? nullptr : TEXT("missing_or_conflicting_guest_payment_removal_evidence");
}
#else
void UPDMergePair::ObserveGuestPuppetDestroyed(AActor*)
{
}
#endif
