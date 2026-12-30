// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCoopMaps.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopCustomMap.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPreview.h"
#include "WorldBuilderCoopDirector.h"
#include "WorldBuilderShippedMaps.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCoopMaps"

namespace WorldBuilderCoopMapsPrivate
{
	struct FKnownDigest
	{
		FDateTime ChangedAt;
		FString Digest;
	};

	/** The lobby asks on every redraw, so a file is only read again after it changed. */
	FString GetDigest(const FString& FilePath)
	{
		static TMap<FString, FKnownDigest> KnownDigests;
		const FDateTime ChangedAt = IFileManager::Get().GetTimeStamp(*FilePath);
		FKnownDigest& Known = KnownDigests.FindOrAdd(FilePath);
		if (Known.Digest.IsEmpty() || Known.ChangedAt != ChangedAt)
		{
			TArray<uint8> Bytes;
			const bool bIsRead = FFileHelper::LoadFileToArray(Bytes, *FilePath);
			Known = {ChangedAt, bIsRead ? FRTSStartWire::Hash(Bytes) : FString()};
		}
		return Known.Digest;
	}

	bool GetIsPlayableForTwo(const FWorldBuilderMapHeader& Header)
	{
		const bool bIsKindForTwo = Header.Type == EWorldBuilderMapType::Coop || Header.Type == EWorldBuilderMapType::Skirmish;
		return bIsKindForTwo && Header.bIsPlayable && Header.Starts.Num() >= Header.GetMinStarts();
	}

	/** The other PC says what kind of map it chose; the file must agree. */
	bool GetIsSameKind(const FWorldBuilderMapHeader& Header, const FRTSCoopCustomMap& Map)
	{
		return Map.bIsSkirmish == (Header.Type == EWorldBuilderMapType::Skirmish) && Map.StartCount == Header.Starts.Num();
	}

	TArray<FRTSCoopCustomMap> List()
	{
		TArray<FRTSCoopCustomMap> Maps;
		WorldBuilderShippedMaps::Append(Maps);
		const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
		for (const FWorldBuilderMapFile& File : WorldBuilderMapLibrary::ListMaps())
		{
			const FWorldBuilderLandscapeTheme* const Landscape =
				IsValid(Catalog) ? Catalog->FindLandscape(File.Header.LandscapeId) : nullptr;
			const int32 Level = Landscape
				                    ? FRTSCoopCustomMap::FindLevel(Landscape->TemplateMap.ToSoftObjectPath().GetLongPackageName())
				                    : INDEX_NONE;
			if (Level == INDEX_NONE || not GetIsPlayableForTwo(File.Header))
			{
				continue;
			}
			FRTSCoopCustomMap& Map = Maps.AddDefaulted_GetRef();
			Map.Id = File.Header.Id;
			Map.Level = static_cast<uint8>(Level);
			Map.Digest = GetDigest(File.FilePath);
			Map.Name = File.Header.Name;
			Map.StartCount = static_cast<uint8>(File.Header.Starts.Num());
			Map.bIsSkirmish = File.Header.Type == EWorldBuilderMapType::Skirmish;
		}
		return Maps;
	}

	UTexture2D* MakePicture(const FRTSCoopCustomMap& Map)
	{
		if (const USkirmishMapDefinition* const Shipped = WorldBuilderShippedMaps::Find(Map))
		{
			return Shipped->PreviewImage.LoadSynchronous();
		}
		for (const FWorldBuilderMapFile& File : WorldBuilderMapLibrary::ListMaps())
		{
			if (File.Header.Id == Map.Id && not File.Header.PreviewPng.IsEmpty())
			{
				return WorldBuilderPreview::MakeTexture(File.Header.PreviewPng);
			}
		}
		return nullptr;
	}

	TArray<FVector2D> ListStarts(const FRTSCoopCustomMap& Map)
	{
		constexpr double Middle = 0.5;
		TArray<FVector2D> Places;
		if (const USkirmishMapDefinition* const Shipped = WorldBuilderShippedMaps::Find(Map))
		{
			for (int32 Index = 0; Index < Shipped->GetMaxPlayers(); ++Index)
			{
				Places.Add(Shipped->WorldToPreviewUV(Shipped->StartPositions[Index].Location));
			}
			return Places;
		}
		for (const FWorldBuilderMapFile& File : WorldBuilderMapLibrary::ListMaps())
		{
			if (File.Header.Id != Map.Id)
			{
				continue;
			}
			const double Side = File.Header.GetHalfExtentCm() * 2.0;
			for (const FWorldBuilderStart& Start : File.Header.Starts)
			{
				// North, the X axis, is up on the picture.
				Places.Add(FVector2D(Middle + Start.Position.Y / Side, Middle - Start.Position.X / Side));
			}
			break;
		}
		return Places;
	}

	FString FindFile(const FRTSCoopCustomMap& Map)
	{
		for (const FWorldBuilderMapFile& File : WorldBuilderMapLibrary::ListMaps())
		{
			if (File.Header.Id == Map.Id && GetIsPlayableForTwo(File.Header) && GetIsSameKind(File.Header, Map)
				&& GetDigest(File.FilePath) == Map.Digest)
			{
				return File.FilePath;
			}
		}
		return FString();
	}
}

void WorldBuilderCoopMaps::Register()
{
	using namespace WorldBuilderCoopMapsPrivate;
	FRTSCoopCustomMapSource& Source = FRTSCoopCustomMapSource::Get();
	Source.List = &List;
	Source.GetIsInstalled = [](const FRTSCoopCustomMap& Map)
	{
		return Map.GetIsShipped() ? WorldBuilderShippedMaps::Find(Map) != nullptr : not FindFile(Map).IsEmpty();
	};
	Source.MakePicture = &MakePicture;
	Source.ListStarts = &ListStarts;
	Source.ListClasses = [](const FRTSCoopCustomMap& Map)
	{
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Document = Load(Map, Error);
		return Document.IsValid() ? UWorldBuilderCoopDirector::ListClasses(*Document) : TArray<FString>();
	};
}

TSharedPtr<FWorldBuilderDocument> WorldBuilderCoopMaps::Load(const FRTSCoopCustomMap& Map, FText& OutError)
{
	if (const USkirmishMapDefinition* const Shipped = WorldBuilderShippedMaps::Find(Map))
	{
		return WorldBuilderShippedMaps::MakeDocument(*Shipped);
	}
	const FString FilePath = WorldBuilderCoopMapsPrivate::FindFile(Map);
	if (FilePath.IsEmpty())
	{
		OutError = LOCTEXT("Missing", "The map file is missing or was changed after it was chosen.");
		return nullptr;
	}
	return WorldBuilderMapLibrary::Load(FilePath, OutError);
}

#undef LOCTEXT_NAMESPACE
