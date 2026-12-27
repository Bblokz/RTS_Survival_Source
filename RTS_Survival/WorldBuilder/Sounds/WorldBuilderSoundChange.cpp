// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSoundChange.h"

#include "Async/Async.h"
#include "WorldBuilderSoundCodec.h"
#include "WorldBuilderSoundEdit.h"
#include "WorldBuilderSoundReader.h"

#define LOCTEXT_NAMESPACE "WorldBuilderSoundChange"

namespace WorldBuilderSoundChangePrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr int32 MinFrames = static_cast<int32>(MinSeconds * SampleRate);
	constexpr int32 MaxFrames = static_cast<int32>(MaxSeconds * SampleRate);
	constexpr int32 PeakBlockFrames = 256;

	TArray<uint16> MakePeakBlocks(const FWorldBuilderSamples& Samples)
	{
		const int32 BlockSamples = PeakBlockFrames * Samples.Channels;
		TArray<uint16> Peaks;
		Peaks.Reserve(FMath::DivideAndRoundUp(Samples.Samples.Num(), BlockSamples));
		for (int32 Start = 0; Start < Samples.Samples.Num(); Start += BlockSamples)
		{
			const int32 End = FMath::Min(Start + BlockSamples, Samples.Samples.Num());
			int32 Peak = 0;
			for (int32 Index = Start; Index < End; ++Index)
			{
				Peak = FMath::Max(Peak, FMath::Abs(static_cast<int32>(Samples.Samples[Index])));
			}
			Peaks.Add(static_cast<uint16>(Peak));
		}
		return Peaks;
	}

	float FiniteOr(const float Value, const float Fallback)
	{
		return FMath::IsFinite(Value) ? Value : Fallback;
	}

	bool FitsOrigin(const WorldBuilderSoundReader::FResult& File, const FWorldBuilderSampleRange& Range, const int32 PackedFrames)
	{
		const FWorldBuilderSamples& Samples = File.Samples;
		return File.Error.IsEmpty() && not File.bIsCutOff && Samples.Channels > 0 && Samples.Channels <= MaxChannels
			&& Samples.Samples.Num() % Samples.Channels == 0 && Samples.GetFrames() <= MaxFrames
			&& Range.Start >= 0 && Range.End <= Samples.GetFrames() && Range.Start < Range.End && Range.Num() == PackedFrames;
	}

	FWorldBuilderSamples Unpack(const FWorldBuilderSoundDataPtr& Data)
	{
		FWorldBuilderSoundDecoder Decoder(Data);
		FWorldBuilderSamples Samples;
		Samples.Channels = Decoder.GetChannels();
		if (Samples.Channels <= 0)
		{
			return {};
		}
		Samples.Samples.SetNumUninitialized(Data->SampleCount * Samples.Channels);
		if (Decoder.Read(Samples.Samples.GetData(), Data->SampleCount) != Data->SampleCount)
		{
			return {};
		}
		return Samples;
	}

	void LimitSettings(FWorldBuilderImportSettings& Settings, const int32 Frames, const bool bHasFile)
	{
		Settings.Range.Start = FMath::Clamp(Settings.Range.Start, 0, Frames - MinFrames);
		Settings.Range.End = FMath::Clamp(Settings.Range.End, Settings.Range.Start + MinFrames, Frames);
		const float Seconds = static_cast<float>(Settings.Range.Num()) / SampleRate;
		constexpr float MaxFade = WorldBuilderFilmLimits::MaxFadeSeconds;
		Settings.FadeIn = FMath::Clamp(FiniteOr(Settings.FadeIn, 0.f), 0.f, FMath::Min(Seconds, MaxFade));
		Settings.FadeOut = FMath::Clamp(FiniteOr(Settings.FadeOut, 0.f), 0.f, FMath::Min(Seconds - Settings.FadeIn, MaxFade));
		Settings.Volume = FMath::Clamp(FiniteOr(Settings.Volume, 1.f), 0.f, WorldBuilderFilmLimits::MaxVolume);
		Settings.bIsLikeGame = bHasFile && Settings.bIsLikeGame;
		if (Settings.Track != EWorldBuilderFilmTrack::Voice && Settings.Track != EWorldBuilderFilmTrack::Music)
		{
			Settings.Track = EWorldBuilderFilmTrack::Sound;
		}
	}

	void ApplyMetadata(FWorldBuilderOwnSound& Sound, const FWorldBuilderImportSettings& Settings)
	{
		Sound.Name = Settings.Name;
		Sound.Track = Settings.Track;
		Sound.Volume = Settings.Volume;
		WorldBuilderOwnSounds::KeepInLimits(Sound);
	}

	FWorldBuilderOwnSound Pack(const FWorldBuilderSamples& Samples, const FWorldBuilderImportSettings& Settings)
	{
		FWorldBuilderSamples Cut = WorldBuilderSoundEdit::Cut(Samples, Settings.Range);
		if (Settings.bIsLikeGame)
		{
			WorldBuilderSoundEdit::Amplify(Cut, WorldBuilderSoundEdit::GetGainLikeGame(Cut, Settings.Track));
		}
		WorldBuilderSoundEdit::Fade(Cut, Settings.FadeIn, Settings.FadeOut);
		FWorldBuilderOwnSound Sound;
		Sound.Data = WorldBuilderSoundCodec::Pack(Cut, Settings.Track);
		if (Sound.Data)
		{
			Sound.Id = WorldBuilderOwnSounds::MakeId(*Sound.Data);
			ApplyMetadata(Sound, Settings);
		}
		return Sound;
	}
}

