// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "HAL/Event.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundImport.h"

struct FWorldBuilderSoundImportTestAccess
{
	static void SetRead(FWorldBuilderSoundImport& Import, TFunction<FText(const FString&, FWorldBuilderSamples&, bool&)> Read)
	{
		Import.M_Functions.Read = MoveTemp(Read);
	}

	static void SetPack(FWorldBuilderSoundImport& Import,
	                    TFunction<FWorldBuilderSoundDataPtr(const FWorldBuilderSamples&, EWorldBuilderFilmTrack)> Pack)
	{
		Import.M_Functions.Pack = MoveTemp(Pack);
	}

	static void SetCacheBytes(FWorldBuilderSoundImport& Import, const int64 Bytes)
	{
		Import.M_SampleCacheBytes = Bytes;
	}

	static int32 CountJobs(const FWorldBuilderSoundImport& Import)
	{
		return Import.M_Jobs.Num();
	}
};

namespace WorldBuilderSoundImportTestsPrivate
{
	using FAccess = FWorldBuilderSoundImportTestAccess;
	using EState = EWorldBuilderImportState;
	using namespace WorldBuilderOwnSoundLimits;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 MinFrames = static_cast<int32>(MinSeconds * SampleRate);
	constexpr int16 SampleLevel = 3000;
	constexpr float HalfVolume = 0.5f;
	constexpr float PollSeconds = 0.001f;
	constexpr double WaitSeconds = 1.0;
	constexpr uint32 ReadTimeoutMs = 1000;
	constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
	constexpr float Infinity = std::numeric_limits<float>::infinity();

	FString Path(const TCHAR* Name)
	{
		return FPaths::ProjectSavedDir() / TEXT("WorldBuilder") / TEXT("ImportTest") / Name;
	}

	FText ReadSound(const FString&, FWorldBuilderSamples& OutSamples, bool&)
	{
		OutSamples.Samples.Init(SampleLevel, SampleRate);
		return FText::GetEmpty();
	}

	FWorldBuilderSoundDataPtr PackSound(const FWorldBuilderSamples& Samples, const EWorldBuilderFilmTrack)
	{
		const TSharedRef<FWorldBuilderSoundData, ESPMode::ThreadSafe> Data = MakeShared<FWorldBuilderSoundData, ESPMode::ThreadSafe>();
		Data->Channels = Samples.Channels;
		Data->SampleCount = Samples.GetFrames();
		const int32 Packets = FMath::DivideAndRoundUp(Data->SampleCount, PacketSamples);
		Data->PacketSizes.Init(1, Packets);
		Data->Packets.Init(0, Packets);
		Data->Peaks.Init(0, PeakCount);
		return Data;
	}

	int32 AddSound(FWorldBuilderSoundImport& Import, const TCHAR* Name, const bool bPacksAtOnce = false,
	               const TOptional<EWorldBuilderFilmTrack>& Track = {})
	{
		const TArray<int32> Keys = Import.Add({Path(Name)}, bPacksAtOnce, Track);
		return Keys.IsEmpty() ? INDEX_NONE : Keys[0];
	}

	bool WaitIdle(FAutomationTestBase& Test, FWorldBuilderSoundImport& Import)
	{
		const double Deadline = FPlatformTime::Seconds() + WaitSeconds;
		while (Import.GetIsBusy() && FPlatformTime::Seconds() < Deadline)
		{
			Import.Update();
			if (Import.GetIsBusy())
			{
				FPlatformProcess::SleepNoStats(PollSeconds);
			}
		}
		return Test.TestFalse(TEXT("The import queue settled"), Import.GetIsBusy());
	}

	const FWorldBuilderImportFile* ExpectFile(FAutomationTestBase& Test, const FWorldBuilderSoundImport& Import, const int32 Key)
	{
		const FWorldBuilderImportFile* File = Import.Find(Key);
		Test.TestNotNull(TEXT("The file is still in the import list"), File);
		return File;
	}

