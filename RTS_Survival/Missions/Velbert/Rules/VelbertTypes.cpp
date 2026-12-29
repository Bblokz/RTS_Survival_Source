// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertTypes.h"

DEFINE_LOG_CATEGORY(LogVelbert);

FVelbertLieState::FVelbertLieState()
{
	// The first and the last stand from 1941; the plots between them are empty.
	Dummies = {EVelbertDummy::Standing, EVelbertDummy::EmptyPlot, EVelbertDummy::EmptyPlot, EVelbertDummy::Standing};
}

int32 FVelbertLieState::CountStanding() const
{
	int32 Count = 0;
	for (const EVelbertDummy Dummy : Dummies)
	{
		Count += Dummy == EVelbertDummy::Standing ? 1 : 0;
	}
	return Count;
}

EVelbertDummy FVelbertLieState::GetDummyState(const int32 Index) const
{
	if (not Dummies.IsValidIndex(Index))
	{
		return EVelbertDummy::EmptyPlot;
	}
	const bool bIsShining = Dummies[Index] == EVelbertDummy::Standing && bIsLit && not bHasFallen;
	return bIsShining ? EVelbertDummy::StandingAndLit : Dummies[Index];
}

FVelbertState::FVelbertState()
{
	Lies.SetNum(LieCount);
	LostMills.Init(false, MillCount);
	LitBaskets.Init(false, BasketCount);
}

int32 FVelbertState::CountStandingMills() const
{
	int32 Count = 0;
	for (const bool bIsLost : LostMills)
	{
		Count += bIsLost ? 0 : 1;
	}
	return Count;
}

int32 FVelbertState::GetMillState(const int32 Index) const
{
	constexpr int32 Destroyed = 2;
	if (LostMills.IsValidIndex(Index) && LostMills[Index])
	{
		return Destroyed;
	}
	return bIsDark ? 1 : 0;
}

int32 FVelbertState::GetEvacuationState() const
{
	constexpr int32 Gone = 2;
	if (GetIsOver() && bIsWon)
	{
		return Gone;
	}
	const bool bIsReady = Stage == EVelbertStageId::GoHome || Stage == EVelbertStageId::HoldWorkshop;
	return bIsReady ? 1 : 0;
}

int32 FVelbertState::GetGunPlaceState(const int32 Index) const
{
	constexpr int32 Destroyed = 2;
	if (Index != Guns.Place || Guns.bIsMoving)
	{
		return 0;
	}
	return Guns.bIsDestroyed ? Destroyed : 1;
}

int32 FVelbertState::GetLieOfStage(const EVelbertStageId Stage)
{
	switch (Stage)
	{
	case EVelbertStageId::Lie1: return 0;
	case EVelbertStageId::Lie2: return 1;
	case EVelbertStageId::Lie3: return 2;
	default: return INDEX_NONE;
	}
}

EVelbertPlace FVelbertState::GetPlaceOfLie(const int32 Lie)
{
	const bool bIsLie = Lie >= 0 && Lie < LieCount;
	return bIsLie ? static_cast<EVelbertPlace>(static_cast<int32>(EVelbertPlace::Lie1) + Lie) : EVelbertPlace::None;
}

int32 FVelbertState::GetLieOfPlace(const EVelbertPlace Place)
{
	const int32 Lie = static_cast<int32>(Place) - static_cast<int32>(EVelbertPlace::Lie1);
	return Lie >= 0 && Lie < LieCount ? Lie : INDEX_NONE;
}

int32 FVelbertState::GetBasketOfPlace(const EVelbertPlace Place)
{
	const int32 Basket = static_cast<int32>(Place) - static_cast<int32>(EVelbertPlace::Basket1);
	return Basket >= 0 && Basket < BasketCount ? Basket : INDEX_NONE;
}
