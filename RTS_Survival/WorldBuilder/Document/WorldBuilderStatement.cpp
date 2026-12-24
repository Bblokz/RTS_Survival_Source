// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderStatement.h"

#include "WorldBuilderMission.h"

float FWorldBuilderStatement::GetNumber(const EWorldBuilderField Field) const
{
	switch (Field)
	{
	case EWorldBuilderField::Minutes: return Minutes;
	case EWorldBuilderField::Seconds: return Seconds;
	case EWorldBuilderField::Number: return static_cast<float>(Number);
	case EWorldBuilderField::Percent: return static_cast<float>(Percent);
	case EWorldBuilderField::Amount: return static_cast<float>(Amount);
	case EWorldBuilderField::Value: return static_cast<float>(Value);
	default: return 0.f;
	}
}

void FWorldBuilderStatement::SetNumber(const EWorldBuilderField Field, const float NewNumber)
{
	switch (Field)
	{
	case EWorldBuilderField::Minutes:
		Minutes = NewNumber;
		break;
	case EWorldBuilderField::Seconds:
		Seconds = NewNumber;
		break;
	case EWorldBuilderField::Number:
		Number = FMath::RoundToInt32(NewNumber);
		break;
	case EWorldBuilderField::Percent:
		Percent = FMath::RoundToInt32(NewNumber);
		break;
	case EWorldBuilderField::Amount:
		Amount = FMath::RoundToInt32(NewNumber);
		break;
	case EWorldBuilderField::Value:
		Value = FMath::RoundToInt32(NewNumber);
		break;
	default:
		break;
	}
}

int32 FWorldBuilderStatement::GetKey(const EWorldBuilderField Field) const
{
	switch (Field)
	{
	case EWorldBuilderField::Region:
	case EWorldBuilderField::Place:
		return PointKey;
	case EWorldBuilderField::Target:
	case EWorldBuilderField::Force:
	case EWorldBuilderField::Attackers:
		return TargetKey;
	case EWorldBuilderField::Objective: return Objective;
	case EWorldBuilderField::Trigger: return TriggerId;
	case EWorldBuilderField::Variable: return VariableId;
	default: return INDEX_NONE;
	}
}

void FWorldBuilderStatement::SetKey(const EWorldBuilderField Field, const int32 NewKey)
{
	switch (Field)
	{
	case EWorldBuilderField::Region:
	case EWorldBuilderField::Place:
		PointKey = NewKey;
		break;
	case EWorldBuilderField::Target:
	case EWorldBuilderField::Force:
	case EWorldBuilderField::Attackers:
		TargetKey = NewKey;
		break;
	case EWorldBuilderField::Objective:
		Objective = NewKey;
		break;
	case EWorldBuilderField::Trigger:
		TriggerId = NewKey;
		break;
	case EWorldBuilderField::Variable:
		VariableId = NewKey;
		break;
	default:
		break;
	}
}

uint8 FWorldBuilderStatement::GetChoice(const EWorldBuilderField Field) const
{
	switch (Field)
	{
	case EWorldBuilderField::Side: return static_cast<uint8>(Side);
	case EWorldBuilderField::Resource: return static_cast<uint8>(Resource);
	case EWorldBuilderField::Compare: return static_cast<uint8>(Compare);
	case EWorldBuilderField::Difficulty: return static_cast<uint8>(Difficulty);
	case EWorldBuilderField::Speaker: return static_cast<uint8>(Speaker);
	case EWorldBuilderField::Line: return static_cast<uint8>(Line);
	case EWorldBuilderField::Needs: return static_cast<uint8>(Needs);
	case EWorldBuilderField::Strike: return static_cast<uint8>(Strike);
	case EWorldBuilderField::UnitKind: return static_cast<uint8>(UnitKind);
	case EWorldBuilderField::Building: return static_cast<uint8>(Building);
	case EWorldBuilderField::Music: return static_cast<uint8>(Music);
	case EWorldBuilderField::Icon: return static_cast<uint8>(Icon);
	default: return 0;
	}
}

void FWorldBuilderStatement::SetChoice(const EWorldBuilderField Field, const uint8 Choice)
{
	if (not WorldBuilderFields::GetIsChoice(Field, Choice))
	{
		return;
	}
	switch (Field)
	{
	case EWorldBuilderField::Side:
		Side = static_cast<EWorldBuilderTriggerSide>(Choice);
		break;
	case EWorldBuilderField::Resource:
		Resource = static_cast<EWorldBuilderTriggerResource>(Choice);
		break;
	case EWorldBuilderField::Compare:
		Compare = static_cast<EWorldBuilderCompare>(Choice);
		break;
	case EWorldBuilderField::Difficulty:
		Difficulty = static_cast<ERTSGameDifficulty>(Choice);
		break;
	case EWorldBuilderField::Speaker:
		Speaker = static_cast<ERTSPortraitTypes>(Choice);
		break;
	case EWorldBuilderField::Line:
		Line = static_cast<EWorldBuilderTriggerLine>(Choice);
		break;
	case EWorldBuilderField::Needs:
		Needs = static_cast<EWorldBuilderNeeds>(Choice);
		break;
	case EWorldBuilderField::Strike:
		Strike = static_cast<EWorldBuilderStrike>(Choice);
		break;
	case EWorldBuilderField::UnitKind:
		UnitKind = static_cast<EWorldBuilderUnitKind>(Choice);
		break;
	case EWorldBuilderField::Building:
		Building = static_cast<EWorldBuilderBuilding>(Choice);
		break;
	case EWorldBuilderField::Music:
		Music = static_cast<EWorldBuilderMusic>(Choice);
		break;
	case EWorldBuilderField::Icon:
		Icon = static_cast<EWorldBuilderMarkIcon>(Choice);
		break;
	default:
		break;
	}
}

