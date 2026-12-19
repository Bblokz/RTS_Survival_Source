#include "CoopPressureLedger.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"

int32 FCoopEnemyLimits::Army(const int64 PlayMs) const
{
	constexpr int32 Base[] = {72,96,120,144,156};
	constexpr int32 Adjustment[] = {0,-12,24,12};
	constexpr int64 Step = 120000;
	constexpr int32 Half = 4;
	const int32 Eighths = Half + static_cast<int32>(FMath::Clamp<int64>(PlayMs / Step, 0, Half));
	return (Base[static_cast<uint8>(Difficulty)] + Adjustment[static_cast<uint8>(Personality)]) * Eighths / (2 * Half);
}

int32 FCoopEnemyLimits::Pressure(const int64 WarMs) const
{
	constexpr int32 Base[] = {144,192,252,408,432};
	constexpr int32 Adjustment[] = {0,24,-24,-12};
	constexpr int32 Growth[] = {36,24,24,60};
	constexpr int64 Step = 240000;
	constexpr int64 MaxSteps = 3;
	const uint8 Style = static_cast<uint8>(Personality);
	return Base[static_cast<uint8>(Difficulty)] + Adjustment[Style]
		+ Growth[Style] * static_cast<int32>(FMath::Clamp<int64>(WarMs / Step, 0, MaxSteps));
}

int32 FCoopEnemyLimits::Positions() const
{
	constexpr int32 ByDifficulty[] = {2,3,4,5,5};
	return ByDifficulty[static_cast<uint8>(Difficulty)] + (Personality == ESkirmishPersonality::Defensive);
}

void FCoopLoad::Add(const FCoopCharge& Charge)
{
	(Charge.Owner == 1 ? First : Second) += Charge.CV;
}

void FCoopPressureLedger::Retarget(const uint8 Mask)
{
	if (Mask == Alive || Mask > CoopEnemy::Both)
	{
		return;
	}
	Alive = Mask;
	if (Mask == 0 || Mask == CoopEnemy::Both)
	{
		return;
	}
	Used = {};
	for (auto& Entry : M_Charged)
	{
		Entry.Value.Owner = Mask;
		Used.Add(Entry.Value);
	}
}

namespace CoopDeparture
{
	int32 Sector(const int32 Limit)
	{
		constexpr int32 Numerator = 3;
		constexpr int32 Denominator = 5;
		return Limit * Numerator / Denominator;
	}

	bool Valid(const FCoopCharge& Charge)
	{
		return Charge.Ticket && Charge.CV > 0 && (Charge.Owner == 1 || Charge.Owner == 2);
	}

	struct FSubset
	{
		int32 CV = 0;
		int32 Count = 0;
		uint64 Bits = 0;
	};

	void Extend(TArray<FSubset>& Sets, TSet<FIntPoint>& Seen, const int32 Index, const int32 CV,
	            const int32 Room, const int32 Slots)
	{
		for (int32 Previous = Sets.Num() - 1; Previous >= 0; --Previous)
		{
			const FSubset Base = Sets[Previous];
			const FIntPoint Key(Base.CV + CV, Base.Count + 1);
			if (Key.X > Room || Key.Y > Slots || Seen.Contains(Key))
			{
				continue;
			}
			Seen.Add(Key);
			Sets.Add(FSubset{Key.X,Key.Y,Base.Bits | (uint64(1) << Index)});
		}
	}

	TArray<FSubset> Build(const TArray<FCoopCharge>& Units, const uint8 Owner, const int32 Room, const int32 Slots)
	{
		TArray<FSubset> Sets;
		Sets.AddDefaulted();
		TSet<FIntPoint> Seen;
		for (int32 Index = 0; Index < Units.Num(); ++Index)
		{
			if (Units[Index].Owner == Owner)
			{
				Extend(Sets, Seen, Index, Units[Index].CV, Room, Slots);
			}
		}
		return Sets;
	}

	struct FChoice
	{
		uint64 Bits = 0;
		int32 Total = 0;
		int32 TailDifference = MAX_int32;
		int32 Imbalance = MAX_int32;

