// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderStartOwners.h"

#include "WorldBuilderHistory.h"

namespace WorldBuilderStartOwnersPrivate
{
	void ChangeOwners(FWorldBuilderDocument& Document, const TFunctionRef<EWorldBuilderOwner(EWorldBuilderOwner)> GetNew,
	                  FWorldBuilderEdit& OutEdit)
	{
		for (FWorldBuilderObject& Object : Document.Objects)
		{
			// Of a map that was another kind before: who it belongs to now is what the player sees.
			const EWorldBuilderOwner Now = WorldBuilderOwners::Fit(Object.Owner, Document.Header.Type);
			const EWorldBuilderOwner Owner = GetNew(Now);
			if (Owner == Now)
			{
				continue;
			}
			const FWorldBuilderObject Before = Object;
			Object.Owner = Owner;
			OutEdit.Objects.Add({Before, Object});
		}
	}

	/** The forces of the two players of a co-op map also stay at the base where they are. */
	void SwapForces(FWorldBuilderDocument& Document, FWorldBuilderEdit& OutEdit)
	{
		TArray<FWorldBuilderGroup>& Groups = Document.Mission.Groups;
		const bool bHasForces = Groups.ContainsByPredicate([](const FWorldBuilderGroup& Group) { return Group.GetIsOwn(); });
		if (Document.Header.Type != EWorldBuilderMapType::Coop || not bHasForces)
		{
			return;
		}
		OutEdit.MissionBefore = Document.Mission;
		for (FWorldBuilderGroup& Group : Groups)
		{
			Group.bForSecondPlayer = Group.GetIsOwn() ? not Group.bForSecondPlayer : Group.bForSecondPlayer;
		}
		OutEdit.MissionAfter = Document.Mission;
	}

	EWorldBuilderOwner GetPlayer(const int32 Start)
	{
		return static_cast<EWorldBuilderOwner>(static_cast<int32>(EWorldBuilderOwner::Player1) + Start);
	}
}

void WorldBuilderStartOwners::RemoveStart(FWorldBuilderDocument& Document, const int32 Start, FWorldBuilderEdit& OutEdit)
{
	using namespace WorldBuilderStartOwnersPrivate;
	TArray<FWorldBuilderStart>& Starts = Document.Header.Starts;
	if (not Starts.IsValidIndex(Start))
	{
		return;
	}
	const int32 Last = Starts.Num() - 1;
	Starts.RemoveAt(Start);
	if (Document.Header.Type != EWorldBuilderMapType::Skirmish)
	{
		// The other kinds know who somebody is, not only a number.
		return;
	}
	ChangeOwners(Document, [Start, Last](const EWorldBuilderOwner Owner)
	{
		const int32 Own = WorldBuilderOwners::GetStart(Owner);
		if (Own == INDEX_NONE || Own < Start || Own > Last)
		{
			return Owner;
		}
		return GetPlayer(Own == Start ? Last : Own - 1);
	}, OutEdit);
}

void WorldBuilderStartOwners::SwapStarts(FWorldBuilderDocument& Document, const int32 First, const int32 Second,
                                         FWorldBuilderEdit& OutEdit)
{
	using namespace WorldBuilderStartOwnersPrivate;
	Document.Header.Starts.Swap(First, Second);
	const EWorldBuilderOwner FirstOwner = WorldBuilderOwners::GetStartOwner(First, Document.Header.Type);
	const EWorldBuilderOwner SecondOwner = WorldBuilderOwners::GetStartOwner(Second, Document.Header.Type);
	if (not WorldBuilderOwners::GetIsPlayer(FirstOwner) || not WorldBuilderOwners::GetIsPlayer(SecondOwner))
	{
		return;
	}
	ChangeOwners(Document, [FirstOwner, SecondOwner](const EWorldBuilderOwner Owner)
	{
		if (Owner == FirstOwner)
		{
			return SecondOwner;
		}
		return Owner == SecondOwner ? FirstOwner : Owner;
	}, OutEdit);
	SwapForces(Document, OutEdit);
}
