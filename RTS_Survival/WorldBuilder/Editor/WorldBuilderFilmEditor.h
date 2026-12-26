// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmTimeline.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"
#include "WorldBuilderTimelineView.h"

class FWorldBuilderMissionEditor;
struct FWorldBuilderView;

/** What a click on the timeline does. */
enum class EWorldBuilderFilmTool : uint8
{
	Arrow,
	Blade
};

/**
 * @brief The cutting room without its screen: what is open and chosen, the playhead, the magnet, and every command as one step of
 * undo. Part of FWorldBuilderMissionEditor, which makes the steps of undo. A drag changes the map while the mouse moves and becomes
 * one step when it ends.
 */
class FWorldBuilderFilmEditor
{
public:
	/** @param Mission Outlives this. */
	void Begin(FWorldBuilderMissionEditor& Mission);

	// The film.
	int32 GetFilm() const;
	/** Opens a film with the playhead at its start and all of it on the screen. */
	void OpenFilm(int32 Number);
	float GetFilmSeconds() const;
	const FWorldBuilderMission* GetMission() const;

	// Choosing. A chosen shot is also FWorldBuilderMissionEditor::GetSelectedShot, so that the map shows it.
	void Select(const FWorldBuilderFilmItem& Item);
	void ClearSelection() { Select(FWorldBuilderFilmItem()); }
	const FWorldBuilderFilmItem& GetSelected() const { return M_Selected; }
	/** @return Null when something else, or nothing, is chosen. */
	const FWorldBuilderFilmClip* GetClip() const;
	const FWorldBuilderFilmMarker* GetMarker() const;
	/** Call after undo, redo and changes from elsewhere: what was chosen may be gone, and the film may be shorter. */
	void CheckSelection();

	// The playhead.
	float GetPlayhead() const { return M_Playhead; }
	/** Stays between the start and the last piece of the film. */
	void SetPlayhead(float Seconds);
	/** @return Where the playhead would go: near an edge or a marker the magnet pulls it there. */
	FWorldBuilderFilmSnap SnapPlayhead(float Seconds) const;
	/** To the edge, marker or start before or after the playhead. */
	void JumpToEdge(bool bForward);

	// Tools.
	EWorldBuilderFilmTool GetTool() const { return M_Tool; }
	void SetTool(EWorldBuilderFilmTool Tool);
	bool GetHasMagnet() const { return bM_HasMagnet; }
	void SetHasMagnet(const bool bHasMagnet) { bM_HasMagnet = bHasMagnet; }
	FWorldBuilderTimelineView& GetView() { return M_View; }
	const FWorldBuilderTimelineView& GetView() const { return M_View; }

	// Dragging on the timeline.
	/**
	 * @brief Takes hold of something and chooses it.
	 * @param Seconds Time under the mouse.
	 * @param SoundSeconds FWorldBuilderFilmTimeline::Trim.
	 */
	void BeginDrag(const FWorldBuilderFilmItem& Item, EWorldBuilderFilmGrip Grip, float Seconds, float SoundSeconds);
	/** @param bIgnoresMagnet While the player holds Alt. */
	void DragTo(float Seconds, bool bIgnoresMagnet);
	/** Makes one step of undo of it, or none when nothing changed. */
	void EndDrag();
	/** Puts everything back as it was. */
	void CancelDrag();
	bool GetIsDragging() const { return M_Drag.IsSet(); }
	/** @return The line that the dragged edge sticks to, for the screen; unset when it sticks to nothing. */
	const TOptional<float>& GetSnapLine() const { return M_SnapLine; }
	/** @return Where the dragged piece was before, for a ghost; unset without a drag. */
	TOptional<FVector2f> GetDragOrigin() const;

	// Commands. Each is one step of undo and chooses what it makes.
	/** @param Clip Its film and start are filled in here. @param Seconds Where it starts; the magnet pulls it. @return Whether there was room. */
	bool AddClip(FWorldBuilderFilmClip Clip, float Seconds);
	/** @return Where a new piece of this length would start, for the screen while it is dragged from the list. */
	FWorldBuilderFilmSnap SnapNew(float Seconds, float Length) const;
	/** Behind the shot under the playhead. */
	bool AddShot(const FWorldBuilderView& View);
	bool AddMarker(EWorldBuilderMarkerColor Color);
	void DeleteSelected();
	bool DuplicateSelected();
	/** Cuts at a time: the given item, or without one the chosen piece, or else the shot there. @return Whether something was cut. */
	bool Split(const FWorldBuilderFilmItem& Item, float Seconds);
	/** Changes the chosen piece. @param bIsFinal False while a slider still moves or the player types. */
	void EditClip(const FText& Label, TFunctionRef<void(FWorldBuilderFilmClip&)> Change, bool bIsFinal = true);
	void EditMarker(const FText& Label, TFunctionRef<void(FWorldBuilderFilmMarker&)> Change, bool bIsFinal = true);
	void EditShot(const FText& Label, TFunctionRef<void(FWorldBuilderShot&)> Change, bool bIsFinal = true);

private:
	/** What the mouse holds, and how it was before. */
	struct FDrag
	{
		FWorldBuilderFilmItem Item;
		EWorldBuilderFilmGrip Grip = EWorldBuilderFilmGrip::Body;
		// From the start of the piece, or the held edge, to the mouse.
		float Offset = 0.f;
		float SoundSeconds = 0.f;
		// Each move of the mouse starts again from these.
		TArray<FWorldBuilderShot> Shots;
		TArray<FWorldBuilderFilmClip> Clips;
		TArray<FWorldBuilderFilmMarker> Markers;
		float OriginStart = 0.f;
		float OriginEnd = 0.f;
		bool bHasChanged = false;
	};

	bool GetIsReady() const;
	/** @return How near something has to be for the magnet, in seconds; 0 when it is off. */
	float GetReach() const;
	void PutDragBack(FWorldBuilderMission& Mission) const;

	// Owns this, or outlives it.
	FWorldBuilderMissionEditor* M_Mission = nullptr;
	FWorldBuilderFilmItem M_Selected;
	float M_Playhead = 0.f;
	EWorldBuilderFilmTool M_Tool = EWorldBuilderFilmTool::Arrow;
	bool bM_HasMagnet = true;
	FWorldBuilderTimelineView M_View;
	TOptional<FDrag> M_Drag;
	TOptional<float> M_SnapLine;
};
