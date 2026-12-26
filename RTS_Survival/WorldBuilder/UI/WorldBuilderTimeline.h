// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundFinder.h"
#include "WorldBuilderTimelineLook.h"
#include "WorldBuilderTimeline.generated.h"

class FWorldBuilderFilmEditor;
class UTexture2D;
class UTextureRenderTarget2D;
class UWorldBuilderSoundList;
/** What the timeline shows of a line that the player drags to it from the list. */
struct FWorldBuilderTimelineGuest
{
	EWorldBuilderFilmTrack Track = EWorldBuilderFilmTrack::Sound;
	// Where it would start, after the magnet.
	FWorldBuilderFilmSnap Snap;
	float Seconds = 0.f;
	// External files have no piece yet, so the preview has its own caption.
	FText Label;
};

/** The icons on the names of the rows and on pieces. */
USTRUCT()
struct FWorldBuilderTimelineIcons
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UTexture2D> Camera = nullptr;

	// In the order of EWorldBuilderFilmTrack.
	UPROPERTY()
	TArray<TObjectPtr<UTexture2D>> Tracks;
};

/**
 * @brief The timeline itself, drawn as one widget: a ruler with flags and the playhead, the rows, and a bar with the whole film below.
 * It turns the mouse into commands of FWorldBuilderFilmEditor and draws what that says; it changes nothing by itself.
 */
UCLASS()
class UWorldBuilderTimeline : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Call right after creating the widget. @param Film Outlives it. @param Sounds May be null. */
	void InitTimeline(FWorldBuilderFilmEditor& Film, const UWorldBuilderSoundList* Sounds, const FWorldBuilderTimelineIcons& Icons);

	/** @param Picture Of the start of a shot, for its piece; null draws none. Keep the pictures alive elsewhere. */
	void SetShotPicture(int32 Shot, UTextureRenderTarget2D* Picture);
	void ForgetShotPictures();

	/** @return The time below a place on the screen, or nothing outside of the rows. */
	TOptional<float> FindSecondsAt(const FVector2D& ScreenPosition) const;
	/** @return The track under a place on the screen, or unset outside the track rows. */
	TOptional<EWorldBuilderFilmTrack> FindTrackAt(const FVector2D& ScreenPosition) const;
	/** Shows where a dragged line of the list would land; unset for none. */
	void SetGuest(const TOptional<FWorldBuilderTimelineGuest>& Guest) { M_Guest = Guest; }

	// The player moved the playhead, so a film that plays has to stop.
	TFunction<void()> OnScrub;
	// Even an empty part of the timeline can take the selection from the library.
	TFunction<void()> OnPress;
	// Something was chosen or changed.
	TFunction<void()> OnChanged;
	// A right click on something, at a place on the screen.
	TFunction<void(const FWorldBuilderFilmItem&, const FVector2D&)> OnMenu;

	static const FLinearColor& GetTrackColor(EWorldBuilderFilmTrack Track);
	static const FLinearColor& GetShotColor();
	static const FLinearColor& GetMarkerColor(EWorldBuilderMarkerColor Color);

	static constexpr float NamesWidth = 114.f;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	                          FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
	                          bool bParentEnabled) const override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;

