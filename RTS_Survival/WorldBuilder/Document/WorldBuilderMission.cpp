// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMission.h"

#include "Algo/AnyOf.h"
#include "WorldBuilderBlocks.h"
#include "WorldBuilderObjectiveTrigger.h"
#include "WorldBuilderTextCut.h"

int32 FWorldBuilderGroup::GetUnitCount() const
{
	int32 Total = 0;
	for (const FWorldBuilderUnits& Kind : Units)
	{
		Total += Kind.Count;
	}
	return Total;
}

bool FWorldBuilderGroup::GetUsesPoint(const int32 PlacedKey) const
{
	return PointKey == PlacedKey
		|| Route.ContainsByPredicate([PlacedKey](const FWorldBuilderStop& Stop) { return Stop.PointKey == PlacedKey; });
}

bool FWorldBuilderGroup::GetHasGoal() const
{
	switch (Type)
	{
	case EWorldBuilderGroupType::Patrol: return Route.Num() >= WorldBuilderMissionLimits::MinPatrolPoints;
	case EWorldBuilderGroupType::AttackWave: return bGoToPlayerBase || not Route.IsEmpty();
	default: return true;
	}
}

bool FWorldBuilderGroup::GetHasWay() const
{
	const bool bGoesToBase = Type == EWorldBuilderGroupType::AttackWave && bGoToPlayerBase;
	return GetHasRoute() && (bGoesToBase || Route.ContainsByPredicate([this](const FWorldBuilderStop& Stop)
	{
		return FVector2D::Distance(Position, Stop.Position) > WorldBuilderMissionLimits::MinWayCm;
	}));
}

bool FWorldBuilderGroup::GetFitsObjective(const EWorldBuilderObjectiveKind Kind) const
{
	return GetCanBeTarget() && GetIsOwn() == (Kind == EWorldBuilderObjectiveKind::Protect);
}

void FWorldBuilderGroup::ForEachPlace(const TFunctionRef<void(FVector2D& Position, int32& PointKey)> Visitor)
{
	Visitor(Position, PointKey);
	for (FWorldBuilderStop& Stop : Route)
	{
		Visitor(Stop.Position, Stop.PointKey);
	}
}

bool FWorldBuilderObjective::operator==(const FWorldBuilderObjective& Other) const
{
	// The engine compares strings without looking at capitals.
	return Title.Equals(Other.Title, ESearchCase::CaseSensitive) && Kind == Other.Kind && Targets == Other.Targets
		&& PointKey == Other.PointKey && Minutes == Other.Minutes && bIsBonus == Other.bIsBonus
		&& Description.Equals(Other.Description, ESearchCase::CaseSensitive);
}

bool FWorldBuilderObjective::GetNeedsTargets() const
{
	return Kind == EWorldBuilderObjectiveKind::Destroy || Kind == EWorldBuilderObjectiveKind::Protect;
}

bool FWorldBuilderObjective::GetNeedsRegion() const
{
	return Kind == EWorldBuilderObjectiveKind::Reach || Kind == EWorldBuilderObjectiveKind::Hold;
}

bool FWorldBuilderObjective::GetHasTime() const
{
	return Kind == EWorldBuilderObjectiveKind::Survive || Kind == EWorldBuilderObjectiveKind::Hold
		|| Kind == EWorldBuilderObjectiveKind::Protect;
}

bool FWorldBuilderPlayerRules::GetIsBlocked(const EWorldBuilderUnitKind Kind) const
{
	return (BlockedKinds & (1 << static_cast<uint8>(Kind))) != 0;
}

void FWorldBuilderPlayerRules::SetIsBlocked(const EWorldBuilderUnitKind Kind, const bool bIsBlocked)
{
	const uint8 Bit = static_cast<uint8>(1 << static_cast<uint8>(Kind));
	BlockedKinds = static_cast<uint8>(bIsBlocked ? BlockedKinds | Bit : BlockedKinds & ~Bit);
}

bool FWorldBuilderPoint::GetContains(const FVector2D& Place) const
{
	const FVector2D Offset = Place - Position;
	switch (Shape)
	{
	case EWorldBuilderRegionShape::Circle:
		return Offset.Size() <= HalfSize.X;
	case EWorldBuilderRegionShape::Box:
		return FMath::Abs(Offset.X) <= HalfSize.X && FMath::Abs(Offset.Y) <= HalfSize.Y;
	default:
		return false;
	}
}

