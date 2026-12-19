#include "RTSFreezeGuard.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

void FRTSFreezeGuard::HoldWorld(UWorld& World) const
{
	World.GetWorldSettings()->SetPauserPlayerState(GetMutableDefault<APlayerState>());
	if (auto* const Controller = World.GetFirstPlayerController())
	{
		Controller->DisableInput(Controller);
	}
}

void FRTSFreezeGuard::ReleaseWorld(UWorld& World, const bool bAllowInput)
{
	World.GetWorldSettings()->SetPauserPlayerState(nullptr);
	if (auto* const Controller = World.GetFirstPlayerController(); bAllowInput && Controller)
	{
		Controller->EnableInput(Controller);
	}
	Drain();
}

void FRTSFreezeGuard::ReplicatePaused(UWorld& World, int32& Cursor) const
{
	constexpr int32 Slice = 128;
	int32 Remaining = Slice;
	int32 Offset = 0;
	for (ULevel* Level : World.GetLevels())
	{
		if (not IsValid(Level))
		{
			continue;
		}
		const int32 Count = Level->Actors.Num();
		const int32 First = Cursor - Offset;
		// Traverse the flattened actor list without holding an iterator across replication.
		if (First >= Count)
		{
			Offset += Count;
			continue;
		}
		for (int32 Index = FMath::Max(0, First); Index < Count; ++Index)
		{
			AActor* const Actor = Level->Actors[Index];
			if (IsValid(Actor) && Actor->GetIsReplicated())
			{
				Actor->ForceNetUpdate();
			}
			if (--Remaining == 0)
			{
				Cursor = Offset + Index + 1;
				return;
			}
		}
		Offset += Count;
	}
	Cursor = 0;
}