private:
	using FLayout = WorldBuilderTimelineLook::FLayout;
	using FHit = WorldBuilderTimelineLook::FHit;
	using FPiece = WorldBuilderTimelineLook::FPiece;

	struct FCanvas;

	/** Keeps the press separate from a drag, whose first edit happens only after the pointer moves far enough. */
	struct FPress
	{
		FKey Button;
		WorldBuilderTimelineLook::FHit Hit;
		FVector2D Down = FVector2D::ZeroVector;
		FVector2D Last = FVector2D::ZeroVector;
		FBox2D OriginBounds = FBox2D(ForceInit);
		float ViewStart = 0.f;
		float ViewEnd = 0.f;
		float OverviewDuration = 0.f;
		float DownSeconds = 0.f;
		bool bM_Moved = false;
		bool bM_BeganEdit = false;
		bool bM_Blade = false;
		bool bM_IgnoresMagnet = false;
	};

	/** Geometry holds indices so it can be refreshed without retaining references to the map. */
	struct FTimelinePiece
	{
		FWorldBuilderFilmItem Item;
		int32 Row = INDEX_NONE;
		float Start = 0.f;
		float Seconds = 0.f;
	};

	/** Keeps the image with its camera view when a drag changes the shot's index. */
	struct FShotImage
	{
		FWorldBuilderView View;
		TWeakObjectPtr<UTextureRenderTarget2D> Picture;
	};

	/** Shares text measurement between paints, including several pieces with the same name. */
	struct FLabel
	{
		FString Full;
		FString Display;
		double Width = 0.0;
		TArray<int32> CharacterEnds;
		TMap<int32, FString> Shortened;
	};

	/** Keeps localized shot names and player-written title names between paints. */
	struct FItemName
	{
		FString Source;
		FText Name;
		int32 Variant = INDEX_NONE;
	};

	bool GetIsValidFilm() const;
	const UWorldBuilderSoundList* GetSounds() const;
	TOptional<FWorldBuilderFoundSound> FindSound(const FWorldBuilderFilmClip& Clip, const FWorldBuilderMission& Mission) const;
	UTextureRenderTarget2D* FindShotPicture(const FWorldBuilderShot& Shot, int32 Index) const;
	static TOptional<EWorldBuilderFilmTrack> FindTrackInLayout(const FLayout& Layout, const FVector2D& Point);
#if WITH_DEV_AUTOMATION_TESTS
	friend class FWorldBuilderTimelineFileDropRowsTest;
