// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSoundTrim.h"

#include "Input/Events.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "WorldBuilderTimeline.h"
#include "WorldBuilderTimelineLook.h"

namespace WorldBuilderSoundTrimPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr int32 MinFrames = static_cast<int32>(MinSeconds * SampleRate);
	constexpr int32 TightestSeconds = 2;
	constexpr int32 MaxPeakColumns = FWorldBuilderSoundImport::WidePeakCount;
	constexpr double ZoomFactor = 1.4;
	constexpr double HandleReach = 8.0;
	constexpr double EdgeReach = 20.0;
	constexpr double PanThreshold = 3.0;
	constexpr double EdgeScrollWidthsPerSecond = 0.6;
	constexpr double PeakHeightShare = 0.46;
	constexpr double StrokeStep = 1.0;
	constexpr float HandleWidth = 2.f;
	constexpr double GripSize = 11.0;
	constexpr double GripHeight = 19.0;
	constexpr double Half = 0.5;
	constexpr int32 WaveLayer = 1;
	constexpr int32 ShadeLayer = 2;
	constexpr int32 GuideLayer = 3;
	constexpr int32 HandleLayer = 4;
	constexpr int32 PlayLayer = 5;
	constexpr FLinearColor Background(0.012f, 0.017f, 0.02f);
	constexpr FLinearColor Shade(0.f, 0.f, 0.f, 0.7f);
	constexpr FLinearColor Gold(1.f, 0.71f, 0.08f);

	bool HasWidth(const double Width)
	{
		return FMath::IsFinite(Width) && Width > 0.0;
	}

	double MouseX(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		return Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).X;
	}

	double FadeFrames(const float Seconds, const int32 Limit)
	{
		return FMath::IsFinite(Seconds) ? FMath::Clamp(static_cast<double>(Seconds) * SampleRate, 0.0, static_cast<double>(Limit)) : 0.0;
	}

	int32 PeakBetween(const FWorldBuilderSamples& Samples, const int32 Start, const int32 End)
	{
		int32 Peak = 0;
		for (int32 Index = Start * Samples.Channels; Index < End * Samples.Channels; ++Index)
		{
			Peak = FMath::Max(Peak, FMath::Abs(static_cast<int32>(Samples.Samples[Index])));
		}
		return Peak;
	}

	int32 FindPeak(const FWorldBuilderSamples& Samples, const int32 Start, const int32 End,
	               const TConstArrayView<uint16> Blocks, const int32 BlockSize)
	{
		if (BlockSize <= 0 || End - Start < BlockSize)
		{
			return PeakBetween(Samples, Start, End);
		}
		const int32 FirstBlock = Start / BlockSize + (Start % BlockSize != 0);
		const int32 LastBlock = End / BlockSize;
		if (FirstBlock >= LastBlock || LastBlock > Blocks.Num())
		{
			return PeakBetween(Samples, Start, End);
		}
		int32 Peak = FMath::Max(PeakBetween(Samples, Start, FirstBlock * BlockSize), PeakBetween(Samples, LastBlock * BlockSize, End));
		for (int32 Block = FirstBlock; Block < LastBlock; ++Block)
		{
			Peak = FMath::Max(Peak, static_cast<int32>(Blocks[Block]));
		}
		return Peak;
	}
}

double WorldBuilderSoundTrim::FView::ToX(const double Frame, const double Width) const
{
	using namespace WorldBuilderSoundTrimPrivate;
	return HasWidth(Width) && FMath::IsFinite(Frame) && FMath::IsFinite(Start) && FMath::IsFinite(Frames) && Frames > 0.0
		? (Frame - Start) * Width / Frames : 0.0;
}

int32 WorldBuilderSoundTrim::FView::ToFrame(const double X, const double Width, const int32 TotalFrames) const
{
	using namespace WorldBuilderSoundTrimPrivate;
	if (TotalFrames <= 0 || not HasWidth(Width) || not FMath::IsFinite(X) || not FMath::IsFinite(Start)
		|| not FMath::IsFinite(Frames) || Frames <= 0.0)
	{
		return 0;
	}
	const double Share = FMath::Clamp(X / Width, 0.0, 1.0);
	return FMath::RoundToInt(FMath::Clamp(Start + Share * Frames, 0.0, static_cast<double>(TotalFrames)));
}

