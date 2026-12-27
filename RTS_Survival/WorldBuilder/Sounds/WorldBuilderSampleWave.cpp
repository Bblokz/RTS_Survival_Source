// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSampleWave.h"

#include "AudioDecompress.h"
#include "Sound/SoundClass.h"
#include "WorldBuilderSoundCodec.h"
#include "WorldBuilderSoundEdit.h"
#include "WorldBuilderSoundFinder.h"

namespace WorldBuilderSampleWavePrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr int32 SampleBytes = sizeof(int16);
	constexpr int32 Rate = SampleRate;
	constexpr int32 MaxSamples = MONO_PCM_BUFFER_SAMPLES * MaxChannels;
	constexpr int32 MillisecondsPerSecond = 1000;
	constexpr int32 CutFadeMilliseconds = 5;
	constexpr int32 CutFadeFrames = SampleRate * CutFadeMilliseconds / MillisecondsPerSecond;

	int32 GetFadeFrames(const float Seconds, const int32 Frames, const bool bProtectCut)
	{
		const double Wanted = FMath::IsFinite(Seconds) ? static_cast<double>(Seconds) * SampleRate : 0.0;
		const double Minimum = bProtectCut ? CutFadeFrames : 0.0;
		return FMath::RoundToInt(FMath::Min(FMath::Max(Wanted, Minimum), static_cast<double>(Frames)));
	}
}

UWorldBuilderSampleWave* UWorldBuilderSampleWave::Make(UObject* const Outer,
                                                      const TSharedPtr<const FWorldBuilderSamples, ESPMode::ThreadSafe>& Samples,
                                                      const FWorldBuilderImportSettings& Settings, const float Gain, const int32 FromFrame,
                                                      const bool bProtectCut)
{
	using namespace WorldBuilderSampleWavePrivate;
	if (not IsValid(Outer) || not Samples || Samples->Channels <= 0 || Samples->Channels > MaxChannels)
	{
		return nullptr;
	}
	FWorldBuilderSampleRange Range{FMath::Clamp(Settings.Range.Start, 0, Samples->GetFrames()),
		FMath::Clamp(Settings.Range.End, 0, Samples->GetFrames())};
	int32 First = FMath::Max(Range.Start, FromFrame);
	if (First >= Range.End)
	{
		return nullptr;
	}

	USoundClass* const SoundClass = WorldBuilderSoundFinder::GetSoundClass(Settings.Track);
	UWorldBuilderSampleWave* const Wave = NewObject<UWorldBuilderSampleWave>(Outer);
	// A voice goes into the map with one channel, so it has to sound like that here too.
	const bool bIsMixed = Settings.Track == EWorldBuilderFilmTrack::Voice && Samples->Channels > 1;
	Wave->M_Samples = Samples;
	if (bIsMixed)
	{
		// Only the chosen part, as when it is packed: the rest of a long recording takes time and can call for another mix.
		Wave->M_Samples = MakeShared<FWorldBuilderSamples, ESPMode::ThreadSafe>(
			WorldBuilderSoundCodec::MixToMono(WorldBuilderSoundEdit::Cut(*Samples, Range)));
		First -= Range.Start;
		Range = {0, Range.Num()};
	}
	Wave->M_Range = Range;
	Wave->M_Frame = First;
	Wave->M_Gain = FMath::IsFinite(Gain) ? FMath::Max(0.f, Gain) : 1.f;
	Wave->M_FadeInFrames = GetFadeFrames(Settings.FadeIn, Range.Num(), bProtectCut);
	Wave->M_FadeOutFrames = GetFadeFrames(Settings.FadeOut, Range.Num(), bProtectCut);
	Wave->NumChannels = Wave->M_Samples->Channels;
	Wave->SetSampleRate(Rate);
	Wave->Duration = static_cast<float>(Range.End - First) / Rate;
	Wave->SampleByteSize = SampleBytes;
	Wave->NumSamplesToGeneratePerCallback = MONO_PCM_BUFFER_SAMPLES * Wave->NumChannels;
	Wave->bLooping = false;
	Wave->bCanProcessAsync = true;
	Wave->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
	Wave->SoundClassObject = SoundClass;
	return Wave;
}

int16 UWorldBuilderSampleWave::GetPreviewSample(const int16 Sample, const int32 Frame) const
{
	const auto ToPcm = [](const double Value)
	{
		return static_cast<int16>(FMath::RoundToInt(FMath::Clamp(Value, static_cast<double>(MIN_int16), static_cast<double>(MAX_int16))));
	};
	int16 Heard = ToPcm(static_cast<double>(Sample) * M_Gain);
	const int32 FromStart = Frame - M_Range.Start;
	const int32 FromEnd = M_Range.End - Frame - 1;
	if (FromStart < M_FadeInFrames)
	{
		Heard = ToPcm(Heard * (static_cast<double>(FromStart) / FMath::Max(1, M_FadeInFrames - 1)));
	}
	if (FromEnd < M_FadeOutFrames)
	{
		Heard = ToPcm(Heard * (static_cast<double>(FromEnd) / FMath::Max(1, M_FadeOutFrames - 1)));
	}
	return Heard;
}

int32 UWorldBuilderSampleWave::OnGeneratePCMAudio(TArray<uint8>& OutAudio, const int32 NumSamples)
{
	using namespace WorldBuilderSampleWavePrivate;
	// The mixer joins the generation task before destroying the wave and its samples.
	if (not M_Samples || NumSamples <= 0 || NumSamples > MaxSamples)
	{
		OutAudio.Reset();
		return 0;
	}
	const int32 Channels = M_Samples->Channels;
	const int32 Frames = NumSamples / Channels;
	const int32 Count = Frames * Channels;
	OutAudio.SetNumUninitialized(Count * SampleBytes, EAllowShrinking::No);
	if (Frames == 0)
	{
		return 0;
	}
	int16* const Pcm = reinterpret_cast<int16*>(OutAudio.GetData());
	const int32 ReadFrames = FMath::Min(Frames, M_Range.End - M_Frame);
	for (int32 Frame = 0; Frame < ReadFrames; ++Frame)
	{
		for (int32 Channel = 0; Channel < Channels; ++Channel)
		{
			const int32 Source = (M_Frame + Frame) * Channels + Channel;
			Pcm[Frame * Channels + Channel] = GetPreviewSample(M_Samples->Samples[Source], M_Frame + Frame);
		}
	}
	const int32 Written = ReadFrames * Channels;
	if (Written < Count)
	{
		FMemory::Memzero(Pcm + Written, (Count - Written) * SampleBytes);
	}
	M_Frame += ReadFrames;
	return Count;
}
