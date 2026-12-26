// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderSoundImport.h"

#include <atomic>

#include "Async/Async.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "WorldBuilderSoundCodec.h"
#include "WorldBuilderSoundEdit.h"
#include "WorldBuilderSoundReader.h"

#define LOCTEXT_NAMESPACE "WorldBuilderSoundImport"

namespace WorldBuilderSoundImportPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	constexpr int32 MaxJobs = 2;
	constexpr int32 MinFrames = static_cast<int32>(MinSeconds * SampleRate);
	constexpr int32 MaxFrames = static_cast<int32>(MaxSeconds * SampleRate);
	constexpr int64 SampleCacheBytes = 600ll * 1024 * 1024;
	std::atomic<int32> ActiveJobs{0};

	bool TryReserveJob()
	{
		// A new import still shares the pool with files from a screen that closed.
		int32 Jobs = ActiveJobs.load(std::memory_order_relaxed);
		while (Jobs < MaxJobs)
		{
			if (ActiveJobs.compare_exchange_weak(Jobs, Jobs + 1, std::memory_order_relaxed))
			{
				return true;
			}
		}
		return false;
	}

	bool IsFinished(const EWorldBuilderImportState State)
	{
		return State == EWorldBuilderImportState::Done || State == EWorldBuilderImportState::Failed;
	}

	void Fail(FWorldBuilderImportFile& File, const FText& Error)
	{
		File.Samples.Reset();
		File.State = EWorldBuilderImportState::Failed;
		File.Error = Error;
	}

	void KeepSettingsInLimits(FWorldBuilderImportSettings& Settings, const int32 Frames)
	{
		Settings.Range.Start = FMath::Clamp(Settings.Range.Start, 0, Frames - MinFrames);
		Settings.Range.End = FMath::Clamp(Settings.Range.End, Settings.Range.Start + MinFrames, Frames);
		const float Seconds = static_cast<float>(Settings.Range.Num()) / SampleRate;
		const float Volume = FMath::IsFinite(Settings.Volume) ? Settings.Volume : 1.f;
		const float FadeIn = FMath::IsFinite(Settings.FadeIn) ? Settings.FadeIn : 0.f;
		const float FadeOut = FMath::IsFinite(Settings.FadeOut) ? Settings.FadeOut : 0.f;
		Settings.Volume = FMath::Clamp(Volume, 0.f, WorldBuilderFilmLimits::MaxVolume);
		Settings.FadeIn = FMath::Clamp(FadeIn, 0.f, FMath::Min(Seconds, WorldBuilderFilmLimits::MaxFadeSeconds));
		Settings.FadeOut = FMath::Clamp(FadeOut, 0.f, FMath::Min(Seconds - Settings.FadeIn, WorldBuilderFilmLimits::MaxFadeSeconds));
		if (Settings.Track != EWorldBuilderFilmTrack::Voice && Settings.Track != EWorldBuilderFilmTrack::Music)
		{
			Settings.Track = EWorldBuilderFilmTrack::Sound;
		}
	}

	int64 GetSampleBytes(const FWorldBuilderImportFile& File)
	{
		return File.Samples ? File.Samples->Samples.GetAllocatedSize() : 0;
	}
}

FWorldBuilderSoundImport::FJobFunctions FWorldBuilderSoundImport::MakeJobFunctions()
{
	FJobFunctions Functions;
	Functions.Read = [](const FString& FilePath, FWorldBuilderSamples& OutSamples, bool& bOutIsCutOff)
	{
		WorldBuilderSoundReader::FResult Result = WorldBuilderSoundReader::Read(FilePath);
		OutSamples = MoveTemp(Result.Samples);
		bOutIsCutOff = Result.bIsCutOff;
		return Result.Error;
	};
	Functions.Pack = WorldBuilderSoundCodec::Pack;
	return Functions;
}

bool FWorldBuilderSoundImport::ReadSamples(FWorldBuilderImportFile& File, const FJobFunctions& Functions)
{
	using namespace WorldBuilderSoundImportPrivate;
	FWorldBuilderSamples Samples;
	const FText Error = Functions.Read(File.FilePath, Samples, File.bIsCutOff);
	if (not Error.IsEmpty())
	{
		Fail(File, Error);
		return false;
	}
	const int32 Frames = Samples.GetFrames();
	if (File.bIsCutOff || Frames > MaxFrames)
	{
		Fail(File, FText::Format(LOCTEXT("TooLong", "This sound is longer than {0} seconds."), FText::AsNumber(MaxSeconds)));
		return false;
	}
	if (Samples.Channels < 1 || Samples.Channels > MaxChannels || Samples.Samples.Num() % Samples.Channels != 0)
	{
		Fail(File, LOCTEXT("DamagedSamples", "This sound could not be read."));
		return false;
	}
	if (Frames < MinFrames)
	{
		Fail(File, FText::Format(LOCTEXT("TooShort", "This sound is shorter than {0} seconds."), FText::AsNumber(MinSeconds)));
		return false;
	}
	File.Fingerprint = WorldBuilderSoundEdit::GetFingerprint(Samples);
	File.Samples = MakeShared<FWorldBuilderSamples, ESPMode::ThreadSafe>(MoveTemp(Samples));
	return true;
}

