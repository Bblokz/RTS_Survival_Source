// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFilmEditor.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "WorldBuilderFollow.h"
#include "WorldBuilderMissionEditor.h"

#define LOCTEXT_NAMESPACE "WorldBuilderFilmEditor"

namespace WorldBuilderFilmEditorPrivate
{
	using EItem = EWorldBuilderFilmItem;
	using EGrip = EWorldBuilderFilmGrip;

	constexpr float MagnetPixels = 10.f;
	constexpr float Half = 0.5f;
	constexpr float MusicFadeSeconds = 0.5f;

	bool IsInFilm(const FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item, const int32 Film)
	{
		return WorldBuilderFilmTimeline::GetIsValid(Mission, Item) && WorldBuilderFilmTimeline::GetFilm(Mission, Item) == Film;
	}

	FWorldBuilderFilmItem DragShot(FWorldBuilderMission& Mission, const int32 Index, const float Start, const float Duration)
	{
		using namespace WorldBuilderFilmTimeline;
		const int32 Place = FindPlaceFor(Mission, Index, Start + Duration * Half);
		return Place == INDEX_NONE ? FWorldBuilderFilmItem(EItem::Shot, Index) : MoveShot(Mission, Index, Place);
	}

	TOptional<float> PlaceDraggedItem(FWorldBuilderMission& Mission, const FWorldBuilderFilmItem& Item, const EGrip Grip,
	                                 const FWorldBuilderFilmSnap& Snap, const float Proposed, const float SoundSeconds)
	{
		using namespace WorldBuilderFilmTimeline;
		const float At = Snap.Line.IsSet() ? Snap.Seconds : Proposed;
		if (Grip == EGrip::Body)
		{
			SetStart(Mission, Item, At);
		}
		else
		{
			Trim(Mission, Item, Grip, At, SoundSeconds);
		}
		const float Start = GetStart(Mission, Item);
		const float Edge = Grip == EGrip::EndEdge ? Start + GetSeconds(Mission, Item) : Start;
		const bool bHoldsShotStart = Item.Kind == EItem::Shot && Grip == EGrip::StartEdge;
		return bHoldsShotStart || FMath::IsNearlyEqual(Edge, At) ? Snap.Line : TOptional<float>();
	}

	template <typename ItemType>
	void RestoreItem(TArray<ItemType>& Items, const TArray<ItemType>& Before, const int32 Index)
	{
		if (Items.IsValidIndex(Index) && Before.IsValidIndex(Index))
		{
			Items[Index] = Before[Index];
		}
	}

	void KeepShotInLimits(FWorldBuilderShot& Shot, const FWorldBuilderShot& Before)
	{
		using namespace WorldBuilderShotLimits;
		Shot.Flight = FMath::Clamp(Shot.Flight, WorldBuilderFilmList::Intro, MaxFlight);
		Shot.Seconds = FMath::IsFinite(Shot.Seconds) ? FMath::Clamp(Shot.Seconds, MinSeconds, MaxSeconds) : Before.Seconds;
		if (Shot.BlendSeconds != Before.BlendSeconds)
		{
			const float Limit = FMath::Min(MaxBlendSeconds, Shot.Seconds);
			Shot.BlendSeconds = FMath::IsFinite(Shot.BlendSeconds) ? FMath::Clamp(Shot.BlendSeconds, 0.f, Limit) : Before.BlendSeconds;
		}
		const bool bKeepsPath = FMath::IsFinite(Shot.WayStart) && FMath::IsFinite(Shot.WayEnd)
			&& Shot.WayStart >= 0.f && Shot.WayEnd <= 1.f && Shot.WayEnd - Shot.WayStart >= MinWayPart;
		Shot.WayStart = bKeepsPath ? Shot.WayStart : Before.WayStart;
		Shot.WayEnd = bKeepsPath ? Shot.WayEnd : Before.WayEnd;
		Shot.Caption.LeftInline(MaxCaptionLength);
		Shot.From = Shot.From.GetClamped();
		Shot.To = Shot.To.GetClamped();
	}

	const FWorldBuilderOwnSound* ImportSound(FWorldBuilderMission& Mission, const FWorldBuilderOwnSound& Sound, int64& Bytes, FText& Error)
	{
		using namespace WorldBuilderOwnSoundLimits;
		const FText Damaged = LOCTEXT("InvalidSound", "This imported sound is damaged.");
		if (const FWorldBuilderOwnSound* const Existing = WorldBuilderOwnSounds::Find(Mission.OwnSounds, Sound.Id))
		{
			return Existing;
		}
		if (Mission.OwnSounds.Num() >= MaxSounds)
		{
			Error = LOCTEXT("TooManySounds", "This map has the maximum number of imported sounds.");
			return nullptr;
		}
		if (not Sound.Data || not Sound.Data->GetIsGood())
		{
			Error = Damaged;
			return nullptr;
		}
		const int64 SoundBytes = Sound.Data->GetBytes();
		if (SoundBytes > MaxMapBytes - Bytes)
		{
			Error = LOCTEXT("TooManySoundBytes", "This map has reached the size limit for imported sounds.");
			return nullptr;
		}
		if (not Sound.Id.Equals(WorldBuilderOwnSounds::MakeId(*Sound.Data), ESearchCase::CaseSensitive))
		{
			Error = Damaged;
			return nullptr;
		}
		FWorldBuilderOwnSound Added = Sound;
		WorldBuilderOwnSounds::KeepInLimits(Added);
		Added.Name = WorldBuilderOwnSounds::MakeName(Mission.OwnSounds, Added.Name);
		Bytes += SoundBytes;
		return &Mission.OwnSounds.Add_GetRef(MoveTemp(Added));
	}

