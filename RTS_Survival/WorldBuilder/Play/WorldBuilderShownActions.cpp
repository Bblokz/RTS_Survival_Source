// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderShownActions.h"

#include "Algo/Accumulate.h"
#include "Algo/Count.h"

namespace WorldBuilderShownActionsPrivate
{
	/** @return The key of the point that a mark is about; INDEX_NONE for anything else that stays. */
	int32 GetPoint(const TArray<int32>& Numbers)
	{
		// X, Y and the key.
		constexpr int32 NumbersOfPoint = 3;
		return Numbers.Num() == NumbersOfPoint ? Numbers.Last() : INDEX_NONE;
	}

	/** @return At least what the action takes on its way to the other PC. */
	int32 CountBytes(const FWorldBuilderShownAction& Shown)
	{
		// The three plain numbers and the length of each list, with what the engine adds to tell them apart.
		constexpr int32 PlainBytes = 48;
		constexpr int32 BytesOfNumber = 6;
		constexpr int32 BytesOfLetter = 2;
		constexpr int32 BytesOfWord = 8;
		int32 Bytes = PlainBytes + (Shown.Numbers.Num() + Shown.Results.Num()) * BytesOfNumber;
		for (const FString& Word : Shown.Words)
		{
			Bytes += BytesOfWord + Word.Len() * BytesOfLetter;
		}
		return Bytes;
	}
}

void FWorldBuilderShownActions::Add(const int32 Trigger, const int32 Action, const bool bStays, const double Seconds,
                                    const TArray<int32>& Numbers, const TArray<FString>& Words, const TArray<float>& Results,
                                    const int32 Topic)
{
	ForgetOld(Seconds);
	if (bStays)
	{
		RemoveAt(FindReplaced(Trigger, Action, Numbers, Topic));
	}
	FWorldBuilderShownAction& Shown = M_Actions.AddDefaulted_GetRef();
	Shown.Serial = ++M_LastSerial;
	Shown.Trigger = Trigger;
	Shown.Action = Action;
	Shown.Numbers = Numbers;
	Shown.Words = Words;
	Shown.Results = Results;
	M_PassingSince.Add(bStays ? TOptional<double>() : TOptional<double>(Seconds));
	M_Topics.Add(Topic);
	M_AreGone.Add(false);
	while (M_Actions.Num() > 1 && GetIsTooMuch())
	{
		RemoveAt(FindLeastNeeded());
	}
}

int32 FWorldBuilderShownActions::FindReplaced(const int32 Trigger, const int32 Action, const TArray<int32>& Numbers,
                                              const int32 Topic) const
{
	using namespace WorldBuilderShownActionsPrivate;
	if (Topic != INDEX_NONE)
	{
		return M_Topics.Find(Topic);
	}
	const int32 Point = GetPoint(Numbers);
	for (int32 Index = 0; Index < M_Actions.Num(); ++Index)
	{
		const FWorldBuilderShownAction& Each = M_Actions[Index];
		const int32 PointOfEach = GetPoint(Each.Numbers);
		// A point has one mark, whichever line put it there or took it away; one line can mark many points.
		const bool bIsSame = Point == INDEX_NONE ? Each.Trigger == Trigger && Each.Action == Action : Point == PointOfEach;
		if (bIsSame && (Point != INDEX_NONE || PointOfEach == INDEX_NONE) && not M_PassingSince[Index].IsSet())
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool FWorldBuilderShownActions::GetIsTooMuch() const
{
	const auto GetIsPassing = [](const TOptional<double>& Since) { return Since.IsSet(); };
	return M_Actions.Num() > MaxActions || static_cast<int32>(Algo::CountIf(M_PassingSince, GetIsPassing)) > MaxPassing
		|| Algo::TransformAccumulate(M_Actions, &WorldBuilderShownActionsPrivate::CountBytes, 0) > MaxBytes;
}

int32 FWorldBuilderShownActions::FindLeastNeeded() const
{
	int32 OldestPassing = INDEX_NONE;
	for (int32 Index = 0; Index < M_Actions.Num() - 1; ++Index)
	{
		if (not M_PassingSince[Index].IsSet())
		{
			continue;
		}
		if (not M_Actions[Index].Numbers.IsEmpty())
		{
			// An effect at a place; what has none is a text, a voice or a film.
			return Index;
		}
		OldestPassing = OldestPassing == INDEX_NONE ? Index : OldestPassing;
	}
	// A mark whose target is gone shows nothing any more, unlike the music that plays since long before.
	return OldestPassing == INDEX_NONE ? FMath::Max(M_AreGone.Find(true), 0) : OldestPassing;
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
		M_AreGone[static_cast<int32>(Shown - M_Actions.GetData())] = Numbers.IsEmpty();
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
		M_Topics.RemoveAt(Index);
		M_AreGone.RemoveAt(Index);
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
