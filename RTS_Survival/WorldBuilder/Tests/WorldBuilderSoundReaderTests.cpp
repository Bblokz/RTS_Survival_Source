// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundReader.h"

namespace WorldBuilderSoundReaderTestsPrivate
{
	using namespace WorldBuilderSoundReader;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 TargetRate = WorldBuilderOwnSoundLimits::SampleRate;
	constexpr int32 LowestRate = 4000;
	constexpr int32 HighestRate = 192000;
	constexpr int32 Mono = 1;
	constexpr int32 Stereo = 2;
	constexpr int32 Surround = 6;
	constexpr int32 MaxChannels = 8;
	constexpr int32 ByteBits = 8;
	constexpr int32 WaveSizeOffset = 4;
	constexpr int32 RiffOverhead = 8;
	constexpr int32 Pcm8Bits = 8;
	constexpr int32 Pcm16Bits = 16;
	constexpr int32 Pcm24Bits = 24;
	constexpr int32 Pcm32Bits = 32;
	constexpr int32 Float64Bits = 64;
	constexpr uint16 Pcm = 1;
	constexpr uint16 Float = 3;
	constexpr uint16 Extensible = 0xfffe;
	constexpr uint16 ExtensibleExtraBytes = 22;
	constexpr uint32 Mask51 = 0x3f;
	constexpr uint32 InvalidMask = 0x01;
	constexpr int32 InputToneRate = 44100;
	constexpr int32 AliasTestRate = 96000;
	constexpr int32 AliasToneHz = 36000;
	constexpr int32 ToneHz = 440;
	constexpr int32 ToneLength = 1;
	constexpr float Peak = 0.5f;
	constexpr int16 HalfScale = 16384;
	constexpr int16 CenterHalfScale = 11585;
	constexpr int16 MaxResidual = 256;
	constexpr double Pcm16FullScale = 32768.0;
	constexpr double ToneStartSeconds = 0.2;
	constexpr double ToneEndSeconds = 0.8;
	constexpr double PitchToleranceHz = 4.0;
	constexpr double LengthTolerance = 0.1;
	constexpr double LevelTolerance = 0.01;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	void AddLittleEndian(TArray<uint8>& Data, const uint64 Value, const int32 Bytes)
	{
		for (int32 Byte = 0; Byte < Bytes; ++Byte)
		{
			Data.Add(static_cast<uint8>(Value >> (Byte * ByteBits)));
		}
	}

	void SetU32(TArray<uint8>& Data, const int32 Offset, const uint32 Value)
	{
		for (int32 Byte = 0; Byte < static_cast<int32>(sizeof(Value)); ++Byte)
		{
			Data[Offset + Byte] = static_cast<uint8>(Value >> (Byte * ByteBits));
		}
	}

	void AddFourCc(TArray<uint8>& Data, const ANSICHAR (&Id)[5])
	{
		Data.Append(reinterpret_cast<const uint8*>(Id), sizeof(Id) - 1);
	}

	void AddChunk(TArray<uint8>& File, const ANSICHAR (&Id)[5], const TArray<uint8>& Data)
	{
		AddFourCc(File, Id);
		AddLittleEndian(File, Data.Num(), sizeof(uint32));
		File.Append(Data);
		if (Data.Num() % 2 != 0)
		{
			File.Add(0);
		}
	}

