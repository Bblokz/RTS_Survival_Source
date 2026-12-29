// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathDevourStreets.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "PurpleDeathDevourTypes.h"
#include "PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"

DEFINE_LOG_CATEGORY_STATIC(LogPurpleDeathStreets, Log, All);

namespace PurpleDeathDevourStreets
{
	constexpr int32 PiecesPerTick = 8;
	constexpr float BreakAfterSeconds = 20.f;
	// Not everything that was covered in the same second falls in the same second.
	constexpr float RaggedSeconds = 20.f;
	constexpr float BreakApartSeconds = 0.5f;

	const TCHAR* const Folder = TEXT("/Paris/Streets/BP_Paris_");
	// The last metro station and its entrances belong to the mission.
	const TCHAR* const KeptName = TEXT("Metro");
}

bool FPurpleDeathDevourStreets::GetIsFurniture(const FString& ClassPath)
{
	using namespace PurpleDeathDevourStreets;
	return ClassPath.Contains(Folder) && not ClassPath.Contains(KeptName);
}

void FPurpleDeathDevourStreets::Reset()
{
	M_Pieces.Empty();
	M_NextPiece = 0;
	M_NextBreakTime = 0.f;
	bM_HasSearched = false;
}

void FPurpleDeathDevourStreets::FindPieces(const UPurpleDeathGrowthSubsystem& Growth)
{
	bM_HasSearched = true;
	for (TActorIterator<ADestructableEnvActor> It(Growth.GetWorld()); It; ++It)
	{
		if (GetIsFurniture(It->GetClass()->GetPathName()))
		{
			M_Pieces.AddDefaulted_GetRef().Actor = *It;
		}
	}
	UE_LOG(LogPurpleDeathStreets, Log, TEXT("RTS_PD_STREET found=%d"), M_Pieces.Num());
}

void FPurpleDeathDevourStreets::TickHost(const UPurpleDeathGrowthSubsystem& Growth)
{
	using namespace PurpleDeathDevourStreets;
	if (not bM_HasSearched)
	{
		FindPieces(Growth);
	}
	const float Time = Growth.GetGrowthTime();
	for (int32 Step = 0; Step < PiecesPerTick && not M_Pieces.IsEmpty(); ++Step)
	{
		M_NextPiece = (M_NextPiece + 1) % M_Pieces.Num();
		FPiece& Piece = M_Pieces[M_NextPiece];
		ADestructableEnvActor* const Actor = Piece.Actor.Get();
		if (not IsValid(Actor) || Actor->GetCurrentHealth() <= 0.f)
		{
			// Run over or shot before.
			M_Pieces.RemoveAtSwap(M_NextPiece);
			continue;
		}
		const bool bWasCovered = Piece.bIsCovered;
		Piece.bIsCovered = Growth.IsCovered(Actor->GetActorLocation());
		if (Piece.bIsCovered && not bWasCovered)
		{
			Piece.BreakTime = Time + BreakAfterSeconds + FMath::FRand() * RaggedSeconds;
		}
		if (not Piece.bIsCovered || Time < Piece.BreakTime || Time < M_NextBreakTime)
		{
			continue;
		}
		M_NextBreakTime = Time + BreakApartSeconds;
		++M_Stats.NumStreetPieces;
		M_Pieces.RemoveAtSwap(M_NextPiece);
		// Last: what listens to this death may come back here.
		Actor->TriggerDestroyActor(ERTSDeathType::Radiation);
		return;
	}
}
