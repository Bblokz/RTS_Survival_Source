// Copyright (C) Bas Blokzijl - All rights reserved.

// The controls for the values of an event, condition or action.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "Slate/SlateBrushAsset.h"
#include "W_WorldBuilder.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderNumberRow.h"
#include "WorldBuilderPanelParts.h"
#include "WorldBuilderValueLook.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerFields"

namespace WorldBuilderTriggerFieldsPrivate
{
	constexpr float MessageHeight = 112.f;
	constexpr float PictureHeight = 64.f;
	constexpr float PictureGap = 10.f;
	constexpr float WholeWidth = 0.f;
	// More than these go into a window of their own.
	constexpr int32 MostButtons = 5;
	constexpr int32 ButtonsPerRow = 3;

	FText GetEditLabel()
	{
		return LOCTEXT("EditValue", "Change a line of the trigger");
	}

	/** @return What an action does without a value that the match does not know. */
	FText GetSkipText()
	{
		return LOCTEXT("SkipAction", "Skip this action");
	}

	bool GetHasStrike(const FWorldBuilderStatement& Statement, const EWorldBuilderStrike Strike, const EWorldBuilderEnemyFaction Faction)
	{
		const bool bIsSoviet = Statement.Side == EWorldBuilderTriggerSide::Enemy && not WorldBuilderEnemyFactions::GetIsGerman(Faction);
		const bool bIsGift = Statement.Kind == EWorldBuilderStatementKind::GrantStrike;
		return WorldBuilderStrikes::GetHasArmy(Strike, bIsSoviet) && (not bIsGift || WorldBuilderStrikes::GetCanBeGiven(Strike));
	}

	/** @return Whether a value of a field means nothing in this line. @param Faction Of the enemy. */
	bool GetIsHiddenHere(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field, const uint8 Value,
	                     const EWorldBuilderEnemyFaction Faction)
	{
		using EKind = EWorldBuilderStatementKind;
		const EKind Kind = Statement.Kind;
		const bool bIsOfUnits = Kind == EKind::AnyEnters || Kind == EKind::AnyLeaves || Kind == EKind::UnitTrained;
		switch (Field)
		{
		case EWorldBuilderField::Side:
			return Value == static_cast<uint8>(EWorldBuilderTriggerSide::Everybody);
		case EWorldBuilderField::SearchSide:
			return Value == static_cast<uint8>(EWorldBuilderTriggerSide::Everybody) && not WorldBuilderStatements::GetIsAboutOne(Kind);
		case EWorldBuilderField::SearchType:
			return Value == static_cast<uint8>(EWorldBuilderSearchType::Buildings) && bIsOfUnits;
		case EWorldBuilderField::Stage:
			// Neither can be cancelled.
			return Value == static_cast<uint8>(EWorldBuilderStage::Cancelled) && (Kind == EKind::TechResearched || Kind == EKind::Scavenged);
		case EWorldBuilderField::BuiltKind:
			// The names of the buildings are those of a German base.
			return Value >= static_cast<uint8>(EWorldBuilderBuiltKind::FirstBuilding) && Statement.Side == EWorldBuilderTriggerSide::Enemy
				&& not WorldBuilderEnemyFactions::GetIsGerman(Faction);
		case EWorldBuilderField::CalledStrike:
		{
			constexpr bool bIsSoviet = true;
			const EWorldBuilderStrike Strike = static_cast<EWorldBuilderStrike>(Value - 1);
			return Value > 0 && not (WorldBuilderStrikes::GetHasArmy(Strike, not bIsSoviet) && WorldBuilderStrikes::GetCanBeGiven(Strike));
		}
		default:
			return false;
		}
	}

