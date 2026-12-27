// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSoundCodec.h"

#include "WorldBuilderSoundEdit.h"

THIRD_PARTY_INCLUDES_START
#include "opus.h"
THIRD_PARTY_INCLUDES_END

namespace WorldBuilderSoundCodecPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr int32 MinFrames = static_cast<int32>(MinSeconds * SampleRate);
	constexpr int32 MaxFrames = static_cast<int32>(MaxSeconds * SampleRate);
	constexpr int32 MonoChannels = 1;
	constexpr int32 StereoChannels = 2;
	constexpr int32 VoiceBitrate = 48000;
	constexpr int32 MonoMusicBitrate = 64000;
	constexpr int32 StereoMusicBitrate = 112000;
	constexpr int32 MonoSoundBitrate = 56000;
	constexpr int32 StereoSoundBitrate = 96000;
	constexpr int32 BitsPerByte = 8;
	constexpr int32 EncoderComplexity = 3;
	constexpr int32 OpusEnabled = 1;
	constexpr int32 SeekPrerollPackets = 4;
	constexpr double MonoDifferencePowerRatio = 0.0001;
	constexpr int32 MonoDifferenceNoise = 2;

	struct FDestroyEncoder
	{
		void operator()(OpusEncoder* const Encoder) const
		{
			opus_encoder_destroy(Encoder);
		}
	};

	int32 GetBitrate(const EWorldBuilderFilmTrack Track, const int32 Channels)
	{
		switch (Track)
		{
		case EWorldBuilderFilmTrack::Voice:
			return VoiceBitrate;
		case EWorldBuilderFilmTrack::Music:
			return Channels == MonoChannels ? MonoMusicBitrate : StereoMusicBitrate;
		default:
			return Channels == MonoChannels ? MonoSoundBitrate : StereoSoundBitrate;
		}
	}

	int32 GetBytesPerPacket(const int32 Bitrate)
	{
		return Bitrate * PacketSamples / (SampleRate * BitsPerByte);
	}

	bool AreChannelsNear(const int16* const Stereo, const int32 Frames)
	{
		int64 DifferencePower = 0;
		int64 SignalPower = 0;
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			const int64 Left = Stereo[Frame * StereoChannels];
			const int64 Right = Stereo[Frame * StereoChannels + 1];
			const int64 Difference = Left - Right;
			DifferencePower += Difference * Difference;
			SignalPower += Left * Left + Right * Right;
		}
		const double NoisePower = MonoDifferenceNoise * MonoDifferenceNoise * Frames;
		return DifferencePower <= NoisePower + SignalPower * (MonoDifferencePowerRatio / StereoChannels);
	}

	bool ShouldMixToMono(const FWorldBuilderSamples& Samples, const EWorldBuilderFilmTrack Track)
	{
		if (Samples.Channels == MonoChannels)
		{
			return false;
		}
		if (Track == EWorldBuilderFilmTrack::Voice)
		{
			return true;
		}
		const int32 Frames = Samples.GetFrames();
		for (int32 Start = 0; Start < Frames; Start += PacketSamples)
		{
			if (not AreChannelsNear(Samples.Samples.GetData() + Start * StereoChannels, FMath::Min(PacketSamples, Frames - Start)))
			{
				return false;
			}
		}
		return true;
	}

	/** @return The channel that is heard when mixing would silence both, because one is the other upside down; unset when it does not. */
	TOptional<int32> FindChannelWithoutMix(const FWorldBuilderSamples& Stereo)
	{
		constexpr double LostShare = 0.05;
		double Power[StereoChannels] = {};
		double MixPower = 0.0;
		for (int32 Frame = 0; Frame < Stereo.GetFrames(); ++Frame)
		{
			const double Left = Stereo.Samples[Frame * StereoChannels];
			const double Right = Stereo.Samples[Frame * StereoChannels + 1];
			Power[0] += Left * Left;
			Power[1] += Right * Right;
			MixPower += FMath::Square((Left + Right) / StereoChannels);
		}
		const int32 Louder = Power[1] > Power[0] ? 1 : 0;
		return MixPower < Power[Louder] * LostShare ? TOptional<int32>(Louder) : TOptional<int32>();
	}

	bool SetUpEncoder(OpusEncoder* const Encoder, const EWorldBuilderFilmTrack Track, FWorldBuilderSoundData& Data)
	{
		return Encoder != nullptr
			&& opus_encoder_ctl(Encoder, OPUS_SET_BITRATE(GetBitrate(Track, Data.Channels))) == OPUS_OK
			&& opus_encoder_ctl(Encoder, OPUS_SET_VBR(OpusEnabled)) == OPUS_OK
			&& opus_encoder_ctl(Encoder, OPUS_SET_VBR_CONSTRAINT(OpusEnabled)) == OPUS_OK
			&& opus_encoder_ctl(Encoder, OPUS_SET_COMPLEXITY(EncoderComplexity)) == OPUS_OK
			&& opus_encoder_ctl(Encoder, OPUS_GET_LOOKAHEAD(&Data.LeadIn)) == OPUS_OK
			&& Data.LeadIn >= 0 && Data.LeadIn < PacketSamples;
	}

	bool PackPackets(OpusEncoder& Encoder, const FWorldBuilderSamples& Samples, const int32 BytesPerPacket, FWorldBuilderSoundData& Data)
	{
		const int32 Packets = FMath::DivideAndRoundUp(Data.SampleCount + Data.LeadIn, PacketSamples);
		const int32 SamplesPerPacket = PacketSamples * Data.Channels;
		Data.PacketSizes.Reserve(Packets);
		Data.Packets.Reserve(Packets * BytesPerPacket);
		int16 Tail[PacketSamples * MaxChannels];
		uint8 Bytes[MaxPacketBytes];
		for (int32 Packet = 0; Packet < Packets; ++Packet)
		{
			const int32 FirstSample = FMath::Min(Packet * SamplesPerPacket, Samples.Samples.Num());
			const int32 CopySamples = FMath::Min(SamplesPerPacket, Samples.Samples.Num() - FirstSample);
			const int16* Input = Samples.Samples.GetData() + FirstSample;
			if (CopySamples < SamplesPerPacket)
			{
				// The encoder still has some of the sound left after the last input sample.
				FMemory::Memcpy(Tail, Input, CopySamples * sizeof(int16));
				FMemory::Memzero(Tail + CopySamples, (SamplesPerPacket - CopySamples) * sizeof(int16));
				Input = Tail;
			}
			const int32 Size = opus_encode(&Encoder, Input, PacketSamples, Bytes, UE_ARRAY_COUNT(Bytes));
			if (Size <= 0)
			{
				return false;
			}
			Data.PacketSizes.Add(static_cast<uint16>(Size));
			Data.Packets.Append(Bytes, Size);
		}
		return true;
	}
}

