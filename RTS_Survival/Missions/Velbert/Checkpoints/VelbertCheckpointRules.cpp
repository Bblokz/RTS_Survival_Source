// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertCheckpointRules.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"

namespace VelbertCheckpointRulesPrivate
{
	/** @return How many lies have fallen: what the checkpoint says, else what the stage means. */
	int32 CountFallen(const FVelbertCheckpoint& Checkpoint)
	{
		if (Checkpoint.LiesFallen >= 0)
		{
			return FMath::Min(Checkpoint.LiesFallen, FVelbertState::LieCount);
		}
		switch (Checkpoint.Stage)
		{
		case EVelbertStageId::DarkStart:
		case EVelbertStageId::Lie1: return 0;
		case EVelbertStageId::Lie2: return 1;
		case EVelbertStageId::Lie3: return 2;
		default: return FVelbertState::LieCount;
		}
	}

	void FillLies(const FVelbertCheckpoint& Checkpoint, const float Full, FVelbertState& State)
	{
		const int32 Fallen = CountFallen(Checkpoint);
		for (int32 Index = 0; Index < Fallen; ++Index)
		{
			FVelbertLieState& Lie = State.Lies[Index];
			Lie.bHasFallen = true;
			Lie.Conviction = Full;
			for (EVelbertDummy& Dummy : Lie.Dummies)
			{
				Dummy = Dummy == EVelbertDummy::Standing ? EVelbertDummy::Burnt : Dummy;
			}
		}
		// After the lie broke no lie is active, but the one it was about still stands there.
		const bool bHasLie = State.GetActiveLie() != INDEX_NONE || Checkpoint.Stage == EVelbertStageId::HoldWorkshop;
		if (bHasLie && State.Lies.IsValidIndex(Fallen))
		{
			State.Lies[Fallen] = Checkpoint.Lie;
			State.Lies[Fallen].Dummies.SetNum(FVelbertLieState::DummyCount);
		}
	}

	void FillGuns(const FVelbertNumbers& Numbers, const FVelbertCheckpoint& Checkpoint, FVelbertState& State)
	{
		State.Guns.Place = FMath::Min(CountFallen(Checkpoint), FVelbertState::LieCount - 1);
		State.Guns.bIsDestroyed = Checkpoint.bAreGunsDestroyed;
		State.Guns.bIsMoving = Checkpoint.bAreGunsMoving && not State.Guns.bIsDestroyed;
		State.Guns.NextTruckAt = FMath::Max(Numbers.Guns.FirstTruckSeconds, State.Clock + Numbers.Guns.TruckAfterMoveSeconds);
	}

	void FillFlight(const FVelbertNumbers& Numbers, const FVelbertCheckpoint& Checkpoint, FVelbertState& State)
	{
		const float First = Numbers.Flights.FirstSeconds;
		const float Every = FMath::Max(1.f, Numbers.Flights.EverySeconds);
		if (Checkpoint.FlightIn >= 0.f)
		{
			State.Flight.StartsAt = State.Clock + Checkpoint.FlightIn;
			return;
		}
		const float Flown = State.Clock <= First ? 0.f : FMath::CeilToFloat((State.Clock - First) / Every);
		State.Flight.StartsAt = First + Flown * Every;
	}
}

FVelbertState VelbertCheckpointRules::MakeFreshState(const FVelbertNumbers& Numbers)
{
	FVelbertState State;
	State.Flight.StartsAt = Numbers.Flights.FirstSeconds;
	State.Guns.NextTruckAt = Numbers.Guns.FirstTruckSeconds;
	return State;
}

FVelbertState VelbertCheckpointRules::MakeState(const FVelbertNumbers& Numbers, const FVelbertCheckpoint& Checkpoint)
{
	using namespace VelbertCheckpointRulesPrivate;
	FVelbertState State = MakeFreshState(Numbers);
	State.Stage = Checkpoint.Stage;
	State.Clock = Checkpoint.Clock;
	State.StageClock = Checkpoint.StageClock;
	State.bIsHqDeployed = Checkpoint.bIsHqDeployed;
	State.bWantsBlackout = Checkpoint.bIsDark;
	State.bIsDark = Checkpoint.bIsDark;
	State.Sites = Checkpoint.Sites;
	State.bIsBridgeMended = Checkpoint.bIsBridgeMended;
	State.AttacksSent = Checkpoint.AttacksSent;
	for (int32 Mill = 0; Mill < FVelbertState::MillCount; ++Mill)
	{
		State.LostMills[Mill] = Checkpoint.LostMills.Contains(Mill + 1);
	}
	FillLies(Checkpoint, Numbers.Conviction.Full, State);
	FillGuns(Numbers, Checkpoint, State);
	FillFlight(Numbers, Checkpoint, State);
	State.Column.WarnLeft = Checkpoint.ColumnIn;
	State.Column.Clues = Checkpoint.Clues;
	State.bIsLieBroken = Checkpoint.Stage == EVelbertStageId::HoldWorkshop;
	State.Repair.Points = Checkpoint.RepairPoints;
	State.Repair.TanksDone = Checkpoint.TanksRepaired;
	State.Repair.bIsPauseTold = Checkpoint.TanksRepaired > 0;
	State.HoldLeft = State.bIsLieBroken ? Checkpoint.HoldLeft : 0.f;
	return State;
}
