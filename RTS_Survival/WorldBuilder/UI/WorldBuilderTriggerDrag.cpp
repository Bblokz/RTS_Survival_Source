// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerDrag.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerEditor.h"

namespace WorldBuilderTriggerDragPrivate
{
	using namespace WorldBuilderTriggerDrag;

	// Of the parts at the top and bottom of the list where it scrolls by itself.
	constexpr float EdgeHeight = 36.f;
	constexpr float FastestScroll = 900.f;

	const FRow* FindRow(const TArray<FRow>& Rows, const float Place)
	{
		return Rows.FindByPredicate([Place](const FRow& Row) { return Place >= Row.Top && Place < Row.GetBottom(); });
	}

	/** @return The folder that the row is a part of, or INDEX_NONE. */
	int32 GetFolder(const FRow& Row)
	{
		return Row.Item.Kind == EKind::Folder ? Row.Item.Id : Row.FolderId;
	}

	/** @return The place before or behind this part of the list, whichever is nearer. */
	FTarget MakeBeside(const FRow& Part, const float Place)
	{
		constexpr float Half = 0.5f;
		FTarget Target;
		Target.Place = Place < Part.Top + Part.Height * Half ? EPlace::Before : EPlace::Behind;
		Target.Id = Part.Item.Id;
		Target.FolderId = Part.FolderId;
		Target.MarkTop = Target.Place == EPlace::Before ? Part.Top : Part.GetBottom();
		return Target;
	}

	FTarget FindForTrigger(const TArray<FRow>& Rows, const float Place)
	{
		const FRow* const Under = FindRow(Rows, Place);
		if (Under && Under->Item.Kind == EKind::Trigger)
		{
			return MakeBeside(*Under, Place);
		}
		FTarget Target;
		if (Under && Under->Item.Kind == EKind::Folder)
		{
			Target.Place = EPlace::End;
			Target.FolderId = Under->Item.Id;
			Target.MarkTop = Under->Top;
			Target.MarkHeight = Under->Height;
			return Target;
		}
		const int32 Last = Rows.FindLastByPredicate([](const FRow& Row)
		{
			return Row.Item.Kind == EKind::Trigger || Row.Item.Kind == EKind::Folder;
		});
		if (not Rows.IsValidIndex(Last) || Place < Rows[Last].GetBottom())
		{
			return Target;
		}
		Target.Place = EPlace::End;
		Target.MarkTop = Rows[Last].GetBottom();
		return Target;
	}

	/** @return The line of a folder and those of its triggers as one row. */
	FRow MakeFolderBlock(const TArray<FRow>& Rows, const int32 FolderId)
	{
		FRow Block;
		Block.Item = {EKind::Folder, FolderId};
		for (const FRow& Row : Rows)
		{
			if (GetFolder(Row) != FolderId)
			{
				continue;
			}
			Block.Top = Block.Height > 0.f ? Block.Top : Row.Top;
			Block.Height += Row.Height;
		}
		return Block;
	}

	FTarget FindForFolder(const TArray<FRow>& Rows, const float Place)
	{
		const FRow* const Under = FindRow(Rows, Place);
		if (Under && GetFolder(*Under) != INDEX_NONE)
		{
			return MakeBeside(MakeFolderBlock(Rows, GetFolder(*Under)), Place);
		}
		const int32 Last = Rows.FindLastByPredicate([](const FRow& Row) { return GetFolder(Row) != INDEX_NONE; });
		const bool bIsBelow = Rows.IsValidIndex(Last) && Place >= Rows[Last].GetBottom();
		return bIsBelow ? MakeBeside(MakeFolderBlock(Rows, GetFolder(Rows[Last])), Place) : FTarget();
	}

	FTarget FindForVariable(const TArray<FRow>& Rows, const float Place)
	{
		const FRow* const Under = FindRow(Rows, Place);
		if (Under && Under->Item.Kind == EKind::Variable)
		{
			return MakeBeside(*Under, Place);
		}
		const int32 Last = Rows.FindLastByPredicate([](const FRow& Row) { return Row.Item.Kind == EKind::Variable; });
		const bool bIsBelow = Rows.IsValidIndex(Last) && Place >= Rows[Last].GetBottom();
		return bIsBelow ? MakeBeside(Rows[Last], Place) : FTarget();
	}

