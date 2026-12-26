// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "WorldBuilderSamples.h"

/** Where a file is on its way into the map. */
enum class EWorldBuilderImportState : uint8
{
	// Waits for its turn, or is being read.
	Reading,
	// The player can listen to it and change it.
	Ready,
	Packing,
	// Its sound can go into the map.
	Done,
	Failed
};

/** What the player can change about a sound before it goes into the map. */
struct FWorldBuilderImportSettings
{
	FString Name;
	EWorldBuilderFilmTrack Track = EWorldBuilderFilmTrack::Sound;
	// The part that stays.
	FWorldBuilderSampleRange Range;
	// Goes into the sound itself, like the fades.
	float Volume = 1.f;
	float FadeIn = 0.f;
	float FadeOut = 0.f;
	// WorldBuilderSoundEdit::GetGainLikeGame comes on top of the volume.
	bool bIsLikeGame = true;
};

/** One file that the player chose. */
struct FWorldBuilderImportFile
{
	// Stays the same while others come and go.
	int32 Key = 0;
	FString FilePath;
	EWorldBuilderImportState State = EWorldBuilderImportState::Reading;
	FWorldBuilderImportSettings Settings;
	// From Ready on, until it is Done. Shared with the thread that packs it.
	TSharedPtr<const FWorldBuilderSamples, ESPMode::ThreadSafe> Samples;
	// Only its beginning was read, because it is very long.
	bool bIsCutOff = false;
	// WorldBuilderSoundEdit::GetFingerprint of the whole file.
	uint64 Fingerprint = 0;
	// Of the whole file, for a wide picture of it.
	TArray<uint8> Peaks;
	// When it is Done; its name can still be that of another sound of the map.
	FWorldBuilderOwnSound Sound;
	// When it Failed, for the player.
	FText Error;
};

/**
 * @brief Brings files into the form that a map keeps, on other threads and at most two at a time. Knows no map and no screen: whoever has it
 * calls Update every frame and takes what is done. Forgets everything when it goes; a thread that still works then works for nothing.
 */
class FWorldBuilderSoundImport
{
public:
	// Wide enough for the largest picture of a sound.
	static constexpr int32 WidePeakCount = 1000;
	static constexpr int32 MaxFiles = 50;

	/**
	 * @param FilePaths Files that it cannot read come into the list as Failed. A folder stands for the sound files right inside it.
	 * @param bPacksAtOnce Goes on from Ready to Packing by itself, with the settings that it guesses.
	 * @param Track Fixes the row instead of guessing it.
	 * @return The keys of the new files.
	 */
	TArray<int32> Add(const TArray<FString>& FilePaths, bool bPacksAtOnce, const TOptional<EWorldBuilderFilmTrack>& Track = {});
	/** Takes what the threads have finished, and starts what waits. @return Whether something changed. */
	bool Update();
	const TArray<FWorldBuilderImportFile>& GetFiles() const { return M_Files; }
	const FWorldBuilderImportFile* Find(int32 Key) const;
	/** Only a file that is Ready. Keeps the settings within their limits. */
	void Change(int32 Key, TFunctionRef<void(FWorldBuilderImportSettings&)> Change);
	/** Packs a file that is Ready. */
	void Pack(int32 Key);
	void Remove(int32 Key);
	void Reset();
	/** @return Whether a thread works, or a file waits for one. */
	bool GetIsBusy() const;

private:
	struct FJobFunctions
	{
		TFunction<FText(const FString&, FWorldBuilderSamples&, bool&)> Read;
		TFunction<FWorldBuilderSoundDataPtr(const FWorldBuilderSamples&, EWorldBuilderFilmTrack)> Pack;
	};

	struct FJob
	{
		int32 Key = 0;
		EWorldBuilderImportState State = EWorldBuilderImportState::Reading;
		// Gives the file as it is then.
		TFuture<FWorldBuilderImportFile> Result;
	};

	struct FFileWork
	{
		TOptional<EWorldBuilderFilmTrack> FixedTrack;
		int32 Frames = 0;
		uint64 LastLook = 0;
		bool bPacksAtOnce = false;
		bool bReloadRequested = false;
	};

	static FJobFunctions MakeJobFunctions();
	static bool ReadSamples(FWorldBuilderImportFile& File, const FJobFunctions& Functions);
	static void ReadFile(FWorldBuilderImportFile& File, const FJobFunctions& Functions, const TOptional<EWorldBuilderFilmTrack>& Track);
	static void PackFile(FWorldBuilderImportFile& File, const FJobFunctions& Functions);

	/**
	 * @brief Keeps a large folder from filling the list or being scanned beyond the first extra sound.
	 * @param FilePath The chosen file, or a file inside a chosen folder.
	 * @param Work How to start this file.
	 * @param OutKeys Keys of lines added to the list, including the overflow message.
	 * @return Whether to keep looking for more files.
	 */
	bool AddFile(FString FilePath, const FFileWork& Work, TArray<int32>& OutKeys);
	int32 FindIndex(int32 Key) const;
	FWorldBuilderImportFile* FindFile(int32 Key);
	bool HasJob(int32 Key) const;
	bool WantsJob(const FWorldBuilderImportFile& File) const;
	void StartJobs();
	void StartWaitingJobs(EWorldBuilderImportState State);
	void StartJob(FWorldBuilderImportFile& File, const FFileWork& Work);
	bool TakeResult(FJob& Job);
	void TrimSampleCache();

#if WITH_DEV_AUTOMATION_TESTS
	friend struct FWorldBuilderSoundImportTestAccess;
#endif

	TArray<FWorldBuilderImportFile> M_Files;
	// A look at an evicted file asks Update to read it without losing its edits.
	mutable TMap<int32, FFileWork> M_Work;
	mutable uint64 M_LookOrder = 0;
	TArray<FJob> M_Jobs;
	FJobFunctions M_Functions = MakeJobFunctions();
	TOptional<int64> M_SampleCacheBytes;
	int64 M_NextKey = 1;
	int32 M_OverflowKey = INDEX_NONE;
};
