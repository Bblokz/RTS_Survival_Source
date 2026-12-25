// Copyright (C) Bas Blokzijl - All rights reserved.

// What only the match knows, on the trigger screen: the values below an event or action, the box beside the fields that puts
// them into a field, and what an action does without them.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderUnknownValues.h"
#include "Rendering/DrawElements.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderValueLook.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerValues"

namespace WorldBuilderTriggerValuesScreenPrivate
{
	using EField = EWorldBuilderField;

	constexpr float WholeWidth = 0.f;
	constexpr float ValueIndent = 34.f;
	constexpr float NameWidth = 254.f;
	// Of a line, up to its picture: see AddLine.
	constexpr float LineLeft = 6.f;
	constexpr float TypeGap = 14.f;

	constexpr float MarkSize = 22.f;
	constexpr float MarkGap = 8.f;
	const FLinearColor MarkFill(0.06f, 0.035f, 0.005f, 1.f);

	constexpr float FoldHeight = 26.f;
	constexpr float FoldPadding = 14.f;
	constexpr float FoldArrowWidth = 12.f;
	constexpr float FoldArrowGap = 8.f;
	const FLinearColor QuietFill(0.02f, 0.025f, 0.03f, 1.f);

	constexpr float BoxTop = 26.f;
	const FMargin BoxPadding(8.f, 8.f);
	constexpr float RowHeight = 36.f;
	constexpr float RowGap = 4.f;
	constexpr float RowIcon = 24.f;
	const FMargin RowPadding(8.f, 0.f);
	const FLinearColor BoxFill(0.006f, 0.01f, 0.014f, 1.f);
	const FLinearColor RowFill(0.025f, 0.04f, 0.055f, 1.f);
	const FLinearColor RowRim(0.09f, 0.13f, 0.17f, 1.f);
	constexpr float DimOpacity = 0.4f;

	// What is drawn over the lines.
	constexpr float LineThickness = 2.f;
	constexpr double BranchLeft = 16.0;
	constexpr double BranchLength = 11.0;
	constexpr double ArrowReach = 13.0;
	constexpr double ArrowHead = 6.0;

	FIntVector MakeOpenKey(const int32 TriggerId, const FWorldBuilderStatementPlace& Place)
	{
		constexpr int32 PartsPerRole = 8;
		return FIntVector(TriggerId, static_cast<int32>(Place.Role) * PartsPerRole + static_cast<int32>(Place.Part), Place.Index);
	}

	bool GetIsMade(const FWorldBuilderEventValue& Value)
	{
		return WorldBuilderFields::GetMadeOf(Value.Key) != INDEX_NONE;
	}

	FButtonStyle MakePlate(const FLinearColor& Fill, const FLinearColor& Rim)
	{
		const FSlateBrush Hovered = RTSSteel::RoundedBrush(WorldBuilderValueLook::GetFill(), WorldBuilderValueLook::GetRim());
		return RTSSteel::ButtonLook(RTSSteel::RoundedBrush(Fill, Rim), Hovered, Hovered);
	}

	void FillButton(UWorldBuilderButton& Button, UWidget& Content, const FMargin& Around)
	{
		Button.SetContent(&Content);
		if (UButtonSlot* const ContentSlot = Cast<UButtonSlot>(Content.Slot))
		{
			ContentSlot->SetPadding(Around);
			ContentSlot->SetHorizontalAlignment(HAlign_Fill);
			ContentSlot->SetVerticalAlignment(VAlign_Fill);
		}
	}

	/** @return Where a widget was drawn, in the units of the screen; unset when it never was. */
	TOptional<FBox2D> FindBox(const FGeometry& Screen, const UWidget* const Widget)
	{
		if (not IsValid(Widget))
		{
			return {};
		}
		const FGeometry& Own = Widget->GetPaintSpaceGeometry();
		const FVector2D Size(Own.GetLocalSize());
		if (Size.IsNearlyZero())
		{
			return {};
		}
		return FBox2D(FVector2D(Screen.AbsoluteToLocal(Own.LocalToAbsolute(FVector2D::ZeroVector))),
		              FVector2D(Screen.AbsoluteToLocal(Own.LocalToAbsolute(Size))));
	}

