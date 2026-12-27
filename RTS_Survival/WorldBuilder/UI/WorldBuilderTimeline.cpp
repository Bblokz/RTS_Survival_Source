// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTimeline.h"

#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Internationalization/BreakIterator.h"
#include "Rendering/DrawElements.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFilmLibrary.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTimeline"

namespace WorldBuilderTimelineWidgetPrivate
{
	using namespace WorldBuilderTimelineLook;

	constexpr float DragThreshold = 4.f;
	constexpr float WheelFactor = 1.2f;
	constexpr float WheelScrollShare = 0.1f;
	constexpr double AutoScrollEdge = 34.0;
	constexpr float AutoScrollSharePerSecond = 0.4f;
	constexpr float MinRulerTickSpacing = 114.f;
	constexpr float OverviewRoomShare = 0.1f;
	// Between the names of the rows and the rows, as wide as FLayout::Gap.
	constexpr double NameGap = 4.0;
	constexpr double IconLeft = 8.0;
	constexpr double IconSize = 17.0;
	constexpr double TextPadding = 6.0;
	constexpr double TextHeight = 22.0;
	// The letters alone, without the room above and below them.
	constexpr double MinLabelHeight = 13.0;
	constexpr double MarkerNoteLimit = 200.0;
	constexpr double FlagWidth = 14.0;
	constexpr double FlagTipHeight = 7.0;
	constexpr double FlagBodyHeight = 13.0;
	constexpr double MajorTickHeight = 9.0;
	constexpr double SmallTickHeight = 5.0;
	constexpr double TickLabelGap = 4.0;
	constexpr double OutlineWidth = 1.0;
	constexpr double ActiveOutlineWidth = 2.0;
	constexpr double PlayheadWidth = 2.0;
	constexpr double RoundRadius = 3.0;
	constexpr double DashLength = 6.0;
	constexpr double DashStep = 10.0;
	constexpr double ThumbnailMaxWidth = 112.0;
	constexpr double ThumbnailShare = 0.65;
	constexpr double WaveSampleWidth = 3.0;
	constexpr double WaveHeightShare = 0.44;
	constexpr double LabelWidthStep = 2.0;
	constexpr double DragLabelWidth = 140.0;
	constexpr double FileGuestWidth = 195.0;
	constexpr double DragLabelGap = 12.0;
	constexpr double OverviewInset = 2.0;
	constexpr float DarkenFill = 0.62f;
	constexpr float HoverRimMix = 0.5f;
	constexpr float CaptionOpacity = 0.83f;
	constexpr float BlendOpacity = 0.46f;
	constexpr float MarkerLineOpacity = 0.40f;
	constexpr float UnplayedOpacity = 0.55f;
	constexpr float BandOpacity = 0.12f;
	constexpr float WaveOpacity = 0.42f;
	constexpr int32 NameFontSize = 14;
	constexpr int32 SmallFontSize = 13;
	constexpr int32 MaxLabels = 1024;
	constexpr int32 MaxFittedWidths = 128;

	namespace Layers
	{
		constexpr int32 Background = 0;
		constexpr int32 Lines = 1;
		constexpr int32 Pieces = 2;
		constexpr int32 Detail = 3;
		constexpr int32 Names = 4;
		constexpr int32 Shade = 5;
		constexpr int32 Guide = 6;
		constexpr int32 Overlay = 7;
		constexpr int32 Top = 8;
	}

	const FLinearColor Background = FLinearColor::FromSRGBColor(FColor(0x10, 0x14, 0x17));
	const FLinearColor Steel = FLinearColor::FromSRGBColor(FColor(0x25, 0x2d, 0x33));
	const FLinearColor SteelRim = FLinearColor::FromSRGBColor(FColor(0x4a, 0x54, 0x5b));
	const FLinearColor MutedText = FLinearColor::FromSRGBColor(FColor(0xb9, 0xd0, 0xdf));
	const FLinearColor BrightText = FLinearColor::FromSRGBColor(FColor(0xf1, 0xf6, 0xfa));
	const FLinearColor Yellow = FLinearColor::FromSRGBColor(FColor(0xff, 0xd2, 0x3f));
	const FLinearColor Blade = FLinearColor::FromSRGBColor(FColor(0xff, 0x57, 0x43));
	const FLinearColor ShotColor = FLinearColor::FromSRGBColor(FColor(0x50, 0x83, 0xb5));
	const FLinearColor TrackColors[] =
	{
		FLinearColor::FromSRGBColor(FColor(0xc9, 0xa9, 0x4d)),
		FLinearColor::FromSRGBColor(FColor(0x61, 0x9f, 0x62)),
		FLinearColor::FromSRGBColor(FColor(0x91, 0x72, 0xb7)),
		FLinearColor::FromSRGBColor(FColor(0xca, 0x80, 0x40)),
		FLinearColor::FromSRGBColor(FColor(0xb5, 0x52, 0x47)),
	};
	const FLinearColor MarkerColors[] =
	{
		Yellow, Blade, FLinearColor::FromSRGBColor(FColor(0x82, 0xd8, 0x69)),
		FLinearColor::FromSRGBColor(FColor(0x58, 0xb8, 0xf8)),
		FLinearColor::FromSRGBColor(FColor(0xc0, 0x95, 0xf4)), BrightText,
	};
	static_assert(UE_ARRAY_COUNT(TrackColors) == static_cast<int32>(EWorldBuilderFilmTrack::Count));
	static_assert(UE_ARRAY_COUNT(MarkerColors) == static_cast<int32>(EWorldBuilderMarkerColor::Count));

	const FSlateFontInfo& NameFont()
	{
		static const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", NameFontSize);
		return Font;
	}

	const FSlateFontInfo& SmallFont()
	{
		static const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", SmallFontSize);
		return Font;
	}

	const FSlateFontMeasure& FontMeasure()
	{
		return *FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	}

	FSlateBrush MakeBrush(const FLinearColor& Fill, const FLinearColor& Rim, const double Width)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings = FSlateBrushOutlineSettings(
			FVector4(RoundRadius, RoundRadius, RoundRadius, RoundRadius), FSlateColor(Rim), static_cast<float>(Width));
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		return Brush;
	}

	bool IsOverviewPart(const EPart Part)
	{
		return Part == EPart::Overview || Part == EPart::OverviewWindow || Part == EPart::OverviewStart || Part == EPart::OverviewEnd;
	}

	bool IsScrubPart(const EPart Part)
	{
		return Part == EPart::Ruler || Part == EPart::Row;
	}

	FBox2D MakeRect(const double Left, const double Top, const double Right, const double Bottom)
	{
		return WorldBuilderTimelineLook::Rect(Left, Top, Right, Bottom);
	}

	FBox2D VisibleLabel(const FLayout& Layout, const FBox2D& Bounds)
	{
		return MakeRect(FMath::Max(Layout.Left, Bounds.Min.X) + TextPadding, Bounds.Min.Y,
		                FMath::Min(Layout.Right, Bounds.Max.X) - TextPadding, Bounds.Max.Y);
	}

	FLinearColor PieceRim(const FLinearColor& Color, const bool bSelected, const bool bHovered)
	{
		return bSelected ? Yellow : bHovered ? FMath::Lerp(Color, BrightText, HoverRimMix) : Color;
	}
}


struct UWorldBuilderTimeline::FCanvas
{
	const FGeometry& Geometry;
	FSlateWindowElementList& Elements;
	const FLayout Layout;
	const int32 Layer;

	// Slate copies the stroke into its draw list.
	mutable TArray<FVector2D> Stroke;
	mutable TArray<FSlateVertex> Vertices;
	mutable TArray<SlateIndex> Indices;

	FPaintGeometry At(const FBox2D& Bounds) const
	{
		return Geometry.ToPaintGeometry(Bounds.GetSize(), FSlateLayoutTransform(Bounds.Min));
	}

	void Box(const FBox2D& Bounds, const FLinearColor& Color, const int32 OnLayer) const
	{
		if (Bounds.bIsValid)
		{
			// A thinner line falls between two pixels on a small screen, and is not drawn at all.
			const FVector2D Size = FVector2D::Max(Bounds.GetSize(), FVector2D(1.0 / Geometry.Scale));
			FSlateDrawElement::MakeBox(Elements, Layer + OnLayer, At(FBox2D(Bounds.Min, Bounds.Min + Size)),
			                           FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Color);
		}
	}

	void Rounded(const FBox2D& Bounds, const FLinearColor& Fill, const FLinearColor& Rim, const int32 OnLayer,
	             const double Width = WorldBuilderTimelineWidgetPrivate::OutlineWidth) const
	{
		if (Bounds.bIsValid)
		{
			const FSlateBrush Brush = WorldBuilderTimelineWidgetPrivate::MakeBrush(Fill, Rim, Width);
			FSlateDrawElement::MakeBox(Elements, Layer + OnLayer, At(Bounds), &Brush, ESlateDrawEffect::None, Fill);
		}
	}

	void Vertical(const double X, const double Top, const double Bottom, const double Width,
	              const FLinearColor& Color, const int32 OnLayer) const
	{
		Box(WorldBuilderTimelineLook::Rect(X, Top, X + Width, Bottom), Color, OnLayer);
	}