	TArray<uint8> MakeFormat(const uint16 Tag, const uint16 Bits, const uint16 Channels, const uint32 Rate, const uint32 Mask = 0)
	{
		TArray<uint8> Format;
		const uint16 FrameBytes = Channels * (Bits / ByteBits);
		AddLittleEndian(Format, Mask == 0 ? Tag : Extensible, sizeof(uint16));
		AddLittleEndian(Format, Channels, sizeof(uint16));
		AddLittleEndian(Format, Rate, sizeof(uint32));
		AddLittleEndian(Format, Rate * FrameBytes, sizeof(uint32));
		AddLittleEndian(Format, FrameBytes, sizeof(uint16));
		AddLittleEndian(Format, Bits, sizeof(uint16));
		if (Mask != 0)
		{
			constexpr uint8 SubtypeTail[] = {0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
			AddLittleEndian(Format, ExtensibleExtraBytes, sizeof(uint16));
			AddLittleEndian(Format, Bits, sizeof(uint16));
			AddLittleEndian(Format, Mask, sizeof(uint32));
			AddLittleEndian(Format, Tag, sizeof(uint32));
			Format.Append(SubtypeTail, UE_ARRAY_COUNT(SubtypeTail));
		}
		return Format;
	}

	TArray<uint8> MakeWave(const TArray<uint8>& Format, const TArray<uint8>& Data)
	{
		TArray<uint8> File;
		File.Reserve(Format.Num() + Data.Num() + 2 * RiffOverhead + 2 * sizeof(uint32));
		AddFourCc(File, "RIFF");
		AddLittleEndian(File, 0, sizeof(uint32));
		AddFourCc(File, "WAVE");
		AddChunk(File, "JUNK", {0});
		AddChunk(File, "data", Data);
		AddChunk(File, "fmt ", Format);
		SetU32(File, WaveSizeOffset, File.Num() - RiffOverhead);
		return File;
	}

	TArray<uint8> HalfLevelFrames(const uint16 Tag, const uint16 Bits)
	{
		constexpr uint64 FloatPositive = 0x3f000000u;
		constexpr uint64 FloatNegative = 0xbf000000u;
		constexpr uint64 DoublePositive = 0x3fe0000000000000ull;
		constexpr uint64 DoubleNegative = 0xbfe0000000000000ull;
		const int32 Bytes = Bits / ByteBits;
		TArray<uint8> Data;
		if (Tag == Float)
		{
			AddLittleEndian(Data, Bits == Float64Bits ? DoublePositive : FloatPositive, Bytes);
			AddLittleEndian(Data, Bits == Float64Bits ? DoubleNegative : FloatNegative, Bytes);
			AddLittleEndian(Data, 0, Bytes);
			return Data;
		}
		const uint64 QuarterRange = uint64{1} << (Bits - 2);
		const uint64 Midpoint = Bits == Pcm8Bits ? QuarterRange * 2 : 0;
		AddLittleEndian(Data, Midpoint + QuarterRange, Bytes);
		AddLittleEndian(Data, Midpoint - QuarterRange, Bytes);
		AddLittleEndian(Data, Midpoint, Bytes);
		return Data;
	}

	void CheckHalfLevels(FAutomationTestBase& Test, const uint16 Tag, const uint16 Bits)
	{
		const TArray<uint8> Wave = MakeWave(MakeFormat(Tag, Bits, Mono, TargetRate), HalfLevelFrames(Tag, Bits));
		FResult ReadResult;
		if (Test.TestTrue(FString::Printf(TEXT("Reads %d-bit %s"), Bits, Tag == Pcm ? TEXT("PCM") : TEXT("float")), ReadWav(Wave, ReadResult)))
		{
			const TArray<int16> Expected = {HalfScale, -HalfScale, 0};
			Test.TestTrue(TEXT("The samples keep their sign and level"), ReadResult.Samples.Samples == Expected);
			Test.TestEqual(TEXT("One channel stays mono"), ReadResult.Samples.Channels, Mono);
			Test.TestFalse(TEXT("The whole short file is read"), ReadResult.bIsCutOff);
		}
	}

	TArray<float> MakeTone(const int32 Rate, const int32 Frequency)
	{
		TArray<float> Input;
		Input.SetNumUninitialized(Rate * ToneLength);
		for (int32 Frame = 0; Frame < Input.Num(); ++Frame)
		{
			Input[Frame] = Peak * FMath::Sin(2.f * UE_PI * Frequency * Frame / Rate);
		}
		return Input;
	}

	double MeasurePitch(const FWorldBuilderSamples& Sound)
	{
		const int32 First = static_cast<int32>(ToneStartSeconds * TargetRate);
		const int32 Last = FMath::Min(static_cast<int32>(ToneEndSeconds * TargetRate), Sound.GetFrames() - 1);
		if (Last <= First)
		{
			return 0.0;
		}
		int32 Crossings = 0;
		for (int32 Frame = First; Frame < Last; ++Frame)
		{
			const int16 Here = Sound.Samples[Frame * Sound.Channels];
			const int16 Next = Sound.Samples[(Frame + 1) * Sound.Channels];
			Crossings += Here <= 0 && Next > 0;
		}
		return static_cast<double>(Crossings) * TargetRate / (Last - First);
	}

	FString FixturePath(const TCHAR* Name)
	{
		return FPaths::ProjectDir() / TEXT("Source/RTS_Survival/WorldBuilder/Tests/Sounds") / Name;
	}

	FString MakeTempPath(const TCHAR* Extension)
	{
		const FString Root = FPaths::ProjectSavedDir() / TEXT("WorldBuilder");
		IFileManager::Get().MakeDirectory(*Root, true);
		return FPaths::CreateTempFilename(*Root, TEXT("SoundReader"), Extension);
	}

	void CheckToneFile(FAutomationTestBase& Test, const TCHAR* Name, const bool bUsesWindows)
	{
		const FString Path = FixturePath(Name);
		if (not Test.TestTrue(FString::Printf(TEXT("Fixture exists: %s"), Name), IFileManager::Get().FileExists(*Path)))
		{
			return;
		}
		const FResult Result = Read(Path);
		if (bUsesWindows && not Result.Error.IsEmpty())
		{
			Test.AddInfo(FString::Printf(TEXT("%s is unavailable: %s"), Name, *Result.Error.ToString()));
			return;
		}
		if (not Test.TestTrue(FString::Printf(TEXT("Reads %s: %s"), Name, *Result.Error.ToString()), Result.Error.IsEmpty()))
		{
			return;
		}
		Test.TestEqual(TEXT("The tone stays stereo"), Result.Samples.Channels, Stereo);
		Test.TestTrue(TEXT("The tone is about one second"), FMath::Abs(Result.Samples.GetSeconds() - ToneLength) <= LengthTolerance);
		Test.TestTrue(TEXT("The tone is about 440 Hz"), FMath::Abs(MeasurePitch(Result.Samples) - ToneHz) <= PitchToleranceHz);
	}

	void CheckBadWave(FAutomationTestBase& Test, const TArray<uint8>& File)
	{
		FResult Result;
		Test.TestFalse(TEXT("A damaged or unsupported WAV is refused"), ReadWav(File, Result));
		Test.TestFalse(TEXT("The player gets a reason"), Result.Error.IsEmpty());
		Test.TestTrue(TEXT("The failed import has no samples"), Result.Samples.Samples.IsEmpty());
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderWavePcmTest, "RTS.WorldBuilder.SoundReader.WavePcm",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderWavePcmTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	for (const uint16 Bits : {Pcm8Bits, Pcm16Bits, Pcm24Bits, Pcm32Bits})
	{
		CheckHalfLevels(*this, Pcm, Bits);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderWaveFloatTest, "RTS.WorldBuilder.SoundReader.WaveFloat",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderWaveFloatTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	for (const uint16 Bits : {Pcm32Bits, Float64Bits})
	{
		CheckHalfLevels(*this, Float, Bits);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderWaveLayoutTest, "RTS.WorldBuilder.SoundReader.WaveLayout",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderWaveLayoutTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	TArray<uint8> Frame;
	constexpr int32 CenterChannel = 2;
	for (int32 Channel = 0; Channel < Surround; ++Channel)
	{
		AddLittleEndian(Frame, Channel == CenterChannel ? HalfScale : 0, sizeof(int16));
	}
	FResult Result;
	TestTrue(TEXT("An extensible 5.1 WAV is readable"), ReadWav(MakeWave(MakeFormat(Pcm, Pcm16Bits, Surround, TargetRate, Mask51), Frame), Result));
	const TArray<int16> Expected = {CenterHalfScale, CenterHalfScale};
	TestTrue(TEXT("A center sound reaches both ears at -3 dB"), Result.Samples.Channels == Stereo && Result.Samples.Samples == Expected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderDamagedWaveTest, "RTS.WorldBuilder.SoundReader.DamagedWave",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderDamagedWaveTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	const TArray<uint8> Format = MakeFormat(Pcm, Pcm16Bits, Mono, TargetRate);
	CheckBadWave(*this, {});
	CheckBadWave(*this, MakeWave(Format, {}));
	CheckBadWave(*this, MakeWave(Format, {0}));
	TArray<uint8> Wave = MakeWave(Format, HalfLevelFrames(Pcm, Pcm16Bits));
	Wave.Pop();
	CheckBadWave(*this, Wave);
	SetU32(Wave, WaveSizeOffset, Wave.Num() - RiffOverhead);
	CheckBadWave(*this, Wave);
	Wave = MakeWave(Format, HalfLevelFrames(Pcm, Pcm16Bits));
	constexpr int32 DataSizeOffset = 26;
	SetU32(Wave, DataSizeOffset, MAX_uint32);
	CheckBadWave(*this, Wave);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderWaveLimitsTest, "RTS.WorldBuilder.SoundReader.WaveLimits",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderWaveLimitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	const TArray<uint8> Frame = {0, 0};
	constexpr int32 UnsupportedBits = 12;
	CheckBadWave(*this, MakeWave(MakeFormat(Pcm, Pcm16Bits, Mono, LowestRate - 1), Frame));
	CheckBadWave(*this, MakeWave(MakeFormat(Pcm, Pcm16Bits, Mono, HighestRate + 1), Frame));
	CheckBadWave(*this, MakeWave(MakeFormat(Pcm, Pcm16Bits, MaxChannels + 1, TargetRate), Frame));
	CheckBadWave(*this, MakeWave(MakeFormat(Pcm, Pcm16Bits, Stereo, TargetRate, InvalidMask), Frame));
	CheckBadWave(*this, MakeWave(MakeFormat(Pcm, UnsupportedBits, Mono, TargetRate), Frame));
	FResult Result;
	TestTrue(TEXT("A WAV at the lowest rate still opens"), ReadWav(MakeWave(MakeFormat(Pcm, Pcm16Bits, Mono, LowestRate), Frame), Result));
	TestTrue(TEXT("A WAV at the highest rate still opens"), ReadWav(MakeWave(MakeFormat(Pcm, Pcm16Bits, Mono, HighestRate), Frame), Result));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderCutoffTest, "RTS.WorldBuilder.SoundReader.Cutoff",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderCutoffTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	constexpr int32 MaxFrames = static_cast<int32>(WorldBuilderOwnSoundLimits::MaxSeconds * TargetRate);
	TArray<uint8> Wave;
	AddFourCc(Wave, "RIFF");
	AddLittleEndian(Wave, 0, sizeof(uint32));
	AddFourCc(Wave, "WAVE");
	AddChunk(Wave, "fmt ", MakeFormat(Pcm, Pcm16Bits, Mono, TargetRate));
	AddFourCc(Wave, "data");
	const int32 DataBytes = (MaxFrames + 1) * sizeof(int16);
	const int32 DataSize = Wave.Num();
	AddLittleEndian(Wave, DataBytes, sizeof(uint32));
	Wave.AddZeroed(DataBytes);
	SetU32(Wave, WaveSizeOffset, Wave.Num() - RiffOverhead);
	FResult Result;
	TestTrue(TEXT("The beginning of a long WAV is usable"), ReadWav(Wave, Result));
	TestTrue(TEXT("The player is told the file was cut"), Result.bIsCutOff);
	TestEqual(TEXT("The result fits the film limit"), Result.Samples.GetFrames(), MaxFrames);
	Wave.SetNum(Wave.Num() - sizeof(int16), EAllowShrinking::No);
	SetU32(Wave, DataSize, DataBytes - sizeof(int16));
	SetU32(Wave, WaveSizeOffset, Wave.Num() - RiffOverhead);
	TestTrue(TEXT("A WAV at the limit is usable"), ReadWav(Wave, Result));
	TestFalse(TEXT("A WAV exactly at the limit is not marked as cut"), Result.bIsCutOff);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderConversionPitchTest, "RTS.WorldBuilder.SoundReader.ConversionPitch",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderConversionPitchTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	const FWorldBuilderSamples Converted = Convert(MakeTone(InputToneRate, ToneHz), Mono, InputToneRate);
	TestEqual(TEXT("A second stays a second at 48 kHz"), Converted.GetFrames(), TargetRate);
	TestTrue(TEXT("The pitch stays near 440 Hz"), FMath::Abs(MeasurePitch(Converted) - ToneHz) <= PitchToleranceHz);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderConversionLevelTest, "RTS.WorldBuilder.SoundReader.ConversionLevel",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderConversionLevelTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	const FWorldBuilderSamples Converted = Convert(MakeTone(InputToneRate, ToneHz), Mono, InputToneRate);
	double Squares = 0.0;
	for (const int16 Sample : Converted.Samples)
	{
		const double Level = Sample / Pcm16FullScale;
		Squares += Level * Level;
	}
	const double Rms = FMath::Sqrt(Squares / FMath::Max(1, Converted.GetFrames()));
	TestTrue(TEXT("Resampling preserves the tone's loudness"), FMath::Abs(Rms - Peak / FMath::Sqrt(2.0)) < LevelTolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderConversionAliasTest, "RTS.WorldBuilder.SoundReader.ConversionAlias",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderConversionAliasTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	const FWorldBuilderSamples Converted = Convert(MakeTone(AliasTestRate, AliasToneHz), Mono, AliasTestRate);
	if (not TestEqual(TEXT("A downsampled second stays a second"), Converted.GetFrames(), TargetRate))
	{
		return false;
	}
	const int32 First = static_cast<int32>(ToneStartSeconds * TargetRate);
	const int32 Last = static_cast<int32>(ToneEndSeconds * TargetRate);
	int32 Loudest = 0;
	for (int32 Frame = First; Frame < Last; ++Frame)
	{
		Loudest = FMath::Max(Loudest, FMath::Abs(static_cast<int32>(Converted.Samples[Frame])));
	}
	TestTrue(TEXT("The ultrasonic tone does not become an audible alias"), Loudest < MaxResidual);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderConversionValuesTest, "RTS.WorldBuilder.SoundReader.ConversionValues",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderConversionValuesTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	constexpr float OverScale = 2.f;
	const FWorldBuilderSamples Converted = Convert({NaN, Infinity, -Infinity, OverScale, -OverScale, Peak}, Mono, TargetRate);
	const TArray<int16> Expected = {0, 0, 0, MAX_int16, MIN_int16, HalfScale};
	TestTrue(TEXT("Non-finite samples are silent and loud samples stay in range"), Converted.Samples == Expected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderConversionInvalidTest, "RTS.WorldBuilder.SoundReader.ConversionInvalid",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderConversionInvalidTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	TestTrue(TEXT("Empty input returns no audio"), Convert({}, Mono, TargetRate).Samples.IsEmpty());
	TestTrue(TEXT("Incomplete stereo frames are refused"), Convert({Peak}, Stereo, TargetRate).Samples.IsEmpty());
	TestTrue(TEXT("Zero channels are refused"), Convert({Peak}, 0, TargetRate).Samples.IsEmpty());
	TestTrue(TEXT("A rate below the limit is refused"), Convert({Peak}, Mono, LowestRate - 1).Samples.IsEmpty());
	TestTrue(TEXT("A rate above the limit is refused"), Convert({Peak}, Mono, HighestRate + 1).Samples.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderConversionChannelsTest, "RTS.WorldBuilder.SoundReader.ConversionChannels",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderConversionChannelsTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	const TArray<float> Input =
	{
		Peak, 0, 0, 0, 0, 0,
		0, Peak, 0, 0, 0, 0,
		0, 0, Peak, 0, 0, 0,
		0, 0, 0, Peak, 0, 0,
		0, 0, 0, 0, Peak, 0,
		0, 0, 0, 0, 0, Peak,
		1, 0, 1, 1, 1, 0
	};
	const FWorldBuilderSamples Converted = Convert(Input, Surround, TargetRate);
	const TArray<int16> Expected = {HalfScale, 0, 0, HalfScale, CenterHalfScale, CenterHalfScale, 0, 0, CenterHalfScale, 0, 0, CenterHalfScale};
	TestEqual(TEXT("Surround imports in stereo"), Converted.Channels, Stereo);
	if (TestEqual(TEXT("Downmix keeps all the frames"), Converted.Samples.Num(), Expected.Num() + Stereo))
	{
		TestTrue(TEXT("Center and surrounds are audible in the right ears, without LFE"),
			FMemory::Memcmp(Converted.Samples.GetData(), Expected.GetData(), Expected.Num() * sizeof(int16)) == 0);
		TestEqual(TEXT("Combined loud channels stay in range"), Converted.Samples[Expected.Num()], static_cast<int16>(MAX_int16));
		TestTrue(TEXT("The other ear keeps its share"), Converted.Samples.Last() > 0 && Converted.Samples.Last() < CenterHalfScale);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderFileChecksTest, "RTS.WorldBuilder.SoundReader.FileChecks",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderFileChecksTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	const FString Empty = MakeTempPath(TEXT(".wav"));
	const FResult Missing = Read(Empty);
	TestFalse(TEXT("A missing file reports an error"), Missing.Error.IsEmpty());
	const FResult Folder = Read(FPaths::GetPath(Empty));
	TestFalse(TEXT("A folder reports an error"), Folder.Error.IsEmpty());
	TestFalse(TEXT("The folder and missing file get different reasons"), Folder.Error.EqualTo(Missing.Error));
	if (not TestTrue(TEXT("Create an empty file"), FFileHelper::SaveArrayToFile(TArray<uint8>{}, *Empty)))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*Empty);
	};
	const FResult Result = Read(Empty);
	TestFalse(TEXT("An empty file reports an error"), Result.Error.IsEmpty());
	TestFalse(TEXT("The empty and missing files get different reasons"), Result.Error.EqualTo(Missing.Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderSniffTest, "RTS.WorldBuilder.SoundReader.Sniff",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderSniffTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	const FString Renamed = MakeTempPath(TEXT(".mp3"));
	const TArray<uint8> Wave = MakeWave(MakeFormat(Pcm, Pcm16Bits, Mono, TargetRate), HalfLevelFrames(Pcm, Pcm16Bits));
	if (not TestTrue(TEXT("Save a WAV with a different extension"), FFileHelper::SaveArrayToFile(Wave, *Renamed)))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*Renamed);
	};
	const FResult Result = Read(Renamed);
	TestTrue(TEXT("The actual WAV format is used"), Result.Error.IsEmpty());
	const TArray<int16> Expected = {HalfScale, -HalfScale, 0};
	TestTrue(TEXT("Renaming does not change the sound"), Result.Samples.Samples == Expected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderRealWaveTest, "RTS.WorldBuilder.SoundReader.RealWave",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderRealWaveTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	CheckToneFile(*this, TEXT("tone.wav"), false);
	CheckToneFile(*this, TEXT("tone_float.wav"), false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderRealOggTest, "RTS.WorldBuilder.SoundReader.RealOgg",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderRealOggTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	CheckToneFile(*this, TEXT("tone.ogg"), false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderChainedOggTest, "RTS.WorldBuilder.SoundReader.ChainedOgg",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderChainedOggTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	TArray<uint8> Ogg;
	if (not TestTrue(TEXT("Load the Vorbis fixture"), FFileHelper::LoadFileToArray(Ogg, *FixturePath(TEXT("tone.ogg")))))
	{
		return false;
	}
	TArray<uint8> Chained = Ogg;
	Chained.Append(Ogg);
	const FString Renamed = MakeTempPath(TEXT(".wav"));
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*Renamed);
	};
	if (not TestTrue(TEXT("Save two Vorbis segments"), FFileHelper::SaveArrayToFile(Chained, *Renamed)))
	{
		return false;
	}
	const FResult Result = Read(Renamed);
	TestTrue(TEXT("The Ogg signature takes precedence over the extension"), Result.Error.IsEmpty());
	TestEqual(TEXT("Both Vorbis segments are imported"), Result.Samples.GetFrames(), 2 * ToneLength * TargetRate);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderDamagedOggTest, "RTS.WorldBuilder.SoundReader.DamagedOgg",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderDamagedOggTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	TArray<uint8> Ogg;
	if (not TestTrue(TEXT("Load the Vorbis fixture"), FFileHelper::LoadFileToArray(Ogg, *FixturePath(TEXT("tone.ogg"))) && not Ogg.IsEmpty()))
	{
		return false;
	}
	const FString Path = MakeTempPath(TEXT(".ogg"));
	Ogg.Last() ^= 1;
	if (not TestTrue(TEXT("Save an Ogg with a damaged page"), FFileHelper::SaveArrayToFile(Ogg, *Path)))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*Path);
	};
	const FResult Result = Read(Path);
	TestFalse(TEXT("The damaged file reports an error"), Result.Error.IsEmpty());
	TestTrue(TEXT("The damaged file produces no audio"), Result.Samples.Samples.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundReaderRealMediaTest, "RTS.WorldBuilder.SoundReader.RealMedia",
	WorldBuilderSoundReaderTestsPrivate::Flags)

bool FWorldBuilderSoundReaderRealMediaTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundReaderTestsPrivate;
	for (const TCHAR* Name : {TEXT("tone.mp3"), TEXT("tone.flac"), TEXT("tone.m4a"), TEXT("tone.wma")})
	{
		CheckToneFile(*this, Name, true);
	}
	return true;
}

#endif