	/** Draws lines in the colour of values. */
	struct FPainter
	{
		const FGeometry& Screen;
		FSlateWindowElementList& Elements;
		int32 Layer = 0;

		void Draw(const TArray<FVector2D>& Points) const
		{
			constexpr bool bIsSmooth = true;
			FSlateDrawElement::MakeLines(Elements, Layer, Screen.ToPaintGeometry(), Points, ESlateDrawEffect::None,
			                             WorldBuilderValueLook::GetRim(), bIsSmooth, LineThickness);
		}

		/** An arrow to the left that ends here. */
		void DrawHead(const FVector2D& Tip) const
		{
			Draw({Tip + FVector2D(ArrowHead, -ArrowHead), Tip, Tip + FVector2D(ArrowHead, ArrowHead)});
		}
	};
}

// --------------------------------------------------------------------------------------- Below an event or action

TArray<FWorldBuilderEventValue> UW_WorldBuilderTriggers::ListValuesOf(const FWorldBuilderStatementPlace& Place) const
{
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	const TArray<FWorldBuilderStatement>* const Lines = Trigger ? &Trigger->GetStatements(Place.Role, Place.Part) : nullptr;
	if (not Lines || not Lines->IsValidIndex(Place.Index) || Place.Role == EWorldBuilderStatementRole::Condition)
	{
		return {};
	}
	const FWorldBuilderStatement& Line = (*Lines)[Place.Index];
	return Place.Role == EWorldBuilderStatementRole::Event ? WorldBuilderEventValues::ListOfEvent(Line)
	                                                       : WorldBuilderEventValues::ListOfAction(*Trigger, Line);
}

bool UW_WorldBuilderTriggers::GetShowsValues(const FWorldBuilderStatementPlace& Place) const
{
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	const EWorldBuilderStatementKind* const Open =
		M_OpenValues.Find(WorldBuilderTriggerValuesScreenPrivate::MakeOpenKey(Triggers().GetSelectedTrigger(), Place));
	const TArray<FWorldBuilderStatement>* const Lines = Trigger ? &Trigger->GetStatements(Place.Role, Place.Part) : nullptr;
	return Open && Lines && Lines->IsValidIndex(Place.Index) && (*Lines)[Place.Index].Kind == *Open;
}

void UW_WorldBuilderTriggers::ToggleValues(const FWorldBuilderStatementPlace& Place)
{
	const FIntVector Key = WorldBuilderTriggerValuesScreenPrivate::MakeOpenKey(Triggers().GetSelectedTrigger(), Place);
	if (GetShowsValues(Place))
	{
		M_OpenValues.Remove(Key);
		return;
	}
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	if (not ListValuesOf(Place).IsEmpty())
	{
		M_OpenValues.Add(Key, Trigger->GetStatements(Place.Role, Place.Part)[Place.Index].Kind);
	}
}

bool UW_WorldBuilderTriggers::GetIsUsedByChosen(const int32 Key, const bool bIsPlace) const
{
	const FWorldBuilderStatement* const Chosen = Triggers().GetLine();
	return Chosen && WorldBuilderEventValues::GetUses(*Chosen, Key, bIsPlace);
}

UWidget* UW_WorldBuilderTriggers::MakeQuestionMark(const FText& Tip, TFunction<void()> Select)
{
	using namespace WorldBuilderTriggerValuesScreenPrivate;
	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	Button->SetStyle(MakePlate(MarkFill, WorldBuilderValueLook::GetRim()));
	constexpr bool bIsPlace = true;
	constexpr bool bIsBold = true;
	UTextBlock* const Sign = Parts().Steel().MakeText(LOCTEXT("QuestionMark", "?"), RTSSteel::SmallSize,
	                                                  FSlateColor(WorldBuilderValueLook::GetColor(bIsPlace)), bIsBold);
	Sign->SetJustification(ETextJustify::Center);
	Button->SetContent(Sign);
	if (UButtonSlot* const SignSlot = Cast<UButtonSlot>(Sign->Slot))
	{
		SignSlot->SetPadding(FMargin(0.f));
		SignSlot->SetHorizontalAlignment(HAlign_Center);
		SignSlot->SetVerticalAlignment(VAlign_Center);
	}
	Parts().AddTip(*Button, Tip);
	Button->InitAction([this, Select = MoveTemp(Select)] { RunNextTick(Select); });
	return Parts().MakeSized(*Button, MarkSize, MarkSize);
}

