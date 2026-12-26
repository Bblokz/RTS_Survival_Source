// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTimelineLook.h"

#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTimelineView.h"

namespace WorldBuilderTimelineLookPrivate
{
	constexpr double RulerHeight = 32.0;
	constexpr double CameraHeight = 62.0;
	constexpr double OverviewHeight = 22.0;
	constexpr double MinTrackHeight = 14.0;
	constexpr double PartGap = 4.0;
	constexpr double PieceInset = 2.0;
	constexpr double InsetDivisor = 12.0;
	constexpr double MaximumTrimWidth = 8.0;
	constexpr double TrimWidthDivisor = 3.0;
	constexpr double FlagHalfWidth = 7.0;
	constexpr double FlagNoteGap = 4.0;
	constexpr double FlagNotePadding = 6.0;
	constexpr double FlagTop = 1.0;
	constexpr double FlagHeight = 20.0;
	constexpr double HeadHalfWidth = 10.0;
	constexpr double HeadHeight = 13.0;
	constexpr double MinOverviewWindowWidth = 12.0;
	constexpr double FullPeak = 255.0;

	double NonNegative(const double Value)
	{
		return FMath::IsFinite(Value) ? FMath::Max(0.0, Value) : 0.0;
	}

	double ToPixels(const double Value, const double Pixel)
	{
		return Pixel > 0.0 ? FMath::RoundToDouble(Value / Pixel) * Pixel : Value;
	}

	double ToFewerPixels(const double Value, const double Pixel)
	{
		return Pixel > 0.0 ? FMath::FloorToDouble(Value / Pixel + UE_KINDA_SMALL_NUMBER) * Pixel : Value;
	}

	double GripWidth(const FBox2D& Bounds)
	{
		return FMath::Min(MaximumTrimWidth, Bounds.GetSize().X / TrimWidthDivisor);
	}

	EWorldBuilderFilmGrip FindGrip(const FBox2D& Bounds, const double X)
	{
		const double Width = GripWidth(Bounds);
		if (X - Bounds.Min.X < Width)
		{
			return EWorldBuilderFilmGrip::StartEdge;
		}
		return Bounds.Max.X - X <= Width ? EWorldBuilderFilmGrip::EndEdge : EWorldBuilderFilmGrip::Body;
	}

	WorldBuilderTimelineLook::EPart FindOverviewPart(const FBox2D& Window, const double X)
	{
		using namespace WorldBuilderTimelineLook;
		if (not Window.bIsValid)
		{
			return EPart::Overview;
		}
		const double Width = GripWidth(Window);
		if (FMath::Abs(X - Window.Min.X) <= Width)
		{
			return EPart::OverviewStart;
		}
		if (FMath::Abs(X - Window.Max.X) <= Width)
		{
			return EPart::OverviewEnd;
		}
		return X > Window.Min.X && X < Window.Max.X ? EPart::OverviewWindow : EPart::Overview;
	}
}

namespace WorldBuilderTimelineLook
{
	using WorldBuilderTimelineLookPrivate::NonNegative;

	FLayout::FLayout(const FVector2D& Size, const double NamesWidth, const TConstArrayView<int32> LaneCounts, const double Pixel)
		: Left(FMath::Min(NonNegative(NamesWidth), NonNegative(Size.X)))
		, Right(NonNegative(Size.X))
		, Gap(WorldBuilderTimelineLookPrivate::ToPixels(WorldBuilderTimelineLookPrivate::PartGap, Pixel))
		, RulerBottom(FMath::Min(WorldBuilderTimelineLookPrivate::ToPixels(WorldBuilderTimelineLookPrivate::RulerHeight, Pixel), NonNegative(Size.Y)))
		, OverviewTop(FMath::Max(RulerBottom, WorldBuilderTimelineLookPrivate::ToFewerPixels(
			  NonNegative(Size.Y) - WorldBuilderTimelineLookPrivate::OverviewHeight, Pixel)))
		, Bottom(NonNegative(Size.Y))
	{
		using namespace WorldBuilderTimelineLookPrivate;
		const double ContentHeight = FMath::Max(0.0, OverviewTop - RulerBottom - Gap);
		CameraHeight = FMath::Min(WorldBuilderTimelineLookPrivate::CameraHeight, ContentHeight / 2.0);
		const auto GetLanes = [LaneCounts](const int32 Row)
		{
			return LaneCounts.IsValidIndex(Row) ? FMath::Max(LaneCounts[Row], 1) : 1;
		};
		int32 AllLanes = 0;
		for (int32 Row = CameraRow + 1; Row < RowCount; ++Row)
		{
			AllLanes += GetLanes(Row);
		}
		// Every row keeps enough for its name; the rest goes to where pieces lie below each other.
		const double TracksHeight = ContentHeight - CameraHeight;
		const double Least = FMath::Min(MinTrackHeight, TracksHeight / (RowCount - 1));
		const double PerLane = (TracksHeight - Least * (RowCount - 1)) / AllLanes;
		// The camera gets what is left of the pixels.
		CameraHeight = ContentHeight;
		for (int32 Row = CameraRow + 1; Row < RowCount; ++Row)
		{
			RowHeights[Row] = ToFewerPixels(Least + PerLane * GetLanes(Row), Pixel);
			CameraHeight -= RowHeights[Row];
		}
		RowHeights[CameraRow] = CameraHeight;
		RowTops[CameraRow] = RulerBottom + Gap;
		for (int32 Row = CameraRow + 1; Row < RowCount; ++Row)
		{
			RowTops[Row] = RowTops[Row - 1] + RowHeights[Row - 1];
		}
	}

