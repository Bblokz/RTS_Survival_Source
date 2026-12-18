#include "RTS_Survival/Game/Net/RTSNetRole.h"
// Copyright (C) Bas Blokzijl - All rights reserved.

TOptional<FVector> USurvivalPointsOfInterestSubsystem::FindThreatNearHerd(const FSurvivalWildlifeRecord& Record,
                                                                          const float Radius) const
{
	FVector Centre = FVector::ZeroVector;
	int32 Alive = 0;
	for (const TWeakObjectPtr<AActor>& Animal : Record.Actors)
	{
		if (Animal.IsValid())
		{
			Centre += Animal->GetActorLocation();
			++Alive;
		}
	}
	if (Alive == 0)
	{
		return {};
	}
	Centre /= Alive;
	const float Reach = Radius + SurvivalPOISubsystemConstants::HerdReachMargin;
	// Units are pawns; the player's camera pawn is the one controlled pawn that is not a unit.
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		if (FRTSNetRole::GetIsLingeringDeadPawn(*It))
		{
			continue;
		}
		const APawn* Pawn = *It;
		if (not IsValid(Pawn) or Pawn->IsPlayerControlled())
		{
			continue;
		}
		if (FVector::DistSquared2D(Pawn->GetActorLocation(), Centre) < FMath::Square(Reach))
		{
			return Pawn->GetActorLocation();
		}
	}
	return {};
}