bool FWorldBuilderStatement::operator==(const FWorldBuilderStatement& Other) const
{
	// The engine compares strings without looking at capitals.
	return Kind == Other.Kind && bIsEnabled == Other.bIsEnabled && bIsNegated == Other.bIsNegated && Minutes == Other.Minutes
		&& Seconds == Other.Seconds && Number == Other.Number && Percent == Other.Percent && Amount == Other.Amount
		&& PointKey == Other.PointKey && TargetKey == Other.TargetKey && Objective == Other.Objective
		&& TriggerId == Other.TriggerId && Side == Other.Side && Resource == Other.Resource && Compare == Other.Compare
		&& Difficulty == Other.Difficulty && Speaker == Other.Speaker && Line == Other.Line && UnitId == Other.UnitId
		&& Bases == Other.Bases && VariableId == Other.VariableId && Value == Other.Value && Needs == Other.Needs
		&& Strike == Other.Strike && UnitKind == Other.UnitKind && Building == Other.Building && Music == Other.Music
		&& Icon == Other.Icon && Text.Equals(Other.Text, ESearchCase::CaseSensitive);
}

EWorldBuilderFieldType WorldBuilderFields::GetType(const EWorldBuilderField Field)
{
	switch (Field)
	{
	case EWorldBuilderField::Region:
	case EWorldBuilderField::Place:
	case EWorldBuilderField::Target:
	case EWorldBuilderField::Force:
	case EWorldBuilderField::Attackers:
	case EWorldBuilderField::Objective:
	case EWorldBuilderField::Trigger:
	case EWorldBuilderField::Variable:
		return EWorldBuilderFieldType::Key;
	case EWorldBuilderField::Side:
	case EWorldBuilderField::Resource:
	case EWorldBuilderField::Compare:
	case EWorldBuilderField::Difficulty:
	case EWorldBuilderField::Speaker:
	case EWorldBuilderField::Line:
	case EWorldBuilderField::Needs:
	case EWorldBuilderField::Strike:
	case EWorldBuilderField::UnitKind:
	case EWorldBuilderField::Building:
	case EWorldBuilderField::Music:
	case EWorldBuilderField::Icon:
		return EWorldBuilderFieldType::Choice;
	case EWorldBuilderField::Text: return EWorldBuilderFieldType::Text;
	case EWorldBuilderField::Unit: return EWorldBuilderFieldType::Unit;
	case EWorldBuilderField::Bases: return EWorldBuilderFieldType::Owners;
	default: return EWorldBuilderFieldType::Number;
	}
}

bool WorldBuilderFields::GetIsMapKey(const EWorldBuilderField Field)
{
	return GetType(Field) == EWorldBuilderFieldType::Key && Field != EWorldBuilderField::Objective
		&& Field != EWorldBuilderField::Trigger && Field != EWorldBuilderField::Variable;
}

int32 WorldBuilderFields::GetChoiceCount(const EWorldBuilderField Field)
{
	switch (Field)
	{
	case EWorldBuilderField::Side: return static_cast<int32>(EWorldBuilderTriggerSide::Count);
	case EWorldBuilderField::Resource: return static_cast<int32>(EWorldBuilderTriggerResource::Count);
	case EWorldBuilderField::Compare: return static_cast<int32>(EWorldBuilderCompare::Count);
	case EWorldBuilderField::Difficulty: return static_cast<int32>(ERTSGameDifficulty::Ironman) + 1;
	// The game owns this list; a later version can have more faces.
	case EWorldBuilderField::Speaker: return static_cast<int32>(ERTSPortraitTypes::SovietSturmovikPilot) + 1;
	case EWorldBuilderField::Line: return static_cast<int32>(EWorldBuilderTriggerLine::Count);
	case EWorldBuilderField::Needs: return static_cast<int32>(EWorldBuilderNeeds::Count);
	case EWorldBuilderField::Strike: return static_cast<int32>(EWorldBuilderStrike::Count);
	case EWorldBuilderField::UnitKind: return static_cast<int32>(EWorldBuilderUnitKind::Count);
	case EWorldBuilderField::Building: return static_cast<int32>(EWorldBuilderBuilding::Count);
	case EWorldBuilderField::Music: return static_cast<int32>(EWorldBuilderMusic::Count);
	case EWorldBuilderField::Icon: return static_cast<int32>(EWorldBuilderMarkIcon::Count);
	default: return 0;
	}
}

bool WorldBuilderFields::GetIsChoice(const EWorldBuilderField Field, const int32 Value)
{
	const bool bIsNobody = Field == EWorldBuilderField::Speaker && Value == static_cast<int32>(ERTSPortraitTypes::None);
	return Value >= 0 && Value < GetChoiceCount(Field) && not bIsNobody;
}
