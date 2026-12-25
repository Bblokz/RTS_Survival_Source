// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderAlike.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

FWorldBuilderAlikeKind WorldBuilderAlike::GetKind(const FWorldBuilderDocument& Document, const FWorldBuilderObject& Object)
{
	FWorldBuilderAlikeKind Kind;
	Kind.CatalogId = Object.CatalogId;
	// Two owners can be the same one on this kind of map.
	Kind.Owner = Object.Owner == EWorldBuilderOwner::None ? EWorldBuilderOwner::None
		             : WorldBuilderOwners::Fit(Object.Owner, Document.Header.Type);
	return Kind;
}

TArray<int32> WorldBuilderAlike::Find(const FWorldBuilderDocument& Document, const TSet<FWorldBuilderAlikeKind>& Kinds,
                                      const TFunctionRef<bool(const FWorldBuilderObject&)> GetCounts)
{
	TArray<int32> Keys;
	for (const FWorldBuilderObject& Object : Document.Objects)
	{
		if (Kinds.Contains(GetKind(Document, Object)) && GetCounts(Object))
		{
			Keys.Add(Object.Key);
		}
	}
	return Keys;
}

FWorldBuilderObject WorldBuilderAlike::MakeReplacement(const FWorldBuilderObject& Before, const FWorldBuilderCatalogEntry& Old,
                                                       const FWorldBuilderCatalogEntry& New, const FNewUnit& Unit,
                                                       const WorldBuilderMirror::FGetMiddle GetMiddle)
{
	FWorldBuilderObject After = Before;
	After.CatalogId = New.Id;
	const bool bHadOwner = Old.GetHasOwner() && Before.Owner != EWorldBuilderOwner::None;
	const EWorldBuilderOwner Owner = bHadOwner ? Before.Owner : Unit.Owner;
	After.Owner = New.GetHasOwner() ? Owner : EWorldBuilderOwner::None;
	After.bIsAirborne = New.GetIsAircraft() && (Old.GetIsAircraft() ? Before.bIsAirborne : Unit.bIsAirborne);
	if (New.GetHasOwner() && not Old.GetHasOwner())
	{
		// A tree that is sunk a little looks right; a tank falls through the ground.
		After.LiftCm = 0.f;
	}
	if (not New.bCanScale)
	{
		After.Scale = 1.f;
	}
	if (not New.GetCanShape())
	{
		After.Pitch = 0.f;
		After.Roll = 0.f;
		After.Stretch = FVector::OneVector;
	}
	After.LimitSize();
	After.Position += WorldBuilderMirror::GetFootMiddle(Before, GetMiddle) - WorldBuilderMirror::GetFootMiddle(After, GetMiddle);
	return After;
}

TSet<int32> WorldBuilderAlike::ListNamedKeys(const FWorldBuilderMission& Mission)
{
	TSet<int32> Keys;
	for (const FWorldBuilderObjective& Objective : Mission.Objectives)
	{
		Keys.Append(Objective.Targets);
	}
	for (const FWorldBuilderVariable& Variable : Mission.Variables)
	{
		if (Variable.StartKey != INDEX_NONE)
		{
			Keys.Add(Variable.StartKey);
		}
	}
	// The visitor may change the keys, so it gets a mission of its own.
	FWorldBuilderMission Copy = Mission;
	WorldBuilderTriggers::ForEachKey(Copy, [&Keys](const EWorldBuilderField Field, const int32& Key)
	{
		if (WorldBuilderFields::GetIsMapKey(Field))
		{
			Keys.Add(Key);
		}
	});
	return Keys;
}
