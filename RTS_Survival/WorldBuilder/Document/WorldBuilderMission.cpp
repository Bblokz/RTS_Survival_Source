// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderMission.h"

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
	return Title.Equals(Other.Title, ESearchCase::CaseSensitive) && Targets == Other.Targets;
}

bool FWorldBuilderPoint::operator==(const FWorldBuilderPoint& Other) const
{
	return Key == Other.Key && Position == Other.Position && Name.Equals(Other.Name, ESearchCase::CaseSensitive);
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

void FWorldBuilderMission::FollowPoints()
{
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
	Base.LeftInline(WorldBuilderMissionLimits::MaxPointNameLength - RoomForNumber);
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
	for (FWorldBuilderObjective& Objective : Objectives)
	{
		Objective.Targets.Remove(Key);
	}
}