	FWorldBuilderFilmClip MakeOwnSoundClip(const FWorldBuilderOwnSound& Sound, const int32 Film)
	{
		FWorldBuilderFilmClip Clip;
		Clip.Film = Film;
		Clip.SoundId = Sound.Id;
		Clip.Track = Sound.Track;
		Clip.Seconds = Sound.GetSeconds();
		const float Fade = Clip.Track == EWorldBuilderFilmTrack::Music ? FMath::Min(MusicFadeSeconds, Clip.Seconds) : 0.f;
		Clip.FadeIn = Fade;
		Clip.FadeOut = Fade;
		WorldBuilderFilmClips::KeepInLimits(Clip);
		return Clip;
	}

	FText AddOwnSoundPiece(FWorldBuilderMission& Mission, FWorldBuilderFilmClip Clip, FWorldBuilderFilmItem& Last, float& Next)
	{
		if (not FMath::IsFinite(Next))
		{
			return LOCTEXT("InvalidPieceTime", "Choose a time on the timeline.");
		}
		const bool bFirst = not Last.GetIsSet();
		if (not bFirst && Next > WorldBuilderFilmLimits::MaxStartSeconds)
		{
			return LOCTEXT("PieceTimeLimit", "This piece would start past the timeline limit.");
		}
		Clip.Start = Next;
		const FWorldBuilderFilmItem Added = WorldBuilderFilmTimeline::AddClip(Mission, Clip);
		if (not Added.GetIsSet())
		{
			return LOCTEXT("PieceCountLimit", "This map has the maximum number of timeline pieces.");
		}
		Last = Added;
		Next = Mission.FilmClips[Added.Index].GetEnd();
		return FText::GetEmpty();
	}

	bool UsesOwnSound(const FWorldBuilderFilmClip& Clip, const FString& Id)
	{
		return Clip.SoundId.Equals(Id, ESearchCase::CaseSensitive);
	}

	void ReplaceOwnSoundInClip(FWorldBuilderFilmClip& Clip, const FWorldBuilderOwnSound& Sound, const float OldLength,
	                           const float StartMoved)
	{
		constexpr float WholeTolerance = 0.05f;
		// With another fade or loudness it is as long as it was, and then the piece keeps its edges.
		const bool bKeepsAudio = StartMoved == 0.f && (UsesOwnSound(Clip, Sound.Id) || Sound.GetSeconds() == OldLength);
		Clip.SoundId = Sound.Id;
		Clip.Track = Sound.Track;
		if (bKeepsAudio)
		{
			return;
		}
		const float NewLength = Sound.GetSeconds();
		const bool bWasWhole = FMath::IsNearlyZero(Clip.SoundOffset, WholeTolerance)
			&& FMath::IsNearlyEqual(Clip.Seconds, OldLength, WholeTolerance);
		const float Offset = Clip.SoundOffset - StartMoved;
		const float Delay = FMath::Max(0.f, -Offset);
		const float NewOffset = FMath::Max(0.f, Offset);
		const float Length = FMath::Min(Clip.Seconds - Delay, NewLength - NewOffset);
		// A smaller remnant cannot survive the film file's minimum clip length.
		const bool bKeepsPart = not bWasWhole && FMath::IsFinite(Length) && Length >= WorldBuilderFilmLimits::MinClipSeconds;
		if (not bWasWhole && not bKeepsPart && Length > 0.f)
		{
			// It keeps the end that it had, or it would run into the next one.
			constexpr float Shortest = WorldBuilderFilmLimits::MinClipSeconds;
			Clip.Start = FMath::Max(Clip.Start, Clip.GetEnd() - Shortest);
			Clip.SoundOffset = FMath::Clamp(Offset + FMath::Max(Clip.Seconds - Shortest, 0.f), 0.f, FMath::Max(NewLength - Shortest, 0.f));
			Clip.Seconds = Shortest;
			WorldBuilderFilmClips::KeepInLimits(Clip);
			return;
		}
		Clip.Start += bKeepsPart ? Delay : 0.f;
		Clip.SoundOffset = bKeepsPart ? NewOffset : 0.f;
		Clip.Seconds = bKeepsPart ? Length : NewLength;
		WorldBuilderFilmClips::KeepInLimits(Clip);
	}