	FBox2D FLayout::Ruler() const
	{
		return Rect(Left, 0.0, Right, RulerBottom);
	}

	FBox2D FLayout::Row(const int32 Index) const
	{
		if (Index < CameraRow || Index >= RowCount)
		{
			return FBox2D(ForceInit);
		}
		return Rect(Left, RowTops[Index], Right, RowTops[Index] + RowHeights[Index] - Gap);
	}

	FBox2D FLayout::Rows() const
	{
		return Rect(Left, RulerBottom + Gap, Right, OverviewTop - Gap);
	}

	FBox2D FLayout::Overview() const
	{
		return Rect(Left, OverviewTop, Right, Bottom);
	}

	double FLayout::LaneHeight(const int32 RowIndex, const int32 LaneCount) const
	{
		const FBox2D Bounds = Row(RowIndex);
		return Bounds.bIsValid && LaneCount > 0 ? Bounds.GetSize().Y / LaneCount : 0.0;
	}

	int32 GetRow(const EWorldBuilderFilmTrack Track)
	{
		return Track < EWorldBuilderFilmTrack::Count ? static_cast<int32>(Track) + 1 : INDEX_NONE;
	}

	FBox2D Rect(const double Left, const double Top, const double Right, const double Bottom)
	{
		if (not FMath::IsFinite(Left) || not FMath::IsFinite(Top) || not FMath::IsFinite(Right) ||
			not FMath::IsFinite(Bottom) || Left >= Right || Top >= Bottom)
		{
			return FBox2D(ForceInit);
		}
		return FBox2D(FVector2D(Left, Top), FVector2D(Right, Bottom));
	}

	FBox2D Intersect(const FBox2D& First, const FBox2D& Second)
	{
		if (not First.bIsValid || not Second.bIsValid)
		{
			return FBox2D(ForceInit);
		}
		return Rect(FMath::Max(First.Min.X, Second.Min.X), FMath::Max(First.Min.Y, Second.Min.Y),
		            FMath::Min(First.Max.X, Second.Max.X), FMath::Min(First.Max.Y, Second.Max.Y));
	}

	bool Contains(const FBox2D& Bounds, const FVector2D& Point)
	{
		return Bounds.bIsValid && Point.X >= Bounds.Min.X && Point.X < Bounds.Max.X &&
			Point.Y >= Bounds.Min.Y && Point.Y < Bounds.Max.Y;
	}

	double TimeX(const FLayout& Layout, const FWorldBuilderTimelineView& View, const float Seconds)
	{
		return Layout.Left + static_cast<double>(View.ToPixels(Seconds)) * (Layout.Right - Layout.Left) / View.GetWidth();
	}

	FBox2D Piece(const FBox2D& Row, const int32 Lane, const int32 LaneCount, const double StartX, const double EndX)
	{
		using namespace WorldBuilderTimelineLookPrivate;
		if (not Row.bIsValid || Lane < 0 || Lane >= LaneCount)
		{
			return FBox2D(ForceInit);
		}
		const double Height = Row.GetSize().Y / LaneCount;
		const double Inset = FMath::Min(PieceInset, Height / InsetDivisor);
		const double Top = Row.Min.Y + Lane * Height;
		return Rect(StartX, Top + Inset, EndX, Top + Height - Inset);
	}

