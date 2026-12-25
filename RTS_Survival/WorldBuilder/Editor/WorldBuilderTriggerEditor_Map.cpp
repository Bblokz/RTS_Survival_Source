// Copyright (C) Bas Blokzijl - All rights reserved.

// What the trigger screen does on the map: choosing values with a click, and showing what a trigger names.

#include "WorldBuilderTriggerEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "WorldBuilderMissionEditor.h"
#include "WorldBuilderTriggerChoices.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerEditorMap"

namespace WorldBuilderTriggerMapPrivate
{
	constexpr float MarkWidthCm = 45.f;
	constexpr float MarkRadiusCm = 910.f;
	constexpr float PointRadiusCm = 400.f;
	constexpr double PointPickRadiusCm = 900.0;
	const FLinearColor EventColor(1.f, 0.75f, 0.05f);
	const FLinearColor ConditionColor(0.75f, 0.3f, 1.f);
	const FLinearColor ActionColor(0.1f, 0.6f, 1.f);

	const FLinearColor& GetColor(const EWorldBuilderStatementRole Role)
	{
		switch (Role)
		{
		case EWorldBuilderStatementRole::Event: return EventColor;
		case EWorldBuilderStatementRole::Condition: return ConditionColor;
		default: return ActionColor;
		}
	}

	/** Marks a point, region, force or object of the map. */
	void DrawKey(const FWorldBuilderDocument& Document, const int32 Key, const FLinearColor& Color, AWorldBuilderObjectStage& Stage)
	{
		if (const FWorldBuilderPoint* const Point = Document.Mission.FindPoint(Key))
		{
			if (Point->GetIsRegion())
			{
				Stage.AddRegion(*Point, Color, MarkWidthCm);
				return;
			}
			Stage.AddGroundRing(Point->Position, PointRadiusCm, Color, MarkWidthCm);
			return;
		}
		if (const FWorldBuilderGroup* const Group = Document.Mission.FindGroup(Key))
		{
			Stage.AddGroundRing(Group->Position, MarkRadiusCm, Color, MarkWidthCm);
			return;
		}
		if (Document.FindObject(Key))
		{
			Stage.AddObjectFrame(Key, Color, MarkWidthCm);
		}
	}
}

void FWorldBuilderTriggerEditor::StartPick(const EWorldBuilderField Field)
{
	if (not GetStatement() || not WorldBuilderFields::GetIsMapKey(Field))
	{
		return;
	}
	FinishEdit();
	M_PickedField = Field;
	M_View = EWorldBuilderTriggerView::Pick;
}

bool FWorldBuilderTriggerEditor::ReturnToScreen()
{
	const bool bWasAway = M_View != EWorldBuilderTriggerView::Screen;
	M_View = EWorldBuilderTriggerView::Screen;
	return bWasAway;
}

int32 FWorldBuilderTriggerEditor::FindRegionAt(const FVector2D& Ground) const
{
	int32 Smallest = INDEX_NONE;
	double SmallestSize = TNumericLimits<double>::Max();
	for (const FWorldBuilderPoint& Point : M_Document->Mission.Points)
	{
		const double Size = Point.HalfSize.X * Point.HalfSize.Y;
		if (Point.GetIsRegion() && Point.GetContains(Ground) && Size < SmallestSize)
		{
			Smallest = Point.Key;
			SmallestSize = Size;
		}
	}
	return Smallest;
}

int32 FWorldBuilderTriggerEditor::FindUnderCursor(const FVector2D& Ground, const FWorldBuilderObject* const ObjectUnderCursor) const
{
	if (not M_Document || not M_Catalog.IsValid())
	{
		return INDEX_NONE;
	}
	const auto GetFits = [this](const int32 Key)
	{
		return WorldBuilderTriggerChoices::GetFits(*M_Document, *M_Catalog, M_PickedField, Key);
	};
	if (WorldBuilderFields::GetIsRegion(M_PickedField))
	{
		return FindRegionAt(Ground);
	}
	if (WorldBuilderFields::GetIsPlace(M_PickedField))
	{
		const int32 Near = M_MissionEditor->FindPointNear(Ground, WorldBuilderTriggerMapPrivate::PointPickRadiusCm);
		return Near != INDEX_NONE ? Near : FindRegionAt(Ground);
	}
	if (ObjectUnderCursor && GetFits(ObjectUnderCursor->Key))
	{
		return ObjectUnderCursor->Key;
	}
	const int32 Group = M_MissionEditor->FindGroupNear(Ground);
	return GetFits(Group) ? Group : INDEX_NONE;
}

void FWorldBuilderTriggerEditor::Press(const FVector2D& Ground, const FWorldBuilderObject* const ObjectUnderCursor)
{
	const int32 Key = M_View == EWorldBuilderTriggerView::Pick ? FindUnderCursor(Ground, ObjectUnderCursor) : INDEX_NONE;
	if (Key == INDEX_NONE)
	{
		return;
	}
	const EWorldBuilderField Field = M_PickedField;
	EditStatement(LOCTEXT("PickValue", "Choose something on the map for a trigger"), [Field, Key](FWorldBuilderStatement& Statement)
	{
		Statement.SetKey(Field, Key);
	});
	ReturnToScreen();
}

void FWorldBuilderTriggerEditor::Draw(AWorldBuilderObjectStage& Stage) const
{
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	if (not Trigger)
	{
		return;
	}
	for (const FWorldBuilderStatementList& List : FWorldBuilderTrigger::GetLists())
	{
		const EWorldBuilderStatementRole Role = List.Role;
		// The visitor wants to be able to change the keys.
		TArray<FWorldBuilderStatement> Statements = Trigger->GetStatements(Role, List.Part);
		for (FWorldBuilderStatement& Statement : Statements)
		{
			WorldBuilderStatements::ForEachKey(Statement, [this, Role, &Stage](const EWorldBuilderField Field, const int32& Key)
			{
				if (WorldBuilderFields::GetIsMapKey(Field))
				{
					WorldBuilderTriggerMapPrivate::DrawKey(*M_Document, Key, WorldBuilderTriggerMapPrivate::GetColor(Role), Stage);
				}
			});
		}
	}
}

#undef LOCTEXT_NAMESPACE
