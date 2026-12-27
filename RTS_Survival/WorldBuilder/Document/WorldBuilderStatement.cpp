// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderStatement.h"

#include "Algo/Compare.h"

#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "WorldBuilderMission.h"

FString& FWorldBuilderStatement::EditText(const EWorldBuilderField Field)
{
	switch (Field)
	{
	case EWorldBuilderField::DateText: return DateText;
	case EWorldBuilderField::ElseText: return ElseText;
	default: return Text;
	}
}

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
	case EWorldBuilderField::SunYaw: return static_cast<float>(SunYaw);
	case EWorldBuilderField::SunHeight: return static_cast<float>(SunHeight);
	case EWorldBuilderField::SunBrightness: return static_cast<float>(SunBrightness);
	case EWorldBuilderField::MapFog: return static_cast<float>(MapFog);
	case EWorldBuilderField::SearchHealth: return static_cast<float>(Place.MaxHealthPercent);
	case EWorldBuilderField::SecondValue: return static_cast<float>(SecondValue);
	case EWorldBuilderField::ValueNew:
	case EWorldBuilderField::ValueNormal:
	case EWorldBuilderField::ValueHard:
	case EWorldBuilderField::ValueBrutal:
	case EWorldBuilderField::ValueIronman:
		return static_cast<float>(DifficultyValues[static_cast<int32>(Field) - static_cast<int32>(EWorldBuilderField::ValueNew)]);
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
	case EWorldBuilderField::SunYaw:
		SunYaw = FMath::RoundToInt32(NewNumber);
		break;
	case EWorldBuilderField::SunHeight:
		SunHeight = FMath::RoundToInt32(NewNumber);
		break;
	case EWorldBuilderField::SunBrightness:
		SunBrightness = FMath::RoundToInt32(NewNumber);
		break;
	case EWorldBuilderField::MapFog:
		MapFog = FMath::RoundToInt32(NewNumber);
		break;
	case EWorldBuilderField::SearchHealth:
		Place.MaxHealthPercent = FMath::RoundToInt32(NewNumber);
		break;
	case EWorldBuilderField::SecondValue:
		SecondValue = FMath::RoundToInt32(NewNumber);
		break;
	case EWorldBuilderField::ValueNew:
	case EWorldBuilderField::ValueNormal:
	case EWorldBuilderField::ValueHard:
	case EWorldBuilderField::ValueBrutal:
	case EWorldBuilderField::ValueIronman:
		DifficultyValues[static_cast<int32>(Field) - static_cast<int32>(EWorldBuilderField::ValueNew)] = FMath::RoundToInt32(NewNumber);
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
	case EWorldBuilderField::Route:
	case EWorldBuilderField::Attackers:
	case EWorldBuilderField::AnyUnits:
		return TargetKey;
	case EWorldBuilderField::ElsePlace: return ElsePlaceKey;
	case EWorldBuilderField::ElseTarget:
	case EWorldBuilderField::ElseAttackers: return ElseTargetKey;
	case EWorldBuilderField::Foe: return FoeKey;
	case EWorldBuilderField::Event: return EventId;
	case EWorldBuilderField::SecondPoint: return Place.SecondKey;
	case EWorldBuilderField::NearPoint: return Place.NearKey;
	case EWorldBuilderField::PlacedUnit: return Place.UnitKey;
	case EWorldBuilderField::SearchRegion: return Place.RegionKey;
	case EWorldBuilderField::Objective: return Objective;
	case EWorldBuilderField::Trigger: return TriggerId;
	case EWorldBuilderField::Variable:
	case EWorldBuilderField::SwitchVariable:
	case EWorldBuilderField::TextVariable:
	case EWorldBuilderField::PointVariable:
	case EWorldBuilderField::UnitVariable:
	case EWorldBuilderField::FilledVariable:
	case EWorldBuilderField::TimerVariable: return VariableId;
	// In other lines the number counts units.
	case EWorldBuilderField::Film: return Kind == EWorldBuilderStatementKind::FlyCamera && Number > 0 ? Number : INDEX_NONE;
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
	case EWorldBuilderField::Route:
	case EWorldBuilderField::Attackers:
	case EWorldBuilderField::AnyUnits:
		TargetKey = NewKey;
		break;
	case EWorldBuilderField::ElsePlace:
		ElsePlaceKey = NewKey;
		break;
	case EWorldBuilderField::ElseTarget:
	case EWorldBuilderField::ElseAttackers:
		ElseTargetKey = NewKey;
		break;
	case EWorldBuilderField::Foe:
		FoeKey = NewKey;
		break;
	case EWorldBuilderField::Event:
		EventId = NewKey;
		break;
	case EWorldBuilderField::SecondPoint:
		Place.SecondKey = NewKey;
		break;
	case EWorldBuilderField::NearPoint:
		Place.NearKey = NewKey;
		break;
	case EWorldBuilderField::PlacedUnit:
		Place.UnitKey = NewKey;
		break;
	case EWorldBuilderField::SearchRegion:
		Place.RegionKey = NewKey;
		break;
	case EWorldBuilderField::Objective:
		Objective = NewKey;
		break;
	case EWorldBuilderField::Trigger:
		TriggerId = NewKey;
		break;
	case EWorldBuilderField::Variable:
	case EWorldBuilderField::SwitchVariable:
	case EWorldBuilderField::TextVariable:
	case EWorldBuilderField::PointVariable:
	case EWorldBuilderField::UnitVariable:
	case EWorldBuilderField::FilledVariable:
	case EWorldBuilderField::TimerVariable:
		VariableId = NewKey;
		break;
	case EWorldBuilderField::Film:
		Number = FMath::Max(NewKey, 0);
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
	case EWorldBuilderField::Ambience: return static_cast<uint8>(Ambience);
	case EWorldBuilderField::Switch: return static_cast<uint8>(Switch);
	case EWorldBuilderField::ExplosionSize: return static_cast<uint8>(ExplosionSize);
	case EWorldBuilderField::FireSize: return static_cast<uint8>(FireSize);
	case EWorldBuilderField::PlaceKind: return static_cast<uint8>(Place.Kind);
	case EWorldBuilderField::NearKind: return static_cast<uint8>(Place.Near);
	case EWorldBuilderField::SearchSide: return static_cast<uint8>(Place.Side);
	case EWorldBuilderField::SearchType: return static_cast<uint8>(Place.Type);
	case EWorldBuilderField::SearchState: return static_cast<uint8>(Place.State);
	case EWorldBuilderField::SearchPick: return static_cast<uint8>(Place.Pick);
	case EWorldBuilderField::TimerOrder: return static_cast<uint8>(TimerOrder);
	case EWorldBuilderField::TimerState: return static_cast<uint8>(TimerState);
	case EWorldBuilderField::TimerRepeat: return static_cast<uint8>(TimerRepeat);
	case EWorldBuilderField::TimerPart: return static_cast<uint8>(TimerPart);
	case EWorldBuilderField::OrderTiming: return static_cast<uint8>(OrderTiming);
	case EWorldBuilderField::Stage: return static_cast<uint8>(Stage);
	case EWorldBuilderField::BuiltKind: return static_cast<uint8>(BuiltKind);
	case EWorldBuilderField::Technology: return static_cast<uint8>(Technology);
	case EWorldBuilderField::CalledStrike: return CalledStrike;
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
	case EWorldBuilderField::Ambience:
		Ambience = static_cast<EWorldBuilderAmbience>(Choice);
		break;
	case EWorldBuilderField::Switch:
		Switch = static_cast<EWorldBuilderSwitch>(Choice);
		break;
	case EWorldBuilderField::ExplosionSize:
		ExplosionSize = static_cast<EWorldBuilderExplosionSize>(Choice);
		break;
	case EWorldBuilderField::FireSize:
		FireSize = static_cast<EWorldBuilderFireSize>(Choice);
		break;
	case EWorldBuilderField::PlaceKind:
		Place.Kind = static_cast<EWorldBuilderPlaceKind>(Choice);
		break;
	case EWorldBuilderField::NearKind:
		Place.Near = static_cast<EWorldBuilderNearKind>(Choice);
		break;
	case EWorldBuilderField::SearchSide:
		Place.Side = static_cast<EWorldBuilderTriggerSide>(Choice);
		break;
	case EWorldBuilderField::SearchType:
		Place.Type = static_cast<EWorldBuilderSearchType>(Choice);
		break;
	case EWorldBuilderField::SearchState:
		Place.State = static_cast<EWorldBuilderSearchState>(Choice);
		break;
	case EWorldBuilderField::SearchPick:
		Place.Pick = static_cast<EWorldBuilderSearchPick>(Choice);
		break;
	case EWorldBuilderField::TimerOrder:
		TimerOrder = static_cast<EWorldBuilderTimerOrder>(Choice);
		break;
	case EWorldBuilderField::TimerState:
		TimerState = static_cast<EWorldBuilderTimerState>(Choice);
		break;
	case EWorldBuilderField::TimerRepeat:
		TimerRepeat = static_cast<EWorldBuilderTimerRepeat>(Choice);
		break;
	case EWorldBuilderField::TimerPart:
		TimerPart = static_cast<EWorldBuilderTimerPart>(Choice);
		break;
	case EWorldBuilderField::OrderTiming:
		OrderTiming = static_cast<EWorldBuilderOrderTiming>(Choice);
		break;
	case EWorldBuilderField::Stage:
		Stage = static_cast<EWorldBuilderStage>(Choice);
		break;
	case EWorldBuilderField::BuiltKind:
		BuiltKind = static_cast<EWorldBuilderBuiltKind>(Choice);
		break;
	case EWorldBuilderField::Technology:
		Technology = static_cast<ETechnology>(Choice);
		break;
	case EWorldBuilderField::CalledStrike:
		CalledStrike = Choice;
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
		&& Icon == Other.Icon && Ambience == Other.Ambience && Switch == Other.Switch && ExplosionSize == Other.ExplosionSize
		&& FireSize == Other.FireSize && SunYaw == Other.SunYaw && SunHeight == Other.SunHeight
		&& SunBrightness == Other.SunBrightness && MapFog == Other.MapFog && Text.Equals(Other.Text, ESearchCase::CaseSensitive)
		&& DateText.Equals(Other.DateText, ESearchCase::CaseSensitive) && Place == Other.Place && EventId == Other.EventId
		&& ElsePlaceKey == Other.ElsePlaceKey && ElseTargetKey == Other.ElseTargetKey
		&& ElseText.Equals(Other.ElseText, ESearchCase::CaseSensitive) && SecondValue == Other.SecondValue
		&& Algo::Compare(DifficultyValues, Other.DifficultyValues) && TimerOrder == Other.TimerOrder
		&& TimerState == Other.TimerState && TimerRepeat == Other.TimerRepeat && TimerPart == Other.TimerPart && Numbers == Other.Numbers
		&& FoeKey == Other.FoeKey && OrderTiming == Other.OrderTiming && Stage == Other.Stage && BuiltKind == Other.BuiltKind
		&& Technology == Other.Technology && CalledStrike == Other.CalledStrike;
}