	/** @return What stands behind the number of a field, or nothing. */
	FText GetUnitSign(const EWorldBuilderField Field)
	{
		switch (Field)
		{
		case EWorldBuilderField::Percent:
		case EWorldBuilderField::SearchHealth:
		case EWorldBuilderField::SunBrightness:
		case EWorldBuilderField::MapFog: return LOCTEXT("PercentSign", "%");
		case EWorldBuilderField::SunYaw:
		case EWorldBuilderField::SunHeight: return LOCTEXT("DegreeSign", "°");
		default: return FText();
		}
	}
}

void UW_WorldBuilderTriggers::AddField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info)
{
	const bool bIsMissing = WorldBuilderStatementTexts::GetIsMissing(Document(), Catalog(), Statement, Info.Field, Triggers().GetTrigger());
	const EWorldBuilderFieldType Type = WorldBuilderFields::GetType(Info.Field);
	if (Type == EWorldBuilderFieldType::Number)
	{
		if (WorldBuilderNumbers::GetIsCalculated(Statement, Info.Field))
		{
			AddCalculatedField(Body, Statement, Info);
			return;
		}
		AddNumberField(Body, Statement, Info);
		return;
	}
	Parts().AddNote(Body, Info.Label, bIsMissing);
	if (Type == EWorldBuilderFieldType::Text)
	{
		AddTextField(Body, Statement, Info.Field);
		return;
	}
	if (Type == EWorldBuilderFieldType::Owners)
	{
		AddOwnersField(Body, Statement);
		return;
	}
	const bool bFitsButtons = Type == EWorldBuilderFieldType::Choice
		&& WorldBuilderFields::GetChoiceCount(Info.Field) <= WorldBuilderTriggerFieldsPrivate::MostButtons;
	if (bFitsButtons)
	{
		AddChoiceField(Body, Statement, Info);
		return;
	}
	AddPickedField(Body, Statement, Info.Field);
}

UWorldBuilderField* UW_WorldBuilderTriggers::AddNumberField(UPanelWidget& Body, const FWorldBuilderStatement& Statement,
                                                            const FWorldBuilderFieldInfo& Info)
{
	using namespace WorldBuilderTriggerFieldsPrivate;
	const EWorldBuilderField Field = Info.Field;
	FWorldBuilderNumberSetup Setup;
	Setup.Label = Info.Label;
	Setup.Min = Info.Min;
	Setup.Max = Info.Max;
	Setup.SliderMin = Info.SliderMin;
	Setup.SliderMax = Info.SliderMax;
	Setup.Step = Info.Step;
	Setup.Value = Statement.GetNumber(Field);
	Setup.bIsTime = Field == EWorldBuilderField::Minutes || Field == EWorldBuilderField::Seconds;
	Setup.BoxScale = Field == EWorldBuilderField::Minutes ? WorldBuilderNumberRow::MinutesScale : 1.f;
	Setup.Unit = GetUnitSign(Field);
	if (Statement.Kind == EWorldBuilderStatementKind::WaitUntil)
	{
		Setup.Word = [](const float Seconds) { return Seconds <= 0.f ? LOCTEXT("NoLongestWait", "no limit") : FText(); };
	}
	if (WorldBuilderNumbers::GetCanCalculate(Statement.Kind, Field))
	{
		Setup.Calculate = [this, Field]
		{
			RunNextTick([this, Field] { OpenSourcePicker([this, Field](const EWorldBuilderStatementKind Source) { Triggers().AddStep(Field, Source); }); });
		};
	}
	Setup.Action = [this, Field](const float Value, const bool bIsFinal)
	{
		Triggers().EditStatement(GetEditLabel(), [Field, Value](FWorldBuilderStatement& Changed) { Changed.SetNumber(Field, Value); }, bIsFinal);
	};
	return WorldBuilderNumberRow::Add(Parts(), Body, Setup);
}

