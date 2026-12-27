// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmClip.h"

#include "RTS_Survival/GameUI/CinematicOverlay/CinematicEasing.h"
#include "WorldBuilderDocument.h"
#include "WorldBuilderShot.h"
#include "WorldBuilderTextCut.h"

namespace WorldBuilderFilmClipPrivate
{
	constexpr float MostYawDegrees = 360.f;
	constexpr double MostCoordinateCm = 100000.0;
	constexpr float ContainedMusicFadeSeconds = 1.f;
	constexpr float Half = 0.5f;
	// Match the camera tour's caption timing with straight fades.
	constexpr float CaptionDelaySeconds = 0.35f;
	constexpr float CaptionFadeInSeconds = 0.7f;
	constexpr float CaptionFadeOutSeconds = 0.6f;

	template <typename NumberType>
	NumberType GetLimitedNumber(const NumberType Value, const NumberType Min, const NumberType Max, const NumberType Fallback)
	{
		return FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : Fallback;
	}

	template <typename EnumType>
	EnumType GetLimitedChoice(const EnumType Value, const EnumType Fallback)
	{
		return Value < EnumType::Count ? Value : Fallback;
	}

	void KeepSoundId(FString& Id)
	{
		FString Printable;
		for (const TCHAR Sign : Id)
		{
			if (FChar::IsPrint(Sign) && not WorldBuilderTextCut::GetTurnsText(Sign))
			{
				Printable.AppendChar(Sign);
			}
		}
		WorldBuilderTextCut::Shorten(Printable, WorldBuilderFilmLimits::MaxSoundIdLength);
		Id = MoveTemp(Printable);
	}

	void FitFades(const float Seconds, float& FadeIn, float& FadeOut)
	{
		using namespace WorldBuilderFilmLimits;
		FadeIn = GetLimitedNumber(FadeIn, 0.f, MaxFadeSeconds, 0.f);
		FadeOut = GetLimitedNumber(FadeOut, 0.f, MaxFadeSeconds, 0.f);
		const float Total = FadeIn + FadeOut;
		if (Total > Seconds)
		{
			const float Share = Seconds / Total;
			FadeIn *= Share;
			FadeOut = FMath::Min(FadeOut, Seconds - FadeIn);
		}
	}

	bool GetHasTime(const FWorldBuilderFilmClip& Clip)
	{
		return FMath::IsFinite(Clip.Start) && FMath::IsFinite(Clip.Seconds) && Clip.Seconds > 0.f
			&& FMath::IsFinite(Clip.GetEnd()) && Clip.GetEnd() > Clip.Start;
	}

	bool GetIsPlaying(const FWorldBuilderFilmClip& Clip, const float Seconds)
	{
		return GetHasTime(Clip) && Seconds >= Clip.Start && Seconds < Clip.GetEnd();
	}

	bool GetContains(const FWorldBuilderFilmClip& Outer, const FWorldBuilderFilmClip& Inner)
	{
		return Outer.Start <= Inner.Start && Outer.GetEnd() >= Inner.GetEnd()
			&& (Outer.Start < Inner.Start || Outer.GetEnd() > Inner.GetEnd());
	}

	/** @return Whether a piece goes on exactly where another one stops, as after a cut with the blade. */
	bool GetContinues(const FWorldBuilderFilmClip& First, const FWorldBuilderFilmClip& Second)
	{
		constexpr float Tolerance = 0.001f;
		return First.Track == Second.Track && First.Film == Second.Film && First.SoundId.Equals(Second.SoundId, ESearchCase::CaseSensitive)
			&& FMath::IsNearlyEqual(First.GetEnd(), Second.Start, Tolerance)
			&& FMath::IsNearlyEqual(First.SoundOffset + First.Seconds, Second.SoundOffset, Tolerance);
	}

	bool GetIsMuted(const FWorldBuilderFilmClip& Clip)
	{
		return GetLimitedNumber(Clip.Volume, 0.f, WorldBuilderFilmLimits::MaxVolume, 0.f) <= 0.f;
	}

