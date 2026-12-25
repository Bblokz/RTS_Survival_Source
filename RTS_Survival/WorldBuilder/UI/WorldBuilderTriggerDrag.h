// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class FWorldBuilderTriggerEditor;
struct FWorldBuilderMission;

/** Which place of the list on the trigger screen belongs to the cursor, and what a drop there does. Knows no widgets. */
namespace WorldBuilderTriggerDrag
{
	enum class EKind : uint8
	{
		// A heading, note or gap, which cannot be dragged.
		Other,
		Trigger,
		Folder,
		Variable
	};

	/** Something in the list that can be dragged. */
	struct FItem
	{
		EKind Kind = EKind::Other;
		int32 Id = INDEX_NONE;
	};

	/** One row of the list, from its top. */
	struct FRow
	{
		FItem Item;
		// Triggers only: the folder that it is in, or INDEX_NONE.
		int32 FolderId = INDEX_NONE;
		float Top = 0.f;
		float Height = 0.f;

		float GetBottom() const { return Top + Height; }
	};

	enum class EPlace : uint8
	{
		None,
		Before,
		Behind,
		// Triggers only: the last one of the folder.
		End
	};

	/** Where the dragged thing would go. For a drop without a mouse only the first three count. */
	struct FTarget
	{
		EPlace Place = EPlace::None;
		// The trigger, folder or variable that it goes before or behind.
		int32 Id = INDEX_NONE;
		// Triggers only: the folder that it goes into, or INDEX_NONE for none. A drop reads it for End alone.
		int32 FolderId = INDEX_NONE;
		// What the list marks: a line between two rows, or a whole row when there is a height.
		float MarkTop = 0.f;
		float MarkHeight = 0.f;
	};

	/** @param Place Of the cursor, from the top of the first row. @param Rows From top to bottom, without gaps between them. */
	FTarget FindTarget(const TArray<FRow>& Rows, EKind Moved, float Place);

	/** @param Place Of the cursor in the visible part. @return Units per second that the list scrolls, negative for up. */
	float GetScrollSpeed(float Place, float ViewHeight);

	/**
	 * @brief Behind a line means before the next one in the whole map, also when a search hides that one.
	 * @param Mission That of the editor.
	 * @return Whether something changed.
	 */
	bool Drop(FWorldBuilderTriggerEditor& Editor, const FWorldBuilderMission& Mission, const FItem& Moved, const FTarget& Target);
}
