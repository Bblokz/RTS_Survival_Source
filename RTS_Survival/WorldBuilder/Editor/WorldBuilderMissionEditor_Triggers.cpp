// Copyright (C) Bas Blokzijl - All rights reserved.

// The triggers of FWorldBuilderMissionEditor.

#include "WorldBuilderMissionEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMissionEditorTriggers"

namespace WorldBuilderTriggerEditorPrivate
{
	constexpr float MarkWidthCm = 45.f;
	constexpr float MarkRadiusCm = 910.f;
	const FLinearColor CauseColor(1.f, 0.75f, 0.05f);
	const FLinearColor RevealColor(0.1f, 0.6f, 1.f);

	/** Leaves only what the cause of a trigger looks at. */
	void ForgetOtherCauses(FWorldBuilderTrigger& Trigger)
	{
		Trigger.PointKey = Trigger.Cause == EWorldBuilderTriggerCause::EnterRegion ? Trigger.PointKey : INDEX_NONE;
		Trigger.TargetKey = Trigger.Cause == EWorldBuilderTriggerCause::Destroyed ? Trigger.TargetKey : INDEX_NONE;
		Trigger.Objective = Trigger.Cause == EWorldBuilderTriggerCause::ObjectiveDone ? Trigger.Objective : INDEX_NONE;
	}
}

const FWorldBuilderTrigger* FWorldBuilderMissionEditor::GetTrigger() const
{
	const bool bHasOne = M_Document && M_Document->Mission.Triggers.IsValidIndex(M_SelectedTrigger);
	return bHasOne ? &M_Document->Mission.Triggers[M_SelectedTrigger] : nullptr;
}

void FWorldBuilderMissionEditor::SelectTrigger(const int32 Index)
{
	M_SelectedTrigger = M_Document->Mission.Triggers.IsValidIndex(Index) ? Index : INDEX_NONE;
}

void FWorldBuilderMissionEditor::AddTrigger()
{
	const int32 Count = M_Document->Mission.Triggers.Num();
	if (Count >= WorldBuilderTriggerLimits::MaxTriggers)
	{
		return;
	}
	Edit(LOCTEXT("AddTrigger", "Add trigger"), [](FWorldBuilderMission& Mission) { Mission.Triggers.AddDefaulted(); });
	M_SelectedTrigger = Count;
}

void FWorldBuilderMissionEditor::RemoveTrigger(const int32 Index)
{
	if (not M_Document->Mission.Triggers.IsValidIndex(Index))
	{
		return;
	}
	Edit(LOCTEXT("RemoveTrigger", "Remove trigger"), [Index](FWorldBuilderMission& Mission) { Mission.Triggers.RemoveAt(Index); });
	CheckSelection();
}

void FWorldBuilderMissionEditor::EditTrigger(const FText& Label, const TFunctionRef<void(FWorldBuilderTrigger&)> Change,
                                             const bool bIsFinal)
{
	const int32 Index = M_SelectedTrigger;
	Edit(Label, [Index, &Change](FWorldBuilderMission& Mission)
	{
		if (Mission.Triggers.IsValidIndex(Index))
		{
			Change(Mission.Triggers[Index]);
		}
	}, bIsFinal);
}

void FWorldBuilderMissionEditor::SetTriggerCause(const EWorldBuilderTriggerCause Cause)
{
	EditTrigger(LOCTEXT("TriggerCause", "When the trigger happens"), [Cause](FWorldBuilderTrigger& Trigger)
	{
		Trigger.Cause = Cause;
		WorldBuilderTriggerEditorPrivate::ForgetOtherCauses(Trigger);
	});
}

void FWorldBuilderMissionEditor::ToggleTriggerForce(const int32 GroupKey)
{
	EditTrigger(LOCTEXT("TriggerForce", "Force of the trigger"), [GroupKey](FWorldBuilderTrigger& Trigger)
	{
		const bool bWasChosen = Trigger.Forces.Remove(GroupKey) > 0;
		if (not bWasChosen && Trigger.Forces.Num() < WorldBuilderTriggerLimits::MaxForces)
		{
			Trigger.Forces.Add(GroupKey);
		}
	});
}

void FWorldBuilderMissionEditor::PressTrigger(const FVector2D& Ground, const FWorldBuilderObject* const ObjectUnderCursor)
{
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	if (not Trigger)
	{
		return;
	}
	const FWorldBuilderGroup* const Group = M_Document->Mission.FindGroup(FindGroupNear(Ground));
	if (Group && Group->GetHasTiming())
	{
		ToggleTriggerForce(Group->Key);
		return;
	}
	if (Trigger->Cause == EWorldBuilderTriggerCause::Destroyed)
	{
		const int32 Target = FindTriggerTarget(Group, ObjectUnderCursor);
		if (Target != INDEX_NONE)
		{
			EditTrigger(LOCTEXT("TriggerTarget", "Target of the trigger"), [Target](FWorldBuilderTrigger& Each) { Each.TargetKey = Target; });
		}
		return;
	}
	const FWorldBuilderPoint* const Region = M_Document->Mission.Points.FindByPredicate([&Ground](const FWorldBuilderPoint& Point)
	{
		return Point.GetContains(Ground);
	});
	if (Trigger->Cause == EWorldBuilderTriggerCause::EnterRegion && Region)
	{
		const int32 Key = Region->Key;
		EditTrigger(LOCTEXT("TriggerRegion", "Region of the trigger"), [Key](FWorldBuilderTrigger& Each) { Each.PointKey = Key; });
	}
}

int32 FWorldBuilderMissionEditor::FindTriggerTarget(const FWorldBuilderGroup* const Group,
                                                    const FWorldBuilderObject* const ObjectUnderCursor) const
{
	const FWorldBuilderCatalogEntry* const Entry = ObjectUnderCursor && M_Catalog.IsValid()
		                                               ? M_Catalog->FindEntry(ObjectUnderCursor->CatalogId)
		                                               : nullptr;
	if (Entry && Entry->GetIsEnemyBuilding())
	{
		return ObjectUnderCursor->Key;
	}
	return Group && Group->GetCanBeTarget() ? Group->Key : INDEX_NONE;
}

void FWorldBuilderMissionEditor::DrawTrigger(AWorldBuilderObjectStage& Stage) const
{
	using namespace WorldBuilderTriggerEditorPrivate;
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	if (not Trigger)
	{
		return;
	}
	const FWorldBuilderMission& Mission = M_Document->Mission;
	if (const FWorldBuilderPoint* const Region = Mission.FindRegion(Trigger->PointKey))
	{
		Stage.AddRegion(*Region, CauseColor, MarkWidthCm);
	}
	if (const FWorldBuilderPoint* const Region = Mission.FindRegion(Trigger->RevealedKey))
	{
		Stage.AddRegion(*Region, RevealColor, MarkWidthCm);
	}
	if (const FWorldBuilderGroup* const Target = Mission.FindGroup(Trigger->TargetKey))
	{
		Stage.AddGroundRing(Target->Position, MarkRadiusCm, CauseColor, MarkWidthCm);
	}
	else if (M_Document->FindObject(Trigger->TargetKey))
	{
		Stage.AddObjectFrame(Trigger->TargetKey, CauseColor, MarkWidthCm);
	}
	for (const int32 Key : Trigger->Forces)
	{
		if (const FWorldBuilderGroup* const Force = Mission.FindGroup(Key))
		{
			Stage.AddGroundRing(Force->Position, MarkRadiusCm, GetColor(Force->Type), MarkWidthCm);
		}
	}
}

#undef LOCTEXT_NAMESPACE
