// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmTimeline.h"

#include "WorldBuilderMission.h"

namespace WorldBuilderFilmTimelinePrivate
{
	using EItem = EWorldBuilderFilmItem;
	using EGrip = EWorldBuilderFilmGrip;

	TArray<int32> ListShotIndexes(const FWorldBuilderMission& Mission, const int32 Film)
	{
		TArray<int32> Indexes;
		for (int32 Index = 0; Index < Mission.Shots.Num(); ++Index)
		{
			if (Mission.Shots[Index].Flight == Film)
			{
				Indexes.Add(Index);
			}
		}
		return Indexes;
	}

	void ConsiderSnap(FWorldBuilderFilmSnap& Snap, const float Proposed, const float Edge, const float Reach)
	{
		const float Distance = FMath::Abs(Proposed - Edge);
		if (not FMath::IsFinite(Edge) || Edge < 0.f || Distance > Reach)
		{
			return;
		}
		const float Best = FMath::Abs(Proposed - Snap.Seconds);
		if (not Snap.Line.IsSet() || Distance < Best || (Distance == Best && Edge < Snap.Seconds))
		{
			Snap.Seconds = Edge;
			Snap.Line = Edge;
		}
	}

	void SnapToShots(FWorldBuilderFilmSnap& Snap, const FWorldBuilderMission& Mission, const int32 Film,
	                 const FWorldBuilderFilmItem& Ignored, const float Seconds, const float Reach)
	{
		float Start = 0.f;
		for (int32 Index = 0; Index < Mission.Shots.Num(); ++Index)
		{
			const FWorldBuilderShot& Shot = Mission.Shots[Index];
			if (Shot.Flight != Film)
			{
				continue;
			}
			const float End = Start + Shot.Seconds;
			if (Ignored != FWorldBuilderFilmItem(EItem::Shot, Index))
			{
				ConsiderSnap(Snap, Seconds, Start, Reach);
				ConsiderSnap(Snap, Seconds, End, Reach);
			}
			Start = End;
		}
	}

	void TrimShot(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item, const EGrip Grip, const float Seconds)
	{
		const float Start = WorldBuilderFilmTimeline::GetStart(Mission, Item);
		FWorldBuilderShot& Shot = Mission.Shots[Item.Index];
		const float Length = Grip == EGrip::StartEdge ? Start + Shot.Seconds - Seconds : Seconds - Start;
		Shot.Seconds = FMath::Clamp(Length, WorldBuilderShotLimits::MinSeconds, WorldBuilderShotLimits::MaxSeconds);
	}

	void TrimClip(FWorldBuilderFilmClip& Clip, const EGrip Grip, const float Seconds, const float SoundSeconds)
	{
		using namespace WorldBuilderFilmLimits;
		const bool bIsHeard = Clip.GetIsHeard();
		if (Grip == EGrip::StartEdge)
		{
			const float End = Clip.GetEnd();
			const float Earliest = FMath::Max3(0.f, End - MaxClipSeconds, bIsHeard ? Clip.Start - Clip.SoundOffset : 0.f);
			const float OffsetLimit = bIsHeard ? Clip.Start + (MaxClipSeconds - Clip.SoundOffset) : MaxStartSeconds;
			const float Latest = FMath::Max(Clip.Start, FMath::Min3(End - MinClipSeconds, MaxStartSeconds, OffsetLimit));
			const float Start = FMath::Clamp(Seconds, Earliest, Latest);
			const float Change = Start - Clip.Start;
			// What was cut off a title begins with its first letter again once it reaches back so far.
			const float ReadOffset = Clip.SoundOffset > 0.f ? FMath::Max(Clip.SoundOffset + Change, 0.f) : 0.f;
			Clip.SoundOffset = bIsHeard ? Clip.SoundOffset + Change : ReadOffset;
			Clip.Start = Start;
			Clip.Seconds -= Change;
		}
		else
		{
			const bool bHasSoundEnd = bIsHeard && FMath::IsFinite(SoundSeconds) && SoundSeconds > 0.f;
			const float Limit = bHasSoundEnd ? SoundSeconds - Clip.SoundOffset : MaxClipSeconds;
			const float MaxSeconds = FMath::Clamp(Limit, MinClipSeconds, MaxClipSeconds);
			Clip.Seconds = FMath::Clamp(Seconds - Clip.Start, MinClipSeconds, MaxSeconds);
		}
		WorldBuilderFilmClips::KeepInLimits(Clip);
	}