	/**
	 * @param OutFirst Place in the list of the part that it begins with.
	 * @return The piece with all parts that the blade cut off it: the ear cannot tell them apart. A muted part is not heard, so it ends there.
	 */
	FWorldBuilderFilmClip GetWhole(const TArray<FWorldBuilderFilmClip>& Clips, const int32 Index, int32& OutFirst)
	{
		OutFirst = Index;
		FWorldBuilderFilmClip Whole = Clips[Index];
		// Parts of one song all put its beginning at the same moment, give or take what each cut rounds off.
		constexpr float MostDrift = 0.5f;
		const float SongStart = Whole.Start - Whole.SoundOffset;
		TArray<const FWorldBuilderFilmClip*> Parts;
		for (const FWorldBuilderFilmClip& Each : Clips)
		{
			if (Each.Track == Whole.Track && Each.Film == Whole.Film && GetHasTime(Each) && not GetIsMuted(Each)
				&& FMath::IsNearlyEqual(Each.Start - Each.SoundOffset, SongStart, MostDrift)
				&& Each.SoundId.Equals(Whole.SoundId, ESearchCase::CaseSensitive))
			{
				Parts.Add(&Each);
			}
		}
		// In the order of time one walk each way finds them all, also in a song that was cut into hundreds of parts.
		Parts.StableSort([](const FWorldBuilderFilmClip& First, const FWorldBuilderFilmClip& Second) { return First.Start < Second.Start; });
		for (const FWorldBuilderFilmClip* const Part : Parts)
		{
			Whole.Seconds = GetContinues(Whole, *Part) ? Part->GetEnd() - Whole.Start : Whole.Seconds;
		}
		for (int32 Part = Parts.Num() - 1; Part >= 0; --Part)
		{
			if (GetContinues(*Parts[Part], Whole))
			{
				const float End = Whole.GetEnd();
				Whole.SoundOffset = Parts[Part]->SoundOffset;
				Whole.Start = Parts[Part]->Start;
				Whole.Seconds = End - Whole.Start;
				OutFirst = static_cast<int32>(Parts[Part] - Clips.GetData());
			}
		}
		return Whole;
	}

	float GetMusicShare(const FWorldBuilderFilmClip& Clip, const FWorldBuilderFilmClip& Other,
	                    const bool bStartsFirst, const float Seconds)
	{
		const float OverlapStart = FMath::Max(Clip.Start, Other.Start);
		const float OverlapEnd = FMath::Min(Clip.GetEnd(), Other.GetEnd());
		if (Seconds < OverlapStart || Seconds >= OverlapEnd)
		{
			return 1.f;
		}
		const bool bContainsOther = GetContains(Clip, Other);
		if (bContainsOther || GetContains(Other, Clip))
		{
			const float Ramp = FMath::Min(ContainedMusicFadeSeconds, (OverlapEnd - OverlapStart) * Half);
			const float ToEdge = FMath::Min(Seconds - OverlapStart, OverlapEnd - Seconds);
			const float Phase = CinematicEasing::GetPhase(ToEdge, 0.f, Ramp);
			return bContainsOther ? FMath::Sin(HALF_PI * (1.f - Phase)) : FMath::Sin(HALF_PI * Phase);
		}
		const float Phase = (Seconds - OverlapStart) / (OverlapEnd - OverlapStart);
		return FMath::Sin(HALF_PI * (bStartsFirst ? 1.f - Phase : Phase));
	}

	bool GetChangesLight(const FWorldBuilderFilmClip& Clip)
	{
		return Clip.Track == EWorldBuilderFilmTrack::World
			&& (Clip.Effect == EWorldBuilderFilmEffect::Light || Clip.Effect == EWorldBuilderFilmEffect::Fog);
	}

	bool GetChangesBlack(const FWorldBuilderFilmClip& Clip)
	{
		return Clip.Track == EWorldBuilderFilmTrack::World
			&& (Clip.Effect == EWorldBuilderFilmEffect::FadeIn || Clip.Effect == EWorldBuilderFilmEffect::FadeOut);
	}

	struct FLightChange
	{
		FWorldBuilderLighting From;
		const FWorldBuilderFilmClip* Clip = nullptr;

		void Sample(FWorldBuilderLighting& Light, const float Seconds) const
		{
			if (not Clip)
			{
				return;
			}
			const float Phase = CinematicEasing::EaseInOutSine(CinematicEasing::GetPhase(Seconds, Clip->Start, Clip->Seconds));
			if (Clip->Effect == EWorldBuilderFilmEffect::Fog)
			{
				Light.FogDensity = FMath::Lerp(From.FogDensity, Clip->FogDensity, Phase);
				return;
			}
			const float Turn = FRotator3f::NormalizeAxis(Clip->SunYaw - From.SunYaw);
			Light.SunYaw = FRotator3f::ClampAxis(From.SunYaw + Turn * Phase);
			Light.SunHeight = FMath::Lerp(From.SunHeight, Clip->SunHeight, Phase);
			Light.SunBrightness = FMath::Lerp(From.SunBrightness, Clip->SunBrightness, Phase);
		}