void UW_WorldBuilderTriggers::AddOwnersField(UPanelWidget& Body, const FWorldBuilderStatement& Statement)
{
	const EWorldBuilderMapType Type = Document().Header.Type;
	TArray<EWorldBuilderOwner> Owners = WorldBuilderStatementTexts::ListBases(Document());
	const bool bHasLostEnemy = not Owners.Contains(EWorldBuilderOwner::Enemy)
		&& (Statement.Bases & WorldBuilderFields::GetOwnerBit(EWorldBuilderOwner::Enemy)) != 0;
	if (bHasLostEnemy)
	{
		// What is chosen already must stay visible.
		Owners.Add(EWorldBuilderOwner::Enemy);
	}
	uint8 Known = 0;
	for (const EWorldBuilderOwner Owner : Owners)
	{
		Known |= WorldBuilderFields::GetOwnerBit(Owner);
	}
	for (const EWorldBuilderOwner Owner : Owners)
	{
		const uint8 Bit = WorldBuilderFields::GetOwnerBit(Owner);
		Parts().AddCheck(Body, WorldBuilderOwners::GetName(Owner, Type), (Statement.Bases & Bit) != 0, [this, Bit, Known]
		{
			RunNextTick([this, Bit, Known]
			{
				Triggers().EditStatement(WorldBuilderTriggerFieldsPrivate::GetEditLabel(), [Bit, Known](FWorldBuilderStatement& Changed)
				{
					// From now on it is what the player sees, not every player that the map could have.
					Changed.Bases = static_cast<uint8>((Changed.Bases ^ Bit) & Known);
				});
				if (GetIsPopupOpen())
				{
					// The checks of a window are only drawn once.
					OpenValuePicker(EWorldBuilderField::Bases);
				}
			});
		});
	}
}

void UW_WorldBuilderTriggers::ShowKeptText(const EWorldBuilderField Field, const FText& Kept) const
{
	UWidget* const Box = M_FieldWidgets.FindRef(Field).Get();
	if (UWorldBuilderField* const Line = Cast<UWorldBuilderField>(Box))
	{
		Line->SetText(Kept);
	}
	if (UWorldBuilderTextArea* const Area = Cast<UWorldBuilderTextArea>(Box))
	{
		Area->SetText(Kept);
	}
}

void UW_WorldBuilderTriggers::AddTextField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	using namespace WorldBuilderTriggerFieldsPrivate;
	const FString& Current = Statement.GetText(Field);
	// Only the words themselves can hold the numbers of variables.
	const bool bHasVariables = Field == EWorldBuilderField::Text;
	const int32 MaxLength = WorldBuilderStatements::GetMaxTextLength(Statement.Kind, Field);
	const auto Change = [this, Field, bHasVariables, MaxLength](const FText& Typed)
	{
		constexpr bool bIsFinal = false;
		FString Text = bHasVariables ? WorldBuilderVariableTexts::ReadNames(Typed.ToString(), Document().Mission.Variables, Triggers().GetTrigger())
			               : Typed.ToString();
		if (bHasVariables && Text.Len() > MaxLength)
		{
			WorldBuilderVariableTexts::Shorten(Text, MaxLength);
			ShowKeptText(Field, FText::FromString(WorldBuilderVariableTexts::FillNames(Text, Document().Mission.Variables, Triggers().GetTrigger())));
		}
		Triggers().EditStatement(GetEditLabel(), [&Text, Field](FWorldBuilderStatement& Changed) { Changed.EditText(Field) = Text; }, bIsFinal);
	};
	const FString Shown = bHasVariables ? WorldBuilderVariableTexts::FillNames(Current, Document().Mission.Variables, Triggers().GetTrigger())
		                      : Current;
	// The names of variables take more or less room here than in the map, which decides where the text ends.
	constexpr int32 RoomForNames = 16;
	const int32 MaxShown = bHasVariables ? MaxLength * RoomForNames : MaxLength;
	if (MaxLength < WorldBuilderTriggerLimits::MaxMessageLength)
	{
		// The title of an objective has one line.
		UWorldBuilderField* const Line = Parts().MakeField(FText::FromString(Shown));
		Line->SetHintText(Field == EWorldBuilderField::ElseText ? GetSkipText() : FText());
		M_FieldWidgets.Add(Field, Line);
		Line->InitAction(MaxShown, Change, [this] { Triggers().FinishEdit(); });
		Parts().AddSpaced(Body, *Line, 0.f);
	}
	else
	{
		UWorldBuilderTextArea* const Area = Parts().MakeTextArea(FText::FromString(Shown), FText());
		Area->InitAction(MaxShown, Change, [this] { Triggers().FinishEdit(); });
		M_FieldWidgets.Add(Field, Area);
		Parts().AddSpaced(Body, *Parts().MakeSized(*Area, WholeWidth, MessageHeight), 0.f);
	}
	if (not bHasVariables)
	{
		return;
	}
	constexpr bool bIsActive = false;
	UWorldBuilderButton* const Insert = Parts().MakeButton(LOCTEXT("InsertVariable", "Insert a variable"), bIsActive, [this]
	{
		RunNextTick([this] { OpenTextVariablePicker(); });
	});
	Parts().AddTip(*Insert, LOCTEXT("InsertTip", "The players see its number. Its name between [ ] works too."));
	Parts().AddButtonRow(Body, {Insert});
}

