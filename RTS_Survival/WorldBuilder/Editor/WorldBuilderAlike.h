// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwner.h"
#include "WorldBuilderMirror.h"

struct FWorldBuilderCatalogEntry;
struct FWorldBuilderDocument;
struct FWorldBuilderMission;
struct FWorldBuilderObject;

/** What makes two objects on the map the same to the player: the kind of thing and, for units and buildings, the owner. */
struct FWorldBuilderAlikeKind
{
	FName CatalogId;
	EWorldBuilderOwner Owner = EWorldBuilderOwner::None;

	bool operator==(const FWorldBuilderAlikeKind& Other) const = default;
	friend uint32 GetTypeHash(const FWorldBuilderAlikeKind& Kind)
	{
		return HashCombine(GetTypeHash(Kind.CatalogId), GetTypeHash(Kind.Owner));
	}
};

/** Finding objects that are the same, and turning objects into others. */
namespace WorldBuilderAlike
{
	FWorldBuilderAlikeKind GetKind(const FWorldBuilderDocument& Document, const FWorldBuilderObject& Object);

	/**
	 * @brief Finds everything on the map of the same kinds.
	 * @param Kinds What to look for.
	 * @param GetCounts Only asked about objects of these kinds; false leaves one out, such as a hidden one.
	 * @return Their keys.
	 */
	TArray<int32> Find(const FWorldBuilderDocument& Document, const TSet<FWorldBuilderAlikeKind>& Kinds,
	                   TFunctionRef<bool(const FWorldBuilderObject&)> GetCounts);

	/** What an object that nobody owns gets when it becomes a unit. */
	struct FNewUnit
	{
		EWorldBuilderOwner Owner = EWorldBuilderOwner::Player1;
		bool bIsAirborne = false;
	};

	/**
	 * @brief Makes another object at the place of one that is on the map. It has the same key, so what an objective or a
	 * trigger says about the old object goes for the new one.
	 * @param Before The object on the map.
	 * @param Old Its entry in the catalog.
	 * @param New What it becomes.
	 * @param Unit Only used when the old object had no owner and the new one needs one.
	 * @param GetMiddle Middle of the footprint of a catalog object from its pivot; the middle stays where it is.
	 */
	FWorldBuilderObject MakeReplacement(const FWorldBuilderObject& Before, const FWorldBuilderCatalogEntry& Old,
	                                    const FWorldBuilderCatalogEntry& New, const FNewUnit& Unit,
	                                    WorldBuilderMirror::FGetMiddle GetMiddle);

	/** @return The keys of everything that objectives and triggers name. */
	TSet<int32> ListNamedKeys(const FWorldBuilderMission& Mission);
}
