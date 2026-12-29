// Copyright (C) Bas Blokzijl - All rights reserved.

// Network copy of the sections: facet ChunkMask, which has a free length on the wire. Docs/Environment/ParisRuinFall.md.

#include "RuinSectionComponent.h"

#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "ProfilingDebugging/ScopedTimers.h"
#include "RuinFallSubsystem.h"
#include "RuinSectionSet.h"

namespace RuinSectionNet
{
	constexpr uint8 KindFalls = 1;
	constexpr uint8 KindHole = 2;
	constexpr int32 BytesPerFall = 3;
	constexpr int32 HoleBytes = 7;
	constexpr int32 MaskBytes = URuinSectionSet::MaxSections / 8;
	constexpr int32 MaxFallsPerEvent = (RTSWorldEvent::MaxChunkDelta - 1) / BytesPerFall;
	constexpr uint8 WornBit = 128;
	constexpr float RadiusStep = 2.f;

	uint8 PackWay(const FRuinFall& Fall)
	{
		return uint8(uint8(Fall.Mode) | (Fall.bWornDown ? WornBit : 0));
	}

	FRuinFall ReadFall(const uint8 Section, const uint8 Yaw, const uint8 Way)
	{
		FRuinFall Fall;
		Fall.Section = Section;
		Fall.Yaw = Yaw;
		Fall.Mode = ERuinFallMode(FMath::Min(Way & (WornBit - 1), int32(ERuinFallMode::Slump)));
		Fall.bWornDown = (Way & WornBit) != 0;
		return Fall;
	}

	void PackHole(TArray<uint8>& Bytes, const FRuinHole& Hole)
	{
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			RTSWorldEvent::Write16(Bytes, RTSWorldEvent::Signed(Hole.Centre[Axis]));
		}
		Bytes.Add(uint8(FMath::Clamp(FMath::RoundToInt32(Hole.Radius / RadiusStep), 1, int32(MAX_uint8))));
	}

	FRuinHole ReadHole(const TConstArrayView<uint8> Bytes)
	{
		FRuinHole Hole;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			Hole.Centre[Axis] = int16(RTSWorldEvent::Read16(Bytes, Axis * 2));
		}
		Hole.Radius = Bytes[HoleBytes - 1] * RadiusStep;
		return Hole;
	}
}

FRuinHole FRuinHole::GetRounded() const
{
	TArray<uint8> Bytes;
	RuinSectionNet::PackHole(Bytes, *this);
	return RuinSectionNet::ReadHole(Bytes);
}

const FRuinFall* URuinSectionComponent::FindFall(const int32 Section) const
{
	return M_Falls.FindByPredicate([Section](const FRuinFall& Fall) { return Fall.Section == Section; });
}

bool URuinSectionComponent::GetIsOnStandingWall(const FRuinHole& Hole) const
{
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		if (M_Model.GetIsWallStanding(Section) && GetTouches(Hole, Section))
		{
			return true;
		}
	}
	return false;
}

TArray<uint8> URuinSectionComponent::NetPackState() const
{
	using namespace RuinSectionNet;
	TArray<uint8> State;
	if (not bM_IsSplit)
	{
		return State;
	}
	State = RTSWorldEvent::Mask(URuinSectionSet::MaxSections, [this](const int32 Section)
	{
		return FindFall(Section) != nullptr;
	});
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		if (const FRuinFall* const Fall = FindFall(Section))
		{
			State.Add(Fall->Yaw);
			State.Add(PackWay(*Fall));
		}
	}
	// Holes that touch no standing wall are gone with it (ForgetHolesOfFallenWalls); this makes sure of it.
	const TArray<FRuinHole> Seen = M_Holes.FilterByPredicate([this](const FRuinHole& Hole) { return GetIsOnStandingWall(Hole); });
	State.Add(uint8(Seen.Num()));
	for (const FRuinHole& Hole : Seen)
	{
		PackHole(State, Hole);
	}
	return State;
}

void URuinSectionComponent::NetPublish(const TArray<uint8>& State, const TArray<uint8>& Delta)
{
	if (M_TestReceiver)
	{
		M_TestReceiver(State, Delta);
	}
	if (RTSWorldEvent::IsHost(GetWorld()))
	{
		RTSWorldEvent::Publish(*GetOwner(), ERTSNetFacet::ChunkMask, M_NetVersion, State, Delta);
	}
}

void URuinSectionComponent::NetPublishFalls(const TArray<FRuinFall>& Falls)
{
	using namespace RuinSectionNet;
	if (not M_TestReceiver && not RTSWorldEvent::IsHost(GetWorld()))
	{
		return;
	}
	const TArray<uint8> State = NetPackState();
	for (int32 First = 0; First < Falls.Num(); First += MaxFallsPerEvent)
	{
		const int32 End = FMath::Min(First + MaxFallsPerEvent, Falls.Num());
		TArray<uint8> Delta;
		Delta.Add(uint8(1 + (End - First) * BytesPerFall));
		Delta.Add(KindFalls);
		for (int32 Index = First; Index < End; ++Index)
		{
			Delta.Add(uint8(Falls[Index].Section));
			Delta.Add(Falls[Index].Yaw);
			Delta.Add(PackWay(Falls[Index]));
		}
		NetPublish(State, Delta);
	}
}

