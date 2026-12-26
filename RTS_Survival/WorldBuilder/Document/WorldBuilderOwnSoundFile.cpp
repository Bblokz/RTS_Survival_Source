// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderOwnSoundFile.h"

#include "Misc/SecureHash.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderTextCut.h"

namespace WorldBuilderOwnSoundFilePrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr uint8 LayoutVersion = 1;
	constexpr int32 IdLength = UE_ARRAY_COUNT(TEXT("own:")) - 1 + FSHAHash::GetStringLen();
	constexpr int32 MaxUtf8BytesPerSign = 4;
	constexpr int32 MinSampleCount = static_cast<int32>(MinSeconds * SampleRate);
	constexpr int32 MaxSampleCount = static_cast<int32>(MaxSeconds * SampleRate);
	constexpr int32 MaxLeadInPackets = 3;
	constexpr int32 ExtraPackets = 2;
	constexpr int32 MinSoundBytes = 5 * sizeof(int32) + IdLength + sizeof(uint8) + sizeof(float) + 3 * sizeof(int32) + PeakCount;

	bool ReadCount(FArchive& Archive, int32& Count, const int32 Limit, const int64 BytesPerItem)
	{
		Archive << Count;
		if (Archive.IsError() || Count < 0 || Count > Limit || Count * BytesPerItem > Archive.TotalSize() - Archive.Tell())
		{
			Archive.SetError();
			return false;
		}
		return true;
	}

	void WriteText(FArchive& Archive, const FString& Text)
	{
		const auto Utf8 = StringCast<UTF8CHAR>(*Text, Text.Len());
		int32 Count = Utf8.Length();
		Archive << Count;
		Archive.Serialize(const_cast<UTF8CHAR*>(Utf8.Get()), Count);
	}

	FString ReadText(FArchive& Archive, const int32 MaxBytes)
	{
		int32 Count = 0;
		if (not ReadCount(Archive, Count, MaxBytes, sizeof(uint8)) || Count == 0)
		{
			return FString();
		}
		TArray<uint8> Bytes;
		Bytes.SetNumUninitialized(Count);
		Archive.Serialize(Bytes.GetData(), Count);
		return WorldBuilderTextCut::MakeFromFile(Bytes);
	}

	void WriteBytes(FArchive& Archive, const TArray<uint8>& Bytes)
	{
		int32 Count = Bytes.Num();
		Archive << Count;
		// The writer can read straight from the bytes that undo shares.
		Archive.Serialize(const_cast<uint8*>(Bytes.GetData()), Count);
	}

	bool ReadBytes(FArchive& Archive, TArray<uint8>& Bytes, const int32 Expected)
	{
		int32 Count = 0;
		if (not ReadCount(Archive, Count, Expected, sizeof(uint8)) || Count != Expected)
		{
			Archive.SetError();
			return false;
		}
		Bytes.SetNumUninitialized(Count);
		Archive.Serialize(Bytes.GetData(), Count);
		return not Archive.IsError();
	}

	void WriteSound(FArchive& Archive, const FWorldBuilderOwnSound& Sound, const FWorldBuilderSoundData& Data)
	{
		WriteText(Archive, Sound.Id);
		WriteText(Archive, Sound.Name);
		uint8 Track = static_cast<uint8>(Sound.Track);
		float Volume = Sound.Volume;
		int32 Channels = Data.Channels;
		int32 SampleCount = Data.SampleCount;
		int32 LeadIn = Data.LeadIn;
		int32 SizeCount = Data.PacketSizes.Num();
		Archive << Track << Volume << Channels << SampleCount << LeadIn << SizeCount;
		for (uint16 Size : Data.PacketSizes)
		{
			Archive << Size;
		}
		WriteBytes(Archive, Data.Packets);
		WriteBytes(Archive, Data.Peaks);
	}

	bool ReadPacketSizes(FArchive& Archive, FWorldBuilderSoundData& Data, const int64 BytesLeft, int32& OutPacketBytes)
	{
		const int32 Needed = FMath::DivideAndRoundUp(Data.SampleCount + Data.LeadIn, PacketSamples);
		int32 SizeCount = 0;
		if (not ReadCount(Archive, SizeCount, Needed + ExtraPackets, sizeof(uint16)) || SizeCount < Needed
			|| SizeCount * static_cast<int64>(sizeof(uint16)) + PeakCount > BytesLeft)
		{
			return false;
		}
		Data.PacketSizes.SetNumUninitialized(SizeCount);
		for (uint16& Size : Data.PacketSizes)
		{
			Archive << Size;
			if (Size == 0 || Size > MaxPacketBytes)
			{
				return false;
			}
			OutPacketBytes += Size;
		}
		return OutPacketBytes + SizeCount * static_cast<int64>(sizeof(uint16)) + PeakCount <= BytesLeft;
	}

	bool ReadSound(FArchive& Archive, FWorldBuilderOwnSound& Sound, const TSet<FString>& Ids, const int64 BytesLeft)
	{
		Sound.Id = ReadText(Archive, IdLength);
		Sound.Name = ReadText(Archive, MaxNameLength * MaxUtf8BytesPerSign);
		if (not WorldBuilderOwnSounds::GetIsOwnId(Sound.Id) || Ids.Contains(Sound.Id) || Sound.Name.Len() > MaxNameLength)
		{
			return false;
		}
		uint8 Track = 0;
		const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Data = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>();
		Archive << Track << Sound.Volume << Data->Channels << Data->SampleCount << Data->LeadIn;
		if (Data->Channels < 1 || Data->Channels > MaxChannels || Data->SampleCount < MinSampleCount
			|| Data->SampleCount > MaxSampleCount || Data->LeadIn < 0 || Data->LeadIn > MaxLeadInPackets * PacketSamples)
		{
			return false;
		}
		int32 PacketBytes = 0;
		if (not ReadPacketSizes(Archive, *Data, BytesLeft, PacketBytes) || not ReadBytes(Archive, Data->Packets, PacketBytes)
			|| not ReadBytes(Archive, Data->Peaks, PeakCount) || not Data->GetIsGood()
			|| not Sound.Id.Equals(WorldBuilderOwnSounds::MakeId(*Data), ESearchCase::CaseSensitive))
		{
			return false;
		}
		Sound.Track = static_cast<EWorldBuilderFilmTrack>(Track);
		WorldBuilderOwnSounds::KeepInLimits(Sound);
		Sound.Data = Data;
		return true;
	}

	void WriteSounds(FArchive& Archive, const TArray<FWorldBuilderOwnSound>& Sounds)
	{
		int32 Count = Sounds.Num();
		if (Count <= 0 || Count > MaxSounds || WorldBuilderOwnSounds::CountBytes(Sounds) > MaxMapBytes)
		{
			Archive.SetError();
			return;
		}
		Archive << Count;
		TSet<FString> Ids;
		for (FWorldBuilderOwnSound Sound : Sounds)
		{
			if (not Sound.Data || not Sound.Data->GetIsGood() || Ids.Contains(Sound.Id)
				|| not Sound.Id.Equals(WorldBuilderOwnSounds::MakeId(*Sound.Data), ESearchCase::CaseSensitive))
			{
				Archive.SetError();
				return;
			}
			Ids.Add(Sound.Id);
			WorldBuilderOwnSounds::KeepInLimits(Sound);
			WriteSound(Archive, Sound, *Sound.Data);
		}
	}

	void ReadSounds(FArchive& Archive, TArray<FWorldBuilderOwnSound>& Sounds)
	{
		int32 Count = 0;
		if (not ReadCount(Archive, Count, MaxSounds, MinSoundBytes) || Count == 0)
		{
			Archive.SetError();
			return;
		}
		TArray<FWorldBuilderOwnSound> Loaded;
		Loaded.Reserve(Count);
		TSet<FString> Ids;
		int64 BytesLeft = MaxMapBytes;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FWorldBuilderOwnSound& Sound = Loaded.AddDefaulted_GetRef();
			if (not ReadSound(Archive, Sound, Ids, BytesLeft))
			{
				Archive.SetError();
				return;
			}
			Ids.Add(Sound.Id);
			BytesLeft -= Sound.Data->GetBytes();
		}
		if (Archive.Tell() != Archive.TotalSize())
		{
			Archive.SetError();
			return;
		}
		Sounds = MoveTemp(Loaded);
	}
}

void WorldBuilderOwnSoundFile::Serialize(FArchive& Archive, FWorldBuilderMission& Mission)
{
	using namespace WorldBuilderOwnSoundFilePrivate;
	uint8 Layout = LayoutVersion;
	Archive << Layout;
	if (Archive.IsError() || Layout != LayoutVersion)
	{
		Archive.SetError();
		return;
	}
	if (Archive.IsSaving())
	{
		WriteSounds(Archive, Mission.OwnSounds);
		return;
	}
	ReadSounds(Archive, Mission.OwnSounds);
}