FWorldBuilderSamples WorldBuilderSoundCodec::MixToMono(const FWorldBuilderSamples& Stereo)
{
	using namespace WorldBuilderSoundCodecPrivate;
	FWorldBuilderSamples Mono;
	const int32 Frames = Stereo.GetFrames();
	Mono.Samples.SetNumUninitialized(Frames);
	const TOptional<int32> Only = FindChannelWithoutMix(Stereo);
	for (int32 Frame = 0; Frame < Frames; ++Frame)
	{
		const int32 Left = Stereo.Samples[Frame * StereoChannels];
		const int32 Right = Stereo.Samples[Frame * StereoChannels + 1];
		const int32 Mixed = Only.IsSet() ? Stereo.Samples[Frame * StereoChannels + Only.GetValue()] : (Left + Right) / StereoChannels;
		Mono.Samples[Frame] = static_cast<int16>(Mixed);
	}
	return Mono;
}

FWorldBuilderSoundDataPtr WorldBuilderSoundCodec::Pack(const FWorldBuilderSamples& Samples, const EWorldBuilderFilmTrack Track)
{
	using namespace WorldBuilderSoundCodecPrivate;
	const int32 Frames = Samples.GetFrames();
	if (Samples.Channels < MonoChannels || Samples.Channels > StereoChannels || Frames < MinFrames || Frames > MaxFrames
		|| Samples.Samples.Num() != Frames * Samples.Channels)
	{
		return nullptr;
	}

	const FWorldBuilderSamples Mono = ShouldMixToMono(Samples, Track) ? MixToMono(Samples) : FWorldBuilderSamples();
	const FWorldBuilderSamples& Input = Mono.Samples.IsEmpty() ? Samples : Mono;
	const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Data = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>();
	Data->Channels = Input.Channels;
	Data->SampleCount = Frames;
	const TUniquePtr<OpusEncoder, FDestroyEncoder> Encoder(opus_encoder_create(SampleRate, Input.Channels, OPUS_APPLICATION_AUDIO, nullptr));
	if (not SetUpEncoder(Encoder.Get(), Track, *Data))
	{
		return nullptr;
	}

	const int32 BytesPerPacket = GetBytesPerPacket(GetBitrate(Track, Input.Channels));
	if (not PackPackets(*Encoder, Input, BytesPerPacket, *Data))
	{
		return nullptr;
	}
	Data->Peaks = WorldBuilderSoundEdit::MakePeaks(Input, PeakCount);
	return Data->GetIsGood() ? FWorldBuilderSoundDataPtr(Data) : nullptr;
}

