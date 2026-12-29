// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/ScriptDelegateFwd.h"

class AActor;
class UWorld;

/**
 * @brief The only place where the mission touches the C++ of the Purple Death. Without that code, or without its actors
 * on the map, every call does nothing and the mission plays as before.
 */
namespace VelbertDeathLink
{
	/** @brief Lights or puts out a basket; it goes out by itself. @return False when there is no such basket. */
	bool SetBasketLit(AActor* Basket, bool bIsLit);
	/** @brief Once per salvo, when its first shell lands. */
	void NoteSalvo(const UWorld& World, const FVector& Centre);
	/** @brief Lets every growth die and locks the baskets, so that the column has a dry road. */
	void EndAll(const UWorld& World);
	/** @brief Tells the listener when the Purple Death comes free for the first time. */
	void ListenToFreed(const UWorld& World, const FScriptDelegate& Listener);
	void StopListening(const UWorld& World, const FScriptDelegate& Listener);
}
