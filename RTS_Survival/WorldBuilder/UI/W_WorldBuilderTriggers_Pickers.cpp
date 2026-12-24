// Copyright (C) Bas Blokzijl - All rights reserved.

// The windows over the trigger screen: choosing a statement, a value, a template or a folder, and the menu.

#include "W_WorldBuilderTriggers.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "RTS_Survival/GameUI/Portrait/PortraitWidget/W_Portrait.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerTemplates.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerPickers"

namespace WorldBuilderTriggerPickersPrivate
{
	constexpr int32 PopupZOrder = 10;
	const FLinearColor WindowShade(0.f, 0.f, 0.f, 0.55f);
	const FLinearColor MenuShade(0.f, 0.f, 0.f, 0.f);

	constexpr int32 PickerGaps = 8;
	constexpr int32 PickerTurns = 118;
	constexpr int32 ValueGaps = 5;
	constexpr int32 ValueTurns = 40;
	constexpr float CategoryWidth = 230.f;
	constexpr float PartGap = 10.f;
	constexpr float FilterGap = 4.f;
	constexpr float OwnerWidth = 180.f;
	constexpr float PositionWidth = 140.f;
	constexpr float HintHeight = 66.f;
	constexpr float PictureHeight = 40.f;
	constexpr float PictureWidth = 44.f;
	constexpr float RowTop = 2.f;
	constexpr float WholeWidth = 0.f;
	constexpr int32 MaxSearchLength = 40;
	constexpr double CmPerMetre = 100.0;

	constexpr float MenuWidth = 400.f;
	constexpr float MenuLineHeight = 30.f;
	constexpr float MenuGap = 8.f;
	const FMargin MenuPadding(8.f);
	const FMargin RowPadding(8.f, 0.f);
	constexpr double DoubleClickSeconds = 0.4;

	const FLinearColor ChosenFill(0.05f, 0.16f, 0.34f, 1.f);
	const FLinearColor ChosenRim(0.2f, 0.45f, 0.8f, 1.f);
	const FLinearColor HoveredFill(0.07f, 0.08f, 0.09f, 1.f);

	FButtonStyle MakeRowStyle(const bool bIsChosen)
	{
		const FSlateBrush Chosen = RTSSteel::RoundedBrush(ChosenFill, ChosenRim);
		const FSlateBrush Hovered = bIsChosen ? Chosen : RTSSteel::RoundedBrush(HoveredFill, HoveredFill);
		FButtonStyle Look = RTSSteel::ButtonLook(bIsChosen ? Chosen : RTSSteel::EmptyBrush(), Hovered, Hovered);
		Look.SetDisabled(RTSSteel::EmptyBrush());
		return Look;
	}

	/** Lets the content fill the button, which would keep it small in its middle. */
	void FillButton(UWorldBuilderButton& Button, UWidget& Content)
	{
		Button.SetContent(&Content);
		if (UButtonSlot* const ContentSlot = Cast<UButtonSlot>(Content.Slot))
		{
			ContentSlot->SetPadding(RowPadding);
			ContentSlot->SetHorizontalAlignment(HAlign_Fill);
			ContentSlot->SetVerticalAlignment(VAlign_Fill);
		}
	}

	FText FormatPlace(const TOptional<FVector2D>& Place)
	{
		return Place.IsSet() ? FText::Format(LOCTEXT("Place", "{0}, {1} m"), FMath::RoundToInt32(Place->X / CmPerMetre),
		                                     FMath::RoundToInt32(Place->Y / CmPerMetre))
		                     : FText();
	}

	FText GetStatementTitle(const EWorldBuilderStatementRole Role)
	{
		switch (Role)
		{
		case EWorldBuilderStatementRole::Event: return LOCTEXT("NewEvent", "New event");
		case EWorldBuilderStatementRole::Condition: return LOCTEXT("NewCondition", "New condition");
		default: return LOCTEXT("NewAction", "New action");
		}
	}