bool WorldBuilderStrikes::GetHasArmy(const EWorldBuilderStrike Strike, const bool bIsSoviet)
{
	return not bIsSoviet || (Strike != EWorldBuilderStrike::FlareCurtain && Strike != EWorldBuilderStrike::FireBarrage);
}

bool WorldBuilderStrikes::GetCanBeGiven(const EWorldBuilderStrike Strike)
{
	return Strike != EWorldBuilderStrike::FreezeStrike;
}

EWorldBuilderFieldType WorldBuilderFields::GetType(const EWorldBuilderField Field)
{
	switch (Field)
	{
	case EWorldBuilderField::Region:
	case EWorldBuilderField::Place:
	case EWorldBuilderField::Target:
	case EWorldBuilderField::Force:
	case EWorldBuilderField::Route:
	case EWorldBuilderField::Attackers:
	case EWorldBuilderField::Objective:
	case EWorldBuilderField::Trigger:
	case EWorldBuilderField::Variable:
	case EWorldBuilderField::Film:
	case EWorldBuilderField::SecondPoint:
	case EWorldBuilderField::NearPoint:
	case EWorldBuilderField::PlacedUnit:
	case EWorldBuilderField::SearchRegion:
	case EWorldBuilderField::SwitchVariable:
	case EWorldBuilderField::TextVariable:
	case EWorldBuilderField::PointVariable:
	case EWorldBuilderField::UnitVariable:
	case EWorldBuilderField::FilledVariable:
	case EWorldBuilderField::AnyUnits:
	case EWorldBuilderField::Event:
	case EWorldBuilderField::ElsePlace:
	case EWorldBuilderField::ElseTarget:
	case EWorldBuilderField::ElseAttackers:
	case EWorldBuilderField::TimerVariable:
	case EWorldBuilderField::Foe:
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
	case EWorldBuilderField::Ambience:
	case EWorldBuilderField::Switch:
	case EWorldBuilderField::ExplosionSize:
	case EWorldBuilderField::FireSize:
	case EWorldBuilderField::PlaceKind:
	case EWorldBuilderField::NearKind:
	case EWorldBuilderField::SearchSide:
	case EWorldBuilderField::SearchType:
	case EWorldBuilderField::SearchState:
	case EWorldBuilderField::SearchPick:
	case EWorldBuilderField::TimerOrder:
	case EWorldBuilderField::TimerState:
	case EWorldBuilderField::TimerRepeat:
	case EWorldBuilderField::TimerPart:
	case EWorldBuilderField::OrderTiming:
	case EWorldBuilderField::Stage:
	case EWorldBuilderField::BuiltKind:
	case EWorldBuilderField::Technology:
	case EWorldBuilderField::CalledStrike:
		return EWorldBuilderFieldType::Choice;
	case EWorldBuilderField::Text:
	case EWorldBuilderField::DateText:
	case EWorldBuilderField::ElseText:
		return EWorldBuilderFieldType::Text;
	case EWorldBuilderField::Unit:
	case EWorldBuilderField::SearchUnit: return EWorldBuilderFieldType::Unit;
	case EWorldBuilderField::Bases: return EWorldBuilderFieldType::Owners;
	case EWorldBuilderField::Numbers: return EWorldBuilderFieldType::Steps;
	default: return EWorldBuilderFieldType::Number;
	}
}