	/**
	 * @param GetCounts Whether an item is one of those that the list shows together.
	 * @return What the moved item goes before, INDEX_NONE for the end, or unset when the line of the target is gone.
	 */
	template <typename ItemType, typename PredicateType>
	TOptional<int32> FindBefore(const TArray<ItemType>& Items, const int32 MovedId, const FTarget& Target, const PredicateType& GetCounts)
	{
		const int32 Line = Items.IndexOfByPredicate([&Target](const ItemType& Item) { return Item.Id == Target.Id; });
		if (Line == INDEX_NONE)
		{
			return TOptional<int32>();
		}
		if (Target.Place == EPlace::Before)
		{
			return TOptional<int32>(Target.Id);
		}
		for (int32 Index = Line + 1; Index < Items.Num(); ++Index)
		{
			if (Items[Index].Id != MovedId && GetCounts(Items[Index]))
			{
				return TOptional<int32>(Items[Index].Id);
			}
		}
		return TOptional<int32>(static_cast<int32>(INDEX_NONE));
	}

	bool DropTrigger(FWorldBuilderTriggerEditor& Editor, const FWorldBuilderMission& Mission, const int32 Id, const FTarget& Target)
	{
		if (Target.Place == EPlace::End)
		{
			return Editor.PlaceTrigger(Id, Target.FolderId, INDEX_NONE);
		}
		const FWorldBuilderTrigger* const Line = WorldBuilderTriggers::Find(Mission, Target.Id);
		const int32 FolderId = Line ? Line->FolderId : INDEX_NONE;
		const TOptional<int32> Before = FindBefore(Mission.Triggers, Id, Target, [FolderId](const FWorldBuilderTrigger& Trigger)
		{
			return Trigger.FolderId == FolderId;
		});
		return Before.IsSet() && Editor.PlaceTrigger(Id, FolderId, Before.GetValue());
	}

	bool DropFolder(FWorldBuilderTriggerEditor& Editor, const FWorldBuilderMission& Mission, const int32 Id, const FTarget& Target)
	{
		const TOptional<int32> Before = FindBefore(Mission.TriggerFolders, Id, Target, [](const FWorldBuilderTriggerFolder&) { return true; });
		return Before.IsSet() && Editor.PlaceFolder(Id, Before.GetValue());
	}

	bool DropVariable(FWorldBuilderTriggerEditor& Editor, const FWorldBuilderMission& Mission, const int32 Id, const FTarget& Target)
	{
		const TOptional<int32> Before = FindBefore(Mission.Variables, Id, Target, [](const FWorldBuilderVariable&) { return true; });
		return Before.IsSet() && Editor.PlaceVariable(Id, Before.GetValue());
	}
}

WorldBuilderTriggerDrag::FTarget WorldBuilderTriggerDrag::FindTarget(const TArray<FRow>& Rows, const EKind Moved, const float Place)
{
	switch (Moved)
	{
	case EKind::Trigger: return WorldBuilderTriggerDragPrivate::FindForTrigger(Rows, Place);
	case EKind::Folder: return WorldBuilderTriggerDragPrivate::FindForFolder(Rows, Place);
	case EKind::Variable: return WorldBuilderTriggerDragPrivate::FindForVariable(Rows, Place);
	default: return FTarget();
	}
}

float WorldBuilderTriggerDrag::GetScrollSpeed(const float Place, const float ViewHeight)
{
	using namespace WorldBuilderTriggerDragPrivate;
	const float Above = EdgeHeight - Place;
	const float Below = Place - (ViewHeight - EdgeHeight);
	if (ViewHeight <= EdgeHeight * 2.f || FMath::Max(Above, Below) <= 0.f)
	{
		return 0.f;
	}
	// Faster the further the cursor is over the edge.
	const float Share = FMath::Min(FMath::Max(Above, Below) / EdgeHeight, 1.f);
	return Above > 0.f ? -FastestScroll * Share : FastestScroll * Share;
}

bool WorldBuilderTriggerDrag::Drop(FWorldBuilderTriggerEditor& Editor, const FWorldBuilderMission& Mission, const FItem& Moved,
                                   const FTarget& Target)
{
	if (Target.Place == EPlace::None)
	{
		return false;
	}
	switch (Moved.Kind)
	{
	case EKind::Trigger: return WorldBuilderTriggerDragPrivate::DropTrigger(Editor, Mission, Moved.Id, Target);
	case EKind::Folder: return WorldBuilderTriggerDragPrivate::DropFolder(Editor, Mission, Moved.Id, Target);
	case EKind::Variable: return WorldBuilderTriggerDragPrivate::DropVariable(Editor, Mission, Moved.Id, Target);
	default: return false;
	}
}
