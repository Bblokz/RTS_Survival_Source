// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderOwnSound.h"

#include "Algo/AnyOf.h"
#include "Misc/SecureHash.h"
#include "WorldBuilderMission.h"
#include "WorldBuilderTextCut.h"

#define LOCTEXT_NAMESPACE "WorldBuilderOwnSound"

namespace WorldBuilderOwnSoundPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr TCHAR IdPrefix[] = TEXT("own:");
	constexpr int32 PrefixLength = UE_ARRAY_COUNT(IdPrefix) - 1;
	constexpr int32 MinSampleCount = static_cast<int32>(MinSeconds * SampleRate);
	constexpr int32 MaxSampleCount = static_cast<int32>(MaxSeconds * SampleRate);
	constexpr int32 MaxLeadIn = 3 * PacketSamples;
	constexpr int32 ExtraPackets = 2;
	constexpr int32 FirstSuffix = 2;
	constexpr int32 MaxSuffixDigits = 6;

	void TidyName(FString& Name)
	{
		WorldBuilderTextCut::MakeOneLine(Name);
		WorldBuilderTextCut::Shorten(Name, MaxNameLength);
		Name.TrimEndInline();
		if (Name.IsEmpty())
		{
			Name = WorldBuilderTextCut::Left(LOCTEXT("Unnamed", "Sound").ToString(), MaxNameLength);
		}
	}

	bool GetIsDigit(const TCHAR Sign)
	{
		return Sign >= TEXT('0') && Sign <= TEXT('9');
	}
}

int64 FWorldBuilderSoundData::GetBytes() const
{
	return PacketSizes.Num() * static_cast<int64>(sizeof(uint16)) + Packets.Num() + Peaks.Num();
}

bool FWorldBuilderSoundData::GetIsGood() const
{
	using namespace WorldBuilderOwnSoundPrivate;
	if (Channels < 1 || Channels > MaxChannels || SampleCount < MinSampleCount || SampleCount > MaxSampleCount
		|| LeadIn < 0 || LeadIn > MaxLeadIn || Peaks.Num() != PeakCount)
	{
		return false;
	}
	const int32 Needed = FMath::DivideAndRoundUp(SampleCount + LeadIn, PacketSamples);
	if (PacketSizes.Num() < Needed || PacketSizes.Num() > Needed + ExtraPackets)
	{
		return false;
	}
	int64 Bytes = 0;
	for (const uint16 Size : PacketSizes)
	{
		if (Size == 0 || Size > MaxPacketBytes)
		{
			return false;
		}
		Bytes += Size;
	}
	return Bytes == Packets.Num();
}

bool FWorldBuilderOwnSound::operator==(const FWorldBuilderOwnSound& Other) const
{
	return Id.Equals(Other.Id, ESearchCase::CaseSensitive) && Name.Equals(Other.Name, ESearchCase::CaseSensitive)
		&& Track == Other.Track && Volume == Other.Volume;
}

FString WorldBuilderOwnSounds::MakeId(const FWorldBuilderSoundData& Data)
{
	using namespace WorldBuilderOwnSoundPrivate;
	// Use fixed-width little-endian fields so the same packets keep their id.
	const uint32 Fields[] =
	{
		INTEL_ORDER32(static_cast<uint32>(Data.Channels)),
		INTEL_ORDER32(static_cast<uint32>(Data.SampleCount)),
		INTEL_ORDER32(static_cast<uint32>(Data.LeadIn)),
		INTEL_ORDER32(static_cast<uint32>(Data.PacketSizes.Num()))
	};
	FSHA1 Hash;
	Hash.Update(reinterpret_cast<const uint8*>(Fields), sizeof(Fields));
	for (const uint16 Size : Data.PacketSizes)
	{
		const uint16 LittleEndianSize = INTEL_ORDER16(Size);
		Hash.Update(reinterpret_cast<const uint8*>(&LittleEndianSize), sizeof(LittleEndianSize));
	}
	if (not Data.Packets.IsEmpty())
	{
		Hash.Update(Data.Packets.GetData(), Data.Packets.Num());
	}
	const FSHAHash Digest = Hash.Finalize();
	return FString(IdPrefix) + BytesToHexLower(Digest.Hash, FSHA1::DigestSize);
}

