#include "RTS_Survival/Units/PurpleDeath/Merge/View/PDMergeViewState.h"

#include "Components/PrimitiveComponent.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDMergeView
{
	namespace
	{
		constexpr double HornPushSeconds = 1.0;
	}

	bool IsNewerRevision(const uint32 Revision, const uint32 Previous)
	{
		const uint32 Distance = Revision - Previous;
		return Distance != 0 && Distance < 0x80000000u;
	}

	FChanges FTimeline::Accept(const FPDMergeSnapshot& InState, const double Now, const bool bBaseline)
	{
		FChanges Changes;
		if (bM_HasState && InState.Revision != State.Revision && not IsNewerRevision(InState.Revision, State.Revision))
		{
			return Changes;
		}
		if (bM_HasState && InState.Revision == State.Revision && not bBaseline)
		{
			// A resolved roster reference can arrive after a redacted projection.
			if (State.FeedEndSeconds == InState.FeedEndSeconds && State.FeedingMember.IsExplicitlyNull())
			{
				State.FeedingMember = InState.FeedingMember;
			}
			return Changes;
		}
		const bool bReplacingFeed = State.FeedEndSeconds > 0.0 &&
			(InState.FeedEndSeconds != State.FeedEndSeconds || InState.FeedStartSeconds != State.FeedStartSeconds);
		const bool bRecentFeedEnd = Now >= SampleTime && Now <= State.FeedEndSeconds + LateSeconds;
		Changes.bAccepted = true;
		Changes.bMeal = bM_HasState && not bBaseline && bReplacingFeed && bRecentFeedEnd && InState.Paid > State.Paid;
		Changes.bAbort = not bBaseline && bReplacingFeed && bRecentFeedEnd && InState.Paid == State.Paid;
		if (InState.Cast.Serial != 0 && (M_LastCast == 0 || IsNewerRevision(InState.Cast.Serial, M_LastCast)))
		{
			M_LastCast = InState.Cast.Serial;
			const double Age = Now - InState.Cast.StartSeconds;
			// Core timestamps the simulation projection to the nearest millisecond.
			Changes.bCast = not bBaseline && InState.Cast.Shape != EPDGiftShape::None && Age >= -0.001 && Age <= LateSeconds;
		}
		MealTime = bBaseline ? -1.0 : (Changes.bMeal ? Now : MealTime);
		SpringTime = bBaseline ? -1.0 : SpringTime;
		if (bBaseline && InState.Cast.Shape == EPDGiftShape::None)
		{
			M_LastSpring = M_LastCast;
		}
		// A contact or cast update between payments must not restart a growing pair.
		if (bBaseline || InState.Paid != State.Paid)
		{
			M_HornStartPoints = bBaseline ? InState.Paid : HornPoints(Now);
			M_HornStartTime = Now;
		}
		State = InState;
		SampleTime = Now;
		bM_HasState = true;
		return Changes;
	}

	double FTimeline::RipeFraction(const FPDMergeSettings& Settings, const double Now) const
	{
		if (Settings.Capacity <= 0 || Settings.RipenSecondsPerPoint <= 0.f)
		{
			return 0.0;
		}
		const double Ripe = FMath::Min(static_cast<double>(State.Paid),
			State.Ripe + FMath::Max(0.0, Now - SampleTime) / Settings.RipenSecondsPerPoint);
		return FMath::Clamp(Ripe / Settings.Capacity, 0.0, 1.0);
	}

	double FTimeline::HornPoints(const double Now) const
	{
		const double Alpha = FMath::SmoothStep(0.0, HornPushSeconds, Now - M_HornStartTime);
		return FMath::Lerp(M_HornStartPoints, static_cast<double>(State.Paid), Alpha);
	}

	double FTimeline::ContactFraction(const double Now) const
	{
		const double Duration = State.FeedEndSeconds - State.FeedStartSeconds;
		if (Duration <= 0.0 || Now < State.FeedStartSeconds || Now > State.FeedEndSeconds)
		{
			return -1.0;
		}
		return (Now - State.FeedStartSeconds) / Duration;
	}

	bool FTimeline::CanStartLunge(const double Now) const
	{
		const double Contact = ContactFraction(Now);
		return Contact >= 0.0 && Contact < LungeShare && State.FeedEndSeconds != M_LastLunge
			&& State.FeedingMember.Get() != nullptr;
	}

	bool FTimeline::TakeLunge(const double Now)
	{
		if (not CanStartLunge(Now))
		{
			return false;
		}
		M_LastLunge = State.FeedEndSeconds;
		return true;
	}

	bool FTimeline::HasFan(const double Now, const FPDMergeSettings& Settings) const
	{
		const double Age = Now - State.Cast.StartSeconds;
		return State.Cast.Shape == EPDGiftShape::Fan && Age >= 0.0 && Age <= Settings.DelaySeconds;
	}

	bool FTimeline::HasWire(const double Now, const FPDMergeSettings& Settings) const
	{
		const double Age = Now - State.Cast.StartSeconds;
		return State.Cast.Shape == EPDGiftShape::Wire && Age >= 0.0 &&
			Age < Settings.DelaySeconds + Settings.WireLifeSeconds && State.Cast.Serial != M_LastSpring;
	}

	bool FTimeline::Spring(const FVector& Point, const uint32 Serial, const FPDMergeSettings& Settings, const double Now)
	{
		if (Serial == 0 || Serial != State.Cast.Serial || not HasWire(Now, Settings) ||
			Now + 0.001 < State.Cast.StartSeconds + Settings.DelaySeconds || Point.ContainsNaN())
		{
			return false;
		}
		M_LastSpring = Serial;
		SpringPoint = Point;
		SpringTime = Now;
		return true;
	}

	FVector SeamPoint(const EPDGiftShape Shape)
	{
		return Shape == EPDGiftShape::Fan ? FVector(-75.25, -34.85, 52.48) : FVector(-44.45, 32.38, 86.07);
	}

	void ConfigurePrimitive(UPrimitiveComponent& Primitive)
	{
		Primitive.SetMobility(EComponentMobility::Movable);
		Primitive.SetCollisionProfileName(TEXT("NoCollision"));
		Primitive.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Primitive.SetGenerateOverlapEvents(false);
		Primitive.SetCanEverAffectNavigation(false);
		Primitive.SetCastShadow(false);
		Primitive.SetReceivesDecals(false);
	}
}