void URuinSectionComponent::NetPublishHole(const FRuinHole& Hole)
{
	if (not M_TestReceiver && not RTSWorldEvent::IsHost(GetWorld()))
	{
		return;
	}
	TArray<uint8> Delta;
	Delta.Add(uint8(1 + RuinSectionNet::HoleBytes));
	Delta.Add(RuinSectionNet::KindHole);
	RuinSectionNet::PackHole(Delta, Hole);
	NetPublish(NetPackState(), Delta);
}

void URuinSectionComponent::NetCopy_ApplyBreak(const TConstArrayView<uint8> Bytes, const bool bDelta, const bool bEffects)
{
	if (Bytes.IsEmpty() || not GetIsUsable() || not GetIsValidHouseMesh())
	{
		return;
	}
	double Unused = 0.;
	URuinFallSubsystem* const Subsystem = GetFalls();
	const FScopedDurationTimer Cost(Subsystem != nullptr ? Subsystem->GetCostSeconds() : Unused);
	if (Subsystem != nullptr && bDelta && bEffects && Subsystem->PostponeBreak(*this, Bytes))
	{
		return;
	}
	if (Subsystem != nullptr)
	{
		// A whole state is newer than what waits.
		Subsystem->ApplyWaitingBreaks(*this);
	}
	NetApplyNow(Bytes, bDelta, bEffects);
}

void URuinSectionComponent::NetApplyWaited(const TConstArrayView<uint8> Bytes)
{
	if (GetIsUsable() && GetIsValidHouseMesh())
	{
		constexpr bool bDelta = true;
		constexpr bool bEffects = true;
		NetApplyNow(Bytes, bDelta, bEffects);
	}
}

void URuinSectionComponent::NetApplyNow(const TConstArrayView<uint8> Bytes, const bool bDelta, const bool bEffects)
{
	if (bDelta)
	{
		NetApplyDelta(Bytes.RightChop(1), bEffects);
	}
	else
	{
		NetApplyState(Bytes);
	}
	if (RTSWorldEvent::IsSmoke())
	{
		RTSWorldEvent::Report(*GetOwner(), ERTSNetFacet::ChunkMask, NetPackState());
	}
}

void URuinSectionComponent::NetApplyFall(const FRuinFall& Fall, const bool bEffects)
{
	// A state record can overtake the event.
	if (not M_Model.GetIsWallStanding(Fall.Section))
	{
		return;
	}
	M_Model.SetFallen(Fall.Section);
	M_Falls.Add(Fall);
	StartFall(Fall, bEffects);
}

void URuinSectionComponent::NetApplyDelta(const TConstArrayView<uint8> Bytes, const bool bEffects)
{
	using namespace RuinSectionNet;
	if (Bytes.IsEmpty())
	{
		return;
	}
	Split(not bEffects);
	if (Bytes[0] == KindHole && Bytes.Num() == 1 + HoleBytes)
	{
		const FRuinHole Hole = ReadHole(Bytes.RightChop(1));
		AddHole(Hole);
		if (bEffects)
		{
			const FVector WorldPoint = GetHouseTransform().TransformPosition(Hole.Centre);
			ThrowHoleDebris(WorldPoint, Hole.Radius, (GetHouseTransform().GetLocation() - WorldPoint).GetSafeNormal2D());
		}
		return;
	}
	for (int32 Offset = 1; Bytes[0] == KindFalls && Offset + BytesPerFall <= Bytes.Num(); Offset += BytesPerFall)
	{
		NetApplyFall(ReadFall(Bytes[Offset], Bytes[Offset + 1], Bytes[Offset + 2]), bEffects);
	}
	ForgetHolesOfFallenWalls();
}

void URuinSectionComponent::NetApplyState(const TConstArrayView<uint8> Bytes)
{
	using namespace RuinSectionNet;
	constexpr int32 BytesPerRecord = 2;
	if (Bytes.Num() <= MaskBytes)
	{
		return;
	}
	constexpr bool bSilent = true;
	Split(bSilent);
	int32 Offset = MaskBytes;
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		if (not RTSWorldEvent::Test(Bytes, Section))
		{
			continue;
		}
		if (Offset + BytesPerRecord > Bytes.Num())
		{
			return;
		}
		constexpr bool bEffects = false;
		NetApplyFall(ReadFall(uint8(Section), Bytes[Offset], Bytes[Offset + 1]), bEffects);
		Offset += BytesPerRecord;
	}
	const int32 HoleCount = Bytes.IsValidIndex(Offset) ? Bytes[Offset++] : 0;
	M_Holes.Reset();
	for (int32 Index = 0; Index < HoleCount && Offset + HoleBytes <= Bytes.Num(); ++Index, Offset += HoleBytes)
	{
		M_Holes.Add(ReadHole(Bytes.Slice(Offset, HoleBytes)));
	}
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		WriteHoles(Section);
	}
}
