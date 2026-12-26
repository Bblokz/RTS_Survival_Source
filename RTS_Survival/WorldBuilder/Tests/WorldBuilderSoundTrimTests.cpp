// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSampleWave.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderSoundTrim.h"

namespace WorldBuilderSoundTrimTestsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double Width = 700.0;
	constexpr double Mouse = Width * 0.4;
	constexpr int32 TotalFrames = SampleRate * 12;
	constexpr int32 MinFrames = static_cast<int32>(MinSeconds * SampleRate);
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	constexpr double Infinity = std::numeric_limits<double>::infinity();
	constexpr int16 Peak = 10000;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundTrimZoomTest, "RTS.WorldBuilder.SoundTrim.KeepsMouseOverTheSameSound",
	WorldBuilderSoundTrimTestsPrivate::Flags)

bool FWorldBuilderSoundTrimZoomTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundTrimTestsPrivate;
	using namespace WorldBuilderSoundTrim;
	FView View{0.0, TotalFrames};
	const int32 UnderMouse = View.ToFrame(Mouse, Width, TotalFrames);
	View.Zoom(4.0, Mouse, Width, TotalFrames);
	TestTrue(TEXT("The wave zooms in under the pointer"), View.Frames < TotalFrames && View.ToFrame(Mouse, Width, TotalFrames) == UnderMouse);
	View.Zoom(100.0, Mouse, Width, TotalFrames);
	TestTrue(TEXT("Zoom still shows about two seconds"), FMath::IsNearlyEqual(View.Frames / SampleRate, 2.0));
	View.Scroll(-Width * TotalFrames, Width, TotalFrames);
	TestEqual(TEXT("Panning stops at the beginning"), View.ToFrame(0.0, Width, TotalFrames), 0);
	View.Scroll(Width * TotalFrames, Width, TotalFrames);
	TestEqual(TEXT("Panning stops at the end"), View.ToFrame(Width, Width, TotalFrames), TotalFrames);
	const FView Before = View;
	View.Zoom(NaN, Mouse, Width, TotalFrames);
	View.Scroll(Infinity, Width, TotalFrames);
	TestTrue(TEXT("Invalid input leaves the wave where it is"), View == Before);
	TestEqual(TEXT("An empty wave has no position to seek"), FView().ToFrame(NaN, 0.0, 0), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundTrimHandleTest, "RTS.WorldBuilder.SoundTrim.HandlesStayInRecording",
	WorldBuilderSoundTrimTestsPrivate::Flags)

bool FWorldBuilderSoundTrimHandleTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundTrimTestsPrivate;
	using namespace WorldBuilderSoundTrim;
	const FWorldBuilderSampleRange Range{SampleRate, SampleRate * 3};
	const FView Whole{0.0, TotalFrames};
	const FView Scrolled{SampleRate * 2.0, SampleRate * 2.0};
	TestTrue(TEXT("The visible beginning can be grabbed"), HitHandle(Whole, Range, Whole.ToX(Range.Start, Width), Width) == EHandle::Start);
	TestTrue(TEXT("A hidden handle is not at the left edge"), HitHandle(Scrolled, Range, 0.0, Width) == EHandle::None);
	TestEqual(TEXT("The start cannot go past the minimum separation"),
		MoveHandle(Range, EHandle::Start, MAX_int32, TotalFrames).Start, Range.End - MinFrames);
	TestEqual(TEXT("The end cannot go past the minimum separation"),
		MoveHandle(Range, EHandle::End, MIN_int32, TotalFrames).End, Range.Start + MinFrames);
	TestEqual(TEXT("Dragging beyond the recording stops at its end"),
		MoveHandle(Range, EHandle::End, MAX_int32, TotalFrames).End, TotalFrames);
	TestEqual(TEXT("An empty recording stays empty"), MoveHandle(Range, EHandle::Start, MAX_int32, 0).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundTrimPeaksTest, "RTS.WorldBuilder.SoundTrim.ZoomShowsPeaksInTheVisibleAudio",
	WorldBuilderSoundTrimTestsPrivate::Flags)

bool FWorldBuilderSoundTrimPeaksTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundTrimTestsPrivate;
	using namespace WorldBuilderSoundTrim;
	constexpr int32 Columns = 3;
	constexpr int32 Frames = 12;
	constexpr int32 BlockFrames = 2;
	FWorldBuilderSamples Samples;
	Samples.Channels = MaxChannels;
	Samples.Samples.Init(0, Frames * MaxChannels);
	Samples.Samples[1] = MAX_int16;
	Samples.Samples[17] = -Peak;
	const TArray<uint8> Peaks = MakeVisiblePeaks(Samples, {6.0, 6.0}, Columns);
	const TArray<uint8> Expected{0, MAX_uint8, 0};
	TestTrue(TEXT("The zoomed wave shows the transient in the right ear, outside peaks stay offscreen"), Peaks == Expected);
	const TArray<uint16> Blocks{MAX_int16, 0, 0, 0, Peak, 0};
	const TArray<uint8> Scaled = MakeVisiblePeaks(Samples, {6.0, 6.0}, Columns, Blocks, BlockFrames);
	TestTrue(TEXT("Zooming keeps the quiet transient smaller than the louder part outside the view"),
		Scaled.Num() == Columns && Scaled[0] == 0 && Scaled[1] > 0 && Scaled[1] < MAX_uint8 && Scaled[2] == 0);
	TestTrue(TEXT("No waveform is drawn for empty samples"), MakeVisiblePeaks({}, {0.0, 6.0}, Columns).IsEmpty());
	TestTrue(TEXT("A damaged channel count cannot be read"), MakeVisiblePeaks({Samples.Samples, MAX_int32}, {0.0, 6.0}, Columns).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSampleWaveRangeTest, "RTS.WorldBuilder.SoundTrim.PreviewOnlyPlaysTheChosenFrames",
	WorldBuilderSoundTrimTestsPrivate::Flags)

bool FWorldBuilderSampleWaveRangeTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundTrimTestsPrivate;
	constexpr int32 Start = 1;
	constexpr int32 End = 4;
	constexpr int32 From = 2;
	constexpr int32 NumSamples = 8;
	constexpr float Gain = 2.f;
	const TSharedRef<FWorldBuilderSamples, ESPMode::ThreadSafe> Samples = MakeShared<FWorldBuilderSamples, ESPMode::ThreadSafe>();
	Samples->Channels = MaxChannels;
	Samples->Samples = {0, 0, Peak, -Peak, Peak, -Peak, Peak, -Peak, Peak, -Peak};
	FWorldBuilderImportSettings Settings;
	Settings.Range = {Start, End};
	Settings.FadeOut = static_cast<float>(End - From) / SampleRate;
	UWorldBuilderSampleWave* const Wave = UWorldBuilderSampleWave::Make(GetTransientPackage(), Samples, Settings, Gain, From, false);
	if (not TestNotNull(TEXT("The trim can be previewed from within the chosen part"), Wave))
	{
		return false;
	}
	TArray<uint8> Output;
	const int32 Written = Wave->OnGeneratePCMAudio(Output, NumSamples);
	TestEqual(TEXT("The preview fills one stereo mixer buffer"), Written, NumSamples);
	const int16 Expected[NumSamples] = {Peak * 2, -Peak * 2, 0, 0, 0, 0, 0, 0};
	TestTrue(TEXT("Listening starts at the seek, fades to silence, and stops before the next sample"),
		Output.Num() == static_cast<int32>(sizeof(Expected)) && FMemory::Memcmp(Output.GetData(), Expected, sizeof(Expected)) == 0);
	TestNull(TEXT("Seeking to the end does not create a preview"),
		UWorldBuilderSampleWave::Make(GetTransientPackage(), Samples, Settings, Gain, End, false));
	return true;
}

#endif