		void Start(const FWorldBuilderFilmClip& Next)
		{
			Sample(From, Next.Start);
			Clip = &Next;
		}
	};

	void KeepWorldValues(FWorldBuilderFilmClip& Clip)
	{
		using namespace WorldBuilderLightLimits;
		Clip.Position.X = GetLimitedNumber(Clip.Position.X, -MostCoordinateCm, MostCoordinateCm, 0.0);
		Clip.Position.Y = GetLimitedNumber(Clip.Position.Y, -MostCoordinateCm, MostCoordinateCm, 0.0);
		Clip.SunYaw = GetLimitedNumber(Clip.SunYaw, -MostYawDegrees, MostYawDegrees, 0.f);
		Clip.SunHeight = GetLimitedNumber(Clip.SunHeight, MinHeight, MaxHeight, FWorldBuilderFilmClip().SunHeight);
		Clip.SunBrightness = GetLimitedNumber(Clip.SunBrightness, MinBrightness, MaxBrightness, FWorldBuilderFilmClip().SunBrightness);
		Clip.FogDensity = GetLimitedNumber(Clip.FogDensity, 0.f, MaxFog, FWorldBuilderFilmClip().FogDensity);
	}
}

bool FWorldBuilderFilmClip::GetIsHeard() const
{
	return Track == EWorldBuilderFilmTrack::Voice || Track == EWorldBuilderFilmTrack::Music || Track == EWorldBuilderFilmTrack::Sound;
}

bool FWorldBuilderFilmClip::operator==(const FWorldBuilderFilmClip& Other) const
{
	return Track == Other.Track && Film == Other.Film && Start == Other.Start && Seconds == Other.Seconds
		&& FadeIn == Other.FadeIn && FadeOut == Other.FadeOut
		&& SoundId.Equals(Other.SoundId, ESearchCase::CaseSensitive) && SoundOffset == Other.SoundOffset && Volume == Other.Volume
		&& Preset == Other.Preset && Text.Equals(Other.Text, ESearchCase::CaseSensitive)
		&& SecondText.Equals(Other.SecondText, ESearchCase::CaseSensitive) && Effect == Other.Effect && Position == Other.Position
		&& ExplosionSize == Other.ExplosionSize && FireSize == Other.FireSize && SunYaw == Other.SunYaw
		&& SunHeight == Other.SunHeight && SunBrightness == Other.SunBrightness && FogDensity == Other.FogDensity;
}

bool FWorldBuilderFilmMarker::operator==(const FWorldBuilderFilmMarker& Other) const
{
	return Film == Other.Film && Seconds == Other.Seconds && Color == Other.Color && Note.Equals(Other.Note, ESearchCase::CaseSensitive);
}

void WorldBuilderFilmClips::KeepInLimits(FWorldBuilderFilmClip& Clip)
{
	using namespace WorldBuilderFilmClipPrivate;
	using namespace WorldBuilderFilmLimits;
	const FWorldBuilderFilmClip Defaults;
	Clip.Track = GetLimitedChoice(Clip.Track, Defaults.Track);
	Clip.Preset = GetLimitedChoice(Clip.Preset, Defaults.Preset);
	Clip.Effect = GetLimitedChoice(Clip.Effect, Defaults.Effect);
	Clip.ExplosionSize = GetLimitedChoice(Clip.ExplosionSize, Defaults.ExplosionSize);
	Clip.FireSize = GetLimitedChoice(Clip.FireSize, Defaults.FireSize);
	Clip.Film = FMath::Clamp(Clip.Film, 0, WorldBuilderShotLimits::MaxFlight);
	Clip.Start = GetLimitedNumber(Clip.Start, 0.f, MaxStartSeconds, Defaults.Start);
	Clip.Seconds = GetLimitedNumber(Clip.Seconds, MinClipSeconds, MaxClipSeconds, Defaults.Seconds);
	FitFades(Clip.Seconds, Clip.FadeIn, Clip.FadeOut);
	Clip.SoundOffset = GetLimitedNumber(Clip.SoundOffset, 0.f, MaxStartSeconds, Defaults.SoundOffset);
	Clip.Volume = GetLimitedNumber(Clip.Volume, 0.f, MaxVolume, Defaults.Volume);
	KeepSoundId(Clip.SoundId);
	WorldBuilderTextCut::Shorten(Clip.Text, MaxTextLength);
	WorldBuilderTextCut::Shorten(Clip.SecondText, MaxSecondTextLength);
	KeepWorldValues(Clip);
}