	void Line(const FVector2D& From, const FVector2D& To, const FLinearColor& Color, const int32 OnLayer) const
	{
		Stroke.Reset();
		Stroke.Add(From);
		Stroke.Add(To);
		FSlateDrawElement::MakeLines(Elements, Layer + OnLayer, Geometry.ToPaintGeometry(), Stroke, ESlateDrawEffect::None, Color, true);
	}

	void Triangle(const FVector2D& First, const FVector2D& Second, const FVector2D& Third,
	              const FLinearColor& Color, const int32 OnLayer) const
	{
		const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
		const FColor Tint = Color.ToFColorSRGB();
		const FVector2f Corners[] = {FVector2f(First), FVector2f(Second), FVector2f(Third)};
		Vertices.Reset();
		for (const FVector2f& Corner : Corners)
		{
			Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Corner, FVector2f::ZeroVector, Tint));
		}
		if (Indices.IsEmpty())
		{
			Indices.Append({0, 1, 2});
		}
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
		FSlateDrawElement::MakeCustomVerts(Elements, Layer + OnLayer, Handle, Vertices, Indices, nullptr, 0, 0);
	}

	void Tip(const double Left, const double Right, const double Top, const double Bottom,
	         const FLinearColor& Color, const int32 OnLayer) const
	{
		Triangle(FVector2D(Left, Top), FVector2D(Right, Top), FVector2D((Left + Right) / 2.0, Bottom), Color, OnLayer);
	}

	void Text(const FBox2D& Bounds, const FString& Value, const FSlateFontInfo& Font, const FLinearColor& Color, const int32 OnLayer) const
	{
		if (Bounds.bIsValid && not Value.IsEmpty())
		{
			FSlateDrawElement::MakeText(Elements, Layer + OnLayer, At(Bounds), Value, Font, ESlateDrawEffect::None, Color);
		}
	}

	/** @brief Text in the middle between the top and the bottom of the bounds. */
	void CenteredText(const FBox2D& Bounds, const FString& Value, const FSlateFontInfo& Font, const FLinearColor& Color,
	                  const int32 OnLayer) const
	{
		if (Bounds.bIsValid)
		{
			const double Height = WorldBuilderTimelineWidgetPrivate::FontMeasure().GetMaxCharacterHeight(Font);
			const double Top = Bounds.GetCenter().Y - Height / 2.0;
			Text(WorldBuilderTimelineLook::Rect(Bounds.Min.X, Top, Bounds.Max.X, Top + Height), Value, Font, Color, OnLayer);
		}
	}

	void Image(const FBox2D& Bounds, UTexture* const Texture, const int32 OnLayer, const ESlateDrawEffect Effect) const
	{
		if (not IsValid(Texture) || not Bounds.bIsValid)
		{
			return;
		}
		FSlateBrush Brush;
		Brush.SetResourceObject(Texture);
		Brush.ImageSize = Bounds.GetSize();
		FSlateDrawElement::MakeBox(Elements, Layer + OnLayer, At(Bounds), &Brush, Effect);
	}

	void PushClip(const FBox2D& Bounds) const
	{
		Elements.PushClip(FSlateClippingZone(At(Bounds)));
	}

	void PopClip() const
	{
		Elements.PopClip();
	}
};

void UWorldBuilderTimeline::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::Visible);
	SetClipping(EWidgetClipping::ClipToBounds);
	ForceVolatile(true);
}

void UWorldBuilderTimeline::InitTimeline(FWorldBuilderFilmEditor& Film, const UWorldBuilderSoundList* const Sounds,
                                        const FWorldBuilderTimelineIcons& Icons)
{
	M_Film = &Film;
	M_Sounds = Sounds;
	M_Icons = Icons;
	M_PiecesFrame = MAX_uint64;
	M_ShotNames.Reset();
	M_TitleNames.Reset();
}

bool UWorldBuilderTimeline::GetIsValidFilm() const
{
	if (M_Film)
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Film"), TEXT("GetIsValidFilm"), this);
	return false;
}

const UWorldBuilderSoundList* UWorldBuilderTimeline::GetSounds() const
{
	return M_Sounds.Get();
}

TOptional<FWorldBuilderFoundSound> UWorldBuilderTimeline::FindSound(const FWorldBuilderFilmClip& Clip,
                                                                  const FWorldBuilderMission& Mission) const
{
	if (not Clip.GetIsHeard())
	{
		return {};
	}
	return WorldBuilderSoundFinder::Find(Clip.SoundId, GetSounds(), Mission.OwnSounds);
}

void UWorldBuilderTimeline::SetShotPicture(const int32 Shot, UTextureRenderTarget2D* const Picture)
{
	if (not GetIsValidFilm())
	{
		return;
	}
	const FWorldBuilderMission* const Mission = M_Film->GetMission();
	if (not Mission || not Mission->Shots.IsValidIndex(Shot))
	{
		M_ShotPictures.Remove(Shot);
		return;
	}
	M_ShotPictures.Add(Shot, {WorldBuilderShots::GetStartView(Mission->Shots[Shot]), IsValid(Picture) ? Picture : nullptr});
}

UTextureRenderTarget2D* UWorldBuilderTimeline::FindShotPicture(const FWorldBuilderShot& Shot, const int32 Index) const
{
	const FWorldBuilderView Start = WorldBuilderShots::GetStartView(Shot);
	const FShotImage* const AtIndex = M_ShotPictures.Find(Index);
	if (AtIndex && AtIndex->View == Start)
	{
		return AtIndex->Picture.Get();
	}
	for (const TPair<int32, FShotImage>& Image : M_ShotPictures)
	{
		if (Image.Value.View == Start)
		{
			return Image.Value.Picture.Get();
		}
	}
	return nullptr;
}

void UWorldBuilderTimeline::ForgetShotPictures()
{
	M_ShotPictures.Reset();
}

const FLinearColor& UWorldBuilderTimeline::GetTrackColor(const EWorldBuilderFilmTrack Track)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	return Track < EWorldBuilderFilmTrack::Count ? TrackColors[static_cast<int32>(Track)] : MutedText;
}

const FLinearColor& UWorldBuilderTimeline::GetShotColor()
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	return ShotColor;
}

const FLinearColor& UWorldBuilderTimeline::GetMarkerColor(const EWorldBuilderMarkerColor Color)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	return Color < EWorldBuilderMarkerColor::Count ? MarkerColors[static_cast<int32>(Color)] : MutedText;
}

TOptional<float> UWorldBuilderTimeline::FindSecondsAt(const FVector2D& ScreenPosition) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not GetIsValidFilm())
	{
		return {};
	}
	const FGeometry& Geometry = GetCachedGeometry();
	const FLayout Layout = MakeLayout(Geometry);
	const FVector2D Point = Geometry.AbsoluteToLocal(ScreenPosition);
	if (not Contains(Layout.Rows(), Point))
	{
		return {};
	}
	const FWorldBuilderTimelineView& View = M_Film->GetView();
	const double Share = (Point.X - Layout.Left) / (Layout.Right - Layout.Left);
	return View.GetStart() + static_cast<float>(Share * View.GetSecondsWide());
}

TOptional<EWorldBuilderFilmTrack> UWorldBuilderTimeline::FindTrackAt(const FVector2D& ScreenPosition) const
{
	if (not GetIsValidFilm())
	{
		return {};
	}
	const FGeometry& Geometry = GetCachedGeometry();
	return FindTrackInLayout(MakeLayout(Geometry), Geometry.AbsoluteToLocal(ScreenPosition));
}

TOptional<EWorldBuilderFilmTrack> UWorldBuilderTimeline::FindTrackInLayout(const FLayout& Layout, const FVector2D& Point)
{
	using namespace WorldBuilderTimelineLook;
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderFilmTrack::Count); ++Index)
	{
		const EWorldBuilderFilmTrack Track = static_cast<EWorldBuilderFilmTrack>(Index);
		if (Contains(Layout.Row(GetRow(Track)), Point))
		{
			return Track;
		}
	}
	return {};
}

float UWorldBuilderTimeline::GetSecondsAt(const double X) const
{
	return M_Film->GetView().ToSeconds(static_cast<float>(X - NamesWidth));
}

float UWorldBuilderTimeline::GetOverviewDuration() const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (M_Press.IsSet() && IsOverviewPart(M_Press->Hit.Part))
	{
		return M_Press->OverviewDuration;
	}
	const FWorldBuilderMission* const Mission = M_Film->GetMission();
	const float Last = Mission ? WorldBuilderFilmTimeline::GetShownSeconds(*Mission, M_Film->GetFilm()) : 0.f;
	return FMath::Max(M_Film->GetView().GetEnd(), Last * (1.f + OverviewRoomShare));
}

FBox2D UWorldBuilderTimeline::GetOverviewWindow(const FLayout& Layout) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FWorldBuilderTimelineView& View = M_Film->GetView();
	return OverviewWindow(Layout, GetOverviewDuration(), View.GetStart(), View.GetEnd());
}

UWorldBuilderTimeline::FHit UWorldBuilderTimeline::FindHit(const FGeometry& Geometry, const FVector2D& Point) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FLayout Layout = MakeLayout(Geometry);
	RefreshPieces(Layout);
	return WorldBuilderTimelineLook::FindHit(Layout, Point, M_VisiblePieces, GetOverviewWindow(Layout));
}