	FText GetEmptyText(const EWorldBuilderField Field)
	{
		switch (Field)
		{
		case EWorldBuilderField::Region:
			return LOCTEXT("NoRegions", "No regions. Place a circle or a box with Points (0).");
		case EWorldBuilderField::Place: return LOCTEXT("NoPoints", "No points. Place one with Points (0).");
		case EWorldBuilderField::Force:
			return LOCTEXT("NoForces", "No attack waves, air drops or player units. Place them with Forces (-).");
		case EWorldBuilderField::Attackers: return LOCTEXT("NoAttackers", "No forces of the enemy. Place them with Forces (-).");
		case EWorldBuilderField::Target:
			return LOCTEXT("NoTargets", "No buildings, units or forces. Place them with Units (4) or Forces (-).");
		case EWorldBuilderField::Objective: return LOCTEXT("NoObjectives", "No objectives. Add them with Objectives (O).");
		default: return LOCTEXT("NoChoice", "Nothing to choose");
		}
	}
}

// --------------------------------------------------------------------------------------------------------- Windows

bool UW_WorldBuilderTriggers::GetIsPopupOpen() const
{
	return IsValid(M_Widgets.Popup);
}

void UW_WorldBuilderTriggers::ClosePopup()
{
	if (IsValid(M_Widgets.Popup))
	{
		Triggers().FinishEdit();
		M_Widgets.Popup->RemoveFromParent();
	}
	M_Widgets.Popup = nullptr;
	M_Widgets.PickerCategories = nullptr;
	M_Widgets.PickerList = nullptr;
	M_Widgets.PickerHint = nullptr;
	M_Widgets.PickerSearch = nullptr;
	M_Widgets.PickerFilters = nullptr;
	M_Picker = FWorldBuilderPicker();
}

void UW_WorldBuilderTriggers::ShowPopup(UWidget& Popup, const FLinearColor& Shade, const FVector2D* const Place)
{
	using namespace WorldBuilderTriggerPickersPrivate;
	ClosePopup();
	UCanvasPanel* const Layer = WidgetTree->ConstructWidget<UCanvasPanel>();
	// A click beside the window closes it.
	UWorldBuilderButton* const Cover = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	const FSlateBrush CoverBrush = RTSSteel::RoundedBrush(Shade, FLinearColor::Transparent);
	Cover->SetStyle(RTSSteel::ButtonLook(CoverBrush, CoverBrush, CoverBrush));
	Cover->InitAction([this] { RunNextTick([this] { ClosePopup(); }); });
	UCanvasPanelSlot* const CoverSlot = Layer->AddChildToCanvas(Cover);
	CoverSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	CoverSlot->SetOffsets(FMargin(0.f));
	UCanvasPanelSlot* const PopupSlot = Layer->AddChildToCanvas(&Popup);
	PopupSlot->SetAutoSize(true);
	if (Place)
	{
		PopupSlot->SetPosition(*Place);
	}
	else
	{
		PopupSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		PopupSlot->SetAlignment(FVector2D(0.5));
	}
	UCanvasPanelSlot* const LayerSlot = M_Canvas->AddChildToCanvas(Layer);
	LayerSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	LayerSlot->SetOffsets(FMargin(0.f));
	LayerSlot->SetZOrder(PopupZOrder);
	M_Widgets.Popup = Layer;
}

UVerticalBox* UW_WorldBuilderTriggers::OpenWindow(const FText& Title, const FVector2D& Size)
{
	UVerticalBox* Body = nullptr;
	UWidget* const Panel = Parts().Steel().MakePanel(Title, FText(), Size, Body);
	ShowPopup(*Panel, WorldBuilderTriggerPickersPrivate::WindowShade, nullptr);
	return Body;
}

// ---------------------------------------------------------------------------------------------------------- Picker