void UW_WorldBuilderTriggers::AddValueMarks(UHorizontalBox& Row, const FWorldBuilderStatement& Statement,
                                            const FWorldBuilderStatementPlace& Place, const bool bIsInColumn)
{
	using namespace WorldBuilderTriggerValuesScreenPrivate;
	const auto Add = [&Row](UWidget* const Widget)
	{
		UHorizontalBoxSlot* const WidgetSlot = Row.AddChildToHorizontalBox(Widget);
		WidgetSlot->SetVerticalAlignment(VAlign_Center);
		WidgetSlot->SetPadding(FMargin(MarkGap, 0.f, 0.f, 0.f));
	};
	const FText Unknown = WorldBuilderUnknownValues::ExplainLine(Document(), Catalog(), *Triggers().GetTrigger(), Statement);
	if (not Unknown.IsEmpty())
	{
		Add(MakeQuestionMark(Unknown, [this, Place] { Triggers().SelectStatement(Place); }));
	}
	const TArray<FWorldBuilderEventValue> Values = ListValuesOf(Place);
	if (Values.IsEmpty())
	{
		return;
	}
	if (not bIsInColumn)
	{
		Row.AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>())->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	const bool bIsOpen = GetShowsValues(Place);
	const bool bIsUsed = not bIsOpen && Values.ContainsByPredicate([this](const FWorldBuilderEventValue& Value)
	{
		return GetIsUsedByChosen(Value.Key, Value.bIsPlace);
	});
	UWorldBuilderButton* const Fold = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	Fold->SetStyle(MakePlate(bIsUsed || bIsOpen ? WorldBuilderValueLook::GetFill() : QuietFill, WorldBuilderValueLook::GetRim()));
	const FText Count = bIsInColumn ? FText::AsNumber(Values.Num())
		                    : FText::Format(LOCTEXT("ValueCount", "{0} {0}|plural(one=value,other=values)"), Values.Num());
	constexpr bool bIsPlace = true;
	constexpr bool bIsBold = true;
	UHorizontalBox* const Label = WidgetTree->ConstructWidget<UHorizontalBox>();
	Label->AddChildToHorizontalBox(Parts().Steel().MakeText(Count, RTSSteel::SmallSize,
	                                                        FSlateColor(WorldBuilderValueLook::GetColor(bIsPlace)), bIsBold))
	     ->SetVerticalAlignment(VAlign_Center);
	UHorizontalBoxSlot* const ArrowSlot = Label->AddChildToHorizontalBox(
		Parts().MakeSized(*WidgetTree->ConstructWidget<USpacer>(), FoldArrowWidth, FoldArrowWidth));
	ArrowSlot->SetPadding(FMargin(FoldArrowGap, 0.f, 0.f, 0.f));
	ArrowSlot->SetVerticalAlignment(VAlign_Center);
	M_FoldArrows.Add({ArrowSlot->GetContent(), bIsOpen});
	FillButton(*Fold, *Parts().MakeSized(*Label, WholeWidth, FoldHeight), FMargin(FoldPadding, 0.f));
	Fold->InitAction([this, Place] { RunNextTick([this, Place] { ToggleValues(Place); }); });
	Add(Fold);
}