WorldBuilderTimelineLook::FLayout UWorldBuilderTimeline::MakeLayout(const FGeometry& Geometry) const
{
	RefreshItems();
	return WorldBuilderTimelineLook::FLayout(Geometry.GetLocalSize(), NamesWidth, M_LaneCounts, 1.0 / Geometry.Scale);
}

void UWorldBuilderTimeline::RefreshItems() const
{
	const FWorldBuilderMission* const Mission = M_Film->GetMission();
	const int32 Film = M_Film->GetFilm();
	if (M_PiecesFrame == GFrameCounter && M_PiecesFilm == Film)
	{
		return;
	}
	M_Pieces.Reset();
	M_Lanes.Reset();
	M_PiecesFrame = GFrameCounter;
	M_PiecesFilm = Film;
	bM_NeedsPlacement = true;
	if (Mission)
	{
		CollectShots(*Mission, Film);
		CollectClips(*Mission, Film);
		CollectMarkers(*Mission, Film);
	}
}

void UWorldBuilderTimeline::RefreshPieces(const FLayout& Layout) const
{
	RefreshItems();
	const FWorldBuilderTimelineView& View = M_Film->GetView();
	const FVector2D Size(Layout.Right, Layout.Bottom);
	if (not bM_NeedsPlacement && M_PiecesStart == View.GetStart() && M_PiecesSpan == View.GetSecondsWide() && M_PiecesSize == Size)
	{
		return;
	}
	bM_NeedsPlacement = false;
	M_PiecesStart = View.GetStart();
	M_PiecesSpan = View.GetSecondsWide();
	M_PiecesSize = Size;
	M_VisiblePieces.Reset();
	if (const FWorldBuilderMission* const Mission = M_Film->GetMission())
	{
		PlacePieces(Layout, *Mission);
	}
}

void UWorldBuilderTimeline::CollectShots(const FWorldBuilderMission& Mission, const int32 Film) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	for (int32 Index = 0; Index < Mission.Shots.Num(); ++Index)
	{
		const FWorldBuilderFilmItem Item{EWorldBuilderFilmItem::Shot, Index};
		if (WorldBuilderFilmTimeline::GetFilm(Mission, Item) == Film)
		{
			M_Pieces.Add({Item, CameraRow, WorldBuilderFilmTimeline::GetStart(Mission, Item),
			              WorldBuilderFilmTimeline::GetSeconds(Mission, Item)});
		}
	}
}

void UWorldBuilderTimeline::CollectClips(const FWorldBuilderMission& Mission, const int32 Film) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	M_Lanes.Init(INDEX_NONE, Mission.FilmClips.Num());
	// While a piece is dragged past others the rows only grow, or they would jump up and down under the mouse.
	const bool bKeepsRoom = M_Film->GetIsDragging();
	for (int32 Row = 0; Row < RowCount; ++Row)
	{
		M_LaneCounts[Row] = bKeepsRoom ? FMath::Max(M_LaneCounts[Row], 1) : 1;
	}
	for (int32 Row = CameraRow + 1; Row < RowCount; ++Row)
	{
		const EWorldBuilderFilmTrack Track = static_cast<EWorldBuilderFilmTrack>(Row - 1);
		const TMap<int32, int32> Lanes = WorldBuilderFilmTimeline::FindLanes(Mission, Film, Track);
		for (const TPair<int32, int32>& Entry : Lanes)
		{
			if (M_Lanes.IsValidIndex(Entry.Key) && Entry.Value >= 0)
			{
				M_Lanes[Entry.Key] = Entry.Value;
				M_LaneCounts[Row] = FMath::Max(M_LaneCounts[Row], Entry.Value + 1);
			}
		}
	}
	for (int32 Index = 0; Index < Mission.FilmClips.Num(); ++Index)
	{
		const FWorldBuilderFilmClip& Clip = Mission.FilmClips[Index];
		if (M_Lanes[Index] >= 0 && Clip.Film == Film && GetRow(Clip.Track) != INDEX_NONE)
		{
			const FWorldBuilderFilmItem Item{EWorldBuilderFilmItem::Clip, Index};
			M_Pieces.Add({Item, GetRow(Clip.Track), Clip.Start, Clip.Seconds});
		}
	}
}

void UWorldBuilderTimeline::CollectMarkers(const FWorldBuilderMission& Mission, const int32 Film) const
{
	for (int32 Index = 0; Index < Mission.FilmMarkers.Num(); ++Index)
	{
		const FWorldBuilderFilmMarker& Marker = Mission.FilmMarkers[Index];
		if (Marker.Film == Film)
		{
			const FWorldBuilderFilmItem Item{EWorldBuilderFilmItem::Marker, Index};
			M_Pieces.Add({Item, INDEX_NONE, Marker.Seconds, 0.f});
		}
	}
}

void UWorldBuilderTimeline::PlacePieces(const FLayout& Layout, const FWorldBuilderMission& Mission) const
{
	for (const FTimelinePiece& Piece : M_Pieces)
	{
		const int32 Index = Piece.Item.Index;
		const int32 Lane = Piece.Item.Kind == EWorldBuilderFilmItem::Clip && M_Lanes.IsValidIndex(Index) ? M_Lanes[Index] : 0;
		PlacePiece(Layout, Piece, Lane, Mission);
	}
}

void UWorldBuilderTimeline::PlacePiece(const FLayout& Layout, const FTimelinePiece& Piece, const int32 Lane,
                                      const FWorldBuilderMission& Mission) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FWorldBuilderTimelineView& View = M_Film->GetView();
	if (not FMath::IsFinite(Piece.Start) || not FMath::IsFinite(Piece.Seconds))
	{
		return;
	}
	const double StartX = TimeX(Layout, View, Piece.Start);
	FBox2D Bounds(ForceInit);
	if (Piece.Item.Kind == EWorldBuilderFilmItem::Marker)
	{
		if (StartX < Layout.Left || StartX >= Layout.Right || not Mission.FilmMarkers.IsValidIndex(Piece.Item.Index))
		{
			return;
		}
		const FString& Note = Mission.FilmMarkers[Piece.Item.Index].Note;
		const double Width = Note.IsEmpty() ? 0.0 : FMath::Min(FindLabel(Note).Width, MarkerNoteLimit);
		Bounds = Marker(Layout, StartX, Width);
	}
	else
	{
		const double EndX = TimeX(Layout, View, Piece.Start + Piece.Seconds);
		if (EndX <= Layout.Left || StartX >= Layout.Right || Piece.Row < CameraRow || Piece.Row >= RowCount)
		{
			return;
		}
		Bounds = WorldBuilderTimelineLook::Piece(Layout.Row(Piece.Row), Lane, M_LaneCounts[Piece.Row], StartX, EndX);
	}
	const FBox2D Visible = Intersect(Bounds, Piece.Row == INDEX_NONE ? Layout.Ruler() : Layout.Rows());
	if (Visible.bIsValid)
	{
		M_VisiblePieces.Add({Piece.Item, Bounds, Piece.Row});
	}
}

FText UWorldBuilderTimeline::GetPieceName(const FWorldBuilderFilmItem& Item, const FWorldBuilderMission& Mission) const
{
	if (Item.Kind == EWorldBuilderFilmItem::Clip && Mission.FilmClips.IsValidIndex(Item.Index))
	{
		return GetClipName(Mission.FilmClips[Item.Index], Item.Index, Mission);
	}
	if (Item.Kind == EWorldBuilderFilmItem::Shot && Mission.Shots.IsValidIndex(Item.Index))
	{
		return GetShotName(Mission, Item.Index);
	}
	return FText::GetEmpty();
}

FText UWorldBuilderTimeline::GetShotName(const FWorldBuilderMission& Mission, const int32 Index) const
{
	const int32 Number = WorldBuilderShots::GetNumberInFilm(Mission.Shots, Index);
	const FString& Caption = Mission.Shots[Index].Caption;
	FItemName& Record = M_ShotNames.FindOrAdd(Index);
	if (Record.Variant != Number || not Record.Source.Equals(Caption, ESearchCase::CaseSensitive))
	{
		const FText LocalNumber = FText::AsNumber(Number);
		Record.Name = Caption.IsEmpty() ? FText::Format(LOCTEXT("Shot", "Shot {0}"), LocalNumber) :
			FText::Format(LOCTEXT("ShotWithCaption", "Shot {0}: {1}"), LocalNumber, FText::FromString(Caption));
		Record.Source = Caption;
		Record.Variant = Number;
	}
	return Record.Name;
}

FText UWorldBuilderTimeline::GetClipName(const FWorldBuilderFilmClip& Clip, const int32 Index, const FWorldBuilderMission& Mission) const
{
	if (Clip.Track != EWorldBuilderFilmTrack::Title)
	{
		return WorldBuilderFilmLibrary::GetClipName(Clip, GetSounds(), Mission.OwnSounds);
	}
	const FString& Words = Clip.Text.IsEmpty() ? Clip.SecondText : Clip.Text;
	const int32 Preset = static_cast<int32>(Clip.Preset);
	FItemName& Record = M_TitleNames.FindOrAdd(Index);
	if (Record.Variant != Preset || not Record.Source.Equals(Words, ESearchCase::CaseSensitive))
	{
		Record.Name = WorldBuilderFilmLibrary::GetClipName(Clip, GetSounds(), Mission.OwnSounds);
		Record.Source = Words;
		Record.Variant = Preset;
	}
	return Record.Name;
}

