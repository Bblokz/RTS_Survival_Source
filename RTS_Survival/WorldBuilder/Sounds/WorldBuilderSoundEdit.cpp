// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSoundEdit.h"

#include "Algo/AnyOf.h"
#include "Hash/xxhash.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"

#define LOCTEXT_NAMESPACE "WorldBuilderSoundEdit"

namespace WorldBuilderSoundEditPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr int32 MonoChannels = 1;
	constexpr int32 MillisecondsPerSecond = 1000;
	constexpr int32 PcmFullScale = MAX_int16 + 1;
	constexpr double RelativeSilence = 0.005623413; // -45 dB
	constexpr double MaxSilence = 0.019952623; // -34 dBFS
	constexpr int32 RoomBeforeFrames = SampleRate * 50 / MillisecondsPerSecond;
	constexpr int32 RoomAfterFrames = SampleRate * 150 / MillisecondsPerSecond;
	constexpr int32 PieceGapFrames = SampleRate * 350 / MillisecondsPerSecond;
	constexpr int32 MinPieceFrames = SampleRate * 150 / MillisecondsPerSecond;
	constexpr int32 MinFadeFrames = SampleRate * 5 / MillisecondsPerSecond;
	constexpr int32 LoudnessStepFrames = SampleRate * 100 / MillisecondsPerSecond;
	constexpr int32 LoudnessStepsPerBlock = 4;
	constexpr double LoudnessAbsoluteGate = 0.0000001; // -70 dBFS
	constexpr double LoudnessRelativeGate = 0.1; // -10 dB
	constexpr double MaxGain = 7.943282347; // +18 dB
	constexpr int32 PeakCeilingPcm = static_cast<int32>(0.891250938 * PcmFullScale); // -1 dBFS
	constexpr double VoiceTargetRms = 0.125892541; // -18 dBFS
	constexpr double MusicTargetRms = 0.1; // -20 dBFS
	constexpr double SoundTargetRms = 0.141253754; // -17 dBFS
	constexpr int32 MinGuessPauseFrames = SampleRate * 80 / MillisecondsPerSecond;
	constexpr int32 MaxSpeechPauseFrames = SampleRate * 800 / MillisecondsPerSecond;
	constexpr int32 MinSpeechPauses = 3;
	constexpr int32 SpeechFramesPerPause = SampleRate * 3;
	constexpr int32 MinSpeechFrames = SampleRate * 1500 / MillisecondsPerSecond;
	constexpr int32 MusicLengthFrames = SampleRate * 45;
	constexpr double MaxMusicSilence = 0.1;
	constexpr double MinSpeechActivity = 0.2;

	int32 GetFrameCount(const FWorldBuilderSamples& Samples)
	{
		return Samples.Channels >= MonoChannels && Samples.Channels <= MaxChannels ? Samples.GetFrames() : 0;
	}

	int32 GetPeak(const int16* const Begin, const int16* const End)
	{
		int32 Peak = 0;
		for (const int16* Sample = Begin; Sample != End; ++Sample)
		{
			Peak = FMath::Max(Peak, FMath::Abs(static_cast<int32>(*Sample)));
		}
		return Peak;
	}

	int32 GetSilenceThreshold(const FWorldBuilderSamples& Samples)
	{
		const int32 Peak = GetPeak(Samples.Samples.GetData(), Samples.Samples.GetData() + GetFrameCount(Samples) * Samples.Channels);
		return FMath::FloorToInt(FMath::Min(Peak * RelativeSilence, PcmFullScale * MaxSilence));
	}

	bool IsLoud(const int16* const Frame, const int32 Channels, const int32 Threshold)
	{
		return FMath::Abs(static_cast<int32>(Frame[0])) > Threshold
			|| (Channels > MonoChannels && FMath::Abs(static_cast<int32>(Frame[1])) > Threshold);
	}

	void VisitSoundParts(const FWorldBuilderSamples& Samples, const int32 MinGap, TFunctionRef<void(FWorldBuilderSampleRange)> Visit)
	{
		const int32 Frames = GetFrameCount(Samples);
		if (Frames == 0)
		{
			return;
		}
		const int32 Threshold = GetSilenceThreshold(Samples);
		FWorldBuilderSampleRange Part;
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			if (not IsLoud(Samples.Samples.GetData() + Frame * Samples.Channels, Samples.Channels, Threshold))
			{
				continue;
			}
			if (Part.Num() == 0)
			{
				Part.Start = Frame;
			}
			else if (Frame - Part.End >= MinGap)
			{
				Visit(Part);
				Part.Start = Frame;
			}
			Part.End = Frame + 1;
		}
		if (Part.Num() > 0)
		{
			Visit(Part);
		}
	}

	void BridgeShortestGaps(TArray<FWorldBuilderSampleRange>& Parts, const int32 MaxPieces)
	{
		if (Parts.Num() <= MaxPieces)
		{
			return;
		}
		TArray<int32> Gaps;
		Gaps.Reserve(Parts.Num() - 1);
		for (int32 Part = 1; Part < Parts.Num(); ++Part)
		{
			Gaps.Add(Part);
		}
		Gaps.StableSort([&Parts](const int32 Left, const int32 Right)
		{
			return Parts[Left].Start - Parts[Left - 1].End < Parts[Right].Start - Parts[Right - 1].End;
		});

		TBitArray<> Bridged(false, Parts.Num());
		for (int32 Gap = 0; Gap < Parts.Num() - MaxPieces; ++Gap)
		{
			Bridged[Gaps[Gap]] = true;
		}
		int32 Write = 0;
		for (int32 Read = 1; Read < Parts.Num(); ++Read)
		{
			if (Bridged[Read])
			{
				Parts[Write].End = Parts[Read].End;
				continue;
			}
			Parts[++Write] = Parts[Read];
		}
		Parts.SetNum(Write + 1, EAllowShrinking::No);
	}

	int16 ToPcm(const double Sample)
	{
		return static_cast<int16>(FMath::RoundToInt(FMath::Clamp(Sample, static_cast<double>(MIN_int16), static_cast<double>(MAX_int16))));
	}

	int32 GetFadeFrames(const float Seconds, const int32 Frames)
	{
		const double Wanted = FMath::IsFinite(Seconds) ? static_cast<double>(Seconds) * SampleRate : 0.0;
		return FMath::RoundToInt(FMath::Min(FMath::Max(Wanted, static_cast<double>(MinFadeFrames)), static_cast<double>(Frames)));
	}

	void ApplyFade(FWorldBuilderSamples& Samples, const int32 FadeFrames, const bool bFadeIn)
	{
		const int32 EndFrame = Samples.GetFrames() - 1;
		const double Scale = 1.0 / FMath::Max(1, FadeFrames - 1);
		for (int32 Frame = 0; Frame < FadeFrames; ++Frame)
		{
			const double Gain = Frame * Scale;
			const int32 Start = (bFadeIn ? Frame : EndFrame - Frame) * Samples.Channels;
			for (int32 Channel = 0; Channel < Samples.Channels; ++Channel)
			{
				int16& Sample = Samples.Samples[Start + Channel];
				Sample = ToPcm(Sample * Gain);
			}
		}
	}

	int64 SumSquares(const int16* const Samples, const int32 Count)
	{
		int64 Sum = 0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Sample = Samples[Index];
			Sum += Sample * Sample;
		}
		return Sum;
	}

	TArray<double> GetBlockPowers(const int16* const Samples, const int32 Count, const int32 Step)
	{
		const int32 BlockSize = Step * LoudnessStepsPerBlock;
		const double FullScalePower = static_cast<double>(PcmFullScale) * PcmFullScale;
		if (Count <= BlockSize)
		{
			return {SumSquares(Samples, Count) / (Count * FullScalePower)};
		}

		TArray<double> Powers;
		Powers.Reserve(FMath::DivideAndRoundUp(Count - BlockSize, Step) + 1);
		const double Scale = 1.0 / (BlockSize * FullScalePower);
		int64 Steps[LoudnessStepsPerBlock] = {};
		int64 BlockPower = 0;
		int32 Slot = 0;
		for (int32 Offset = 0; Offset <= Count - Step; Offset += Step)
		{
			BlockPower -= Steps[Slot];
			Steps[Slot] = SumSquares(Samples + Offset, Step);
			BlockPower += Steps[Slot];
			Slot = (Slot + 1) % LoudnessStepsPerBlock;
			if (Offset >= BlockSize - Step)
			{
				Powers.Add(BlockPower * Scale);
			}
		}
		if (Count % Step != 0)
		{
			Powers.Add(SumSquares(Samples + Count - BlockSize, BlockSize) * Scale);
		}
		return Powers;
	}

	double MeanPowerAbove(const TArray<double>& Powers, const double Gate)
	{
		double Total = 0.0;
		int32 Count = 0;
		for (const double Power : Powers)
		{
			if (Power >= Gate)
			{
				Total += Power;
				++Count;
			}
		}
		return Count > 0 ? Total / Count : 0.0;
	}

	double GetTargetRms(const EWorldBuilderFilmTrack Track)
	{
		switch (Track)
		{
		case EWorldBuilderFilmTrack::Voice:
			return VoiceTargetRms;
		case EWorldBuilderFilmTrack::Music:
			return MusicTargetRms;
		default:
			return SoundTargetRms;
		}
	}

	EWorldBuilderFilmTrack GetWordTrack(const FString& Word)
	{
		static const TCHAR* const VoiceWords[] =
		{
			TEXT("voice"), TEXT("voices"), TEXT("vo"), TEXT("line"), TEXT("lines"), TEXT("briefing"), TEXT("speech"),
			TEXT("stem"), TEXT("spraak"), TEXT("sprache"), TEXT("dialog"), TEXT("dialogue"), TEXT("narration")
		};
		static const TCHAR* const MusicWords[] =
		{
			TEXT("music"), TEXT("theme"), TEXT("song"), TEXT("march"), TEXT("ost"), TEXT("soundtrack"), TEXT("musik"), TEXT("muziek")
		};
		static const TCHAR* const SoundWords[] =
		{
			TEXT("sfx"), TEXT("fx"), TEXT("explosion"), TEXT("explosions"), TEXT("ambience"), TEXT("ambiance"), TEXT("foley"), TEXT("impact")
		};
		const auto MatchesWord = [&Word](const TCHAR* const Candidate)
		{
			return Word.Equals(Candidate, ESearchCase::IgnoreCase);
		};
		if (Algo::AnyOf(VoiceWords, MatchesWord))
		{
			return EWorldBuilderFilmTrack::Voice;
		}
		if (Algo::AnyOf(MusicWords, MatchesWord))
		{
			return EWorldBuilderFilmTrack::Music;
		}
		return Algo::AnyOf(SoundWords, MatchesWord) ? EWorldBuilderFilmTrack::Sound : EWorldBuilderFilmTrack::Count;
	}

	EWorldBuilderFilmTrack GetNamedTrack(const FString& Name)
	{
		int32 Start = 0;
		for (int32 Index = 0; Index < Name.Len(); ++Index)
		{
			if (FChar::IsAlnum(Name[Index]))
			{
				continue;
			}
			const EWorldBuilderFilmTrack Track = GetWordTrack(Name.Mid(Start, Index - Start));
			if (Track != EWorldBuilderFilmTrack::Count)
			{
				return Track;
			}
			Start = Index + 1;
		}
		return GetWordTrack(Name.Mid(Start));
	}

	bool IsTrackSeparator(const TCHAR Character)
	{
		return FChar::IsWhitespace(Character) || Character == TEXT('-') || Character == TEXT('.') || Character == TEXT('_');
	}

	int32 GetNameStart(const FString& Name)
	{
		int32 Index = 0;
		while (Index < Name.Len() && FChar::IsDigit(Name[Index]))
		{
			++Index;
		}
		if (Index == 0 || Index == Name.Len() || not IsTrackSeparator(Name[Index]))
		{
			return 0;
		}
		while (Index < Name.Len() && IsTrackSeparator(Name[Index]))
		{
			++Index;
		}
		return Index;
	}
}

