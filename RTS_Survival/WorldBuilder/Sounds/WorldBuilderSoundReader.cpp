// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSoundReader.h"

#include "Decoders/VorbisAudioInfo.h"
#include "HAL/PlatformFileManager.h"
#if WITH_OGGVORBIS
#include "Interfaces/IAudioFormat.h"
#endif
#include "Math/UnrealMathVectorCommon.h"
#include "Misc/Paths.h"
#include "WorldBuilderSoundReaderParts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderSoundReader"

namespace WorldBuilderSoundReaderPrivate
{
	using namespace WorldBuilderSoundReaderParts;
	using WorldBuilderSoundReader::FResult;

	constexpr int32 TargetRate = WorldBuilderOwnSoundLimits::SampleRate;
	constexpr int32 TargetFrames = static_cast<int32>(WorldBuilderOwnSoundLimits::MaxSeconds * TargetRate);
	constexpr int32 Stereo = WorldBuilderOwnSoundLimits::MaxChannels;
	constexpr int64 MaxFileBytes = 400ll * 1024 * 1024;
	constexpr int32 ByteBits = 8;
	constexpr int32 WordBits = 16;
	constexpr int32 ThreeByteBits = 24;
	constexpr int32 DWordBits = 32;
	constexpr int32 QWordBits = 64;
	constexpr int32 Pcm8Midpoint = 128;
	constexpr float Pcm16Scale = 32768.f;
	constexpr float Pcm24Scale = 8388608.f;
	constexpr double Pcm32Scale = 2147483648.0;
	constexpr float MaxInputMagnitude = TNumericLimits<float>::Max() / (2 * MaxInputChannels);
	constexpr uint32 FloatExponent = 0x7f800000u;
	constexpr uint64 DoubleExponent = 0x7ff0000000000000ull;
	constexpr uint32 Sign24 = 0x800000;
	constexpr uint32 SignExtend24 = 0xff000000;
	constexpr int32 KernelPhases = 256;
	constexpr int32 KernelHalfWidth = 12;
	constexpr int32 VectorWidth = 4;
	constexpr double DownsampleBand = 0.90;
	constexpr double BlackmanCenter = 0.42;
	constexpr double BlackmanFirst = 0.50;
	constexpr double BlackmanSecond = 0.08;
	constexpr float SurroundGain = 0.70710678f;

	enum ESpeaker : uint32
	{
		FrontLeft = 1u << 0,
		FrontRight = 1u << 1,
		FrontCenter = 1u << 2,
		LowFrequency = 1u << 3,
		BackLeft = 1u << 4,
		BackRight = 1u << 5,
		FrontLeftOfCenter = 1u << 6,
		FrontRightOfCenter = 1u << 7,
		BackCenter = 1u << 8,
		SideLeft = 1u << 9,
		SideRight = 1u << 10,
		TopCenter = 1u << 11,
		TopFrontLeft = 1u << 12,
		TopFrontCenter = 1u << 13,
		TopFrontRight = 1u << 14,
		TopBackLeft = 1u << 15,
		TopBackCenter = 1u << 16,
		TopBackRight = 1u << 17
	};

	constexpr uint32 AllSpeakers = (TopBackRight << 1) - 1;
	constexpr uint32 LeftSpeakers = BackLeft | FrontLeftOfCenter | SideLeft | TopFrontLeft | TopBackLeft;
	constexpr uint32 RightSpeakers = BackRight | FrontRightOfCenter | SideRight | TopFrontRight | TopBackRight;
	constexpr uint32 DefaultMasks[MaxInputChannels] =
	{
		FrontCenter,
		FrontLeft | FrontRight,
		FrontLeft | FrontRight | FrontCenter,
		FrontLeft | FrontRight | BackLeft | BackRight,
		FrontLeft | FrontRight | FrontCenter | BackLeft | BackRight,
		FrontLeft | FrontRight | FrontCenter | LowFrequency | BackLeft | BackRight,
		FrontLeft | FrontRight | FrontCenter | LowFrequency | BackCenter | SideLeft | SideRight,
		FrontLeft | FrontRight | FrontCenter | LowFrequency | BackLeft | BackRight | SideLeft | SideRight
	};
	constexpr uint32 VorbisOrder[MaxInputChannels][MaxInputChannels] =
	{
		{FrontCenter},
		{FrontLeft, FrontRight},
		{FrontLeft, FrontCenter, FrontRight},
		{FrontLeft, FrontRight, BackLeft, BackRight},
		{FrontLeft, FrontCenter, FrontRight, BackLeft, BackRight},
		{FrontLeft, FrontCenter, FrontRight, BackLeft, BackRight, LowFrequency},
		{FrontLeft, FrontCenter, FrontRight, SideLeft, SideRight, BackCenter, LowFrequency},
		{FrontLeft, FrontCenter, FrontRight, SideLeft, SideRight, BackLeft, BackRight, LowFrequency}
	};

	template <typename T>
	T ReadLittleEndian(const uint8* Data)
	{
#if PLATFORM_LITTLE_ENDIAN
		T Value;
		FMemory::Memcpy(&Value, Data, sizeof(Value));
		return Value;
#else
		T Value = 0;
		for (uint32 Byte = 0; Byte < sizeof(T); ++Byte)
		{
			Value |= static_cast<T>(static_cast<uint64>(Data[Byte]) << (Byte * ByteBits));
		}
		return Value;
#endif
	}

	float FiniteSample(const float Value)
	{
		uint32 Bits;
		FMemory::Memcpy(&Bits, &Value, sizeof(Bits));
		return (Bits & FloatExponent) == FloatExponent ? 0.f : FMath::Clamp(Value, -MaxInputMagnitude, MaxInputMagnitude);
	}

	float ReadFloat64(const uint8* Data)
	{
		const uint64 Bits = ReadLittleEndian<uint64>(Data);
		if ((Bits & DoubleExponent) == DoubleExponent)
		{
			return 0.f;
		}
		double Value;
		FMemory::Memcpy(&Value, &Bits, sizeof(Value));
		return static_cast<float>(FMath::Clamp(Value, -static_cast<double>(MaxInputMagnitude), static_cast<double>(MaxInputMagnitude)));
	}