TArray<uint8> UW_WorldBuilderTriggers::ListChoices(const FWorldBuilderStatement& Statement, const FWorldBuilderFieldInfo& Info) const
{
	using namespace WorldBuilderTriggerFieldsPrivate;
	const bool bIsCoop = Document().Header.Type == EWorldBuilderMapType::Coop;
	TArray<uint8> Values;
	for (int32 Index = 0; Index < WorldBuilderFields::GetChoiceCount(Info.Field); ++Index)
	{
		if (not WorldBuilderFields::GetIsChoice(Info.Field, Index))
		{
			continue;
		}
		const uint8 Value = static_cast<uint8>(Index);
		const bool bIsHiddenStrike = Info.Field == EWorldBuilderField::Strike
			&& not GetHasStrike(Statement, static_cast<EWorldBuilderStrike>(Value), Document().Mission.EnemyAI.Faction);
		const EWorldBuilderTriggerSide Side = static_cast<EWorldBuilderTriggerSide>(Value);
		const bool bIsOnlyCoop = Side == EWorldBuilderTriggerSide::FirstPlayer || Side == EWorldBuilderTriggerSide::SecondPlayer;
		const bool bIsHiddenSide = (Info.Field == EWorldBuilderField::Side || Info.Field == EWorldBuilderField::SearchSide)
			&& ((Info.bOnlyPlayers && Side == EWorldBuilderTriggerSide::Enemy) || (bIsOnlyCoop && not bIsCoop));
		const bool bIsHiddenHere = GetIsHiddenHere(Statement, Info.Field, Value, Document().Mission.EnemyAI.Faction);
		// What is chosen already must stay visible.
		if ((not bIsHiddenSide && not bIsHiddenStrike && not bIsHiddenHere) || Statement.GetChoice(Info.Field) == Value)
		{
			Values.Add(Value);
		}
	}
	return Values;
}

void UW_WorldBuilderTriggers::AddChoiceField(UPanelWidget& Body, const FWorldBuilderStatement& Statement,
                                             const FWorldBuilderFieldInfo& Info)
{
	using namespace WorldBuilderTriggerFieldsPrivate;
	const EWorldBuilderField Field = Info.Field;
	TArray<UWorldBuilderButton*> Buttons;
	for (const uint8 Value : ListChoices(Statement, Info))
	{
		Buttons.Add(Parts().MakeButton(WorldBuilderStatementTexts::GetChoiceName(Statement, Field, Value), Statement.GetChoice(Field) == Value,
		                               [this, Field, Value] { RunNextTick([this, Field, Value] { SetFieldChoice(Field, Value); }); }));
	}
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Buttons, ButtonsPerRow);
}

