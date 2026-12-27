// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderTriggerEffects.h"

/**
 * @brief What the host of a co-op match tells both PCs about the actions that players see. Marks stay in the list for a
 * guest who comes back later; messages, flashes and camera moves leave it as soon as both PCs have had time to show them.
 */
class FWorldBuilderShownActions
{
public:
	// Long enough for a slow connection, short enough that nobody gets old messages.
	static constexpr double KeepSeconds = 10.0;
	// Of those that do not stay; more in so short a time cannot be read anyway.
	static constexpr int32 MaxPassing = 64;
	// The engine sends no list of more than 64 KB, neither on its way nor in memory; the other PC would get nothing new any more.
	static constexpr int32 MaxBytes = 48 * 1024;
	static constexpr int32 MaxActions = 900;

	/**
	 * @param Trigger Place of the trigger in the list of the map.
	 * @param Action FWorldBuilderTrigger::GetActionNumber.
	 * @param bStays Whether it still means something later (WorldBuilderTriggerEffects::GetStaysVisible).
	 * @param Seconds Time of the match.
	 * @param Numbers FWorldBuilderShownAction::Numbers.
	 * @param Words FWorldBuilderShownAction::Words.
	 * @param Results FWorldBuilderShownAction::Results.
	 * @param Topic WorldBuilderTriggerEffects::GetTopic; an action that stays takes the place of the earlier ones about the same.
	 */
	void Add(int32 Trigger, int32 Action, bool bStays, double Seconds, const TArray<int32>& Numbers = {},
	         const TArray<FString>& Words = {}, const TArray<float>& Results = {}, int32 Topic = INDEX_NONE);
	/**
	 * @brief Changes what comes with an action that stays, without showing it again: who reads the list later gets the new
	 * numbers. Does nothing for an action that is not in the list.
	 */
	void Refresh(int32 Trigger, int32 Action, const TArray<int32>& Numbers);
	/** The same for the last number only. */
	void RefreshLast(int32 Trigger, int32 Action, int32 Number);
	/** Drops what is old by now. @param Seconds Time of the match. */
	void ForgetOld(double Seconds);
	/** @return Oldest first. */
	const TArray<FWorldBuilderShownAction>& GetAll() const { return M_Actions; }

private:
	FWorldBuilderShownAction* FindStaying(int32 Trigger, int32 Action);
	/** @return The place of what an action that stays takes the place of; INDEX_NONE when it is the first. */
	int32 FindReplaced(int32 Trigger, int32 Action, const TArray<int32>& Numbers, int32 Topic) const;
	bool GetIsTooMuch() const;
	/** @return The place of what the players miss least: an effect, then the oldest message, then the oldest mark; not the newest action. */
	int32 FindLeastNeeded() const;
	void RemoveAt(int32 Index);

	TArray<FWorldBuilderShownAction> M_Actions;
	// In the same order: when it happened, or unset for what stays.
	TArray<TOptional<double>> M_PassingSince;
	// In the same order.
	TArray<int32> M_Topics;
	// For each action: whether it was a mark whose target is gone.
	TArray<bool> M_AreGone;
	int32 M_LastSerial = 0;
};

/**
 * @brief How far one PC has read that list. What the first list of the host holds is old for this PC, which has just come
 * into the match: of that it only gets the marks, however late the list arrives.
 */
class FWorldBuilderShownReader
{
public:
	/**
	 * @brief Finds what this PC has not shown yet; call it again and again.
	 * @param Actions The list of the host.
	 * @param bIsFromHost Whether the host has written anything yet; before that the list says nothing.
	 * @param Visitor Gets each new action, and whether it is an old one of which only the marks count.
	 */
	void Read(const TArray<FWorldBuilderShownAction>& Actions, bool bIsFromHost,
	          TFunctionRef<void(const FWorldBuilderShownAction& Shown, bool bIsOld)> Visitor);

private:
	int32 M_LastSerial = 0;
	bool bM_HasFirstList = false;
};
