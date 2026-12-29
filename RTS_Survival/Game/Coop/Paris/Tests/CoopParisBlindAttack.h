// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class ASupplyPoint;
class UWorld;

/**
 * @brief For the long test match (-ParisBlindAttack): one attack on a crown whose orders all end inside the circle, but where no
 * defender can be seen. Units get their order once and are then left alone. It shows whether they still clear the flag, because
 * a player sees only that his group stands there. Logs RTS_PARIS_BLIND.
 */
class FCoopParisBlindAttack
{
public:
	/** @return Whether the command line asks for the attack and it has neither begun nor been given up. */
	bool GetIsWanted() const;
	/** @return Whether the attack runs and this unit belongs to it, so that nobody else gives it orders. */
	bool Owns(const AActor& Unit) const;
	/** @brief Sends the group, or gives up after a while if too much of the circle is in sight of the defenders. */
	void TryBegin(const UWorld& World, const ASupplyPoint& Point, ECoopParisCrown Crown, const TArray<AActor*>& Units, double Seconds);
	void Step(const UWorld& World, double Seconds);

private:
	enum class EStage : uint8
	{
		Waits,
		Runs,
		Over
	};

	struct FCount
	{
		int32 Alive = 0;
		int32 Free = 0;
		int32 Inside = 0;
		int32 Seeing = 0;
	};

	/** @return Walkable places inside the circle, apart from each other, from which no defender can be shot at. */
	static TArray<FVector> FindHiddenPlaces(const UWorld& World, const ASupplyPoint& Point, const TArray<AActor*>& Defenders, uint8 Player);
	/** @return Every Soviet soldier and vehicle at the crown. */
	static TArray<AActor*> FindDefenders(const UWorld& World, const ASupplyPoint& Point);
	static bool GetSees(const UWorld& World, const FVector& From, const AActor& Defender, uint8 Player);
	FCount CountUnits(const UWorld& World, const ASupplyPoint& Point, const TArray<AActor*>& Defenders) const;
	/** @return Why the attack is over; empty while it runs. */
	FString FindEnd(const ASupplyPoint& Point, const FCount& Count, double Seconds);

	EStage M_Stage = EStage::Waits;
	ECoopParisCrown M_Crown = ECoopParisCrown::Arc;
	TWeakObjectPtr<const ASupplyPoint> M_Point;
	TArray<TWeakObjectPtr<AActor>> M_Units;
	uint8 M_Player = 0;
	double M_FirstTryAt = 0.0;
	double M_StartedAt = 0.0;
	double M_NextLook = 0.0;
	// Since when every living unit has nothing left to do; zero while one is busy.
	double M_IdleSince = 0.0;
};

#endif