	FWorldBuilderFilmItem SplitClip(FWorldBuilderMission& Mission, const int32 Index, const float Seconds)
	{
		using namespace WorldBuilderFilmLimits;
		const FWorldBuilderFilmClip& Clip = Mission.FilmClips[Index];
		const float FirstSeconds = Seconds - Clip.Start;
		const float SecondSeconds = Clip.Seconds - FirstSeconds;
		const bool bIsTitle = Clip.Track == EWorldBuilderFilmTrack::Title;
		const float Offset = FMath::Min(Clip.SoundOffset + (Clip.GetIsHeard() || bIsTitle ? FirstSeconds : 0.f),
		                                bIsTitle ? MaxClipSeconds : TNumericLimits<float>::Max());
		// Splitting an effect could start it twice or change where its transition begins.
		const bool bCanSplit = Clip.Track != EWorldBuilderFilmTrack::World || Clip.Effect == EWorldBuilderFilmEffect::Fire;
		if (Mission.FilmClips.Num() >= MaxClips || not bCanSplit || Seconds > MaxStartSeconds || Offset > MaxClipSeconds
			|| Seconds < Clip.Start + MinClipSeconds || Seconds > Clip.GetEnd() - MinClipSeconds)
		{
			return FWorldBuilderFilmItem();
		}
		FWorldBuilderFilmClip Second = Clip;
		Second.Start = Seconds;
		Second.Seconds = SecondSeconds;
		Second.FadeIn = 0.f;
		Second.SoundOffset = Offset;

		FWorldBuilderFilmClip& First = Mission.FilmClips[Index];
		First.Seconds = FirstSeconds;
		First.FadeOut = 0.f;
		WorldBuilderFilmClips::KeepInLimits(First);
		return WorldBuilderFilmTimeline::AddClip(Mission, Second);
	}

	FWorldBuilderFilmItem SplitShot(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item, const float Seconds)
	{
		using namespace WorldBuilderShotLimits;
		const FWorldBuilderShot& Shot = Mission.Shots[Item.Index];
		const float FirstSeconds = Seconds - WorldBuilderFilmTimeline::GetStart(Mission, Item);
		const float SecondSeconds = Shot.Seconds - FirstSeconds;
		if (Mission.Shots.Num() >= MaxShots || FirstSeconds < MinSeconds || SecondSeconds < MinSeconds)
		{
			return FWorldBuilderFilmItem();
		}
		const float Way = FMath::LerpStable(Shot.WayStart, Shot.WayEnd, FirstSeconds / Shot.Seconds);
		// The map file would reset a shorter path and change the camera after reloading.
		if (Way - Shot.WayStart < MinWayPart || Shot.WayEnd - Way < MinWayPart)
		{
			return FWorldBuilderFilmItem();
		}
		FWorldBuilderShot Second = Shot;
		Second.Seconds = SecondSeconds;
		Second.BlendSeconds = 0.f;
		Second.WayStart = Way;
		Second.Caption.Reset();

		FWorldBuilderShot& First = Mission.Shots[Item.Index];
		First.Seconds = FirstSeconds;
		First.BlendSeconds = FMath::Min(First.BlendSeconds, FirstSeconds);
		First.WayEnd = Way;
		const int32 InsertAt = Item.Index + 1;
		Mission.Shots.Insert(MoveTemp(Second), InsertAt);
		return FWorldBuilderFilmItem(EItem::Shot, InsertAt);
	}
}

bool WorldBuilderFilmTimeline::GetIsValid(const FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item)
{
	switch (Item.Kind)
	{
	case EWorldBuilderFilmItem::Shot:
		return Mission.Shots.IsValidIndex(Item.Index);
	case EWorldBuilderFilmItem::Clip:
		return Mission.FilmClips.IsValidIndex(Item.Index);
	case EWorldBuilderFilmItem::Marker:
		return Mission.FilmMarkers.IsValidIndex(Item.Index);
	default:
		return false;
	}
}

