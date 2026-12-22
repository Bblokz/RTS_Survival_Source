#include "RTSStartBarrier.h"

namespace RTSStart
{
	constexpr int64 MaxUncertainty = 50000;
	constexpr int64 MaxSpan = 10000;
	constexpr int64 SeenMargin = Second / 2;

	FRTSStartFailure Difference(const TCHAR* Field, const uint32 Expected, const uint32 Actual)
	{
		return {Field, LexToString(Expected), LexToString(Actual)};
	}
}

FRTSStartFailure FRTSStartFailure::Check(const FRTSReadyReport& Report)
{
	using namespace RTSStart;
	if (not Report.FailedKey.IsEmpty() || Report.Loaded != Report.Classes)
	{
		return {TEXT("MissingClass"), LexToString(Report.Classes),
			Report.FailedKey.IsEmpty() ? LexToString(Report.Loaded) : Report.FailedKey};
	}
	if (Report.Samples < Samples || Report.Uncertainty > MaxUncertainty || Report.Rtt > 2 * Report.Uncertainty)
	{
		return {TEXT("Clock"), TEXT("settled"), TEXT("unsettled")};
	}
	if (Report.Mask != Prerequisites)
	{
		return Difference(TEXT("Prerequisites"), Prerequisites, Report.Mask);
	}
	return {};
}

FRTSStartFailure FRTSStartFailure::Compare(const FRTSReadyReport& Host, const FRTSReadyReport& Guest)
{
	using namespace RTSStart;
	const auto Local = Check(Host);
	if (Local.Failed())
	{
		return Local;
	}
	if (Host.Protocol != Guest.Protocol)
	{
		return Difference(TEXT("Protocol"), Host.Protocol, Guest.Protocol);
	}
	if (Host.Format != Guest.Format)
	{
		return Difference(TEXT("Format"), Host.Format, Guest.Format);
	}
	if (not Host.Map.Equals(Guest.Map, ESearchCase::CaseSensitive))
	{
		return {TEXT("Map"), Host.Map, Guest.Map};
	}
	if (not Host.PackageHash.Equals(Guest.PackageHash, ESearchCase::CaseSensitive))
	{
		return {TEXT("Package"), Host.PackageHash, Guest.PackageHash};
	}
	if (not Host.SetupHash.Equals(Guest.SetupHash, ESearchCase::CaseSensitive))
	{
		return {TEXT("Setup"), Host.SetupHash, Guest.SetupHash};
	}
	if (Host.MapCount != Guest.MapCount)
	{
		return Difference(TEXT("MapCount"), Host.MapCount, Guest.MapCount);
	}
	if (Host.Checksum != Guest.Checksum)
	{
		return Difference(TEXT("Checksum"), Host.Checksum, Guest.Checksum);
	}
	if (Host.Classes != Guest.Classes)
	{
		return Difference(TEXT("ClassCount"), Host.Classes, Guest.Classes);
	}
	if (not Host.ManifestHash.Equals(Guest.ManifestHash, ESearchCase::CaseSensitive))
	{
		return {TEXT("Manifest"), Host.ManifestHash, Guest.ManifestHash};
	}
	if (Host.Events != Guest.Events)
	{
		return Difference(TEXT("EventMode"), Host.Events, Guest.Events);
	}
	if (Host.Epoch != Guest.Epoch)
	{
		return Difference(TEXT("Epoch"), Host.Epoch, Guest.Epoch);
	}
	return Check(Guest);
}

void FRTSMatchClock::Add(const uint32 Id, const int64 Sent, const int64 Arrival, const int64 Reply, const int64 Received)
{
	if (Id <= LastId || Sent <= 0 || Arrival <= 0 || Reply < Arrival || Received < Sent
		|| Received - Sent >= RTSStart::Fresh || Reply - Arrival > Received - Sent)
	{
		return;
	}
	LastId = Id;
	if (Window.Num() == RTSStart::Samples)
	{
		Window.RemoveAt(0, 1, EAllowShrinking::No);
	}
	const int64 RoundTrip = (Received - Sent) - (Reply - Arrival);
	Window.Add(FSample{RoundTrip, Arrival - Sent - RoundTrip / 2, Received});
}

bool FRTSMatchClock::Settle(const int64 Now, FRTSReadyReport& Report)
{
	using namespace RTSStart;
	constexpr int64 WindowAge = 3 * Second;
	if (Window.Num() != Samples || Now - Window.Last().Received >= Fresh || Now - Window[0].Received > WindowAge)
	{
		return false;
	}
	auto Ranked = Window;
	Ranked.Sort([](const FSample& Left, const FSample& Right)
	{
		return Left.Rtt < Right.Rtt;
	});
	constexpr int32 Best = 4;
	Ranked.SetNum(Best);
	const int64 Worst = Ranked.Last().Rtt;
	Ranked.Sort([](const FSample& Left, const FSample& Right)
	{
		return Left.Offset < Right.Offset;
	});
	const int64 Span = Ranked.Last().Offset - Ranked[0].Offset;
	const int64 Error = (Worst + 1) / 2 + Span;
	if (Span > MaxSpan || Error > MaxUncertainty)
	{
		return false;
	}
	Offset = Ranked[1].Offset + (Ranked[2].Offset - Ranked[1].Offset) / 2;
	Report.Samples = Samples;
	Report.Rtt = uint32(Worst);
	Report.Uncertainty = uint32(Error);
	return true;
}

