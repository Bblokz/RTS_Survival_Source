// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDHeartBeat.generated.h"

/**
 * @brief Every number of the heartbeat; change them in BP_PD_Heart, component Heart.
 * The rest rate is the owner's. What the beat tells about health is a proposal, see PurpleDeathHeart.md.
 */
USTRUCT(BlueprintType)
struct FPDHeartBeatSettings
{
	GENERATED_BODY()

	// Beats a minute while nothing happens.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rate", meta = (ClampMin = "1", ClampMax = "200"))
	float RestRate = 45.f;

	// How fast the rate itself may change, in beats a minute per second.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rate", meta = (ClampMin = "1"))
	float RateChangePerSecond = 45.f;

	// Proposal: faster under attack.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Under attack")
	bool bFasterUnderAttack = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Under attack", meta = (ClampMin = "1", ClampMax = "200"))
	float AttackedRate = 90.f;

	// How long after the last damage it still counts as under attack.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Under attack", meta = (ClampMin = "0"))
	float AttackedSeconds = 6.f;

	// Proposal: uneven when badly hurt.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Low health")
	bool bUnevenAtLowHealth = true;

	// Share of its health below which it beats unevenly.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Low health", meta = (ClampMin = "0", ClampMax = "1"))
	float UnevenBelowHealth = 0.33f;

	// 0.4 = a beat may last 40 % shorter or longer than it should.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Low health", meta = (ClampMin = "0", ClampMax = "0.8"))
	float UnevenLength = 0.45f;

	// 0.3 = a beat may be up to 30 % weaker.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Low health", meta = (ClampMin = "0", ClampMax = "1"))
	float UnevenStrength = 0.4f;

	// Size of the one extra beat; 1 = a normal one.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hard beat", meta = (ClampMin = "1", ClampMax = "1.5"))
	float HardBeatStrength = 1.35f;

	// It hurries through the rest of the running beat this much faster, so the hard one follows soon.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hard beat", meta = (ClampMin = "1", ClampMax = "8"))
	float HurryToHardBeat = 4.f;

	// Proposal: one last long squeeze; off = it goes slack at once.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Death")
	bool bLastSqueeze = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Death", meta = (ClampMin = "0.05"))
	float SqueezeSeconds = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Death", meta = (ClampMin = "0"))
	float HoldSeconds = 1.7f;

	// From the squeezed heart to the husk.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Death", meta = (ClampMin = "0.05"))
	float SinkSeconds = 1.6f;
};

/** What was heard since the last step. */
enum class EPDHeartCue : uint8
{
	None = 0,
	// The forechambers clench: "lub".
	Fore = 1 << 0,
	// The main chambers clench: "DUB".
	Main = 1 << 1,
	// They spring open again.
	Open = 1 << 2,
	// The heart has let go for good and starts to sink.
	Sink = 1 << 3
};
ENUM_CLASS_FLAGS(EPDHeartCue);

/** What the material needs to draw one moment. */
struct FPDHeartPose
{
	// 0 to 1, place in the running beat.
	float Phase = 0.f;
	// Size of the movement, 1 = as drawn, 0 = still.
	float Strength = 0.f;
	// 1 = all chambers held shut.
	float Clench = 0.f;
	// 0 = living shape, 1 = husk.
	float Sag = 0.f;

	FVector4 AsVector() const { return FVector4(Phase, Strength, Clench, Sag); }
};

/**
 * @brief The clock of the heart as plain data, so it can be tested without a world. The phase is only ever moved on
 * from where it stands; a new rate changes its speed and never its place, so nothing can jump.
 */
class FPDHeartBeat
{
public:
	// Phases of the drawn beat, see the curves in heart_beat.hlsl.
	static constexpr double ForePhase = 0.94;
	static constexpr double MainPhase = 0.13;
	static constexpr double OpenPhase = 0.44;
	// The pause between two beats; the only place where one may become larger or longer than the last.
	static constexpr double NewBeatPhase = 0.88;

	/**
	 * @brief Moves the heart on.
	 * @param Seconds Since the last step.
	 * @param HealthShare 0 to 1.
	 * @param bIsUnderAttack Whether it was hurt a moment ago.
	 * @return The cues that were passed, so a sound can start with the movement.
	 */
	EPDHeartCue Advance(float Seconds, const FPDHeartBeatSettings& Settings, float HealthShare, bool bIsUnderAttack);

	/** @brief Takes the rate out of the hands of health and attacks. 0 gives it back. */
	void SetFixedRate(float BeatsPerMinute);
	void PlayHardBeat();
	void StartDeath();

	const FPDHeartPose& GetPose() const { return M_Pose; }
	// Beats a minute at this moment.
	float GetRate() const { return M_Rate; }
	// Completed since the start.
	int32 GetNumBeats() const { return M_NumBeats; }
	bool GetIsDying() const { return bM_IsDying; }
	bool GetHasSunk(const FPDHeartBeatSettings& Settings) const;
	bool GetIsHardBeat() const { return bM_IsHardBeat; }

private:
	FPDHeartPose M_Pose;
	double M_Phase = 0.5;
	// Below 0 until the first step.
	float M_Rate = -1.f;
	float M_FixedRate = 0.f;
	float M_LengthFactor = 1.f;
	float M_WantedStrength = 1.f;
	float M_WantedLengthFactor = 1.f;
	float M_DeathSeconds = 0.f;
	int32 M_NumBeats = 0;
	int32 M_HardBeatsWaiting = 0;
	bool bM_IsHardBeat = false;
	bool bM_IsDying = false;

	float GetWantedRate(const FPDHeartBeatSettings& Settings, bool bIsUnderAttack) const;
	void StartNewBeat(const FPDHeartBeatSettings& Settings, bool bIsUneven);
	EPDHeartCue AdvanceDeath(float Seconds, const FPDHeartBeatSettings& Settings);
};