void FWorldBuilderSoundImport::ReadFile(FWorldBuilderImportFile& File, const FJobFunctions& Functions,
                                      const TOptional<EWorldBuilderFilmTrack>& Track)
{
	if (not ReadSamples(File, Functions))
	{
		return;
	}
	const FWorldBuilderSamples& Samples = *File.Samples;
	File.Peaks = WorldBuilderSoundEdit::MakePeaks(Samples, WidePeakCount);
	if (File.State == EWorldBuilderImportState::Reading)
	{
		File.Settings.Name = WorldBuilderSoundEdit::MakeName(File.FilePath);
		File.Settings.Track = Track.IsSet() ? Track.GetValue() : WorldBuilderSoundEdit::GuessTrack(File.FilePath, Samples);
		File.Settings.Range = WorldBuilderSoundEdit::FindSound(Samples);
	}
	WorldBuilderSoundImportPrivate::KeepSettingsInLimits(File.Settings, Samples.GetFrames());
	File.State = EWorldBuilderImportState::Ready;
}

void FWorldBuilderSoundImport::PackFile(FWorldBuilderImportFile& File, const FJobFunctions& Functions)
{
	using namespace WorldBuilderSoundImportPrivate;
	if (not File.Samples && not ReadSamples(File, Functions))
	{
		return;
	}
	FWorldBuilderImportSettings& Settings = File.Settings;
	KeepSettingsInLimits(Settings, File.Samples->GetFrames());
	FWorldBuilderSamples Cut = WorldBuilderSoundEdit::Cut(*File.Samples, Settings.Range);
	File.Samples.Reset();
	const float Gain = Settings.bIsLikeGame ? WorldBuilderSoundEdit::GetGainLikeGame(Cut, Settings.Track) : 1.f;
	WorldBuilderSoundEdit::Amplify(Cut, Gain * Settings.Volume);
	WorldBuilderSoundEdit::Fade(Cut, Settings.FadeIn, Settings.FadeOut);
	FWorldBuilderOwnSound& Sound = File.Sound;
	Sound.Data = Functions.Pack(Cut, Settings.Track);
	if (not Sound.Data)
	{
		Fail(File, LOCTEXT("PackFailed", "This sound could not be packed."));
		return;
	}
	Sound.Name = Settings.Name;
	Sound.Track = Settings.Track;
	Sound.Id = WorldBuilderOwnSounds::MakeId(*Sound.Data);
	WorldBuilderOwnSounds::KeepInLimits(Sound);
	File.State = EWorldBuilderImportState::Done;
}

TArray<int32> FWorldBuilderSoundImport::Add(const TArray<FString>& FilePaths, const bool bPacksAtOnce,
                                           const TOptional<EWorldBuilderFilmTrack>& Track)
{
	TArray<int32> Keys;
	const FFileWork Work{Track, 0, 0, bPacksAtOnce};
	IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
	for (const FString& Path : FilePaths)
	{
		bool bKeepAdding = true;
		if (not Path.IsEmpty() && Files.DirectoryExists(*Path))
		{
			Files.IterateDirectory(*Path, [&](const TCHAR* Found, const bool bDirectory)
			{
				bKeepAdding = bDirectory || not WorldBuilderSoundReader::GetCanRead(Found) || AddFile(Found, Work, Keys);
				return bKeepAdding;
			});
		}
		else
		{
			bKeepAdding = AddFile(Path, Work, Keys);
		}
		if (not bKeepAdding)
		{
			break;
		}
	}
	return Keys;
}