UWorldBuilderTimeline::FLabel& UWorldBuilderTimeline::FindLabel(const FString& Full) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const uint32 Key = FCrc::StrCrc32(*Full);
	FLabel* const Existing = M_Labels.Find(Key);
	if (Existing && Existing->Full.Equals(Full, ESearchCase::CaseSensitive))
	{
		return *Existing;
	}
	if (M_Labels.Num() >= MaxLabels)
	{
		M_Labels.Reset();
	}
	FLabel& New = M_Labels.FindOrAdd(Key);
	New.Full = Full;
	New.Display = Full;
	for (TCHAR& Character : New.Display)
	{
		if (FChar::IsLinebreak(Character) || Character == TEXT('\t'))
		{
			Character = TEXT(' ');
		}
	}
	New.Width = FontMeasure().Measure(New.Display, NameFont()).X;
	New.CharacterEnds.Reset();
	New.Shortened.Reset();
	return New;
}

const FString& UWorldBuilderTimeline::FitLabel(FLabel& Label, const double Width) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (Label.Width <= Width)
	{
		return Label.Display;
	}
	const int32 Step = FMath::FloorToInt(FMath::Max(0.0, Width) / LabelWidthStep);
	if (const FString* const Existing = Label.Shortened.Find(Step))
	{
		return *Existing;
	}
	if (Label.Shortened.Num() >= MaxFittedWidths)
	{
		Label.Shortened.Reset();
	}
	FString& Result = Label.Shortened.Add(Step);
	const FText EllipsisText = LOCTEXT("Ellipsis", "...");
	const FString& Ellipsis = EllipsisText.ToString();
	const double Available = Step * LabelWidthStep;
	const FSlateFontMeasure& Measure = FontMeasure();
	if (Measure.Measure(Ellipsis, NameFont()).X > Available)
	{
		return Result;
	}
	if (Label.CharacterEnds.IsEmpty())
	{
		const TSharedRef<IBreakIterator> Iterator = FBreakIterator::CreateCharacterBoundaryIterator();
		Iterator->SetStringRef(Label.Display);
		Label.CharacterEnds.Add(Iterator->ResetToBeginning());
		for (int32 End = Iterator->MoveToNext(); End != INDEX_NONE; End = Iterator->MoveToNext())
		{
			Label.CharacterEnds.Add(End);
		}
	}
	int32 First = 0;
	int32 Last = Label.CharacterEnds.Num() - 1;
	while (First < Last)
	{
		const int32 Middle = First + (Last - First + 1) / 2;
		if (Measure.Measure(Label.Display.Left(Label.CharacterEnds[Middle]) + Ellipsis, NameFont()).X <= Available)
		{
			First = Middle;
		}
		else
		{
			Last = Middle - 1;
		}
	}
	Result = Label.Display.Left(Label.CharacterEnds[First]) + Ellipsis;
	return Result;
}

void UWorldBuilderTimeline::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (not GetIsValidFilm())
	{
		return;
	}
	const FLayout Layout = MakeLayout(MyGeometry);
	M_Film->GetView().SetWidth(static_cast<float>(Layout.Right - Layout.Left));
	ScrollAtEdge(Layout, InDeltaTime);
}

FReply UWorldBuilderTimeline::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not GetIsValidFilm() || M_Press.IsSet())
	{
		return FReply::Unhandled();
	}
	const FKey Button = InMouseEvent.GetEffectingButton();
	const FVector2D Screen = InMouseEvent.GetScreenSpacePosition();
	const FVector2D Point = InGeometry.AbsoluteToLocal(Screen);
	const FLayout Layout = MakeLayout(InGeometry);
	FWorldBuilderTimelineView& View = M_Film->GetView();
	View.SetWidth(static_cast<float>(Layout.Right - Layout.Left));
	const FHit Hit = FindHit(InGeometry, Point);
	if (Button == EKeys::RightMouseButton)
	{
		if (OnMenu)
		{
			OnMenu(Hit.Item, Screen);
		}
		return FReply::Handled();
	}
	if (Button == EKeys::LeftMouseButton && OnPress)
	{
		OnPress();
	}
	if (Button != EKeys::MiddleMouseButton && (Button != EKeys::LeftMouseButton || Hit.Part == EPart::None))
	{
		return FReply::Unhandled();
	}
	FPress Press;
	Press.Button = Button;
	Press.Hit = Hit;
	Press.Down = Point;
	Press.Last = Point;
	Press.ViewStart = View.GetStart();
	Press.ViewEnd = View.GetEnd();
	Press.OverviewDuration = GetOverviewDuration();
	Press.DownSeconds = GetSecondsAt(Point.X);
	Press.bM_Blade = M_Film->GetTool() == EWorldBuilderFilmTool::Blade && Hit.Part == EPart::Piece;
	Press.bM_IgnoresMagnet = InMouseEvent.IsAltDown();
	M_Press = Press;
	if (Button == EKeys::LeftMouseButton && Hit.Item.GetIsSet() && not Press.bM_Blade)
	{
		M_Film->Select(Hit.Item);
		NotifyChanged();
	}
	UpdateHover(InGeometry, Point);
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UWorldBuilderTimeline::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (not GetIsValidFilm())
	{
		return FReply::Unhandled();
	}
	const FVector2D Point = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	if (M_Press.IsSet() && HasMouseCapture())
	{
		M_Press->bM_IgnoresMagnet = InMouseEvent.IsAltDown();
		MovePress(MakeLayout(InGeometry), Point);
	}
	UpdateHover(InGeometry, Point);
	return FReply::Handled();
}

FReply UWorldBuilderTimeline::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not M_Press.IsSet() || InMouseEvent.GetEffectingButton() != M_Press->Button)
	{
		return FReply::Unhandled();
	}
	const FVector2D Point = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	const bool bIsClick = not M_Press->bM_Moved && FVector2D::DistSquared(Point, M_Press->Down) < FMath::Square(DragThreshold);
	M_Press->bM_IgnoresMagnet = InMouseEvent.IsAltDown();
	if (not bIsClick && HasMouseCapture() && Point != M_Press->Last)
	{
		MovePress(MakeLayout(InGeometry), Point);
	}
	FinishPress(Point, bIsClick && HasMouseCapture());
	UpdateHover(InGeometry, Point);
	return FReply::Handled().ReleaseMouseCapture();
}

FReply UWorldBuilderTimeline::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not GetIsValidFilm() || M_Press.IsSet())
	{
		return FReply::Unhandled();
	}
	const FLayout Layout = MakeLayout(InGeometry);
	const FVector2D Point = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	FWorldBuilderTimelineView& View = M_Film->GetView();
	View.SetWidth(static_cast<float>(Layout.Right - Layout.Left));
	const float Delta = InMouseEvent.GetWheelDelta();
	if (InMouseEvent.IsShiftDown())
	{
		View.Scroll(-Delta * View.GetSecondsWide() * WheelScrollShare);
	}
	else
	{
		const double AnchorX = FMath::Clamp(Point.X, Layout.Left, Layout.Right);
		View.Zoom(FMath::Pow(WheelFactor, Delta), GetSecondsAt(AnchorX));
	}
	UpdateHover(InGeometry, Point);
	return FReply::Handled();
}

void UWorldBuilderTimeline::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	bM_HasPointer = false;
	UpdateTooltip({});
	if (not M_Press.IsSet())
	{
		SetCursor(EMouseCursor::Default);
	}
}

void UWorldBuilderTimeline::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	FinishPress(M_Pointer, false);
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
}

void UWorldBuilderTimeline::UpdateHover(const FGeometry& Geometry, const FVector2D& Point)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	M_Pointer = Point;
	const FVector2D Size = Geometry.GetLocalSize();
	bM_HasPointer = Point.X >= 0.0 && Point.Y >= 0.0 && Point.X < Size.X && Point.Y < Size.Y;
	const FHit Hit = M_Press.IsSet() ? M_Press->Hit : FindHit(Geometry, Point);
	const bool bBlade = Hit.Part == EPart::Piece && M_Film->GetTool() == EWorldBuilderFilmTool::Blade;
	const bool bResize = Hit.Grip != EWorldBuilderFilmGrip::Body || Hit.Part == EPart::OverviewStart || Hit.Part == EPart::OverviewEnd;
	const bool bHand = Hit.Item.GetIsSet() || Hit.Part == EPart::OverviewWindow ||
		(M_Press.IsSet() && M_Press->Button == EKeys::MiddleMouseButton);
	const EMouseCursor::Type PointerCursor = bBlade ? EMouseCursor::Crosshairs : bResize ? EMouseCursor::ResizeLeftRight :
		bHand ? EMouseCursor::Hand : EMouseCursor::Default;
	SetCursor(PointerCursor);
	UpdateTooltip(bM_HasPointer && not M_Press.IsSet() ? Hit : FHit());
}

