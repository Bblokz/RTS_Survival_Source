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
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "Slate/SlateBrushAsset.h"
#include "W_WorldBuilder.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderNumberRow.h"
#include "WorldBuilderPanelParts.h"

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

	bool GetHasStrike(const FWorldBuilderStatement& Statement, const EWorldBuilderStrike Strike)
	{
		const bool bIsEnemy = Statement.Side == EWorldBuilderTriggerSide::Enemy;
		const bool bIsGift = Statement.Kind == EWorldBuilderStatementKind::GrantStrike;
		return WorldBuilderStrikes::GetHasSide(Strike, bIsEnemy) && (not bIsGift || WorldBuilderStrikes::GetCanBeGiven(Strike));
	}

	/** @return What stands behind the number of a field, or nothing. */
	FText GetUnitSign(const EWorldBuilderField Field)
	{
		switch (Field)
		{
		case EWorldBuilderField::Percent:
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
	const bool bIsMissing = WorldBuilderStatementTexts::GetIsMissing(Document(), Catalog(), Statement, Info.Field);
	const EWorldBuilderFieldType Type = WorldBuilderFields::GetType(Info.Field);
	if (Type == EWorldBuilderFieldType::Number)
	{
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

void UW_WorldBuilderTriggers::AddTextField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	using namespace WorldBuilderTriggerFieldsPrivate;
	const FString& Current = Statement.GetText(Field);
	// Only the words themselves can hold the numbers of variables.
	const bool bHasVariables = Field == EWorldBuilderField::Text;
	const auto Change = [this, Field, bHasVariables](const FText& Typed)
	{
		constexpr bool bIsFinal = false;
		const FString Text = bHasVariables ? WorldBuilderVariableTexts::ReadNames(Typed.ToString(), Document().Mission.Variables)
			                     : Typed.ToString();
		Triggers().EditStatement(GetEditLabel(), [&Text, Field](FWorldBuilderStatement& Changed) { Changed.EditText(Field) = Text; }, bIsFinal);
	};
	const FString Shown = bHasVariables ? WorldBuilderVariableTexts::FillNames(Current, Document().Mission.Variables) : Current;
	const int32 MaxLength = WorldBuilderStatements::GetMaxTextLength(Statement.Kind, Field);
	// The names of variables take more room here than in the map.
	const int32 MaxShown = MaxLength + FMath::Max(Shown.Len() - Current.Len(), 0);
	if (MaxLength < WorldBuilderTriggerLimits::MaxMessageLength)
	{
		// The title of an objective has one line.
		UWorldBuilderField* const Line = Parts().MakeField(FText::FromString(Shown));
		Line->InitAction(MaxShown, Change, [this] { Triggers().FinishEdit(); });
		Parts().AddSpaced(Body, *Line, 0.f);
	}
	else
	{
		UWorldBuilderTextArea* const Area = Parts().MakeTextArea(FText::FromString(Shown), FText());
		Area->InitAction(MaxShown, Change, [this] { Triggers().FinishEdit(); });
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
		const bool bIsHiddenStrike = Info.Field == EWorldBuilderField::Strike && not GetHasStrike(Statement, static_cast<EWorldBuilderStrike>(Value));
		const EWorldBuilderTriggerSide Side = static_cast<EWorldBuilderTriggerSide>(Value);
		const bool bIsOnlyCoop = Side == EWorldBuilderTriggerSide::FirstPlayer || Side == EWorldBuilderTriggerSide::SecondPlayer;
		const bool bIsHiddenSide = Info.Field == EWorldBuilderField::Side
			&& ((Info.bOnlyPlayers && Side == EWorldBuilderTriggerSide::Enemy) || (bIsOnlyCoop && not bIsCoop));
		// What is chosen already must stay visible.
		if ((not bIsHiddenSide && not bIsHiddenStrike) || Statement.GetChoice(Info.Field) == Value)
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
		Buttons.Add(Parts().MakeButton(WorldBuilderStatementTexts::GetChoiceName(Field, Value), Statement.GetChoice(Field) == Value,
		                               [this, Field, Value] { RunNextTick([this, Field, Value] { SetFieldChoice(Field, Value); }); }));
	}
	WorldBuilderPanelParts::AddButtonGrid(Parts(), Body, Buttons, ButtonsPerRow);
}

FSoftObjectPath UW_WorldBuilderTriggers::FindPicture(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field) const
{
	if (Field == EWorldBuilderField::Unit)
	{
		const FWorldBuilderUnitEntry* const Unit = Catalog().FindUnit(Statement.UnitId);
		return Unit ? Unit->Icon.ToSoftObjectPath() : FSoftObjectPath();
	}
	const UW_Portrait* const Portraits = Field == EWorldBuilderField::Speaker ? WorldBuilderStatementTexts::GetPortraits() : nullptr;
	return IsValid(Portraits) ? Portraits->GetPortraitBrush(Statement.Speaker).ToSoftObjectPath() : FSoftObjectPath();
}

void UW_WorldBuilderTriggers::AddPickedField(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	using namespace WorldBuilderTriggerFieldsPrivate;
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
	const FText Value = WorldBuilderStatementTexts::GetValue(Document(), Catalog(), Statement, Field);
	UHorizontalBoxSlot* const ValueSlot = Row->AddChildToHorizontalBox(Parts().MakeDropdown(Value, [this, Field]
	{
		RunNextTick([this, Field] { OpenValuePicker(Field); });
	}));
	ValueSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ValueSlot->SetVerticalAlignment(VAlign_Center);
	Parts().AddSpaced(Body, *Row, 0.f);
	if (WorldBuilderFields::GetIsMapKey(Field))
	{
		AddMapButtons(Body, Statement, Field);
	}
}

void UW_WorldBuilderTriggers::AddMapButtons(UPanelWidget& Body, const FWorldBuilderStatement& Statement, const EWorldBuilderField Field)
{
	const FWorldBuilderTriggerChoice Choice =
		WorldBuilderTriggerChoices::Get(Document(), Catalog(), Field, Statement.GetKey(Field));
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
	Triggers().EditStatement(WorldBuilderTriggerFieldsPrivate::GetEditLabel(), [Field, Value](FWorldBuilderStatement& Changed)
	{
		Changed.SetChoice(Field, Value);
	});
}

#undef LOCTEXT_NAMESPACE