	float ReadFloat32(const uint8* Data)
	{
		const uint32 Bits = ReadLittleEndian<uint32>(Data);
		float Value;
		FMemory::Memcpy(&Value, &Bits, sizeof(Value));
		return Value;
	}

	float ReadSigned24(const uint8* Data, const uint32 ValidMask)
	{
		const uint32 Bits = (ReadLittleEndian<uint16>(Data) | (static_cast<uint32>(Data[sizeof(uint16)]) << WordBits)) & ValidMask;
		const uint32 Extended = (Bits & Sign24) != 0 ? Bits | SignExtend24 : Bits;
		return static_cast<float>(static_cast<int32>(Extended)) / Pcm24Scale;
	}

	float ReadPcmSample(const uint8* Data, const EEncoding Encoding, const uint32 ValidMask)
	{
		switch (Encoding)
		{
			case EEncoding::Unsigned8:
				return static_cast<float>(static_cast<int32>(Data[0] & ValidMask) - Pcm8Midpoint) / Pcm8Midpoint;
			case EEncoding::Signed16:
				return static_cast<float>(static_cast<int16>(ReadLittleEndian<uint16>(Data) & ValidMask)) / Pcm16Scale;
			case EEncoding::Signed24:
				return ReadSigned24(Data, ValidMask);
			case EEncoding::Signed32:
				return static_cast<float>(static_cast<int32>(ReadLittleEndian<uint32>(Data) & ValidMask) / Pcm32Scale);
			case EEncoding::Float32:
				return ReadFloat32(Data);
			case EEncoding::Float64:
				return ReadFloat64(Data);
		}
		return 0.f;
	}

	int16 ToPcm16(const float Value)
	{
		constexpr float Upper = static_cast<float>(MAX_int16) / Pcm16Scale;
		return static_cast<int16>(FMath::RoundToInt(FMath::Clamp(Value, -1.f, Upper) * Pcm16Scale));
	}

	bool UsesSpeakerMix(const FFormat& Format)
	{
		return Format.Channels > Stereo
			|| (Format.Channels == Stereo && Format.ChannelMask != 0 && Format.ChannelMask != (FrontLeft | FrontRight));
	}

	void MakeMixWeights(const FFormat& Format, float* Left, float* Right)
	{
		uint32 Mask = Format.ChannelMask == 0 ? DefaultMasks[Format.Channels - 1] : Format.ChannelMask;
		for (int32 Channel = 0; Channel < Format.Channels; ++Channel)
		{
			const uint32 Speaker = Format.bVorbisOrder ? VorbisOrder[Format.Channels - 1][Channel] : Mask & (0u - Mask);
			Mask &= Mask - 1;
			Left[Channel] = Speaker == FrontLeft ? 1.f : (Speaker & (FrontRight | LowFrequency | RightSpeakers)) == 0 ? SurroundGain : 0.f;
			Right[Channel] = Speaker == FrontRight ? 1.f : (Speaker & (FrontLeft | LowFrequency | LeftSpeakers)) == 0 ? SurroundGain : 0.f;
		}
	}

	void MakeStereo(FWorldBuilderSamples& Out)
	{
		const int32 Frames = Out.GetFrames();
		Out.Samples.SetNumUninitialized(Frames * Stereo);
		for (int32 Frame = Frames - 1; Frame >= 0; --Frame)
		{
			const int16 Sample = Out.Samples[Frame];
			Out.Samples[Frame * Stereo] = Sample;
			Out.Samples[Frame * Stereo + 1] = Sample;
		}
		Out.Channels = Stereo;
	}

	int32 DivideAndRoundUp(const int64 Numerator, const int32 Divisor)
	{
		return static_cast<int32>((Numerator + Divisor - 1) / Divisor);
	}

	float KernelWeight(const double Distance, const double HalfWidth, const double Cutoff)
	{
		const double Angle = UE_DOUBLE_PI * Distance / HalfWidth;
		const double Window = BlackmanCenter + BlackmanFirst * FMath::Cos(Angle) + BlackmanSecond * FMath::Cos(2.0 * Angle);
		const double SincAngle = UE_DOUBLE_PI * Distance * Cutoff;
		const double Sinc = SincAngle == 0.0 ? 1.0 : FMath::Sin(SincAngle) / SincAngle;
		return static_cast<float>(Cutoff * Sinc * Window);
	}

	void MakeKernel(TArray<float>& Kernel, const int32 HalfWidth, const int32 Rate)
	{
		const int32 Taps = 2 * HalfWidth;
		const double Cutoff = Rate > TargetRate ? DownsampleBand * TargetRate / Rate : 1.0;
		Kernel.SetNumUninitialized(KernelPhases * Taps);
		for (int32 Phase = 0; Phase < KernelPhases; ++Phase)
		{
			const double Fraction = static_cast<double>(Phase) / KernelPhases;
			const TArrayView<float> Weights(Kernel.GetData() + Phase * Taps, Taps);
			float Total = 0.f;
			for (int32 Tap = 0; Tap < Taps; ++Tap)
			{
				Weights[Tap] = KernelWeight(Tap - HalfWidth + 1 - Fraction, HalfWidth, Cutoff);
				Total += Weights[Tap];
			}
			for (float& Weight : Weights)
			{
				Weight /= Total;
			}
		}
	}

	FORCEINLINE int16 FilterSample(const float* Input, const float* Weights, const int32 Taps)
	{
		VectorRegister4Float Sum = VectorZero();
		for (int32 Tap = 0; Tap < Taps; Tap += VectorWidth)
		{
			Sum = VectorMultiplyAdd(VectorLoad(Input + Tap), VectorLoad(Weights + Tap), Sum);
		}
		return ToPcm16(VectorGetComponent(VectorDot4(Sum, VectorOne()), 0));
	}

	FResult Failure(const FText& Error)
	{
		FResult Result;
		Result.Error = Error;
		return Result;
	}
}

namespace WorldBuilderSoundReaderParts
{
	using namespace WorldBuilderSoundReaderPrivate;

	bool FFormat::GetIsSupported() const
	{
		return Rate >= MinRate && Rate <= MaxRate && Channels >= 1 && Channels <= MaxInputChannels
			&& (ChannelMask == 0 || ((ChannelMask & ~AllSpeakers) == 0 && FMath::CountBits(ChannelMask) == Channels));
	}

