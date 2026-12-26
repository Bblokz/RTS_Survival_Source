// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderFilmClip.h"

struct FWorldBuilderMission;

namespace WorldBuilderOwnSoundLimits
{
	inline constexpr int32 SampleRate = 48000;
	// 20 ms, the length of every packet.
	inline constexpr int32 PacketSamples = 960;
	inline constexpr int32 MaxChannels = 2;
	// Opus never makes a larger packet.
	inline constexpr int32 MaxPacketBytes = 1275;
	inline constexpr int32 MaxSounds = 100;
	// Of all sounds of a map together; the file of a map has to stay easy to share.
	inline constexpr int64 MaxMapBytes = 24ll * 1024 * 1024;
	inline constexpr float MinSeconds = 0.1f;
	inline constexpr float MaxSeconds = WorldBuilderFilmLimits::MaxClipSeconds;
	inline constexpr int32 MaxNameLength = 60;
	// As many as UWorldBuilderSoundList::PeakCount.
	inline constexpr int32 PeakCount = 200;
}

/** An imported sound as the map file keeps it: Opus packets of 20 ms at 48 kHz. Never changes once it is made, so that copies of a map share it. */
struct FWorldBuilderSoundData
{
	int32 Channels = 1;
	// Of each channel, without LeadIn.
	int32 SampleCount = 0;
	// What the codec puts before the sound; playing skips it.
	int32 LeadIn = 0;
	TArray<uint16> PacketSizes;
	// All packets behind each other.
	TArray<uint8> Packets;
	// As FWorldBuilderSound::Peaks.
	TArray<uint8> Peaks;

	float GetSeconds() const { return static_cast<float>(SampleCount) / WorldBuilderOwnSoundLimits::SampleRate; }
	/** @return How much of the map file it takes. */
	int64 GetBytes() const;
	/** @return Whether the numbers fit each other and the limits. Every sound from a file has to pass this before it is played. */
	bool GetIsGood() const;
};

using FWorldBuilderSoundDataPtr = TSharedPtr<const FWorldBuilderSoundData, ESPMode::ThreadSafe>;

/** A sound that the player imported. It belongs to the map, and only films use it. */
struct FWorldBuilderOwnSound
{
	// FWorldBuilderFilmClip::SoundId of its pieces. Made from the content, so the same sound has the same id in every map.
	FString Id;
	FString Name;
	// Voice, Music or Sound: the row that it goes on, and the volume slider of the game that it listens to.
	EWorldBuilderFilmTrack Track = EWorldBuilderFilmTrack::Sound;
	// Of every piece with this sound, on top of the volume of the piece.
	float Volume = 1.f;
	FWorldBuilderSoundDataPtr Data;

	float GetSeconds() const { return Data.IsValid() ? Data->GetSeconds() : 0.f; }

	/** Names with other capitals are other names. The id stands for the content. */
	bool operator==(const FWorldBuilderOwnSound& Other) const;
};

namespace WorldBuilderOwnSounds
{
	/** @return Such as "own:" and 40 digits; never the id of a sound of the game. */
	FString MakeId(const FWorldBuilderSoundData& Data);
	bool GetIsOwnId(const FString& Id);
	const FWorldBuilderOwnSound* Find(const TArray<FWorldBuilderOwnSound>& Sounds, const FString& Id);
	int64 CountBytes(const TArray<FWorldBuilderOwnSound>& Sounds);
	/** @return How many pieces of all films use it. */
	int32 CountUses(const FWorldBuilderMission& Mission, const FString& Id);
	/** One line, not too long and never empty; brings the volume within its limits, and a track without sounds becomes Sound. */
	void KeepInLimits(FWorldBuilderOwnSound& Sound);
	/** @return The wanted name, with a number behind it when another sound of the map has it. */
	FString MakeName(const TArray<FWorldBuilderOwnSound>& Sounds, const FString& Wanted);
}