	void ChangeOwnSound(FWorldBuilderMission& Mission, FWorldBuilderOwnSound& Sound, const TFunctionRef<void(FWorldBuilderOwnSound&)> Change)
	{
		const FWorldBuilderOwnSound Before = Sound;
		Change(Sound);
		Sound.Id = Before.Id;
		Sound.Data = Before.Data;
		WorldBuilderOwnSounds::KeepInLimits(Sound);
		if (not Sound.Name.Equals(Before.Name, ESearchCase::CaseSensitive))
		{
			FString Wanted;
			Swap(Wanted, Sound.Name);
			Sound.Name = WorldBuilderOwnSounds::MakeName(Mission.OwnSounds, Wanted);
		}
		if (Sound.Track == Before.Track)
		{
			return;
		}
		for (FWorldBuilderFilmClip& Clip : Mission.FilmClips)
		{
			if (UsesOwnSound(Clip, Sound.Id))
			{
				Clip.Track = Sound.Track;
			}
		}
	}

	FWorldBuilderFilmItem GetSelectionAfterSoundRemoval(const FWorldBuilderMission& Mission, FWorldBuilderFilmItem Item, const FString& Id)
	{
		if (Item.Kind != EItem::Clip || not Mission.FilmClips.IsValidIndex(Item.Index))
		{
			return Item;
		}
		if (UsesOwnSound(Mission.FilmClips[Item.Index], Id))
		{
			return FWorldBuilderFilmItem();
		}
		const int32 SelectedIndex = Item.Index;
		for (int32 Index = 0; Index < SelectedIndex; ++Index)
		{
			Item.Index -= UsesOwnSound(Mission.FilmClips[Index], Id);
		}
		return Item;
	}
}

void FWorldBuilderFilmEditor::Begin(FWorldBuilderMissionEditor& Mission)
{
	*this = FWorldBuilderFilmEditor();
	M_Mission = &Mission;
}

bool FWorldBuilderFilmEditor::GetIsReady() const
{
	return M_Mission && M_Mission->M_Document;
}

int32 FWorldBuilderFilmEditor::GetFilm() const
{
	return GetIsReady() ? M_Mission->GetOpenFilm() : WorldBuilderFilmList::Intro;
}

void FWorldBuilderFilmEditor::OpenFilm(const int32 Number)
{
	if (GetIsReady())
	{
		M_Mission->OpenFilm(Number);
	}
}

float FWorldBuilderFilmEditor::GetFilmSeconds() const
{
	const FWorldBuilderMission* const Mission = GetMission();
	return Mission ? WorldBuilderFilmTimeline::GetFilmSeconds(*Mission, GetFilm()) : 0.f;
}

const FWorldBuilderMission* FWorldBuilderFilmEditor::GetMission() const
{
	return GetIsReady() ? &M_Mission->M_Document->Mission : nullptr;
}

void FWorldBuilderFilmEditor::Select(const FWorldBuilderFilmItem& Item)
{
	using namespace WorldBuilderFilmEditorPrivate;
	const FWorldBuilderMission* const Mission = GetMission();
	const bool bIsShot = Item.Kind == EItem::Shot;
	const bool bCanSelect = Mission && (bIsShot ? WorldBuilderFilmTimeline::GetIsValid(*Mission, Item)
		: IsInFilm(*Mission, Item, GetFilm()));
	M_Selected = bCanSelect ? Item : FWorldBuilderFilmItem();
	if (not Mission)
	{
		return;
	}
	const int32 Shot = M_Selected.Kind == EItem::Shot ? M_Selected.Index : INDEX_NONE;
	if (M_Mission->GetSelectedShot() != Shot)
	{
		M_Mission->SelectShot(Shot);
	}
}

const FWorldBuilderFilmClip* FWorldBuilderFilmEditor::GetClip() const
{
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission || M_Selected.Kind != EWorldBuilderFilmItem::Clip
		|| not WorldBuilderFilmEditorPrivate::IsInFilm(*Mission, M_Selected, GetFilm()))
	{
		return nullptr;
	}
	return &Mission->FilmClips[M_Selected.Index];
}

const FWorldBuilderFilmMarker* FWorldBuilderFilmEditor::GetMarker() const
{
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission || M_Selected.Kind != EWorldBuilderFilmItem::Marker
		|| not WorldBuilderFilmEditorPrivate::IsInFilm(*Mission, M_Selected, GetFilm()))
	{
		return nullptr;
	}
	return &Mission->FilmMarkers[M_Selected.Index];
}

void FWorldBuilderFilmEditor::FollowSelection(const FWorldBuilderMission& Before)
{
	const FWorldBuilderMission* const Mission = GetMission();
	const bool bIsClip = M_Selected.Kind == EWorldBuilderFilmItem::Clip;
	if (not Mission || (not bIsClip && M_Selected.Kind != EWorldBuilderFilmItem::Marker))
	{
		return;
	}
	const int32 Place = bIsClip ? WorldBuilderFollow::Find(Before.FilmClips, Mission->FilmClips, M_Selected.Index)
	                            : WorldBuilderFollow::Find(Before.FilmMarkers, Mission->FilmMarkers, M_Selected.Index);
	if (Place == INDEX_NONE)
	{
		ClearSelection();
		return;
	}
	M_Selected.Index = Place;
}