void UWorldBuilderTimeline::UpdateTooltip(const FHit& Hit)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	FText Tooltip;
	const FWorldBuilderMission* const Mission = M_Film ? M_Film->GetMission() : nullptr;
	if (Hit.Part == EPart::Piece && Mission)
	{
		const FPiece* const Piece = M_VisiblePieces.FindByPredicate([&Hit](const FPiece& Candidate)
		{
			return Candidate.Item == Hit.Item;
		});
		if (Piece)
		{
			const FBox2D& Bounds = Piece->Bounds;
			const double Inset = Piece->Item.Kind == EWorldBuilderFilmItem::Shot ? OutlineWidth : 0.0;
			const double Left = FMath::Max(Bounds.Min.X + Inset, static_cast<double>(NamesWidth));
			const double Right = FMath::Min(Bounds.Max.X - Inset, M_PiecesSize.X);
			const FText Name = GetPieceName(Hit.Item, *Mission);
			const double Width = Right - Left - TextPadding * 2.0;
			Tooltip = FindLabel(Name.ToString()).Width > Width || Bounds.GetSize().Y < MinLabelHeight ? Name : FText::GetEmpty();
		}
	}
	if (not M_TooltipText.ToString().Equals(Tooltip.ToString(), ESearchCase::CaseSensitive))
	{
		M_TooltipText = Tooltip;
		SetToolTipText(Tooltip);
	}
}

void UWorldBuilderTimeline::NotifyChanged()
{
	if (OnChanged)
	{
		OnChanged();
	}
}

void UWorldBuilderTimeline::Scrub(const double X, const bool bIgnoresMagnet, const bool bFirst)
{
	if (bFirst && OnScrub)
	{
		OnScrub();
	}
	const float Seconds = GetSecondsAt(X);
	M_Film->SetPlayhead(bIgnoresMagnet ? Seconds : M_Film->SnapPlayhead(Seconds).Seconds);
	NotifyChanged();
}

void UWorldBuilderTimeline::MovePress(const FLayout& Layout, const FVector2D& Point)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	FPress& Press = M_Press.GetValue();
	const bool bFirst = not Press.bM_Moved;
	if (bFirst && FVector2D::DistSquared(Point, Press.Down) < FMath::Square(DragThreshold))
	{
		return;
	}
	Press.bM_Moved = true;
	Press.Last = Point;
	if (Press.Button == EKeys::MiddleMouseButton)
	{
		FWorldBuilderTimelineView& View = M_Film->GetView();
		View.SetStart(Press.ViewStart - View.GetSecondsFor(static_cast<float>(Point.X - Press.Down.X)));
		return;
	}
	if (IsOverviewPart(Press.Hit.Part))
	{
		MoveOverview(Layout, Point.X);
		return;
	}
	if (IsScrubPart(Press.Hit.Part))
	{
		if (bFirst && Press.Hit.Part == EPart::Row)
		{
			M_Film->ClearSelection();
		}
		Scrub(Point.X, Press.bM_IgnoresMagnet, bFirst);
		return;
	}
	if (Press.bM_Blade)
	{
		return;
	}
	if (bFirst)
	{
		StartPieceDrag();
	}
	MovePieceDrag(Point.X);
}

void UWorldBuilderTimeline::MoveOverview(const FLayout& Layout, const double X)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FPress& Press = M_Press.GetValue();
	const float Time = OverviewSeconds(Layout, Press.OverviewDuration, X);
	const float AtPress = OverviewSeconds(Layout, Press.OverviewDuration, Press.Down.X);
	const float Span = Press.ViewEnd - Press.ViewStart;
	FWorldBuilderTimelineView& View = M_Film->GetView();
	if (Press.Hit.Part == EPart::OverviewWindow || Press.Hit.Part == EPart::Overview)
	{
		const float Start = Press.Hit.Part == EPart::Overview ? Time - Span / 2.f : Press.ViewStart + Time - AtPress;
		View.SetStart(FMath::Clamp(Start, 0.f, FMath::Max(0.f, Press.OverviewDuration - Span)));
		return;
	}
	const bool bLeft = Press.Hit.Part == EPart::OverviewStart;
	const float Edge = (bLeft ? Press.ViewStart : Press.ViewEnd) + Time - AtPress;
	const float NextSpan = bLeft ? Press.ViewEnd - FMath::Max(0.f, Edge) : FMath::Min(Edge, Press.OverviewDuration) - Press.ViewStart;
	const float Width = FMath::Clamp(NextSpan, FWorldBuilderTimelineView::MinSecondsWide, FWorldBuilderTimelineView::MaxSecondsWide);
	View.Zoom(View.GetSecondsWide() / Width, bLeft ? Press.ViewEnd : Press.ViewStart);
	View.SetStart(bLeft ? Press.ViewEnd - View.GetSecondsWide() : Press.ViewStart);
}

void UWorldBuilderTimeline::StartPieceDrag()
{
	FPress& Press = M_Press.GetValue();
	const FWorldBuilderMission* const Mission = M_Film->GetMission();
	if (not Mission || not WorldBuilderFilmTimeline::GetIsValid(*Mission, Press.Hit.Item))
	{
		return;
	}
	const int32 Index = Press.Hit.Item.Index;
	const bool bIsClip = Press.Hit.Item.Kind == EWorldBuilderFilmItem::Clip && Mission->FilmClips.IsValidIndex(Index);
	const TOptional<FWorldBuilderFoundSound> Sound = bIsClip
		? FindSound(Mission->FilmClips[Index], *Mission) : TOptional<FWorldBuilderFoundSound>();
	const FPiece* const Piece = M_VisiblePieces.FindByPredicate([&Press](const FPiece& Candidate)
	{
		return Candidate.Item == Press.Hit.Item;
	});
	Press.OriginBounds = Piece ? Piece->Bounds : FBox2D(ForceInit);
	M_Film->BeginDrag(Press.Hit.Item, Press.Hit.Grip, Press.DownSeconds, Sound ? Sound->GetTrimSeconds() : 0.f);
	Press.bM_BeganEdit = M_Film->GetIsDragging();
}

void UWorldBuilderTimeline::MovePieceDrag(const double X)
{
	if (not M_Press->bM_BeganEdit || not M_Film->GetIsDragging())
	{
		return;
	}
	M_Film->DragTo(GetSecondsAt(X), M_Press->bM_IgnoresMagnet);
	M_PiecesFrame = MAX_uint64;
	NotifyChanged();
}

void UWorldBuilderTimeline::FinishPress(const FVector2D& Point, const bool bIsClick)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not M_Press.IsSet())
	{
		return;
	}
	const FPress Press = M_Press.GetValue();
	M_Press.Reset();
	if (Press.bM_BeganEdit && M_Film->GetIsDragging())
	{
		M_Film->EndDrag();
		M_PiecesFrame = MAX_uint64;
		NotifyChanged();
		return;
	}
	if (bIsClick && Press.Button == EKeys::LeftMouseButton)
	{
		ClickTimeline(Press, Point.X);
	}
}

void UWorldBuilderTimeline::ClickTimeline(const FPress& Press, const double X)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (Press.bM_Blade)
	{
		const float Time = GetSecondsAt(X);
		const float Cut = Press.bM_IgnoresMagnet ? Time : M_Film->SnapPlayhead(Time).Seconds;
		if (M_Film->Split(Press.Hit.Item, Cut))
		{
			M_PiecesFrame = MAX_uint64;
			NotifyChanged();
		}
		return;
	}
	if (Press.Hit.Part == EPart::Row)
	{
		M_Film->ClearSelection();
	}
	if (IsScrubPart(Press.Hit.Part))
	{
		Scrub(X, Press.bM_IgnoresMagnet, true);
	}
}

void UWorldBuilderTimeline::ScrollAtEdge(const FLayout& Layout, const float DeltaTime)
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not M_Press.IsSet() || not M_Press->bM_Moved || M_Press->Button != EKeys::LeftMouseButton ||
		(not M_Film->GetIsDragging() && not IsScrubPart(M_Press->Hit.Part)))
	{
		return;
	}
	const double X = M_Press->Last.X;
	const double Edge = FMath::Min(AutoScrollEdge, (Layout.Right - Layout.Left) / 2.0);
	if (Edge <= 0.0 || (X >= Layout.Left + Edge && X <= Layout.Right - Edge))
	{
		return;
	}
	const double Distance = X < Layout.Left + Edge ? X - Layout.Left - Edge : X - Layout.Right + Edge;
	const float Speed = static_cast<float>(FMath::Clamp(Distance / Edge, -1.0, 1.0));
	FWorldBuilderTimelineView& View = M_Film->GetView();
	const float Start = View.GetStart();
	View.Scroll(Speed * View.GetSecondsWide() * AutoScrollSharePerSecond * DeltaTime);
	if (Start == View.GetStart())
	{
		return;
	}
	const double FollowX = FMath::Clamp(X, Layout.Left, Layout.Right);
	if (M_Press->bM_BeganEdit)
	{
		MovePieceDrag(FollowX);
		return;
	}
	Scrub(FollowX, M_Press->bM_IgnoresMagnet, false);
}

int32 UWorldBuilderTimeline::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
                                        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, const int32 LayerId,
                                        const FWidgetStyle& InWidgetStyle, const bool bParentEnabled) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const int32 Base = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (not GetIsValidFilm())
	{
		return Base;
	}
	const FWorldBuilderMission* const Mission = M_Film->GetMission();
	const FCanvas Canvas{AllottedGeometry, OutDrawElements, MakeLayout(AllottedGeometry), Base + 1, {}, {}, {}};
	if (not Mission || Canvas.Layout.Right <= Canvas.Layout.Left)
	{
		return Base;
	}
	RefreshPieces(Canvas.Layout);
	PaintBackground(Canvas);
	PaintRuler(Canvas);
	PaintPieces(Canvas, *Mission);
	PaintOverview(Canvas);
	PaintGuides(Canvas, *Mission);
	return Canvas.Layer + Layers::Top;
}