void UW_WorldBuilderTriggers::OpenPicker(FWorldBuilderPicker Picker)
{
	using namespace WorldBuilderTriggerPickersPrivate;
	UVerticalBox* const Body = OpenWindow(Picker.Title, RTSSteel::PanelSize(PickerGaps, PickerTurns));
	M_Picker = MoveTemp(Picker);
	AddPickerSearch(*Body);
	UHorizontalBox* const Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	UVerticalBoxSlot* const ColumnsSlot = Body->AddChildToVerticalBox(Columns);
	ColumnsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ColumnsSlot->SetPadding(FMargin(0.f, PartGap));
	const bool bHasCategories = M_Picker.Rows.ContainsByPredicate([](const FWorldBuilderPickerRow& Row)
	{
		return not Row.Category.IsEmpty();
	});
	if (bHasCategories)
	{
		M_Widgets.PickerCategories = WidgetTree->ConstructWidget<UScrollBox>();
		Columns->AddChildToHorizontalBox(Parts().MakeSized(*M_Widgets.PickerCategories, CategoryWidth, 0.f))
		       ->SetPadding(FMargin(0.f, 0.f, PartGap, 0.f));
	}
	M_Widgets.PickerList = WidgetTree->ConstructWidget<UScrollBox>();
	Columns->AddChildToHorizontalBox(M_Widgets.PickerList)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	M_Widgets.PickerHint = Parts().Steel().MakeText(FText(), RTSSteel::SmallSize, M_Skin.Muted());
	M_Widgets.PickerHint->SetAutoWrapText(true);
	Body->AddChildToVerticalBox(Parts().MakeSized(*M_Widgets.PickerHint, WholeWidth, HintHeight));
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(M_Picker.Confirm, true, [this] { RunNextTick([this] { ConfirmPicker(); }); }),
		Parts().MakeButton(LOCTEXT("Cancel", "Cancel"), false, [this] { RunNextTick([this] { ClosePopup(); }); })
	});
	FillPickerCategories();
	FillPickerList();
	if (IsValid(M_Widgets.PickerSearch))
	{
		M_Widgets.PickerSearch->SetKeyboardFocus();
	}
}

void UW_WorldBuilderTriggers::AddPickerSearch(UVerticalBox& Body)
{
	using namespace WorldBuilderTriggerPickersPrivate;
	M_Widgets.PickerSearch = Parts().MakeField(FText());
	M_Widgets.PickerSearch->SetHintText(LOCTEXT("PickerSearch", "Search"));
	M_Widgets.PickerSearch->InitAction(MaxSearchLength, [this](const FText& Text)
	{
		const FString Wanted = Text.ToString();
		RunNextTick([this, Wanted] { SearchPicker(Wanted); });
	}, [] {});
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Row->AddChildToHorizontalBox(M_Widgets.PickerSearch)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	M_Widgets.PickerFilters = WidgetTree->ConstructWidget<UHorizontalBox>();
	Row->AddChildToHorizontalBox(M_Widgets.PickerFilters);
	Body.AddChildToVerticalBox(Row);
	FillPickerFilters();
}

void UW_WorldBuilderTriggers::FillPickerFilters()
{
	using namespace WorldBuilderTriggerPickersPrivate;
	if (not IsValid(M_Widgets.PickerFilters))
	{
		return;
	}
	M_Widgets.PickerFilters->ClearChildren();
	TArray<EWorldBuilderUnitFilter> OfUnits;
	for (const FWorldBuilderPickerRow& Row : M_Picker.Rows)
	{
		OfUnits.Add(Row.OfUnit);
	}
	const TArray<EWorldBuilderUnitFilter> Useful = WorldBuilderUnitFilters::ListUseful(OfUnits);
	if (Useful.Num() < 2)
	{
		return;
	}
	for (const EWorldBuilderUnitFilter Filter : Useful)
	{
		UWorldBuilderButton* const Button = Parts().MakeButton(WorldBuilderUnitFilters::GetName(Filter), Filter == M_Picker.Filter,
		                                                       [this, Filter] { RunNextTick([this, Filter] { FilterPicker(Filter); }); });
		M_Widgets.PickerFilters->AddChildToHorizontalBox(Button)->SetPadding(FMargin(FilterGap, 0.f, 0.f, 0.f));
	}
}

