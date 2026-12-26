// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "WorldBuilderSoundImport.h"

/** The file behind a sound of the map, known until the game closes: with it the player can take back what was trimmed. */
struct FWorldBuilderSoundOrigin
{
	FString FilePath;
	// What was done with the file; Volume is always 1, because FWorldBuilderOwnSound::Volume does that.
	FWorldBuilderImportSettings Settings;
	// Of the file as it was imported: another recording can have its name by now. Unset when that is not known.
	TOptional<uint64> Fingerprint;
};

/**
 * @brief A sound of the map that the player changes: its samples come from its file, or else out of the map. Works on other threads and
 * tells the main thread about it in Update; it can go away at any time.
 */
class FWorldBuilderSoundChange
{
public:
	void Begin(const FWorldBuilderOwnSound& Sound, const TOptional<FWorldBuilderSoundOrigin>& Origin);
	/** @return Whether something changed for the screen. */
	bool Update();

	/** @return Whether the samples are there, so that the player can listen and change. */
	bool GetIsReady() const { return M_Samples.IsValid(); }
	bool GetIsPacking() const { return bM_IsPacking; }
	/** @return Why it cannot be read or packed; empty when all is well. */
	const FText& GetError() const { return M_Error; }
	/** @return Whether the whole file is there, and not only what is in the map. */
	bool GetHasFile() const { return bM_HasFile; }

	const TSharedPtr<const FWorldBuilderSamples, ESPMode::ThreadSafe>& GetSamples() const { return M_Samples; }
	/** @return WidePeakCount peaks of all samples. */
	const TArray<uint8>& GetPeaks() const { return M_Peaks; }
	/** Name, row, range, fades and "as loud as the game" (only with a file). Its Volume is what the sound is played with. */
	const FWorldBuilderImportSettings& GetSettings() const { return M_Settings; }
	/** Kept within the limits, as FWorldBuilderSoundImport does. */
	void Change(TFunctionRef<void(FWorldBuilderImportSettings&)> Change);
	/** Sets the range to what WorldBuilderSoundEdit::FindSound finds. */
	void CutOffSilence();
	/** @return How much louder the samples are played than they are, without the volume: 1 unless "as loud as the game" is on. */
	float GetGain() const;

	/** Begins to make the sound; packs only when something that is in the samples changed. GetResult has it later. */
	void Finish();
	/** @return The sound when it is made, once. */
	TOptional<FWorldBuilderOwnSound> TakeResult();
	/** @return How much later in the old sound the new one begins. */
	float GetStartMoved() const;
	/** @return The file with the settings of now; unset without a file. */
	TOptional<FWorldBuilderSoundOrigin> MakeOrigin() const;

private:
	friend class UW_WorldBuilderSoundWindow;

	struct FReadResult
	{
		TSharedPtr<const FWorldBuilderSamples, ESPMode::ThreadSafe> Samples;
		TArray<uint8> Peaks;
		TArray<uint16> PeakBlocks;
		int32 PeakBlockSize = 0;
		FWorldBuilderSampleRange WithoutSilence;
		float Gain = 1.f;
		bool bHasFile = false;
	};

	struct FGainKey
	{
		FWorldBuilderSampleRange Range;
		EWorldBuilderFilmTrack Track = EWorldBuilderFilmTrack::Sound;
		bool operator==(const FGainKey& Other) const = default;
	};

	static FReadResult Read(const FWorldBuilderOwnSound& Sound, const TOptional<FWorldBuilderSoundOrigin>& Origin);
	bool TakeRead();
	bool TakePack();
	bool UpdateGain();
	bool GetNeedsPack() const;
	bool GetIsGainReady() const;
	FGainKey GetWantedGain() const;

	TSharedPtr<const FWorldBuilderSamples, ESPMode::ThreadSafe> M_Samples;
	TArray<uint8> M_Peaks;
	// Broad zooms can skip blocks of PCM while still finding their highest samples.
	TArray<uint16> M_PeakBlocks;
	int32 M_PeakBlockSize = 0;
	FWorldBuilderSampleRange M_WithoutSilence;
	FWorldBuilderImportSettings M_Settings;
	FWorldBuilderImportSettings M_StoredSettings;
	FWorldBuilderOwnSound M_OriginalSound;
	TOptional<FWorldBuilderSoundOrigin> M_Origin;
	TFuture<FReadResult> M_Read;
	TFuture<FWorldBuilderOwnSound> M_Pack;
	TFuture<float> M_GainWork;
	FGainKey M_GainWorkKey;
	TOptional<FGainKey> M_GainKey;
	TOptional<FWorldBuilderOwnSound> M_Result;
	float M_Gain = 1.f;
	FText M_Error;
	bool bM_HasFile = false;
	bool bM_IsPacking = false;
};