void FWorldBuilderFilmEditor::CheckSelection()
{
	using namespace WorldBuilderFilmEditorPrivate;
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission)
	{
		return;
	}
	// Undo or redo may already have replaced the arrays that a drag was editing.
	M_Drag.Reset();
	M_SnapLine.Reset();
	const FWorldBuilderFilmItem Shot(EItem::Shot, M_Mission->GetSelectedShot());
	if (IsInFilm(*Mission, Shot, GetFilm()))
	{
		Select(Shot);
	}
	else if (M_Selected.Kind == EItem::Shot || not IsInFilm(*Mission, M_Selected, GetFilm()))
	{
		ClearSelection();
	}
	SetPlayhead(M_Playhead);
}

void FWorldBuilderFilmEditor::SetPlayhead(const float Seconds)
{
	const FWorldBuilderMission* const Mission = GetMission();
	if (Mission && FMath::IsFinite(Seconds))
	{
		M_Playhead = FMath::Clamp(Seconds, 0.f, WorldBuilderFilmTimeline::GetLastSeconds(*Mission, GetFilm()));
	}
}

float FWorldBuilderFilmEditor::GetReach() const
{
	return bM_HasMagnet ? M_View.GetSecondsFor(WorldBuilderFilmEditorPrivate::MagnetPixels) : 0.f;
}

FWorldBuilderFilmSnap FWorldBuilderFilmEditor::SnapPlayhead(const float Seconds) const
{
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission || not FMath::IsFinite(Seconds))
	{
		return FWorldBuilderFilmSnap(M_Playhead, TOptional<float>());
	}
	const float Time = FMath::Clamp(Seconds, 0.f, WorldBuilderFilmTimeline::GetLastSeconds(*Mission, GetFilm()));
	return WorldBuilderFilmTimeline::Snap(*Mission, GetFilm(), Time, FWorldBuilderFilmItem(), TOptional<float>(), GetReach());
}

void FWorldBuilderFilmEditor::JumpToEdge(const bool bForward)
{
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission)
	{
		return;
	}
	const int32 Film = GetFilm();
	TOptional<float> Nearest;
	const auto Consider = [this, bForward, &Nearest](const float Edge)
	{
		const bool bIsBeyond = bForward ? Edge > M_Playhead : Edge < M_Playhead;
		const bool bIsCloser = not Nearest.IsSet() || (bForward ? Edge < Nearest.GetValue() : Edge > Nearest.GetValue());
		if (bIsBeyond && bIsCloser)
		{
			Nearest = Edge;
		}
	};
	Consider(0.f);
	float End = 0.f;
	for (const FWorldBuilderShot& Shot : Mission->Shots)
	{
		if (Shot.Flight == Film)
		{
			End += Shot.Seconds;
			Consider(End);
		}
	}
	for (const FWorldBuilderFilmClip& Clip : Mission->FilmClips)
	{
		if (Clip.Film == Film)
		{
			Consider(Clip.Start);
			Consider(Clip.GetEnd());
		}
	}
	for (const FWorldBuilderFilmMarker& Marker : Mission->FilmMarkers)
	{
		if (Marker.Film == Film)
		{
			Consider(Marker.Seconds);
		}
	}
	if (Nearest.IsSet())
	{
		SetPlayhead(Nearest.GetValue());
		M_View.Reveal(M_Playhead);
	}
}

void FWorldBuilderFilmEditor::SetTool(const EWorldBuilderFilmTool Tool)
{
	if (Tool != M_Tool)
	{
		CancelDrag();
		M_Tool = Tool;
	}
}

void FWorldBuilderFilmEditor::BeginDrag(const FWorldBuilderFilmItem& Item, const EWorldBuilderFilmGrip Grip, const float Seconds,
                                        const float SoundSeconds)
{
	using namespace WorldBuilderFilmEditorPrivate;
	const FWorldBuilderFilmItem Held = Item;
	CancelDrag();
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission || not IsInFilm(*Mission, Held, GetFilm()) || not FMath::IsFinite(Seconds)
		|| (Held.Kind == EItem::Marker && Grip != EGrip::Body))
	{
		return;
	}
	M_Mission->FinishEdit();
	Select(Held);
	FDrag& Drag = M_Drag.Emplace();
	Drag.Item = Held;
	Drag.Grip = Grip;
	Drag.SoundSeconds = SoundSeconds;
	Drag.OriginStart = WorldBuilderFilmTimeline::GetStart(*Mission, Held);
	Drag.OriginEnd = Drag.OriginStart + WorldBuilderFilmTimeline::GetSeconds(*Mission, Held);
	Drag.Offset = Seconds - (Grip == EGrip::EndEdge ? Drag.OriginEnd : Drag.OriginStart);
	switch (Held.Kind)
	{
	case EItem::Shot:
		Drag.Shots = Mission->Shots;
		break;
	case EItem::Clip:
		Drag.Clips = Mission->FilmClips;
		break;
	default:
		Drag.Markers = Mission->FilmMarkers;
		break;
	}
}