int32 WorldBuilderFilmTimeline::GetFilm(const FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item)
{
	if (not GetIsValid(Mission, Item))
	{
		return INDEX_NONE;
	}
	switch (Item.Kind)
	{
	case EWorldBuilderFilmItem::Shot:
		return Mission.Shots[Item.Index].Flight;
	case EWorldBuilderFilmItem::Clip:
		return Mission.FilmClips[Item.Index].Film;
	default:
		return Mission.FilmMarkers[Item.Index].Film;
	}
}

float WorldBuilderFilmTimeline::GetStart(const FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item)
{
	if (not GetIsValid(Mission, Item))
	{
		return 0.f;
	}
	if (Item.Kind == EWorldBuilderFilmItem::Clip)
	{
		return Mission.FilmClips[Item.Index].Start;
	}
	if (Item.Kind == EWorldBuilderFilmItem::Marker)
	{
		return Mission.FilmMarkers[Item.Index].Seconds;
	}
	float Start = 0.f;
	const int32 Film = Mission.Shots[Item.Index].Flight;
	for (int32 Index = 0; Index < Item.Index; ++Index)
	{
		const FWorldBuilderShot& Shot = Mission.Shots[Index];
		Start += Shot.Flight == Film ? Shot.Seconds : 0.f;
	}
	return Start;
}

float WorldBuilderFilmTimeline::GetSeconds(const FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item)
{
	if (not GetIsValid(Mission, Item))
	{
		return 0.f;
	}
	switch (Item.Kind)
	{
	case EWorldBuilderFilmItem::Shot:
		return Mission.Shots[Item.Index].Seconds;
	case EWorldBuilderFilmItem::Clip:
		return Mission.FilmClips[Item.Index].Seconds;
	default:
		return 0.f;
	}
}

float WorldBuilderFilmTimeline::GetFilmSeconds(const FWorldBuilderMission& Mission, const int32 Film)
{
	float Seconds = 0.f;
	for (const FWorldBuilderShot& Shot : Mission.Shots)
	{
		Seconds += Shot.Flight == Film ? Shot.Seconds : 0.f;
	}
	return Seconds;
}

float WorldBuilderFilmTimeline::GetLastSeconds(const FWorldBuilderMission& Mission, const int32 Film)
{
	float Seconds = GetFilmSeconds(Mission, Film);
	for (const FWorldBuilderFilmClip& Clip : Mission.FilmClips)
	{
		Seconds = Clip.Film == Film ? FMath::Max(Seconds, Clip.GetEnd()) : Seconds;
	}
	for (const FWorldBuilderFilmMarker& Marker : Mission.FilmMarkers)
	{
		Seconds = Marker.Film == Film ? FMath::Max(Seconds, Marker.Seconds) : Seconds;
	}
	return Seconds;
}

float WorldBuilderFilmTimeline::GetShownSeconds(const FWorldBuilderMission& Mission, const int32 Film)
{
	const float FilmSeconds = GetFilmSeconds(Mission, Film);
	float Seconds = FilmSeconds;
	for (const FWorldBuilderFilmClip& Clip : Mission.FilmClips)
	{
		const bool bIsBehind = Clip.Film == Film && Clip.Start >= FilmSeconds;
		Seconds = bIsBehind ? FMath::Max(Seconds, Clip.GetEnd()) : Seconds;
	}
	for (const FWorldBuilderFilmMarker& Marker : Mission.FilmMarkers)
	{
		Seconds = Marker.Film == Film ? FMath::Max(Seconds, Marker.Seconds) : Seconds;
	}
	return Seconds;
}

int32 WorldBuilderFilmTimeline::FindShotAt(const FWorldBuilderMission& Mission, const int32 Film, const float Seconds)
{
	if (not FMath::IsFinite(Seconds))
	{
		return INDEX_NONE;
	}
	int32 Last = INDEX_NONE;
	float End = 0.f;
	for (int32 Index = 0; Index < Mission.Shots.Num(); ++Index)
	{
		const FWorldBuilderShot& Shot = Mission.Shots[Index];
		if (Shot.Flight != Film)
		{
			continue;
		}
		Last = Index;
		End += Shot.Seconds;
		if (Seconds < End)
		{
			break;
		}
	}
	return Last;
}