bool FWorldBuilderSoundImport::AddFile(FString FilePath, const FFileWork& Work, TArray<int32>& OutKeys)
{
	if (not FilePath.IsEmpty())
	{
		FilePath = FPaths::ConvertRelativePathToFull(FilePath);
		FPaths::NormalizeFilename(FilePath);
		FPaths::CollapseRelativeDirectories(FilePath);
	}
	const bool bAlreadyInList = M_Files.ContainsByPredicate([&FilePath](const FWorldBuilderImportFile& File)
	{
		return not WorldBuilderSoundImportPrivate::IsFinished(File.State) && File.FilePath.Equals(FilePath, ESearchCase::IgnoreCase);
	});
	if (bAlreadyInList)
	{
		return true;
	}
	const bool bHasOverflow = M_OverflowKey != INDEX_NONE;
	const bool bIsFull = M_Files.Num() - static_cast<int32>(bHasOverflow) >= MaxFiles;
	if ((bIsFull && bHasOverflow) || M_NextKey > MAX_int32)
	{
		return false;
	}
	FWorldBuilderImportFile& File = M_Files.AddDefaulted_GetRef();
	File.Key = static_cast<int32>(M_NextKey++);
	OutKeys.Add(File.Key);
	if (bIsFull)
	{
		M_OverflowKey = File.Key;
		WorldBuilderSoundImportPrivate::Fail(File, FText::Format(LOCTEXT("TooManyFiles", "Only {0} files fit in the import list."),
		                                                       FText::AsNumber(MaxFiles)));
		return false;
	}
	File.FilePath = MoveTemp(FilePath);
	M_Work.Add(File.Key, Work);
	return true;
}

int32 FWorldBuilderSoundImport::FindIndex(const int32 Key) const
{
	return M_Files.IndexOfByPredicate([Key](const FWorldBuilderImportFile& File) { return File.Key == Key; });
}

FWorldBuilderImportFile* FWorldBuilderSoundImport::FindFile(const int32 Key)
{
	const int32 Index = FindIndex(Key);
	return M_Files.IsValidIndex(Index) ? &M_Files[Index] : nullptr;
}

const FWorldBuilderImportFile* FWorldBuilderSoundImport::Find(const int32 Key) const
{
	const int32 Index = FindIndex(Key);
	if (not M_Files.IsValidIndex(Index))
	{
		return nullptr;
	}
	const FWorldBuilderImportFile& File = M_Files[Index];
	if (FFileWork* Work = M_Work.Find(Key); Work && File.State == EWorldBuilderImportState::Ready)
	{
		Work->LastLook = ++M_LookOrder;
		Work->bReloadRequested = not File.Samples;
	}
	return &File;
}

void FWorldBuilderSoundImport::Change(const int32 Key, const TFunctionRef<void(FWorldBuilderImportSettings&)> Change)
{
	const FWorldBuilderImportFile* Before = FindFile(Key);
	if (not Before || Before->State != EWorldBuilderImportState::Ready)
	{
		return;
	}
	FWorldBuilderImportSettings Settings = Before->Settings;
	Change(Settings);
	FWorldBuilderImportFile* File = FindFile(Key);
	FFileWork* Work = M_Work.Find(Key);
	if (not File || not Work || File->State != EWorldBuilderImportState::Ready)
	{
		return;
	}
	WorldBuilderSoundImportPrivate::KeepSettingsInLimits(Settings, Work->Frames);
	File->Settings = MoveTemp(Settings);
	Work->LastLook = ++M_LookOrder;
}

void FWorldBuilderSoundImport::Pack(const int32 Key)
{
	FWorldBuilderImportFile* File = FindFile(Key);
	if (File && File->State == EWorldBuilderImportState::Ready)
	{
		File->State = EWorldBuilderImportState::Packing;
	}
}

void FWorldBuilderSoundImport::Remove(const int32 Key)
{
	const int32 Index = FindIndex(Key);
	if (not M_Files.IsValidIndex(Index))
	{
		return;
	}
	M_Files.RemoveAt(Index);
	M_Work.Remove(Key);
	if (Key == M_OverflowKey)
	{
		M_OverflowKey = INDEX_NONE;
	}
}

void FWorldBuilderSoundImport::Reset()
{
	// Running jobs still count against the limit, but their keys cannot come back.
	M_Files.Reset();
	M_Work.Reset();
	M_OverflowKey = INDEX_NONE;
}

bool FWorldBuilderSoundImport::HasJob(const int32 Key) const
{
	return M_Jobs.ContainsByPredicate([Key](const FJob& Job) { return Job.Key == Key; });
}

bool FWorldBuilderSoundImport::WantsJob(const FWorldBuilderImportFile& File) const
{
	const FFileWork* Work = M_Work.Find(File.Key);
	return Work && (File.State == EWorldBuilderImportState::Reading || File.State == EWorldBuilderImportState::Packing
		|| (File.State == EWorldBuilderImportState::Ready && Work->bReloadRequested));
}