FWorldBuilderSampleRange WorldBuilderSoundEdit::FindSound(const FWorldBuilderSamples& Samples)
{
	using namespace WorldBuilderSoundEditPrivate;
	const int32 Frames = GetFrameCount(Samples);
	FWorldBuilderSampleRange Sound;
	VisitSoundParts(Samples, Frames, [&Sound](const FWorldBuilderSampleRange Part)
	{
		Sound = Part;
	});
	if (Sound.Num() == 0)
	{
		return {0, Frames};
	}
	return {FMath::Max(0, Sound.Start - RoomBeforeFrames), Sound.End + FMath::Min(RoomAfterFrames, Frames - Sound.End)};
}

TArray<FWorldBuilderSampleRange> WorldBuilderSoundEdit::FindPieces(const FWorldBuilderSamples& Samples, const int32 MaxPieces)
{
	using namespace WorldBuilderSoundEditPrivate;
	TArray<FWorldBuilderSampleRange> Parts;
	if (MaxPieces <= 0)
	{
		return Parts;
	}
	VisitSoundParts(Samples, PieceGapFrames, [&Parts](const FWorldBuilderSampleRange Part)
	{
		if (Part.Num() >= MinPieceFrames)
		{
			Parts.Add(Part);
		}
	});
	BridgeShortestGaps(Parts, MaxPieces);
	return Parts;
}

