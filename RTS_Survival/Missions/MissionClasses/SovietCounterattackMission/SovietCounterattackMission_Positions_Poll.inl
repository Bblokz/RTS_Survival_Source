#include "RTS_Survival/Game/Net/RTSNetRole.h"
// Copyright (C) Bas Blokzijl - All rights reserved.

void USovietCounterattackMission::Positions_Poll()
{
	UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(Settings) || M_Phase != EPhase::Preparing || M_DigInPositions.IsEmpty())
	{
		if (World != nullptr)
		{
			World->GetTimerManager().ClearTimer(M_PositionPollTimer);
		}
		return;
	}
	const FSovietCounterattackDigInIntroSettings& Intro = Settings->DigInIntro;
	TArray<bool> Held;
	Held.Init(false, M_DigInPositions.Num());
	for (TActorIterator<ATankMaster> It(World); It; ++It)
	{
		if (FRTSNetRole::GetIsLingeringDeadPawn(*It))
		{
			continue;
		}
		const int32 HeldIndex = Positions_FindHeldIndex(*It);
		if (Held.IsValidIndex(HeldIndex))
		{
			Held[HeldIndex] = true;
		}
	}
	const int32 HeldBefore = GetDigInPositionsHeld();
	for (int32 Index = 0; Index < Held.Num(); ++Index)
	{
		Positions_SetHeld(Index, Held[Index]);
	}
	const int32 HeldNow = GetDigInPositionsHeld();
	if (HeldNow != HeldBefore)
	{
		Positions_RefreshObjective();
	}
	if (HeldNow > 0 && not bM_FirstPositionLinePlayed)
	{
		bM_FirstPositionLinePlayed = true;
		if (Intro.FirstPositionHeldLine != nullptr)
		{
			PlayPortrait(Intro.VoiceLinePortrait, Intro.FirstPositionHeldLine);
		}
	}
}

AAircraftMaster* USovietCounterattackMission::Arrival_FindAircraft() const
{
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return nullptr;
	}
	AAircraftMaster* Closest = nullptr;
	float ClosestDistanceSquared = TNumericLimits<float>::Max();
	for (TActorIterator<AAircraftMaster> It(World); It; ++It)
	{
		if (FRTSNetRole::GetIsLingeringDeadPawn(*It))
		{
			continue;
		}
		AAircraftMaster* const Aircraft = *It;
		if (not IsValid(Aircraft) || not FRTSPlayers::IsActorHostileToPlayer(Aircraft, 1))
		{
			continue;
		}
		const float DistanceSquared = FVector::DistSquared2D(Aircraft->GetActorLocation(), M_ArrivalPadGround);
		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			Closest = Aircraft;
		}
	}
	return Closest;
}