void UW_WorldBuilderTriggers::FilterPicker(const EWorldBuilderUnitFilter Filter)
{
	M_Picker.Filter = Filter;
	FillPickerFilters();
	FillPickerList();
}

TArray<int32> UW_WorldBuilderTriggers::ListPickerRows() const
{
	TArray<int32> Shown;
	for (int32 Index = 0; Index < M_Picker.Rows.Num(); ++Index)
	{
		const FWorldBuilderPickerRow& Row = M_Picker.Rows[Index];
		// A search looks into all categories.
		const bool bIsInCategory = not M_Picker.Search.IsEmpty() || M_Picker.Category.IsEmpty() || Row.Category.EqualTo(M_Picker.Category);
		const bool bIsFound = M_Picker.Search.IsEmpty() || Row.Name.ToString().Contains(M_Picker.Search)
			|| Row.Owner.ToString().Contains(M_Picker.Search) || Row.Words.ToString().Contains(M_Picker.Search);
		if (bIsInCategory && bIsFound && WorldBuilderUnitFilters::GetShows(M_Picker.Filter, Row.OfUnit))
		{
			Shown.Add(Index);
		}
	}
	return Shown;
}

void UW_WorldBuilderTriggers::FillPickerCategories()
{
	using namespace WorldBuilderTriggerPickersPrivate;
	if (not IsValid(M_Widgets.PickerCategories))
	{
		return;
	}
	M_Widgets.PickerCategories->ClearChildren();
	TArray<FText> Categories = {FText()};
	for (const FWorldBuilderPickerRow& Row : M_Picker.Rows)
	{
		const bool bIsKnown = Categories.ContainsByPredicate([&Row](const FText& Known) { return Known.EqualTo(Row.Category); });
		if (not bIsKnown)
		{
			Categories.Add(Row.Category);
		}
	}
	for (const FText& Category : Categories)
	{
		UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
		Button->SetStyle(MakeRowStyle(M_Picker.Search.IsEmpty() && Category.EqualTo(M_Picker.Category)));
		UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Row->AddChildToHorizontalBox(Parts().Steel().MakeText(Category.IsEmpty() ? LOCTEXT("AllCategories", "All") : Category,
		                                                      RTSSteel::SmallSize, M_Skin.Bright()))
		   ->SetVerticalAlignment(VAlign_Center);
		FillButton(*Button, *Parts().MakeSized(*Row, WholeWidth, MenuLineHeight));
		Button->InitAction([this, Category]
		{
			RunNextTick([this, Category]
			{
				M_Picker.Category = Category;
				M_Picker.Search.Reset();
				if (IsValid(M_Widgets.PickerSearch))
				{
					M_Widgets.PickerSearch->SetText(FText());
				}
				FillPickerCategories();
				FillPickerList();
			});
		});
		Parts().AddSpaced(*M_Widgets.PickerCategories, *Button, RowTop);
	}
}

void UW_WorldBuilderTriggers::FillPickerList()
{
	if (not IsValid(M_Widgets.PickerList))
	{
		return;
	}
	const TArray<int32> Shown = ListPickerRows();
	if (not Shown.Contains(M_Picker.Chosen))
	{
		M_Picker.Chosen = Shown.IsEmpty() ? INDEX_NONE : Shown[0];
	}
	const float Scroll = M_Widgets.PickerList->GetScrollOffset();
	M_Widgets.PickerList->ClearChildren();
	for (const int32 Index : Shown)
	{
		AddPickerRow(Index);
	}
	if (Shown.IsEmpty())
	{
		Parts().AddNote(*M_Widgets.PickerList, M_Picker.Rows.IsEmpty() ? M_Picker.Empty : LOCTEXT("NotFound", "Nothing found"));
	}
	M_Widgets.PickerList->SetScrollOffset(Scroll);
	ShowPickerHint();
}

void UW_WorldBuilderTriggers::ShowPickerHint()
{
	M_Widgets.PickerHint->SetText(M_Picker.Rows.IsValidIndex(M_Picker.Chosen) ? M_Picker.Rows[M_Picker.Chosen].Hint : FText());
}

