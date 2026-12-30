#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeRules.h"

#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDMerge::Core
{
	double GameSeconds(const double Seconds)
	{
		constexpr double MillisecondsPerSecond = 1000.0;
		return FMath::RoundToInt64(Seconds * MillisecondsPerSecond) / MillisecondsPerSecond;
	}

	int32 BodiesFor(const int32 Points, const int32 Weight)
	{
		return Points > 0 && Weight > 0 ? 1 + (Points - 1) / Weight : 0;
	}

	bool IsSettled(const FVector& HostVelocity, const FVector& MemberVelocity, const float SpeedLimit)
	{
		const double LimitSquared = FMath::Square(static_cast<double>(SpeedLimit));
		return HostVelocity.SizeSquared() <= LimitSquared && MemberVelocity.SizeSquared() <= LimitSquared;
	}

	bool IsEligibleHealth(const float Current, const float Maximum, const float MinimumFraction)
	{
		return FMath::IsFinite(Current) && FMath::IsFinite(Maximum) && Current > 0.f && Maximum > 0.f
			&& Current >= Maximum * MinimumFraction;
	}

	bool IsCurrentOwner(const uint8 ReservedOwner, const uint8 SourceOwner, const uint8 HostOwner)
	{
		return ReservedOwner == SourceOwner && ReservedOwner == HostOwner;
	}

	void FilterGuestSource(FPDMergeSourceSnapshot& Snapshot, const bool bHostPermitted, const bool bMemberPermitted)
	{
		if (not bHostPermitted || Snapshot.Phase == EPDMergePhase::None)
		{
			const uint8 Closed = Snapshot.ClosedMembers;
			Snapshot = {};
			Snapshot.ClosedMembers = Closed;
			return;
		}
		Snapshot.ExecutionSerial = 0;
		const bool bFeeding = Snapshot.Phase == EPDMergePhase::Feeding;
		if (not bFeeding || not bMemberPermitted)
		{
			Snapshot.FeedingMember.Reset();
		}
		if (not bFeeding && Snapshot.Phase != EPDMergePhase::Settling)
		{
			Snapshot.PhaseStartSeconds = 0.0;
			Snapshot.PhaseDueSeconds = 0.0;
		}
	}

	int32 FIntake::ReservedPoints(const FPDMergeSettings& Settings) const
	{
		int64 Bodies = 0;
		for (const FLease& Lease : M_Leases)
		{
			Bodies += Lease.Members.Num();
		}
		return static_cast<int32>(FMath::Min<int64>(FMath::Max(0, Settings.Capacity - M_State.Paid),
			Bodies * Settings.Weight));
	}

	int32 FIntake::Room(const FPDMergeSettings& Settings) const
	{
		return FMath::Max(0, Settings.Capacity - M_State.Paid - ReservedPoints(Settings));
	}

	bool FIntake::CanReserve(const FObjectKey Source, const FPDMergeSettings& Settings) const
	{
		return Settings.MaxSources > 0 && M_Leases.Num() <= Settings.MaxSources
			&& not M_Leases.ContainsByPredicate([Source](const FLease& Lease) { return Lease.Source == Source; });
	}

	bool FIntake::Reserve(FLease Lease, const FPDMergeSettings& Settings)
	{
		if (Lease.Serial == 0 || not CanReserve(Lease.Source, Settings))
		{
			return false;
		}
		TSet<FObjectKey> Seen;
		for (const FLease& Existing : M_Leases)
		{
			for (const FObjectKey Member : Existing.Members)
			{
				Seen.Add(Member);
			}
		}
		Lease.Members.RemoveAll([&Seen](const FObjectKey Member)
		{
			bool bAlreadyPresent = false;
			Seen.Add(Member, &bAlreadyPresent);
			return bAlreadyPresent;
		});
		const int32 Count = FMath::Min(Lease.Members.Num(), BodiesFor(Room(Settings), Settings.Weight));
		if (Count == 0)
		{
			return false;
		}
		Lease.Members.SetNum(Count, EAllowShrinking::No);
		M_Leases.Add(MoveTemp(Lease));
		return true;
	}

	TArray<FLease> FIntake::CopyLeases() const
	{
		return M_Leases;
	}

	bool FIntake::HasIntake() const
	{
		return not M_Leases.IsEmpty();
	}

	bool FIntake::HasLease(const FObjectKey Source, const uint64 Serial) const
	{
		return M_Leases.ContainsByPredicate([Source, Serial](const FLease& Lease)
		{
			return Lease.Source == Source && (Serial == 0 || Lease.Serial == Serial);
		});
	}

	FObjectKey FIntake::FrontMember(const FObjectKey Source, const uint64 Serial) const
	{
		if (M_Leases.IsEmpty() || M_Leases[0].Source != Source || M_Leases[0].Serial != Serial
			|| M_Leases[0].Members.IsEmpty())
		{
			return {};
		}
		return M_Leases[0].Members[0];
	}

	bool FIntake::Release(const FObjectKey Source, const uint64 Serial)
	{
		const int32 Index = M_Leases.IndexOfByPredicate([Source, Serial](const FLease& Lease)
		{
			return Lease.Source == Source && Lease.Serial == Serial;
		});
		if (Index == INDEX_NONE)
		{
			return false;
		}
		M_Leases.RemoveAt(Index);
		if (Index == 0)
		{
			ResetFront();
		}
		return true;
	}

	bool FIntake::DropMember(const FObjectKey Source, const uint64 Serial, const FObjectKey Member)
	{
		const bool bWasFront = Member == FrontMember(Source, Serial);
		FLease* Lease = M_Leases.FindByPredicate([Source, Serial](const FLease& Candidate)
		{
			return Candidate.Source == Source && Candidate.Serial == Serial;
		});
		if (Lease == nullptr || Lease->Members.RemoveSingle(Member) == 0)
		{
			return false;
		}
		if (Lease->Members.IsEmpty())
		{
			return Release(Source, Serial);
		}
		if (bWasFront)
		{
			ResetFront();
		}
		return true;
	}

	bool FIntake::Stop()
	{
		const bool bHadLeases = not M_Leases.IsEmpty();
		M_Leases.Reset();
		ResetFront();
		return bHadLeases;
	}

	void FIntake::ResetContact()
	{
		M_SettleStart = -1.0;
		M_State.FeedStartSeconds = 0.0;
		M_State.FeedEndSeconds = 0.0;
	}

	void FIntake::ResetFront()
	{
		ResetContact();
		M_ContactMember = {};
		M_LastContact = -1.0;
		M_FirstHit = -1.0;
		M_QuietUntil = 0.0;
	}

	FObjectKey FIntake::InReachMember() const
	{
		return M_LastContact >= 0.0 ? M_ContactMember : FObjectKey{};
	}

	bool FIntake::Hit(const FObjectKey Member, const double Now, const FPDMergeSettings& Settings)
	{
		if (M_LastContact < 0.0 || Member != M_ContactMember)
		{
			return false;
		}
		if (M_FirstHit < 0.0 || Now > M_QuietUntil)
		{
			M_FirstHit = Now;
		}
		M_QuietUntil = Now + GameSeconds(Settings.QuietSeconds);
		const bool bWasFeeding = M_State.FeedEndSeconds != 0.0;
		ResetContact();
		return bWasFeeding;
	}

	EContact FIntake::Contact(const FObjectKey Member, const bool bInReach, const bool bStill,
		const bool bOnGrowth, const double Now, const FPDMergeSettings& Settings)
	{
		if (M_Leases.IsEmpty() || M_Leases[0].Members[0] != Member)
		{
			return EContact::Waiting;
		}
		if (not bInReach)
		{
			ResetContact();
			M_LastContact = -1.0;
			// A shove breaks this attempt only. The order owns the path deadline and queue.
			return EContact::Waiting;
		}
		M_ContactMember = Member;
		constexpr double MissedContactSteps = 2.0;
		if (M_LastContact >= 0.0 && GameSeconds(Now - M_LastContact) > MissedContactSteps * GameSeconds(Settings.StepSeconds))
		{
			ResetContact();
		}
		M_LastContact = Now;
		if (Now < M_QuietUntil)
		{
			return GameSeconds(Now - M_FirstHit) >= GameSeconds(Settings.InterruptSeconds)
				? EContact::CancelSource : EContact::Waiting;
		}
		M_FirstHit = -1.0;
		if (not bStill)
		{
			ResetContact();
			return EContact::Waiting;
		}
		if (M_SettleStart < 0.0)
		{
			M_SettleStart = Now;
		}
		if (GameSeconds(Now - M_SettleStart) < GameSeconds(Settings.SettleSeconds))
		{
			return EContact::Waiting;
		}
		if (M_State.FeedEndSeconds == 0.0)
		{
			M_State.FeedStartSeconds = Now;
			M_State.FeedEndSeconds = GameSeconds(Now + (bOnGrowth ? Settings.GrowthFeedSeconds : Settings.FeedSeconds));
		}
		return Now >= M_State.FeedEndSeconds ? EContact::Due : EContact::Feeding;
	}

	bool FIntake::Commit(const FObjectKey Source, const uint64 Serial, const FObjectKey Member,
		const bool bPreflight, const double Now, const FPDMergeSettings& Settings)
	{
		const int32 Credit = FMath::Min(Settings.Weight, Settings.Capacity - M_State.Paid);
		if (not bPreflight || Settings.Weight <= 0 || Credit <= 0 || FrontMember(Source, Serial) != Member || M_ContactMember != Member
			|| M_State.FeedEndSeconds == 0.0 || Now != M_LastContact || Now < M_State.FeedEndSeconds)
		{
			return false;
		}
		M_RipeAtPayment = Ripe(Now, Settings);
		M_LastPayment = Now;
		M_State.Paid += Credit;
		DropMember(Source, Serial, Member);
		if (M_State.Paid == Settings.Capacity)
		{
			Stop();
		}
		return true;
	}

	float FIntake::Ripe(const double Now, const FPDMergeSettings& Settings) const
	{
		if (M_State.Paid == 0)
		{
			return 0.f;
		}
		const double Points = M_RipeAtPayment + FMath::Max(0.0, GameSeconds(Now - M_LastPayment))
			/ GameSeconds(Settings.RipenSecondsPerPoint);
		return static_cast<float>(FMath::Min(Points, static_cast<double>(M_State.Paid)));
	}

	FPDMergeSnapshot FIntake::Read(const double Now, const FPDMergeSettings& Settings) const
	{
		FPDMergeSnapshot Snapshot = M_State;
		Snapshot.Ripe = Ripe(Now, Settings);
		if (Snapshot.FeedEndSeconds != 0.0)
		{
			Snapshot.FeedingMember = Cast<ASquadUnit>(M_ContactMember.ResolveObjectPtr());
		}
		return Snapshot;
	}

	bool FIntake::ReadSource(const FObjectKey Source, const uint64 Serial, const uint8 SourceOwner, const uint8 HostOwner,
		const FPDMergeSettings& Settings, FPDMergeSourceSnapshot& OutSnapshot) const
	{
		OutSnapshot = {};
		const int32 Index = M_Leases.IndexOfByPredicate([Source, Serial](const FLease& Lease)
		{
			return Serial != 0 && Lease.Source == Source && Lease.Serial == Serial;
		});
		if (Index == INDEX_NONE || not IsCurrentOwner(M_Leases[Index].Owner, SourceOwner, HostOwner))
		{
			return false;
		}
		OutSnapshot.ExecutionSerial = Serial;
		OutSnapshot.Phase = Index == 0 ? EPDMergePhase::Approaching : EPDMergePhase::Waiting;
		if (Index != 0 || M_SettleStart < 0.0 || FrontMember(Source, Serial) != M_ContactMember)
		{
			return true;
		}
		if (M_State.FeedEndSeconds > 0.0)
		{
			OutSnapshot.Phase = EPDMergePhase::Feeding;
			OutSnapshot.PhaseStartSeconds = M_State.FeedStartSeconds;
			OutSnapshot.PhaseDueSeconds = M_State.FeedEndSeconds;
			OutSnapshot.FeedingMember = Cast<ASquadUnit>(M_ContactMember.ResolveObjectPtr());
			return true;
		}
		OutSnapshot.Phase = EPDMergePhase::Settling;
		OutSnapshot.PhaseStartSeconds = M_SettleStart;
		OutSnapshot.PhaseDueSeconds = GameSeconds(M_SettleStart + Settings.SettleSeconds);
		return true;
	}

	EPDMergeResult FIntake::CanSpend(const double Now, const FPDMergeSettings& Settings) const
	{
		return GiftAvailability(Read(Now, Settings), Now, Settings);
	}

	EPDMergeResult GiftAvailability(const FPDMergeSnapshot& State, const double Now, const FPDMergeSettings& Settings)
	{
		if (Settings.Shape == EPDGiftShape::None || Settings.Capacity <= 0)
		{
			return EPDMergeResult::Unavailable;
		}
		const double RipePoints = State.Ripe;
		const double TrialPoints = FMath::CeilToDouble(Settings.Capacity * static_cast<double>(Settings.TrialFraction));
		if (RipePoints < TrialPoints)
		{
			return EPDMergeResult::Growing;
		}
		if (RipePoints < Settings.Capacity && State.bTrialSpent)
		{
			return EPDMergeResult::Spent;
		}
		if (Now < State.ReadySeconds)
		{
			return EPDMergeResult::Cooling;
		}
		return State.Cast.Shape == EPDGiftShape::None ? EPDMergeResult::Allowed : EPDMergeResult::Busy;
	}

	bool FIntake::TrySpend(FPDGiftCast& Cast, const double Now, const FPDMergeSettings& Settings)
	{
		if (Cast.Shape != Settings.Shape || CanSpend(Now, Settings) != EPDMergeResult::Allowed)
		{
			return false;
		}
		if (++M_CastSerial == 0)
		{
			++M_CastSerial;
		}
		Cast.Serial = M_CastSerial;
		Cast.StartSeconds = Now;
		M_State.Cast = Cast;
		M_State.bTrialSpent |= Ripe(Now, Settings) < Settings.Capacity;
		M_State.ReadySeconds = GameSeconds(Now + Settings.CooldownSeconds);
		return true;
	}

	bool FIntake::EndCast(const uint32 Serial)
	{
		if (M_State.Cast.Shape == EPDGiftShape::None || M_State.Cast.Serial != Serial)
		{
			return false;
		}
		M_State.Cast = {};
		return true;
	}
}