void FWorldBuilderFilmEditor::DragTo(const float Seconds, const bool bIgnoresMagnet)
{
	using namespace WorldBuilderFilmEditorPrivate;
	using namespace WorldBuilderFilmTimeline;
	if (not GetIsReady() || not M_Drag.IsSet() || not FMath::IsFinite(Seconds))
	{
		return;
	}
	FWorldBuilderMission& Mission = M_Mission->M_Document->Mission;
	FDrag& Drag = M_Drag.GetValue();
	if (Drag.bHasChanged && not M_Mission->M_PendingBefore.IsSet())
	{
		CheckSelection();
		return;
	}
	const FWorldBuilderFilmItem Item = Drag.Item;
	const EGrip Grip = Drag.Grip;
	const float Origin = Grip == EGrip::EndEdge ? Drag.OriginEnd : Drag.OriginStart;
	const float Proposed = Seconds - Drag.Offset;
	if (not FMath::IsFinite(Proposed))
	{
		return;
	}
	PutDragBack(Mission);
	M_SnapLine.Reset();
	if (Seconds == Origin + Drag.Offset || Proposed == Origin)
	{
		Select(Item);
		return;
	}
	if (not Drag.bHasChanged)
	{
		// Use the mission's pending edit so undo can also finish a drag while the mouse is held.
		M_Mission->M_PendingBefore = Mission;
		M_Mission->M_PendingLabel = LOCTEXT("DragItem", "Move timeline item");
		Drag.bHasChanged = true;
	}
	const float Length = Drag.OriginEnd - Drag.OriginStart;
	if (Item.Kind == EItem::Shot && Grip == EGrip::Body)
	{
		Select(DragShot(Mission, Item.Index, Proposed, Length));
		return;
	}
	const float Reach = bIgnoresMagnet ? 0.f : GetReach();
	const bool bMovesClip = Item.Kind == EItem::Clip && Grip == EGrip::Body;
	const FWorldBuilderFilmSnap Snapped = bMovesClip
		? SnapPiece(Mission, GetFilm(), Proposed, Length, Item, M_Playhead, Reach)
		: Snap(Mission, GetFilm(), Proposed, Item, M_Playhead, Reach);
	M_SnapLine = PlaceDraggedItem(Mission, Item, Grip, Snapped, Proposed, Drag.SoundSeconds);
	Select(Item);
}

void FWorldBuilderFilmEditor::PutDragBack(FWorldBuilderMission& Mission) const
{
	using namespace WorldBuilderFilmEditorPrivate;
	const FDrag& Drag = M_Drag.GetValue();
	switch (Drag.Item.Kind)
	{
	case EItem::Shot:
		if (Drag.Grip == EGrip::Body)
		{
			Mission.Shots = Drag.Shots;
			return;
		}
		RestoreItem(Mission.Shots, Drag.Shots, Drag.Item.Index);
		break;
	case EItem::Clip:
		RestoreItem(Mission.FilmClips, Drag.Clips, Drag.Item.Index);
		break;
	default:
		RestoreItem(Mission.FilmMarkers, Drag.Markers, Drag.Item.Index);
		break;
	}
}

void FWorldBuilderFilmEditor::EndDrag()
{
	if (not GetIsReady() || not M_Drag.IsSet())
	{
		return;
	}
	const bool bHasChanged = M_Drag->bHasChanged;
	M_Drag.Reset();
	M_SnapLine.Reset();
	if (bHasChanged)
	{
		M_Mission->FinishEdit();
	}
	CheckSelection();
}

void FWorldBuilderFilmEditor::CancelDrag()
{
	if (not GetIsReady() || not M_Drag.IsSet())
	{
		return;
	}
	const FWorldBuilderFilmItem Item = M_Drag->Item;
	const bool bCanRestore = M_Drag->bHasChanged && M_Mission->M_PendingBefore.IsSet();
	if (bCanRestore)
	{
		PutDragBack(M_Mission->M_Document->Mission);
		M_Mission->M_PendingBefore.Reset();
	}
	M_Drag.Reset();
	M_SnapLine.Reset();
	if (bCanRestore)
	{
		Select(Item);
	}
}

TOptional<FVector2f> FWorldBuilderFilmEditor::GetDragOrigin() const
{
	return M_Drag.IsSet() ? TOptional<FVector2f>(FVector2f(M_Drag->OriginStart, M_Drag->OriginEnd)) : TOptional<FVector2f>();
}

FWorldBuilderFilmSnap FWorldBuilderFilmEditor::SnapNew(const float Seconds, const float Length) const
{
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission || not FMath::IsFinite(Seconds) || not FMath::IsFinite(Length))
	{
		return FWorldBuilderFilmSnap();
	}
	return WorldBuilderFilmTimeline::SnapPiece(*Mission, GetFilm(), FMath::Max(Seconds, 0.f), Length, FWorldBuilderFilmItem(), M_Playhead,
	                                           GetReach());
}

