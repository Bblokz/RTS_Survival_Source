// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderShownActions.h"

#include "Algo/Count.h"

void FWorldBuilderShownActions::Add(const int32 Trigger, const int32 Action, const bool bStays, const double Seconds,
                                    const TArray<int32>& Numbers)
{
	ForgetOld(Seconds);
	if (bStays)
	{
		// The same mark again: only the last time counts, so the list never holds more than the map has lines.
		const int32 Earlier = M_Actions.IndexOfByPredicate([Trigger, Action](const FWorldBuilderShownAction& Each)
		{
			return Each.Trigger == Trigger && Each.Action == Action;
		});
		RemoveAt(Earlier);
	}
	const auto GetIsPassing = [](const TOptional<double>& Since) { return Since.IsSet(); };
	if (not bStays && static_cast<int32>(Algo::CountIf(M_PassingSince, GetIsPassing)) >= MaxPassing)
	{
		RemoveAt(M_PassingSince.IndexOfByPredicate(GetIsPassing));
	}
	FWorldBuilderShownAction& Shown = M_Actions.AddDefaulted_GetRef();
	Shown.Serial = ++M_LastSerial;
	Shown.Trigger = Trigger;
	Shown.Action = Action;
	Shown.Numbers = Numbers;
	M_PassingSince.Add(bStays ? TOptional<double>() : TOptional<double>(Seconds));
}

FWorldBuilderShownAction* FWorldBuilderShownActions::FindStaying(const int32 Trigger, const int32 Action)
{
	for (int32 Index = 0; Index < M_Actions.Num(); ++Index)
	{
		if (M_Actions[Index].Trigger == Trigger && M_Actions[Index].Action == Action && not M_PassingSince[Index].IsSet())
		{
			return &M_Actions[Index];
		}
	}
	return nullptr;
}

void FWorldBuilderShownActions::Refresh(const int32 Trigger, const int32 Action, const TArray<int32>& Numbers)
{
	if (FWorldBuilderShownAction* const Shown = FindStaying(Trigger, Action))
	{
		Shown->Numbers = Numbers;
	}
}

void FWorldBuilderShownActions::RefreshLast(const int32 Trigger, const int32 Action, const int32 Number)
{
	FWorldBuilderShownAction* const Shown = FindStaying(Trigger, Action);
	if (Shown && not Shown->Numbers.IsEmpty())
	{
		Shown->Numbers.Last() = Number;
	}
}

void FWorldBuilderShownActions::ForgetOld(const double Seconds)
{
	for (int32 Index = M_Actions.Num() - 1; Index >= 0; --Index)
	{
		if (M_PassingSince[Index].IsSet() && Seconds - M_PassingSince[Index].GetValue() > KeepSeconds)
		{
			RemoveAt(Index);
		}
	}
}

void FWorldBuilderShownActions::RemoveAt(const int32 Index)
{
	if (M_Actions.IsValidIndex(Index))
	{
		M_Actions.RemoveAt(Index);
		M_PassingSince.RemoveAt(Index);
	}
}

void FWorldBuilderShownReader::Read(const TArray<FWorldBuilderShownAction>& Actions, const bool bIsFromHost,
                                    const TFunctionRef<void(const FWorldBuilderShownAction& Shown, bool bIsOld)> Visitor)
{
	if (not bIsFromHost)
	{
		return;
	}
	const bool bIsOld = not bM_HasFirstList;
	bM_HasFirstList = true;
	for (const FWorldBuilderShownAction& Shown : Actions)
	{
		if (Shown.Serial > M_LastSerial)
		{
			M_LastSerial = Shown.Serial;
			Visitor(Shown, bIsOld);
		}
	}
}