		void Try(const FSubset& First, const FSubset& Second, const FCoopLoad& Pending,
		         const FCoopPressureLedger& Ledger, const int32 Slots)
		{
			const int32 Sum = First.CV + Second.CV;
			if (Sum < Total || Sum + Ledger.Used.Total() > Ledger.Limit || First.Count + Second.Count > Slots)
			{
				return;
			}
			const int32 Left = Pending.First - First.CV;
			const int32 Right = Pending.Second - Second.CV;
			if (Ledger.Alive == CoopEnemy::Both && (not First.Count || not Second.Count || ((Left == 0) != (Right == 0))))
			{
				return;
			}
			const int32 Tail = FMath::Abs(Left - Right);
			const int32 Balance = FMath::Abs(Ledger.Used.First + First.CV - Ledger.Used.Second - Second.CV);
			if (Sum == Total && (Tail > TailDifference || (Tail == TailDifference && Balance >= Imbalance)))
			{
				return;
			}
			*this = {First.Bits | Second.Bits,Sum,Tail,Balance};
		}
	};
}

bool FCoopPressureLedger::Contains(const uint64 Ticket) const
{
	return M_Charged.Contains(Ticket);
}

void FCoopPressureLedger::Absorb(FCoopCharge Charge)
{
	if (Contains(Charge.Ticket) || not CoopDeparture::Valid(Charge))
	{
		return;
	}
	if (Alive && Alive != CoopEnemy::Both)
	{
		Charge.Owner = Alive;
	}
	M_Charged.Add(Charge.Ticket, Charge);
	Used.Add(Charge);
}

bool FCoopPressureLedger::Admit(FCoopCharge Charge)
{
	RTS_COOP_COST(Wave);
	if (not Alive || Contains(Charge.Ticket) || not CoopDeparture::Valid(Charge) || Charge.CV > Limit - Used.Total())
	{
		return false;
	}
	FCoopLoad Next = Used;
	Next.Add(Charge);
	if (Alive == CoopEnemy::Both && FMath::Max(Next.First, Next.Second) > CoopDeparture::Sector(Limit))
	{
		return false;
	}
	Absorb(Charge);
	return true;
}

bool FCoopPressureLedger::Release(const uint64 Ticket)
{
	FCoopCharge Charge;
	if (not M_Charged.RemoveAndCopyValue(Ticket, Charge))
	{
		return false;
	}
	Charge.CV *= -1;
	Used.Add(Charge);
	return true;
}

TArray<uint64> FCoopPressureLedger::Reserve(const TArray<FCoopCharge>& Pending, const FCoopCapacity Capacity)
{
	RTS_COOP_COST(Wave);
	using namespace CoopDeparture;
	if ((Alive == CoopEnemy::Both && FMath::Max(Used.First,Used.Second) >= Sector(Limit))
		|| not Alive || Used.Total() >= Limit || Pending.Num() > CoopEnemy::MaxRecipe)
	{
		return {};
	}
	TArray<FCoopCharge> Units = Pending;
	FCoopLoad Total;
	TSet<uint64> Keys;
	for (FCoopCharge& Charge : Units)
	{
		if (not Valid(Charge) || Charge.CV > Limit || Contains(Charge.Ticket) || Keys.Contains(Charge.Ticket))
		{
			return {};
		}
		Keys.Add(Charge.Ticket);
		Charge.Owner = Alive == CoopEnemy::Both ? Charge.Owner : Alive;
		Total.Add(Charge);
	}
	const int32 Ceiling = Alive == CoopEnemy::Both ? Sector(Limit) : Limit;
	const auto First = Build(Units, 1, Ceiling - Used.First, Capacity.Share);
	const auto Second = Build(Units, 2, Ceiling - Used.Second, Capacity.Share);
	FChoice Choice;
	for (const FSubset& Left : First)
	{
		for (const FSubset& Right : Second)
		{
			Choice.Try(Left, Right, Total, *this, Capacity.Count);
		}
	}
	TArray<uint64> Result;
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		if ((Choice.Bits >> Index) & 1)
		{
			Absorb(Units[Index]);
			Result.Add(Units[Index].Ticket);
		}
	}
	return Result;
}