bool WorldBuilderFields::GetIsMapKey(const EWorldBuilderField Field)
{
	return GetType(Field) == EWorldBuilderFieldType::Key && Field != EWorldBuilderField::Objective
		&& Field != EWorldBuilderField::Trigger && not GetIsVariable(Field) && Field != EWorldBuilderField::Film
		&& Field != EWorldBuilderField::Event;
}

int32 WorldBuilderFields::GetChoiceCount(const EWorldBuilderField Field)
{
	switch (Field)
	{
	case EWorldBuilderField::Side:
	case EWorldBuilderField::SearchSide: return static_cast<int32>(EWorldBuilderTriggerSide::Count);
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
	case EWorldBuilderField::Ambience: return static_cast<int32>(EWorldBuilderAmbience::Count);
	case EWorldBuilderField::Switch: return static_cast<int32>(EWorldBuilderSwitch::Count);
	case EWorldBuilderField::ExplosionSize: return static_cast<int32>(EWorldBuilderExplosionSize::Count);
	case EWorldBuilderField::FireSize: return static_cast<int32>(EWorldBuilderFireSize::Count);
	case EWorldBuilderField::PlaceKind: return static_cast<int32>(EWorldBuilderPlaceKind::Count);
	case EWorldBuilderField::NearKind: return static_cast<int32>(EWorldBuilderNearKind::Count);
	case EWorldBuilderField::SearchType: return static_cast<int32>(EWorldBuilderSearchType::Count);
	case EWorldBuilderField::TimerOrder: return static_cast<int32>(EWorldBuilderTimerOrder::Count);
	case EWorldBuilderField::TimerState: return static_cast<int32>(EWorldBuilderTimerState::Count);
	case EWorldBuilderField::TimerRepeat: return static_cast<int32>(EWorldBuilderTimerRepeat::Count);
	case EWorldBuilderField::TimerPart: return static_cast<int32>(EWorldBuilderTimerPart::Count);
	case EWorldBuilderField::OrderTiming: return static_cast<int32>(EWorldBuilderOrderTiming::Count);
	case EWorldBuilderField::Stage: return static_cast<int32>(EWorldBuilderStage::Count);
	case EWorldBuilderField::BuiltKind: return static_cast<int32>(EWorldBuilderBuiltKind::Count);
	// The game owns this list too. The last one only marks its end.
	case EWorldBuilderField::Technology: return StaticEnum<ETechnology>()->NumEnums() - 1;
	case EWorldBuilderField::CalledStrike: return static_cast<int32>(EWorldBuilderStrike::Count) + 1;
	case EWorldBuilderField::SearchState: return static_cast<int32>(EWorldBuilderSearchState::Count);
	case EWorldBuilderField::SearchPick: return static_cast<int32>(EWorldBuilderSearchPick::Count);
	default: return 0;
	}
}

bool WorldBuilderFields::GetIsChoice(const EWorldBuilderField Field, const int32 Value)
{
	const bool bIsNobody = Field == EWorldBuilderField::Speaker && Value == static_cast<int32>(ERTSPortraitTypes::None);
	const bool bIsSilence = Field == EWorldBuilderField::Ambience && Value == static_cast<int32>(EWorldBuilderAmbience::None);
	return Value >= 0 && Value < GetChoiceCount(Field) && not bIsNobody && not bIsSilence;
}
