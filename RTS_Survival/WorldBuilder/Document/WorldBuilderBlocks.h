// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderStatement.h"

/**
 * An If/Then/Else in a list of actions. It stands there as one flat row of lines, so everything that walks over the
 * statements of a trigger also sees what is in it:
 *
 *     If, its conditions, Then, its actions, Else, its actions, End
 *
 * All four marks are always there, and an action between two marks can be the If of another one. A wait for conditions and
 * the loops stand there in the same way, with fewer marks:
 *
 *     Wait until, its conditions, End
 *     Repeat while, its conditions, Then, its actions, End
 *     Repeat a number of times, its actions, End; and so the loops without end and for each unit
 */
namespace WorldBuilderBlocks
{
	// More does not fit in the width of the trigger screen.
	inline constexpr int32 MaxDepth = 4;

	/** Between which marks a line stands. */
	enum class EArea : uint8
	{
		// In no block.
		Top,
		Conditions,
		Then,
		Else
	};

	/** Where a line stands. The marks Then, Else and End stand where their If stands. */
	struct FLinePlace
	{
		// The innermost If around the line, or INDEX_NONE.
		int32 Block = INDEX_NONE;
		EArea Area = EArea::Top;
		// How many of them are around it.
		int32 Depth = 0;
	};

	/** The lines of the marks of one block, in rising order. */
	struct FBlock
	{
		// Of the line that opens it, also when that is no If.
		int32 If = INDEX_NONE;
		// Right above the first action: the If itself for a loop without conditions, and the End for a wait.
		int32 Then = INDEX_NONE;
		// Right below the last action of Then: the End when there is no Else.
		int32 Else = INDEX_NONE;
		int32 End = INDEX_NONE;

		bool GetContains(const int32 Line) const { return Line >= If && Line <= End; }
	};

	/** Lines that belong together. */
	struct FLines
	{
		int32 First = INDEX_NONE;
		int32 Num = 0;
	};

	/** @return Whether the kind is the first line of a block: an If, a wait for conditions or a loop. */
	bool GetIsOpener(EWorldBuilderStatementKind Kind);
	/** @return Whether a block of this kind has conditions of its own. */
	bool GetHasConditions(EWorldBuilderStatementKind Opener);
	bool GetIsLoop(EWorldBuilderStatementKind Opener);
	/** @return Whether the kind is one of the marks of a block. */
	bool GetIsMark(EWorldBuilderStatementKind Kind);
	/** @return Whether the kind is a mark that goes where its If goes. */
	bool GetIsInnerMark(EWorldBuilderStatementKind Kind);
	/** @return The marks of a new block. */
	TArray<FWorldBuilderStatement> MakeEmpty(EWorldBuilderStatementKind Opener = EWorldBuilderStatementKind::IfBlock);
	/** @return The line that opens the innermost block around a line, or INDEX_NONE. A mark Then, Else or End is inside its own block. */
	int32 FindOuter(const TArray<FWorldBuilderStatement>& Actions, int32 Line);
	/** @param Outer FindOuter of the line. @return The first of the actions of that block that the line belongs to: in Then or in Else. */
	int32 FindFirstBeside(const TArray<FWorldBuilderStatement>& Actions, int32 Outer, int32 Line);
	/** @return The line that opens the innermost loop around a line, or INDEX_NONE. */
	int32 FindLoop(const TArray<FWorldBuilderStatement>& Actions, int32 Line);

	/**
	 * @return Whether every mark has its partners, conditions and actions stand in their own areas, and nothing is too
	 * deep. Only such lists get into a map: the file refuses others and the editor never makes them.
	 */
	bool GetIsRight(const TArray<FWorldBuilderStatement>& Actions);
	/** @return The place of each line of a list that is right; of any other list something harmless. */
	TArray<FLinePlace> ListPlaces(const TArray<FWorldBuilderStatement>& Actions);
	/**
	 * @param If The line of an If.
	 * @return Its marks. A mark that is missing counts as standing behind the list, so whoever jumps to one never goes back.
	 */
	FBlock Find(const TArray<FWorldBuilderStatement>& Actions, int32 If);
	/** @return The marks of the innermost If/Then/Else that has this line, also as one of its marks; empty when there is none. */
	FBlock FindAround(const TArray<FWorldBuilderStatement>& Actions, int32 Line);

	/** @return The line, or the whole If/Then/Else of an If; none for the other marks, which go where their If goes. */
	FLines ListTogether(const TArray<FWorldBuilderStatement>& Statements, int32 Line);
	/**
	 * @brief Finds where a new line goes when another one is chosen.
	 * @param Chosen An If means behind the whole If/Then/Else, and Then and Else mean the end of their actions. A loop without
	 * conditions has no Then, so its first line means the end of its actions.
	 * @param Role Of the new line.
	 * @return INDEX_NONE for a condition when no If or condition of an If is chosen.
	 */
	int32 FindLineForNew(const TArray<FWorldBuilderStatement>& Actions, int32 Chosen, EWorldBuilderStatementRole Role);
	/**
	 * @brief Moves lines one place up or down, also into and out of the If/Then/Else beside them. Conditions stay in their If.
	 * @param Lines From ListTogether.
	 * @param Step -1 or 1.
	 * @return Where the first of them is now, or INDEX_NONE when they cannot go further and nothing has changed.
	 */
	int32 Move(TArray<FWorldBuilderStatement>& Actions, const FLines& Lines, int32 Step);

	/** @return Whether the match looks at a line: it is on, and so is every If around it. Works for each list of a trigger. */
	bool GetIsLive(const TArray<FWorldBuilderStatement>& Statements, int32 Line);
	/** @return Whether two lines stand in Then and in Else of one If, so that a run only comes to one of them. */
	bool GetAreApart(const TArray<FWorldBuilderStatement>& Actions, int32 Line, int32 Other);
	/** @return Whether the match never gets to the line, because "Next round" or "Leave the loop" stands above it in the same block. */
	bool GetIsJumped(const TArray<FWorldBuilderStatement>& Actions, int32 Line);
	/** @return Whether an action that the match comes to ends the rounds of this loop early. */
	bool GetHasJump(const TArray<FWorldBuilderStatement>& Actions, int32 Loop);
	/** @return Whether the match does everything in this loop at least once when it comes there. */
	bool GetSurelyRepeats(const TArray<FWorldBuilderStatement>& Actions, int32 Loop);
	/** @return Whether the line runs for sure when the list runs: it is on and in no If/Then/Else. */
	bool GetIsSure(const TArray<FWorldBuilderStatement>& Statements, int32 Line);
}