void UW_WorldBuilderTriggers::AddPickerRow(const int32 Index)
{
	using namespace WorldBuilderTriggerPickersPrivate;
	const FWorldBuilderPickerRow& Entry = M_Picker.Rows[Index];
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	const bool bHasPicture = not Entry.Picture.IsNull();
	if (bHasPicture)
	{
		UWidget* const Image = Parts().Steel().MakeImage(LoadBrush(Entry.Picture));
		Row->AddChildToHorizontalBox(Parts().MakeSized(*Image, PictureWidth, PictureHeight))->SetPadding(FMargin(0.f, 0.f, PartGap, 0.f));
	}
	const auto AddColumn = [this, Row](const FText& Text, const FSlateColor& Color, const float Width)
	{
		UTextBlock* const Block = Parts().Steel().MakeText(Text, RTSSteel::SmallSize, Color);
		Block->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		Block->SetClipping(EWidgetClipping::ClipToBounds);
		UWidget* const Sized = Width > 0.f ? Parts().MakeSized(*Block, Width, 0.f) : Block;
		UHorizontalBoxSlot* const TextSlot = Row->AddChildToHorizontalBox(Sized);
		TextSlot->SetVerticalAlignment(VAlign_Center);
		if (Width <= 0.f)
		{
			TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
	};
	AddColumn(Entry.Name, M_Skin.Bright(), WholeWidth);
	if (not Entry.Owner.IsEmpty() || not Entry.Position.IsEmpty())
	{
		AddColumn(Entry.Owner, M_Skin.Muted(), OwnerWidth);
		AddColumn(Entry.Position, M_Skin.Muted(), PositionWidth);
	}
	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	Button->SetStyle(MakeRowStyle(Index == M_Picker.Chosen));
	FillButton(*Button, *Parts().MakeSized(*Row, WholeWidth, bHasPicture ? PictureHeight : MenuLineHeight));
	Button->InitAction([this, Index] { RunNextTick([this, Index] { ChoosePickerRow(Index); }); });
	Parts().AddSpaced(*M_Widgets.PickerList, *Button, RowTop);
}

void UW_WorldBuilderTriggers::ChoosePickerRow(const int32 Index)
{
	const double Now = FPlatformTime::Seconds();
	const bool bIsDoubleClick = Index == M_Picker.Chosen
		&& Now - M_Picker.ClickedAt < WorldBuilderTriggerPickersPrivate::DoubleClickSeconds;
	M_Picker.ClickedAt = Now;
	if (bIsDoubleClick)
	{
		ConfirmPicker();
		return;
	}
	M_Picker.Chosen = Index;
	FillPickerList();
}

void UW_WorldBuilderTriggers::SearchPicker(const FString& Text)
{
	M_Picker.Search = Text.TrimStartAndEnd();
	FillPickerCategories();
	FillPickerList();
}

void UW_WorldBuilderTriggers::MovePicker(const int32 Step)
{
	const TArray<int32> Shown = ListPickerRows();
	if (Shown.IsEmpty() || not IsValid(M_Widgets.PickerList))
	{
		return;
	}
	const int32 Place = FMath::Clamp(Shown.Find(M_Picker.Chosen) + Step, 0, Shown.Num() - 1);
	M_Picker.Chosen = Shown[Place];
	FillPickerList();
	constexpr bool bAnimates = false;
	M_Widgets.PickerList->ScrollWidgetIntoView(M_Widgets.PickerList->GetChildAt(Place), bAnimates);
}

void UW_WorldBuilderTriggers::ConfirmPicker()
{
	const bool bHasChoice = ListPickerRows().Contains(M_Picker.Chosen);
	const TFunction<void()> Choose = bHasChoice ? M_Picker.Rows[M_Picker.Chosen].Choose : TFunction<void()>();
	ClosePopup();
	if (Choose)
	{
		Choose();
	}
}

// -------------------------------------------------------------------------------------------------- What to choose

void UW_WorldBuilderTriggers::OpenStatementPicker(const EWorldBuilderStatementRole Role)
{
	if (not Triggers().GetCanAdd(Role))
	{
		return;
	}
	FWorldBuilderPicker Picker;
	Picker.Title = WorldBuilderTriggerPickersPrivate::GetStatementTitle(Role);
	Picker.Confirm = LOCTEXT("Add", "Add");
	for (const FWorldBuilderStatementInfo& Info : WorldBuilderStatements::GetAll())
	{
		if (Info.Role != Role || not Triggers().GetIsAllowed(Info.Kind))
		{
			continue;
		}
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Category = Info.Category;
		Row.Name = Info.Name;
		Row.Hint = Info.Hint;
		Row.Words = WorldBuilderStatements::GetSearchWords(Info.Kind);
		Row.Choose = [this, Kind = Info.Kind] { Triggers().AddStatement(Kind); };
	}
	OpenPicker(MoveTemp(Picker));
}

void UW_WorldBuilderTriggers::OpenTemplatePicker()
{
	FWorldBuilderPicker Picker;
	Picker.Title = LOCTEXT("TemplatesTitle", "Templates");
	Picker.Confirm = LOCTEXT("Add", "Add");
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderTriggerTemplate::Count); ++Index)
	{
		const EWorldBuilderTriggerTemplate Template = static_cast<EWorldBuilderTriggerTemplate>(Index);
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = WorldBuilderTriggerTemplates::GetName(Template);
		Row.Hint = WorldBuilderTriggerTemplates::GetHint(Template);
		Row.Choose = [this, Template]
		{
			ClearSearch();
			Triggers().AddTemplate(Template);
		};
	}
	OpenPicker(MoveTemp(Picker));
}