FWorldBuilderSoundChange::FReadResult FWorldBuilderSoundChange::Read(const FWorldBuilderOwnSound& Sound,
                                                                    const TOptional<FWorldBuilderSoundOrigin>& Origin)
{
	using namespace WorldBuilderSoundChangePrivate;
	FReadResult Result;
	if (not Sound.Data || not Sound.Data->GetIsGood() || Sound.Data->GetBytes() > MaxMapBytes)
	{
		return Result;
	}
	FWorldBuilderSamples Samples;
	if (Origin.IsSet() && not Origin->FilePath.IsEmpty())
	{
		WorldBuilderSoundReader::FResult File = WorldBuilderSoundReader::Read(Origin->FilePath);
		const bool bIsSameFile = not Origin->Fingerprint.IsSet() || *Origin->Fingerprint == WorldBuilderSoundEdit::GetFingerprint(File.Samples);
		if (bIsSameFile && FitsOrigin(File, Origin->Settings.Range, Sound.Data->SampleCount))
		{
			Samples = MoveTemp(File.Samples);
			Result.bHasFile = true;
		}
	}
	if (not Result.bHasFile)
	{
		Samples = Unpack(Sound.Data);
	}
	if (Samples.GetFrames() >= MinFrames)
	{
		Result.Peaks = WorldBuilderSoundEdit::MakePeaks(Samples, FWorldBuilderSoundImport::WidePeakCount);
		Result.PeakBlocks = MakePeakBlocks(Samples);
		Result.PeakBlockSize = PeakBlockFrames;
		Result.WithoutSilence = WorldBuilderSoundEdit::FindSound(Samples);
		if (Result.bHasFile && Origin->Settings.bIsLikeGame)
		{
			const FWorldBuilderSamples Cut = WorldBuilderSoundEdit::Cut(Samples, Origin->Settings.Range);
			Result.Gain = WorldBuilderSoundEdit::GetGainLikeGame(Cut, Origin->Settings.Track);
		}
		Result.Samples = MakeShared<FWorldBuilderSamples, ESPMode::ThreadSafe>(MoveTemp(Samples));
	}
	return Result;
}