int64 FRTSStartBarrier::ChooseInstant(const int64 Now, const uint32 Rtt)
{
	return Now + FMath::Max<int64>(2 * RTSStart::Second, 8LL * Rtt);
}

bool FRTSStartBarrier::Report(const bool bHost)
{
	if (Phase != ERTSStartPhase::Loading)
	{
		return false;
	}
	Phase = bHost ? ERTSStartPhase::Comparing : ERTSStartPhase::Reported;
	return true;
}

bool FRTSStartBarrier::Arm(const int64 Now, const uint32 Rtt)
{
	// About one attempt a second. A guest on a slow or busy PC lets those pass during which its clock is not settled.
	constexpr uint32 MaxAttempts = 15;
	const bool bRetry = Phase == ERTSStartPhase::Armed && Now > Proposal.Instant - RTSStart::Second;
	if ((Phase != ERTSStartPhase::Comparing && not bRetry) || Proposal.Attempt >= MaxAttempts)
	{
		return false;
	}
	++Proposal.Attempt;
	Proposal.Instant = ChooseInstant(Now, Rtt);
	Phase = ERTSStartPhase::Armed;
	return true;
}

bool FRTSStartBarrier::AcceptArm(const FRTSStartProposal& Offer, const int64 Now)
{
	if ((Phase != ERTSStartPhase::Reported && Phase != ERTSStartPhase::Armed)
		|| Offer.Attempt <= Proposal.Attempt || Offer.Instant - RTSStart::Second < Now
		|| Offer.Epoch != Proposal.Epoch || Offer.BaseTick != Proposal.BaseTick || Offer.Digest != Proposal.Digest)
	{
		return false;
	}
	Proposal = Offer;
	Phase = ERTSStartPhase::Armed;
	return true;
}

bool FRTSStartBarrier::Commit(const FRTSStartProposal& Echo, const int64 Now, const bool bHost)
{
	if (Phase != ERTSStartPhase::Armed || Echo != Proposal
		|| Now > Proposal.Instant - (bHost ? RTSStart::Second : RTSStart::SeenMargin))
	{
		return false;
	}
	Phase = ERTSStartPhase::Committed;
	return true;
}

bool FRTSStartBarrier::Seen(const FRTSStartProposal& Echo, const int64 Now)
{
	if (Phase != ERTSStartPhase::Committed || bSeen || Echo != Proposal || Now > Proposal.Instant - RTSStart::SeenMargin)
	{
		return false;
	}
	bSeen = true;
	return true;
}

FString FRTSStartBarrier::Deadline(const int64 Elapsed, const bool bLoaded, const bool bWaitingForGuest,
	const int64 SinceGuestLoad)
{
	constexpr int64 LoadLimit = 300 * RTSStart::Second;
	constexpr int64 ReadyLimit = 15 * RTSStart::Second;
	if (Elapsed >= LoadLimit && not bLoaded)
	{
		return TEXT("Load");
	}
	if (bWaitingForGuest && SinceGuestLoad < 0 && Elapsed >= LoadLimit)
	{
		return TEXT("GuestLoad");
	}
	if (bWaitingForGuest && SinceGuestLoad >= ReadyLimit)
	{
		return TEXT("GuestReady");
	}
	return {};
}

bool FRTSStartBarrier::GuestCanPresent(const int64 Now, const int64 LastEcho) const
{
	return Phase == ERTSStartPhase::Committed && bSeen && Now >= Proposal.Instant
		&& Now - Proposal.Instant < RTSStart::Fresh && LastEcho > 0 && Now - LastEcho < RTSStart::Fresh;
}

bool FRTSStartBarrier::AcceptPresentation(const FRTSStartProposal& Echo, const int64 Now)
{
	// An RPC sent at the guest's T may arrive just before our T within the admitted clock uncertainty.
	constexpr int64 MaxUncertainty = RTSStart::Second / 20;
	if (Phase != ERTSStartPhase::Committed || not bSeen || Proposal != Echo
		|| Now < Proposal.Instant - MaxUncertainty || Now >= Proposal.Instant + RTSStart::Fresh)
	{
		return false;
	}
	bPresented = true;
	return true;
}

bool FRTSStartBarrier::Release(const int64 Now, const bool bHost)
{
	if (Phase != ERTSStartPhase::Committed)
	{
		return false;
	}
	if (bHost && not bSeen && Now > Proposal.Instant - RTSStart::SeenMargin)
	{
		Phase = ERTSStartPhase::Failed;
	}
	if (Now >= Proposal.Instant + RTSStart::Fresh)
	{
		Phase = ERTSStartPhase::Failed;
		return false;
	}
	if (Now < Proposal.Instant || not bSeen || (bHost && not bPresented))
	{
		return false;
	}
	Phase = bHost ? ERTSStartPhase::Running : ERTSStartPhase::Presenting;
	return true;
}