void UWorldBuilderTimeline::PaintBackground(const FCanvas& Canvas) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FLayout& Layout = Canvas.Layout;
	Canvas.Rounded(Layout.Ruler(), Background, SteelRim, Layers::Background);
	for (int32 Row = CameraRow; Row < RowCount; ++Row)
	{
		Canvas.Rounded(Layout.Row(Row), Background, Steel, Layers::Background);
		PaintRowName(Canvas, Row);
	}
}

void UWorldBuilderTimeline::PaintRowName(const FCanvas& Canvas, const int32 Row) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FBox2D Lane = Canvas.Layout.Row(Row);
	if (not Lane.bIsValid)
	{
		return;
	}
	const FBox2D Name = MakeRect(0.0, Lane.Min.Y, Canvas.Layout.Left - NameGap, Lane.Max.Y);
	Canvas.Rounded(Name, Steel, SteelRim, Layers::Background);
	const bool bCamera = Row == CameraRow;
	const int32 TrackIndex = Row - 1;
	const FText Text = bCamera ? LOCTEXT("Camera", "Camera") :
		WorldBuilderFilmLibrary::GetTrackName(static_cast<EWorldBuilderFilmTrack>(TrackIndex));
	const double IconTop = Name.GetCenter().Y - IconSize / 2.0;
	UTexture2D* const Icon = bCamera ? M_Icons.Camera.Get() : M_Icons.Tracks.IsValidIndex(TrackIndex) ? M_Icons.Tracks[TrackIndex].Get() : nullptr;
	Canvas.Image(MakeRect(IconLeft, IconTop, IconLeft + IconSize, IconTop + IconSize), Icon, Layers::Detail, ESlateDrawEffect::None);
	const double Left = IconLeft + IconSize + IconLeft;
	Canvas.CenteredText(MakeRect(Left, Name.Min.Y, Name.Max.X, Name.Max.Y), Text.ToString(), NameFont(), BrightText, Layers::Names);
}

void UWorldBuilderTimeline::PaintRuler(const FCanvas& Canvas) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FLayout& Layout = Canvas.Layout;
	if (not Layout.Ruler().bIsValid)
	{
		return;
	}
	const FWorldBuilderTimelineView& View = M_Film->GetView();
	const float Step = View.GetRulerStep(MinRulerTickSpacing);
	const int32 Parts = FWorldBuilderTimelineView::GetRulerParts(Step);
	if (Step <= 0.f || Parts <= 0)
	{
		return;
	}
	const float TickStep = Step / Parts;
	const int32 First = FMath::CeilToInt(View.GetStart() / TickStep);
	const int32 Last = FMath::FloorToInt(View.GetEnd() / TickStep);
	Canvas.PushClip(Layout.Ruler());
	for (int32 Tick = First; Tick <= Last; ++Tick)
	{
		const float Seconds = Tick * TickStep;
		PaintRulerTick(Canvas, TimeX(Layout, View, Seconds), Seconds, Step, Tick % Parts == 0);
	}
	Canvas.PopClip();
}

void UWorldBuilderTimeline::PaintRulerTick(const FCanvas& Canvas, const double X, const float Seconds, const float Step,
                                          const bool bMajor) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const double Bottom = Canvas.Layout.RulerBottom;
	Canvas.Vertical(X, Bottom - (bMajor ? MajorTickHeight : SmallTickHeight), Bottom, OutlineWidth,
	                bMajor ? MutedText : SteelRim, Layers::Lines);
	if (bMajor)
	{
		const FBox2D Bounds = MakeRect(X + TextPadding, 0.0, X + MinRulerTickSpacing, Bottom);
		const FString Label = FWorldBuilderTimelineView::GetTimeText(Seconds, not FMath::IsNearlyEqual(Step, FMath::RoundToFloat(Step)));
		Canvas.CenteredText(Bounds, Label, SmallFont(), MutedText, Layers::Lines);
	}
}

void UWorldBuilderTimeline::PaintPieces(const FCanvas& Canvas, const FWorldBuilderMission& Mission) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (Canvas.Layout.Rows().bIsValid)
	{
		Canvas.PushClip(Canvas.Layout.Rows());
		for (const FPiece& Piece : M_VisiblePieces)
		{
			const int32 Index = Piece.Item.Index;
			if (Piece.Item.Kind == EWorldBuilderFilmItem::Shot && Mission.Shots.IsValidIndex(Index))
			{
				PaintShot(Canvas, Piece, Mission.Shots[Index]);
			}
			else if (Piece.Item.Kind == EWorldBuilderFilmItem::Clip && Mission.FilmClips.IsValidIndex(Index))
			{
				PaintClip(Canvas, Piece, Mission.FilmClips[Index]);
			}
		}
		Canvas.PopClip();
	}
	for (const FPiece& Piece : M_VisiblePieces)
	{
		if (Piece.Item.Kind == EWorldBuilderFilmItem::Marker && Mission.FilmMarkers.IsValidIndex(Piece.Item.Index))
		{
			PaintMarker(Canvas, Piece, Mission.FilmMarkers[Piece.Item.Index]);
		}
	}
}

void UWorldBuilderTimeline::PaintShot(const FCanvas& Canvas, const FPiece& Piece, const FWorldBuilderShot& Shot) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FBox2D& Bounds = Piece.Bounds;
	const bool bSelected = M_Film->GetSelected() == Piece.Item;
	const bool bHovered = bM_HasPointer && Contains(Bounds, M_Pointer);
	const FLinearColor Rim = PieceRim(ShotColor, bSelected, bHovered);
	Canvas.Rounded(Bounds, ShotColor * DarkenFill, Rim, Layers::Pieces, bSelected ? ActiveOutlineWidth : OutlineWidth);
	UTextureRenderTarget2D* const Picture = FindShotPicture(Shot, Piece.Item.Index);
	if (IsValid(Picture) && Picture->SizeY > 0)
	{
		const double Height = Bounds.GetSize().Y - ActiveOutlineWidth * 2.0;
		const double Width = FMath::Min3(Height * Picture->SizeX / Picture->SizeY, ThumbnailMaxWidth, Bounds.GetSize().X * ThumbnailShare);
		const double Left = Bounds.Min.X + ActiveOutlineWidth;
		const double Top = Bounds.Min.Y + ActiveOutlineWidth;
		const FBox2D Image = MakeRect(Left, Top, Left + Width, Top + Height);
		if (Image.bIsValid && Image.Max.X > Canvas.Layout.Left)
		{
			Canvas.Image(Image, Picture, Layers::Detail, ESlateDrawEffect::IgnoreTextureAlpha);
		}
	}
	if (Shot.BlendSeconds > 0.f && Shot.Seconds > 0.f)
	{
		const double Width = Bounds.GetSize().X * Shot.BlendSeconds / Shot.Seconds;
		const double End = FMath::Min(Bounds.Max.X - OutlineWidth, Bounds.Min.X + Width);
		if (End > Canvas.Layout.Left)
		{
			const FVector2D First = Bounds.Min + FVector2D(OutlineWidth);
			const double Bottom = Bounds.Max.Y - OutlineWidth;
			Canvas.Triangle(First, FVector2D(End, Bottom), FVector2D(First.X, Bottom),
			                BrightText.CopyWithNewOpacity(BlendOpacity), Layers::Detail);
			Canvas.Line(First, FVector2D(End, Bottom), MutedText, Layers::Detail);
		}
	}
	const FBox2D Plate = MakeRect(Bounds.Min.X + OutlineWidth, FMath::Max(Bounds.Min.Y, Bounds.Max.Y - TextHeight - OutlineWidth),
	                             Bounds.Max.X - OutlineWidth, Bounds.Max.Y - OutlineWidth);
	Canvas.Box(Plate, Background.CopyWithNewOpacity(CaptionOpacity), Layers::Detail);
	PaintLabel(Canvas, GetPieceName(Piece.Item, *M_Film->GetMission()), Plate);
}

void UWorldBuilderTimeline::PaintClip(const FCanvas& Canvas, const FPiece& Piece, const FWorldBuilderFilmClip& Clip) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FBox2D& Bounds = Piece.Bounds;
	const FLinearColor& Color = GetTrackColor(Clip.Track);
	const bool bSelected = M_Film->GetSelected() == Piece.Item;
	const bool bHovered = bM_HasPointer && Contains(Bounds, M_Pointer);
	Canvas.Rounded(Bounds, Color * DarkenFill, PieceRim(Color, bSelected, bHovered), Layers::Pieces,
	               bSelected ? ActiveOutlineWidth : OutlineWidth);
	const FWorldBuilderMission* const Mission = M_Film->GetMission();
	if (not Mission)
	{
		return;
	}
	if (const TOptional<FWorldBuilderFoundSound> Sound = FindSound(Clip, *Mission))
	{
		PaintWave(Canvas, Bounds, Clip, *Sound);
	}
	const double Width = Bounds.GetSize().X;
	if (Clip.FadeIn > 0.f && Clip.Seconds > 0.f)
	{
		const double End = Bounds.Min.X + Width * FMath::Clamp(Clip.FadeIn / Clip.Seconds, 0.f, 1.f);
		Canvas.Line(FVector2D(Bounds.Min.X, Bounds.Max.Y), FVector2D(End, Bounds.Min.Y), MutedText, Layers::Detail);
	}
	if (Clip.FadeOut > 0.f && Clip.Seconds > 0.f)
	{
		const double Start = Bounds.Max.X - Width * FMath::Clamp(Clip.FadeOut / Clip.Seconds, 0.f, 1.f);
		Canvas.Line(FVector2D(Start, Bounds.Min.Y), FVector2D(Bounds.Max.X, Bounds.Max.Y), MutedText, Layers::Detail);
	}
	PaintLabel(Canvas, GetPieceName(Piece.Item, *Mission), Bounds);
}