void FWorldBuilderSoundChange::Begin(const FWorldBuilderOwnSound& Sound, const TOptional<FWorldBuilderSoundOrigin>& Origin)
{
	*this = FWorldBuilderSoundChange();
	M_OriginalSound = Sound;
	WorldBuilderOwnSounds::KeepInLimits(M_OriginalSound);
	M_Origin = Origin;
	M_Settings.Name = M_OriginalSound.Name;
	M_Settings.Track = M_OriginalSound.Track;
	M_Settings.Volume = M_OriginalSound.Volume;
	M_Read = Async(EAsyncExecution::ThreadPool, [Original = M_OriginalSound, Origin]
	{
		return Read(Original, Origin);
	});
}

bool FWorldBuilderSoundChange::TakeRead()
{
	if (not M_Read.IsValid() || not M_Read.IsReady())
	{
		return false;
	}
	FReadResult ReadResult = M_Read.Consume();
	if (not ReadResult.Samples)
	{
		M_Error = LOCTEXT("ReadFailed", "This sound could not be read.");
		return true;
	}

	M_Samples = MoveTemp(ReadResult.Samples);
	M_Peaks = MoveTemp(ReadResult.Peaks);
	M_PeakBlocks = MoveTemp(ReadResult.PeakBlocks);
	M_PeakBlockSize = ReadResult.PeakBlockSize;
	M_WithoutSilence = ReadResult.WithoutSilence;
	bM_HasFile = ReadResult.bHasFile;
	M_StoredSettings = bM_HasFile ? M_Origin->Settings : FWorldBuilderImportSettings();
	if (not bM_HasFile)
	{
		M_StoredSettings.Range.End = M_Samples->GetFrames();
	}
	WorldBuilderSoundChangePrivate::LimitSettings(M_StoredSettings, M_Samples->GetFrames(), bM_HasFile);
	M_Settings.Range = M_StoredSettings.Range;
	M_Settings.FadeIn = M_StoredSettings.FadeIn;
	M_Settings.FadeOut = M_StoredSettings.FadeOut;
	M_Settings.bIsLikeGame = M_StoredSettings.bIsLikeGame;
	if (M_Settings.bIsLikeGame)
	{
		M_GainKey = FGainKey{M_Settings.Range, M_StoredSettings.Track};
		M_Gain = ReadResult.Gain;
	}
	return true;
}

bool FWorldBuilderSoundChange::Update()
{
	const bool bRead = TakeRead();
	const bool bPacked = TakePack();
	const bool bGainChanged = UpdateGain();
	return bRead || bPacked || bGainChanged;
}

void FWorldBuilderSoundChange::Change(const TFunctionRef<void(FWorldBuilderImportSettings&)> Change)
{
	if (not GetIsReady() || bM_IsPacking || M_Result.IsSet())
	{
		return;
	}
	Change(M_Settings);
	WorldBuilderSoundChangePrivate::LimitSettings(M_Settings, M_Samples->GetFrames(), bM_HasFile);
	M_Error = FText::GetEmpty();
}

void FWorldBuilderSoundChange::CutOffSilence()
{
	Change([this](FWorldBuilderImportSettings& Settings)
	{
		Settings.Range = M_WithoutSilence;
	});
}

bool FWorldBuilderSoundChange::UpdateGain()
{
	bool bChanged = false;
	if (M_GainWork.IsValid() && M_GainWork.IsReady())
	{
		M_Gain = M_GainWork.Consume();
		M_GainKey = M_GainWorkKey;
		bChanged = true;
	}
	if (not GetIsReady() || bM_IsPacking || GetIsGainReady() || M_GainWork.IsValid())
	{
		return bChanged;
	}
	M_GainWorkKey = GetWantedGain();
	M_GainWork = Async(EAsyncExecution::ThreadPool, [Samples = M_Samples, Key = M_GainWorkKey]
	{
		const FWorldBuilderSamples Cut = WorldBuilderSoundEdit::Cut(*Samples, Key.Range);
		return WorldBuilderSoundEdit::GetGainLikeGame(Cut, Key.Track);
	});
	return bChanged;
}

