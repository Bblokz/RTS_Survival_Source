// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PurpleDeathField.h"
#include "PurpleDeathTypes.generated.h"

class APurpleDeathOrganism;
class APurpleDeathTarget;

UENUM()
enum class EPurpleDeathBodyKind : uint8
{
	Nest,
	Artery,
	Heart
};

/** On the wire as one byte; never renumber. */
UENUM()
enum class EPurpleDeathTargetKind : uint8
{
	Nest,
	ArteryWeakSpot,
	Heart,
	Boil
};

/** On the wire as one byte; never renumber. */
enum class EPurpleDeathOp : uint8
{
	None = 0,
	Warn = 1,
	OpenNest = 2,
	OpenArtery = 3,
	OpenHeart = 4,
	Vulnerable = 5,
	Kill = 6,
	Cut = 7,
	Surge = 8,
	// Nothing happened; keeps the guest's growth clock with the host's.
	Clock = 9,
	Count
};

/**
 * @brief One thing that happens to the growth. The host sends it as a row and applies the same bytes itself, so both
 * sides run the same operation at the same growth time.
 */
struct FPurpleDeathOp
{
	EPurpleDeathOp Type = EPurpleDeathOp::None;
	float Time = 0.f;
	FName Id;
	FVector Location = FVector::ZeroVector;
	float ReachCm = 0.f;
	float SpeedCmPerSecond = 0.f;
	float SurgeStepCm = 0.f;
	float SurgeCapCm = 0.f;
	float Seconds = 0.f;
	bool bIsVulnerable = false;
	TArray<FVector> Spine;
	TArray<FPurpleDeathCut> Cuts;

	void Encode(TArray<uint8>& OutRow);
	/** @return False for another version, an unknown type, impossible numbers or bytes that end inside the row. */
	static bool Decode(TConstArrayView<uint8> Row, FPurpleDeathOp& OutOp);

private:
	void Serialize(FArchive& Ar);
	void SerializeCuts(FArchive& Ar);
};

/** @brief A nest, an artery or the heart, from its warning until it is a husk. */
USTRUCT()
struct FPurpleDeathBody
{
	GENERATED_BODY()

	FName Id;
	EPurpleDeathBodyKind Kind = EPurpleDeathBodyKind::Nest;
	// Centre at street level; on an artery its weak spot.
	FVector Location = FVector::ZeroVector;
	TArray<FVector> Spine;
	int32 Source = INDEX_NONE;
	// Growth times; PurpleDeath::Never until it happens. They decide everything that is seen of the body.
	float WarnTime = PurpleDeath::Never;
	float WarnSeconds = 0.f;
	float OpenTime = PurpleDeath::Never;
	float ShellTime = PurpleDeath::Never;
	float DeathTime = PurpleDeath::Never;
	bool bIsVulnerable = false;

	float ReachCm = 0.f;
	float SurgeStepCm = 0.f;
	float SurgeCapCm = 0.f;
	float SurgeSeconds = 0.f;
	float NextSurgeTime = PurpleDeath::Never;
	int32 NumSurges = 0;
	// Only for the picture; a guest that joins later does not see the surge again.
	float LastSurgeTime = PurpleDeath::Never;

	// Host only: what is left of the health while there is no target (a closed heart).
	float HealthShare = 1.f;
	float NextBoilTime = 0.f;
	bool bHasBeenHit = false;

	UPROPERTY()
	TWeakObjectPtr<APurpleDeathTarget> Target;

	UPROPERTY()
	TWeakObjectPtr<APurpleDeathOrganism> Organism;

	bool GetIsAlive() const { return OpenTime < PurpleDeath::Never && DeathTime >= PurpleDeath::Never; }
	void Serialize(FArchive& Ar);
};