	FBox2D Marker(const FLayout& Layout, const double X, const double NoteWidth)
	{
		using namespace WorldBuilderTimelineLookPrivate;
		const double Right = X + FlagHalfWidth + (NoteWidth > 0.0 ? FlagNoteGap + NoteWidth + FlagNotePadding : 0.0);
		return Rect(X - FlagHalfWidth, FlagTop, Right, FMath::Min(FlagTop + FlagHeight, Layout.RulerBottom));
	}

	FBox2D PlayheadHandle(const FLayout& Layout, const double X)
	{
		using namespace WorldBuilderTimelineLookPrivate;
		return Rect(X - HeadHalfWidth, FMath::Max(0.0, Layout.RulerBottom - HeadHeight), X + HeadHalfWidth, Layout.RulerBottom);
	}

	double OverviewX(const FLayout& Layout, const float Duration, const float Seconds)
	{
		const double Share = FMath::IsFinite(Duration) && Duration > 0.f ? NonNegative(Seconds) / Duration : 0.0;
		return Layout.Left + (Layout.Right - Layout.Left) * FMath::Min(Share, 1.0);
	}

	float OverviewSeconds(const FLayout& Layout, const float Duration, const double X)
	{
		const double Width = Layout.Right - Layout.Left;
		if (Width <= 0.0 || not FMath::IsFinite(X))
		{
			return 0.f;
		}
		return static_cast<float>(NonNegative(Duration) * FMath::Clamp((X - Layout.Left) / Width, 0.0, 1.0));
	}

	FBox2D OverviewWindow(const FLayout& Layout, const float Duration, const float Start, const float End)
	{
		using namespace WorldBuilderTimelineLookPrivate;
		const double Left = OverviewX(Layout, Duration, Start);
		const double Right = OverviewX(Layout, Duration, End);
		const double Width = Layout.Right - Layout.Left;
		if (Left >= Right || Width <= 0.0)
		{
			return FBox2D(ForceInit);
		}
		const double Grabbable = FMath::Min(Width, FMath::Max(MinOverviewWindowWidth, Right - Left));
		const double StartX = FMath::Clamp((Left + Right - Grabbable) / 2.0, Layout.Left, Layout.Right - Grabbable);
		return Rect(StartX, Layout.OverviewTop, StartX + Grabbable, Layout.Bottom);
	}

	FHit FindHit(const FLayout& Layout, const FVector2D& Point, const TConstArrayView<FPiece> Pieces, const FBox2D& Window)
	{
		using namespace WorldBuilderTimelineLookPrivate;
		if (Contains(Layout.Overview(), Point))
		{
			return {FindOverviewPart(Window, Point.X)};
		}
		const bool bIsRuler = Contains(Layout.Ruler(), Point);
		if (not bIsRuler && not Contains(Layout.Rows(), Point))
		{
			return {};
		}
		for (int32 Index = Pieces.Num() - 1; Index >= 0; --Index)
		{
			const FPiece& Piece = Pieces[Index];
			const bool bIsMarker = Piece.Item.Kind == EWorldBuilderFilmItem::Marker;
			if (bIsMarker == bIsRuler && Piece.Item.Index >= 0 && Piece.Item.GetIsSet() && Contains(Piece.Bounds, Point))
			{
				const EWorldBuilderFilmGrip Grip = bIsMarker ? EWorldBuilderFilmGrip::Body : FindGrip(Piece.Bounds, Point.X);
				return {bIsMarker ? EPart::Marker : EPart::Piece, Piece.Item, Grip};
			}
		}
		return {bIsRuler ? EPart::Ruler : EPart::Row};
	}

	float WavePeak(const TConstArrayView<uint8> Peaks, const float Duration, const float SourceSeconds, const float Volume, const bool bLoops)
	{
		using namespace WorldBuilderTimelineLookPrivate;
		if (Peaks.IsEmpty() || not FMath::IsFinite(Duration) || Duration <= 0.f || not FMath::IsFinite(SourceSeconds) ||
			SourceSeconds < 0.f || (not bLoops && SourceSeconds >= Duration))
		{
			return 0.f;
		}
		const double Time = bLoops ? FMath::Fmod(static_cast<double>(SourceSeconds), static_cast<double>(Duration)) : SourceSeconds;
		const int32 Index = FMath::Min(FMath::FloorToInt(Time / Duration * Peaks.Num()), Peaks.Num() - 1);
		return static_cast<float>(FMath::Min(1.0, (Peaks[Index] / FullPeak) * NonNegative(Volume)));
	}
}
