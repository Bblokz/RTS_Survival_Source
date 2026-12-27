// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmHandles.h"

#include "Algo/StableSort.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "WorldBuilderFilmEditor.h"

#define LOCTEXT_NAMESPACE "WorldBuilderFilmHandles"

namespace WorldBuilderFilmHandlesPrivate
{
	using EHandle = EWorldBuilderFilmHandle;

	// Nearer to each other than this, the start and the end of a shot are one place for the mouse.
	constexpr double SamePlaceCm = 100.0;

	void AddShot(const FWorldBuilderMission& Mission, const int32 Index, TArray<FWorldBuilderFilmHandle>& Handles)
	{
		const FWorldBuilderShot& Shot = Mission.Shots[Index];
		const FWorldBuilderFilmItem Item{EWorldBuilderFilmItem::Shot, Index};
		const FVector2D Start = WorldBuilderShots::GetStartView(Shot).Focus;
		const FVector2D End = WorldBuilderShots::GetEndView(Shot).Focus;
		if (FVector2D::Distance(Start, End) < SamePlaceCm)
		{
			Handles.Add({EHandle::Shot, Item, Start});
			return;
		}
		Handles.Add({EHandle::ShotEnd, Item, End});
		Handles.Add({EHandle::ShotStart, Item, Start});
	}

	bool GetHasPlace(const FWorldBuilderFilmClip& Clip)
	{
		return Clip.Track == EWorldBuilderFilmTrack::World
			&& (Clip.Effect == EWorldBuilderFilmEffect::Explosion || Clip.Effect == EWorldBuilderFilmEffect::Fire);
	}

	void MoveShot(FWorldBuilderShot& Shot, const EHandle Kind, const FVector2D& Place)
	{
		const FWorldBuilderView Now = Kind == EHandle::ShotEnd ? WorldBuilderShots::GetEndView(Shot) : WorldBuilderShots::GetStartView(Shot);
		if (Now.Focus.Equals(Place))
		{
			// Back where it was, a shot that was cut keeps its part of the longer way.
			return;
		}
		WorldBuilderShots::MakeWhole(Shot);
		if (Kind != EHandle::ShotEnd)
		{
			Shot.From.Focus = Place;
		}
		if (Kind != EHandle::ShotStart)
		{
			Shot.To.Focus = Place;
		}
	}
}

TArray<FWorldBuilderFilmHandle> WorldBuilderFilmHandles::List(const FWorldBuilderMission& Mission, const int32 Film,
                                                              const FWorldBuilderFilmItem& Selected)
{
	using namespace WorldBuilderFilmHandlesPrivate;
	TArray<FWorldBuilderFilmHandle> Handles;
	for (int32 Index = 0; Index < Mission.FilmClips.Num(); ++Index)
	{
		const FWorldBuilderFilmClip& Clip = Mission.FilmClips[Index];
		if (Clip.Film == Film && GetHasPlace(Clip))
		{
			Handles.Add({EHandle::Effect, {EWorldBuilderFilmItem::Clip, Index}, Clip.Position});
		}
	}
	for (int32 Index = 0; Index < Mission.Shots.Num(); ++Index)
	{
		if (Mission.Shots[Index].Flight == Film)
		{
			AddShot(Mission, Index, Handles);
		}
	}
	Algo::StableSortBy(Handles, [&Selected](const FWorldBuilderFilmHandle& Handle) { return Handle.Item == Selected ? 1 : 0; });
	return Handles;
}

TOptional<FWorldBuilderFilmHandle> WorldBuilderFilmHandles::FindNear(const TArray<FWorldBuilderFilmHandle>& Handles,
                                                                     const FWorldBuilderFilmItem& Selected, const FVector2D& Place,
                                                                     const double Radius)
{
	TOptional<FWorldBuilderFilmHandle> Found;
	double Nearest = Radius;
	for (const FWorldBuilderFilmHandle& Handle : Handles)
	{
		const double Distance = FVector2D::Distance(Handle.Place, Place);
		if (Distance > Radius)
		{
			continue;
		}
		const bool bIsChosen = Handle.Item == Selected;
		const bool bFoundChosen = Found.IsSet() && Found->Item == Selected;
		// What is drawn later lies on top, so of two at the same distance it counts.
		if ((bIsChosen && not bFoundChosen) || (bIsChosen == bFoundChosen && Distance <= Nearest))
		{
			Found = Handle;
			Nearest = Distance;
		}
	}
	return Found;
}

FWorldBuilderFilmHandle WorldBuilderFilmHandles::Grab(const FWorldBuilderFilmHandle& Handle, const bool bOnlyEnd)
{
	FWorldBuilderFilmHandle Held = Handle;
	if (bOnlyEnd && Held.Kind == EWorldBuilderFilmHandle::Shot)
	{
		Held.Kind = EWorldBuilderFilmHandle::ShotEnd;
	}
	return Held;
}

void WorldBuilderFilmHandles::Move(FWorldBuilderFilmEditor& Film, const FWorldBuilderFilmHandle& Handle, const FVector2D& Place,
                                   const double HalfExtentCm, const bool bIsFinal)
{
	if (not (Film.GetSelected() == Handle.Item) || Place.ContainsNaN())
	{
		return;
	}
	const FVector2D Inside = Place.ClampAxes(-HalfExtentCm, HalfExtentCm);
	if (Handle.Kind == EWorldBuilderFilmHandle::Effect)
	{
		Film.EditClip(LOCTEXT("MoveEffect", "Move an effect of a film"),
		              [&Inside](FWorldBuilderFilmClip& Clip) { Clip.Position = Inside; }, bIsFinal);
		return;
	}
	Film.EditShot(LOCTEXT("MoveCamera", "Move the camera of a shot"), [&Inside, &Handle](FWorldBuilderShot& Shot)
	{
		WorldBuilderFilmHandlesPrivate::MoveShot(Shot, Handle.Kind, Inside);
	}, bIsFinal);
}

#undef LOCTEXT_NAMESPACE