FSoftObjectPath UW_WorldBuilderTriggers::FindPicture(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field) const
{
	if (WorldBuilderFields::GetType(Field) == EWorldBuilderFieldType::Unit)
	{
		const FWorldBuilderUnitEntry* const Unit = Catalog().FindUnit(Statement.GetUnit(Field));
		return Unit ? Unit->Icon.ToSoftObjectPath() : FSoftObjectPath();
	}
	const UW_Portrait* const Portraits = Field == EWorldBuilderField::Speaker ? WorldBuilderStatementTexts::GetPortraits() : nullptr;
	return IsValid(Portraits) ? Portraits->GetPortraitBrush(Statement.Speaker).ToSoftObjectPath() : FSoftObjectPath();
}

void UW_WorldBuilderTriggers::AddPickedField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	using namespace WorldBuilderTriggerFieldsPrivate;
	if (GetHasNoChoices(Statement, Field))
	{
		constexpr bool bIsActive = true;
		Parts().AddButtonRow(Body, {Parts().MakeButton(GetNewText(Field), bIsActive, [this, Field]
		{
			RunNextTick([this, Field] { MakeNew(Field); });
		}, GetCanMakeNew(Field))});
		return;
	}
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	const FSoftObjectPath Picture = FindPicture(Statement, Field);
	if (not Picture.IsNull())
	{
		const FSlateBrush Brush = LoadBrush(Picture);
		const FVector2D PictureSize(Brush.ImageSize);
		const float Aspect = PictureSize.Y > 0.0 ? static_cast<float>(PictureSize.X / PictureSize.Y) : 1.f;
		UWidget* const Image = Parts().MakeSized(*Parts().Steel().MakeImage(Brush), PictureHeight * Aspect, PictureHeight);
		Row->AddChildToHorizontalBox(Image)->SetPadding(FMargin(0.f, 0.f, PictureGap, 0.f));
	}
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	const bool bHasFilm = Field == EWorldBuilderField::Film
		&& not WorldBuilderStatementTexts::GetIsMissing(Document(), Catalog(), Statement, Field, Trigger);
	const bool bIsSkipped = WorldBuilderFields::GetIsElse(Field) && Statement.GetKey(Field) == INDEX_NONE;
	const FText Value = bIsSkipped ? GetSkipText()
		                    : bHasFilm ? WorldBuilderFilmList::GetSummary(WorldBuilderFilmList::Get(Document().Mission.Shots, Statement.GetKey(Field)))
		                    : WorldBuilderStatementTexts::GetValue(Document(), Catalog(), Statement, Field, Trigger);
	const EWorldBuilderSentenceValue OfMatch = WorldBuilderFields::GetType(Field) == EWorldBuilderFieldType::Key
		                                           ? WorldBuilderValueLook::GetKind(Field, Statement.GetKey(Field)) : EWorldBuilderSentenceValue::None;
	const TOptional<FLinearColor> Color = OfMatch == EWorldBuilderSentenceValue::None ? TOptional<FLinearColor>()
		                                      : WorldBuilderValueLook::GetColor(OfMatch);
	UHorizontalBoxSlot* const ValueSlot = Row->AddChildToHorizontalBox(Parts().MakeDropdown(Value, [this, Field]
	{
		RunNextTick([this, Field] { OpenValuePicker(Field); });
	}, Color));
	M_FieldWidgets.Add(Field, Row);
	ValueSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ValueSlot->SetVerticalAlignment(VAlign_Center);
	Parts().AddSpaced(Body, *Row, 0.f);
	if (WorldBuilderFields::GetIsMapKey(Field) && not bIsSkipped)
	{
		AddMapButtons(Body, Statement, Field);
	}
	if (bHasFilm)
	{
		AddFilmButtons(Body, Statement);
	}
}