void UW_WorldBuilderTriggers::AddValueLines(UPanelWidget& Body, const FWorldBuilderStatementPlace& Place, const FWorldBuilderLineLook& Above)
{
	using namespace WorldBuilderTriggerValuesScreenPrivate;
	if (not GetShowsValues(Place))
	{
		return;
	}
	const TArray<FWorldBuilderEventValue> Values = ListValuesOf(Place);
	for (int32 Index = 0; Index < Values.Num(); ++Index)
	{
		const FWorldBuilderEventValue& Value = Values[Index];
		FWorldBuilderLineLook Look;
		Look.Text = Value.Name;
		Look.Icon = WorldBuilderValueLook::GetIcon(Value.Key, Value.bIsPlace);
		Look.Color = FSlateColor(WorldBuilderValueLook::GetColor(Value.bIsPlace));
		Look.bIsBold = true;
		Look.bIsLit = GetIsUsedByChosen(Value.Key, Value.bIsPlace);
		Look.Indent = Above.Indent + ValueIndent;
		Look.TextWidth = Above.bWraps ? 0.f : NameWidth;
		UHorizontalBox* const Row = AddLine(Body, Look, [this, Place] { Triggers().SelectStatement(Place); });
		M_ValueLines.Add({M_Lines.Last().Widget, LineLeft + Look.Indent, Index + 1 == Values.Num(), Look.bIsLit});
		const int32 Uses = WorldBuilderEventValues::CountUses(*Triggers().GetTrigger(), Value.Key, Value.bIsPlace);
		if (not Above.bWraps)
		{
			UHorizontalBoxSlot* const TypeSlot = Row->AddChildToHorizontalBox(
				Parts().Steel().MakeText(WorldBuilderValueLook::GetTypeName(Value.bIsPlace), RTSSteel::SmallSize, M_Skin.Muted()));
			TypeSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			TypeSlot->SetVerticalAlignment(VAlign_Center);
			TypeSlot->SetPadding(FMargin(TypeGap, 0.f, 0.f, 0.f));
		}
		if (Uses > 0)
		{
			const FText Count = FText::Format(LOCTEXT("UseCount", "used {0}x"), Uses);
			Row->AddChildToHorizontalBox(Parts().Steel().MakeText(Count, RTSSteel::SmallSize, M_Skin.Muted()))->SetVerticalAlignment(VAlign_Center);
		}
	}
}

// -------------------------------------------------------------------------------------------- Beside the fields

TOptional<EWorldBuilderField> UW_WorldBuilderTriggers::FindFieldFor(const FWorldBuilderStatement& Statement,
                                                                    const FWorldBuilderEventValue& Value)
{
	const FWorldBuilderStatementInfo& Info = WorldBuilderStatements::Get(Statement.Kind);
	TOptional<EWorldBuilderField> First;
	TOptional<EWorldBuilderField> Empty;
	bool bHasText = false;
	WorldBuilderStatements::ForEachField(Statement, [&](const FWorldBuilderFieldInfo& Each)
	{
		bHasText |= Each.Field == EWorldBuilderField::Text;
		if (not Info.GetCanNameCause(Each.Field) || not WorldBuilderEventValues::GetFits(Each.Field, Value))
		{
			return;
		}
		First = First.IsSet() ? First : Each.Field;
		const bool bIsEmpty = Statement.GetKey(Each.Field) == INDEX_NONE;
		Empty = bIsEmpty && not Empty.IsSet() ? Each.Field : Empty;
	});
	if (First.IsSet())
	{
		return Empty.IsSet() ? Empty : First;
	}
	// The action finds its place in another way now.
	const bool bCanBePlace = Value.bIsPlace && WorldBuilderStatements::GetHasPlace(Statement.Kind) && Info.GetCanNameCause(EWorldBuilderField::Place);
	if (bCanBePlace)
	{
		return EWorldBuilderField::Place;
	}
	return bHasText && not Value.bIsPlace ? TOptional<EWorldBuilderField>(EWorldBuilderField::Text) : TOptional<EWorldBuilderField>();
}