void WorldBuilderSoundTrim::FView::Zoom(const double Steps, const double X, const double Width, const int32 TotalFrames)
{
	using namespace WorldBuilderSoundTrimPrivate;
	if (TotalFrames <= 0 || not HasWidth(Width) || not FMath::IsFinite(Steps) || not FMath::IsFinite(X)
		|| not FMath::IsFinite(Start) || not FMath::IsFinite(Frames) || Frames <= 0.0)
	{
		return;
	}
	const double Anchor = FMath::Clamp(X / Width, 0.0, 1.0);
	const double Minimum = FMath::Min(TotalFrames, TightestSeconds * SampleRate);
	const double NewFrames = FMath::Clamp(Frames / FMath::Pow(ZoomFactor, Steps), Minimum, static_cast<double>(TotalFrames));
	Start = FMath::Clamp(Start + Anchor * (Frames - NewFrames), 0.0, TotalFrames - NewFrames);
	Frames = NewFrames;
}

void WorldBuilderSoundTrim::FView::Scroll(const double Units, const double Width, const int32 TotalFrames)
{
	using namespace WorldBuilderSoundTrimPrivate;
	if (not HasWidth(Width) || not FMath::IsFinite(Units) || not FMath::IsFinite(Start) || not FMath::IsFinite(Frames)
		|| Frames <= 0.0 || Frames >= TotalFrames)
	{
		return;
	}
	Start = FMath::Clamp(Start + Units * Frames / Width, 0.0, TotalFrames - Frames);
}

WorldBuilderSoundTrim::EHandle WorldBuilderSoundTrim::HitHandle(const FView& View, const FWorldBuilderSampleRange& Range,
                                                               const double X, const double Width)
{
	using namespace WorldBuilderSoundTrimPrivate;
	if (not HasWidth(Width) || not FMath::IsFinite(X) || not FMath::IsFinite(View.Start) || not FMath::IsFinite(View.Frames)
		|| View.Frames <= 0.0 || Range.Start >= Range.End)
	{
		return EHandle::None;
	}
	const auto Distance = [&View, X, Width](const int32 Frame)
	{
		const double At = View.ToX(Frame, Width);
		return At >= 0.0 && At <= Width ? FMath::Abs(X - At) : TNumericLimits<double>::Max();
	};
	const double StartDistance = Distance(Range.Start);
	const double EndDistance = Distance(Range.End);
	if (FMath::Min(StartDistance, EndDistance) > HandleReach)
	{
		return EHandle::None;
	}
	return StartDistance <= EndDistance ? EHandle::Start : EHandle::End;
}

FWorldBuilderSampleRange WorldBuilderSoundTrim::MoveHandle(FWorldBuilderSampleRange Range, const EHandle Handle,
                                                          const int32 Frame, const int32 TotalFrames)
{
	using namespace WorldBuilderSoundTrimPrivate;
	const int32 Total = FMath::Max(0, TotalFrames);
	const int32 Minimum = FMath::Min(Total, MinFrames);
	Range.Start = FMath::Clamp(Range.Start, 0, Total - Minimum);
	Range.End = FMath::Clamp(Range.End, Range.Start + Minimum, Total);
	if (Handle == EHandle::Start)
	{
		Range.Start = FMath::Clamp(Frame, 0, Range.End - Minimum);
	}
	if (Handle == EHandle::End)
	{
		Range.End = FMath::Clamp(Frame, Range.Start + Minimum, Total);
	}
	return Range;
}

TArray<uint8> WorldBuilderSoundTrim::MakeVisiblePeaks(const FWorldBuilderSamples& Samples, const FView& View, const int32 Count,
                                                     const TConstArrayView<uint16> Blocks, const int32 BlockSize)
{
	using namespace WorldBuilderSoundTrimPrivate;
	const int32 Total = Samples.GetFrames();
	if (Samples.Channels <= 0 || Samples.Channels > MaxChannels || Total <= 0 || Count <= 0 || Count > MaxPeakColumns
		|| not FMath::IsFinite(View.Start) || not FMath::IsFinite(View.Frames) || View.Frames <= 0.0)
	{
		return {};
	}
	const int32 Start = View.ToFrame(0.0, Count, Total);
	const int32 Frames = View.ToFrame(Count, Count, Total) - Start;
	if (Frames <= 0)
	{
		return {};
	}
	TArray<int32, TInlineAllocator<MaxPeakColumns>> Raw;
	int32 Loudest = 0;
	for (int32 Column = 0; Column < Count; ++Column)
	{
		const int64 VisibleFrames = Frames;
		const int32 First = Start + static_cast<int32>(VisibleFrames * Column / Count);
		const int32 Last = Start + static_cast<int32>(VisibleFrames * (Column + 1) / Count);
		const int32 Peak = FindPeak(Samples, First, FMath::Max(First + 1, Last), Blocks, BlockSize);
		Raw.Add(Peak);
		Loudest = FMath::Max(Loudest, Peak);
	}
	for (const uint16 Peak : Blocks)
	{
		Loudest = FMath::Max(Loudest, static_cast<int32>(Peak));
	}
	TArray<uint8> Peaks;
	Peaks.Reserve(Count);
	const double Scale = Loudest > 0 ? 1.0 / Loudest : 0.0;
	for (const int32 Peak : Raw)
	{
		Peaks.Add(static_cast<uint8>(FMath::RoundToInt(FMath::Sqrt(Peak * Scale) * MAX_uint8)));
	}
	return Peaks;
}

