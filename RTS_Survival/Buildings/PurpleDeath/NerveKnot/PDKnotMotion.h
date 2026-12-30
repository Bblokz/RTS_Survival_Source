// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDKnotMotion.generated.h"

/** Sizes of the textures (written by ue_knot_bp.py, they must fit the material) and the speeds. */
USTRUCT(BlueprintType)
struct FPDKnotMotionSettings
{
	GENERATED_BODY()

	// The clips lie below each other in this order. The last row of the first two is their first one again.
	UPROPERTY(EditAnywhere, Category = "Textures", meta = (ClampMin = "2"))
	int32 ListenRows = 85;

	UPROPERTY(EditAnywhere, Category = "Textures", meta = (ClampMin = "2"))
	int32 ResearchRows = 49;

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

	// How long it takes to go over from the middle of one clip into another. The feelers are long: much shorter makes them whip.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed", meta = (ClampMin = "0.05"))
	float FadeSeconds = 2.f;

	// After its death: how long the flesh takes to turn into a grey husk.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed", meta = (ClampMin = "0.05"))
	float WitherSeconds = 3.f;

	// How long it points at the place where it last felt an enemy.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm", meta = (ClampMin = "0.5"))
	float AlarmHoldSeconds = 3.3f;

	// How fast a running alarm follows an enemy that is felt somewhere else.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Alarm", meta = (ClampMin = "10"))
	float AlarmTurnDegreesPerSecond = 150.f;

	int32 GetSleepStart() const { return ListenRows + ResearchRows; }
	int32 GetLastRow() const { return ListenRows + ResearchRows + SleepRows - 1; }
};

enum class EPDKnotState : uint8
{
	Listening,
	Researching,
	FallingAsleep,
	Asleep,
	Waking,
	Dying,
	Dead
};

/** Which clip to show. Rows run on through all clips; a broken number lies between two rows. */
struct FPDKnotPose
{
	double Row = 0.0;
	// The clip that it is leaving, and how much of it is still seen.
	double LeavingRow = 0.0;
	float LeavingShare = 0.f;
	// 1 = grey husk.
	float Wither = 0.f;

	FVector4 AsVector() const { return FVector4(Row, LeavingRow, LeavingShare, Wither); }
};

/**
 * @brief The alarm: the cords on the side of an enemy flash red, then the feelers swing that way. The shader makes it from these
 * three numbers for any direction (knot.hlsl), so no clip per direction is needed.
 */
class FPDKnotAlarm
{
public:
	/** @param NewAngle Direction to the enemy in the space of the building, radians. @return Whether this starts a new alarm. */
	bool Feel(double NewAngle);

	/** @param bMayHold False lets it die away at once, for a knot that falls asleep or dies. */
	void Advance(double DeltaTime, bool bMayHold, const FPDKnotMotionSettings& Settings);

	bool GetIsActive() const { return bM_IsActive; }
	double GetAngle() const { return M_Angle; }
	/** @return Seconds since it started; the parts of the building follow one after the other. */
	double GetRise() const { return M_Rise; }
	/** @return Seconds since it began to die away; runs back when the enemy is felt again. */
	double GetFall() const { return M_Fall; }

	/** A rise of 0 tells the material that there is no alarm. */
	FVector4 AsVector() const { return bM_IsActive ? FVector4(M_Angle, M_Rise, M_Fall, 0.0) : FVector4(ForceInitToZero); }

private:
	double M_Angle = 0.0;
	double M_WantedAngle = 0.0;
	double M_Rise = 0.0;
	double M_Fall = 0.0;
	double M_SinceFelt = 0.0;
	bool bM_IsActive = false;
};

/**
 * @brief The Nerve Knot's movement as plain data, so it can be tested without a world. It listens, researches, sleeps, wakes and
 * dies, and an alarm lies on top of it. A wish waits until the pose can go over to it, so nothing ever jumps.
 */
class FPDKnotMotion
{
public:
	/** @param Share 0 to 1, place in the loop, so that two knots do not turn alike. */
	void StartAt(double Share, const FPDKnotMotionSettings& Settings);

	void SetResearching(const bool bNewResearching) { bM_WantsResearch = bNewResearching; }
	void SetAsleep(const bool bNewAsleep) { bM_WantsSleep = bNewAsleep; }
	void StartDeath() { bM_WantsDeath = true; }

	/** @return Whether a new alarm starts. One that sleeps or dies feels nothing. */
	bool FeelEnemy(double Angle);

	void Advance(double DeltaTime, const FPDKnotMotionSettings& Settings);

	EPDKnotState GetState() const { return M_State; }
	const FPDKnotPose& GetPose() const { return M_Pose; }
	const FPDKnotAlarm& GetAlarm() const { return M_Alarm; }
	bool GetIsDying() const { return bM_WantsDeath; }
	bool GetIsAwake() const { return M_State == EPDKnotState::Listening || M_State == EPDKnotState::Researching; }

private:
	EPDKnotState M_State = EPDKnotState::Listening;
	// What it did before the clip that it is leaving; only the two loops can be left.
	EPDKnotState M_LeavingState = EPDKnotState::Listening;
	FPDKnotPose M_Pose;
	FPDKnotAlarm M_Alarm;
	// 1 to 0, straight in time.
	double M_Fade = 0.0;
	double M_DeathSeconds = 0.0;
	bool bM_WantsResearch = false;
	bool bM_WantsSleep = false;
	bool bM_WantsDeath = false;

	void TakeWish(const FPDKnotMotionSettings& Settings);
	void GoTo(EPDKnotState NewState, int32 FirstRow, const FPDKnotMotionSettings& Settings);
	void AdvanceFade(double DeltaTime, const FPDKnotMotionSettings& Settings);
	void AdvanceClip(double DeltaTime, const FPDKnotMotionSettings& Settings);
	void AdvanceDeath(double DeltaTime, const FPDKnotMotionSettings& Settings);
};