TMap<int32, int32> WorldBuilderFilmTimeline::FindLanes(const FWorldBuilderMission& Mission, const int32 Film,
                                                      const EWorldBuilderFilmTrack Track)
{
	TArray<int32> Indexes;
	for (int32 Index = 0; Index < Mission.FilmClips.Num(); ++Index)
	{
		const FWorldBuilderFilmClip& Clip = Mission.FilmClips[Index];
		if (Clip.Film == Film && Clip.Track == Track)
		{
			Indexes.Add(Index);
		}
	}
	Indexes.StableSort([&Mission](const int32 Left, const int32 Right)
	{
		return Mission.FilmClips[Left].Start < Mission.FilmClips[Right].Start;
	});
	TMap<int32, int32> Lanes;
	TArray<float> LaneEnds;
	for (const int32 Index : Indexes)
	{
		const FWorldBuilderFilmClip& Clip = Mission.FilmClips[Index];
		int32 Lane = LaneEnds.IndexOfByPredicate([&Clip](const float End)
		{
			return End <= Clip.Start;
		});
		if (Lane == INDEX_NONE)
		{
			Lane = LaneEnds.Add(Clip.GetEnd());
		}
		LaneEnds[Lane] = Clip.GetEnd();
		Lanes.Add(Index, Lane);
	}
	return Lanes;
}

FWorldBuilderFilmSnap WorldBuilderFilmTimeline::Snap(const FWorldBuilderMission& Mission, const int32 Film, const float Seconds,
                                                     const FWorldBuilderFilmItem& Ignored, const TOptional<float>& Playhead,
                                                     const float Reach)
{
	using namespace WorldBuilderFilmTimelinePrivate;
	FWorldBuilderFilmSnap Result;
	if (not FMath::IsFinite(Seconds))
	{
		return Result;
	}
	Result.Seconds = FMath::Max(Seconds, 0.f);
	if (not FMath::IsFinite(Reach) || Reach <= 0.f)
	{
		return Result;
	}
	ConsiderSnap(Result, Seconds, 0.f, Reach);
	if (Playhead.IsSet())
	{
		ConsiderSnap(Result, Seconds, Playhead.GetValue(), Reach);
	}
	SnapToShots(Result, Mission, Film, Ignored, Seconds, Reach);
	for (int32 Index = 0; Index < Mission.FilmClips.Num(); ++Index)
	{
		const FWorldBuilderFilmClip& Clip = Mission.FilmClips[Index];
		if (Clip.Film == Film && Ignored != FWorldBuilderFilmItem(EWorldBuilderFilmItem::Clip, Index))
		{
			ConsiderSnap(Result, Seconds, Clip.Start, Reach);
			ConsiderSnap(Result, Seconds, Clip.GetEnd(), Reach);
		}
	}
	for (int32 Index = 0; Index < Mission.FilmMarkers.Num(); ++Index)
	{
		const FWorldBuilderFilmMarker& Marker = Mission.FilmMarkers[Index];
		if (Marker.Film == Film && Ignored != FWorldBuilderFilmItem(EWorldBuilderFilmItem::Marker, Index))
		{
			ConsiderSnap(Result, Seconds, Marker.Seconds, Reach);
		}
	}
	return Result;
}

FWorldBuilderFilmSnap WorldBuilderFilmTimeline::SnapPiece(const FWorldBuilderMission& Mission, const int32 Film, const float Start,
                                                          const float Seconds, const FWorldBuilderFilmItem& Ignored,
                                                          const TOptional<float>& Playhead, const float Reach)
{
	const FWorldBuilderFilmSnap Front = Snap(Mission, Film, Start, Ignored, Playhead, Reach);
	if (not FMath::IsFinite(Start) || not FMath::IsFinite(Seconds) || Seconds <= 0.f)
	{
		return Front;
	}
	const float End = Start + Seconds;
	const FWorldBuilderFilmSnap Back = Snap(Mission, Film, End, Ignored, Playhead, Reach);
	const float MovedStart = Back.Seconds - Seconds;
	const bool bBackIsNearer = not Front.Line.IsSet() || FMath::Abs(Back.Seconds - End) < FMath::Abs(Front.Seconds - Start);
	if (Back.Line.IsSet() && MovedStart >= 0.f && MovedStart <= WorldBuilderFilmLimits::MaxStartSeconds && bBackIsNearer)
	{
		return FWorldBuilderFilmSnap(MovedStart, Back.Line);
	}
	return Front;
}