FWorldBuilderSamples WorldBuilderSoundEdit::Cut(const FWorldBuilderSamples& Samples, const FWorldBuilderSampleRange& Range)
{
	using namespace WorldBuilderSoundEditPrivate;
	FWorldBuilderSamples CutSamples;
	const int32 Frames = GetFrameCount(Samples);
	const int32 Start = FMath::Clamp(Range.Start, 0, Frames);
	const int32 End = FMath::Clamp(Range.End, Start, Frames);
	if (Samples.Channels >= MonoChannels && Samples.Channels <= MaxChannels)
	{
		CutSamples.Channels = Samples.Channels;
	}
	if (Start < End)
	{
		CutSamples.Samples.Append(Samples.Samples.GetData() + Start * Samples.Channels, (End - Start) * Samples.Channels);
	}
	return CutSamples;
}

void WorldBuilderSoundEdit::Fade(FWorldBuilderSamples& Samples, const float InSeconds, const float OutSeconds)
{
	using namespace WorldBuilderSoundEditPrivate;
	const int32 Frames = GetFrameCount(Samples);
	if (Frames == 0)
	{
		return;
	}
	ApplyFade(Samples, GetFadeFrames(InSeconds, Frames), true);
	ApplyFade(Samples, GetFadeFrames(OutSeconds, Frames), false);
}

