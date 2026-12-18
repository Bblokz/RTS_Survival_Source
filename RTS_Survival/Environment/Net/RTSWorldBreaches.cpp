// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSWorldCodecs.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallTankBreachComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"

namespace RTSWorldBreaches
{
	constexpr int32 Stride = 17;
	constexpr float ProgressScale = 32767.f;
	constexpr float SlopeScale = 1000.f;

	void Append(TArray<uint8>& Bytes, const FWallHoleFieldBreach& Breach, const uint8 Travel)
	{
		using namespace RTSWorldEvent;
		Write16(Bytes, Signed(Breach.UMin));
		Write16(Bytes, Signed(Breach.UMax));
		Write16(Bytes, Signed(Breach.GroundZ));
		Write16(Bytes, Signed(Breach.HullHeight));
		Write16(Bytes, Signed(Breach.TopCollapse * ProgressScale));
		Write16(Bytes, Signed(Breach.VSlope * SlopeScale));
		Write16(Bytes, Signed(Breach.EdgeBand));
		Write16(Bytes, Signed(Breach.StubHeight));
		Bytes.Add(Travel);
	}

	FWallHoleFieldBreach Read(const RTSWorldEvent::FBytes Bytes)
	{
		using namespace RTSWorldEvent;
		FWallHoleFieldBreach Breach;
		Breach.UMin = int16(Read16(Bytes));
		Breach.UMax = int16(Read16(Bytes, 2));
		Breach.GroundZ = int16(Read16(Bytes, 4));
		Breach.HullHeight = int16(Read16(Bytes, 6));
		Breach.TopCollapse = Read16(Bytes, 8) / ProgressScale;
		Breach.VSlope = int16(Read16(Bytes, 10)) / SlopeScale;
		Breach.EdgeBand = Read16(Bytes, 12);
		Breach.StubHeight = Read16(Bytes, 14);
		return Breach;
	}
}

void UWallHoleDamageComponent::NetNoteBreach(const int32 Index, const FVector& Direction)
{
	using namespace RTSWorldBreaches;
	auto* const Wall = Cast<ADestructableEnvActor>(GetOwner());
	if (IsValid(Wall) && not Wall->IsUnitAlive())
	{
		// Death replays the whole-wall crumble.
		GetWorld()->GetTimerManager().ClearTimer(M_NetBreachTimer);
		M_NetPendingBreaches.Reset();
		return;
	}
	M_NetBreachDirections.SetNumZeroed(M_Breaches.Num());
	if (M_Breaches.IsValidIndex(Index))
	{
		M_NetBreachDirections[Index] = FRotator::CompressAxisToByte(Direction.Rotation().Yaw);
		M_NetPendingBreaches.AddUnique(Index);
		if (not GetWorld()->GetTimerManager().IsTimerActive(M_NetBreachTimer))
		{
			NetFlushBreach();
		}
		return;
	}
	M_NetPendingBreaches.Reset();
	NetPublishBreach(INDEX_NONE);
}

void UWallHoleDamageComponent::NetFlushBreach()
{
	if (M_NetPendingBreaches.IsEmpty() || bM_HasCollapsed || not RTSWorldEvent::IsHost(GetWorld()))
	{
		return;
	}
	constexpr float Interval = 0.1f;
	const int32 Index = M_NetPendingBreaches[0];
	M_NetPendingBreaches.RemoveAt(0);
	GetWorld()->GetTimerManager().SetTimer(M_NetBreachTimer, this, &UWallHoleDamageComponent::NetFlushBreach,
	                                       Interval, false);
	NetPublishBreach(Index);
}

void UWallHoleDamageComponent::NetPublishBreach(const int32 Index)
{
	using namespace RTSWorldBreaches;
	TArray<uint8> State;
	TArray<uint8> Delta;
	for (int32 Current = 0; Current < M_Breaches.Num(); ++Current)
	{
		Append(State, M_Breaches[Current], M_NetBreachDirections[Current]);
		if (Current == Index)
		{
			Delta.Add(uint8(Index));
			Delta.Append(State.GetData() + Current * Stride, Stride);
		}
	}
	RTSWorldEvent::Publish(*GetOwner(), ERTSNetFacet::Breaches, M_NetBreachVersion, State, Delta);
}