	int32 GetBytesPerSample(const EEncoding Encoding)
	{
		switch (Encoding)
		{
			case EEncoding::Unsigned8: return ByteBits / ByteBits;
			case EEncoding::Signed16: return WordBits / ByteBits;
			case EEncoding::Signed24: return ThreeByteBits / ByteBits;
			case EEncoding::Signed32:
			case EEncoding::Float32: return DWordBits / ByteBits;
			case EEncoding::Float64: return QWordBits / ByteBits;
		}
		return 0;
	}

	FConverter::FConverter(const FFormat& Format, FWorldBuilderSamples& Out, const int32 KnownFrames)
		: M_Out(Out)
		, M_Format(Format)
		, M_FirstOutputFrame(Out.GetFrames())
		, M_SourceLimit(DivideAndRoundUp(static_cast<int64>(TargetFrames - M_FirstOutputFrame) * Format.Rate, TargetRate))
	{
		if (Format.Channels > 1 && Out.Channels == 1)
		{
			MakeStereo(Out);
		}
		if (KnownFrames > 0)
		{
			Out.Samples.Reserve((M_FirstOutputFrame + GetTargetFrames(FMath::Min(KnownFrames, M_SourceLimit))) * Out.Channels);
		}
		if (UsesSpeakerMix(Format))
		{
			MakeMixWeights(Format, M_LeftWeights, M_RightWeights);
		}
		if (Format.Rate != TargetRate)
		{
			const int32 Width = DivideAndRoundUp(static_cast<int64>(KernelHalfWidth) * FMath::Max(Format.Rate, TargetRate), TargetRate);
			M_Filter.HalfWidth = Align(Width, VectorWidth);
			M_Filter.BufferFirst = -M_Filter.HalfWidth;
			MakeKernel(M_Filter.Kernel, M_Filter.HalfWidth, Format.Rate);
		}
	}

	int32 FConverter::GetTargetFrames(const int32 SourceFrames) const
	{
		const int64 Rounded = (static_cast<int64>(SourceFrames) * TargetRate + M_Format.Rate / 2) / M_Format.Rate;
		return static_cast<int32>(FMath::Min<int64>(TargetFrames - M_FirstOutputFrame, FMath::Max<int64>(SourceFrames > 0, Rounded)));
	}

	void FConverter::Mix(const float* Frame, float& Left, float& Right) const
	{
		if (not UsesSpeakerMix(M_Format))
		{
			Left = FMath::Clamp(FiniteSample(Frame[0]), -1.f, 1.f);
			Right = M_Format.Channels == Stereo ? FMath::Clamp(FiniteSample(Frame[1]), -1.f, 1.f) : Left;
			return;
		}
		Left = 0.f;
		Right = 0.f;
		for (int32 Channel = 0; Channel < M_Format.Channels; ++Channel)
		{
			const float Value = FiniteSample(Frame[Channel]);
			Left += Value * M_LeftWeights[Channel];
			Right += Value * M_RightWeights[Channel];
		}
		const float Peak = FMath::Max3(1.f, FMath::Abs(Left), FMath::Abs(Right));
		Left /= Peak;
		Right /= Peak;
	}