bool UW_WorldBuilderTriggers::UseValue(const int32 Key, const bool bIsPlace)
{
	const FWorldBuilderStatement* const Statement = Triggers().GetStatement();
	FWorldBuilderEventValue Value;
	Value.Key = Key;
	Value.bIsPlace = bIsPlace;
	const TOptional<EWorldBuilderField> Field = Statement ? FindFieldFor(*Statement, Value) : TOptional<EWorldBuilderField>();
	if (not Field.IsSet())
	{
		return false;
	}
	if (*Field == EWorldBuilderField::Text)
	{
		InsertVariable(WorldBuilderVariableTexts::GetIdOfEvent(Key));
		return true;
	}
	Triggers().EditStatement(LOCTEXT("UseValue", "Use a value of the event"), [Field, Key](FWorldBuilderStatement& Changed)
	{
		if (not WorldBuilderStatements::FindField(Changed, *Field))
		{
			Changed.Place = FWorldBuilderPlace();
		}
		Changed.SetKey(*Field, Key);
	});
	return true;
}

void UW_WorldBuilderTriggers::AddValueBox(const FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderTriggerValuesScreenPrivate;
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	const FWorldBuilderStatementPlace& Place = Triggers().GetPlace();
	if (not Trigger || Place.Role == EWorldBuilderStatementRole::Event)
	{
		return;
	}
	TArray<FWorldBuilderEventValue> OfEvents;
	TArray<FWorldBuilderEventValue> OfActions;
	bool bFitsAny = false;
	for (const FWorldBuilderEventValue& Value : WorldBuilderEventValues::ListFor(*Trigger, Place.Role, Place.Part, Place.Index))
	{
		bFitsAny |= FindFieldFor(Statement, Value).IsSet();
		(GetIsMade(Value) ? OfActions : OfEvents).Add(Value);
	}
	if (not bFitsAny)
	{
		return;
	}
	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>();
	Plate->SetBrush(RTSSteel::RoundedBrush(BoxFill, WorldBuilderValueLook::GetRim()));
	Plate->SetPadding(BoxPadding);
	UVerticalBox* const Body = WidgetTree->ConstructWidget<UVerticalBox>();
	Plate->SetContent(Body);
	AddValueRows(*Body, Statement, LOCTEXT("FromEvent", "From the event"), TEXT("TriggerEvent"), OfEvents);
	AddValueRows(*Body, Statement, LOCTEXT("FromActions", "From the actions above"), TEXT("TriggerAction"), OfActions);
	Parts().AddSpaced(*M_Widgets.About, *Plate, BoxTop);
}

void UW_WorldBuilderTriggers::AddValueRows(UVerticalBox& Body, const FWorldBuilderStatement& Statement, const FText& Heading,
                                           const TCHAR* const Icon, const TArray<FWorldBuilderEventValue>& Values)
{
	using namespace WorldBuilderTriggerValuesScreenPrivate;
	if (Values.IsEmpty())
	{
		return;
	}
	UHorizontalBox* const Title = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTexture2D* const Picture = LoadIcon(Icon);
	UWidget* const Image = Parts().Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	Title->AddChildToHorizontalBox(Parts().MakeSized(*Image, RowIcon, RowIcon))->SetVerticalAlignment(VAlign_Center);
	constexpr bool bIsBold = true;
	UHorizontalBoxSlot* const NameSlot = Title->AddChildToHorizontalBox(
		Parts().Steel().MakeText(Heading, RTSSteel::SmallSize, M_Skin.Bright(), bIsBold));
	NameSlot->SetVerticalAlignment(VAlign_Center);
	NameSlot->SetPadding(FMargin(MarkGap, 0.f, 0.f, 0.f));
	Parts().AddSpaced(Body, *Title, Body.GetChildrenCount() > 0 ? RowPadding.Left : 0.f);
	TArray<FWorldBuilderEventValue> Sorted = Values;
	Sorted.StableSort([&Statement](const FWorldBuilderEventValue& First, const FWorldBuilderEventValue& Second)
	{
		return FindFieldFor(Statement, First).IsSet() && not FindFieldFor(Statement, Second).IsSet();
	});
	for (const FWorldBuilderEventValue& Value : Sorted)
	{
		AddValueRow(Body, Statement, Value);
	}
}

