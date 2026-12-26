// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
struct FCoopParisMap;
struct FMapTestDamageReport;

/**
 * @brief Balance numbers of the long test match: at which place and to which weapon each side loses its units, and which
 * units stay where they are after an order. Totals say who is losing; this says why.
 */
class FCoopParisLossWatch
{
public:
	void RecordDeath(const FCoopParisMap& Map, const FMapTestDamageReport& Report);
	/** Starts the clock of a unit that has just been told to go somewhere. */
	void RecordOrder(AActor& Unit, const FVector& Goal, double Seconds);
	/** Logs each unit once per order that has not started ten seconds after it. */
	void WatchOrders(double Seconds);
	void Report(double Seconds) const;

private:
	struct FOrder
	{
		FVector From = FVector::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		double GivenAt = 0.0;
	};

	int32 CountNear(const FVector& Place) const;

	// By "<side> <place>" and by "<side> <killer>".
	TMap<FString, int32> M_ByPlace;
	TMap<FString, int32> M_ByKiller;
	// Only orders whose start is still open.
	TMap<TWeakObjectPtr<AActor>, FOrder> M_Open;
	TSet<TWeakObjectPtr<AActor>> M_Ordered;
	int32 M_NotStarted = 0;
};

#endif