	void FConverter::AppendAtTargetRate(const float* Interleaved, const int32 Frames)
	{
		const int32 Channels = M_Out.Channels;
		const int32 Start = M_Out.Samples.AddUninitialized(Frames * Channels);
		int16* Destination = M_Out.Samples.GetData() + Start;
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			float Left;
			float Right;
			Mix(Interleaved + Frame * M_Format.Channels, Left, Right);
			Destination[Frame * Channels] = ToPcm16(Left);
			if (Channels == Stereo)
			{
				Destination[Frame * Channels + 1] = ToPcm16(Right);
			}
		}
	}

	void FConverter::ResampleTo(const int32 End)
	{
		const int32 Count = End - M_Filter.Produced;
		if (Count <= 0)
		{
			return;
		}
		const int32 Channels = M_Out.Channels;
		const int32 Taps = 2 * M_Filter.HalfWidth;
		const int32 Start = M_Out.Samples.AddUninitialized(Count * Channels);
		int16* Destination = M_Out.Samples.GetData() + Start;
		int64 Position = static_cast<int64>(M_Filter.Produced) * M_Format.Rate;
		for (int32 Frame = 0; Frame < Count; ++Frame, Position += M_Format.Rate)
		{
			const int32 Center = static_cast<int32>(Position / TargetRate);
			const int32 Phase = static_cast<int32>((Position % TargetRate) * KernelPhases / TargetRate);
			const int32 Offset = Center - M_Filter.HalfWidth + 1 - M_Filter.BufferFirst;
			const float* Weights = M_Filter.Kernel.GetData() + Phase * Taps;
			Destination[Frame * Channels] = FilterSample(M_Filter.Left.GetData() + Offset, Weights, Taps);
			if (Channels == Stereo)
			{
				Destination[Frame * Channels + 1] = FilterSample(M_Filter.Right.GetData() + Offset, Weights, Taps);
			}
		}
		M_Filter.Produced = End;
	}

	void FConverter::AppendForResampling(const float* Interleaved, const int32 Frames)
	{
		const int32 Pad = M_Received == 0 ? M_Filter.HalfWidth : 0;
		const int32 Start = M_Filter.Left.AddUninitialized(Pad + Frames) + Pad;
		M_Filter.Right.AddUninitialized(Pad + Frames);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Mix(Interleaved + Frame * M_Format.Channels, M_Filter.Left[Start + Frame], M_Filter.Right[Start + Frame]);
		}
		for (int32 Frame = 0; Frame < Pad; ++Frame)
		{
			M_Filter.Left[Frame] = M_Filter.Left[Start];
			M_Filter.Right[Frame] = M_Filter.Right[Start];
		}
		const int32 Received = M_Received + Frames;
		const int32 Ready = FMath::Max(0, Received - M_Filter.HalfWidth);
		ResampleTo(FMath::Min(GetTargetFrames(Received), DivideAndRoundUp(static_cast<int64>(Ready) * TargetRate, M_Format.Rate)));
		const int32 NextCenter = static_cast<int32>(static_cast<int64>(M_Filter.Produced) * M_Format.Rate / TargetRate);
		const int32 Drop = FMath::Clamp(NextCenter - M_Filter.HalfWidth + 1 - M_Filter.BufferFirst, 0, M_Filter.Left.Num() - 1);
		M_Filter.Left.RemoveAt(0, Drop, EAllowShrinking::No);
		M_Filter.Right.RemoveAt(0, Drop, EAllowShrinking::No);
		M_Filter.BufferFirst += Drop;
	}

	bool FConverter::AppendFloat(const float* Interleaved, const int32 Frames)
	{
		const int32 Used = FMath::Min(Frames, M_SourceLimit - M_Received);
		if (Used <= 0)
		{
			return Frames == 0;
		}
		if (M_Format.Rate == TargetRate)
		{
			AppendAtTargetRate(Interleaved, Used);
		}
		else
		{
			AppendForResampling(Interleaved, Used);
		}
		M_Received += Used;
		return Used == Frames;
	}

	bool FConverter::AppendPcm(const uint8* Data, const int32 Frames, const EEncoding Encoding, const int32 PaddingBits)
	{
		const int32 Bytes = GetBytesPerSample(Encoding);
		const uint32 ValidMask = MAX_uint32 << PaddingBits;
		const int32 Used = FMath::Min(Frames, M_SourceLimit - M_Received);
#if PLATFORM_LITTLE_ENDIAN
		if (Used > 0 && Encoding == EEncoding::Signed16 && PaddingBits == 0 && M_Format.Rate == TargetRate
			&& M_Out.Channels == M_Format.Channels && not UsesSpeakerMix(M_Format))
		{
			const int32 Count = Used * M_Format.Channels;
			const int32 Start = M_Out.Samples.AddUninitialized(Count);
			FMemory::Memcpy(M_Out.Samples.GetData() + Start, Data, static_cast<SIZE_T>(Count) * sizeof(int16));
			M_Received += Used;
			return Used == Frames;
		}
#endif
		for (int32 Offset = 0; Offset < Used;)
		{
			const int32 Count = FMath::Min(BlockFrames, Used - Offset);
			const int32 Samples = Count * M_Format.Channels;
			M_Pcm.SetNumUninitialized(Samples, EAllowShrinking::No);
			for (int32 Index = 0; Index < Samples; ++Index, Data += Bytes)
			{
				M_Pcm[Index] = ReadPcmSample(Data, Encoding, ValidMask);
			}
			AppendFloat(M_Pcm.GetData(), Count);
			Offset += Count;
		}
		return Used == Frames;
	}

	void FConverter::Finish()
	{
		if (M_Filter.HalfWidth == 0 || M_Received == 0 || M_Filter.Produced == GetTargetFrames(M_Received))
		{
			return;
		}
		const float Left = M_Filter.Left.Last();
		const float Right = M_Filter.Right.Last();
		for (int32 Frame = 0; Frame < M_Filter.HalfWidth; ++Frame)
		{
			M_Filter.Left.Add(Left);
			M_Filter.Right.Add(Right);
		}
		ResampleTo(GetTargetFrames(M_Received));
	}
}

namespace WorldBuilderSoundReaderPrivate
{
	using FReadAt = TFunctionRef<bool(int64, uint8*, int64)>;

	constexpr int32 RiffHeaderBytes = 12;
	constexpr int32 RiffFormOffset = 8;
	constexpr int32 ChunkHeaderBytes = 8;
	constexpr int32 FourCcBytes = 4;
	constexpr int32 WaveFormatBytes = 16;
	constexpr int32 WaveExtensibleBytes = 40;
	constexpr int32 WaveExtraSizeOffset = 16;
	constexpr int32 WaveExtraOffset = 18;
	constexpr int32 WaveMaskOffset = 20;
	constexpr int32 WaveSubtypeOffset = 24;
	constexpr int32 WaveChannelsOffset = 2;
	constexpr int32 WaveRateOffset = 4;
	constexpr int32 WaveByteRateOffset = 8;
	constexpr int32 WaveAlignmentOffset = 12;
	constexpr int32 WaveBitsOffset = 14;
	constexpr uint16 WavePcm = 0x0001;
	constexpr uint16 WaveFloat = 0x0003;
	constexpr uint16 WaveExtensible = 0xfffe;
	constexpr uint8 WaveSubtypeTail[] = {0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};

	enum class EWaveRead : uint8
	{
		Invalid,
		Compressed,
		Success
	};

	struct FWaveChunks
	{
		int64 FormatOffset = 0;
		int64 FormatBytes = 0;
		int64 DataOffset = 0;
		int64 DataBytes = 0;
	};

	struct FWaveFormat
	{
		FFormat Format;
		EEncoding Encoding = EEncoding::Unsigned8;
		int32 FrameBytes = 0;
		int32 PaddingBits = 0;
	};

	template <SIZE_T Length>
	bool HasSignature(const uint8* Data, const int64 Available, const ANSICHAR (&Signature)[Length])
	{
		return Available >= static_cast<int64>(Length - 1) && FMemory::Memcmp(Data, Signature, Length - 1) == 0;
	}

	bool LocateWaveChunks(const FReadAt ReadAt, const int64 FileBytes, FWaveChunks& Out)
	{
		uint8 Header[RiffHeaderBytes];
		if (FileBytes < RiffHeaderBytes || not ReadAt(0, Header, sizeof(Header))
			|| not HasSignature(Header, sizeof(Header), "RIFF") || not HasSignature(Header + RiffFormOffset, FourCcBytes, "WAVE"))
		{
			return false;
		}
		const int64 End = static_cast<int64>(ReadLittleEndian<uint32>(Header + FourCcBytes)) + ChunkHeaderBytes;
		if (End > FileBytes)
		{
			return false;
		}
		for (int64 Offset = RiffHeaderBytes; Offset < End;)
		{
			uint8 Chunk[ChunkHeaderBytes];
			if (End - Offset < ChunkHeaderBytes || not ReadAt(Offset, Chunk, sizeof(Chunk)))
			{
				return false;
			}
			const int64 Bytes = ReadLittleEndian<uint32>(Chunk + FourCcBytes);
			const int64 Data = Offset + ChunkHeaderBytes;
			Offset = Data + Bytes + (Bytes % 2);
			if (Offset > End)
			{
				return false;
			}
			if (HasSignature(Chunk, FourCcBytes, "fmt ") && Out.FormatOffset == 0)
			{
				Out.FormatOffset = Data;
				Out.FormatBytes = Bytes;
			}
			if (HasSignature(Chunk, FourCcBytes, "data") && Out.DataOffset == 0)
			{
				Out.DataOffset = Data;
				Out.DataBytes = Bytes;
			}
			if (Out.FormatOffset > 0 && Out.DataOffset > 0)
			{
				return Out.FormatBytes >= WaveFormatBytes && Out.DataBytes > 0;
			}
		}
		return false;
	}