bool FWorldBuilderPoint::operator==(const FWorldBuilderPoint& Other) const
{
	return Key == Other.Key && Position == Other.Position && Shape == Other.Shape && HalfSize == Other.HalfSize
		&& Name.Equals(Other.Name, ESearchCase::CaseSensitive);
}

FWorldBuilderGroup* FWorldBuilderMission::FindGroup(const int32 Key)
{
	return Groups.FindByPredicate([Key](const FWorldBuilderGroup& Group) { return Group.Key == Key; });
}

const FWorldBuilderGroup* FWorldBuilderMission::FindGroup(const int32 Key) const
{
	return Groups.FindByPredicate([Key](const FWorldBuilderGroup& Group) { return Group.Key == Key; });
}

FWorldBuilderPoint* FWorldBuilderMission::FindPoint(const int32 Key)
{
	return Points.FindByPredicate([Key](const FWorldBuilderPoint& Point) { return Point.Key == Key; });
}

const FWorldBuilderPoint* FWorldBuilderMission::FindPoint(const int32 Key) const
{
	return Points.FindByPredicate([Key](const FWorldBuilderPoint& Point) { return Point.Key == Key; });
}

const FWorldBuilderPoint* FWorldBuilderMission::FindRegion(const int32 Key) const
{
	const FWorldBuilderPoint* const Point = FindPoint(Key);
	return Point && Point->GetIsRegion() ? Point : nullptr;
}

const FWorldBuilderPoint* FWorldBuilderMission::FindRegionAt(const FVector2D& Place) const
{
	const FWorldBuilderPoint* Smallest = nullptr;
	for (const FWorldBuilderPoint& Point : Points)
	{
		const auto GetSize = [](const FWorldBuilderPoint& Region) { return Region.HalfSize.X * Region.HalfSize.Y; };
		const bool bIsUnder = Point.GetIsRegion() && Point.GetContains(Place);
		Smallest = bIsUnder && (not Smallest || GetSize(Point) < GetSize(*Smallest)) ? &Point : Smallest;
	}
	return Smallest;
}

bool FWorldBuilderMission::GetIsProtected(const int32 Key) const
{
	return Objectives.ContainsByPredicate([Key](const FWorldBuilderObjective& Objective)
	{
		return Objective.Kind == EWorldBuilderObjectiveKind::Protect && Objective.Targets.Contains(Key);
	});
}

bool FWorldBuilderMission::GetCanBeWon() const
{
	for (int32 Index = 0; Index < Objectives.Num(); ++Index)
	{
		const auto GetCompletes = [Index](const FWorldBuilderStatement& Action)
		{
			return Action.Kind == EWorldBuilderStatementKind::CompleteObjective && Action.Objective == Index;
		};
		if (not Objectives[Index].bIsBonus && (Objectives[Index].GetCanBeDone() || GetHasLiveAction(GetCompletes)))
		{
			return true;
		}
	}
	return false;
}

bool FWorldBuilderMission::GetIsWonByTrigger() const
{
	return GetHasLiveAction([](const FWorldBuilderStatement& Action) { return Action.Kind == EWorldBuilderStatementKind::WinMatch; });
}

bool FWorldBuilderMission::GetHasLiveAction(const TFunctionRef<bool(const FWorldBuilderStatement&)> GetFits) const
{
	const auto GetHasOne = [&GetFits](const TArray<FWorldBuilderStatement>& Actions)
	{
		for (int32 Line = 0; Line < Actions.Num(); ++Line)
		{
			if (GetFits(Actions[Line]) && WorldBuilderBlocks::GetIsLive(Actions, Line))
			{
				return true;
			}
		}
		return false;
	};
	return Triggers.ContainsByPredicate([&GetHasOne](const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.bIsEnabled && Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&](const FWorldBuilderStatementList& List)
		{
			return List.Role == EWorldBuilderStatementRole::Action && GetHasOne(Trigger.GetStatements(List.Role, List.Part));
		});
	});
}

bool FWorldBuilderMission::GetHasForceIn(const FWorldBuilderPoint& Region,
                                         const TFunctionRef<bool(const FWorldBuilderGroup&)> GetIsAsked) const
{
	return Groups.ContainsByPredicate([this, &Region, &GetIsAsked](const FWorldBuilderGroup& Group)
	{
		return GetIsAsked(Group) && not Group.Units.IsEmpty() && WorldBuilderTriggers::GetStandsAtStart(*this, Group)
			&& Region.GetContains(Group.Position);
	});
}

