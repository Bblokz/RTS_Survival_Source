// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** Things of a map that only their place in a list tells apart: which one is it after undo or redo has changed the list? */
namespace WorldBuilderFollow
{
	/**
	 * @brief Finds the same thing in the list of after the change.
	 * @param Before The list in which the index was right.
	 * @param Now The list after the change.
	 * @param Index Of the chosen one; can be INDEX_NONE.
	 * @return Its index now, or INDEX_NONE when it is gone. In a list of the same length it can also have changed in its place.
	 */
	template <typename ElementType>
	int32 Find(const TArray<ElementType>& Before, const TArray<ElementType>& Now, const int32 Index)
	{
		if (not Before.IsValidIndex(Index))
		{
			return Now.IsValidIndex(Index) ? Index : INDEX_NONE;
		}
		int32 Changed = 0;
		for (int32 Place = 0; Now.Num() == Before.Num() && Place < Now.Num(); ++Place)
		{
			Changed += Now[Place] == Before[Place] ? 0 : 1;
		}
		constexpr int32 OnlyItself = 1;
		if (Changed == OnlyItself && not (Now[Index] == Before[Index]))
		{
			// The change was in the thing itself, also when another one is now what this one was.
			return Index;
		}
		int32 Nearest = INDEX_NONE;
		for (int32 Place = 0; Place < Now.Num(); ++Place)
		{
			const bool bIsNearer = Nearest == INDEX_NONE || FMath::Abs(Place - Index) < FMath::Abs(Nearest - Index);
			Nearest = bIsNearer && Now[Place] == Before[Index] ? Place : Nearest;
		}
		return Nearest == INDEX_NONE && Now.Num() == Before.Num() ? Index : Nearest;
	}
}