int64 WorldBuilderSoundCodec::GuessBytes(const float Seconds, const int32 Channels, const EWorldBuilderFilmTrack Track)
{
	using namespace WorldBuilderSoundCodecPrivate;
	if (not FMath::IsFinite(Seconds) || Seconds < MinSeconds || Seconds > MaxSeconds || Channels < MonoChannels || Channels > StereoChannels)
	{
		return 0;
	}
	const int32 Frames = FMath::RoundToInt(Seconds * SampleRate);
	// A partial packet and the encoder's lead-in can each add a packet.
	const int64 PacketCount = FMath::DivideAndRoundUp(Frames, PacketSamples) + 1;
	// With only the channel count, the screen cannot tell whether stereo will pack as mono.
	const int32 Bitrate = (GetBitrate(Track, Channels) + GetBitrate(Track, MonoChannels)) / StereoChannels;
	return PacketCount * (GetBytesPerPacket(Bitrate) + sizeof(uint16)) + PeakCount;
}

FWorldBuilderSoundDecoder::FWorldBuilderSoundDecoder(const FWorldBuilderSoundDataPtr& Data)
{
	using namespace WorldBuilderOwnSoundLimits;
	if (not Data.IsValid() || not Data->GetIsGood())
	{
		return;
	}
	M_Decoder = opus_decoder_create(SampleRate, Data->Channels, nullptr);
	if (M_Decoder != nullptr)
	{
		M_Data = Data;
		SeekTo(0);
	}
}

FWorldBuilderSoundDecoder::~FWorldBuilderSoundDecoder()
{
	if (M_Decoder != nullptr)
	{
		opus_decoder_destroy(M_Decoder);
	}
}

int32 FWorldBuilderSoundDecoder::GetChannels() const
{
	return M_Data.IsValid() ? M_Data->Channels : 0;
}

void FWorldBuilderSoundDecoder::SeekTo(const int32 Frame)
{
	using namespace WorldBuilderSoundCodecPrivate;
	if (not M_Data.IsValid())
	{
		return;
	}
	M_Frame = FMath::Clamp(Frame, 0, M_Data->SampleCount);
	M_BufferStart = PacketSamples;
	if (M_Frame == M_Data->SampleCount)
	{
		return;
	}

	opus_decoder_ctl(M_Decoder, OPUS_RESET_STATE);
	const int32 RawFrame = M_Frame + M_Data->LeadIn;
	const int32 TargetPacket = RawFrame / PacketSamples;
	M_NextPacket = FMath::Max(0, TargetPacket - SeekPrerollPackets);
	M_NextByte = 0;
	for (int32 Packet = 0; Packet < M_NextPacket; ++Packet)
	{
		M_NextByte += M_Data->PacketSizes[Packet];
	}
	while (M_NextPacket <= TargetPacket)
	{
		if (not ReadPacket())
		{
			M_Frame = M_Data->SampleCount;
			return;
		}
	}
	M_BufferStart = RawFrame % PacketSamples;
}

int32 FWorldBuilderSoundDecoder::Read(int16* const Out, const int32 Frames)
{
	using namespace WorldBuilderOwnSoundLimits;
	if (not M_Data.IsValid() || Out == nullptr || Frames <= 0)
	{
		return 0;
	}
	const int32 Channels = M_Data->Channels;
	const int32 Wanted = FMath::Min(Frames, M_Data->SampleCount - M_Frame);
	int32 Written = 0;
	while (Written < Wanted)
	{
		if (M_BufferStart >= PacketSamples && not ReadPacket())
		{
			break;
		}
		const int32 CopyFrames = FMath::Min(Wanted - Written, PacketSamples - M_BufferStart);
		FMemory::Memcpy(Out + Written * Channels, M_Buffer + M_BufferStart * Channels, CopyFrames * Channels * sizeof(int16));
		Written += CopyFrames;
		M_BufferStart += CopyFrames;
	}
	M_Frame += Written;
	return Written;
}

bool FWorldBuilderSoundDecoder::ReadPacket()
{
	using namespace WorldBuilderOwnSoundLimits;
	if (not M_Data->PacketSizes.IsValidIndex(M_NextPacket))
	{
		return false;
	}
	const int32 Size = M_Data->PacketSizes[M_NextPacket];
	if (Size <= 0 || Size > MaxPacketBytes || Size > M_Data->Packets.Num() - M_NextByte)
	{
		return false;
	}

	const uint8* const Packet = M_Data->Packets.GetData() + M_NextByte;
	if (opus_packet_get_nb_samples(Packet, Size, SampleRate) != PacketSamples
		|| opus_decode(M_Decoder, Packet, Size, M_Buffer, PacketSamples, 0) != PacketSamples)
	{
		// Advance the codec across the gap, then discard the samples it made up.
		opus_decode(M_Decoder, nullptr, 0, M_Buffer, PacketSamples, 0);
		FMemory::Memzero(M_Buffer, PacketSamples * M_Data->Channels * sizeof(int16));
	}
	++M_NextPacket;
	M_NextByte += Size;
	M_BufferStart = 0;
	return true;
}
