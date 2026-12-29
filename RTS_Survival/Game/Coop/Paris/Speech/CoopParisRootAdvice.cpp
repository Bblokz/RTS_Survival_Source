// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisRootAdvice.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

namespace CoopParisRootAdvicePrivate
{
	// One root leaves a nest weak enough to finish it.
	constexpr uint8 LeastRoots = 2;
	constexpr int64 AgainSeconds = 25;
	// Three nests with a reminder each would be six; by then it is nagging.
	constexpr int32 MostTimes = 4;

	uint8 GetBit(const int32 PlayerIndex)
	{
		return static_cast<uint8>(1 << PlayerIndex);
	}
}

uint8 FCoopParisRootAdvice::Step(const int64 Now, const FCoopParisNestRow (&Nests)[CoopParis::CrownCount],
                                 const uint8 (&Hitters)[CoopParis::CrownCount])
{
	using namespace CoopParisRootAdvicePrivate;
	uint8 Listeners = 0;
	for (int32 Row = 0; Row < CoopParis::CrownCount; ++Row)
	{
		FNest& Nest = M_Nests[Row];
		WatchRoots(Nest, Nests[Row].Roots);
		if (Nest.Roots < LeastRoots)
		{
			continue;
		}
		for (int32 Index = 0; Index < PlayerCount; ++Index)
		{
			const uint8 Bit = GetBit(Index);
			const bool bIsDone = ((Nest.Reminded | Nest.Understood) & Bit) != 0;
			if ((Hitters[Row] & Bit) == 0 || bIsDone || not GetMayTell(M_Players[Index], Now))
			{
				continue;
			}
			Nest.Reminded |= Nest.Told & Bit;
			Nest.Told |= Bit;
			NoteTold(Bit, Now);
			Listeners |= Bit;
		}
	}
	return Listeners;
}

void FCoopParisRootAdvice::NoteTold(const uint8 Players, const int64 Now)
{
	for (int32 Index = 0; Index < PlayerCount; ++Index)
	{
		if ((Players & CoopParisRootAdvicePrivate::GetBit(Index)) != 0)
		{
			M_Players[Index].ToldAt = Now;
			++M_Players[Index].Times;
		}
	}
}

uint8 FCoopParisRootAdvice::GetUntold() const
{
	uint8 Players = 0;
	for (int32 Index = 0; Index < PlayerCount; ++Index)
	{
		Players |= M_Players[Index].Times == 0 ? CoopParisRootAdvicePrivate::GetBit(Index) : 0;
	}
	return Players;
}

void FCoopParisRootAdvice::WatchRoots(FNest& Nest, const uint8 Roots)
{
	// Roots grow again, so only the moment at which one falls shows that somebody cuts them.
	if (Roots < Nest.Roots)
	{
		Nest.Understood |= Nest.Told;
	}
	Nest.Roots = Roots;
}

bool FCoopParisRootAdvice::GetMayTell(const FPlayer& Player, const int64 Now) const
{
	using namespace CoopParisRootAdvicePrivate;
	const bool bIsPauseOver = Now >= Player.ToldAt + AgainSeconds * CoopParis::MsPerSecond;
	return Player.Times == 0 || (Player.Times < MostTimes && bIsPauseOver);
}
