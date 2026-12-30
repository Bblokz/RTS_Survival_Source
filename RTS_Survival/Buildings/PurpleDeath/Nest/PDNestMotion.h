// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/PurpleDeath/Egg/PDEggComponent.h"
#include "PDNestMotion.generated.h"

/** Rows of the movement textures (Source/Tools/PurpleDeathBase/nest/build_nest.py). nest.hlsl adds them up. */
namespace PDNestClips
{
	inline constexpr int32 IdleRows = 36;
	inline constexpr float IdleRowsPerSecond = 6.f;
	// A cup from slack to tight; it follows the growth of the egg and not the time.
	inline constexpr int32 RegrowStartRow = 36;
	inline constexpr int32 RegrowEndRow = 68;
	// A cup presses while its egg tears open, then goes slack.
	inline constexpr int32 HatchStartRow = 69;
	inline constexpr int32 HatchEndRow = 98;
	inline constexpr float HatchRowsPerSecond = 10.f;
	inline constexpr int32 CutRows = 24;
	inline constexpr float CutRowsPerSecond = 6.f;
}

/** The numbers of the movement; change them in BP_PD_Nest, component Nest. */
USTRUCT(BlueprintType)
struct FPDNestMotionSettings
{
	GENERATED_BODY()

	// One swelling per beat; the Living Heart beats 45 times a minute at rest.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest", meta = (ClampMin = "0.2"))
	float BeatSeconds = 4.f / 3.f;

	// How much faster it comes back to life than it went dark.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest", meta = (ClampMin = "0.1"))
	float ReconnectSpeed = 1.5f;

	// How much faster it falls together when it dies than when it is only cut off.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest", meta = (ClampMin = "0.1"))
	float DeathSpeed = 1.6f;

	// From dark flesh to the grey husk.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nest", meta = (ClampMin = "0.1"))
	float WitherSeconds = 3.f;
};

/** How an egg moves with its cup, in the space of the building. Written by ue_nest_bp.py. */
USTRUCT(BlueprintType)
struct FPDNestEggSway
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Nest")
	FVector Idle = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Nest")
	FVector Swell = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Nest")
	FVector Cut = FVector::ZeroVector;

	// How long after the foot of the nest it swells, in beats.
	UPROPERTY(EditAnywhere, Category = "Nest")
	float Delay = 0.f;
};

/** @brief The shape and the light of one cup, which follow the state of its egg. */
class RTS_SURVIVAL_API FPDNestCup
{
public:
	/** @param Growth Of the egg, 0 to 1; only used while it grows. */
	void Advance(float Seconds, EPDEggState EggState, float Growth);

	float GetRow() const { return M_Row; }
	/** @return 0 to 1 = red light that rises with the egg, 1 = ripe, 1 to 2 = purple light that dies away. */
	float GetLight() const { return M_Light; }

private:
	float M_Row = PDNestClips::RegrowStartRow;
	float M_Light = 0.f;
	float M_HatchSeconds = 0.f;

	void FadeLight(float Seconds);
	void MoveRowTo(float WantedRow, float MostRows);
};

/** @brief The clock of a nest as plain data, so it can be tested without a world. Everything follows from three times. */
class RTS_SURVIVAL_API FPDNestMotion
{
public:
	/** @param Share Any number from 0 to 1, so nests beside each other do not move as one. */
	void StartAt(float Share);
	void Advance(float Seconds, const FPDNestMotionSettings& Settings);

	void SetConnected(bool bNewConnected) { bM_IsConnected = bNewConnected; }
	void StartDeath() { bM_IsDying = true; }

	bool GetIsConnected() const { return bM_IsConnected && not bM_IsDying; }
	bool GetIsDying() const { return bM_IsDying; }
	bool GetIsDead() const { return M_Wither >= 1.f; }
	float GetWither() const { return M_Wither; }

	/** @return Row of the idle clip, 0 to 1 within the beat, row of the cut-off clip + how far it has withered, nothing. */
	FVector4 GetPose() const;
	FVector GetEggOffset(const FPDNestEggSway& Sway) const;

private:
	float M_IdleRow = 0.f;
	float M_Beat = 0.f;
	float M_CutSeconds = 0.f;
	float M_Wither = 0.f;
	bool bM_IsConnected = true;
	bool bM_IsDying = false;

	// 1 = lives with the heart, 0 = cut off.
	float GetLiveliness() const;
};