	void BlockReads(FWorldBuilderSoundImport& Import, const TSharedRef<FEventRef, ESPMode::ThreadSafe>& Release)
	{
		FAccess::SetRead(Import, [Release](const FString& FilePath, FWorldBuilderSamples& OutSamples, bool& bOutIsCutOff)
		{
			(*Release)->Wait(ReadTimeoutMs);
			return ReadSound(FilePath, OutSamples, bOutIsCutOff);
		});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportEmptyTest, "RTS.WorldBuilder.SoundImport.Empty",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportEmptyTest::RunTest(const FString&)
{
	FWorldBuilderSoundImport Import;
	TestTrue(TEXT("No files are added from an empty choice"), Import.Add({}, true).IsEmpty());
	Import.Change(INDEX_NONE, [this](FWorldBuilderImportSettings&) { AddError(TEXT("A missing row was edited")); });
	Import.Pack(INDEX_NONE);
	Import.Remove(INDEX_NONE);
	TestNull(TEXT("A missing row cannot be selected"), Import.Find(INDEX_NONE));
	TestFalse(TEXT("No jobs are queued"), Import.GetIsBusy());
	TestFalse(TEXT("The empty list does not change"), Import.Update());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportOrderTest, "RTS.WorldBuilder.SoundImport.Order",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportOrderTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	FWorldBuilderSoundImport Import;
	FAccess::SetRead(Import, ReadSound);
	const FString First = Path(TEXT("Zulu.wav"));
	const FString Second = Path(TEXT("Alpha.wav"));
	const TArray<int32> Keys = Import.Add({First, Second}, false);
	if (not WaitIdle(*this, Import) || not TestEqual(TEXT("Both files were added"), Keys.Num(), 2))
	{
		return false;
	}
	const TArray<FWorldBuilderImportFile>& Files = Import.GetFiles();
	if (not TestEqual(TEXT("Both files are shown"), Files.Num(), Keys.Num()))
	{
		return false;
	}
	TestEqual(TEXT("The first choice is still first"), Files[0].Key, Keys[0]);
	TestEqual(TEXT("The second choice is still second"), Files[1].Key, Keys[1]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportDuplicateTest, "RTS.WorldBuilder.SoundImport.Duplicate",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportDuplicateTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	FWorldBuilderSoundImport Import;
	FAccess::SetRead(Import, ReadSound);
	FAccess::SetPack(Import, PackSound);
	const int32 Key = AddSound(Import, TEXT("voice.wav"), true);
	TestEqual(TEXT("The same pending file is ignored"), AddSound(Import, TEXT("./voice.wav")), INDEX_NONE);
	if (not WaitIdle(*this, Import))
	{
		return false;
	}
	TestTrue(TEXT("A packed file can be imported again"), AddSound(Import, TEXT("voice.wav")) != INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportFileLimitTest, "RTS.WorldBuilder.SoundImport.FileLimit",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportFileLimitTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	constexpr int32 ExtraFiles = 3;
	TArray<FString> Paths;
	for (int32 Index = 0; Index < FWorldBuilderSoundImport::MaxFiles + ExtraFiles; ++Index)
	{
		Paths.Add(Path(*FString::Printf(TEXT("take_%d.wav"), Index)));
	}
	FWorldBuilderSoundImport Import;
	const TArray<int32> Keys = Import.Add(Paths, false);
	if (not TestEqual(TEXT("There is room for the files and one warning"), Keys.Num(), FWorldBuilderSoundImport::MaxFiles + 1))
	{
		return false;
	}
	if (const FWorldBuilderImportFile* Warning = ExpectFile(*this, Import, Keys.Last()))
	{
		TestTrue(TEXT("The last line explains that the list is full"), Warning->State == EState::Failed && not Warning->Error.IsEmpty());
	}
	TestEqual(TEXT("A second drop adds no extra warning"), AddSound(Import, TEXT("another.wav")), INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportDefaultsTest, "RTS.WorldBuilder.SoundImport.Defaults",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportDefaultsTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	FWorldBuilderSoundImport Import;
	FAccess::SetRead(Import, ReadSound);
	const int32 Key = AddSound(Import, TEXT("My_Take.wav"), false, EWorldBuilderFilmTrack::Voice);
	if (not WaitIdle(*this, Import))
	{
		return false;
	}
	if (const FWorldBuilderImportFile* File = ExpectFile(*this, Import, Key))
	{
		TestTrue(TEXT("The file is ready to preview"), File->State == EState::Ready && File->Samples.IsValid());
		TestTrue(TEXT("The suggested name is readable"), File->Settings.Name.Equals(TEXT("My Take"), ESearchCase::CaseSensitive));
		TestTrue(TEXT("The chosen timeline row is kept"), File->Settings.Track == EWorldBuilderFilmTrack::Voice);
		TestEqual(TEXT("The preview has a wide waveform"), File->Peaks.Num(), FWorldBuilderSoundImport::WidePeakCount);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportSettingsTest, "RTS.WorldBuilder.SoundImport.Settings",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportSettingsTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	FWorldBuilderSoundImport Import;
	FAccess::SetRead(Import, ReadSound);
	const int32 Key = AddSound(Import, TEXT("voice.wav"));
	if (not WaitIdle(*this, Import))
	{
		return false;
	}
	Import.Change(Key, [](FWorldBuilderImportSettings& Settings)
	{
		Settings.Range = {MAX_int32, MIN_int32};
		Settings.Volume = Infinity;
		Settings.FadeIn = NaN;
		Settings.FadeOut = WorldBuilderFilmLimits::MaxFadeSeconds * 2.f;
	});
	if (const FWorldBuilderImportFile* File = ExpectFile(*this, Import, Key))
	{
		TestEqual(TEXT("The cut ends inside the sound"), File->Settings.Range.End, SampleRate);
		TestEqual(TEXT("The cut leaves enough sound"), File->Settings.Range.Num(), MinFrames);
		TestEqual(TEXT("The volume falls back to normal"), File->Settings.Volume, 1.f);
		TestEqual(TEXT("An invalid fade falls back to zero"), File->Settings.FadeIn, 0.f);
		TestEqual(TEXT("The remaining fade fits the cut"), File->Settings.FadeOut, MinSeconds);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportPackingTest, "RTS.WorldBuilder.SoundImport.Packing",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportPackingTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	FWorldBuilderSoundImport Import;
	FAccess::SetRead(Import, ReadSound);
	FAccess::SetPack(Import, [](const FWorldBuilderSamples& Samples, const EWorldBuilderFilmTrack Track)
	{
		const int32 Middle = Samples.Samples.Num() / 2;
		return Samples.Samples.IsValidIndex(Middle) && Samples.Samples[Middle] == SampleLevel * HalfVolume
			? PackSound(Samples, Track) : nullptr;
	});
	const int32 Key = AddSound(Import, TEXT("voice.wav"));
	if (not WaitIdle(*this, Import))
	{
		return false;
	}
	Import.Change(Key, [](FWorldBuilderImportSettings& Settings)
	{
		Settings.Name = TEXT("Edited take");
		Settings.Range = {MinFrames, MinFrames * 2};
		Settings.Volume = HalfVolume;
		Settings.bIsLikeGame = false;
	});
	Import.Pack(Key);
	if (not WaitIdle(*this, Import))
	{
		return false;
	}
	if (const FWorldBuilderImportFile* File = ExpectFile(*this, Import, Key))
	{
		TestTrue(TEXT("The edited take packs successfully"), File->State == EState::Done);
		TestFalse(TEXT("Its preview samples are released"), File->Samples.IsValid());
		TestEqual(TEXT("Only the chosen part goes into the map"), File->Sound.GetSeconds(), MinSeconds);
		TestTrue(TEXT("The packed sound keeps the chosen name"), File->Sound.Name.Equals(TEXT("Edited take"), ESearchCase::CaseSensitive));
		TestTrue(TEXT("Pieces can reference the packed sound"), WorldBuilderOwnSounds::GetIsOwnId(File->Sound.Id));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportTooShortTest, "RTS.WorldBuilder.SoundImport.TooShort",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportTooShortTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	FWorldBuilderSoundImport Import;
	FAccess::SetRead(Import, [](const FString&, FWorldBuilderSamples& OutSamples, bool&)
	{
		OutSamples.Samples.Init(SampleLevel, MinFrames - 1);
		return FText::GetEmpty();
	});
	const int32 Key = AddSound(Import, TEXT("blip.wav"));
	if (WaitIdle(*this, Import))
	{
		if (const FWorldBuilderImportFile* File = ExpectFile(*this, Import, Key))
		{
			TestTrue(TEXT("A file below the minimum fails with a reason"), File->State == EState::Failed && not File->Error.IsEmpty());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportTooLongTest, "RTS.WorldBuilder.SoundImport.TooLong",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportTooLongTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	FWorldBuilderSoundImport Import;
	FAccess::SetRead(Import, [](const FString& FilePath, FWorldBuilderSamples& OutSamples, bool& bOutIsCutOff)
	{
		bOutIsCutOff = true;
		return ReadSound(FilePath, OutSamples, bOutIsCutOff);
	});
	const int32 Key = AddSound(Import, TEXT("concert.wav"), true);
	if (WaitIdle(*this, Import))
	{
		if (const FWorldBuilderImportFile* File = ExpectFile(*this, Import, Key))
		{
			TestTrue(TEXT("A file over the maximum fails with a reason"), File->State == EState::Failed && not File->Error.IsEmpty());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportDamagedTest, "RTS.WorldBuilder.SoundImport.Damaged",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportDamagedTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	const FText ReaderError = FText::FromString(TEXT("This file is damaged."));
	FWorldBuilderSoundImport Import;
	FAccess::SetRead(Import, [ReaderError](const FString&, FWorldBuilderSamples&, bool&) { return ReaderError; });
	const int32 Key = AddSound(Import, TEXT("damaged.wav"), true);
	if (WaitIdle(*this, Import))
	{
		if (const FWorldBuilderImportFile* File = ExpectFile(*this, Import, Key))
		{
			TestTrue(TEXT("The reader's error appears on the failed line"), File->State == EState::Failed && File->Error.EqualTo(ReaderError));
		}
	}
	TestTrue(TEXT("The player can retry a damaged file"), AddSound(Import, TEXT("damaged.wav")) != INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportCacheTest, "RTS.WorldBuilder.SoundImport.Cache",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportCacheTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	FWorldBuilderSoundImport Import;
	FAccess::SetRead(Import, ReadSound);
	const int32 First = AddSound(Import, TEXT("first.wav"));
	if (not WaitIdle(*this, Import))
	{
		return false;
	}
	const FWorldBuilderImportFile* FirstFile = ExpectFile(*this, Import, First);
	if (not FirstFile || not TestTrue(TEXT("The first file has preview samples"), FirstFile->Samples.IsValid()))
	{
		return false;
	}
	FAccess::SetCacheBytes(Import, 2 * FirstFile->Samples->Samples.GetAllocatedSize());
	const int32 Second = AddSound(Import, TEXT("second.wav"));
	if (not WaitIdle(*this, Import))
	{
		return false;
	}
	Import.Change(Second, [](FWorldBuilderImportSettings& Settings) { Settings.Name = TEXT("Second take"); });
	Import.Find(First);
	AddSound(Import, TEXT("third.wav"));
	if (not WaitIdle(*this, Import))
	{
		return false;
	}
	const FWorldBuilderImportFile* Evicted = ExpectFile(*this, Import, Second);
	if (not Evicted)
	{
		return false;
	}
	TestTrue(TEXT("The least recently viewed file keeps its waveform but drops its samples"),
	         Evicted->State == EState::Ready && not Evicted->Samples && not Evicted->Peaks.IsEmpty());
	if (WaitIdle(*this, Import))
	{
		if (const FWorldBuilderImportFile* Reloaded = ExpectFile(*this, Import, Second))
		{
			TestTrue(TEXT("Selecting the file brings its preview back"), Reloaded->Samples.IsValid());
			TestTrue(TEXT("Reloading keeps the edit"), Reloaded->Settings.Name.Equals(TEXT("Second take"), ESearchCase::CaseSensitive));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportPackEvictedTest, "RTS.WorldBuilder.SoundImport.PackEvicted",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportPackEvictedTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	FWorldBuilderSoundImport Import;
	FAccess::SetRead(Import, ReadSound);
	FAccess::SetPack(Import, PackSound);
	const int32 Key = AddSound(Import, TEXT("old.wav"));
	FAccess::SetCacheBytes(Import, 0);
	if (not WaitIdle(*this, Import))
	{
		return false;
	}
	Import.Pack(Key);
	if (WaitIdle(*this, Import))
	{
		if (const FWorldBuilderImportFile* File = ExpectFile(*this, Import, Key))
		{
			TestTrue(TEXT("A file can still be imported after its preview samples were evicted"), File->State == EState::Done);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportResetTest, "RTS.WorldBuilder.SoundImport.Reset",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportResetTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	FWorldBuilderSoundImport Import;
	const TSharedRef<FEventRef, ESPMode::ThreadSafe> Release = MakeShared<FEventRef, ESPMode::ThreadSafe>(EEventMode::ManualReset);
	BlockReads(Import, Release);
	const int32 Old = AddSound(Import, TEXT("old.wav"));
	AddSound(Import, TEXT("also_old.wav"));
	AddSound(Import, TEXT("waiting.wav"));
	Import.Update();
	TestEqual(TEXT("Only two reads are started"), FAccess::CountJobs(Import), 2);
	Import.Reset();
	FAccess::SetRead(Import, ReadSound);
	const int32 New = AddSound(Import, TEXT("new.wav"));
	Import.Update();
	TestEqual(TEXT("Reset rows still occupy their job slots until their reads end"), FAccess::CountJobs(Import), 2);
	(*Release)->Trigger();
	if (WaitIdle(*this, Import))
	{
		TestNull(TEXT("An old result does not bring back a removed row"), Import.Find(Old));
		TestEqual(TEXT("Only the new choice is shown"), Import.GetFiles().Num(), 1);
		if (const FWorldBuilderImportFile* File = ExpectFile(*this, Import, New))
		{
			TestTrue(TEXT("The new choice becomes ready"), File->State == EState::Ready);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSoundImportCloseTest, "RTS.WorldBuilder.SoundImport.Close",
	WorldBuilderSoundImportTestsPrivate::Flags)

bool FWorldBuilderSoundImportCloseTest::RunTest(const FString&)
{
	using namespace WorldBuilderSoundImportTestsPrivate;
	const TSharedRef<FEventRef, ESPMode::ThreadSafe> Release = MakeShared<FEventRef, ESPMode::ThreadSafe>(EEventMode::ManualReset);
	{
		FWorldBuilderSoundImport Closing;
		BlockReads(Closing, Release);
		AddSound(Closing, TEXT("first.wav"));
		AddSound(Closing, TEXT("second.wav"));
		Closing.Update();
		TestEqual(TEXT("Two reads are still outstanding when the import closes"), FAccess::CountJobs(Closing), 2);
	}

	FWorldBuilderSoundImport Opened;
	FAccess::SetRead(Opened, ReadSound);
	const int32 Key = AddSound(Opened, TEXT("third.wav"));
	Opened.Update();
	TestEqual(TEXT("Reopening cannot start another read while both slots are taken"), FAccess::CountJobs(Opened), 0);
	(*Release)->Trigger();
	if (WaitIdle(*this, Opened))
	{
		if (const FWorldBuilderImportFile* File = ExpectFile(*this, Opened, Key))
		{
			TestTrue(TEXT("The new file becomes ready as soon as a slot frees up"), File->State == EState::Ready);
		}
	}
	return true;
}

#endif
