// Copyright (C) Bas Blokzijl - All rights reserved.

// The commands that put a trigger, folder or variable at another place of the list, for dragging.

#include "WorldBuilderTriggerEditor.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "WorldBuilderMissionEditor.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerEditorDrag"

namespace WorldBuilderTriggerPlacePrivate
{
	template <typename ItemType>
	int32 FindIndex(const TArray<ItemType>& Items, const int32 Id)
	{
		return Items.IndexOfByPredicate([Id](const ItemType& Item) { return Item.Id == Id; });
	}

	/** @return Whether the item would really move. @param BeforeId INDEX_NONE for the end. */
	template <typename ItemType>
	bool GetCanPlace(const TArray<ItemType>& Items, const int32 Id, const int32 BeforeId)
	{
		const int32 From = FindIndex(Items, Id);
		const int32 To = BeforeId == INDEX_NONE ? Items.Num() : FindIndex(Items, BeforeId);
		return From != INDEX_NONE && To != INDEX_NONE && To != From && To != From + 1;
	}

	/** Call it only when GetCanPlace allows it. */
	template <typename ItemType>
	void Place(TArray<ItemType>& Items, const int32 Id, const int32 BeforeId)
	{
		const int32 From = FindIndex(Items, Id);
		ItemType Moved = MoveTemp(Items[From]);
		Items.RemoveAt(From);
		const int32 To = BeforeId == INDEX_NONE ? Items.Num() : FindIndex(Items, BeforeId);
		Items.Insert(MoveTemp(Moved), To);
	}

	/** @return The id of the next trigger of the same folder, or INDEX_NONE for the last one. */
	int32 FindFollower(const TArray<FWorldBuilderTrigger>& Triggers, const int32 Id)
	{
		const int32 From = FindIndex(Triggers, Id);
		for (int32 Index = From + 1; From != INDEX_NONE && Index < Triggers.Num(); ++Index)
		{
			if (Triggers[Index].FolderId == Triggers[From].FolderId)
			{
				return Triggers[Index].Id;
			}
		}
		return INDEX_NONE;
	}

	bool GetCanPlaceTrigger(const FWorldBuilderMission& Mission, const int32 Id, const int32 FolderId, const int32 BeforeId)
	{
		const FWorldBuilderTrigger* const Moved = WorldBuilderTriggers::Find(Mission, Id);
		const bool bHasFolder = FolderId == INDEX_NONE || FindIndex(Mission.TriggerFolders, FolderId) != INDEX_NONE;
		if (not Moved || not bHasFolder)
		{
			return false;
		}
		const FWorldBuilderTrigger* const Before = WorldBuilderTriggers::Find(Mission, BeforeId);
		const bool bIsBeforeRight = BeforeId == INDEX_NONE || (BeforeId != Id && Before && Before->FolderId == FolderId);
		// Only the order within a folder shows, so another place in the whole array alone is no change.
		const bool bIsThere = Moved->FolderId == FolderId && FindFollower(Mission.Triggers, Id) == BeforeId;
		return bIsBeforeRight && not bIsThere;
	}

	/** Call it only when GetCanPlaceTrigger allows it. */
	void PlaceTrigger(TArray<FWorldBuilderTrigger>& Triggers, const int32 Id, const int32 FolderId, const int32 BeforeId)
	{
		const int32 From = FindIndex(Triggers, Id);
		FWorldBuilderTrigger Moved = MoveTemp(Triggers[From]);
		Triggers.RemoveAt(From);
		Moved.FolderId = FolderId;
		const int32 Last = Triggers.FindLastByPredicate([FolderId](const FWorldBuilderTrigger& Trigger)
		{
			return Trigger.FolderId == FolderId;
		});
		// The first trigger of a folder has nothing to stand behind.
		const int32 End = Last == INDEX_NONE ? From : Last + 1;
		Triggers.Insert(MoveTemp(Moved), BeforeId == INDEX_NONE ? End : FindIndex(Triggers, BeforeId));
	}
}

bool FWorldBuilderTriggerEditor::PlaceTrigger(const int32 Id, const int32 FolderId, const int32 BeforeId)
{
	if (not M_Document || not WorldBuilderTriggerPlacePrivate::GetCanPlaceTrigger(M_Document->Mission, Id, FolderId, BeforeId))
	{
		return false;
	}
	FinishEdit();
	M_MissionEditor->Edit(LOCTEXT("PlaceTrigger", "Move trigger"), [Id, FolderId, BeforeId](FWorldBuilderMission& Mission)
	{
		WorldBuilderTriggerPlacePrivate::PlaceTrigger(Mission.Triggers, Id, FolderId, BeforeId);
	});
	SelectTrigger(Id);
	return true;
}

bool FWorldBuilderTriggerEditor::PlaceFolder(const int32 Id, const int32 BeforeId)
{
	if (not M_Document || not WorldBuilderTriggerPlacePrivate::GetCanPlace(M_Document->Mission.TriggerFolders, Id, BeforeId))
	{
		return false;
	}
	FinishEdit();
	M_MissionEditor->Edit(LOCTEXT("PlaceFolder", "Move folder"), [Id, BeforeId](FWorldBuilderMission& Mission)
	{
		WorldBuilderTriggerPlacePrivate::Place(Mission.TriggerFolders, Id, BeforeId);
	});
	SelectFolder(Id);
	return true;
}

bool FWorldBuilderTriggerEditor::PlaceVariable(const int32 Id, const int32 BeforeId)
{
	if (not M_Document || not WorldBuilderTriggerPlacePrivate::GetCanPlace(M_Document->Mission.Variables, Id, BeforeId))
	{
		return false;
	}
	FinishEdit();
	M_MissionEditor->Edit(LOCTEXT("PlaceVariable", "Move variable"), [Id, BeforeId](FWorldBuilderMission& Mission)
	{
		WorldBuilderTriggerPlacePrivate::Place(Mission.Variables, Id, BeforeId);
	});
	SelectVariable(Id);
	return true;
}

#undef LOCTEXT_NAMESPACE
