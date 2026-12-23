#include "RTSFreezeGuard.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

void FRTSFreezeGuard::HoldWorld(UWorld& World)
{
	auto* const Settings = World.GetWorldSettings();
	auto* const Pauser = Settings->GetPauserPlayerState();
	if (Pauser != GetDefault<APlayerState>())
	{
		// Also while holding: the host may release a frame earlier, and its pauser arrives here before our own release.
		PreviousPauser = Pauser;
	}
	else if (not bCaptured)
	{
		PreviousPauser = nullptr;
	}
	if (not bCaptured)
	{
		auto* const Controller = World.GetFirstPlayerController();
		InputOwner = Controller;
		bRestoreInput = Controller && Controller->InputEnabled();
		bCaptured = true;
	}
	Settings->SetPauserPlayerState(GetMutableDefault<APlayerState>());
	if (auto* const Controller = World.GetFirstPlayerController())
	{
		Controller->DisableInput(Controller);
	}
}

void FRTSFreezeGuard::ReleaseWorld(UWorld& World, const bool bAllowInput)
{
	auto* const Settings = World.GetWorldSettings();
	if (Settings->GetPauserPlayerState() == GetDefault<APlayerState>())
	{
		Settings->SetPauserPlayerState(PreviousPauser.Get());
		// A restored pause keeps world time still, and the net driver schedules by it.
		Settings->ForceNetUpdate();
	}
	bCaptured = false;
	if (auto* const Controller = InputOwner.Get(); Controller
		&& CanRestoreInput(bAllowInput, Controller == World.GetFirstPlayerController()))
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
