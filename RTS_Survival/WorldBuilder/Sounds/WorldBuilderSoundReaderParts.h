// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "WorldBuilderSoundReader.h"

namespace WorldBuilderSoundReaderParts
{
	inline constexpr int32 MinRate = 4000;
	inline constexpr int32 MaxRate = 192000;
	inline constexpr int32 MaxInputChannels = 8;
	inline constexpr int32 BlockFrames = 4096;

	enum class EEncoding : uint8
	{
		Unsigned8,
		Signed16,
		Signed24,
		Signed32,
		Float32,
		Float64
	};

	enum class EWindowsAudioType : uint8
	{
		Unknown,
		Wave,
		Flac,
		Mp4,
		Wma,
		Aac,
		Mp3
	};

	/** Keeps the source layout until the channels have been mixed. */
	struct FFormat
	{
		int32 Rate = 0;
		int32 Channels = 0;
		uint32 ChannelMask = 0;
		bool bVorbisOrder = false;

		bool GetIsSupported() const;
		bool operator==(const FFormat& Other) const = default;
	};

	/** Keeps only the input near the filter and appends the finished frames to the import. */
	class FConverter
	{
	public:
		/**
		 * @param Format A supported source layout.
		 * @param Out The import so far, which may contain a previous segment at a different rate.
		 * @param KnownFrames A checked frame count for reserving the result, or zero when unknown.
		 */
		FConverter(const FFormat& Format, FWorldBuilderSamples& Out, int32 KnownFrames = 0);

		/** A block of at most BlockFrames. @return Whether there was room for the whole block. */
		bool AppendFloat(const float* Interleaved, int32 Frames);

		/**
		 * @brief Allows a decoder to submit a buffer without unpacking samples past the import limit.
		 * @param Data Interleaved little-endian samples.
		 * @param Frames Complete frames available at Data.
		 * @param Encoding How each sample is stored.
		 * @param PaddingBits Low bits outside the valid precision of integer samples.
		 * @return Whether there was room for the whole buffer.
		 */
		bool AppendPcm(const uint8* Data, int32 Frames, EEncoding Encoding, int32 PaddingBits = 0);
		void Finish();
		int32 GetSourceLimit() const { return M_SourceLimit; }

	private:
		void Mix(const float* Frame, float& Left, float& Right) const;
		void AppendAtTargetRate(const float* Interleaved, int32 Frames);
		void AppendForResampling(const float* Interleaved, int32 Frames);
		void ResampleTo(int32 End);
		int32 GetTargetFrames(int32 SourceFrames) const;

		FWorldBuilderSamples& M_Out;
		const FFormat M_Format;
		const int32 M_FirstOutputFrame;
		const int32 M_SourceLimit;
		float M_LeftWeights[MaxInputChannels] = {};
		float M_RightWeights[MaxInputChannels] = {};
		TArray<float> M_Pcm;

		// Global frame positions let the filter cross block boundaries without losing its phase.
		struct FResampling
		{
			int32 HalfWidth = 0;
			int32 BufferFirst = 0;
			int32 Produced = 0;
			TArray<float> Kernel;
			TArray<float> Left;
			TArray<float> Right;
		};
		FResampling M_Filter;
		int32 M_Received = 0;
	};

	int32 GetBytesPerSample(EEncoding Encoding);

	/** @param Type Helps Windows resolve files that were renamed. */
	WorldBuilderSoundReader::FResult ReadWithWindows(const FString& FilePath, EWindowsAudioType Type);
	TArray<FString> ChooseWindowsSounds(const void* Owner);
}