void UW_WorldBuilderTriggers::OpenFolderPicker()
{
	const FWorldBuilderTrigger* const Trigger = Triggers().GetTrigger();
	if (not Trigger)
	{
		return;
	}
	FWorldBuilderPicker Picker;
	Picker.Title = LOCTEXT("FolderTitle", "Folder");
	Picker.Confirm = LOCTEXT("Choose", "Choose");
	const auto AddFolder = [this, &Picker, Trigger](const int32 Id, const FText& Name)
	{
		if (Id == Trigger->FolderId)
		{
			Picker.Chosen = Picker.Rows.Num();
		}
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = Name;
		Row.Choose = [this, Id]
		{
			Triggers().EditTrigger(LOCTEXT("MoveToFolder", "Move trigger to a folder"), [Id](FWorldBuilderTrigger& Changed)
			{
				Changed.FolderId = Id;
			});
		};
	};
	AddFolder(INDEX_NONE, LOCTEXT("NoFolder", "No folder"));
	for (const FWorldBuilderTriggerFolder& Folder : Document().Mission.TriggerFolders)
	{
		AddFolder(Folder.Id, FText::FromString(Folder.Name));
	}
	OpenPicker(MoveTemp(Picker));
}

void UW_WorldBuilderTriggers::OpenValuePicker(const EWorldBuilderField Field)
{
	const FWorldBuilderStatement* const Statement = Triggers().GetStatement();
	const FWorldBuilderFieldInfo* const Info = Statement ? WorldBuilderStatements::Get(Statement->Kind).FindField(Field) : nullptr;
	if (not Info)
	{
		return;
	}
	const EWorldBuilderFieldType Type = WorldBuilderFields::GetType(Field);
	if (Type == EWorldBuilderFieldType::Number || Type == EWorldBuilderFieldType::Text || Type == EWorldBuilderFieldType::Owners)
	{
		OpenValueWindow(*Info);
		return;
	}
	FWorldBuilderPicker Picker;
	Picker.Title = Info->Label;
	Picker.Confirm = LOCTEXT("Choose", "Choose");
	Picker.Empty = WorldBuilderTriggerPickersPrivate::GetEmptyText(Field);
	if (Type == EWorldBuilderFieldType::Key)
	{
		AddKeyRows(Picker, *Statement, Field);
	}
	else if (Type == EWorldBuilderFieldType::Unit)
	{
		AddUnitRows(Picker, Statement->UnitId);
	}
	else if (Field == EWorldBuilderField::Speaker)
	{
		AddSpeakerRows(Picker, Statement->Speaker);
	}
	else
	{
		AddChoiceRows(Picker, *Statement, *Info);
	}
	OpenPicker(MoveTemp(Picker));
}

