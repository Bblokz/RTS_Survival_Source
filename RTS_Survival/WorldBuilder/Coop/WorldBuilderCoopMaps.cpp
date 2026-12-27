// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCoopMaps.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopCustomMap.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPreview.h"
#include "WorldBuilderCoopDirector.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCoopMaps"

namespace WorldBuilderCoopMapsPrivate
{
	struct FKnownDigest
	{
		FDateTime ChangedAt;
		// A copied file can keep the time of the old one.
		int64 Size = INDEX_NONE;
		FString Digest;
	};

	/** The lobby asks on every redraw, so a file is only read again after it changed. */
	FString GetDigest(const FString& FilePath)
	{
		static TMap<FString, FKnownDigest> KnownDigests;
		const FDateTime ChangedAt = IFileManager::Get().GetTimeStamp(*FilePath);
		const int64 Size = IFileManager::Get().FileSize(*FilePath);
		FKnownDigest& Known = KnownDigests.FindOrAdd(FilePath);
		if (Known.Digest.IsEmpty() || Known.ChangedAt != ChangedAt || Known.Size != Size)
		{
			TArray<uint8> Bytes;
			const bool bIsRead = FFileHelper::LoadFileToArray(Bytes, *FilePath);
			Known = {ChangedAt, Size, bIsRead ? FRTSStartWire::Hash(Bytes) : FString()};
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

	/** @return The number that both PCs have for the level under the map; INDEX_NONE for a landscape without one. */
	int32 FindLevel(const FWorldBuilderMapHeader& Header)
	{
		const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
		const FWorldBuilderLandscapeTheme* const Landscape = IsValid(Catalog) ? Catalog->FindLandscape(Header.LandscapeId) : nullptr;
		return Landscape ? FRTSCoopCustomMap::FindLevel(Landscape->TemplateMap.ToSoftObjectPath().GetLongPackageName()) : INDEX_NONE;
	}

	TArray<FRTSCoopCustomMap> List()
	{
		TArray<FRTSCoopCustomMap> Maps;
		for (const FWorldBuilderMapFile& File : WorldBuilderMapLibrary::ListMaps())
		{
			const int32 Level = FindLevel(File.Header);
			if (Level == INDEX_NONE || not File.bIsWhole || not GetIsPlayableForTwo(File.Header))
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

	/** @return The file that is exactly what the other PC chose, also when a newer one of the same map is beside it. */
	TOptional<FWorldBuilderMapFile> FindFile(const FRTSCoopCustomMap& Map)
	{
		for (const FWorldBuilderMapFile& File : WorldBuilderMapLibrary::ListFiles())
		{
			if (File.Header.Id == Map.Id && File.bIsWhole && GetIsPlayableForTwo(File.Header) && GetIsSameKind(File.Header, Map)
				&& FindLevel(File.Header) == Map.Level && GetDigest(File.FilePath) == Map.Digest)
			{
				return File;
			}
		}
		return {};
	}

	UTexture2D* MakePicture(const FRTSCoopCustomMap& Map)
	{
		const TOptional<FWorldBuilderMapFile> File = FindFile(Map);
		return File.IsSet() && not File->Header.PreviewPng.IsEmpty() ? WorldBuilderPreview::MakeTexture(File->Header.PreviewPng) : nullptr;
	}

	TArray<FVector2D> ListStarts(const FRTSCoopCustomMap& Map)
	{
		constexpr double Middle = 0.5;
		TArray<FVector2D> Places;
		const TOptional<FWorldBuilderMapFile> File = FindFile(Map);
		if (not File.IsSet())
		{
			return Places;
		}
		const double Side = File->Header.GetHalfExtentCm() * 2.0;
		for (const FWorldBuilderStart& Start : File->Header.Starts)
		{
			// North, the X axis, is up on the picture.
			Places.Add(FVector2D(Middle + Start.Position.Y / Side, Middle - Start.Position.X / Side));
		}
		return Places;
	}
}

void WorldBuilderCoopMaps::Register()
{
	using namespace WorldBuilderCoopMapsPrivate;
	FRTSCoopCustomMapSource& Source = FRTSCoopCustomMapSource::Get();
	Source.List = &List;
	Source.GetIsInstalled = [](const FRTSCoopCustomMap& Map)
	{
		return FindFile(Map).IsSet();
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
	const TOptional<FWorldBuilderMapFile> File = WorldBuilderCoopMapsPrivate::FindFile(Map);
	if (not File.IsSet())
	{
		OutError = LOCTEXT("Missing", "The map file is missing or was changed after it was chosen.");
		return nullptr;
	}
	return WorldBuilderMapLibrary::Load(File->FilePath, OutError);
}

#undef LOCTEXT_NAMESPACE
