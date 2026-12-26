// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailRoundhouseYard.h"

#include "ShieldRailRoundhouseKit.h"

FShieldRailRoundhouseYard::FShieldRailRoundhouseYard()
{
	M_Stalls.SetNum(ShieldRailRoundhouseKit::StallCount);
}

EShieldRailWagonRefusal FShieldRailRoundhouseYard::CheckWagon(const EShieldRailWagonKind Kind) const
{
	if (bM_IsOut)
	{
		return EShieldRailWagonRefusal::TrainIsOut;
	}
	if (FindBurnt(Kind) != INDEX_NONE)
	{
		return EShieldRailWagonRefusal::None;
	}
	const bool bHasMotor = M_Stalls.ContainsByPredicate([](const FShieldRailStall& Stall)
	{
		return Stall.State != EShieldRailStallState::Empty && Stall.Kind == EShieldRailWagonKind::Motor;
	});
	if (Kind == EShieldRailWagonKind::Motor && bHasMotor)
	{
		return EShieldRailWagonRefusal::OneMotor;
	}
	if (Kind != EShieldRailWagonKind::Motor && not bHasMotor)
	{
		return EShieldRailWagonRefusal::MotorFirst;
	}
	const bool bHasRoom = M_Stalls.ContainsByPredicate([](const FShieldRailStall& Stall)
	{
		return Stall.State == EShieldRailStallState::Empty;
	});
	return bHasRoom ? EShieldRailWagonRefusal::None : EShieldRailWagonRefusal::Full;
}

int32 FShieldRailRoundhouseYard::FindBurnt(const EShieldRailWagonKind Kind) const
{
	return M_Stalls.IndexOfByPredicate([Kind](const FShieldRailStall& Stall)
	{
		return Stall.State == EShieldRailStallState::Ready && Stall.GetIsBurnt() && Stall.Kind == Kind;
	});
}

int32 FShieldRailRoundhouseYard::AddWagon(const EShieldRailWagonKind Kind, const double Seconds)
{
	if (CheckWagon(Kind) != EShieldRailWagonRefusal::None)
	{
		return INDEX_NONE;
	}
	const int32 Burnt = FindBurnt(Kind);
	const int32 Index = Burnt != INDEX_NONE
		                    ? Burnt
		                    : M_Stalls.IndexOfByPredicate([](const FShieldRailStall& Stall)
		                    {
			                    return Stall.State == EShieldRailStallState::Empty;
		                    });
	FShieldRailStall& Stall = M_Stalls[Index];
	Stall.State = EShieldRailStallState::Building;
	Stall.Kind = Kind;
	Stall.SecondsLeft = Seconds;
	return Index;
}

bool FShieldRailRoundhouseYard::Advance(const double Seconds)
{
	bool bIsAnyReady = false;
	for (FShieldRailStall& Stall : M_Stalls)
	{
		if (Stall.State != EShieldRailStallState::Building)
		{
			continue;
		}
		Stall.SecondsLeft -= Seconds;
		if (Stall.SecondsLeft <= 0.0)
		{
			Stall.State = EShieldRailStallState::Ready;
			Stall.Health = 1.0;
			bIsAnyReady = true;
		}
	}
	return bIsAnyReady;
}

TArray<int32> FShieldRailRoundhouseYard::GetTrain() const
{
	TArray<int32> Train;
	int32 Motor = INDEX_NONE;
	for (int32 Index = 0; Index < M_Stalls.Num(); ++Index)
	{
		if (M_Stalls[Index].State != EShieldRailStallState::Ready)
		{
			continue;
		}
		if (M_Stalls[Index].Kind == EShieldRailWagonKind::Motor)
		{
			Motor = Index;
			continue;
		}
		Train.Add(Index);
	}
	if (Motor == INDEX_NONE)
	{
		return {};
	}
	// The worst wagons go last, because the damage works from the back.
	Train.StableSort([this](const int32 First, const int32 Second)
	{
		return M_Stalls[First].Health > M_Stalls[Second].Health;
	});
	Train.Insert(Motor, 0);
	return Train;
}

bool FShieldRailRoundhouseYard::GetIsBuilding() const
{
	return M_Stalls.ContainsByPredicate([](const FShieldRailStall& Stall)
	{
		return Stall.State == EShieldRailStallState::Building;
	});
}

void FShieldRailRoundhouseYard::Clear()
{
	M_Stalls.Reset();
	M_Stalls.SetNum(ShieldRailRoundhouseKit::StallCount);
	bM_IsOut = false;
}

double FShieldRailRoundhouseYard::GetTrainHealth() const
{
	const TArray<int32> Train = GetTrain();
	double Sum = 0.0;
	for (const int32 Stall : Train)
	{
		Sum += M_Stalls[Stall].Health;
	}
	return Train.IsEmpty() ? 0.0 : Sum / Train.Num();
}

void FShieldRailRoundhouseYard::SetTrainHealth(const TArray<int32>& Train, const double Health)
{
	// A wagon that is this near to nothing burnt out at the step before.
	constexpr double Rounding = 0.001;
	double Left = Health * Train.Num();
	for (const int32 Stall : Train)
	{
		const double Part = FMath::Clamp(Left, 0.0, 1.0);
		M_Stalls[Stall].Health = Part < Rounding ? 0.0 : Part;
		Left -= Part;
	}
}

double FShieldRailRoundhouseYard::Repair(const double Amount)
{
	double Left = Amount;
	for (FShieldRailStall& Stall : M_Stalls)
	{
		if (Stall.State != EShieldRailStallState::Ready || Stall.GetIsBurnt())
		{
			continue;
		}
		const double Used = FMath::Min(Left, 1.0 - Stall.Health);
		Stall.Health += Used;
		Left -= Used;
	}
	return Amount - Left;
}

bool FShieldRailRoundhouseYard::GetNeedsRepair() const
{
	return M_Stalls.ContainsByPredicate([](const FShieldRailStall& Stall)
	{
		return Stall.State == EShieldRailStallState::Ready && not Stall.GetIsBurnt() && Stall.Health < 1.0;
	});
}

int32 ShieldRailTrainDamage::GetBurntCount(const double Health, const int32 WagonCount)
{
	// A train with a burnt wagon and all others whole is exactly at a step, and that wagon stays burnt.
	constexpr double Rounding = 0.001;
	const int32 Steps = FMath::FloorToInt32((1.0 - Health) * WagonCount + Rounding);
	return FMath::Clamp(Steps, 0, FMath::Max(0, WagonCount - 1));
}
