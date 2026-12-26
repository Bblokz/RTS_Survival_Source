// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSamples.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"

namespace WorldBuilderSoundCodecTestsPrivate
{
	using namespace WorldBuilderOwnSoundLimits;
	using ETrack = EWorldBuilderFilmTrack;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 MonoChannels = 1;
	constexpr int32 StereoChannels = 2;
	constexpr int32 ShortFrames = static_cast<int32>(MinSeconds * SampleRate);
	constexpr int32 OddLengthFrames = SampleRate / 2 + 137;
	constexpr int32 ProbeFrames = 257;
	constexpr int32 DamagedPacket = 6;
	constexpr int32 LastShortProbe = ShortFrames - ProbeFrames;
	constexpr int32 MaxSeekSampleError = 2048;
	constexpr double MinCorrelation = 0.96;
	constexpr double MinSeekCorrelation = 0.995;
	constexpr double MaxSizeError = 0.4;
	constexpr double RadiansPerHertz = 2.0 * UE_DOUBLE_PI / SampleRate;
	constexpr double LeftHz = 440.0;
	constexpr double RightHz = 613.0;
	constexpr double ModulationHz = 4.0;
	constexpr double SignalPeak = 14000.0;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	FWorldBuilderSamples MakeSignal(const int32 Frames, const int32 Channels = StereoChannels)
	{
		FWorldBuilderSamples Sound;
		Sound.Channels = Channels;
		Sound.Samples.SetNumUninitialized(Frames * Channels);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			const double Phase = Frame * RadiansPerHertz;
			const double Level = SignalPeak * (0.75 + 0.25 * FMath::Cos(Phase * ModulationHz));
			Sound.Samples[Frame * Channels] = static_cast<int16>(Level * FMath::Sin(Phase * LeftHz));
			if (Channels == StereoChannels)
			{
				Sound.Samples[Frame * Channels + 1] = static_cast<int16>(Level * FMath::Sin(Phase * RightHz));
			}
		}
		return Sound;
	}

	double Correlate(const int16* const First, const int16* const Second, const int32 Count)
	{
		double FirstPower = 0.0;
		double SecondPower = 0.0;
		double Dot = 0.0;
		for (int32 Sample = 0; Sample < Count; ++Sample)
		{
			const double Before = First[Sample];
			const double After = Second[Sample];
			FirstPower += Before * Before;
			SecondPower += After * After;
			Dot += Before * After;
		}
		return FirstPower > 0.0 && SecondPower > 0.0 ? Dot / FMath::Sqrt(FirstPower * SecondPower) : 0.0;
	}

	int32 GetMaxDifference(const int16* const First, const int16* const Second, const int32 Count)
	{
		int32 Difference = 0;
		for (int32 Sample = 0; Sample < Count; ++Sample)
		{
			Difference = FMath::Max(Difference, FMath::Abs(static_cast<int32>(First[Sample]) - Second[Sample]));
		}
		return Difference;
	}

	void DamagePacket(uint8* const Packet, const int32 Size, const bool bWrongDuration)
	{
		if (bWrongDuration)
		{
			constexpr uint8 ShortPacketToc = 0x80; // A single 2.5 ms frame.
			Packet[0] = ShortPacketToc;
			return;
		}
		constexpr uint8 PaddedPacketToc = 0xFB; // 20 ms frames, with a following control byte.
		constexpr uint8 OnePaddedFrame = 0x41;
		constexpr uint8 MorePadding = 0xFF;
		// The duration is still valid, so the decoder has to reject the packet itself.
		FMemory::Memset(Packet, MorePadding, Size);
		Packet[0] = PaddedPacketToc;
		Packet[1] = OnePaddedFrame;
	}

	void TestDamagedPacket(FAutomationTestBase& Test, const bool bWrongDuration)
	{
		const FWorldBuilderSoundDataPtr Original = WorldBuilderSoundCodec::Pack(MakeSignal(OddLengthFrames, MonoChannels), ETrack::Music);
		if (not Test.TestTrue(TEXT("The recording packs"), Original.IsValid()))
		{
			return;
		}
		const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Damaged = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>(*Original);
		int32 Byte = 0;
		for (int32 Packet = 0; Packet < DamagedPacket; ++Packet)
		{
			Byte += Damaged->PacketSizes[Packet];
		}
		const int32 Size = Damaged->PacketSizes[DamagedPacket];
		if (not Test.TestTrue(TEXT("There is room to damage the packet framing"), Size >= 2))
		{
			return;
		}
		DamagePacket(Damaged->Packets.GetData() + Byte, Size, bWrongDuration);

		FWorldBuilderSoundDecoder Decoder{FWorldBuilderSoundDataPtr(Damaged)};
		TArray<int16> Heard;
		Heard.SetNumZeroed(Damaged->SampleCount);
		Test.TestEqual(TEXT("One bad packet does not shorten the clip"), Decoder.Read(Heard.GetData(), Heard.Num()), Heard.Num());
		const int32 Start = DamagedPacket * PacketSamples - Damaged->LeadIn;
		const int32 End = Start + PacketSamples;
		const TArrayView<const int16> Gap(Heard.GetData() + Start, PacketSamples);
		Test.TestFalse(TEXT("The whole bad packet is silent"), Gap.ContainsByPredicate([](const int16 Sample)
		{
			return Sample != 0;
		}));
		const TArrayView<const int16> Later(Heard.GetData() + End, ProbeFrames);
		Test.TestTrue(TEXT("The next packet still plays"), Later.ContainsByPredicate([](const int16 Sample)
		{
			return Sample != 0;
		}));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecRoundTripTest, "RTS.WorldBuilder.SoundCodec.RoundTrip",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecRoundTripTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundCodecTestsPrivate;
	const FWorldBuilderSamples Input = MakeSignal(OddLengthFrames);
	const FWorldBuilderSoundDataPtr Packed = WorldBuilderSoundCodec::Pack(Input, ETrack::Music);
	if (not TestTrue(TEXT("A stereo sound packs"), Packed.IsValid()))
	{
		return false;
	}
	FWorldBuilderSoundDecoder Decoder(Packed);
	if (not TestEqual(TEXT("Different left and right channels stay stereo"), Decoder.GetChannels(), StereoChannels))
	{
		return false;
	}
	TArray<int16> Heard;
	Heard.SetNumZeroed((OddLengthFrames + ProbeFrames) * StereoChannels);
	const int32 First = Decoder.Read(Heard.GetData(), ProbeFrames);
	const int32 Rest = Decoder.Read(Heard.GetData() + First * StereoChannels, OddLengthFrames);
	TestEqual(TEXT("A short read can stop halfway through a packet"), First, ProbeFrames);
	TestEqual(TEXT("The original length has no lead-in or padding"), First + Rest, OddLengthFrames);
	TestEqual(TEXT("The decoder is over after the last sample"), Decoder.Read(Heard.GetData(), ProbeFrames), 0);
	TestTrue(TEXT("The stereo recording still sounds like the original"),
		Correlate(Input.Samples.GetData(), Heard.GetData(), Input.Samples.Num()) >= MinCorrelation);
	TestEqual(TEXT("The packed sound has a waveform"), Packed->Peaks.Num(), WorldBuilderOwnSoundLimits::PeakCount);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecShortTest, "RTS.WorldBuilder.SoundCodec.MinimumLength",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecShortTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundCodecTestsPrivate;
	const FWorldBuilderSamples Input = MakeSignal(ShortFrames, MonoChannels);
	const FWorldBuilderSoundDataPtr Packed = WorldBuilderSoundCodec::Pack(Input, ETrack::Voice);
	if (not TestTrue(TEXT("A tenth of a second packs"), Packed.IsValid()))
	{
		return false;
	}
	FWorldBuilderSoundDecoder Decoder(Packed);
	TArray<int16> Heard;
	Heard.SetNumZeroed(ShortFrames);
	TestEqual(TEXT("The whole tenth of a second plays"), Decoder.Read(Heard.GetData(), Heard.Num()), ShortFrames);
	TestTrue(TEXT("The last samples come out even when the sound ends on a packet boundary"),
		Correlate(Input.Samples.GetData() + LastShortProbe, Heard.GetData() + LastShortProbe, ProbeFrames) >= MinCorrelation);
	TestEqual(TEXT("The short clip does not play past its end"), Decoder.Read(Heard.GetData(), ProbeFrames), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecChannelsTest, "RTS.WorldBuilder.SoundCodec.DuplicateChannels",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecChannelsTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundCodecTestsPrivate;
	FWorldBuilderSamples Input = MakeSignal(ShortFrames);
	for (int32 Frame = 0; Frame < ShortFrames; ++Frame)
	{
		const int32 Left = Frame * StereoChannels;
		Input.Samples[Left + 1] = Input.Samples[Left] + 1;
	}
	const FWorldBuilderSoundDataPtr Packed = WorldBuilderSoundCodec::Pack(Input, ETrack::Music);
	if (not TestTrue(TEXT("Music with duplicate channels packs"), Packed.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("Almost identical channels take one channel in the map"), Packed->Channels, MonoChannels);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecVoiceTest, "RTS.WorldBuilder.SoundCodec.VoiceIsMono",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecVoiceTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundCodecTestsPrivate;
	const FWorldBuilderSoundDataPtr Packed = WorldBuilderSoundCodec::Pack(MakeSignal(ShortFrames), ETrack::Voice);
	if (not TestTrue(TEXT("A stereo voice packs"), Packed.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("The voice plays in mono"), Packed->Channels, MonoChannels);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecSeekTest, "RTS.WorldBuilder.SoundCodec.SeekMatchesPlayback",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecSeekTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundCodecTestsPrivate;
	const FWorldBuilderSoundDataPtr Packed = WorldBuilderSoundCodec::Pack(MakeSignal(OddLengthFrames), ETrack::Music);
	if (not TestTrue(TEXT("The recording packs"), Packed.IsValid()))
	{
		return false;
	}
	FWorldBuilderSoundDecoder Decoder(Packed);
	TArray<int16> Whole;
	Whole.SetNumZeroed(OddLengthFrames * StereoChannels);
	TestEqual(TEXT("The reference plays through"), Decoder.Read(Whole.GetData(), OddLengthFrames), OddLengthFrames);
	const int32 FirstPacketEdge = WorldBuilderOwnSoundLimits::PacketSamples - Packed->LeadIn;
	const int32 Offsets[] = {FirstPacketEdge - 1, FirstPacketEdge, OddLengthFrames / 3, OddLengthFrames - 1, 0, OddLengthFrames / 2};
	int16 Heard[ProbeFrames * StereoChannels] = {};
	for (const int32 Offset : Offsets)
	{
		Decoder.SeekTo(Offset);
		const int32 Frames = FMath::Min(ProbeFrames, OddLengthFrames - Offset);
		const int32 Read = Decoder.Read(Heard, ProbeFrames);
		TestEqual(FString::Printf(TEXT("Frames available after seeking to %d"), Offset), Read, Frames);
		const int16* const Expected = Whole.GetData() + Offset * StereoChannels;
		const int32 Samples = Frames * StereoChannels;
		const int32 Error = GetMaxDifference(Expected, Heard, Samples);
		TestTrue(FString::Printf(TEXT("Seeking to %d gives the same samples within a small difference (%d)"), Offset, Error),
			Error <= MaxSeekSampleError);
		if (Frames == ProbeFrames)
		{
			TestTrue(FString::Printf(TEXT("Seeking to %d does not shift the waveform"), Offset),
				Correlate(Expected, Heard, Samples) >= MinSeekCorrelation);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecSeekLimitsTest, "RTS.WorldBuilder.SoundCodec.SeekClampsFrameIndex",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecSeekLimitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundCodecTestsPrivate;
	const FWorldBuilderSoundDataPtr Packed = WorldBuilderSoundCodec::Pack(MakeSignal(ShortFrames, MonoChannels), ETrack::Music);
	if (not TestTrue(TEXT("The recording packs"), Packed.IsValid()))
	{
		return false;
	}
	FWorldBuilderSoundDecoder Decoder(Packed);
	int16 First[ProbeFrames] = {};
	int16 Again[ProbeFrames] = {};
	TestEqual(TEXT("Playback begins at the start of the clip"), Decoder.Read(First, ProbeFrames), ProbeFrames);
	Decoder.SeekTo(MAX_int32);
	TestEqual(TEXT("A jump behind the clip ends playback"), Decoder.Read(Again, ProbeFrames), 0);
	Decoder.SeekTo(MIN_int32);
	TestEqual(TEXT("A jump before the clip restarts playback"), Decoder.Read(Again, ProbeFrames), ProbeFrames);
	TestEqual(TEXT("The restarted clip begins with the same samples"), GetMaxDifference(First, Again, ProbeFrames), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecBrokenPacketTest, "RTS.WorldBuilder.SoundCodec.RefusedPacketIsSilent",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecBrokenPacketTest::RunTest(const FString&)
{
	WorldBuilderSoundCodecTestsPrivate::TestDamagedPacket(*this, false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecWrongDurationTest, "RTS.WorldBuilder.SoundCodec.WrongPacketDurationIsSilent",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecWrongDurationTest::RunTest(const FString&)
{
	WorldBuilderSoundCodecTestsPrivate::TestDamagedPacket(*this, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecInvalidDataTest, "RTS.WorldBuilder.SoundCodec.InvalidDataEndsPlayback",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecInvalidDataTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundCodecTestsPrivate;
	const FWorldBuilderSoundDataPtr Original = WorldBuilderSoundCodec::Pack(MakeSignal(ShortFrames, MonoChannels), ETrack::Voice);
	if (not TestTrue(TEXT("The recording packs before it is truncated"), Original.IsValid()))
	{
		return false;
	}
	const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Truncated = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>(*Original);
	Truncated->Packets.Pop(EAllowShrinking::No);
	FWorldBuilderSoundDecoder Broken{FWorldBuilderSoundDataPtr(Truncated)};
	FWorldBuilderSoundDecoder Missing{FWorldBuilderSoundDataPtr()};
	int16 Heard[ProbeFrames] = {};
	Broken.SeekTo(0);
	TestEqual(TEXT("A truncated sound is already over"), Broken.Read(Heard, ProbeFrames), 0);
	TestEqual(TEXT("A missing sound is already over"), Missing.Read(Heard, ProbeFrames), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecSizeTest, "RTS.WorldBuilder.SoundCodec.SizeEstimate",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecSizeTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundCodecTestsPrivate;
	using namespace WorldBuilderSoundCodec;
	constexpr int32 Frames = WorldBuilderOwnSoundLimits::SampleRate * 2;
	const FWorldBuilderSamples Mono = MakeSignal(Frames, MonoChannels);
	const FWorldBuilderSamples Stereo = MakeSignal(Frames, StereoChannels);
	const auto Check = [this](const FWorldBuilderSamples& Signal, const ETrack Track)
	{
		const FWorldBuilderSoundDataPtr Packed = Pack(Signal, Track);
		if (not TestTrue(TEXT("The size sample packs"), Packed.IsValid()))
		{
			return;
		}
		const int64 Guessed = GuessBytes(Signal.GetSeconds(), Signal.Channels, Track);
		const int64 Actual = Packed->GetBytes();
		TestTrue(FString::Printf(TEXT("Estimated map space is close to actual use (%lld vs %lld bytes)"), Guessed, Actual),
			FMath::Abs(Actual - Guessed) <= Actual * MaxSizeError);
	};
	Check(Stereo, ETrack::Voice);
	Check(Mono, ETrack::Music);
	Check(Stereo, ETrack::Music);
	Check(Mono, ETrack::Sound);
	Check(Stereo, ETrack::Sound);
	FWorldBuilderSamples Duplicate = Stereo;
	for (int32 Frame = 0; Frame < Frames; ++Frame)
	{
		const int32 Left = Frame * StereoChannels;
		Duplicate.Samples[Left + 1] = Duplicate.Samples[Left];
	}
	Check(Duplicate, ETrack::Music);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundCodecInputLimitsTest, "RTS.WorldBuilder.SoundCodec.RefusesInvalidInput",
	WorldBuilderSoundCodecTestsPrivate::Flags)

bool FWorldBuilderSoundCodecInputLimitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundCodecTestsPrivate;
	using namespace WorldBuilderSoundCodec;
	TestFalse(TEXT("An empty file cannot pack"), Pack({}, ETrack::Voice).IsValid());
	TestFalse(TEXT("A file shorter than a tenth of a second cannot pack"), Pack(MakeSignal(ShortFrames - 1), ETrack::Voice).IsValid());
	FWorldBuilderSamples Partial = MakeSignal(ShortFrames);
	Partial.Samples.Add(0);
	TestFalse(TEXT("An incomplete stereo frame cannot pack"), Pack(Partial, ETrack::Voice).IsValid());
	Partial.Channels = MAX_int32;
	TestFalse(TEXT("An invalid channel count cannot pack"), Pack(Partial, ETrack::Voice).IsValid());
	TestEqual(TEXT("NaN cannot give a size"), GuessBytes(NaN, MonoChannels, ETrack::Voice), static_cast<int64>(0));
	TestEqual(TEXT("Infinity cannot give a size"), GuessBytes(Infinity, MonoChannels, ETrack::Voice), static_cast<int64>(0));
	TestEqual(TEXT("A sound past the limit cannot give a size"),
		GuessBytes(WorldBuilderOwnSoundLimits::MaxSeconds + 1.f, MonoChannels, ETrack::Voice), static_cast<int64>(0));
	return true;
}

#endif