void UW_WorldBuilderTriggers::AddKeyRows(FWorldBuilderPicker& Picker, const FWorldBuilderStatement& Statement,
                                         const EWorldBuilderField Field)
{
	const int32 Present = Statement.GetKey(Field);
	TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(Document(), Catalog(), Field);
	// What is chosen already must stay visible.
	const bool bShowsCause = WorldBuilderFields::GetIsCause(Field, Present)
		|| WorldBuilderTriggerChoices::GetOffersCause(*Triggers().GetTrigger(), Statement.Kind, Field);
	if (bShowsCause)
	{
		Choices.Insert(WorldBuilderTriggerChoices::Get(Document(), Catalog(), Field, WorldBuilderFields::Cause), 0);
	}
	for (const FWorldBuilderTriggerChoice& Choice : Choices)
	{
		if (Choice.Key == Present)
		{
			Picker.Chosen = Picker.Rows.Num();
		}
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = Choice.Name;
		Row.Owner = Choice.Owner;
		Row.Position = WorldBuilderTriggerPickersPrivate::FormatPlace(Choice.Place);
		Row.Choose = [this, Field, Key = Choice.Key] { SetFieldKey(Field, Key); };
	}
	if (Field == EWorldBuilderField::Variable && Triggers().GetCanAddVariable())
	{
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = LOCTEXT("NewVariable", "New variable");
		Row.Choose = [this] { Triggers().AddVariableForLine(); };
	}
}

void UW_WorldBuilderTriggers::AddSpeakerRows(FWorldBuilderPicker& Picker, const ERTSPortraitTypes Present)
{
	const UW_Portrait* const Portraits = WorldBuilderStatementTexts::GetPortraits();
	for (const ERTSPortraitTypes Speaker : WorldBuilderStatementTexts::ListSpeakers())
	{
		if (Speaker == Present)
		{
			Picker.Chosen = Picker.Rows.Num();
		}
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = Portraits->GetNameOfSpeaker(Speaker);
		Row.Picture = Portraits->GetPortraitBrush(Speaker).ToSoftObjectPath();
		Row.Choose = [this, Speaker] { SetFieldChoice(EWorldBuilderField::Speaker, static_cast<uint8>(Speaker)); };
	}
}

void UW_WorldBuilderTriggers::AddUnitRows(FWorldBuilderPicker& Picker, const FName Present)
{
	for (const FWorldBuilderUnitEntry& Unit : Catalog().Units)
	{
		if (Unit.Id == Present)
		{
			Picker.Chosen = Picker.Rows.Num();
		}
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Category = Unit.bIsForPlayer ? LOCTEXT("GermanUnits", "German units") : LOCTEXT("SovietUnits", "Soviet units");
		Row.Name = Unit.DisplayName;
		Row.Picture = Unit.Icon.ToSoftObjectPath();
		Row.OfUnit = WorldBuilderUnitFilters::GetOf(Unit);
		Row.Choose = [this, Id = Unit.Id]
		{
			Triggers().EditStatement(LOCTEXT("ChooseUnit", "Choose a unit for a trigger"), [Id](FWorldBuilderStatement& Changed)
			{
				Changed.UnitId = Id;
			});
		};
	}
}

