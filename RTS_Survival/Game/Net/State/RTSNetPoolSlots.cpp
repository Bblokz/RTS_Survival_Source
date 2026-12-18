// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetPoolSlots.h"

#include "Containers/StringConv.h"

void FRTSNetPoolSlots::Note(const FRTSNetMapActorKey& Pool, const FRTSNetPoolSlot& Slot, const double GrowthStartSeconds)
{
	if (Slot.Index < 0 || Slot.Index > MAX_uint16 || Slot.Generation < 0 || Slot.Amount < FRTSNetPoolSlot::Destroyed
		|| not FRTSNetWorldRecordWire::GetIsWritable(ERTSNetWorldRecordKind::MapActorRemoved, Pool.ActorName)
		|| FTCHARToUTF8(*Pool.LevelPackage).Length() > FRTSNetWorldRecordWire::MaxLevelNameBytes)
	{
		return;
	}
	const FString Key = Pool.LevelPackage + TEXT(":") + Pool.ActorName + TEXT(":") + FString::FromInt(Slot.Index);
	FChange& Change = M_Changes.FindOrAdd(Key);
	if (Change.Revision != 0 && Change.Record.Slot.Generation == Slot.Generation && Change.Record.Slot.Amount == Slot.Amount)
	{
		return;
	}
	Change.Record.Kind = ERTSNetWorldRecordKind::PoolSlot;
	Change.Record.Text = Pool.ActorName;
	Change.Record.LevelPackage = Pool.LevelPackage;
	Change.Record.Slot = Slot;
	Change.GrowthStartSeconds = GrowthStartSeconds;
	Change.Revision = ++M_Revision;
}

void FRTSNetHostWorldRecords::CollectPools(const FRTSNetPoolSlots& Pools, const double HostSeconds, const double WorldSeconds)
{
	if (M_PoolRevision == Pools.M_Revision)
	{
		return;
	}
	constexpr double MillisecondsPerSecond = 1000.0;
	for (const auto& Pair : Pools.M_Changes)
	{
		const auto& Change = Pair.Value;
		if (Change.Revision <= M_PoolRevision)
		{
			continue;
		}
		FRTSNetWorldRecord& Record = M_Records.Add_GetRef(Change.Record);
		// Before the first connection the match clock may not have started. Negative starts preserve elapsed growth.
		const double Elapsed = WorldSeconds - Change.GrowthStartSeconds;
		Record.Slot.StartMs = Record.Slot.Generation > 0
			? FMath::RoundToInt64(FMath::Clamp((HostSeconds - Elapsed) * MillisecondsPerSecond,
				-double(MAX_uint32), double(MAX_uint32))) : 0;
	}
	M_PoolRevision = Pools.M_Revision;
}
