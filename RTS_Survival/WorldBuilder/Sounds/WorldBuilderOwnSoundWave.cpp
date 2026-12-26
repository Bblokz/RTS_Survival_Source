// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderOwnSoundWave.h"

#include "AudioDecompress.h"
#include "Sound/SoundClass.h"
#include "WorldBuilderSoundCodec.h"
#include "WorldBuilderSoundFinder.h"

namespace WorldBuilderOwnSoundWavePrivate
{
	constexpr int32 SampleBytes = sizeof(int16);
	constexpr int32 MaxSamples = MONO_PCM_BUFFER_SAMPLES * WorldBuilderOwnSoundLimits::MaxChannels;
}

UWorldBuilderOwnSoundWave* UWorldBuilderOwnSoundWave::Make(UObject* const Outer, const FWorldBuilderOwnSound& Sound, const float FromSeconds)
{
	using namespace WorldBuilderOwnSoundWavePrivate;
	if (not IsValid(Outer) || not FMath::IsFinite(FromSeconds) || FromSeconds < 0.f
		|| not Sound.Data || FromSeconds >= Sound.GetSeconds() || not Sound.Data->GetIsGood())
	{
		return nullptr;
	}
	constexpr int32 Rate = WorldBuilderOwnSoundLimits::SampleRate;
	const int32 StartFrame = FMath::Min(FMath::RoundToInt32(static_cast<double>(FromSeconds) * Rate), Sound.Data->SampleCount - 1);
	const TSharedRef<FWorldBuilderSoundDecoder, ESPMode::ThreadSafe> Decoder =
		MakeShared<FWorldBuilderSoundDecoder, ESPMode::ThreadSafe>(Sound.Data);
	if (Decoder->GetChannels() <= 0)
	{
		return nullptr;
	}
	if (StartFrame > 0)
	{
		Decoder->SeekTo(StartFrame);
	}
	USoundClass* const SoundClass = WorldBuilderSoundFinder::GetSoundClass(Sound.Track);
	UWorldBuilderOwnSoundWave* const Wave = NewObject<UWorldBuilderOwnSoundWave>(Outer);
	Wave->M_Decoder = Decoder;
	Wave->SetSampleRate(Rate);
	Wave->NumChannels = Sound.Data->Channels;
	Wave->Duration = static_cast<float>(Sound.Data->SampleCount - StartFrame) / Rate;
	Wave->SampleByteSize = SampleBytes;
	Wave->NumSamplesToGeneratePerCallback = MONO_PCM_BUFFER_SAMPLES * Wave->NumChannels;
	Wave->bLooping = false;
	Wave->bCanProcessAsync = true;
	Wave->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
	Wave->SoundClassObject = SoundClass;
	return Wave;
}

int32 UWorldBuilderOwnSoundWave::OnGeneratePCMAudio(TArray<uint8>& OutAudio, const int32 NumSamples)
{
	using namespace WorldBuilderOwnSoundWavePrivate;
	// The mixer joins the generation task before destroying the wave and its decoder.
	if (not M_Decoder || NumSamples <= 0 || NumSamples > MaxSamples)
	{
		OutAudio.Reset();
		return 0;
	}
	const int32 Channels = M_Decoder->GetChannels();
	if (Channels <= 0)
	{
		OutAudio.Reset();
		return 0;
	}
	const int32 Frames = NumSamples / Channels;
	const int32 Samples = Frames * Channels;
	OutAudio.SetNumUninitialized(Samples * SampleBytes, EAllowShrinking::No);
	if (Frames == 0)
	{
		return 0;
	}
	int16* const PCM = reinterpret_cast<int16*>(OutAudio.GetData());
	const int32 Written = M_Decoder->Read(PCM, Frames) * Channels;
	if (Written < Samples)
	{
		FMemory::Memzero(PCM + Written, (Samples - Written) * SampleBytes);
	}
	return Samples;
}