struct UWorldBuilderSoundTrim::FPaint
{
	const FGeometry& Geometry;
	FSlateWindowElementList& Elements;
	FVector2D Size;
	int32 Layer;
	ESlateDrawEffect Effect;

	void Fill(const FVector2D& Position, const FVector2D& Extent, const FLinearColor& Color, const int32 Level) const
	{
		if (Extent.X <= 0.0 || Extent.Y <= 0.0)
		{
			return;
		}
		FSlateDrawElement::MakeBox(Elements, Layer + Level, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position)),
			FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")), Effect, Color);
	}

	void Line(const FVector2D& Start, const FVector2D& End, const FLinearColor& Color, const int32 Level, const float Width = 1.f) const
	{
		FSlateDrawElement::MakeLines(Elements, Layer + Level, Geometry.ToPaintGeometry(), {Start, End}, Effect, Color, true, Width);
	}
};

void UWorldBuilderSoundTrim::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::Visible);
	SetClipping(EWidgetClipping::ClipToBoundsAlways);
	ForceVolatile(true);
}

void UWorldBuilderSoundTrim::SetSource(const TSharedPtr<const FWorldBuilderSamples, ESPMode::ThreadSafe>& Samples, const TArray<uint8>& Peaks,
                                      const TArray<uint16>& PeakBlocks, const int32 PeakBlockSize)
{
	if (M_Samples == Samples)
	{
		return;
	}
	M_Samples = Samples;
	M_Overview = Peaks;
	M_PeakBlocks = PeakBlocks;
	M_PeakBlockSize = PeakBlockSize;
	M_View = {0.0, static_cast<double>(GetFrames())};
	M_Drag = {};
	M_Cache = {};
}

void UWorldBuilderSoundTrim::SetSettings(const FWorldBuilderImportSettings& Settings)
{
	M_Settings = Settings;
	if (M_Drag.Handle == WorldBuilderSoundTrim::EHandle::None)
	{
		M_DrawRange = Settings.Range;
	}
}

void UWorldBuilderSoundTrim::SetPlayhead(const TOptional<int32> Frame)
{
	M_Playhead = Frame;
}

int32 UWorldBuilderSoundTrim::GetFrames() const
{
	return M_Samples ? M_Samples->GetFrames() : 0;
}

bool UWorldBuilderSoundTrim::GetIsZoomed() const
{
	return M_View.Frames < GetFrames();
}

const TArray<uint8>& UWorldBuilderSoundTrim::GetVisiblePeaks(const double Width) const
{
	using namespace WorldBuilderSoundTrimPrivate;
	if (not M_Samples || not GetIsZoomed())
	{
		return M_Overview;
	}
	const int32 Count = FMath::RoundToInt(FMath::Clamp(Width, 1.0, static_cast<double>(MaxPeakColumns)));
	if (M_Cache.View != M_View || M_Cache.Count != Count)
	{
		M_Cache = {M_View, Count, WorldBuilderSoundTrim::MakeVisiblePeaks(*M_Samples, M_View, Count, M_PeakBlocks, M_PeakBlockSize)};
	}
	return M_Cache.Peaks;
}

void UWorldBuilderSoundTrim::PaintWave(const FPaint& Paint) const
{
	using namespace WorldBuilderSoundTrimPrivate;
	const TArray<uint8>& Peaks = GetVisiblePeaks(Paint.Size.X);
	const bool bFine = &Peaks == &M_Cache.Peaks;
	const float Duration = static_cast<float>((bFine ? M_View.Frames : GetFrames()) / SampleRate);
	const double Middle = Paint.Size.Y * Half;
	const double Height = Paint.Size.Y * PeakHeightShare;
	const double Step = FMath::Max(StrokeStep, Paint.Size.X / MaxPeakColumns);
	TArray<FVector2D> Stroke;
	Stroke.Reserve(2 * MaxPeakColumns);
	for (double X = 0.0; X < Paint.Size.X; X += Step)
	{
		const double Frame = M_View.Frames * (X + Step * Half) / Paint.Size.X;
		const float At = static_cast<float>((Frame + (bFine ? 0.0 : M_View.Start)) / SampleRate);
		const double Peak = Height * WorldBuilderTimelineLook::WavePeak(Peaks, Duration, At, 1.f, false);
		Stroke.Add(FVector2D(X, Middle - Peak));
		Stroke.Add(FVector2D(X, Middle + Peak));
	}
	FSlateDrawElement::MakeLines(Paint.Elements, Paint.Layer + WaveLayer, Paint.Geometry.ToPaintGeometry(), Stroke,
		Paint.Effect, UWorldBuilderTimeline::GetTrackColor(M_Settings.Track), true);
}