bool FWorldBuilderSoundImport::GetIsBusy() const
{
	return not M_Jobs.IsEmpty() || M_Files.ContainsByPredicate([this](const FWorldBuilderImportFile& File) { return WantsJob(File); });
}

void FWorldBuilderSoundImport::StartJobs()
{
	StartWaitingJobs(EWorldBuilderImportState::Packing);
	StartWaitingJobs(EWorldBuilderImportState::Ready);
	StartWaitingJobs(EWorldBuilderImportState::Reading);
}

void FWorldBuilderSoundImport::StartWaitingJobs(const EWorldBuilderImportState State)
{
	for (FWorldBuilderImportFile& File : M_Files)
	{
		if (M_Jobs.Num() >= WorldBuilderSoundImportPrivate::MaxJobs)
		{
			return;
		}
		const FFileWork* Work = M_Work.Find(File.Key);
		if (not Work || File.State != State || not WantsJob(File) || HasJob(File.Key))
		{
			continue;
		}
		if (not WorldBuilderSoundImportPrivate::TryReserveJob())
		{
			return;
		}
		StartJob(File, *Work);
	}
}

void FWorldBuilderSoundImport::StartJob(FWorldBuilderImportFile& File, const FFileWork& Work)
{
	FJob& Job = M_Jobs.AddDefaulted_GetRef();
	Job.Key = File.Key;
	Job.State = File.State;
	Job.Result = Async(EAsyncExecution::ThreadPool, [Input = File, Functions = M_Functions, Track = Work.FixedTrack]() mutable
	{
		ON_SCOPE_EXIT
		{
			WorldBuilderSoundImportPrivate::ActiveJobs.fetch_sub(1, std::memory_order_relaxed);
		};
		if (Input.State == EWorldBuilderImportState::Packing)
		{
			PackFile(Input, Functions);
		}
		else
		{
			ReadFile(Input, Functions, Track);
		}
		return MoveTemp(Input);
	});
}

bool FWorldBuilderSoundImport::TakeResult(FJob& Job)
{
	FWorldBuilderImportFile* File = FindFile(Job.Key);
	FFileWork* Work = M_Work.Find(Job.Key);
	if (not File || not Work)
	{
		return false;
	}
	FWorldBuilderImportFile Result = Job.Result.Consume();
	if (WorldBuilderSoundImportPrivate::IsFinished(Result.State))
	{
		*File = MoveTemp(Result);
		M_Work.Remove(Job.Key);
		return true;
	}
	Work->Frames = Result.Samples->GetFrames();
	Work->bReloadRequested = false;
	if (Job.State == EWorldBuilderImportState::Reading)
	{
		*File = MoveTemp(Result);
		Work->LastLook = ++M_LookOrder;
		if (Work->bPacksAtOnce)
		{
			File->State = EWorldBuilderImportState::Packing;
		}
	}
	else
	{
		File->Samples = MoveTemp(Result.Samples);
		File->Peaks = MoveTemp(Result.Peaks);
		File->Fingerprint = Result.Fingerprint;
		WorldBuilderSoundImportPrivate::KeepSettingsInLimits(File->Settings, Work->Frames);
	}
	return true;
}

void FWorldBuilderSoundImport::TrimSampleCache()
{
	using namespace WorldBuilderSoundImportPrivate;
	int64 Bytes = 0;
	for (const FWorldBuilderImportFile& File : M_Files)
	{
		Bytes += GetSampleBytes(File);
	}
	while (Bytes > M_SampleCacheBytes.Get(SampleCacheBytes))
	{
		FWorldBuilderImportFile* Oldest = nullptr;
		uint64 OldestLook = MAX_uint64;
		for (FWorldBuilderImportFile& File : M_Files)
		{
			const FFileWork* Work = M_Work.Find(File.Key);
			if (File.Samples && Work && (not Oldest || Work->LastLook < OldestLook))
			{
				Oldest = &File;
				OldestLook = Work->LastLook;
			}
		}
		if (not Oldest)
		{
			return;
		}
		Bytes -= GetSampleBytes(*Oldest);
		Oldest->Samples.Reset();
	}
}

bool FWorldBuilderSoundImport::Update()
{
	bool bChanged = false;
	for (int32 Index = M_Jobs.Num() - 1; Index >= 0; --Index)
	{
		FJob& Job = M_Jobs[Index];
		if (Job.Result.IsReady())
		{
			bChanged = TakeResult(Job) || bChanged;
			M_Jobs.RemoveAtSwap(Index);
		}
	}
	StartJobs();
	if (bChanged)
	{
		TrimSampleCache();
	}
	return bChanged;
}

#undef LOCTEXT_NAMESPACE