bool WorldBuilderOwnSounds::GetIsOwnId(const FString& Id)
{
	using namespace WorldBuilderOwnSoundPrivate;
	if (Id.Len() != PrefixLength + FSHAHash::GetStringLen() || not Id.StartsWith(IdPrefix, ESearchCase::CaseSensitive))
	{
		return false;
	}
	for (int32 Index = PrefixLength; Index < Id.Len(); ++Index)
	{
		const TCHAR Sign = Id[Index];
		if (not GetIsDigit(Sign) && (Sign < TEXT('a') || Sign > TEXT('f')))
		{
			return false;
		}
	}
	return true;
}

const FWorldBuilderOwnSound* WorldBuilderOwnSounds::Find(const TArray<FWorldBuilderOwnSound>& Sounds, const FString& Id)
{
	return Sounds.FindByPredicate([&Id](const FWorldBuilderOwnSound& Sound)
	{
		return Sound.Id.Equals(Id, ESearchCase::CaseSensitive);
	});
}

int64 WorldBuilderOwnSounds::CountBytes(const TArray<FWorldBuilderOwnSound>& Sounds)
{
	int64 Bytes = 0;
	for (const FWorldBuilderOwnSound& Sound : Sounds)
	{
		Bytes += Sound.Data ? Sound.Data->GetBytes() : 0;
	}
	return Bytes;
}

int32 WorldBuilderOwnSounds::CountUses(const FWorldBuilderMission& Mission, const FString& Id)
{
	if (Id.IsEmpty())
	{
		return 0;
	}
	int32 Uses = 0;
	for (const FWorldBuilderFilmClip& Clip : Mission.FilmClips)
	{
		Uses += Clip.SoundId.Equals(Id, ESearchCase::CaseSensitive);
	}
	return Uses;
}

void WorldBuilderOwnSounds::KeepInLimits(FWorldBuilderOwnSound& Sound)
{
	WorldBuilderOwnSoundPrivate::TidyName(Sound.Name);
	Sound.Volume = FMath::IsFinite(Sound.Volume) ? FMath::Clamp(Sound.Volume, 0.f, WorldBuilderFilmLimits::MaxVolume) : 1.f;
	if (Sound.Track != EWorldBuilderFilmTrack::Voice && Sound.Track != EWorldBuilderFilmTrack::Music && Sound.Track != EWorldBuilderFilmTrack::Sound)
	{
		Sound.Track = EWorldBuilderFilmTrack::Sound;
	}
}

FString WorldBuilderOwnSounds::MakeName(const TArray<FWorldBuilderOwnSound>& Sounds, const FString& Wanted)
{
	using namespace WorldBuilderOwnSoundPrivate;
	FString Name = Wanted;
	TidyName(Name);
	const auto GetIsTaken = [&Sounds](const FString& Candidate)
	{
		return Sounds.ContainsByPredicate([&Candidate](const FWorldBuilderOwnSound& Sound)
		{
			return Sound.Name.Equals(Candidate, ESearchCase::IgnoreCase);
		});
	};
	if (not GetIsTaken(Name))
	{
		return Name;
	}
	FString Base = Name;
	int32 First = FirstSuffix;
	int32 LastSpace = INDEX_NONE;
	const FString End = Name.FindLastChar(TEXT(' '), LastSpace) ? Name.Mid(LastSpace + 1) : FString();
	if (not End.IsEmpty() && End.Len() <= MaxSuffixDigits && not Algo::AnyOf(End, [](const TCHAR Sign) { return not GetIsDigit(Sign); }))
	{
		Base = Name.Left(LastSpace);
		First = FCString::Atoi(*End) + 1;
	}
	for (int32 Number = First; Number <= First + Sounds.Num(); ++Number)
	{
		const FString Tail = FString::Printf(TEXT(" %d"), Number);
		const FString Candidate = WorldBuilderTextCut::Left(Base, MaxNameLength - Tail.Len()).TrimEnd() + Tail;
		if (not GetIsTaken(Candidate))
		{
			return Candidate;
		}
	}
	return Name;
}

#undef LOCTEXT_NAMESPACE
