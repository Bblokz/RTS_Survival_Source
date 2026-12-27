// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnSound.h"

struct FWorldBuilderSamples;
struct OpusDecoder;

namespace WorldBuilderSoundCodec
{
	/**
	 * @brief Packs a sound for the map file, with its peaks. Takes a second or two for a long piece of music: any thread but the game thread.
	 * @param Track Voices need fewer bytes than music, and become one channel.
	 * @return Null for a sound that is empty or too long, or when packing fails.
	 */
	FWorldBuilderSoundDataPtr Pack(const FWorldBuilderSamples& Samples, EWorldBuilderFilmTrack Track);
	/** @return The one channel that Pack makes of a stereo voice. */
	FWorldBuilderSamples MixToMono(const FWorldBuilderSamples& Stereo);
	/** @return About how many bytes Pack would make of a sound of this length, for the screen. */
	int64 GuessBytes(float Seconds, int32 Channels, EWorldBuilderFilmTrack Track);
}

/** Unpacks a sound piece by piece while it plays. One thread at a time; a damaged packet becomes silence. */
class FWorldBuilderSoundDecoder
{
public:
	/** @param Data Has to be good: FWorldBuilderSoundData::GetIsGood. */
	explicit FWorldBuilderSoundDecoder(const FWorldBuilderSoundDataPtr& Data);
	~FWorldBuilderSoundDecoder();
	UE_NONCOPYABLE(FWorldBuilderSoundDecoder)

	int32 GetChannels() const;
	/** @param Frame Of the sound, without the lead-in. */
	void SeekTo(int32 Frame);
	/** @return How many frames there were, less than asked for at the end of the sound. The channels take turns. */
	int32 Read(int16* Out, int32 Frames);

private:
	/** Unpacks the next packet into M_Buffer. @return False behind the last one. */
	bool ReadPacket();

	FWorldBuilderSoundDataPtr M_Data;
	OpusDecoder* M_Decoder = nullptr;
	int32 M_NextPacket = 0;
	// Where the next packet begins.
	int64 M_NextByte = 0;
	// The frame of the sound that Read gives next.
	int32 M_Frame = 0;
	// The audio thread reuses this packet until it has given out every frame.
	int16 M_Buffer[WorldBuilderOwnSoundLimits::PacketSamples * WorldBuilderOwnSoundLimits::MaxChannels];
	int32 M_BufferStart = WorldBuilderOwnSoundLimits::PacketSamples;
};
