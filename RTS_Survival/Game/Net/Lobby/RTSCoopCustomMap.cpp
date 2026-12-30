// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSCoopCustomMap.h"

#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"

namespace RTSCoopCustomMapPrivate
{
	constexpr int32 DigestLetters = 64;
	constexpr int32 MaxNameLetters = 40;
	constexpr uint8 MinStarts = 2;
	constexpr uint8 MaxStarts = 4;
	// The order is part of the protocol: only add at the end.
	const TCHAR* const Levels[] = {
		TEXT("/Game/RTS_Survival/WorldBuilder/Maps/WB_Template_Desert"),
		TEXT("/Game/RTS_Survival/WorldBuilder/Maps/WB_Template_Highlands"),
		TEXT("/Game/RTS_Survival/WorldBuilder/Maps/WB_Template_RuinedCity"),
		TEXT("/Game/RTS_Survival/WorldBuilder/Maps/WB_Template_Winter"),
		TEXT("/Game/RTS_Survival/WorldBuilder/Maps/WB_Template_Marshland"),
		TEXT("/Game/RTS_Survival/Maps/Skirmish/SK_Domruine"),
		TEXT("/Game/RTS_Survival/Maps/Skirmish/SK_Kursk"),
		TEXT("/Game/RTS_Survival/Maps/Skirmish/SK_Wrack")
	};
	const TCHAR* const ShippedFolder = TEXT("/Game/RTS_Survival/Maps/Skirmish/");

	/** Refuses long texts before any memory is reserved for them. */
	void TransferText(FArchive& Archive, FString& Text, const int32 MaxLetters)
	{
		uint8 Count = static_cast<uint8>(FMath::Min(Text.Len(), MaxLetters));
		Archive << Count;
		if (Count > MaxLetters || Archive.IsError())
		{
			Archive.SetError();
			return;
		}
		FString Result;
		for (uint8 Index = 0; Index < Count; ++Index)
		{
			uint16 Letter = Archive.IsSaving() ? static_cast<uint16>(Text[Index]) : 0;
			Archive << Letter;
			Result.AppendChar(static_cast<TCHAR>(Letter));
		}
		Text = Result;
	}

	bool GetIsDigest(const FString& Text)
	{
		if (Text.Len() != DigestLetters)
		{
			return false;
		}
		for (const TCHAR Letter : Text)
		{
			if (not FChar::IsHexDigit(Letter))
			{
				return false;
			}
		}
		return true;
	}
}

bool FRTSCoopCustomMap::Legal() const
{
	using namespace RTSCoopCustomMapPrivate;
	return Id.IsValid() && Level < UE_ARRAY_COUNT(Levels) && GetIsDigest(Digest) && Name.Len() <= MaxNameLetters
		&& StartCount >= MinStarts && StartCount <= MaxStarts;
}

bool FRTSCoopCustomMap::operator==(const FRTSCoopCustomMap& Other) const
{
	return Id == Other.Id && Level == Other.Level && Digest == Other.Digest && Name == Other.Name
		&& StartCount == Other.StartCount && bIsSkirmish == Other.bIsSkirmish;
}

FString FRTSCoopCustomMap::Package() const
{
	using namespace RTSCoopCustomMapPrivate;
	return Level < UE_ARRAY_COUNT(Levels) ? Levels[Level] : TEXT("");
}

bool FRTSCoopCustomMap::GetIsInstalled() const
{
	const FRTSCoopCustomMapSource& Source = FRTSCoopCustomMapSource::Get();
	return Source.GetIsInstalled && Source.GetIsInstalled(*this);
}

bool FRTSCoopCustomMap::GetIsShipped() const
{
	return Package().StartsWith(RTSCoopCustomMapPrivate::ShippedFolder);
}

void FRTSCoopCustomMap::Put(FRTSStartWire& Wire) const
{
	Wire.PutText(Id.ToString());
	Wire.PutText(Digest);
	Wire.Put(StartCount, 1);
	Wire.Put(bIsSkirmish, 1);
}

void FRTSCoopCustomMap::Transfer(FArchive& Archive)
{
	using namespace RTSCoopCustomMapPrivate;
	uint8 Kind = bIsSkirmish ? 1 : 0;
	Archive << Id << Level << StartCount << Kind;
	bIsSkirmish = Kind != 0;
	TransferText(Archive, Digest, DigestLetters);
	TransferText(Archive, Name, MaxNameLetters);
}

int32 FRTSCoopCustomMap::FindLevel(const FString& Package)
{
	using namespace RTSCoopCustomMapPrivate;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Levels); ++Index)
	{
		if (Package == Levels[Index])
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

FRTSCoopCustomMapSource& FRTSCoopCustomMapSource::Get()
{
	static FRTSCoopCustomMapSource Source;
	return Source;
}

TArray<FRTSCoopCustomMap> FRTSCoopCustomMapSource::GetMaps()
{
	return Get().List ? Get().List() : TArray<FRTSCoopCustomMap>();
}