#endif
	float GetSecondsAt(double X) const;
	float GetOverviewDuration() const;
	FBox2D GetOverviewWindow(const WorldBuilderTimelineLook::FLayout& Layout) const;
	WorldBuilderTimelineLook::FHit FindHit(const FGeometry& Geometry, const FVector2D& Point) const;
	WorldBuilderTimelineLook::FLayout MakeLayout(const FGeometry& Geometry) const;
	/** Reads the film once per frame: its pieces, and how many of them lie below each other. */
	void RefreshItems() const;
	void RefreshPieces(const WorldBuilderTimelineLook::FLayout& Layout) const;
	void CollectShots(const FWorldBuilderMission& Mission, int32 Film) const;
	void CollectClips(const FWorldBuilderMission& Mission, int32 Film) const;
	void CollectMarkers(const FWorldBuilderMission& Mission, int32 Film) const;
	void PlacePieces(const WorldBuilderTimelineLook::FLayout& Layout, const FWorldBuilderMission& Mission) const;
	void PlacePiece(const WorldBuilderTimelineLook::FLayout& Layout, const FTimelinePiece& Piece, int32 Lane,
	               const FWorldBuilderMission& Mission) const;
	FText GetPieceName(const FWorldBuilderFilmItem& Item, const FWorldBuilderMission& Mission) const;
	FText GetShotName(const FWorldBuilderMission& Mission, int32 Index) const;
	FText GetClipName(const FWorldBuilderFilmClip& Clip, int32 Index, const FWorldBuilderMission& Mission) const;
	FLabel& FindLabel(const FString& Full) const;
	const FString& FitLabel(FLabel& Label, double Width) const;
	void UpdateHover(const FGeometry& Geometry, const FVector2D& Point);
	void UpdateTooltip(const WorldBuilderTimelineLook::FHit& Hit);
	void NotifyChanged();
	void Scrub(double X, bool bIgnoresMagnet, bool bFirst);
	void MovePress(const WorldBuilderTimelineLook::FLayout& Layout, const FVector2D& Point);
	void MoveOverview(const WorldBuilderTimelineLook::FLayout& Layout, double X);
	void StartPieceDrag();
	void MovePieceDrag(double X);
	void FinishPress(const FVector2D& Point, bool bIsClick);
	void ClickTimeline(const FPress& Press, double X);
	void ScrollAtEdge(const WorldBuilderTimelineLook::FLayout& Layout, float DeltaTime);

	void PaintBackground(const FCanvas& Canvas) const;
	void PaintRuler(const FCanvas& Canvas) const;
	void PaintRulerTick(const FCanvas& Canvas, double X, float Seconds, float Step, bool bMajor) const;
	void PaintRowName(const FCanvas& Canvas, int32 Row) const;
	void PaintPieces(const FCanvas& Canvas, const FWorldBuilderMission& Mission) const;
	void PaintShot(const FCanvas& Canvas, const WorldBuilderTimelineLook::FPiece& Piece, const FWorldBuilderShot& Shot) const;
	void PaintClip(const FCanvas& Canvas, const WorldBuilderTimelineLook::FPiece& Piece, const FWorldBuilderFilmClip& Clip) const;
	void PaintWave(const FCanvas& Canvas, const FBox2D& Bounds, const FWorldBuilderFilmClip& Clip, const FWorldBuilderFoundSound& Sound) const;
	void PaintMarker(const FCanvas& Canvas, const WorldBuilderTimelineLook::FPiece& Piece, const FWorldBuilderFilmMarker& Marker) const;
	void PaintLabel(const FCanvas& Canvas, const FText& Text, const FBox2D& Bounds) const;
	void PaintOverview(const FCanvas& Canvas) const;
	void PaintOverviewPiece(const FCanvas& Canvas, const FTimelinePiece& Piece, float Duration) const;
	void PaintGuides(const FCanvas& Canvas, const FWorldBuilderMission& Mission) const;
	void PaintPlayhead(const FCanvas& Canvas) const;
	void PaintDrag(const FCanvas& Canvas, const FWorldBuilderMission& Mission) const;
	void PaintGhost(const FCanvas& Canvas, const FVector2f& Origin, const FBox2D& OriginalBounds) const;
	void PaintGuest(const FCanvas& Canvas) const;
	void PaintFileGuest(const FCanvas& Canvas, const FBox2D& Bounds, const FText& Label, const FLinearColor& Color) const;
	void PaintTimeBand(const FCanvas& Canvas, float Start, float Seconds, const TOptional<float>& Snap) const;
	void PaintBlade(const FCanvas& Canvas) const;

	// The screen owns the editor and promises to keep it alive.
	FWorldBuilderFilmEditor* M_Film = nullptr;

	UPROPERTY()
	TWeakObjectPtr<const UWorldBuilderSoundList> M_Sounds;

	UPROPERTY()
	FWorldBuilderTimelineIcons M_Icons;

	TMap<int32, FShotImage> M_ShotPictures;
	TOptional<FWorldBuilderTimelineGuest> M_Guest;
	TOptional<FPress> M_Press;
	FVector2D M_Pointer = FVector2D::ZeroVector;
	bool bM_HasPointer = false;
	FText M_TooltipText;

	// Lanes do not depend on scrolling. Only geometry is rebuilt when the view changes.
	mutable TArray<FTimelinePiece> M_Pieces;
	mutable TArray<WorldBuilderTimelineLook::FPiece> M_VisiblePieces;
	mutable TArray<int32> M_Lanes;
	mutable int32 M_LaneCounts[WorldBuilderTimelineLook::RowCount] = {};
	mutable bool bM_NeedsPlacement = true;
	mutable uint64 M_PiecesFrame = MAX_uint64;
	mutable int32 M_PiecesFilm = INDEX_NONE;
	mutable float M_PiecesStart = -1.f;
	mutable float M_PiecesSpan = -1.f;
	mutable FVector2D M_PiecesSize = FVector2D::ZeroVector;
	mutable TMap<uint32, FLabel> M_Labels;
	mutable TMap<int32, FItemName> M_ShotNames;
	mutable TMap<int32, FItemName> M_TitleNames;
};