float FWorldBuilderSoundChange::GetGain() const
{
	if (not GetIsReady() || not M_Settings.bIsLikeGame)
	{
		return 1.f;
	}
	if (GetIsGainReady())
	{
		return M_Gain;
	}
	const FGainKey Key = GetWantedGain();
	return WorldBuilderSoundEdit::GetGainLikeGame(WorldBuilderSoundEdit::Cut(*M_Samples, Key.Range), Key.Track);
}

bool FWorldBuilderSoundChange::GetIsGainReady() const
{
	return not M_Settings.bIsLikeGame || (M_GainKey.IsSet() && *M_GainKey == GetWantedGain());
}

FWorldBuilderSoundChange::FGainKey FWorldBuilderSoundChange::GetWantedGain() const
{
	return {M_Settings.Range, GetNeedsPack() ? M_Settings.Track : M_StoredSettings.Track};
}

bool FWorldBuilderSoundChange::GetNeedsPack() const
{
	// A voice has one channel; a recording from another row can still have two.
	const bool bNeedsMix = M_Settings.Track == EWorldBuilderFilmTrack::Voice && M_OriginalSound.Data && M_OriginalSound.Data->Channels > 1;
	return bNeedsMix || M_Settings.Range != M_StoredSettings.Range || M_Settings.FadeIn != M_StoredSettings.FadeIn
		|| M_Settings.FadeOut != M_StoredSettings.FadeOut || M_Settings.bIsLikeGame != M_StoredSettings.bIsLikeGame;
}

void FWorldBuilderSoundChange::Finish()
{
	if (not GetIsReady() || bM_IsPacking || M_Result.IsSet())
	{
		return;
	}
	M_Error = FText::GetEmpty();
	if (not GetNeedsPack())
	{
		FWorldBuilderOwnSound Sound = M_OriginalSound;
		WorldBuilderSoundChangePrivate::ApplyMetadata(Sound, M_Settings);
		M_Result = MoveTemp(Sound);
		return;
	}
	bM_IsPacking = true;
	M_Pack = Async(EAsyncExecution::ThreadPool, [Samples = M_Samples, Settings = M_Settings]
	{
		return WorldBuilderSoundChangePrivate::Pack(*Samples, Settings);
	});
}

bool FWorldBuilderSoundChange::TakePack()
{
	if (not bM_IsPacking || not M_Pack.IsReady())
	{
		return false;
	}
	bM_IsPacking = false;
	FWorldBuilderOwnSound Sound = M_Pack.Consume();
	if (not Sound.Data)
	{
		M_Error = LOCTEXT("PackFailed", "This sound could not be packed.");
		return true;
	}
	M_Result = MoveTemp(Sound);
	return true;
}

TOptional<FWorldBuilderOwnSound> FWorldBuilderSoundChange::TakeResult()
{
	TOptional<FWorldBuilderOwnSound> Result = MoveTemp(M_Result);
	M_Result.Reset();
	return Result;
}

float FWorldBuilderSoundChange::GetStartMoved() const
{
	return static_cast<float>(M_Settings.Range.Start - M_StoredSettings.Range.Start) / WorldBuilderOwnSoundLimits::SampleRate;
}

TOptional<FWorldBuilderSoundOrigin> FWorldBuilderSoundChange::MakeOrigin() const
{
	if (not bM_HasFile)
	{
		return {};
	}
	FWorldBuilderSoundOrigin Origin{M_Origin->FilePath, M_Settings, M_Origin->Fingerprint};
	Origin.Settings.Volume = 1.f;
	// A row-only edit keeps the loudness baked for the row used when it was packed.
	Origin.Settings.Track = GetNeedsPack() ? M_Settings.Track : M_StoredSettings.Track;
	return Origin;
}

#undef LOCTEXT_NAMESPACE