void FWorldBuilderMission::ReplacePoint(const int32 OldKey, const int32 NewKey)
{
	const auto Replace = [OldKey, NewKey](int32& Key) { Key = Key == OldKey ? NewKey : Key; };
	for (FWorldBuilderGroup& Group : Groups)
	{
		Group.ForEachPlace([&Replace](FVector2D&, int32& PointKey) { Replace(PointKey); });
	}
	for (FWorldBuilderObjective& Objective : Objectives)
	{
		Replace(Objective.PointKey);
	}
	WorldBuilderTriggers::ForEachKey(*this, [&Replace](const EWorldBuilderField Field, int32& Key)
	{
		if (WorldBuilderFields::GetIsMapKey(Field) && not WorldBuilderFields::GetIsOfMatch(Field, Key))
		{
			Replace(Key);
		}
	});
}

void FWorldBuilderMission::FollowPoints()
{
	for (FWorldBuilderObjective& Objective : Objectives)
	{
		Objective.PointKey = FindRegion(Objective.PointKey) ? Objective.PointKey : INDEX_NONE;
	}
	WorldBuilderTriggers::ForgetMissing(*this);
	WorldBuilderObjectiveTriggers::KeepRight(*this);
	for (FWorldBuilderGroup& Group : Groups)
	{
		Group.ForEachPlace([this](FVector2D& Position, int32& PointKey)
		{
			const FWorldBuilderPoint* const Point = FindPoint(PointKey);
			PointKey = Point ? PointKey : INDEX_NONE;
			Position = Point ? Point->Position : Position;
		});
	}
}

FString FWorldBuilderMission::MakePointName(const FString& Wanted) const
{
	const auto GetIsTaken = [this](const FString& Name)
	{
		return Points.ContainsByPredicate([&Name](const FWorldBuilderPoint& Point) { return Point.Name == Name; });
	};
	if (not GetIsTaken(Wanted))
	{
		return Wanted;
	}
	// "Bridge 2" goes on as "Bridge 3", not as "Bridge 2 2". Behind "Height 102.5" there comes a new number.
	FString Base = Wanted;
	int32 First = 2;
	int32 LastSpace = INDEX_NONE;
	const FString End = Wanted.FindLastChar(TEXT(' '), LastSpace) ? Wanted.Mid(LastSpace + 1) : FString();
	constexpr int32 MostDigits = 6;
	const bool bHasNumber = not End.IsEmpty() && End.Len() <= MostDigits && not Algo::AnyOf(End, [](const TCHAR Sign)
	{
		return Sign < TEXT('0') || Sign > TEXT('9');
	});
	if (bHasNumber)
	{
		Base = Wanted.Left(LastSpace);
		First = FCString::Atoi(*End) + 1;
	}
	// One more try than there are points always finds a free number.
	for (int32 Number = First; Number <= First + Points.Num(); ++Number)
	{
		const FString Tail = FString::Printf(TEXT(" %d"), Number);
		const FString Name = WorldBuilderTextCut::Left(Base, WorldBuilderMissionLimits::MaxPointNameLength - Tail.Len()) + Tail;
		if (not GetIsTaken(Name))
		{
			return Name;
		}
	}
	return Wanted;
}

void FWorldBuilderMission::ReplaceTarget(const int32 OldKey, const int32 NewKey)
{
	for (FWorldBuilderObjective& Objective : Objectives)
	{
		if (Objective.Targets.Remove(OldKey) > 0)
		{
			Objective.Targets.AddUnique(NewKey);
		}
	}
	WorldBuilderTriggers::ForEachKey(*this, [OldKey, NewKey](const EWorldBuilderField Field, int32& Key)
	{
		Key = WorldBuilderFields::GetIsMapKey(Field) && Key == OldKey ? NewKey : Key;
	});
}

void FWorldBuilderMission::DropTargets(const TSet<int32>& Keys)
{
	if (Keys.IsEmpty())
	{
		return;
	}
	for (FWorldBuilderVariable& Variable : Variables)
	{
		Variable.StartKey = Keys.Contains(Variable.StartKey) ? INDEX_NONE : Variable.StartKey;
	}
	for (FWorldBuilderObjective& Objective : Objectives)
	{
		Objective.Targets.RemoveAll([&Keys](const int32 Target) { return Keys.Contains(Target); });
	}
	WorldBuilderTriggers::ForEachKey(*this, [&Keys](const EWorldBuilderField Field, int32& Named)
	{
		Named = WorldBuilderFields::GetIsMapKey(Field) && Keys.Contains(Named) ? WorldBuilderFields::GetLost(Field, Named) : Named;
	});
}