void UWorldBuilderTimeline::PaintWave(const FCanvas& Canvas, const FBox2D& Bounds, const FWorldBuilderFilmClip& Clip,
                                     const FWorldBuilderFoundSound& Sound) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const TArray<uint8>& Peaks = Sound.GetPeaks();
	const float SoundSeconds = Sound.GetSeconds();
	const float Volume = Clip.Volume * Sound.GetVolume();
	if (Peaks.IsEmpty() || SoundSeconds <= 0.f || Volume <= 0.f)
	{
		return;
	}
	const double Left = FMath::Max(Canvas.Layout.Left, Bounds.Min.X + OutlineWidth);
	const double SecondsPerUnit = Clip.Seconds / Bounds.GetSize().X;
	const bool bLoops = Sound.GetLoops();
	const double HeardEnd = bLoops ? Bounds.Max.X : Bounds.Min.X + (SoundSeconds - Clip.SoundOffset) / SecondsPerUnit;
	const double Right = FMath::Min3(Canvas.Layout.Right, Bounds.Max.X - OutlineWidth, HeardEnd);
	const double Middle = Bounds.GetCenter().Y;
	const double HalfHeight = Bounds.GetSize().Y * WaveHeightShare;
	Canvas.Stroke.Reset();
	for (double X = Left; X < Right; X += WaveSampleWidth)
	{
		const float Seconds = Clip.SoundOffset + static_cast<float>((X - Bounds.Min.X) * SecondsPerUnit);
		const double Peak = HalfHeight * WavePeak(Peaks, SoundSeconds, Seconds, Volume, bLoops);
		Canvas.Stroke.Add(FVector2D(X, Middle - Peak));
		Canvas.Stroke.Add(FVector2D(X, Middle + Peak));
	}
	if (Canvas.Stroke.Num() >= 2)
	{
		FSlateDrawElement::MakeLines(Canvas.Elements, Canvas.Layer + Layers::Detail, Canvas.Geometry.ToPaintGeometry(), Canvas.Stroke,
		                            ESlateDrawEffect::None, BrightText.CopyWithNewOpacity(WaveOpacity), true);
	}
}

void UWorldBuilderTimeline::PaintMarker(const FCanvas& Canvas, const FPiece& Piece, const FWorldBuilderFilmMarker& Marker) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FBox2D& Bounds = Piece.Bounds;
	const FLinearColor& Color = GetMarkerColor(Marker.Color);
	const bool bSelected = M_Film->GetSelected() == Piece.Item;
	const bool bHovered = bM_HasPointer && Contains(Bounds, M_Pointer);
	const FLinearColor Rim = PieceRim(Color, bSelected, bHovered);
	const double X = Bounds.Min.X + FlagWidth / 2.0;
	const double Top = Bounds.Min.Y;
	const double TipTop = FMath::Min(Bounds.Max.Y, Top + FlagBodyHeight);
	const double FlagRight = Bounds.Min.X + FlagWidth;
	Canvas.Vertical(X, TipTop, Canvas.Layout.OverviewTop, OutlineWidth, Rim.CopyWithNewOpacity(MarkerLineOpacity), Layers::Lines);
	Canvas.PushClip(Canvas.Layout.Ruler());
	Canvas.Rounded(MakeRect(Bounds.Min.X, Top, FlagRight, TipTop), Color, Rim, Layers::Names,
	               bSelected || bHovered ? ActiveOutlineWidth : OutlineWidth);
	Canvas.Tip(Bounds.Min.X, FlagRight, TipTop - OutlineWidth, FMath::Min(TipTop + FlagTipHeight, Bounds.Max.Y), Rim, Layers::Names);
	if (not Marker.Note.IsEmpty())
	{
		const double Left = FlagRight + TickLabelGap;
		const FBox2D Note = MakeRect(Left, Top, Bounds.Max.X, Bounds.Max.Y);
		Canvas.Rounded(Note, Background, Rim, Layers::Names);
		const FBox2D Text = MakeRect(Left + TextPadding / 2.0, Top, FMath::Min(Bounds.Max.X, Canvas.Layout.Right), Bounds.Max.Y);
		FLabel& Label = FindLabel(Marker.Note);
		Canvas.CenteredText(Text, FitLabel(Label, Text.GetSize().X - TextPadding / 2.0), NameFont(), BrightText, Layers::Shade);
	}
	Canvas.PopClip();
}

void UWorldBuilderTimeline::PaintLabel(const FCanvas& Canvas, const FText& Text, const FBox2D& Bounds) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not Bounds.bIsValid || Bounds.GetSize().Y < MinLabelHeight || Text.IsEmpty())
	{
		return;
	}
	const FBox2D Visible = VisibleLabel(Canvas.Layout, Bounds);
	if (not Visible.bIsValid)
	{
		return;
	}
	FLabel& Label = FindLabel(Text.ToString());
	const FString& Fitted = FitLabel(Label, Visible.GetSize().X);
	const FVector2D Shadow(1.0, 1.0);
	Canvas.CenteredText(FBox2D(Visible.Min + Shadow, Visible.Max + Shadow), Fitted, NameFont(), FLinearColor::Black, Layers::Names);
	Canvas.CenteredText(Visible, Fitted, NameFont(), BrightText, Layers::Names);
}

void UWorldBuilderTimeline::PaintOverview(const FCanvas& Canvas) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FLayout& Layout = Canvas.Layout;
	Canvas.Rounded(Layout.Overview(), Background, SteelRim, Layers::Background);
	const float Duration = GetOverviewDuration();
	for (const FTimelinePiece& Piece : M_Pieces)
	{
		PaintOverviewPiece(Canvas, Piece, Duration);
	}
	const FLinearColor Glass = BrightText.CopyWithNewOpacity(BandOpacity);
	Canvas.Rounded(GetOverviewWindow(Layout), Glass, MutedText, Layers::Guide, ActiveOutlineWidth);
	const double X = FMath::Min(OverviewX(Layout, Duration, M_Film->GetPlayhead()), Layout.Right - PlayheadWidth);
	Canvas.Vertical(X, Layout.OverviewTop, Layout.Bottom, PlayheadWidth, Yellow, Layers::Overlay);
}

void UWorldBuilderTimeline::PaintOverviewPiece(const FCanvas& Canvas, const FTimelinePiece& Piece, const float Duration) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (Piece.Row < CameraRow || Piece.Row >= RowCount)
	{
		return;
	}
	const FLayout& Layout = Canvas.Layout;
	const double Height = (Layout.Bottom - Layout.OverviewTop - OverviewInset * 2.0) / RowCount;
	const double Top = Layout.OverviewTop + OverviewInset + Height * Piece.Row;
	const double Left = OverviewX(Layout, Duration, Piece.Start);
	const double End = OverviewX(Layout, Duration, Piece.Start + Piece.Seconds);
	const double Right = FMath::Min(Layout.Right, FMath::Max(Left + OutlineWidth, End));
	const FLinearColor& Color = Piece.Row == CameraRow ? ShotColor : TrackColors[Piece.Row - 1];
	Canvas.Box(MakeRect(Left, Top, Right, Top + Height), Color, Layers::Pieces);
}

void UWorldBuilderTimeline::PaintGuides(const FCanvas& Canvas, const FWorldBuilderMission& Mission) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FLayout& Layout = Canvas.Layout;
	if (not Layout.Rows().bIsValid)
	{
		return;
	}
	const double End = TimeX(Layout, M_Film->GetView(), M_Film->GetFilmSeconds());
	Canvas.PushClip(Layout.Rows());
	Canvas.Box(MakeRect(FMath::Max(Layout.Left, End), Layout.RulerBottom, Layout.Right, Layout.OverviewTop),
	           FLinearColor::Black.CopyWithNewOpacity(UnplayedOpacity), Layers::Shade);
	PaintDrag(Canvas, Mission);
	PaintGuest(Canvas);
	PaintBlade(Canvas);
	Canvas.PopClip();
	PaintPlayhead(Canvas);
}

void UWorldBuilderTimeline::PaintPlayhead(const FCanvas& Canvas) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FLayout& Layout = Canvas.Layout;
	const double X = TimeX(Layout, M_Film->GetView(), M_Film->GetPlayhead());
	if (X < Layout.Left || X > Layout.Right)
	{
		return;
	}
	const FBox2D Handle = PlayheadHandle(Layout, X);
	if (not Handle.bIsValid)
	{
		return;
	}
	const double Tip = Handle.Max.Y - FlagTipHeight;
	Canvas.PushClip(Layout.Ruler());
	Canvas.Rounded(MakeRect(Handle.Min.X, Handle.Min.Y, Handle.Max.X, Tip), Yellow, Yellow, Layers::Overlay);
	Canvas.Tip(Handle.Min.X, Handle.Max.X, Tip - OutlineWidth, Handle.Max.Y, Yellow, Layers::Overlay);
	Canvas.PopClip();
	const double LineX = FMath::Min(X, Layout.Right - PlayheadWidth);
	Canvas.Vertical(LineX, Handle.Max.Y, Layout.OverviewTop, PlayheadWidth, Yellow, Layers::Overlay);
}

