// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDChimneyMotion.generated.h"

/** Which part of the movement textures plays. They lie below each other in this order. */
UENUM(BlueprintType)
enum class EPDChimneyClip : uint8
{
	Loop,
	Release,
	Sleep
};

/** One cloud that leaves a crown at a moment of a clip. Written by ue_chimney_bp.py. */
USTRUCT(BlueprintType)
struct FPDChimneyPuff
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Puff")
	EPDChimneyClip Clip = EPDChimneyClip::Loop;

	// Seconds into the clip.
	UPROPERTY(EditAnywhere, Category = "Puff")
	float Seconds = 0.f;

	// The open crown at that moment and where it points, in the space of the building.
	UPROPERTY(EditAnywhere, Category = "Puff")
	FVector Place = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Puff")
	FVector Up = FVector::UpVector;
};

/** Sizes of the textures (written by ue_chimney_bp.py, they must fit the material) and the speeds. */
USTRUCT(BlueprintType)
struct FPDChimneyMotionSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Textures", meta = (ClampMin = "2"))
	int32 LoopRows = 72;

	UPROPERTY(EditAnywhere, Category = "Textures", meta = (ClampMin = "2"))
	int32 ReleaseRows = 31;

	UPROPERTY(EditAnywhere, Category = "Textures", meta = (ClampMin = "2"))
	int32 SleepRows = 25;

	UPROPERTY(EditAnywhere, Category = "Textures", meta = (ClampMin = "1"))
	float RowsPerSecond = 6.f;

	// Waking is falling asleep backwards, this much faster.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed", meta = (ClampMin = "0.1", ClampMax = "5"))
	float WakeSpeed = 2.f;

	// Dying is falling asleep, this much faster.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed", meta = (ClampMin = "0.1", ClampMax = "5"))
	float DeathSpeed = 1.5f;

	// How long it takes to go over from the middle of one clip into another.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed", meta = (ClampMin = "0.05"))
	float FadeSeconds = 0.8f;

	// After its death: how long the flesh takes to turn into a grey husk.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed", meta = (ClampMin = "0.05"))
	float WitherSeconds = 3.f;

	int32 GetSleepStart() const { return LoopRows + ReleaseRows; }
	int32 GetLastRow() const { return LoopRows + ReleaseRows + SleepRows - 1; }
};

enum class EPDChimneyState : uint8
{
	Swaying,
	Releasing,
	FallingAsleep,
	Asleep,
	Waking,
	Dying,
	Dead
};

/** What the material needs to draw one moment. Rows run on through all clips; a broken number lies between two rows. */
struct FPDChimneyPose
{
	double Row = 0.0;
	// The clip that it is leaving, and how much of it is still seen.
	double LeavingRow = 0.0;
	float LeavingShare = 0.f;
	// 1 = grey husk.
	float Wither = 0.f;

	FVector4 AsVector() const { return FVector4(Row, LeavingRow, LeavingShare, Wither); }
};

/** The piece of a clip that the last step played, in seconds. To may lie beyond the end of the loop. */
struct FPDChimneyPlayed
{
	EPDChimneyClip Clip = EPDChimneyClip::Loop;
	double From = 0.0;
	double To = 0.0;

	/** @param LoopSeconds Length of the loop: a moment at its start comes round again. */
	bool GetPasses(const FPDChimneyPuff& Puff, double LoopSeconds) const;
};

/**
 * @brief The Cloud Chimney's movement as plain data, so it can be tested without a world. It sways, releases, sleeps, wakes and
 * dies. A wish waits until the pose can go over to it, so nothing ever jumps, whatever is asked in whatever order.
 */
class FPDChimneyMotion
{
public:
	/** @param Share 0 to 1, place in the loop, so that two chimneys do not sway alike. */
	void StartAt(double Share, const FPDChimneyMotionSettings& Settings);

	void Release() { bM_WantsRelease = true; }
	void SetAsleep(const bool bNewAsleep) { bM_WantsSleep = bNewAsleep; }
	void StartDeath() { bM_WantsDeath = true; }

	void Advance(double DeltaTime, const FPDChimneyMotionSettings& Settings);

	EPDChimneyState GetState() const { return M_State; }
	const FPDChimneyPose& GetPose() const { return M_Pose; }
	const FPDChimneyPlayed& GetPlayed() const { return M_Played; }
	bool GetIsDying() const { return bM_WantsDeath; }

private:
	EPDChimneyState M_State = EPDChimneyState::Swaying;
	FPDChimneyPose M_Pose;
	FPDChimneyPlayed M_Played;
	EPDChimneyClip M_LeavingClip = EPDChimneyClip::Loop;
	// 1 to 0, straight in time.
	double M_Fade = 0.0;
	double M_DeathSeconds = 0.0;
	bool bM_WantsRelease = false;
	bool bM_WantsSleep = false;
	bool bM_WantsDeath = false;

	bool GetIsInSleepClip() const;
	EPDChimneyClip GetClip() const;
	void TakeWish(const FPDChimneyMotionSettings& Settings);
	void GoTo(EPDChimneyState NewState, int32 FirstRow, const FPDChimneyMotionSettings& Settings);
	void AdvanceFade(double DeltaTime, const FPDChimneyMotionSettings& Settings);
	void AdvanceClip(double DeltaTime, const FPDChimneyMotionSettings& Settings);
	void AdvanceDeath(double DeltaTime, const FPDChimneyMotionSettings& Settings);
};
