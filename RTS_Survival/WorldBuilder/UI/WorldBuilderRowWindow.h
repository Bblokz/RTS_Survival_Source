// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UScrollBox;
class UWidgetTree;

/**
 * @brief The rows of a list that can have thousands of them. A long list only makes the rows around the visible part, with
 * empty space for the others, so that it opens as fast as a short one. Give it the rows and call Build; call it again whenever GetNeedsBuild says so.
 */
class FWorldBuilderRowWindow
{
public:
	void Reset();
	/**
	 * @param Height Of the row, with the space above it. It must be right, or the list jumps while it scrolls.
	 * @param Add Adds exactly one widget to the scroll box; it runs again each time the row comes near.
	 */
	void AddRow(float Height, TFunction<void()> Add, bool bIsChosen = false);
	int32 GetCount() const { return M_Rows.Num(); }

	/** Makes the rows again, and keeps how far the list is scrolled. */
	void Build(UScrollBox& Body, UWidgetTree& Tree);
	/** @return Whether the list was scrolled to rows that are not there yet; then it needs Build. */
	bool GetNeedsBuild(const UScrollBox& Body) const;
	/** Scrolls as little as needed to bring the chosen row into view; may ask for Build. */
	void ShowChosen(UScrollBox& Body) const;

private:
	struct FRow
	{
		// From the top of the list.
		float Top = 0.f;
		TFunction<void()> Add;
	};

	/** @return The rows, as the first one and the one behind the last, that the visible part and as much around it need. */
	FIntPoint FindRange(float Offset, float ViewHeight, float Around) const;
	static float GetViewHeight(const UScrollBox& Body);

	TArray<FRow> M_Rows;
	float M_Height = 0.f;
	int32 M_Chosen = INDEX_NONE;
	FIntPoint M_Built = FIntPoint::ZeroValue;
};