bool FWorldBuilderFilmEditor::AddClip(FWorldBuilderFilmClip Clip, const float Seconds)
{
	using namespace WorldBuilderFilmTimeline;
	CancelDrag();
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission || not FMath::IsFinite(Seconds) || Mission->FilmClips.Num() >= WorldBuilderFilmLimits::MaxClips)
	{
		return false;
	}
	Clip.Film = GetFilm();
	WorldBuilderFilmClips::KeepInLimits(Clip);
	Clip.Start = SnapNew(Seconds, Clip.Seconds).Seconds;
	FWorldBuilderFilmItem Added;
	M_Mission->Edit(LOCTEXT("AddClip", "Add clip"), [&Added, &Clip](FWorldBuilderMission& Edited)
	{
		Added = WorldBuilderFilmTimeline::AddClip(Edited, Clip);
	});
	Select(Added);
	return Added.GetIsSet();
}

int32 FWorldBuilderFilmEditor::AddOwnSounds(const TArray<FWorldBuilderOwnSound>& Sounds, const TOptional<float>& PiecesAt, FText& OutError,
                                            FText* const OutPieceError)
{
	using namespace WorldBuilderFilmEditorPrivate;
	OutError = FText::GetEmpty();
	CancelDrag();
	if (not GetIsReady() || Sounds.IsEmpty())
	{
		return 0;
	}
	const int32 Film = GetFilm();
	int32 Imported = 0;
	FWorldBuilderFilmItem Last;
	TOptional<float> Next = PiecesAt;
	FText PieceError;
	M_Mission->Edit(LOCTEXT("ImportSounds", "Import sounds"), [&](FWorldBuilderMission& Edited)
	{
		int64 Bytes = WorldBuilderOwnSounds::CountBytes(Edited.OwnSounds);
		for (const FWorldBuilderOwnSound& Sound : Sounds)
		{
			FText Error;
			const FWorldBuilderOwnSound* const Stored = ImportSound(Edited, Sound, Bytes, Error);
			Imported += Stored != nullptr;
			if (Stored && Next.IsSet())
			{
				Error = AddOwnSoundPiece(Edited, MakeOwnSoundClip(*Stored, Film), Last, Next.GetValue());
				PieceError = PieceError.IsEmpty() ? Error : PieceError;
			}
			if (OutError.IsEmpty())
			{
				OutError = Error;
			}
		}
	});
	if (OutPieceError)
	{
		*OutPieceError = PieceError;
	}
	if (Last.GetIsSet())
	{
		Select(Last);
	}
	return Imported;
}

void FWorldBuilderFilmEditor::EditOwnSound(const FString& Id, const FText& Label,
                                          const TFunctionRef<void(FWorldBuilderOwnSound&)> Change, const bool bIsFinal)
{
	using namespace WorldBuilderFilmEditorPrivate;
	CancelDrag();
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission)
	{
		return;
	}
	const int32 Index = Mission->OwnSounds.IndexOfByPredicate([&Id](const FWorldBuilderOwnSound& Sound)
	{
		return Sound.Id.Equals(Id, ESearchCase::CaseSensitive);
	});
	if (Index == INDEX_NONE)
	{
		return;
	}
	M_Mission->Edit(Label, [Index, &Change](FWorldBuilderMission& Edited)
	{
		ChangeOwnSound(Edited, Edited.OwnSounds[Index], Change);
	}, bIsFinal);
	CheckSelection();
}

void FWorldBuilderFilmEditor::RemoveOwnSound(const FString& Id)
{
	using namespace WorldBuilderFilmEditorPrivate;
	const FString SoundId = Id;
	CancelDrag();
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission || not WorldBuilderOwnSounds::Find(Mission->OwnSounds, SoundId))
	{
		return;
	}
	const FWorldBuilderFilmItem Selected = GetSelectionAfterSoundRemoval(*Mission, M_Selected, SoundId);
	M_Mission->Edit(LOCTEXT("RemoveOwnSound", "Remove imported sound"), [&](FWorldBuilderMission& Edited)
	{
		Edited.OwnSounds.RemoveAll([&SoundId](const FWorldBuilderOwnSound& Sound)
		{
			return Sound.Id.Equals(SoundId, ESearchCase::CaseSensitive);
		});
		Edited.FilmClips.RemoveAll([&SoundId](const FWorldBuilderFilmClip& Clip)
		{
			return UsesOwnSound(Clip, SoundId);
		});
	});
	Select(Selected);
	CheckSelection();
}

