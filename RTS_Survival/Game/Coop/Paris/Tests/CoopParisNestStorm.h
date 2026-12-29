// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** @brief The tanks of one side, counted for an attack on a nest. A tank is fit when it needs no repair first. */
struct FCoopParisStormCount
{
	// All fit tanks of the side that may leave their place, and those of them that already stand near the nest.
	int32 FitAnywhere = 0;
	int32 FitAtNest = 0;
	// Of the tanks that set out together: alive, fit, arrived before the nest, and still shooting at it.
	int32 Alive = 0;
	int32 Fit = 0;
	int32 Assembled = 0;
	int32 Fighting = 0;
};

enum class ECoopParisStormStage : uint8
{
	// Everybody repairs at home until enough tanks are fit.
	Muster,
	// They drive to a place in front of the nest and wait for each other.
	March,
	Fight
};

/**
 * @brief How a sensible player attacks a nest: with at least four tanks at the same time, and with a new group when the
 * old one is worn down. Tanks that arrive one by one do less damage than the growth grows back.
 */
class FCoopParisNestStorm
{
public:
	static constexpr int32 FewestTanks = 4;

	/**
	 * @brief The rule alone, for its unit test.
	 * @param Stage Stage now.
	 * @param Count Tanks of the side.
	 * @param Seconds How long the stage has lasted.
	 */
	static ECoopParisStormStage GetNext(ECoopParisStormStage Stage, const FCoopParisStormCount& Count, double Seconds);
	static const TCHAR* GetName(ECoopParisStormStage Stage);

	/** @return Whether the stage changed. */
	bool Step(const FCoopParisStormCount& Count, double Now);
	/** @brief The nest is dead, or it is another one. */
	void Reset(const FString& Nest, const FVector& Place, const FVector& Assembly, double Now);

	ECoopParisStormStage GetStage() const { return M_Stage; }
	const FString& GetNest() const { return M_Nest; }
	const FVector& GetPlace() const { return M_Place; }
	const FVector& GetAssembly() const { return M_Assembly; }
	bool GetIsOn() const { return not M_Nest.IsEmpty(); }

private:
	ECoopParisStormStage M_Stage = ECoopParisStormStage::Muster;
	FString M_Nest;
	FVector M_Place = FVector::ZeroVector;
	// In front of the nest, outside its cover.
	FVector M_Assembly = FVector::ZeroVector;
	double M_Since = 0.0;
};