void UW_WorldBuilderTriggers::AddValueRow(UVerticalBox& Body, const FWorldBuilderStatement& Statement, const FWorldBuilderEventValue& Value)
{
	using namespace WorldBuilderTriggerValuesScreenPrivate;
	const TOptional<EField> Field = FindFieldFor(Statement, Value);
	const bool bIsUsed = WorldBuilderEventValues::GetUses(Statement, Value.Key, Value.bIsPlace);
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	const auto Add = [Row](UWidget* const Widget, const float Gap)
	{
		UHorizontalBoxSlot* const WidgetSlot = Row->AddChildToHorizontalBox(Widget);
		WidgetSlot->SetVerticalAlignment(VAlign_Center);
		WidgetSlot->SetPadding(FMargin(Gap, 0.f, 0.f, 0.f));
		return WidgetSlot;
	};
	UTexture2D* const Picture = LoadIcon(WorldBuilderValueLook::GetIcon(Value.Key, Value.bIsPlace));
	UWidget* const Image = Parts().Steel().MakeImage(Picture ? RTSSteel::WholeBrush(Picture) : RTSSteel::EmptyBrush());
	Add(Parts().MakeSized(*Image, RowIcon, RowIcon), 0.f);
	const FSlateColor Color = Field.IsSet() ? FSlateColor(WorldBuilderValueLook::GetColor(Value.bIsPlace)) : M_Skin.Muted();
	UTextBlock* const Name = Parts().Steel().MakeText(Value.Name, RTSSteel::SmallSize, Color, Field.IsSet());
	Name->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Name->SetClipping(EWidgetClipping::ClipToBounds);
	Add(Name, MarkGap)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	const auto Use = [this, Key = Value.Key, bIsPlace = Value.bIsPlace] { UseValue(Key, bIsPlace); };
	const FText Unknown = WorldBuilderUnknownValues::Explain(Document(), Catalog(), *Triggers().GetTrigger(), Statement, Value.Key,
	                                                         Value.bIsPlace);
	if (Field.IsSet() && not Unknown.IsEmpty())
	{
		Add(MakeQuestionMark(Unknown, Use), MarkGap);
	}
	const FText Right = not Field.IsSet() ? WorldBuilderValueLook::GetTypeName(Value.bIsPlace) : bIsUsed ? FText() : LOCTEXT("Use", "Use");
	Add(Parts().Steel().MakeText(Right, RTSSteel::SmallSize, M_Skin.Muted()), MarkGap);
	UWidget* const Sized = Parts().MakeSized(*Row, WholeWidth, RowHeight);
	if (not Field.IsSet())
	{
		Row->SetRenderOpacity(DimOpacity);
		Parts().AddSpaced(Body, *Sized, RowGap);
		return;
	}
	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	Button->SetStyle(bIsUsed ? MakePlate(WorldBuilderValueLook::GetFill(), WorldBuilderValueLook::GetRim()) : MakePlate(RowFill, RowRim));
	FillButton(*Button, *Sized, RowPadding);
	Button->InitAction([this, Use] { RunNextTick(Use); });
	Parts().AddSpaced(Body, *Button, RowGap);
	M_ValueButtons.Add({Button, *Field});
}

// ------------------------------------------------------------------------------------------------ Without a value

void UW_WorldBuilderTriggers::AddElseFields(const FWorldBuilderStatement& Statement)
{
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	const TArray<EWorldBuilderField> Fields =
		Trigger ? WorldBuilderUnknownValues::ListElseFields(Document(), *Trigger, Statement) : TArray<EWorldBuilderField>();
	for (const EWorldBuilderField Field : Fields)
	{
		const FText Label = Fields.Num() == 1 ? LOCTEXT("IfUnknown", "If unknown")
			                    : Field == EWorldBuilderField::ElsePlace ? LOCTEXT("IfPlaceUnknown", "If the place is unknown")
			                    : Field == EWorldBuilderField::ElseText ? LOCTEXT("IfNameUnknown", "If the name is unknown")
			                    : LOCTEXT("IfUnitUnknown", "If the unit is unknown");
		AddElseField(Statement, Field, Label);
	}
}