void WorldBuilderFilmClips::KeepInLimits(FWorldBuilderFilmMarker& Marker)
{
	using namespace WorldBuilderFilmClipPrivate;
	using namespace WorldBuilderFilmLimits;
	Marker.Film = FMath::Clamp(Marker.Film, 0, WorldBuilderShotLimits::MaxFlight);
	Marker.Seconds = GetLimitedNumber(Marker.Seconds, 0.f, MaxStartSeconds, 0.f);
	Marker.Color = GetLimitedChoice(Marker.Color, EWorldBuilderMarkerColor::Yellow);
	WorldBuilderTextCut::Shorten(Marker.Note, MaxNoteLength);
}

TArray<FWorldBuilderFilmClip> WorldBuilderFilmClips::ListFilm(const TArray<FWorldBuilderFilmClip>& Clips, const int32 Film)
{
	return Clips.FilterByPredicate([Film](const FWorldBuilderFilmClip& Clip)
	{
		return Clip.Film == Film;
	});
}

float WorldBuilderFilmClips::GetShown(const FWorldBuilderFilmClip& Clip, const float Seconds)
{
	using namespace WorldBuilderFilmClipPrivate;
	if (not GetIsPlaying(Clip, Seconds))
	{
		return 0.f;
	}
	float FadeIn = Clip.FadeIn;
	float FadeOut = Clip.FadeOut;
	FitFades(Clip.Seconds, FadeIn, FadeOut);
	const float Enter = FadeIn > 0.f ? FMath::Min((Seconds - Clip.Start) / FadeIn, 1.f) : 1.f;
	const float Leave = FadeOut > 0.f ? FMath::Min((Clip.GetEnd() - Seconds) / FadeOut, 1.f) : 1.f;
	return FMath::Min(Enter, Leave);
}

float WorldBuilderFilmClips::GetLoudness(const TArray<FWorldBuilderFilmClip>& Clips, const int32 Index, const float Seconds)
{
	using namespace WorldBuilderFilmClipPrivate;
	if (not Clips.IsValidIndex(Index) || not Clips[Index].GetIsHeard())
	{
		return 0.f;
	}
	const FWorldBuilderFilmClip& Clip = Clips[Index];
	float Loudness = GetShown(Clip, Seconds) * GetLimitedNumber(Clip.Volume, 0.f, WorldBuilderFilmLimits::MaxVolume, 0.f);
	if (Loudness <= 0.f || Clip.Track != EWorldBuilderFilmTrack::Music)
	{
		return Loudness;
	}
	int32 First = Index;
	const FWorldBuilderFilmClip Whole = GetWhole(Clips, Index, First);
	for (int32 OtherIndex = 0; OtherIndex < Clips.Num(); ++OtherIndex)
	{
		const FWorldBuilderFilmClip& Other = Clips[OtherIndex];
		if (OtherIndex == Index || Other.Track != EWorldBuilderFilmTrack::Music || Other.Film != Clip.Film || not GetIsPlaying(Other, Seconds))
		{
			continue;
		}
		if (GetIsMuted(Other))
		{
			// Nothing makes room for a piece that nobody hears.
			continue;
		}
		int32 FirstOther = OtherIndex;
		const FWorldBuilderFilmClip WholeOther = GetWhole(Clips, OtherIndex, FirstOther);
		const bool bStartsFirst = Whole.Start < WholeOther.Start || (Whole.Start == WholeOther.Start && First < FirstOther);
		Loudness *= GetMusicShare(Whole, WholeOther, bStartsFirst, Seconds);
	}
	return Loudness;
}

bool WorldBuilderFilmClips::GetHasLight(const TArray<FWorldBuilderFilmClip>& Clips)
{
	return Clips.ContainsByPredicate(WorldBuilderFilmClipPrivate::GetChangesLight);
}

