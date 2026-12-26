// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PurpleDeathSoundSet.h"
#include "PurpleDeathSpeaker.generated.h"

class FPurpleDeathField;
class UAudioComponent;
struct FPurpleDeathBody;

/**
 * @brief Everything that is heard of the Purple Death on this PC. It owns a fixed handful of voices and gives them to
 * what is near the ear, so the number of sounds can never grow with the growth. Host and guest each have their own.
 */
UCLASS(NotBlueprintable, Transient)
class APurpleDeathSpeaker : public AActor
{
	GENERATED_BODY()

public:
	static constexpr int32 NumBeatVoices = 2;
	static constexpr int32 NumCrawlVoices = 2;
	static constexpr int32 NumCueVoices = 2;
	static constexpr int32 MaxVoices = NumBeatVoices + NumCrawlVoices + NumCueVoices;

	APurpleDeathSpeaker();

	void Setup(UPurpleDeathSoundSet& Sounds);

	/**
	 * @brief Gives the voices to what is near the ear now. Without a local ear it does nothing.
	 * @param Bodies Nests, arteries and the heart.
	 * @param Field The cover.
	 * @param Time Growth time.
	 */
	void Update(TConstArrayView<FPurpleDeathBody> Bodies, const FPurpleDeathField& Field, float Time);

	/** @return False when it is out of earshot or both voices have something more important. */
	bool PlayCue(EPurpleDeathCue Cue, const FVector& Street);

	int32 GetNumBeats() const;
	int32 GetNumCrawls() const;
	int32 GetNumCues() const;
	// Since the start, for the tests.
	int32 GetNumCuesPlayed() const { return M_NumCuesPlayed; }

	/**
	 * @brief Pitch that brings a loop back in step with its beat within a minute, too little to be heard as a change.
	 * @param HeardShare Place in the loop that is heard, 0 to 1.
	 * @param WantedShare Place where it should be.
	 * @param Beats Beats in the loop; any of them will do.
	 * @param LoopSeconds Length of the loop.
	 */
	static float GetCatchUpPitch(double HeardShare, double WantedShare, int32 Beats, float LoopSeconds);

	/** @return Seconds to the nearest beat, above 0 when the sound is ahead. */
	static double GetSecondsAhead(double HeardShare, double WantedShare, int32 Beats, float LoopSeconds);

private:
	struct FBeatVoice
	{
		FName BodyId;
		const FPurpleDeathBeatLoop* Loop = nullptr;
		// Place in the loop = Frac(clock * LoopsPerSecond), with the clock of the picture it belongs to.
		double LoopsPerSecond = 0.0;
		float ClockStart = 0.f;
		bool bUsesGrowthClock = false;
		// Too far off for the pitch, as after a wave that still had to be loaded. World time.
		bool bHasToStartAgain = false;
		double MayStartAgainTime = 0.0;
	};

	struct FCueVoice
	{
		EPurpleDeathCue Cue = EPurpleDeathCue::WeakSpotBurst;
		float EndTime = -1.f;
	};

	UPROPERTY()
	TObjectPtr<UPurpleDeathSoundSet> M_Sounds;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> M_BeatComponents;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> M_CrawlComponents;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> M_CueComponents;

	FBeatVoice M_Beats[NumBeatVoices];
	bool M_CrawlIsOn[NumCrawlVoices] = {};
	FVector M_CrawlTargets[NumCrawlVoices] = {};
	FCueVoice M_Cues[NumCueVoices];

	float M_Time = 0.f;
	float M_NextUpdateTime = 0.f;
	float M_NextCrawlTime = 0.f;
	int32 M_NumCuesPlayed = 0;

	void AddVoices(int32 Count, TArray<TObjectPtr<UAudioComponent>>& OutVoices);
	bool FindEar(FVector& OutEar) const;
	const FPurpleDeathBeatLoop* FindLoop(const FPurpleDeathBody& Body) const;
	double GetWantedShare(const FBeatVoice& Voice) const;

	void UpdateBeats(TConstArrayView<FPurpleDeathBody> Bodies, const FVector& Ear);
	void StartBeat(int32 Index, const FPurpleDeathBody& Body, const FPurpleDeathBeatLoop& Loop);
	void StopBeat(int32 Index);
	void OnBeatHeard(const UAudioComponent* Component, const USoundWave* Wave, float Share);

	void UpdateCrawl(const FPurpleDeathField& Field, const FVector& Ear);
	static TArray<FVector> FindFrontNear(const FPurpleDeathField& Field, float Time, const FVector& Ear, float RangeCm);
	void MoveCrawl(float Seconds);

	static float GetRange(const FPurpleDeathSound& Entry);
};