float WorldBuilderSoundEdit::GetGainLikeGame(const FWorldBuilderSamples& Samples, const EWorldBuilderFilmTrack Track)
{
	using namespace WorldBuilderSoundEditPrivate;
	const int32 Count = GetFrameCount(Samples) * Samples.Channels;
	if (Count == 0)
	{
		return 1.f;
	}
	const int16* const Pcm = Samples.Samples.GetData();
	const TArray<double> Powers = GetBlockPowers(Pcm, Count, LoudnessStepFrames * Samples.Channels);
	const double AbsolutePower = MeanPowerAbove(Powers, LoudnessAbsoluteGate);
	if (AbsolutePower == 0.0)
	{
		return 1.f;
	}
	const double Power = MeanPowerAbove(Powers, FMath::Max(LoudnessAbsoluteGate, AbsolutePower * LoudnessRelativeGate));
	const double PeakGain = static_cast<double>(PeakCeilingPcm) / GetPeak(Pcm, Pcm + Count);
	return static_cast<float>(FMath::Min3(GetTargetRms(Track) / FMath::Sqrt(Power), MaxGain, PeakGain));
}

void WorldBuilderSoundEdit::Amplify(FWorldBuilderSamples& Samples, const float Gain)
{
	using namespace WorldBuilderSoundEditPrivate;
	if (not FMath::IsFinite(Gain) || Gain == 1.f)
	{
		return;
	}
	const double Scale = FMath::Max(0.f, Gain);
	for (int16& Sample : Samples.Samples)
	{
		Sample = ToPcm(Sample * Scale);
	}
}

uint64 WorldBuilderSoundEdit::GetFingerprint(const FWorldBuilderSamples& Samples)
{
	FXxHash64Builder Builder;
	Builder.Update(&Samples.Channels, sizeof(Samples.Channels));
	Builder.Update(Samples.Samples.GetData(), static_cast<uint64>(Samples.Samples.NumBytes()));
	return Builder.Finalize().Hash;
}

