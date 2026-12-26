// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmFile.h"

#include "WorldBuilderMission.h"
#include "WorldBuilderTriggerFile.h"

namespace WorldBuilderFilmFilePrivate
{
	constexpr uint8 LayoutVersion = 1;

	template <typename EnumType>
	void SerializeChoice(FArchive& Archive, EnumType& Choice)
	{
		uint8 Value = static_cast<uint8>(Choice);
		Archive << Value;
		if (Value >= static_cast<uint8>(EnumType::Count))
		{
			Archive.SetError();
			return;
		}
		Choice = static_cast<EnumType>(Value);
	}

	void KeepShotInLimits(FWorldBuilderShot& Shot)
	{
		using namespace WorldBuilderShotLimits;
		const float Duration = FMath::IsFinite(Shot.Seconds) ? FMath::Clamp(Shot.Seconds, MinSeconds, MaxSeconds) : MinSeconds;
		const float Blend = FMath::IsFinite(Shot.BlendSeconds) ? Shot.BlendSeconds : BlendSeconds;
		Shot.BlendSeconds = FMath::Clamp(Blend, 0.f, FMath::Min(MaxBlendSeconds, Duration));
		if (not FMath::IsFinite(Shot.WayStart) || not FMath::IsFinite(Shot.WayEnd)
			|| Shot.WayStart < 0.f || Shot.WayEnd > 1.f || Shot.WayEnd - Shot.WayStart < MinWayPart)
		{
			Shot.WayStart = 0.f;
			Shot.WayEnd = 1.f;
		}
	}

	void SerializeShots(FArchive& Archive, TArray<FWorldBuilderShot>& Shots)
	{
		int32 Count = Shots.Num();
		Archive << Count;
		if (Count != Shots.Num() || Count > WorldBuilderShotLimits::MaxShots)
		{
			Archive.SetError();
		}
		for (int32 Index = 0; Index < Count && not Archive.IsError(); ++Index)
		{
			FWorldBuilderShot& Shot = Shots[Index];
			if (Archive.IsSaving())
			{
				KeepShotInLimits(Shot);
			}
			Archive << Shot.BlendSeconds << Shot.WayStart << Shot.WayEnd;
			if (Archive.IsLoading())
			{
				KeepShotInLimits(Shot);
			}
		}
	}

	void SerializeClipChoices(FArchive& Archive, FWorldBuilderFilmClip& Clip)
	{
		SerializeChoice(Archive, Clip.Track);
		SerializeChoice(Archive, Clip.Preset);
		SerializeChoice(Archive, Clip.Effect);
		SerializeChoice(Archive, Clip.ExplosionSize);
		SerializeChoice(Archive, Clip.FireSize);
	}

	void SerializeClip(FArchive& Archive, FWorldBuilderFilmClip& Clip)
	{
		using namespace WorldBuilderFilmLimits;
		SerializeClipChoices(Archive, Clip);
		if (Archive.IsError())
		{
			return;
		}
		if (Archive.IsSaving())
		{
			WorldBuilderFilmClips::KeepInLimits(Clip);
		}
		Archive << Clip.Film << Clip.Start << Clip.Seconds << Clip.FadeIn << Clip.FadeOut << Clip.SoundOffset << Clip.Volume;
		Archive << Clip.Position.X << Clip.Position.Y << Clip.SunYaw << Clip.SunHeight << Clip.SunBrightness << Clip.FogDensity;
		WorldBuilderTriggerFile::SerializeText(Archive, Clip.SoundId, MaxSoundIdLength);
		WorldBuilderTriggerFile::SerializeText(Archive, Clip.Text, MaxTextLength);
		WorldBuilderTriggerFile::SerializeText(Archive, Clip.SecondText, MaxSecondTextLength);
		if (Archive.IsLoading())
		{
			WorldBuilderFilmClips::KeepInLimits(Clip);
		}
	}

	void SerializeMarker(FArchive& Archive, FWorldBuilderFilmMarker& Marker)
	{
		SerializeChoice(Archive, Marker.Color);
		if (Archive.IsError())
		{
			return;
		}
		if (Archive.IsSaving())
		{
			WorldBuilderFilmClips::KeepInLimits(Marker);
		}
		Archive << Marker.Film << Marker.Seconds;
		WorldBuilderTriggerFile::SerializeText(Archive, Marker.Note, WorldBuilderFilmLimits::MaxNoteLength);
		if (Archive.IsLoading())
		{
			WorldBuilderFilmClips::KeepInLimits(Marker);
		}
	}

	template <typename ItemType>
	void SerializeList(FArchive& Archive, TArray<ItemType>& Items, const int32 Limit,
	                   void (*const SerializeItem)(FArchive&, ItemType&))
	{
		if (Archive.IsError())
		{
			return;
		}
		int32 Count = Items.Num();
		Archive << Count;
		if (Archive.IsError() || Count < 0 || Count > Limit)
		{
			Archive.SetError();
			return;
		}
		if (Archive.IsLoading())
		{
			Items.SetNum(Count);
		}
		for (int32 Index = 0; Index < Count && not Archive.IsError(); ++Index)
		{
			SerializeItem(Archive, Items[Index]);
		}
	}
}

void WorldBuilderFilmFile::Serialize(FArchive& Archive, FWorldBuilderMission& Mission)
{
	using namespace WorldBuilderFilmFilePrivate;
	uint8 Layout = LayoutVersion;
	Archive << Layout;
	if (Archive.IsError() || Layout != LayoutVersion)
	{
		Archive.SetError();
		return;
	}
	SerializeShots(Archive, Mission.Shots);
	SerializeList(Archive, Mission.FilmClips, WorldBuilderFilmLimits::MaxClips, SerializeClip);
	SerializeList(Archive, Mission.FilmMarkers, WorldBuilderFilmLimits::MaxMarkers, SerializeMarker);
	if (Archive.IsLoading() && Archive.Tell() != Archive.TotalSize())
	{
		Archive.SetError();
	}
}