bool UW_WorldBuilderTriggers::GetHasNoChoices(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field) const
{
	// A place can also be that of a unit, and a search without a region looks at the whole map.
	const bool bIsPlainPlace = Field == EWorldBuilderField::Place && Statement.Place.Kind == EWorldBuilderPlaceKind::Point;
	const bool bIsKey = WorldBuilderFields::GetType(Field) == EWorldBuilderFieldType::Key && not bIsPlainPlace;
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	// An action does without a value for its Else, and the events are above the line.
	const bool bNeedsNothing = WorldBuilderFields::GetIsElse(Field) || Field == EWorldBuilderField::Event;
	return bIsKey && Trigger && not bNeedsNothing
		&& WorldBuilderStatementTexts::GetIsMissing(Document(), Catalog(), Statement, Field, Trigger)
		&& WorldBuilderTriggerChoices::ListOfMatch(Document(), *Trigger, Triggers().GetPlace(), Statement.Kind, Field).IsEmpty()
		&& WorldBuilderTriggerChoices::List(Document(), Catalog(), Field, Trigger).IsEmpty();
}

void UW_WorldBuilderTriggers::AddFilmButtons(UPanelWidget& Body, const FWorldBuilderStatement& Statement)
{
	constexpr bool bIsActive = false;
	const int32 Film = Statement.GetKey(EWorldBuilderField::Film);
	Parts().AddButtonRow(Body, {
		Parts().MakeButton(LOCTEXT("PlayFilm", "Play"), bIsActive, [this, Film]
		{
			RunNextTick([this, Film] { M_Builder->PlayFilm(Film); });
		}),
		Parts().MakeButton(LOCTEXT("EditShots", "Edit shots"), bIsActive, [this, Film]
		{
			RunNextTick([this, Film] { M_Builder->EditFilmOfTrigger(Film); });
		})
	});
}

FText UW_WorldBuilderTriggers::GetNewText(const EWorldBuilderField Field)
{
	if (WorldBuilderFields::GetIsVariable(Field))
	{
		return LOCTEXT("NewVariable", "New variable");
	}
	switch (Field)
	{
	case EWorldBuilderField::Region:
	case EWorldBuilderField::SearchRegion: return LOCTEXT("NewRegion", "New region");
	case EWorldBuilderField::Place:
	case EWorldBuilderField::ElsePlace:
	case EWorldBuilderField::SecondPoint:
	case EWorldBuilderField::NearPoint: return LOCTEXT("NewPoint", "New point");
	case EWorldBuilderField::Force:
	case EWorldBuilderField::Route:
	case EWorldBuilderField::ElseAttackers:
	case EWorldBuilderField::Attackers: return LOCTEXT("NewForce", "New force");
	case EWorldBuilderField::Target:
	case EWorldBuilderField::AnyUnits:
	case EWorldBuilderField::ElseTarget:
	case EWorldBuilderField::Foe:
	case EWorldBuilderField::PlacedUnit: return LOCTEXT("NewTarget", "New unit or building");
	case EWorldBuilderField::Objective: return LOCTEXT("NewObjective", "New objective");
	case EWorldBuilderField::Trigger: return LOCTEXT("NewTrigger", "New trigger");
	default: return LOCTEXT("NewFilm", "New film");
	}
}