TArray<uint8> WorldBuilderSoundEdit::MakePeaks(const FWorldBuilderSamples& Samples, const int32 Count)
{
	using namespace WorldBuilderSoundEditPrivate;
	const int64 Frames = GetFrameCount(Samples);
	if (Frames == 0 || Count <= 0)
	{
		return {};
	}

	const int16* const Pcm = Samples.Samples.GetData();
	TArray<int32> RawPeaks;
	RawPeaks.Reserve(Count);
	int32 Loudest = 0;
	for (int32 Part = 0; Part < Count; ++Part)
	{
		const int64 Start = Frames * Part / Count;
		const int64 End = FMath::Max(Start + 1, Frames * (Part + 1) / Count);
		const int32 Peak = GetPeak(Pcm + Start * Samples.Channels, Pcm + End * Samples.Channels);
		RawPeaks.Add(Peak);
		Loudest = FMath::Max(Loudest, Peak);
	}

	TArray<uint8> Peaks;
	Peaks.Reserve(Count);
	const double Scale = Loudest > 0 ? 1.0 / Loudest : 0.0;
	for (const int32 Peak : RawPeaks)
	{
		Peaks.Add(static_cast<uint8>(FMath::RoundToInt(FMath::Sqrt(Peak * Scale) * MAX_uint8)));
	}
	return Peaks;
}

EWorldBuilderFilmTrack WorldBuilderSoundEdit::GuessTrack(const FString& FilePath, const FWorldBuilderSamples& Samples)
{
	using namespace WorldBuilderSoundEditPrivate;
	const EWorldBuilderFilmTrack Named = GetNamedTrack(FPaths::GetBaseFilename(FilePath));
	if (Named != EWorldBuilderFilmTrack::Count)
	{
		return Named;
	}
	const int32 Frames = GetFrameCount(Samples);
	if (Frames < MinSpeechFrames)
	{
		return EWorldBuilderFilmTrack::Sound;
	}

	int32 ActiveFrames = 0;
	int32 LastEnd = 0;
	int32 SpeechPauses = 0;
	VisitSoundParts(Samples, MinGuessPauseFrames, [&](const FWorldBuilderSampleRange Part)
	{
		if (LastEnd > 0 && Part.Start - LastEnd <= MaxSpeechPauseFrames)
		{
			++SpeechPauses;
		}
		ActiveFrames += Part.Num();
		LastEnd = Part.End;
	});
	if (Frames > MusicLengthFrames && Frames - ActiveFrames <= Frames * MaxMusicSilence)
	{
		return EWorldBuilderFilmTrack::Music;
	}
	if (Frames <= MusicLengthFrames && ActiveFrames >= Frames * MinSpeechActivity && SpeechPauses >= MinSpeechPauses
		&& static_cast<int64>(SpeechPauses) * SpeechFramesPerPause >= Frames)
	{
		return EWorldBuilderFilmTrack::Voice;
	}
	return EWorldBuilderFilmTrack::Sound;
}

FString WorldBuilderSoundEdit::MakeName(const FString& FilePath)
{
	using namespace WorldBuilderSoundEditPrivate;
	FString FileName = FPaths::GetBaseFilename(FilePath);
	WorldBuilderTextCut::MakeOneLine(FileName);
	FString Name;
	Name.Reserve(FMath::Min(FileName.Len(), MaxNameLength));
	bool bSpacePending = false;
	for (int32 Index = GetNameStart(FileName); Index < FileName.Len() && Name.Len() <= MaxNameLength; ++Index)
	{
		const TCHAR Character = FileName[Index];
		if (Character == TEXT('_') || FChar::IsWhitespace(Character))
		{
			bSpacePending = not Name.IsEmpty();
			continue;
		}
		if (bSpacePending)
		{
			Name.AppendChar(TEXT(' '));
		}
		Name.AppendChar(Name.IsEmpty() ? FChar::ToUpper(Character) : Character);
		bSpacePending = false;
	}
	WorldBuilderTextCut::Shorten(Name, MaxNameLength);
	Name.TrimEndInline();
	return Name.IsEmpty() ? WorldBuilderTextCut::Left(LOCTEXT("UnnamedSound", "Sound").ToString(), MaxNameLength) : Name;
}

#undef LOCTEXT_NAMESPACE
