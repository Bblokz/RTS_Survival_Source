// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMission.h"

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
	return GetHasRoute() && (bGoesToBase || not Route.IsEmpty());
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

bool FWorldBuilderMission::GetIsProtected(const int32 Key) const
{
	return Objectives.ContainsByPredicate([Key](const FWorldBuilderObjective& Objective)
	{
		return Objective.Kind == EWorldBuilderObjectiveKind::Protect && Objective.Targets.Contains(Key);
	});
}

bool FWorldBuilderMission::GetCanBeWon() const
{
	return Objectives.ContainsByPredicate([](const FWorldBuilderObjective& Objective)
	{
		return Objective.GetCanBeDone() && not Objective.bIsBonus;
	});
}

bool FWorldBuilderMission::GetHasOwnForceIn(const FWorldBuilderPoint& Region) const
{
	return Groups.ContainsByPredicate([this, &Region](const FWorldBuilderGroup& Group)
	{
		return Group.GetIsOwn() && WorldBuilderTriggers::GetStandsAtStart(*this, Group) && Region.GetContains(Group.Position);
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
	// "Bridge 2" goes on as "Bridge 3", not as "Bridge 2 2".
	FString Base = Wanted;
	int32 LastSpace = INDEX_NONE;
	if (Wanted.FindLastChar(TEXT(' '), LastSpace) && Wanted.Mid(LastSpace + 1).IsNumeric())
	{
		Base = Wanted.Left(LastSpace);
	}
	constexpr int32 RoomForNumber = 4;
	WorldBuilderTextCut::Shorten(Base, WorldBuilderMissionLimits::MaxPointNameLength - RoomForNumber);
	// One more try than there are points always finds a free number.
	for (int32 Number = 2; Number <= Points.Num() + 2; ++Number)
	{
		const FString Name = FString::Printf(TEXT("%s %d"), *Base, Number);
		if (not GetIsTaken(Name))
		{
			return Name;
		}
	}
	return Wanted;
}

void FWorldBuilderMission::DropTarget(const int32 Key)
{
	for (FWorldBuilderVariable& Variable : Variables)
	{
		Variable.StartKey = Variable.StartKey == Key ? INDEX_NONE : Variable.StartKey;
	}
	for (FWorldBuilderObjective& Objective : Objectives)
	{
		Objective.Targets.Remove(Key);
	}
	WorldBuilderTriggers::ForEachKey(*this, [Key](const EWorldBuilderField Field, int32& Named)
	{
		Named = WorldBuilderFields::GetIsMapKey(Field) && Named == Key ? WorldBuilderFields::GetLost(Field, Key) : Named;
	});
}
