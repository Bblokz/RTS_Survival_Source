// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundImport.h"

#include "WorldBuilderSoundTrim.generated.h"

/** Geometry of the trim wave, in source frames and local widget units. */
namespace WorldBuilderSoundTrim
{
	enum class EHandle : uint8
	{
		None,
		Start,
		End
	};

	/** Keeps the mouse tied to the same part of the recording while zooming. */
	struct FView
	{
		double Start = 0.0;
		double Frames = 0.0;

		double ToX(double Frame, double Width) const;
		int32 ToFrame(double X, double Width, int32 TotalFrames) const;
		void Zoom(double Steps, double X, double Width, int32 TotalFrames);
		void Scroll(double Units, double Width, int32 TotalFrames);
		bool operator==(const FView& Other) const = default;
	};

	/** @return The nearest visible range handle, if it is close enough to grab. */
	EHandle HitHandle(const FView& View, const FWorldBuilderSampleRange& Range, double X, double Width);
	/** @return A range with only the dragged end moved, within the recording and the minimum length. */
	FWorldBuilderSampleRange MoveHandle(FWorldBuilderSampleRange Range, EHandle Handle, int32 Frame, int32 TotalFrames);
	/**
	 * @brief Keeps a zoomed wave legible without scanning the whole recording on a mouse move.
	 * @param Samples The recording with interleaved channels.
	 * @param View The source frames on screen.
	 * @param Count The number of columns to draw.
	 * @param Blocks Optional cached peak magnitudes, for complete blocks and a common scale across zooms.
	 * @param BlockSize Number of source frames per cached peak.
	 * @return The peaks in the visible frames, or an empty list if there is no visible recording.
	 */
	TArray<uint8> MakeVisiblePeaks(const FWorldBuilderSamples& Samples, const FView& View, int32 Count,
	                             TConstArrayView<uint16> Blocks = {}, int32 BlockSize = 0);
}

/** @brief Shows the selected source range while the player trims or listens to a recording. */
UCLASS()
class UWorldBuilderSoundTrim : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Opens the whole wave whenever a different recording is loaded.
	 * @param Samples The recording to show.
	 * @param Peaks The overview of the whole recording.
	 * @param PeakBlocks Cached peaks for visible columns that span many samples.
	 * @param PeakBlockSize The source frames per cached peak.
	 */
	void SetSource(const TSharedPtr<const FWorldBuilderSamples, ESPMode::ThreadSafe>& Samples, const TArray<uint8>& Peaks,
	               const TArray<uint16>& PeakBlocks = {}, int32 PeakBlockSize = 0);
	void SetSettings(const FWorldBuilderImportSettings& Settings);
	void SetPlayhead(TOptional<int32> Frame);

	TFunction<void(FWorldBuilderSampleRange)> OnTrim;
	TFunction<void(int32)> OnListen;

protected:
	virtual void NativeOnInitialized() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	                          FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& Event) override;

private:
	struct FPaint;
	struct FDrag
	{
		FKey Button;
		WorldBuilderSoundTrim::EHandle Handle = WorldBuilderSoundTrim::EHandle::None;
		double LastX = 0.0;
		double GripOffset = 0.0;
		double PressedX = 0.0;
		bool bScrolls = false;
		bool bHasScrolled = false;
	};
	struct FPeakCache
	{
		WorldBuilderSoundTrim::FView View;
		int32 Count = 0;
		TArray<uint8> Peaks;
	};

	int32 GetFrames() const;
	bool GetIsZoomed() const;
	void FitHandle(double X, double Width);
	void EndDrag();
	void PaintWave(const FPaint& Paint) const;
	void PaintRange(const FPaint& Paint) const;
	void PaintFades(const FPaint& Paint) const;
	const TArray<uint8>& GetVisiblePeaks(double Width) const;

	TSharedPtr<const FWorldBuilderSamples, ESPMode::ThreadSafe> M_Samples;
	TArray<uint8> M_Overview;
	TArray<uint16> M_PeakBlocks;
	int32 M_PeakBlockSize = 0;
	FWorldBuilderImportSettings M_Settings;
	FWorldBuilderSampleRange M_DrawRange;
	TOptional<int32> M_Playhead;
	WorldBuilderSoundTrim::FView M_View;
	FDrag M_Drag;
	mutable FPeakCache M_Cache;
};