bool UW_WorldBuilderTriggers::GetCanMakeNew(const EWorldBuilderField Field) const
{
	const FWorldBuilderMission& Mission = Document().Mission;
	if (WorldBuilderFields::GetIsVariable(Field))
	{
		return Triggers().GetCanAddVariable();
	}
	switch (Field)
	{
	case EWorldBuilderField::Event: return false;
	case EWorldBuilderField::Objective: return Mission.Objectives.Num() < WorldBuilderMissionLimits::MaxObjectives;
	case EWorldBuilderField::Trigger: return Mission.Triggers.Num() < WorldBuilderTriggerLimits::MaxTriggers;
	case EWorldBuilderField::Region:
	case EWorldBuilderField::SearchRegion:
	case EWorldBuilderField::Place:
	case EWorldBuilderField::ElsePlace:
	case EWorldBuilderField::SecondPoint:
	case EWorldBuilderField::NearPoint: return Mission.Points.Num() < WorldBuilderMissionLimits::MaxPoints;
	case EWorldBuilderField::Force:
	case EWorldBuilderField::Route:
	case EWorldBuilderField::ElseAttackers:
	case EWorldBuilderField::Attackers: return Mission.Groups.Num() < WorldBuilderMissionLimits::MaxGroups;
	case EWorldBuilderField::Film:
		// Skirmish maps have no films.
		return Document().Header.Type != EWorldBuilderMapType::Skirmish && Mission.Shots.Num() < WorldBuilderShotLimits::MaxShots && WorldBuilderFilmList::FindFree(Mission) != INDEX_NONE;
	default: return true;
	}
}

void UW_WorldBuilderTriggers::MakeNew(const EWorldBuilderField Field)
{
	Triggers().FinishEdit();
	if (WorldBuilderFields::GetIsVariable(Field))
	{
		Triggers().AddVariableForLine(Field);
		return;
	}
	if (Field == EWorldBuilderField::Trigger)
	{
		Triggers().AddTriggerForLine();
		return;
	}
	M_Builder->MakeForTrigger(Field);
}

void UW_WorldBuilderTriggers::AddMapButtons(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	const FWorldBuilderTriggerChoice Choice =
		WorldBuilderTriggerChoices::Get(Document(), Catalog(), Field, Statement.GetKey(Field), Triggers().GetTrigger());
	constexpr bool bIsActive = false;
	Parts().AddButtonRow(Body, {
		Parts().MakeButton(LOCTEXT("ChooseOnMap", "Choose on the map"), bIsActive, [this, Field]
		{
			RunNextTick([this, Field] { Triggers().StartPick(Field); });
		}),
		Parts().MakeButton(LOCTEXT("ShowOnMap", "Show on the map"), bIsActive, [this, Place = Choice.Place]
		{
			RunNextTick([this, Place]
			{
				Triggers().StartLook();
				M_Builder->ShowPlace(Place.GetValue());
			});
		}, Choice.Place.IsSet())
	});
}

void UW_WorldBuilderTriggers::SetFieldKey(const EWorldBuilderField Field, const int32 Key)
{
	Triggers().EditStatement(WorldBuilderTriggerFieldsPrivate::GetEditLabel(), [Field, Key](FWorldBuilderStatement& Changed)
	{
		Changed.SetKey(Field, Key);
	});
}

void UW_WorldBuilderTriggers::SetFieldChoice(const EWorldBuilderField Field, const uint8 Value)
{
	Triggers().EditStatement(WorldBuilderTriggerFieldsPrivate::GetEditLabel(), [this, Field, Value](FWorldBuilderStatement& Changed)
	{
		Changed.SetChoice(Field, Value);
		if (Field == EWorldBuilderField::Side)
		{
			(void)WorldBuilderRosters::FitUnit(Changed, EWorldBuilderField::Unit, Catalog(), Document().Mission.EnemyAI.Faction);
		}
		if (Field == EWorldBuilderField::SearchSide)
		{
			(void)WorldBuilderRosters::FitUnit(Changed, EWorldBuilderField::SearchUnit, Catalog(), Document().Mission.EnemyAI.Faction);
		}
		// Another way to find the place asks for other things. A point that is gone stays empty until somebody chooses one.
		const bool bAsksForOthers = Field == EWorldBuilderField::PlaceKind || Field == EWorldBuilderField::NearKind
			|| Field == EWorldBuilderField::SearchType || Field == EWorldBuilderField::SearchPick;
		if (bAsksForOthers)
		{
			Triggers().FillPlace(Changed);
		}
	});
}

#undef LOCTEXT_NAMESPACE
