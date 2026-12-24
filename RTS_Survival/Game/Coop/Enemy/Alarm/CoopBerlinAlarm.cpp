#include "CoopBerlinAlarm.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftBombing/GA_AircraftBombing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AircraftStrafing/GA_AircraftStrafing.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/FireStrikes/GA_IncendiaryAirStrike.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GA_ReconFlight.h"

bool FCoopBerlinAlarm::Aircraft(const UGlobalAbility* Ability) const
{
	if (not IsValid(Ability))
	{
		return false;
	}
	if (Overrides.IsEmpty())
	{
		return Ability->IsA<UGA_ReconFlight>() || Ability->IsA<UGA_AircraftStrafing>()
			|| Ability->IsA<UGA_AircraftBombing>() || Ability->IsA<UGA_IncendiaryAirStrike>();
	}
	return Overrides.ContainsByPredicate([Ability](const TWeakObjectPtr<UClass>& Type)
	{
		return Type.IsValid() && Ability->IsA(Type.Get());
	});
}

bool FCoopBerlinAlarm::Strip(const FVector& Start, const FVector& End, FVector& Hit) const
{
	constexpr double Spacing = 1000.;
	const double Length = FVector::Dist2D(Start, End);
	if (not FMath::IsFinite(Length) || Length > WORLD_MAX || Start.ContainsNaN() || End.ContainsNaN())
	{
		return false;
	}
	const int32 Intervals = FMath::Max(1, FMath::CeilToInt(Length / Spacing));
	for (int32 Index = 0; Index <= Intervals; ++Index)
	{
		const FVector Point = FMath::Lerp(Start, End, static_cast<double>(Index) / Intervals);
		if (Point.Y <= North || FVector2D::DistSquared(FVector2D(Point), Centre) <= FMath::Square(Radius))
		{
			Hit = Point;
			return true;
		}
	}
	return false;
}

bool FCoopBerlinAlarm::Survived(const int64 Now, const int64 FirstFlee) const
{
	constexpr int64 Timeout = 150000;
	return FirstFlee >= 0 && Watch >= 0 && Now - FMath::Max(Watch, FirstFlee) >= Timeout;
}

bool FCoopRunnerProgress::Sample(const FVector& Position, const int64 Now)
{
	constexpr int64 PauseMs = 10000;
	constexpr double StepCm = 100.;
	if (Now - LastMove > PauseMs)
	{
		RunningSince = -1;
	}
	if (FVector::DistSquared2D(Position, LastPosition) >= FMath::Square(StepCm))
	{
		if (RunningSince < 0)
		{
			RunningSince = Now;
		}
		LastPosition = Position;
		LastMove = Now;
	}
	return RunningSince >= 0;
}

bool FCoopBerlinAlarm::CheckDue(const int64 Now)
{
	RTS_COOP_COST(Policy);
	constexpr int64 QuietCheck = 480000;
	if (Watch < 0 || Phase != ECoopEnemyPhase::Undetected || bChecked || Now < QuietCheck)
	{
		return false;
	}
	bChecked = true;
	return true;
}

bool FCoopBerlinAlarm::Raise(const FCoopDiscoveryFact& Evidence)
{
	RTS_COOP_COST(Policy);
	if (Watch < 0 || Evidence.Ms < Watch || Evidence.Cause == ECoopDiscovery::None
		|| Phase != ECoopEnemyPhase::Undetected)
	{
		return false;
	}
	Fact = Evidence;
	Phase = ECoopEnemyPhase::AlarmRaised;
	return true;
}

namespace CoopQuiet
{
	FCoopQuietOrders Split(const FCoopPatrolChoice& Group, const uint8 LessThreatened)
	{
		FCoopQuietOrders Orders;
		int32 First = 0;
		int32 Second = 0;
		for (int32 Index = 0; Index < Group.Tickets.Num(); ++Index)
		{
			const bool bFirst = First < Second || (First == Second && LessThreatened == 1);
			(bFirst ? Orders.First : Orders.Second).Add(Group.Tickets[Index]);
			(bFirst ? First : Second) += Group.Values[Index];
		}
		return Orders;
	}

	void Pair(const FCoopPatrolChoice& Left, const FCoopPatrolChoice& Right, int32& Difference,
	          double& Distance, FCoopQuietOrders& Orders)
	{
		const int32 Gap = FMath::Abs(Left.CV - Right.CV);
		const double Length = Left.First + Right.Second;
		if (Left.Id == Right.Id || Gap > Difference || (Gap == Difference && Length >= Distance))
		{
			return;
		}
		Difference = Gap;
		Distance = Length;
		Orders.First = Left.Tickets;
		Orders.Second = Right.Tickets;
	}
}

FCoopQuietOrders FCoopQuietOrders::Choose(TArray<FCoopPatrolChoice> Groups, const uint8 Alive, const uint8 LessThreatened)
{
	RTS_COOP_COST(Wave);
	Groups.RemoveAll([](const FCoopPatrolChoice& Group)
	{
		return Group.Tickets.IsEmpty() || Group.Tickets.Num() != Group.Values.Num();
	});
	Groups.Sort([](const FCoopPatrolChoice& Left, const FCoopPatrolChoice& Right)
	{
		return Left.Id.LexicalLess(Right.Id);
	});
	if (not Alive || Groups.IsEmpty())
	{
		return {};
	}
	double Distance = TNumericLimits<double>::Max();
	FCoopQuietOrders Orders;
	if (Alive == 1 || Alive == 2)
	{
		for (const FCoopPatrolChoice& Group : Groups)
		{
			const double Route = Alive == 1 ? Group.First : Group.Second;
			if (Route < Distance)
			{
				Distance = Route;
				(Alive == 1 ? Orders.First : Orders.Second) = Group.Tickets;
			}
		}
		return Orders;
	}
	if (Groups.Num() == 1)
	{
		return CoopQuiet::Split(Groups[0], LessThreatened);
	}
	int32 Difference = MAX_int32;
	for (const FCoopPatrolChoice& Left : Groups)
	{
		for (const FCoopPatrolChoice& Right : Groups)
		{
			CoopQuiet::Pair(Left, Right, Difference, Distance, Orders);
		}
	}
	return Orders;
}