void UWorldBuilderTimeline::PaintDrag(const FCanvas& Canvas, const FWorldBuilderMission& Mission) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const TOptional<FVector2f> Origin = M_Film->GetDragOrigin();
	const FWorldBuilderFilmItem Item = M_Film->GetSelected();
	if (not Origin.IsSet() || not WorldBuilderFilmTimeline::GetIsValid(Mission, Item))
	{
		return;
	}
	const float Start = WorldBuilderFilmTimeline::GetStart(Mission, Item);
	const float Seconds = WorldBuilderFilmTimeline::GetSeconds(Mission, Item);
	PaintTimeBand(Canvas, Start, Seconds, M_Film->GetSnapLine());
	const FLayout& Layout = Canvas.Layout;
	if (M_Press.IsSet())
	{
		PaintGhost(Canvas, Origin.GetValue(), M_Press->OriginBounds);
	}
	const FText Readout = FText::Format(LOCTEXT("DragTiming", "{0} / {1}"),
		FText::FromString(FWorldBuilderTimelineView::GetTimeText(Start, true)),
		FText::FromString(FWorldBuilderTimelineView::GetTimeText(Seconds, true)));
	const double Left = FMath::Max(Layout.Left, FMath::Min(M_Pointer.X + DragLabelGap, Layout.Right - DragLabelWidth));
	const double Top = FMath::Clamp(M_Pointer.Y - TextHeight, Layout.RulerBottom, Layout.OverviewTop - TextHeight);
	Canvas.Rounded(MakeRect(Left, Top, Left + DragLabelWidth, Top + TextHeight), Background, Yellow, Layers::Top);
	const FBox2D Text = MakeRect(Left + TextPadding, Top, Left + DragLabelWidth, Top + TextHeight);
	Canvas.CenteredText(Text, Readout.ToString(), SmallFont(), Yellow, Layers::Top);
}

void UWorldBuilderTimeline::PaintGhost(const FCanvas& Canvas, const FVector2f& Origin, const FBox2D& OriginalBounds) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not OriginalBounds.bIsValid)
	{
		return;
	}
	const FLayout& Layout = Canvas.Layout;
	const double Left = TimeX(Layout, M_Film->GetView(), Origin.X);
	const double Right = TimeX(Layout, M_Film->GetView(), Origin.Y);
	const bool bIsFlag = Left == Right;
	const double Top = bIsFlag ? Layout.RulerBottom : OriginalBounds.Min.Y;
	const double Bottom = bIsFlag ? Layout.OverviewTop : OriginalBounds.Max.Y;
	for (double X = FMath::Max(Layout.Left, Left); X < FMath::Min(Layout.Right, Right); X += DashStep)
	{
		const double End = FMath::Min(X + DashLength, Right);
		Canvas.Box(MakeRect(X, Top, End, Top + OutlineWidth), MutedText, Layers::Guide);
		Canvas.Box(MakeRect(X, Bottom - OutlineWidth, End, Bottom), MutedText, Layers::Guide);
	}
	for (double Y = Top; Y < Bottom; Y += DashStep)
	{
		const double End = FMath::Min(Y + DashLength, Bottom);
		Canvas.Vertical(Left, Y, End, OutlineWidth, MutedText, Layers::Guide);
		if (not bIsFlag)
		{
			Canvas.Vertical(Right, Y, End, OutlineWidth, MutedText, Layers::Guide);
		}
	}
}

void UWorldBuilderTimeline::PaintGuest(const FCanvas& Canvas) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not M_Guest.IsSet())
	{
		return;
	}
	const FWorldBuilderTimelineGuest& Guest = M_Guest.GetValue();
	const FLayout& Layout = Canvas.Layout;
	const FWorldBuilderTimelineView& View = M_Film->GetView();
	const double Start = TimeX(Layout, View, Guest.Snap.Seconds);
	const double End = TimeX(Layout, View, Guest.Snap.Seconds + Guest.Seconds);
	const FBox2D Row = Layout.Row(GetRow(Guest.Track));
	const FLinearColor Color = GetTrackColor(Guest.Track);
	if (Guest.Label.IsEmpty())
	{
		const FBox2D Bounds = WorldBuilderTimelineLook::Piece(Row, 0, 1, Start, End);
		PaintTimeBand(Canvas, Guest.Snap.Seconds, Guest.Seconds, Guest.Snap.Line);
		Canvas.Rounded(Bounds, Color.CopyWithNewOpacity(BandOpacity), Yellow, Layers::Overlay, ActiveOutlineWidth);
		return;
	}
	const double Right = FMath::Min(Layout.Right, FMath::Max(End, Start + FileGuestWidth));
	const FBox2D Bounds = WorldBuilderTimelineLook::Piece(Row, 0, 1, FMath::Max(Start, Layout.Left), Right);
	const double LineX = FMath::Clamp(Start, Layout.Left, FMath::Max(Layout.Left, Layout.Right - PlayheadWidth));
	Canvas.Vertical(LineX, Layout.RulerBottom, Layout.OverviewTop, PlayheadWidth, Yellow, Layers::Overlay);
	PaintFileGuest(Canvas, Bounds, Guest.Label, Color);
}

void UWorldBuilderTimeline::PaintFileGuest(const FCanvas& Canvas, const FBox2D& Bounds, const FText& Label,
                                           const FLinearColor& Color) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not Bounds.bIsValid)
	{
		return;
	}
	const double Left = Bounds.Min.X;
	const double Top = Bounds.Min.Y;
	const double Right = Bounds.Max.X;
	const double Bottom = Bounds.Max.Y;
	constexpr float GuestOpacity = 0.40f;
	Canvas.Box(Bounds, Background, Layers::Overlay);
	Canvas.Box(Bounds, Color.CopyWithNewOpacity(GuestOpacity), Layers::Overlay);
	const FLinearColor Rim = FMath::Lerp(Color, BrightText, HoverRimMix);
	for (double X = Left; X < Right; X += DashStep)
	{
		const double End = FMath::Min(X + DashLength, Right);
		Canvas.Box(MakeRect(X, Top, End, Top + OutlineWidth), Rim, Layers::Top);
		Canvas.Box(MakeRect(X, Bottom - OutlineWidth, End, Bottom), Rim, Layers::Top);
	}
	for (double Y = Top; Y < Bottom; Y += DashStep)
	{
		const double End = FMath::Min(Y + DashLength, Bottom);
		Canvas.Vertical(Left, Y, End, OutlineWidth, Rim, Layers::Top);
		Canvas.Vertical(Right - OutlineWidth, Y, End, OutlineWidth, Rim, Layers::Top);
	}
	const FBox2D Text = MakeRect(Left + TextPadding, Top, Right - TextPadding, Bottom);
	if (Text.bIsValid && Bounds.GetSize().Y >= MinLabelHeight)
	{
		FLabel& Fitted = FindLabel(Label.ToString());
		Canvas.PushClip(Bounds);
		Canvas.CenteredText(Text, FitLabel(Fitted, Text.GetSize().X), NameFont(), BrightText, Layers::Top);
		Canvas.PopClip();
	}
}

void UWorldBuilderTimeline::PaintTimeBand(const FCanvas& Canvas, const float Start, const float Seconds, const TOptional<float>& Snap) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	const FLayout& Layout = Canvas.Layout;
	const FWorldBuilderTimelineView& View = M_Film->GetView();
	const double Left = TimeX(Layout, View, Start);
	const double Right = TimeX(Layout, View, Start + Seconds);
	const FBox2D Band = MakeRect(Left, Layout.RulerBottom, Right, Layout.OverviewTop);
	Canvas.Box(Band, Yellow.CopyWithNewOpacity(BandOpacity), Layers::Guide);
	if (Snap.IsSet())
	{
		Canvas.Vertical(TimeX(Layout, View, Snap.GetValue()), Layout.RulerBottom, Layout.OverviewTop, PlayheadWidth, Yellow, Layers::Overlay);
	}
}

void UWorldBuilderTimeline::PaintBlade(const FCanvas& Canvas) const
{
	using namespace WorldBuilderTimelineWidgetPrivate;
	if (not bM_HasPointer || M_Film->GetTool() != EWorldBuilderFilmTool::Blade || M_Film->GetIsDragging())
	{
		return;
	}
	const FHit Hit = WorldBuilderTimelineLook::FindHit(Canvas.Layout, M_Pointer, M_VisiblePieces, FBox2D(ForceInit));
	if (Hit.Part != EPart::Piece)
	{
		return;
	}
	const FPiece* const Piece = M_VisiblePieces.FindByPredicate([&Hit](const FPiece& Candidate)
	{
		return Candidate.Item == Hit.Item;
	});
	if (Piece)
	{
		Canvas.Vertical(M_Pointer.X, Piece->Bounds.Min.Y, Piece->Bounds.Max.Y, OutlineWidth, Blade, Layers::Overlay);
	}
}

#undef LOCTEXT_NAMESPACE
