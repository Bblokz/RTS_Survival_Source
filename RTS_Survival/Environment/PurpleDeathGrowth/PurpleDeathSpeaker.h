// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PurpleDeathSoundSet.h"
#include "PurpleDeathSpeaker.generated.h"

class FPurpleDeathField;
class UAudioComponent;
struct FPurpleDeathBody;
struct FStreamableHandle;

/**
 * @brief Everything that is heard of the Purple Death on this PC. It owns a fixed handful of voices and gives them to
 * what is near the ear, so the number of sounds can never grow with the growth. Host and guest each have their own.
 * Where nobody calls SetScene, only the six voices of the bodies and the cover exist.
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

	// Added by the first SetScene. Five single ones: a spine warns, breaks out and strikes while another one warns.
	static constexpr int32 NumDangerCueVoices = 5;
	static constexpr int32 NumGripVoices = 2;
	static constexpr int32 NumCordVoices = 1;
	static constexpr int32 NumBreathVoices = 1;
	static constexpr int32 MaxDangerVoices = NumDangerCueVoices + NumGripVoices + NumCordVoices + NumBreathVoices;

	APurpleDeathSpeaker();

	void Setup(UPurpleDeathSoundSet& Sounds);

	/**
	 * @brief Gives the voices to what is near the ear now. Without a local ear it does nothing.
	 * @param Bodies Nests, arteries and the heart.
	 * @param Field The cover.
	 * @param Time Growth time.
	 */
	void Update(TConstArrayView<FPurpleDeathBody> Bodies, const FPurpleDeathField& Field, float Time);

	/**
	 * @brief Turns on the life of a dangerous growth. Call it before each Update; Update then gives these the voices.
	 * @param Grips Cords, eaten ruins and vehicles, on the whole map or only near the camera.
	 * @param CoveredSquareMetres More ground, deeper calls and a deeper breath.
	 */
	void SetScene(TConstArrayView<FPurpleDeathGrip> Grips, float CoveredSquareMetres);

	/**
	 * @brief Plays a single sound on a free voice or on that of something less important.
	 * @param Cue What happened.
	 * @param Street Place at street level.
	 * @param AgeSeconds How long ago; a sound of a spine, ruin or vehicle starts that much further in.
	 * @param Volume Share of its normal loudness; only for sounds of spines, ruins and vehicles.
	 * @return False when it is out of earshot or all voices have something more important.
	 */
	bool PlayCue(EPurpleDeathCue Cue, const FVector& Street, float AgeSeconds = 0.f, float Volume = 1.f);

	/** @brief For a strain that did not come to its end, as when a shell was faster. */
	void StopCue(EPurpleDeathCue Cue, const FVector& Street);

	int32 GetNumBeats() const;
	int32 GetNumCrawls() const;
	int32 GetNumCues() const;
	// Since the start, for the tests.
	int32 GetNumCuesPlayed() const { return M_NumCuesPlayed; }
	int32 GetNumDangerCues() const;
	int32 GetNumGrips() const;
	bool GetIsCordHeard() const { return M_Cord.Loop != nullptr; }
	bool GetIsBreathing() const { return bM_IsBreathing; }
	int32 GetNumCalls() const { return M_NumCalls; }
	bool GetIsPlaying(EPurpleDeathCue Cue) const;
	// 1 normal, 0 silent: goes down before a surge.
	float GetHush() const { return M_Hush; }

	/** @return 0 to 1: silent in the last seconds before a surge, back soon after it. Same clock on both PCs. */
	static float GetWantedHush(TConstArrayView<FPurpleDeathBody> Bodies, float Time);

	struct FCall
	{
		FName Body;
		float Time = 0.f;
		bool bIsAnswer = false;
	};
	static constexpr float CallSlotSeconds = 60.f;

	/**
	 * @brief When something calls in the distance and what answers. Made from the growth time alone, so both PCs agree.
	 * @param Bodies Only living nests and the heart call.
	 * @param Slot Number of the stretch of time, CallSlotSeconds long; many are silent.
	 * @param CoveredSquareMetres A small cover does not call and a middle one gets no answer.
	 */
	static TArray<FCall> PlanCalls(TConstArrayView<FPurpleDeathBody> Bodies, int32 Slot, float CoveredSquareMetres);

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

	// ---- Danger: PurpleDeathSpeakerDanger.cpp ----

	struct FDangerVoice
	{
		EPurpleDeathCue Cue = EPurpleDeathCue::Count;
		FVector Street = FVector::ZeroVector;
		float StartTime = 0.f;
		float EndTime = -1.f;
	};

	struct FGripVoice
	{
		EPurpleDeathGripKind Kind = EPurpleDeathGripKind::EatenRuin;
		int32 Key = INDEX_NONE;
		bool bIsOn = false;
	};

	// Null until SetScene was called and the sounds are loaded; everything below waits for it.
	UPROPERTY()
	TObjectPtr<UPurpleDeathDangerSoundSet> M_Danger;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> M_DangerComponents;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> M_GripComponents;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> M_BreathComponents;

	TSharedPtr<FStreamableHandle> M_DangerLoad;
	FDangerVoice M_DangerCues[NumDangerCueVoices];
	FGripVoice M_GripVoices[NumGripVoices];
	// Plays on the beat component after those of the bodies.
	FBeatVoice M_Cord;
	int32 M_CordKey = INDEX_NONE;
	TArray<FPurpleDeathGrip> M_Grips;
	float M_CoveredSquareMetres = 0.f;
	float M_Hush = 1.f;
	// Below 1 while a spine warns: the rest steps back.
	float M_Duck = 1.f;
	float M_NextBreathSearch = 0.f;
	float M_BreathShare = 0.f;
	bool bM_IsBreathing = false;
	int32 M_LastCallSlot = INDEX_NONE;
	TArray<FCall> M_DueCalls;
	int32 M_NumCalls = 0;

	void LoadDanger();
	bool GetIsDangerReady() const { return M_Danger != nullptr; }
	void UpdateDanger(TConstArrayView<FPurpleDeathBody> Bodies, const FPurpleDeathField& Field, const FVector& Ear);
	void UpdateQuiet(TConstArrayView<FPurpleDeathBody> Bodies);
	void UpdateCord(TConstArrayView<FPurpleDeathBody> Bodies, const FVector& Ear);
	const FPurpleDeathGrip* FindNearestCord(TConstArrayView<FPurpleDeathBody> Bodies, const FVector& Ear) const;
	void UpdateGrips(const FVector& Ear);
	TArray<FPurpleDeathGrip> ChooseGrips(const FVector& Ear) const;
	void StartGrip(int32 Index, const FPurpleDeathGrip& Grip);
	void SetGripTone(int32 Index, const FPurpleDeathGrip& Grip) const;
	const FPurpleDeathSound& GetGripSound(EPurpleDeathGripKind Kind) const;
	void UpdateBreath(const FPurpleDeathField& Field, const FVector& Ear);
	void FindBreath(const FPurpleDeathField& Field, const FVector& Ear);
	void UpdateCalls(TConstArrayView<FPurpleDeathBody> Bodies, const FVector& Ear);
	void PlayCall(const FCall& Call, const FPurpleDeathBody& Body, const FVector& Ear);
	bool PlayDangerCue(EPurpleDeathCue Cue, const FVector& Street, float AgeSeconds, float Volume, const FVector& Ear);
	int32 FindDangerVoice(EPurpleDeathCue Cue, const FVector& Street, const FVector& Ear) const;
	bool GetHasJustPlayed(EPurpleDeathCue Cue, const FVector& Street) const;
	bool PlayBodySound(EPurpleDeathCue Cue, const FPurpleDeathSound& Entry, const FVector& Street, float Pitch);

	void AddVoices(int32 Count, TArray<TObjectPtr<UAudioComponent>>& OutVoices);
	/** @brief Makes one of the danger's voices, so no single frame has to make them all. @return False when all are there. */
	bool AddDangerVoice();
	bool FindEar(FVector& OutEar) const;
	const FPurpleDeathBeatLoop* FindLoop(const FPurpleDeathBody& Body) const;
	double GetWantedShare(const FBeatVoice& Voice) const;

	void UpdateBeats(TConstArrayView<FPurpleDeathBody> Bodies, const FVector& Ear);
	void StartBeat(int32 Index, const FPurpleDeathBody& Body, const FPurpleDeathBeatLoop& Loop);
	void PlayBeat(FBeatVoice& Voice, UAudioComponent& Component, const FPurpleDeathBody& Body,
	              const FPurpleDeathBeatLoop& Loop, const FVector& Street);
	FBeatVoice& GetBeatVoice(const int32 Index) { return Index < NumBeatVoices ? M_Beats[Index] : M_Cord; }
	void StopBeat(int32 Index);
	void OnBeatHeard(const UAudioComponent* Component, const USoundWave* Wave, float Share);

	void UpdateCrawl(const FPurpleDeathField& Field, const FVector& Ear);
	static TArray<FVector> FindFrontNear(const FPurpleDeathField& Field, float Time, const FVector& Ear, float RangeCm);
	void MoveCrawl(float Seconds);

	static float GetRange(const FPurpleDeathSound& Entry);
};