void UW_WorldBuilderTriggers::AddElseField(const FWorldBuilderStatement& Statement, const EWorldBuilderField Field, const FText& Label)
{
	Parts().AddNote(*M_Widgets.Fields, Label);
	if (Field == EWorldBuilderField::ElseText)
	{
		AddTextField(*M_Widgets.Fields, Statement, Field);
		return;
	}
	AddPickedField(*M_Widgets.Fields, Statement, Field);
}

void UW_WorldBuilderTriggers::OpenElsePicker(const EWorldBuilderField Field)
{
	const FWorldBuilderStatement& Statement = *Triggers().GetStatement();
	FWorldBuilderFieldInfo Info;
	Info.Field = Field;
	Info.Label = LOCTEXT("IfUnknown", "If unknown");
	if (Field == EWorldBuilderField::ElseText)
	{
		OpenValueWindow(Info);
		return;
	}
	FWorldBuilderPicker Picker;
	Picker.Title = Info.Label;
	Picker.Confirm = LOCTEXT("Choose", "Choose");
	FWorldBuilderPickerRow& Skip = Picker.Rows.AddDefaulted_GetRef();
	Skip.Name = LOCTEXT("SkipAction", "Skip this action");
	Skip.Choose = [this, Field] { SetFieldKey(Field, INDEX_NONE); };
	Picker.Chosen = 0;
	AddKeyRows(Picker, Statement, Field);
	OpenPicker(MoveTemp(Picker));
}

// -------------------------------------------------------------------------------------------- Lines and arrows

int32 UW_WorldBuilderTriggers::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
                                           FSlateWindowElementList& OutDrawElements, const int32 LayerId, const FWidgetStyle& InWidgetStyle,
                                           const bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (GetIsPopupOpen() || not IsValid(M_Widgets.Content))
	{
		return Layer;
	}
	PaintValueLines(AllottedGeometry, OutDrawElements, Layer + 1);
	PaintValueArrow(AllottedGeometry, OutDrawElements, Layer + 1);
	return Layer + 1;
}

TOptional<FBox2D> UW_WorldBuilderTriggers::FindLineBox(const FGeometry& Screen, const UWidget* const Line) const
{
	using namespace WorldBuilderTriggerValuesScreenPrivate;
	const TOptional<FBox2D> Own = FindBox(Screen, Line);
	const TOptional<FBox2D> Content = FindBox(Screen, M_Widgets.Content);
	if (not Content.IsSet() || not IsValid(Line) || Line->GetParent() != M_Widgets.Content)
	{
		return Own;
	}
	// A line outside the visible part is not drawn, so it does not know where it would be.
	double Top = Content->Min.Y - M_Widgets.Content->GetScrollOffset();
	for (const UWidget* const Each : M_Widgets.Content->GetAllChildren())
	{
		const UScrollBoxSlot* const EachSlot = Cast<UScrollBoxSlot>(Each->Slot);
		const FMargin Around = EachSlot ? EachSlot->GetPadding() : FMargin();
		const double Height = Each->GetDesiredSize().Y;
		if (Each == Line)
		{
			const FBox2D& Sides = Own.IsSet() ? *Own : *Content;
			return FBox2D(FVector2D(Sides.Min.X, Top + Around.Top), FVector2D(Sides.Max.X, Top + Around.Top + Height));
		}
		Top += Height + Around.Top + Around.Bottom;
	}
	return Own;
}

