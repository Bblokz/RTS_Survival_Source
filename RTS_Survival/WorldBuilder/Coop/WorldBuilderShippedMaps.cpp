// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderShippedMaps.h"

#include "RTS_Survival/Game/Net/Lobby/RTSCoopCustomMap.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

namespace WorldBuilderShippedMapsPrivate
{
	FString GetPackage(const USkirmishMapDefinition& Map)
	{
		return Map.Map.ToSoftObjectPath().GetLongPackageName();
	}

	/** Two versions of the game can differ in the starts of a map; whole units keep the text the same on every PC. */
	FString MakeDigest(const USkirmishMapDefinition& Map)
	{
		FRTSStartWire Wire;
		Wire.PutText(GetPackage(Map));
		for (const FSkirmishStartPosition& Start : Map.StartPositions)
		{
			Wire.PutText(FString::Printf(TEXT("%d %d %d %d"), FMath::RoundToInt32(Start.Location.X),
			                             FMath::RoundToInt32(Start.Location.Y), FMath::RoundToInt32(Start.Location.Z),
			                             FMath::RoundToInt32(Start.Yaw)));
		}
		return FRTSStartWire::Hash(Wire.Data);
	}
}

FGuid WorldBuilderShippedMaps::GetId(const USkirmishMapDefinition& Map)
{
	return FGuid::NewDeterministicGuid(WorldBuilderShippedMapsPrivate::GetPackage(Map));
}

bool WorldBuilderShippedMaps::TryDescribe(const USkirmishMapDefinition& Map, FRTSCoopCustomMap& OutMap)
{
	constexpr int32 MaxNameLetters = 40;
	const int32 Level = FRTSCoopCustomMap::FindLevel(WorldBuilderShippedMapsPrivate::GetPackage(Map));
	if (Level == INDEX_NONE)
	{
		return false;
	}
	OutMap.Id = GetId(Map);
	OutMap.Level = static_cast<uint8>(Level);
	OutMap.Digest = WorldBuilderShippedMapsPrivate::MakeDigest(Map);
	OutMap.Name = Map.DisplayName.ToString().Left(MaxNameLetters);
	OutMap.StartCount = static_cast<uint8>(Map.GetMaxPlayers());
	OutMap.bIsSkirmish = true;
	return OutMap.GetIsShipped() && OutMap.Legal();
}

void WorldBuilderShippedMaps::Append(TArray<FRTSCoopCustomMap>& Maps)
{
	for (const USkirmishMapDefinition* const Definition : USkirmishLauncher::GetShippedMaps())
	{
		FRTSCoopCustomMap Map;
		if (TryDescribe(*Definition, Map))
		{
			Maps.Add(Map);
		}
	}
}

USkirmishMapDefinition* WorldBuilderShippedMaps::FindById(const FGuid& Id)
{
	for (USkirmishMapDefinition* const Definition : USkirmishLauncher::GetShippedMaps())
	{
		if (GetId(*Definition) == Id)
		{
			return Definition;
		}
	}
	return nullptr;
}

USkirmishMapDefinition* WorldBuilderShippedMaps::Find(const FRTSCoopCustomMap& Map)
{
	USkirmishMapDefinition* const Definition = Map.GetIsShipped() ? FindById(Map.Id) : nullptr;
	FRTSCoopCustomMap Own;
	const bool bIsSame = Definition && TryDescribe(*Definition, Own) && Own.Level == Map.Level && Own.Digest == Map.Digest
		&& Own.StartCount == Map.StartCount && Own.bIsSkirmish == Map.bIsSkirmish;
	return bIsSame ? Definition : nullptr;
}

TSharedRef<FWorldBuilderDocument> WorldBuilderShippedMaps::MakeDocument(const USkirmishMapDefinition& Map)
{
	const TSharedRef<FWorldBuilderDocument> Document = MakeShared<FWorldBuilderDocument>();
	Document->Header.Id = GetId(Map);
	Document->Header.Name = Map.DisplayName.ToString();
	Document->Header.Type = EWorldBuilderMapType::Skirmish;
	Document->Header.bIsPlayable = true;
	for (int32 Index = 0; Index < Map.GetMaxPlayers(); ++Index)
	{
		FWorldBuilderStart& Start = Document->Header.Starts.AddDefaulted_GetRef();
		Start.Position = FVector2D(Map.StartPositions[Index].Location);
		Start.Yaw = Map.StartPositions[Index].Yaw;
	}
	return Document;
}