void UWorldBuilderSoundTrim::PaintRange(const FPaint& Paint) const
{
	using namespace WorldBuilderSoundTrimPrivate;
	const double Start = M_View.ToX(M_DrawRange.Start, Paint.Size.X);
	const double End = M_View.ToX(M_DrawRange.End, Paint.Size.X);
	const double ShadeEnd = FMath::Clamp(End, 0.0, Paint.Size.X);
	Paint.Fill(FVector2D::ZeroVector, FVector2D(FMath::Clamp(Start, 0.0, Paint.Size.X), Paint.Size.Y), Shade, ShadeLayer);
	Paint.Fill(FVector2D(ShadeEnd, 0.0), FVector2D(Paint.Size.X - ShadeEnd, Paint.Size.Y), Shade, ShadeLayer);
	for (const double At : {Start, End})
	{
		if (At >= 0.0 && At <= Paint.Size.X)
		{
			const double LineX = FMath::Clamp(At, static_cast<double>(HandleWidth), Paint.Size.X - HandleWidth);
			Paint.Line(FVector2D(LineX, 0.0), FVector2D(LineX, Paint.Size.Y), Gold, HandleLayer, HandleWidth);
			Paint.Fill(FVector2D(At == Start ? LineX : LineX - GripSize, 0.0), FVector2D(GripSize, GripHeight), Gold, HandleLayer);
		}
	}
}

void UWorldBuilderSoundTrim::PaintFades(const FPaint& Paint) const
{
	using namespace WorldBuilderSoundTrimPrivate;
	const double FadeIn = FadeFrames(M_Settings.FadeIn, M_DrawRange.Num());
	const double FadeOut = FadeFrames(M_Settings.FadeOut, M_DrawRange.Num());
	const double Top = GripHeight;
	const double Middle = Paint.Size.Y * Half;
	const auto Guide = [this, &Paint, Top, Middle](const double Edge, const double Inner)
	{
		Paint.Line(FVector2D(M_View.ToX(Edge, Paint.Size.X), Middle), FVector2D(M_View.ToX(Inner, Paint.Size.X), Top), Gold, GuideLayer);
	};
	if (FadeIn > 0.0)
	{
		Guide(M_DrawRange.Start, M_DrawRange.Start + FadeIn);
	}
	if (FadeOut > 0.0)
	{
		Guide(M_DrawRange.End, M_DrawRange.End - FadeOut);
	}
}

int32 UWorldBuilderSoundTrim::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
                                         FSlateWindowElementList& Elements, const int32 Layer, const FWidgetStyle& Style,
                                         const bool bParentEnabled) const
{
	using namespace WorldBuilderSoundTrimPrivate;
	const int32 Base = Super::NativePaint(Args, Geometry, CullingRect, Elements, Layer, Style, bParentEnabled);
	const FPaint Paint{Geometry, Elements, Geometry.GetLocalSize(), Base + 1,
		bParentEnabled && GetIsEnabled() ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect};
	Paint.Fill(FVector2D::ZeroVector, Paint.Size, Background, 0);
	if (GetFrames() <= 0 || Paint.Size.X <= GripSize || Paint.Size.Y <= GripHeight)
	{
		return Paint.Layer;
	}
	PaintWave(Paint);
	PaintRange(Paint);
	PaintFades(Paint);
	if (M_Playhead.IsSet())
	{
		const double At = M_View.ToX(*M_Playhead, Paint.Size.X);
		if (At >= 0.0 && At <= Paint.Size.X)
		{
			Paint.Line(FVector2D(At, 0.0), FVector2D(At, Paint.Size.Y), FLinearColor::White, PlayLayer);
		}
	}
	return Paint.Layer + PlayLayer;
}