void UWallHoleDamageComponent::NetCopy_ApplyBreaches(const TConstArrayView<uint8> Bytes, const bool bDelta,
                                                   const bool bEffects)
{
	using namespace RTSWorldBreaches;
	if (not GetIsValidWallMesh() || not GetIsFieldMode())
	{
		return;
	}
	EnsureWallShapeIsCurrent();
	if (bDelta && Bytes.Num() == Stride + 1)
	{
		NetApplyBreach(Bytes[0], Bytes.RightChop(1), bEffects);
		if (RTSWorldEvent::IsSmoke())
		{
			NetPublishBreach(INDEX_NONE);
		}
		if (not bEffects)
		{
			NetRefreshMask();
		}
		return;
	}
	if (bDelta || Bytes.Num() % Stride != 0)
	{
		return;
	}
	const int32 Count = Bytes.Num() / Stride;
	if (Count < M_Breaches.Num())
	{
		M_Breaches.SetNum(Count);
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		NetApplyBreach(Index, Bytes.Slice(Index * Stride, Stride), false);
	}
	if (RTSWorldEvent::IsSmoke())
	{
		NetPublishBreach(INDEX_NONE);
	}
	NetRefreshMask();
	if (auto* const Manager = GetOwner()->FindComponentByClass<UWallTankBreachComponent>())
	{
		Manager->NetCopy_RebuildBlocks();
	}
}

void UWallHoleDamageComponent::NetApplyBreach(const int32 Index, const TConstArrayView<uint8> Bytes,
                                            const bool bEffects)
{
	FWallTankCrossing Crossing;
	Crossing.BreachIndex = Index;
	Crossing.Breach = RTSWorldBreaches::Read(Bytes);
	Crossing.LastTravel = RTSWorldEvent::Direction(Bytes.Last());
	const float Previous = M_Breaches.IsValidIndex(Index) ? M_Breaches[Index].TopCollapse : -1.f;
	if (not M_Breaches.IsValidIndex(Index))
	{
		M_Breaches.SetNum(Index + 1);
	}
	if (bEffects)
	{
		ApplyBreach(Crossing.BreachIndex, Crossing.Breach, Crossing.LastTravel, 1.f, FBox2D(ForceInit));
	}
	M_Breaches[Index] = Crossing.Breach;
	if (RTSWorldEvent::IsSmoke())
	{
		M_NetBreachDirections.SetNumZeroed(M_Breaches.Num());
		M_NetBreachDirections[Index] = Bytes.Last();
	}
	if (auto* const Manager = GetOwner()->FindComponentByClass<UWallTankBreachComponent>())
	{
		Manager->NetCopy_UpdateBreach(Crossing, Previous, bEffects);
	}
}

void UWallTankBreachComponent::NetCopy_UpdateBreach(const FWallTankCrossing& Crossing, const float Previous,
                                                  const bool bEffects)
{
	if (not GetIsValidHoleDamage() || not GetIsValidWallMesh())
	{
		return;
	}
	if (bEffects && Previous < 0.f)
	{
		constexpr float ContactShare = 0.6f;
		PlayBreachEffects(GetBreachWorldPoint(Crossing.Breach, 0.f), Settings.DustScale * ContactShare);
	}
	if (bEffects && Previous <= 0.f && Crossing.Breach.TopCollapse > 0.f)
	{
		OnTopStartsFalling(Crossing);
	}
	if (Crossing.Breach.TopCollapse >= 1.f)
	{
		NetCopy_RebuildLanes();
	}
	if (Previous >= 1.f && bEffects)
	{
		NetCopy_RebuildBlocks();
	}
	if (Previous < 1.f && Crossing.Breach.TopCollapse >= 1.f)
	{
		if (bEffects)
		{
			OnTopFallen(Crossing);
			return;
		}
		SpawnRubble(Crossing);
		NetCopy_RebuildBlocks();
	}
}

void UWallTankBreachComponent::NetCopy_RebuildLanes()
{
	M_TankLanes.Reset();
	for (int32 Index = 0; Index < M_HoleDamage->GetBreachCount(); ++Index)
	{
		const auto* const Gap = M_HoleDamage->GetBreach(Index);
		if (Gap && Gap->TopCollapse >= 1.f)
		{
			M_TankLanes.Emplace(Gap->UMin, Gap->UMax);
		}
	}
}

void UWallTankBreachComponent::NetCopy_RebuildBlocks()
{
	if (not GetIsValidHoleDamage())
	{
		return;
	}
	NetCopy_RebuildLanes();
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (Settings.bManageWallNav)
	{
		BuildWallNav();
	}
	RebuildWeaponCollision();
}