	bool GetWaveEncoding(const uint32 Tag, const int32 Bits, EEncoding& Out)
	{
		if (Tag == WaveFloat)
		{
			Out = Bits == DWordBits ? EEncoding::Float32 : EEncoding::Float64;
			return Bits == DWordBits || Bits == QWordBits;
		}
		switch (Bits)
		{
			case ByteBits: Out = EEncoding::Unsigned8; return true;
			case WordBits: Out = EEncoding::Signed16; return true;
			case ThreeByteBits: Out = EEncoding::Signed24; return true;
			case DWordBits: Out = EEncoding::Signed32; return true;
		}
		return false;
	}

	EWaveRead ParseWaveFormat(const FReadAt ReadAt, const FWaveChunks& Chunks, FWaveFormat& Out)
	{
		uint8 Header[WaveExtensibleBytes];
		const int64 Bytes = FMath::Min<int64>(Chunks.FormatBytes, sizeof(Header));
		if (not ReadAt(Chunks.FormatOffset, Header, Bytes))
		{
			return EWaveRead::Invalid;
		}
		uint32 Tag = ReadLittleEndian<uint16>(Header);
		const int32 Bits = ReadLittleEndian<uint16>(Header + WaveBitsOffset);
		int32 ValidBits = Bits;
		if (Tag == WaveExtensible)
		{
			if (Bytes < WaveExtensibleBytes || ReadLittleEndian<uint16>(Header + WaveExtraSizeOffset) < WaveExtensibleBytes - WaveExtraOffset
				|| ReadLittleEndian<uint16>(Header + WaveExtraSizeOffset) > Chunks.FormatBytes - WaveExtraOffset)
			{
				return EWaveRead::Invalid;
			}
			if (FMemory::Memcmp(Header + WaveSubtypeOffset + FourCcBytes, WaveSubtypeTail, sizeof(WaveSubtypeTail)) != 0)
			{
				return EWaveRead::Compressed;
			}
			Tag = ReadLittleEndian<uint32>(Header + WaveSubtypeOffset);
			ValidBits = ReadLittleEndian<uint16>(Header + WaveExtraOffset);
			Out.Format.ChannelMask = ReadLittleEndian<uint32>(Header + WaveMaskOffset);
		}
		const uint32 Rate = ReadLittleEndian<uint32>(Header + WaveRateOffset);
		Out.Format.Rate = Rate <= MaxRate ? static_cast<int32>(Rate) : 0;
		Out.Format.Channels = ReadLittleEndian<uint16>(Header + WaveChannelsOffset);
		if (not Out.Format.GetIsSupported())
		{
			return EWaveRead::Invalid;
		}
		if (Tag != WavePcm && Tag != WaveFloat)
		{
			return EWaveRead::Compressed;
		}
		if (not GetWaveEncoding(Tag, Bits, Out.Encoding) || ValidBits <= 0 || ValidBits > Bits || (Tag == WaveFloat && ValidBits != Bits))
		{
			return EWaveRead::Invalid;
		}
		Out.PaddingBits = Bits - ValidBits;
		Out.FrameBytes = GetBytesPerSample(Out.Encoding) * Out.Format.Channels;
		const uint32 ByteRate = ReadLittleEndian<uint32>(Header + WaveByteRateOffset);
		const uint16 Alignment = ReadLittleEndian<uint16>(Header + WaveAlignmentOffset);
		return Alignment == Out.FrameBytes && ByteRate == Rate * Alignment && Chunks.DataBytes % Alignment == 0
			? EWaveRead::Success : EWaveRead::Invalid;
	}

	bool ReadWaveFrames(const FReadAt ReadAt, const FWaveChunks& Chunks, const FWaveFormat& Wave, FResult& Out)
	{
		const int32 Frames = static_cast<int32>(Chunks.DataBytes / Wave.FrameBytes);
		FConverter Converter(Wave.Format, Out.Samples, Frames);
		Out.bIsCutOff = Frames > Converter.GetSourceLimit();
		const int32 Wanted = FMath::Min(Frames, Converter.GetSourceLimit());
		TArray<uint8> Block;
		Block.SetNumUninitialized(FMath::Min(Wanted, BlockFrames) * Wave.FrameBytes);
		for (int32 Frame = 0; Frame < Wanted;)
		{
			const int32 Count = FMath::Min(Wanted - Frame, BlockFrames);
			const int64 Offset = Chunks.DataOffset + static_cast<int64>(Frame) * Wave.FrameBytes;
			if (not ReadAt(Offset, Block.GetData(), Count * Wave.FrameBytes))
			{
				return false;
			}
			Converter.AppendPcm(Block.GetData(), Count, Wave.Encoding, Wave.PaddingBits);
			Frame += Count;
		}
		Converter.Finish();
		return true;
	}

	EWaveRead ReadWave(const FReadAt ReadAt, const int64 Bytes, FResult& Out)
	{
		Out = FResult();
		FWaveChunks Chunks;
		FWaveFormat Wave;
		const EWaveRead Format = LocateWaveChunks(ReadAt, Bytes, Chunks) ? ParseWaveFormat(ReadAt, Chunks, Wave) : EWaveRead::Invalid;
		if (Format == EWaveRead::Compressed)
		{
			Out = Failure(LOCTEXT("CompressedWave", "This WAV uses a different audio format."));
			return Format;
		}
		if (Format == EWaveRead::Success && ReadWaveFrames(ReadAt, Chunks, Wave, Out))
		{
			return EWaveRead::Success;
		}
		Out = Failure(LOCTEXT("InvalidWave", "This WAV is damaged or uses an unsupported format."));
		return EWaveRead::Invalid;
	}
}

