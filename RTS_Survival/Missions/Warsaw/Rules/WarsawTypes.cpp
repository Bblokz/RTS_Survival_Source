// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawTypes.h"

DEFINE_LOG_CATEGORY(LogWarsaw);

namespace WarsawTypesPrivate
{
	constexpr int32 Whole = 0;
	constexpr int32 Burning = 1;
	constexpr int32 Burnt = 2;

	constexpr int32 WeighHarvest = 0;
	constexpr int32 WeighCaptured = 1;
	constexpr int32 WeighSouth = 2;
	constexpr int32 WeighRiver = 3;
}

int32 FWarsawState::CountFriends() const
{
	int32 Friends = 0;
	for (const FWarsawPocketState& Pocket : Pockets)
	{
		Friends += Pocket.GetHasJoined() ? 1 : 0;
	}
	return Friends;
}

int32 FWarsawState::GetSiloState(const int32 Silo) const
{
	using namespace WarsawTypesPrivate;
	if (not bIsBreached || VaultTotal <= 0.f)
	{
		return Whole;
	}
	const float SiloSeconds = VaultTotal / SiloCount;
	const float Burned = VaultTotal - VaultLeft;
	if (Burned >= SiloSeconds * (Silo + 1))
	{
		return Burnt;
	}
	return Burned >= SiloSeconds * Silo ? Burning : Whole;
}

int32 FWarsawState::GetWeighState() const
{
	using namespace WarsawTypesPrivate;
	if (not GetIsSiteDone(EWarsawSite::WeighStation))
	{
		return WeighHarvest;
	}
	if (NextRoad == EWarsawRoad::None)
	{
		return WeighCaptured;
	}
	return NextRoad == EWarsawRoad::South ? WeighSouth : WeighRiver;
}

float FWarsawState::GetSeedShare() const
{
	if (not bIsBreached)
	{
		return 1.f;
	}
	return VaultTotal > 0.f ? FMath::Clamp(VaultLeft / VaultTotal, 0.f, 1.f) : 0.f;
}

int32 FWarsawState::GetShownSeedPercent() const
{
	constexpr float FullPercent = 100.f;
	return FMath::FloorToInt32(GetSeedShare() * FullPercent);
}