FWorldBuilderFilmItem WorldBuilderFilmTimeline::AddClip(FWorldBuilderMission& Mission, const FWorldBuilderFilmClip& Clip)
{
	if (Mission.FilmClips.Num() >= WorldBuilderFilmLimits::MaxClips)
	{
		return FWorldBuilderFilmItem();
	}
	FWorldBuilderFilmClip Copy = Clip;
	WorldBuilderFilmClips::KeepInLimits(Copy);
	return FWorldBuilderFilmItem(EWorldBuilderFilmItem::Clip, Mission.FilmClips.Add(MoveTemp(Copy)));
}

FWorldBuilderFilmItem WorldBuilderFilmTimeline::AddMarker(FWorldBuilderMission& Mission, const FWorldBuilderFilmMarker& Marker)
{
	if (Mission.FilmMarkers.Num() >= WorldBuilderFilmLimits::MaxMarkers)
	{
		return FWorldBuilderFilmItem();
	}
	FWorldBuilderFilmMarker Copy = Marker;
	WorldBuilderFilmClips::KeepInLimits(Copy);
	return FWorldBuilderFilmItem(EWorldBuilderFilmItem::Marker, Mission.FilmMarkers.Add(MoveTemp(Copy)));
}

FWorldBuilderFilmItem WorldBuilderFilmTimeline::AddShot(FWorldBuilderMission& Mission, const FWorldBuilderShot& Shot, const int32 Place)
{
	using namespace WorldBuilderShotLimits;
	if (Mission.Shots.Num() >= MaxShots)
	{
		return FWorldBuilderFilmItem();
	}
	FWorldBuilderShot Copy = Shot;
	Copy.Flight = FMath::Clamp(Copy.Flight, 0, MaxFlight);
	Copy.Seconds = FMath::IsFinite(Copy.Seconds) ? FMath::Clamp(Copy.Seconds, MinSeconds, MaxSeconds) : MinSeconds;
	const float BlendLimit = FMath::Min(MaxBlendSeconds, Copy.Seconds);
	Copy.BlendSeconds = FMath::IsFinite(Copy.BlendSeconds) ? FMath::Clamp(Copy.BlendSeconds, 0.f, BlendLimit) : 0.f;
	if (not FMath::IsFinite(Copy.WayStart) || not FMath::IsFinite(Copy.WayEnd)
		|| Copy.WayStart < 0.f || Copy.WayEnd > 1.f || Copy.WayEnd - Copy.WayStart < MinWayPart)
	{
		const FWorldBuilderShot Default;
		Copy.WayStart = Default.WayStart;
		Copy.WayEnd = Default.WayEnd;
	}
	Copy.Caption.LeftInline(MaxCaptionLength);
	Copy.From = Copy.From.GetClamped();
	Copy.To = Copy.To.GetClamped();

	const TArray<int32> Indexes = WorldBuilderFilmTimelinePrivate::ListShotIndexes(Mission, Copy.Flight);
	const int32 Position = FMath::Clamp(Place, 0, Indexes.Num());
	const int32 InsertAt = Indexes.IsEmpty() ? Mission.Shots.Num()
		: (Indexes.IsValidIndex(Position) ? Indexes[Position] : Indexes.Last() + 1);
	Mission.Shots.Insert(MoveTemp(Copy), InsertAt);
	return FWorldBuilderFilmItem(EWorldBuilderFilmItem::Shot, InsertAt);
}

void WorldBuilderFilmTimeline::Remove(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item)
{
	if (not GetIsValid(Mission, Item))
	{
		return;
	}
	switch (Item.Kind)
	{
	case EWorldBuilderFilmItem::Shot:
		Mission.Shots.RemoveAt(Item.Index);
		break;
	case EWorldBuilderFilmItem::Clip:
		Mission.FilmClips.RemoveAt(Item.Index);
		break;
	default:
		Mission.FilmMarkers.RemoveAt(Item.Index);
		break;
	}
}

void WorldBuilderFilmTimeline::SetStart(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item, const float Seconds)
{
	if (not GetIsValid(Mission, Item) || not FMath::IsFinite(Seconds))
	{
		return;
	}
	const float Start = FMath::Clamp(Seconds, 0.f, WorldBuilderFilmLimits::MaxStartSeconds);
	if (Item.Kind == EWorldBuilderFilmItem::Clip)
	{
		Mission.FilmClips[Item.Index].Start = Start;
	}
	if (Item.Kind == EWorldBuilderFilmItem::Marker)
	{
		Mission.FilmMarkers[Item.Index].Seconds = Start;
	}
}