namespace WorldBuilderSoundReaderPrivate
{
#if WITH_OGGVORBIS
	constexpr int32 OggHeaderBytes = 27;
	constexpr int32 OggTypeOffset = 5;
	constexpr int32 OggGranuleOffset = 6;
	constexpr int32 OggSerialOffset = 14;
	constexpr int32 OggSequenceOffset = 18;
	constexpr int32 OggCrcOffset = 22;
	constexpr int32 OggSegmentsOffset = 26;
	constexpr int32 OggMaxSegments = 255;
	constexpr uint8 OggContinued = 1u << 0;
	constexpr uint8 OggBegin = 1u << 1;
	constexpr uint8 OggEnd = 1u << 2;
	constexpr uint32 OggCrcPolynomial = 0x04c11db7u;
	constexpr uint32 OggCrcTopBit = 0x80000000u;
	constexpr int32 OggCrcTableSize = 256;
	constexpr int32 OggCrcShift = 24;
	constexpr int64 VorbisMaxPacketFrames = 4096;
	constexpr int64 OggMaxPageFrames = OggMaxSegments * VorbisMaxPacketFrames;
	constexpr int32 VorbisIdBytes = 30;
	constexpr int32 VorbisChannelsOffset = 11;
	constexpr int32 VorbisRateOffset = 12;

	struct FOggPage
	{
		int32 HeaderBytes = 0;
		int32 Bytes = 0;
		uint32 Serial = 0;
		uint32 Sequence = 0;
		uint64 Granule = 0;
		uint8 Flags = 0;
		bool bContinues = false;
	};

	struct FOggSound
	{
		FFormat Format;
		int64 Bytes = 0;
		int64 LastHeader = 0;
		uint64 Granule = 0;
		bool bHasEnd = false;
	};

	struct FOggCrcTable
	{
		uint32 Values[OggCrcTableSize] = {};

		constexpr FOggCrcTable()
		{
			for (uint32 Index = 0; Index < OggCrcTableSize; ++Index)
			{
				uint32 Value = Index << OggCrcShift;
				for (int32 Bit = 0; Bit < ByteBits; ++Bit)
				{
					Value = (Value << 1) ^ ((Value & OggCrcTopBit) != 0 ? OggCrcPolynomial : 0u);
				}
				Values[Index] = Value;
			}
		}
	};

	uint32 GetOggCrc(const uint8* Page, const int64 Bytes)
	{
		static constexpr FOggCrcTable Table;
		uint32 Crc = 0;
		for (int64 Index = 0; Index < Bytes; ++Index)
		{
			const uint8 Byte = Index >= OggCrcOffset && Index < OggCrcOffset + sizeof(Crc) ? 0 : Page[Index];
			Crc = (Crc << ByteBits) ^ Table.Values[(Crc >> OggCrcShift) ^ Byte];
		}
		return Crc;
	}

	bool ReadOggPage(const FReadAt ReadAt, const int64 Offset, const int64 Remaining, FOggPage& OutPage)
	{
		uint8 Header[OggHeaderBytes];
		if (Remaining < OggHeaderBytes || not ReadAt(Offset, Header, sizeof(Header))
			|| not HasSignature(Header, sizeof(Header), "OggS") || Header[FourCcBytes] != 0)
		{
			return false;
		}
		const int32 SegmentCount = Header[OggSegmentsOffset];
		uint8 Segments[OggMaxSegments];
		OutPage.HeaderBytes = OggHeaderBytes + SegmentCount;
		OutPage.Bytes = OutPage.HeaderBytes;
		if (SegmentCount == 0 || Remaining < OutPage.HeaderBytes || not ReadAt(Offset + OggHeaderBytes, Segments, SegmentCount))
		{
			return false;
		}
		for (int32 Segment = 0; Segment < SegmentCount; ++Segment)
		{
			OutPage.Bytes += Segments[Segment];
		}
		OutPage.bContinues = Segments[SegmentCount - 1] == OggMaxSegments;
		OutPage.Granule = ReadLittleEndian<uint64>(Header + OggGranuleOffset);
		OutPage.Serial = ReadLittleEndian<uint32>(Header + OggSerialOffset);
		OutPage.Sequence = ReadLittleEndian<uint32>(Header + OggSequenceOffset);
		OutPage.Flags = Header[OggTypeOffset];
		return OutPage.Bytes <= Remaining && (OutPage.Flags & ~(OggContinued | OggBegin | OggEnd)) == 0;
	}

	bool ReadVorbisFormat(const FReadAt ReadAt, const int64 Start, const FOggPage& Page, FFormat& OutFormat)
	{
		uint8 Id[VorbisIdBytes];
		if (Page.Flags != OggBegin || Page.Bytes - Page.HeaderBytes != sizeof(Id) || not ReadAt(Start + Page.HeaderBytes, Id, sizeof(Id))
			|| not HasSignature(Id, sizeof(Id), "\x01vorbis"))
		{
			return false;
		}
		const uint32 Rate = ReadLittleEndian<uint32>(Id + VorbisRateOffset);
		OutFormat.Rate = Rate <= MaxRate ? static_cast<int32>(Rate) : 0;
		OutFormat.Channels = Id[VorbisChannelsOffset];
		OutFormat.bVorbisOrder = true;
		return OutFormat.GetIsSupported();
	}