void UW_WorldBuilderTriggers::AddChoiceRows(FWorldBuilderPicker& Picker, const FWorldBuilderStatement& Statement,
                                            const FWorldBuilderFieldInfo& Info)
{
	for (const uint8 Value : ListChoices(Statement, Info))
	{
		if (Statement.GetChoice(Info.Field) == Value)
		{
			Picker.Chosen = Picker.Rows.Num();
		}
		FWorldBuilderPickerRow& Row = Picker.Rows.AddDefaulted_GetRef();
		Row.Name = WorldBuilderStatementTexts::GetChoiceName(Info.Field, Value);
		Row.Choose = [this, Field = Info.Field, Value] { SetFieldChoice(Field, Value); };
	}
}

void UW_WorldBuilderTriggers::OpenValueWindow(const FWorldBuilderFieldInfo& Info)
{
	using namespace WorldBuilderTriggerPickersPrivate;
	UVerticalBox* const Body = OpenWindow(Info.Label, RTSSteel::PanelSize(ValueGaps, ValueTurns));
	const FWorldBuilderStatement& Statement = *Triggers().GetStatement();
	if (WorldBuilderFields::GetType(Info.Field) == EWorldBuilderFieldType::Number)
	{
		AddNumberField(*Body, Statement, Info)->SetKeyboardFocus();
	}
	else
	{
		AddField(*Body, Statement, Info);
	}
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("Done", "Done"), true, [this] { RunNextTick([this] { ClosePopup(); }); })
	});
}

// ------------------------------------------------------------------------------------------------------------ Menu

void UW_WorldBuilderTriggers::OpenMenu(const FVector2D& Place)
{
	using namespace WorldBuilderTriggerPickersPrivate;
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	float Height = MenuPadding.Top + MenuPadding.Bottom;
	for (const FWorldBuilderTriggerCommand& Command : M_Commands)
	{
		Height += Command.bIsInMenu ? AddMenuLine(*Column, Command) : 0.f;
	}
	FLinearColor Fill = RTSSteel::PlainFill;
	Fill.A = 1.f;
	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>();
	Plate->SetBrush(RTSSteel::RoundedBrush(Fill, RTSSteel::PlainRim));
	Plate->SetPadding(MenuPadding);
	Plate->SetContent(Parts().MakeSized(*Column, MenuWidth, 0.f));
	// The whole menu stays on the screen.
	const FVector2D Room = FVector2D(GetCachedGeometry().GetLocalSize())
		- FVector2D(MenuWidth + MenuPadding.Left + MenuPadding.Right, Height);
	const FVector2D Corner(FMath::Clamp(Place.X, 0.0, FMath::Max(Room.X, 0.0)), FMath::Clamp(Place.Y, 0.0, FMath::Max(Room.Y, 0.0)));
	ShowPopup(*Plate, MenuShade, &Corner);
}

float UW_WorldBuilderTriggers::AddMenuLine(UVerticalBox& Column, const FWorldBuilderTriggerCommand& Command)
{
	using namespace WorldBuilderTriggerPickersPrivate;
	const bool bCanRun = Command.GetCanRun();
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UHorizontalBoxSlot* const NameSlot = Row->AddChildToHorizontalBox(
		Parts().Steel().MakeText(Command.Name, RTSSteel::SmallSize, bCanRun ? M_Skin.Bright() : M_Skin.Muted()));
	NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	NameSlot->SetVerticalAlignment(VAlign_Center);
	Row->AddChildToHorizontalBox(Parts().Steel().MakeText(Command.KeyName, RTSSteel::SmallSize, M_Skin.Muted()))
	   ->SetVerticalAlignment(VAlign_Center);
	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	constexpr bool bIsChosen = false;
	Button->SetStyle(MakeRowStyle(bIsChosen));
	FillButton(*Button, *Parts().MakeSized(*Row, WholeWidth, MenuLineHeight));
	Button->SetIsEnabled(bCanRun);
	Button->InitAction([this, Run = Command.Run]
	{
		RunNextTick([this, Run]
		{
			ClosePopup();
			Run();
		});
	});
	const float Top = Command.bStartsGroup ? MenuGap : 0.f;
	Parts().AddSpaced(Column, *Button, Top);
	return Top + MenuLineHeight;
}

#undef LOCTEXT_NAMESPACE
