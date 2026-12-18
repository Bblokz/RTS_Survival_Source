// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "RTS_Survival/Environment/Splines/ProceduralDestructibleSpline/ProceduralDestructibleSplineSpawner.h"
#include "RTS_Survival/Environment/Splines/DestructibleSpline/DestructibleSplineActor.h"

void UProceduralDestructibleSplineSpawner::NetRegister(const FName Socket, ADestructibleSplineActor& Spline)
{
	const int32 Slot = M_EligibleSocketNames.IndexOfByKey(Socket);
	if (Slot == INDEX_NONE)
	{
		return;
	}
	M_NetConnections.SetNum(M_EligibleSocketNames.Num());
	M_NetMasks.SetNum(M_EligibleSocketNames.Num());
	M_NetConnections[Slot] = &Spline;
	M_NetMasks[Slot].Reset();
}

bool UProceduralDestructibleSplineSpawner::NetNoteSegment(const ADestructibleSplineActor& Spline,
                                                        const TConstArrayView<uint8> Mask, TArray<uint8>& Delta)
{
	const int32 Slot = M_NetConnections.IndexOfByPredicate([&Spline](const auto& Connection)
	{
		return Connection.Get() == &Spline;
	});
	if (not M_NetMasks.IsValidIndex(Slot) || Slot > MAX_uint8 || Delta.Num() != 3 || Delta[1] != 0)
	{
		return false;
	}
	Delta[1] = uint8(Slot);
	M_NetMasks[Slot].Reset();
	M_NetMasks[Slot].Append(Mask.GetData(), Mask.Num());
	TArray<uint8> State;
	for (const auto& Part : M_NetMasks)
	{
		RTSWorldEvent::Write16(State, Part.Num());
		State.Append(Part);
	}
	RTSWorldEvent::Publish(*GetOwner(), ERTSNetFacet::Segments, M_NetVersion, State, Delta);
	return true;
}

void UProceduralDestructibleSplineSpawner::NetCopy_Connections(const TConstArrayView<uint8> Bytes,
                                                             const bool bDelta, const bool bEffects)
{
	if (bDelta)
	{
		if (Bytes.Num() != 3 || not M_NetConnections.IsValidIndex(Bytes[1]))
		{
			return;
		}
		ADestructibleSplineActor* const Spline = M_NetConnections[Bytes[1]].Get();
		if (not IsValid(Spline))
		{
			return;
		}
		const uint8 Local[] = {Bytes[0], 0, Bytes[2]};
		Spline->NetCopy_ApplyBreak(Local, true, bEffects);
		return;
	}
	int32 Offset = 0;
	for (int32 Slot = 0; Slot < M_NetConnections.Num() && Offset + 2 <= Bytes.Num(); ++Slot)
	{
		const int32 Length = RTSWorldEvent::Read16(Bytes, Offset);
		Offset += 2;
		if (Offset + Length > Bytes.Num())
		{
			return;
		}
		ADestructibleSplineActor* const Spline = M_NetConnections[Slot].Get();
		if (IsValid(Spline) && Length > 0)
		{
			Spline->NetCopy_ApplyBreak(Bytes.Slice(Offset, Length), false, false);
		}
		Offset += Length;
	}
}
