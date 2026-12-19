#pragma once

#include "../Start/RTSStartWire.h"

class APlayerController;
class APlayerState;

struct FRTSFrozenCut
{
	uint32 Tick = 0, Movement = 0, LastRequest = 0;
	uint64 Simulation = 0;

	void Write(FRTSStartWire& Body) const
	{
		Body.Put(Tick);
		Body.Put(Movement);
		Body.Put(Simulation, 8);
		Body.Put(LastRequest);
	}

	void Read(FRTSStartWire& Body)
	{
		Tick = Body.Number();
		Movement = Body.Number();
		Simulation = Body.Read(8);
		LastRequest = Body.Number();
	}

	double Origin(const int64 LocalRelease) const
	{
		constexpr double Milliseconds = 1000.;
		return double(LocalRelease) / RTSStart::Second - Movement / Milliseconds;
	}
};

/** @brief Owned by a single world. Async completions marshal to game thread before consulting this fence. */
struct FRTSFreezeGuard
{
	struct FJob
	{
		TWeakObjectPtr<UObject> Owner;
		uint64 WorldToken = 0;
		TFunction<void(UObject&)> Continue;
	};

	uint64 Token = 0;
	TArray<FJob> Pending;
	bool bHeld = false;
	FRTSFrozenCut Cut;

	void Complete(FJob Job)
	{
		check(IsInGameThread());
		if (not Token || Job.WorldToken != Token || not Job.Continue)
		{
			return;
		}
		if (bHeld)
		{
			Pending.Add(MoveTemp(Job));
			return;
		}
		if (auto* const Owner = Job.Owner.Get())
		{
			Job.Continue(*Owner);
		}
	}

	void Drain()
	{
		bHeld = false;
		auto Jobs = MoveTemp(Pending);
		for (auto& Job : Jobs)
		{
			Complete(MoveTemp(Job));
		}
	}

	TWeakObjectPtr<APlayerState> PreviousPauser;
	TWeakObjectPtr<APlayerController> InputOwner;
	bool bCaptured = false;
	bool bRestoreInput = false;
	bool CanRestoreInput(const bool bAllowed, const bool bSameController) const
	{
		return bAllowed && bRestoreInput && bSameController;
	}
	void HoldWorld(UWorld& World);
	void ReleaseWorld(UWorld& World, bool bAllowInput);
	void ReplicatePaused(UWorld& World, int32& Cursor) const;
};