bool FWorldBuilderFilmEditor::ReplaceOwnSound(const FString& Id, const FWorldBuilderOwnSound& Sound, const float StartMoved, FText& OutError)
{
	using namespace WorldBuilderFilmEditorPrivate;
	OutError = FText::GetEmpty();
	const FWorldBuilderMission* const Mission = GetMission();
	const FWorldBuilderOwnSound* const Old = Mission ? WorldBuilderOwnSounds::Find(Mission->OwnSounds, Id) : nullptr;
	if (not Old)
	{
		OutError = LOCTEXT("MissingOwnSound", "This sound is no longer in the map.");
		return false;
	}
	if (not FMath::IsFinite(StartMoved) || not Sound.Data || not Sound.Data->GetIsGood()
		|| not Sound.Id.Equals(WorldBuilderOwnSounds::MakeId(*Sound.Data), ESearchCase::CaseSensitive))
	{
		OutError = LOCTEXT("InvalidSound", "This imported sound is damaged.");
		return false;
	}
	const FWorldBuilderOwnSound* const Existing = WorldBuilderOwnSounds::Find(Mission->OwnSounds, Sound.Id);
	const bool bMerge = Existing && Existing != Old;
	const int64 Bytes = WorldBuilderOwnSounds::CountBytes(Mission->OwnSounds) - (Old->Data ? Old->Data->GetBytes() : 0);
	if (Bytes + (bMerge ? 0 : Sound.Data->GetBytes()) > WorldBuilderOwnSoundLimits::MaxMapBytes)
	{
		OutError = LOCTEXT("TooManySoundBytes", "This map has reached the size limit for imported sounds.");
		return false;
	}

	const FString OldId = Old->Id;
	const float OldLength = Old->GetSeconds();
	const int32 OldIndex = static_cast<int32>(Old - Mission->OwnSounds.GetData());
	FWorldBuilderOwnSound Replacement = bMerge ? *Existing : Sound;
	const FWorldBuilderFilmItem Selected = M_Selected;
	CancelDrag();
	if (M_Selected != Selected)
	{
		Select(Selected);
	}
	M_Mission->Edit(LOCTEXT("ReplaceOwnSound", "Edit imported sound"), [&](FWorldBuilderMission& Edited)
	{
		Edited.OwnSounds.RemoveAt(OldIndex);
		if (not bMerge)
		{
			Replacement.Name = WorldBuilderOwnSounds::MakeName(Edited.OwnSounds, Replacement.Name);
			WorldBuilderOwnSounds::KeepInLimits(Replacement);
			Edited.OwnSounds.Insert(Replacement, OldIndex);
		}
		for (FWorldBuilderFilmClip& Clip : Edited.FilmClips)
		{
			if (UsesOwnSound(Clip, OldId))
			{
				ReplaceOwnSoundInClip(Clip, Replacement, OldLength, StartMoved);
			}
		}
	});
	// The last piece can end earlier now.
	SetPlayhead(M_Playhead);
	return true;
}

bool FWorldBuilderFilmEditor::AddShot(const FWorldBuilderView& View)
{
	using namespace WorldBuilderFilmTimeline;
	CancelDrag();
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission || Mission->Shots.Num() >= WorldBuilderShotLimits::MaxShots)
	{
		return false;
	}
	FWorldBuilderShot Shot;
	Shot.Flight = GetFilm();
	Shot.From = View;
	Shot.To = View;
	const int32 Previous = FindShotAt(*Mission, Shot.Flight, M_Playhead);
	const int32 Place = Previous == INDEX_NONE ? 0 : WorldBuilderShots::GetNumberInFilm(Mission->Shots, Previous);
	FWorldBuilderFilmItem Added;
	M_Mission->Edit(LOCTEXT("AddShot", "Add shot"), [&Added, &Shot, Place](FWorldBuilderMission& Edited)
	{
		Added = WorldBuilderFilmTimeline::AddShot(Edited, Shot, Place);
	});
	Select(Added);
	return Added.GetIsSet();
}

bool FWorldBuilderFilmEditor::AddMarker(const EWorldBuilderMarkerColor Color)
{
	CancelDrag();
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission || Mission->FilmMarkers.Num() >= WorldBuilderFilmLimits::MaxMarkers)
	{
		return false;
	}
	FWorldBuilderFilmMarker Marker;
	Marker.Film = GetFilm();
	Marker.Seconds = M_Playhead;
	Marker.Color = Color;
	FWorldBuilderFilmItem Added;
	M_Mission->Edit(LOCTEXT("AddMarker", "Add marker"), [&Added, &Marker](FWorldBuilderMission& Edited)
	{
		Added = WorldBuilderFilmTimeline::AddMarker(Edited, Marker);
	});
	Select(Added);
	return Added.GetIsSet();
}

void FWorldBuilderFilmEditor::DeleteSelected()
{
	using namespace WorldBuilderFilmEditorPrivate;
	CancelDrag();
	const FWorldBuilderMission* const Mission = GetMission();
	const FWorldBuilderFilmItem Item = M_Selected;
	if (not Mission || not IsInFilm(*Mission, Item, GetFilm()))
	{
		return;
	}
	if (Item.Kind == EItem::Shot)
	{
		M_Mission->RemoveShot(Item.Index);
	}
	else
	{
		M_Mission->Edit(LOCTEXT("RemoveItem", "Remove timeline item"), [Item](FWorldBuilderMission& Edited)
		{
			WorldBuilderFilmTimeline::Remove(Edited, Item);
		});
		ClearSelection();
	}
	CheckSelection();
}

