#include "RTS_Survival/Units/PurpleDeath/Merge/AI/PDMergePlanner.h"

namespace PDMerge::AI
{
	namespace
	{
		FMergePlan Reject(const ERefusal Reason)
		{
			FMergePlan Plan;
			Plan.Result = Reason;
			return Plan;
		}
	}

	bool IsFreshEvidence(const double Seen, const double Now, const double Memory)
	{
		return Seen >= 0.0 && Now >= Seen && Now - Seen <= Memory;
	}

	bool IsRecentDanger(const double Seen, const double Now, const FPDMergeSettings& Settings)
	{
		return IsFreshEvidence(Seen, Now, Settings.AIQuietSeconds);
	}

	bool IsQuietEvidence(const double Seen, const double Now, const FPDMergeSettings& Settings)
	{
		return IsFreshEvidence(Seen, Now, Settings.AIMemorySeconds) && not IsRecentDanger(Seen, Now, Settings);
	}

	bool HasUsefulInfantryEvidence(const FMergeFacts& Facts, const FPDMergeSettings& Settings)
	{
		if (not IsQuietEvidence(0.0, Facts.InfantryAgeSeconds, Settings))
		{
			return false;
		}
		return Settings.Shape == EPDGiftShape::Wire
			? Facts.bClosingInfantry && Facts.InfantryDistanceCm <= Settings.AIThreatRangeCm
			: Settings.Shape == EPDGiftShape::Fan && Facts.bDefendedGap;
	}

	bool CanReviewGift(const double Now, const double NextSuccessfulCast)
	{
		return Now >= NextSuccessfulCast;
	}

	double GiftReviewDeadline(const double Current, const double Now, const double Interval, const bool bCast)
	{
		return bCast ? Now + Interval : Current;
	}

	bool CanKeepClaim(const int32 Paid, const int32 Goal, const int32 LiveCredit, const bool bAllowed)
	{
		return bAllowed && LiveCredit > 0 && Paid + LiveCredit >= Goal;
	}

	TArray<FDonation> SelectDonors(TArray<FDonation> Packs, const int32 KeepPacks, const int32 MaxSources,
	                              const int32 Required, const int32 ToFinish)
	{
		Packs.RemoveAll([](const FDonation& Pack) { return not Pack.bAllowed || Pack.Bodies <= 0; });
		Packs.Sort([](const FDonation& Left, const FDonation& Right)
		{
			if (Left.Bodies != Right.Bodies)
			{
				return Left.Bodies > Right.Bodies;
			}
			return Left.TripCm != Right.TripCm ? Left.TripCm < Right.TripCm : Left.StableId < Right.StableId;
		});
		const int32 Usable = FMath::Min(MaxSources, Packs.Num() - KeepPacks);
		int32 Total = 0;
		for (int32 Index = 0; Index < Usable && Total < ToFinish; ++Index)
		{
			Total += FMath::Min(Packs[Index].Bodies, ToFinish - Total);
		}
		if (Total < Required || Required <= 0)
		{
			return {};
		}
		int32 Remaining = Total >= ToFinish ? ToFinish : Required;
		TArray<FDonation> Selected;
		for (int32 Index = 0; Index < Usable && Remaining > 0; ++Index)
		{
			FDonation Pack = Packs[Index];
			Pack.Bodies = FMath::Min(Pack.Bodies, Remaining);
			Remaining -= Pack.Bodies;
			Selected.Add(Pack);
		}
		return Selected;
	}

	FMergePlan PlanMerge(const FMergeFacts& Facts, const FPDMergeSettings& Settings, const FPDMergeQuote& Quote,
	                     const uint32 StableId)
	{
		if (not Facts.bAuthority || not Facts.bStrategyAllows || not Facts.bOrdersFree || Facts.bGroupClaimed)
		{
			return Reject(ERefusal::Locked);
		}
		if (Facts.NowSeconds < Settings.AIStartSeconds)
		{
			return Reject(ERefusal::TooEarly);
		}
		if (Facts.bDanger || IsRecentDanger(0.0, Facts.InfantryAgeSeconds, Settings)
			|| Facts.QuietSeconds < Settings.AIQuietSeconds
			|| Facts.HostHealthFraction < Settings.AIHostHealthFraction)
		{
			return Reject(ERefusal::Danger);
		}
		if (not Facts.bSafeRoute || Facts.TripCm < 0.0 || Facts.TripCm > Settings.AIRadiusCm)
		{
			return Reject(ERefusal::Route);
		}
		if (Facts.OtherFreePacks < Settings.AIKeepPacks)
		{
			return Reject(ERefusal::LastPack);
		}
		if (not IsQuietEvidence(0.0, Facts.InfantryAgeSeconds, Settings))
		{
			return Reject(ERefusal::NoInfantry);
		}
		const bool bCloseThreat = Facts.bClosingInfantry && Facts.InfantryDistanceCm <= Settings.AIThreatRangeCm;
		if (not HasUsefulInfantryEvidence(Facts, Settings))
		{
			return Reject(ERefusal::WrongRole);
		}
		if (Quote.Result != EPDMergeResult::Allowed || Quote.Reserved > 0 || Settings.Weight <= 0
			|| Quote.Paid < 0 || Quote.Capacity <= Quote.Paid)
		{
			return Reject(ERefusal::Quote);
		}
		const int32 Half = FMath::CeilToInt32(Quote.Capacity * double(Settings.TrialFraction));
		const int32 Room = Quote.Capacity - Quote.Paid;
		const int32 Needed = Quote.Paid < Half ? Half - Quote.Paid : Room;
		const int32 BodiesToFinish = 1 + (Room - 1) / Settings.Weight;
		const int32 Members = FMath::Min(Quote.Offer.Limit, BodiesToFinish);
		if (Members < 1 + (Needed - 1) / Settings.Weight)
		{
			return Reject(ERefusal::TooFewBodies);
		}
		return {ERefusal::Allowed, Members, Members == BodiesToFinish, bCloseThreat == (Settings.Shape == EPDGiftShape::Wire),
		        Facts.TripCm, StableId};
	}

	bool Prefer(const FMergePlan& Candidate, const FMergePlan& Current)
	{
		if (Candidate.Result != ERefusal::Allowed)
		{
			return false;
		}
		if (Current.Result != ERefusal::Allowed)
		{
			return true;
		}
		if (Candidate.bFinishes != Current.bFinishes)
		{
			return Candidate.bFinishes;
		}
		if (Candidate.bPreferredHost != Current.bPreferredHost)
		{
			return Candidate.bPreferredHost;
		}
		return Candidate.TripCm != Current.TripCm ? Candidate.TripCm < Current.TripCm : Candidate.StableId < Current.StableId;
	}

	ERefusal CheckGift(const EPDGiftShape Shape, const bool bStationary, const bool bObservedClosing,
	                   const int32 VisibleTargets, const EPDMergeResult AimResult, const FPDMergeSettings& Settings)
	{
		if (AimResult != EPDMergeResult::Allowed)
		{
			return ERefusal::Aim;
		}
		if (Shape == EPDGiftShape::Wire)
		{
			return bStationary && bObservedClosing && VisibleTargets > 0 ? ERefusal::Allowed : ERefusal::TooFewTargets;
		}
		return Shape == EPDGiftShape::Fan && Settings.AIMinFanTargets > 0 && VisibleTargets >= Settings.AIMinFanTargets
			? ERefusal::Allowed : ERefusal::TooFewTargets;
	}

}