	bool GetOggPrefix(const FReadAt ReadAt, const int64 Start, const int64 FileBytes, const int32 RemainingTargetFrames, FOggSound& Out)
	{
		FOggPage Page;
		const int64 Available = FileBytes - Start;
		if (not ReadOggPage(ReadAt, Start, Available, Page) || not ReadVorbisFormat(ReadAt, Start, Page, Out.Format))
		{
			return false;
		}
		const uint32 Serial = Page.Serial;
		const uint64 Limit = DivideAndRoundUp(static_cast<int64>(RemainingTargetFrames) * Out.Format.Rate, TargetRate);
		bool bContinued = false;
		for (uint32 Sequence = 0; Out.Bytes < Available; ++Sequence)
		{
			if (not ReadOggPage(ReadAt, Start + Out.Bytes, Available - Out.Bytes, Page) || Page.Serial != Serial || Page.Sequence != Sequence
				|| ((Page.Flags & OggContinued) != 0) != bContinued || ((Page.Flags & OggBegin) != 0) != (Sequence == 0))
			{
				return false;
			}
			if (Page.Granule != MAX_uint64)
			{
				if (Page.Granule < Out.Granule || Page.Granule - Out.Granule > OggMaxPageFrames)
				{
					return false;
				}
				Out.Granule = Page.Granule;
			}
			bContinued = Page.bContinues;
			Out.LastHeader = Out.Bytes;
			Out.Bytes += Page.Bytes;
			Out.bHasEnd = (Page.Flags & OggEnd) != 0;
			if (Out.bHasEnd)
			{
				return not bContinued && Page.Granule != MAX_uint64 && Out.Granule > 0;
			}
			if (Out.Granule > Limit)
			{
				return true;
			}
		}
		return false;
	}

	bool CheckOggPages(const TArray<uint8>& Data)
	{
		const auto ReadAt = [&Data](const int64 Offset, uint8* Out, const int64 Bytes)
		{
			FMemory::Memcpy(Out, Data.GetData() + Offset, Bytes);
			return true;
		};
		for (int64 Offset = 0; Offset < Data.Num();)
		{
			FOggPage Page;
			const uint8* Header = Data.GetData() + Offset;
			if (not ReadOggPage(ReadAt, Offset, Data.Num() - Offset, Page)
				|| ReadLittleEndian<uint32>(Header + OggCrcOffset) != GetOggCrc(Header, Page.Bytes))
			{
				return false;
			}
			Offset += Page.Bytes;
		}
		return true;
	}

	void EndOggPrefix(TArray<uint8>& Data, const FOggSound& Sound)
	{
		// The decoder needs a seekable end page to measure the prefix.
		uint8* Page = Data.GetData() + Sound.LastHeader;
		Page[OggTypeOffset] |= OggEnd;
		const uint32 Crc = GetOggCrc(Page, Sound.Bytes - Sound.LastHeader);
		for (int32 Byte = 0; Byte < static_cast<int32>(sizeof(Crc)); ++Byte)
		{
			Page[OggCrcOffset + Byte] = static_cast<uint8>(Crc >> (Byte * ByteBits));
		}
	}

	bool ReadVorbisFrames(FVorbisAudioInfo& Decoder, const FOggSound& Sound, const int32 Frames, FResult& Out)
	{
		const int32 FrameBytes = Sound.Format.Channels * sizeof(int16);
		FConverter Converter(Sound.Format, Out.Samples, Out.Samples.Samples.IsEmpty() ? Frames : 0);
		Out.bIsCutOff = Frames > Converter.GetSourceLimit();
		const int32 Wanted = FMath::Min(Frames, Converter.GetSourceLimit());
		if (not Sound.bHasEnd && not Out.bIsCutOff)
		{
			return false;
		}
		TArray<uint8> Block;
		Block.SetNumUninitialized((BlockFrames + 1) * FrameBytes);
		for (int32 Frame = 0; Frame < Wanted;)
		{
			const int32 Count = FMath::Min(Wanted - Frame, BlockFrames);
			// Asking for one extra frame at the real end lets us detect early or missing EOF.
			const bool bExpectEnd = not Out.bIsCutOff && Frame + Count == Wanted;
			const bool bAtEnd = Decoder.ReadCompressedData(Block.GetData(), false, (Count + bExpectEnd) * FrameBytes);
			if (bAtEnd != bExpectEnd)
			{
				return false;
			}
			Converter.AppendPcm(Block.GetData(), Count, EEncoding::Signed16);
			Frame += Count;
		}
		Converter.Finish();
		return true;
	}

	bool DecodeOggSegment(const FReadAt ReadAt, const int64 Start, const FOggSound& Sound, FResult& Out)
	{
		TArray<uint8> Data;
		Data.SetNumUninitialized(static_cast<int32>(Sound.Bytes));
		if (not ReadAt(Start, Data.GetData(), Sound.Bytes) || not CheckOggPages(Data))
		{
			return false;
		}
		if (not Sound.bHasEnd)
		{
			EndOggPrefix(Data, Sound);
		}
		static const bool bLoaded = []
		{
			LoadVorbisLibraries();
			return true;
		}();
		(void)bLoaded;
		FVorbisAudioInfo Decoder;
		FSoundQualityInfo Quality = {};
		if (not Decoder.ReadCompressedInfo(Data.GetData(), Data.Num(), &Quality) || Quality.SampleRate != Sound.Format.Rate
			|| Quality.NumChannels != Sound.Format.Channels)
		{
			return false;
		}
		const uint32 FrameBytes = Sound.Format.Channels * sizeof(int16);
		const uint32 Frames = Quality.SampleDataSize / FrameBytes;
		return Frames > 0 && Frames <= Sound.Granule && Quality.SampleDataSize % FrameBytes == 0
			&& ReadVorbisFrames(Decoder, Sound, static_cast<int32>(Frames), Out);
	}

	bool DecodeOgg(const FReadAt ReadAt, const int64 FileBytes, FResult& Out)
	{
		for (int64 Start = 0; Start < FileBytes && not Out.bIsCutOff;)
		{
			const int32 Remaining = TargetFrames - Out.Samples.GetFrames();
			if (Remaining == 0)
			{
				Out.bIsCutOff = true;
				break;
			}
			FOggSound Segment;
			if (not GetOggPrefix(ReadAt, Start, FileBytes, Remaining, Segment) || not DecodeOggSegment(ReadAt, Start, Segment, Out))
			{
				return false;
			}
			Start += Segment.Bytes;
		}
		return not Out.Samples.Samples.IsEmpty();
	}
#endif

	FResult ReadOgg(const FReadAt ReadAt, const int64 FileBytes)
	{
#if WITH_OGGVORBIS
		FResult Result;
		if (DecodeOgg(ReadAt, FileBytes, Result))
		{
			return Result;
		}
		return Failure(LOCTEXT("BadOgg", "This Ogg file is damaged or is not Vorbis audio."));
#else
		(void)ReadAt;
		(void)FileBytes;
		return Failure(LOCTEXT("NoVorbis", "Ogg Vorbis is unavailable on this device."));
#endif
	}