FWorldBuilderFilmItem WorldBuilderFilmTimeline::MoveShot(FWorldBuilderMission& Mission, const int32 Index, const int32 Place)
{
	if (not Mission.Shots.IsValidIndex(Index))
	{
		return FWorldBuilderFilmItem();
	}
	const TArray<int32> Indexes = WorldBuilderFilmTimelinePrivate::ListShotIndexes(Mission, Mission.Shots[Index].Flight);
	const int32 Destination = FMath::Clamp(Place, 0, Indexes.Num() - 1);
	int32 Position = Indexes.IndexOfByKey(Index);
	while (Position != Destination)
	{
		const int32 Next = Position + (Position < Destination ? 1 : -1);
		Mission.Shots.Swap(Indexes[Position], Indexes[Next]);
		Position = Next;
	}
	return FWorldBuilderFilmItem(EWorldBuilderFilmItem::Shot, Indexes[Destination]);
}

int32 WorldBuilderFilmTimeline::FindPlaceFor(const FWorldBuilderMission& Mission, const int32 Index, const float MiddleSeconds)
{
	if (not Mission.Shots.IsValidIndex(Index) || not FMath::IsFinite(MiddleSeconds))
	{
		return INDEX_NONE;
	}
	const TArray<int32> Indexes = WorldBuilderFilmTimelinePrivate::ListShotIndexes(Mission, Mission.Shots[Index].Flight);
	constexpr float Half = 0.5f;
	float Start = 0.f;
	int32 Place = 0;
	for (const int32 Other : Indexes)
	{
		const float Seconds = Mission.Shots[Other].Seconds;
		if (Other != Index && MiddleSeconds > Start + Seconds * Half)
		{
			++Place;
		}
		Start += Seconds;
	}
	return Place;
}

void WorldBuilderFilmTimeline::Trim(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item, const EWorldBuilderFilmGrip Grip,
                                    const float Seconds, const float SoundSeconds)
{
	using namespace WorldBuilderFilmTimelinePrivate;
	if (not GetIsValid(Mission, Item) || not FMath::IsFinite(Seconds) || Grip == EWorldBuilderFilmGrip::Body)
	{
		return;
	}
	if (Item.Kind == EWorldBuilderFilmItem::Shot)
	{
		TrimShot(Mission, Item, Grip, Seconds);
	}
	if (Item.Kind == EWorldBuilderFilmItem::Clip)
	{
		TrimClip(Mission.FilmClips[Item.Index], Grip, Seconds, SoundSeconds);
	}
}

FWorldBuilderFilmItem WorldBuilderFilmTimeline::Split(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item, const float Seconds)
{
	using namespace WorldBuilderFilmTimelinePrivate;
	if (not GetIsValid(Mission, Item) || not FMath::IsFinite(Seconds))
	{
		return FWorldBuilderFilmItem();
	}
	switch (Item.Kind)
	{
	case EWorldBuilderFilmItem::Shot:
		return SplitShot(Mission, Item, Seconds);
	case EWorldBuilderFilmItem::Clip:
		return SplitClip(Mission, Item.Index, Seconds);
	default:
		return FWorldBuilderFilmItem();
	}
}

FWorldBuilderFilmItem WorldBuilderFilmTimeline::Duplicate(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item)
{
	if (not GetIsValid(Mission, Item))
	{
		return FWorldBuilderFilmItem();
	}
	if (Item.Kind == EWorldBuilderFilmItem::Shot && Mission.Shots.Num() < WorldBuilderShotLimits::MaxShots)
	{
		FWorldBuilderShot Copy = Mission.Shots[Item.Index];
		const int32 InsertAt = Item.Index + 1;
		Mission.Shots.Insert(MoveTemp(Copy), InsertAt);
		return FWorldBuilderFilmItem(EWorldBuilderFilmItem::Shot, InsertAt);
	}
	if (Item.Kind == EWorldBuilderFilmItem::Clip)
	{
		FWorldBuilderFilmClip Copy = Mission.FilmClips[Item.Index];
		Copy.Start = Copy.GetEnd();
		return Copy.Start <= WorldBuilderFilmLimits::MaxStartSeconds ? AddClip(Mission, Copy) : FWorldBuilderFilmItem();
	}
	return FWorldBuilderFilmItem();
}