FWorldBuilderLighting WorldBuilderFilmClips::GetLightAt(const TArray<FWorldBuilderFilmClip>& Clips, const FWorldBuilderLighting& Before,
                                                        const float Seconds)
{
	using namespace WorldBuilderFilmClipPrivate;
	TArray<const FWorldBuilderFilmClip*> Changes;
	for (const FWorldBuilderFilmClip& Clip : Clips)
	{
		if (GetChangesLight(Clip) && GetHasTime(Clip) && Clip.Start <= Seconds)
		{
			Changes.Add(&Clip);
		}
	}
	if (Changes.IsEmpty())
	{
		return Before;
	}
	Changes.StableSort([](const FWorldBuilderFilmClip& First, const FWorldBuilderFilmClip& Second)
	{
		return First.Start < Second.Start;
	});
	// Changing fog leaves a sun already in motion free to finish, and vice versa.
	FLightChange Sun{Before};
	FLightChange Fog{Before};
	for (const FWorldBuilderFilmClip* Change : Changes)
	{
		FLightChange& Channel = Change->Effect == EWorldBuilderFilmEffect::Light ? Sun : Fog;
		Channel.Start(*Change);
	}
	FWorldBuilderLighting Light = Before;
	Light.bIsCustom = true;
	Sun.Sample(Light, Seconds);
	Fog.Sample(Light, Seconds);
	return Light;
}

float WorldBuilderFilmClips::GetBlackAt(const TArray<FWorldBuilderFilmClip>& Clips, const float Seconds)
{
	using namespace WorldBuilderFilmClipPrivate;
	const FWorldBuilderFilmClip* Latest = nullptr;
	for (const FWorldBuilderFilmClip& Clip : Clips)
	{
		if (GetChangesBlack(Clip) && GetHasTime(Clip) && Clip.Start <= Seconds && (not Latest || Clip.Start >= Latest->Start))
		{
			Latest = &Clip;
		}
	}
	if (not Latest)
	{
		return 0.f;
	}
	const float Phase = CinematicEasing::GetPhase(Seconds, Latest->Start, Latest->Seconds);
	return Latest->Effect == EWorldBuilderFilmEffect::FadeIn ? 1.f - Phase : Phase;
}

TArray<FWorldBuilderFilmClip> WorldBuilderFilmClips::MakeCaptions(const TArray<FWorldBuilderShot>& Shots)
{
	using namespace WorldBuilderFilmClipPrivate;
	TArray<FWorldBuilderFilmClip> Captions;
	float Start = 0.f;
	for (const FWorldBuilderShot& Shot : Shots)
	{
		if (not FMath::IsFinite(Shot.Seconds) || Shot.Seconds <= 0.f)
		{
			continue;
		}
		if (not Shot.Caption.IsEmpty())
		{
			const float Delay = FMath::Min(CaptionDelaySeconds, Shot.Seconds);
			FWorldBuilderFilmClip& Caption = Captions.AddDefaulted_GetRef();
			Caption.Film = Shot.Flight;
			Caption.Preset = EWorldBuilderTitlePreset::Caption;
			Caption.Text = Shot.Caption;
			Caption.Start = Start + Delay;
			Caption.Seconds = Shot.Seconds - Delay;
			Caption.FadeIn = CaptionFadeInSeconds;
			Caption.FadeOut = CaptionFadeOutSeconds;
			FitFades(Caption.Seconds, Caption.FadeIn, Caption.FadeOut);
		}
		Start += Shot.Seconds;
	}
	return Captions;
}

bool WorldBuilderFilmClips::GetNeedsTimelineGame(const TArray<FWorldBuilderShot>& Shots, const TArray<FWorldBuilderFilmClip>& Clips,
                                                 const TArray<FWorldBuilderFilmMarker>& Markers)
{
	using namespace WorldBuilderShotLimits;
	return not Clips.IsEmpty() || not Markers.IsEmpty() || Shots.Num() > MostShotsBefore
		|| Shots.ContainsByPredicate([](const FWorldBuilderShot& Shot)
		{
			return not FMath::IsFinite(Shot.Seconds) || Shot.Seconds < MinSecondsBefore || Shot.Seconds > MaxSecondsBefore
				|| Shot.BlendSeconds != BlendSeconds || Shot.WayStart != 0.f || Shot.WayEnd != 1.f;
		});
}