FReply UWorldBuilderSoundTrim::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	using namespace WorldBuilderSoundTrimPrivate;
	using namespace WorldBuilderSoundTrim;
	const FKey Button = Event.GetEffectingButton();
	if (GetFrames() <= 0 || (Button != EKeys::LeftMouseButton && Button != EKeys::RightMouseButton))
	{
		return FReply::Handled();
	}
	const double X = MouseX(Geometry, Event);
	const double Width = Geometry.GetLocalSize().X;
	const EHandle Handle = Button == EKeys::LeftMouseButton ? HitHandle(M_View, M_DrawRange, X, Width) : EHandle::None;
	const bool bAtEdge = X <= EdgeReach || X >= Width - EdgeReach;
	const bool bScroll = GetIsZoomed() && (Button == EKeys::RightMouseButton || (Handle == EHandle::None && bAtEdge));
	const int32 EdgeFrame = Handle == EHandle::Start ? M_DrawRange.Start : M_DrawRange.End;
	const double Offset = Handle == EHandle::None ? 0.0 : X - M_View.ToX(EdgeFrame, Width);
	M_Drag = {Button, Handle, X, Offset, X, bScroll, false};
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UWorldBuilderSoundTrim::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	using namespace WorldBuilderSoundTrimPrivate;
	using namespace WorldBuilderSoundTrim;
	const double X = MouseX(Geometry, Event);
	const double Width = Geometry.GetLocalSize().X;
	if (M_Drag.bScrolls)
	{
		M_Drag.bHasScrolled |= FMath::Abs(X - M_Drag.PressedX) >= PanThreshold;
		if (M_Drag.bHasScrolled)
		{
			M_View.Scroll(M_Drag.LastX - X, Width, GetFrames());
		}
	}
	FitHandle(X, Width);
	M_Drag.LastX = X;
	const bool bResize = M_Drag.Handle != EHandle::None || HitHandle(M_View, M_DrawRange, X, Width) != EHandle::None;
	SetCursor(bResize ? EMouseCursor::ResizeLeftRight : EMouseCursor::Default);
	return FReply::Handled();
}

void UWorldBuilderSoundTrim::FitHandle(const double X, const double Width)
{
	using namespace WorldBuilderSoundTrim;
	if (M_Drag.Handle != EHandle::None)
	{
		M_DrawRange = MoveHandle(M_DrawRange, M_Drag.Handle, M_View.ToFrame(X - M_Drag.GripOffset, Width, GetFrames()), GetFrames());
	}
}

void UWorldBuilderSoundTrim::NativeTick(const FGeometry& Geometry, const float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	using namespace WorldBuilderSoundTrimPrivate;
	if (not GetIsZoomed() || M_Drag.Handle == WorldBuilderSoundTrim::EHandle::None)
	{
		return;
	}
	const double Width = Geometry.GetLocalSize().X;
	const double X = M_Drag.LastX;
	const double Edge = X < EdgeReach ? X - EdgeReach : FMath::Max(0.0, X - (Width - EdgeReach));
	if (Edge != 0.0)
	{
		const double Speed = FMath::Clamp(Edge / EdgeReach, -1.0, 1.0) * Width * EdgeScrollWidthsPerSecond;
		M_View.Scroll(Speed * DeltaTime, Width, GetFrames());
		FitHandle(X, Width);
	}
}

void UWorldBuilderSoundTrim::EndDrag()
{
	const bool bChangedRange = M_Drag.Handle != WorldBuilderSoundTrim::EHandle::None && M_DrawRange != M_Settings.Range;
	M_Drag = {};
	if (bChangedRange && OnTrim)
	{
		OnTrim(M_DrawRange);
	}
}

FReply UWorldBuilderSoundTrim::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	using namespace WorldBuilderSoundTrimPrivate;
	if (M_Drag.Button != Event.GetEffectingButton())
	{
		return FReply::Handled();
	}
	const double X = MouseX(Geometry, Event);
	const double Width = Geometry.GetLocalSize().X;
	const bool bListen = M_Drag.Button == EKeys::LeftMouseButton && not M_Drag.bHasScrolled
		&& M_Drag.Handle == WorldBuilderSoundTrim::EHandle::None;
	FitHandle(X, Width);
	EndDrag();
	if (bListen && OnListen)
	{
		OnListen(M_View.ToFrame(X, Width, GetFrames()));
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void UWorldBuilderSoundTrim::NativeOnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	Super::NativeOnMouseCaptureLost(Event);
	EndDrag();
}

FReply UWorldBuilderSoundTrim::NativeOnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&)
{
	M_View = {0.0, static_cast<double>(GetFrames())};
	EndDrag();
	return FReply::Handled().ReleaseMouseCapture();
}

FReply UWorldBuilderSoundTrim::NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	M_View.Zoom(Event.GetWheelDelta(), WorldBuilderSoundTrimPrivate::MouseX(Geometry, Event), Geometry.GetLocalSize().X, GetFrames());
	return FReply::Handled();
}