	EWindowsAudioType FindWindowsAudioType(const uint8* Header, const int64 Bytes)
	{
		constexpr int32 BoxTypeOffset = 4;
		constexpr uint8 SyncStart = 0xff;
		constexpr uint8 AacSyncMask = 0xf6;
		constexpr uint8 AacSync = 0xf0;
		constexpr uint8 MpegSyncMask = 0xe0;
		if (HasSignature(Header, Bytes, "fLaC"))
		{
			return EWindowsAudioType::Flac;
		}
		if (Bytes >= BoxTypeOffset && HasSignature(Header + BoxTypeOffset, Bytes - BoxTypeOffset, "ftyp"))
		{
			return EWindowsAudioType::Mp4;
		}
		if (HasSignature(Header, Bytes, "\x30\x26\xb2\x75\x8e\x66\xcf\x11\xa6\xd9\x00\xaa\x00\x62\xce\x6c"))
		{
			return EWindowsAudioType::Wma;
		}
		if (Bytes >= 2 && Header[0] == SyncStart && (Header[1] & AacSyncMask) == AacSync)
		{
			return EWindowsAudioType::Aac;
		}
		if (HasSignature(Header, Bytes, "ID3") || (Bytes >= 2 && Header[0] == SyncStart && (Header[1] & MpegSyncMask) == MpegSyncMask))
		{
			return EWindowsAudioType::Mp3;
		}
		return EWindowsAudioType::Unknown;
	}

	FResult ReadFile(const FString& FilePath, IFileHandle& File, const int64 FileBytes)
	{
		constexpr int32 SniffBytes = 16;
		uint8 Header[SniffBytes];
		const int64 Bytes = FMath::Min<int64>(FileBytes, sizeof(Header));
		if (not File.Read(Header, Bytes))
		{
			return Failure(LOCTEXT("ReadFailed", "This file could not be read."));
		}
		const auto ReadAt = [&File](const int64 Offset, uint8* Out, const int64 Count)
		{
			return (File.Tell() == Offset || File.Seek(Offset)) && File.Read(Out, Count);
		};
		if (HasSignature(Header, Bytes, "OggS"))
		{
			return ReadOgg(ReadAt, FileBytes);
		}
		if (HasSignature(Header, Bytes, "RIFF")
			&& (Bytes < RiffHeaderBytes || HasSignature(Header + RiffFormOffset, Bytes - RiffFormOffset, "WAVE")))
		{
			FResult Result;
			if (ReadWave(ReadAt, FileBytes, Result) != EWaveRead::Compressed)
			{
				return Result;
			}
			return ReadWithWindows(FilePath, EWindowsAudioType::Wave);
		}
		return ReadWithWindows(FilePath, FindWindowsAudioType(Header, Bytes));
	}
}

namespace WorldBuilderSoundReader
{
	const TArray<FString>& GetExtensions()
	{
		static const TArray<FString> Extensions =
		{
			TEXT("wav"), TEXT("mp3"), TEXT("ogg"), TEXT("flac"), TEXT("m4a"), TEXT("aac"), TEXT("wma")
		};
		return Extensions;
	}

	bool GetCanRead(const FString& FilePath)
	{
		return GetExtensions().Contains(FPaths::GetExtension(FilePath));
	}

	FResult Read(const FString& FilePath)
	{
		using namespace WorldBuilderSoundReaderPrivate;
		IPlatformFile& Platform = FPlatformFileManager::Get().GetPlatformFile();
		if (Platform.DirectoryExists(*FilePath))
		{
			return Failure(LOCTEXT("Folder", "Choose a sound file instead of a folder."));
		}
		if (not Platform.FileExists(*FilePath))
		{
			return Failure(LOCTEXT("Missing", "This file was not found."));
		}
		const TUniquePtr<IFileHandle> File(Platform.OpenRead(*FilePath));
		if (not File)
		{
			return Failure(LOCTEXT("OpenFailed", "This file could not be opened."));
		}
		const int64 Bytes = File->Size();
		if (Bytes <= 0)
		{
			return Failure(Bytes == 0 ? LOCTEXT("Empty", "This file is empty.") : LOCTEXT("UnknownSize", "This file could not be read."));
		}
		if (Bytes > MaxFileBytes)
		{
			return Failure(LOCTEXT("TooLarge", "This file is over 400 MB."));
		}
		return ReadFile(FilePath, *File, Bytes);
	}

	FWorldBuilderSamples Convert(const TArray<float>& Interleaved, const int32 Channels, const int32 Rate)
	{
		using namespace WorldBuilderSoundReaderPrivate;
		FWorldBuilderSamples Out;
		const FFormat Format{Rate, Channels};
		if (not Format.GetIsSupported() || Interleaved.IsEmpty() || Interleaved.Num() % Channels != 0)
		{
			return Out;
		}
		const int32 Frames = Interleaved.Num() / Channels;
		FConverter Converter(Format, Out, Frames);
		const int32 Wanted = FMath::Min(Frames, Converter.GetSourceLimit());
		for (int32 Frame = 0; Frame < Wanted;)
		{
			const int32 Count = FMath::Min(Wanted - Frame, BlockFrames);
			Converter.AppendFloat(Interleaved.GetData() + Frame * Channels, Count);
			Frame += Count;
		}
		Converter.Finish();
		return Out;
	}

	bool ReadWav(const TArray<uint8>& File, FResult& OutResult)
	{
		using namespace WorldBuilderSoundReaderPrivate;
		if (File.Num() > MaxFileBytes)
		{
			OutResult = Failure(LOCTEXT("TooLarge", "This file is over 400 MB."));
			return false;
		}
		return ReadWave([&File](const int64 Offset, uint8* Out, const int64 Bytes)
		{
			FMemory::Memcpy(Out, File.GetData() + Offset, Bytes);
			return true;
		}, File.Num(), OutResult) == EWaveRead::Success;
	}
}

#undef LOCTEXT_NAMESPACE