void UW_WorldBuilderTriggers::PaintValueLines(const FGeometry& Screen, FSlateWindowElementList& Elements, const int32 Layer) const
{
	using namespace WorldBuilderTriggerValuesScreenPrivate;
	const TOptional<FBox2D> Content = FindBox(Screen, M_Widgets.Content);
	if (not Content.IsSet())
	{
		return;
	}
	const FVector2D Room(ArrowReach + LineThickness, 0.0);
	Elements.PushClip(FSlateClippingZone(Screen.MakeChild(Content->GetSize() + Room, FSlateLayoutTransform(Content->Min))));
	const FPainter Painter{Screen, Elements, Layer};
	for (const FWorldBuilderFoldArrow& Arrow : M_FoldArrows)
	{
		if (const TOptional<FBox2D> Box = FindBox(Screen, Arrow.Widget.Get()))
		{
			const double Half = Box->GetSize().X * 0.5;
			const double Rise = Arrow.bIsOpen ? -Half * 0.5 : Half * 0.5;
			const FVector2D Middle = Box->GetCenter();
			Painter.Draw({Middle + FVector2D(-Half, -Rise), Middle + FVector2D(0.0, Rise), Middle + FVector2D(Half, -Rise)});
		}
	}
	const FWorldBuilderTriggerLine* const Chosen = M_Lines.FindByPredicate([this](const FWorldBuilderTriggerLine& Line)
	{
		return Line.bIsChosen && Line.Widget.IsValid() && Line.Widget->IsChildOf(M_Widgets.Content);
	});
	const TOptional<FBox2D> User = Chosen ? FindLineBox(Screen, Chosen->Widget.Get()) : TOptional<FBox2D>();
	for (const FWorldBuilderValueLine& Line : M_ValueLines)
	{
		const TOptional<FBox2D> Box = FindLineBox(Screen, Line.Widget.Get());
		if (not Box.IsSet())
		{
			continue;
		}
		const double Middle = Box->GetCenter().Y;
		const double Left = Box->Min.X + Line.Left - BranchLeft;
		Painter.Draw({FVector2D(Left, Box->Min.Y), FVector2D(Left, Line.bIsLast ? Middle : Box->Max.Y)});
		Painter.Draw({FVector2D(Left, Middle), FVector2D(Left + BranchLength, Middle)});
		if (Line.bIsUsed && User.IsSet())
		{
			const double Right = FMath::Max(Box->Max.X, User->Max.X);
			const FVector2D End(User->Max.X, User->GetCenter().Y);
			Painter.Draw({FVector2D(Box->Max.X, Middle), FVector2D(Right + ArrowReach, Middle), FVector2D(Right + ArrowReach, End.Y), End});
			Painter.DrawHead(End);
		}
	}
	Elements.PopClip();
}

void UW_WorldBuilderTriggers::PaintValueArrow(const FGeometry& Screen, FSlateWindowElementList& Elements, const int32 Layer) const
{
	using namespace WorldBuilderTriggerValuesScreenPrivate;
	const FWorldBuilderValueButton* const Hovered = M_ValueButtons.FindByPredicate([](const FWorldBuilderValueButton& Each)
	{
		return Each.Button.IsValid() && Each.Button->IsHovered();
	});
	const TWeakObjectPtr<UWidget>* const Control = Hovered ? M_FieldWidgets.Find(Hovered->Field) : nullptr;
	const TOptional<FBox2D> Field = Control ? FindBox(Screen, Control->Get()) : TOptional<FBox2D>();
	const TOptional<FBox2D> Fields = FindBox(Screen, M_Widgets.Fields);
	if (not Field.IsSet() || not Fields.IsSet() || not Fields->IsInsideOrOn(Field->GetCenter()))
	{
		return;
	}
	const FBox2D From = *FindBox(Screen, Hovered->Button.Get());
	const FVector2D Start(From.Min.X, From.GetCenter().Y);
	const FVector2D End(Field->Max.X, Field->GetCenter().Y);
	const double Middle = (Start.X + End.X) * 0.5;
	const FPainter Painter{Screen, Elements, Layer};
	Painter.Draw({Start, FVector2D(Middle, Start.Y), FVector2D(Middle, End.Y), End});
	Painter.DrawHead(End);
}

#undef LOCTEXT_NAMESPACE