bool FWorldBuilderFilmEditor::DuplicateSelected()
{
	using namespace WorldBuilderFilmEditorPrivate;
	CancelDrag();
	const FWorldBuilderMission* const Mission = GetMission();
	const FWorldBuilderFilmItem Item = M_Selected;
	if (not Mission || not IsInFilm(*Mission, Item, GetFilm()) || Item.Kind == EItem::Marker)
	{
		return false;
	}
	FWorldBuilderFilmItem Added;
	M_Mission->Edit(LOCTEXT("DuplicateItem", "Duplicate timeline item"), [&Added, Item](FWorldBuilderMission& Edited)
	{
		Added = WorldBuilderFilmTimeline::Duplicate(Edited, Item);
	});
	if (Added.GetIsSet())
	{
		Select(Added);
	}
	return Added.GetIsSet();
}

bool FWorldBuilderFilmEditor::Split(const FWorldBuilderFilmItem& Item, const float Seconds)
{
	using namespace WorldBuilderFilmEditorPrivate;
	const FWorldBuilderFilmItem Requested = Item;
	CancelDrag();
	const FWorldBuilderMission* const Mission = GetMission();
	if (not Mission || not FMath::IsFinite(Seconds))
	{
		return false;
	}
	FWorldBuilderFilmItem Target = Requested;
	if (not Target.GetIsSet())
	{
		const int32 Shot = WorldBuilderFilmTimeline::FindShotAt(*Mission, GetFilm(), Seconds);
		const bool bHasPiece = M_Selected.Kind == EItem::Clip;
		Target = bHasPiece ? M_Selected : FWorldBuilderFilmItem(EItem::Shot, Shot);
	}
	if (not IsInFilm(*Mission, Target, GetFilm()) || Target.Kind == EItem::Marker)
	{
		return false;
	}
	FWorldBuilderFilmItem Added;
	M_Mission->Edit(LOCTEXT("SplitItem", "Split timeline item"), [&Added, Target, Seconds](FWorldBuilderMission& Edited)
	{
		Added = WorldBuilderFilmTimeline::Split(Edited, Target, Seconds);
	});
	if (Added.GetIsSet())
	{
		Select(Added);
	}
	return Added.GetIsSet();
}

void FWorldBuilderFilmEditor::EditClip(const FText& Label, const TFunctionRef<void(FWorldBuilderFilmClip&)> Change, const bool bIsFinal)
{
	CancelDrag();
	if (not GetClip())
	{
		return;
	}
	const int32 Index = M_Selected.Index;
	const FWorldBuilderMission* const Begin = M_Mission->FindBegin(Label);
	M_Mission->Edit(Label, [Index, &Change, Begin](FWorldBuilderMission& Edited)
	{
		FWorldBuilderFilmClip& Clip = Edited.FilmClips[Index];
		// What a slider cut off on its way, such as a fade, comes back when the slider does.
		const bool bHasBegin = Begin && Begin->FilmClips.Num() == Edited.FilmClips.Num();
		Clip = bHasBegin ? FWorldBuilderFilmClip(Begin->FilmClips[Index]) : Clip;
		Change(Clip);
		WorldBuilderFilmClips::KeepInLimits(Clip);
	}, bIsFinal);
	CheckSelection();
}

void FWorldBuilderFilmEditor::EditMarker(const FText& Label, const TFunctionRef<void(FWorldBuilderFilmMarker&)> Change,
                                         const bool bIsFinal)
{
	CancelDrag();
	if (not GetMarker())
	{
		return;
	}
	const int32 Index = M_Selected.Index;
	M_Mission->Edit(Label, [Index, &Change](FWorldBuilderMission& Edited)
	{
		FWorldBuilderFilmMarker& Marker = Edited.FilmMarkers[Index];
		Change(Marker);
		WorldBuilderFilmClips::KeepInLimits(Marker);
	}, bIsFinal);
	CheckSelection();
}

void FWorldBuilderFilmEditor::EditShot(const FText& Label, const TFunctionRef<void(FWorldBuilderShot&)> Change, const bool bIsFinal)
{
	CancelDrag();
	if (not GetIsReady() || M_Selected.Kind != EWorldBuilderFilmItem::Shot || not M_Mission->GetShot())
	{
		return;
	}
	const int32 Index = M_Selected.Index;
	const FWorldBuilderMission* const Begin = M_Mission->FindBegin(Label);
	const bool bHasBegin = Begin && Begin->Shots.Num() == GetMission()->Shots.Num() && Begin->Shots.IsValidIndex(Index);
	M_Mission->EditShot(Label, [&Change, Begin, bHasBegin, Index](FWorldBuilderShot& Shot)
	{
		Shot = bHasBegin ? FWorldBuilderShot(Begin->Shots[Index]) : Shot;
		const FWorldBuilderShot Before = Shot;
		Change(Shot);
		WorldBuilderFilmEditorPrivate::KeepShotInLimits(Shot, Before);
	}, bIsFinal);
	CheckSelection();
}

#undef LOCTEXT_NAMESPACE
