#include "W_CoopScreen.h"
#include "../RTSCoopLobby.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/UnitVariantSelectionWidgetHelpers.h"
#include "RTS_Survival/SurvivalMode/UI/SurvivalUiStyle.h"

#define LOCTEXT_NAMESPACE "RTSCoopScreen"

// Sizes are on the 1920x1080 layout.
namespace RTSCoopScreen
{
	using namespace RTSSteel;

	constexpr int32 ViewportLayer = 10000;
	constexpr float PlainTextLeft = 2.f;
	constexpr float CellGap = 8.f;
	constexpr float SwatchSize = 16.f;
	constexpr float IconSize = 32.f;
	constexpr float LargeIconSize = 76.f;
	constexpr float IconBezel = 4.f;
	constexpr float IconLeft = 4.f;
	constexpr float IconGap = 6.f;
	constexpr float DescriptionWidth = 290.f;
	// A page that also lists pictured details, such as a commander's abilities.
	constexpr float DetailedWidth = 540.f;
	constexpr float DetailIconSize = 48.f;
	constexpr float ScreenMargin = 8.f;
	constexpr float PopupGap = 2.f;
	constexpr int32 CatcherLayer = 50;
	constexpr int32 PopupLayer = 51;
	constexpr int32 DialogShadeLayer = 60;
	constexpr int32 DialogLayer = 61;
	constexpr int32 MaxWaitFrames = 10;
	// A rebuilt field moves until the centred layout has been measured again.
	constexpr int32 LayoutSettleFrames = 2;
	constexpr int32 SeatStride = 4;
	const FMargin CardPadding(12.f, 13.f, 18.f, 13.f);
	const FMargin CardLinesPadding(14.f, 3.f, 0.f, 1.f);
	const FMargin IconOptionPadding(8.f, 3.f, 14.f, 3.f);
	const FLinearColor DialogShade(0.f, 0.f, 0.f, 0.6f);
	const FLinearColor SolidShade(0.008f, 0.009f, 0.01f, 1.f);
	const FLinearColor CamoFill(0.f, 0.f, 0.f, 0.4f);
	const FLinearColor SwatchRim(1.f, 1.f, 1.f, 0.55f);

	static const TCHAR* ActionName(const ERTSCoopButton Action)
	{
		switch (Action)
		{
		case ERTSCoopButton::Refresh: return TEXT("Refresh");
		case ERTSCoopButton::Host: return TEXT("Host");
		case ERTSCoopButton::Join: return TEXT("Join");
		case ERTSCoopButton::JoinAddress: return TEXT("JoinAddress");
		case ERTSCoopButton::Cancel: return TEXT("Cancel");
		case ERTSCoopButton::Back: return TEXT("Back");
		case ERTSCoopButton::Leave: return TEXT("Leave");
		case ERTSCoopButton::Ready: return TEXT("Ready");
		case ERTSCoopButton::Start: return TEXT("Start");
		case ERTSCoopButton::Recover: return TEXT("Recover");
		case ERTSCoopButton::ChangeName: return TEXT("ChangeName");
		case ERTSCoopButton::AcceptName: return TEXT("AcceptName");
		case ERTSCoopButton::CancelName: return TEXT("CancelName");
		case ERTSCoopButton::SetDifficulty: return TEXT("Difficulty");
		case ERTSCoopButton::SetPersonality: return TEXT("Personality");
		case ERTSCoopButton::SetEnemyColour: return TEXT("EnemyColour");
		case ERTSCoopButton::SetColour: return TEXT("Colour");
		case ERTSCoopButton::SetFaction: return TEXT("Faction");
		case ERTSCoopButton::SetCommander: return TEXT("Commander");
		case ERTSCoopButton::SetSupport: return TEXT("Support");
		case ERTSCoopButton::SetVariant: return TEXT("Variant");
		case ERTSCoopButton::OpenProfile: return TEXT("OpenProfile");
		case ERTSCoopButton::ResetVariants: return TEXT("ResetVariants");
		case ERTSCoopButton::SkipFilms: return TEXT("SkipFilms");
		case ERTSCoopButton::SetMap: return TEXT("Map");
		case ERTSCoopButton::SetAI: return TEXT("AI");
		case ERTSCoopButton::SetAIPersonality: return TEXT("AIPersonality");
		case ERTSCoopButton::SetAIColour: return TEXT("AIColour");
		case ERTSCoopButton::SetTeam: return TEXT("Team");
		case ERTSCoopButton::SetStart: return TEXT("Start");
		case ERTSCoopButton::SetFocus: return TEXT("Focus");
		case ERTSCoopButton::SetBalance: return TEXT("Balance");
		case ERTSCoopButton::PressStart: return TEXT("PressStart");
		case ERTSCoopButton::OpenToLan: return TEXT("OpenToLan");
		default: return TEXT("Other");
		}
	}

	static int32 FieldKey(const ERTSCoopButton Kind, const uint8 Seat)
	{
		return int32(Kind) * SeatStride + Seat;
	}

	static const FRTSCoopOption* FindOption(const TArray<FRTSCoopOption>& Entries, const int32 Value)
	{
		return Entries.FindByPredicate([Value](const FRTSCoopOption& Entry)
		{
			return Entry.Value == Value;
		});
	}
}

URTSCoopButton::URTSCoopButton(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Keyboard focus stays with the screen, which handles Escape.
	InitIsFocusable(false);
}

void URTSCoopButton::Setup(UW_CoopScreen* Screen, const ERTSCoopButton Action, const int32 Value, const uint8 Seat)
{
	M_Screen = Screen;
	M_Action = Action;
	M_Value = Value;
	M_Seat = Seat;
	OnClicked.AddUniqueDynamic(this, &URTSCoopButton::Clicked);
	OnHovered.AddUniqueDynamic(this, &URTSCoopButton::Hovered);
	OnUnhovered.AddUniqueDynamic(this, &URTSCoopButton::Unhovered);
}

void URTSCoopButton::Clicked()
{
	if (M_Screen.IsValid() && GetIsEnabled())
	{
		M_Screen->Press(M_Action, M_Value, M_Seat);
	}
}

void URTSCoopButton::Hovered()
{
	if (M_Screen.IsValid())
	{
		M_Screen->Hover(M_Action, M_Value);
	}
}

void URTSCoopButton::Unhovered()
{
	if (M_Screen.IsValid())
	{
		M_Screen->Unhover(M_Action, M_Value);
	}
}

FText UW_CoopScreen::Title() const
{
	return LOCTEXT("Title", "CO-OP");
}

void UW_CoopScreen::Display(APlayerController* Player, UUserWidget* Widget, const int32 LayersUp)
{
	if (not IsValid(Player) || not IsValid(Widget))
	{
		return;
	}
	Widget->SetIsFocusable(true);
	Widget->AddToViewport(RTSCoopScreen::ViewportLayer + LayersUp);
	Player->SetShowMouseCursor(true);
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(Widget->TakeWidget());
	Player->SetInputMode(InputMode);
}

URTSLobbyService* UW_CoopScreen::Lobby() const
{
	const auto* const Instance = GetGameInstance();
	return Instance ? Instance->GetSubsystem<URTSLobbyService>() : nullptr;
}

FRTSSteelParts UW_CoopScreen::Parts() const
{
	return FRTSSteelParts{*WidgetTree, M_Skin};
}

UTextBlock* UW_CoopScreen::MakeText(const FText& Text, const int32 Size, const FSlateColor& Colour, const bool bBold)
{
	return Parts().MakeText(Text, Size, Colour, bBold);
}

UWidget* UW_CoopScreen::MakePanel(const FText& Caption, const FText& Note, const FVector2D& Size, UVerticalBox*& OutBody)
{
	return Parts().MakePanel(Caption, Note, Size, OutBody);
}

void UW_CoopScreen::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	M_Skin.Load();
	BuildFrame();
}

void UW_CoopScreen::BuildFrame()
{
	using namespace RTSCoopScreen;
	M_Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = M_Root;
	auto* const Shade = WidgetTree->ConstructWidget<UBorder>();
	if (IsSolid() && IsValid(M_Skin.Backdrop))
	{
		Shade->SetBrush(WholeBrush(M_Skin.Backdrop));
	}
	else if (not IsSolid() && M_Skin.Style() && IsValid(M_Skin.Style()->ScreenShade.GetResourceObject()))
	{
		Shade->SetBrush(M_Skin.Style()->ScreenShade);
	}
	else
	{
		Shade->SetBrushColor(IsSolid() ? SolidShade : MenuShade);
	}
	auto* const ShadeSlot = M_Root->AddChildToCanvas(Shade);
	ShadeSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	ShadeSlot->SetOffsets(FMargin(0.f));

	auto* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	auto* const ColumnSlot = M_Root->AddChildToCanvas(Column);
	ColumnSlot->SetAnchors(FAnchors(0.5f, 0.5f));
	ColumnSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	ColumnSlot->SetAutoSize(true);
	UTextBlock* Heading = nullptr;
	UTextBlock* Below = nullptr;
	Column->AddChildToVerticalBox(Parts().MakeTitlePlate(Title(), Heading, Below))->SetHorizontalAlignment(HAlign_Center);
	M_Title = Heading;
	M_Subtitle = Below;
	M_Content = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(M_Content)->SetPadding(FMargin(0.f, SectionGap, 0.f, 0.f));
}

void UW_CoopScreen::NativeTick(const FGeometry& Geometry, const float Delta)
{
	Super::NativeTick(Geometry, Delta);
	if (bM_DialogClosing)
	{
		RemoveDialog();
	}
	auto* const Service = Lobby();
	if (not Service || not M_Content)
	{
		return;
	}
	const auto* const State = GetWorld()->GetGameState<ARTSCoopLobbyGameState>();
	const auto* const Player = Cast<ARTSCoopLobbyPlayerController>(GetOwningPlayer());
	const uint8 Seat = Player ? Player->Seat() : 0;
	const bool bCurrent = M_LastState.IsSet() && (not FollowsLobby() || (M_LastState.GetValue() == Service->State()
		&& M_LastStatus == Service->Status() && Seat == M_Seat && (not State || State->View == M_View)));
	if (not bCurrent)
	{
		// The other player's change must not take an open list away from this one.
		FDropdown Reopen = M_Dropdown;
		Reopen.bPendingOpen = not Reopen.bPendingClose && (Reopen.bPendingOpen || M_Popup);
		Reopen.WaitedFrames = 0;
		CloseDropdown();
		M_Seat = Seat;
		M_LastState = Service->State();
		M_LastStatus = Service->Status();
		M_View = State ? State->View : FRTSLobbyView();
		M_Fields.Reset();
		M_Content->ClearChildren();
		M_Title->SetText(Title());
		M_Subtitle->SetText(Subtitle());
		Populate(*Service);
		if (Reopen.bPendingOpen && M_Fields.Contains(RTSCoopScreen::FieldKey(Reopen.Kind, Reopen.Seat)))
		{
			M_Dropdown = Reopen;
			M_Dropdown.SettleFrames = RTSCoopScreen::LayoutSettleFrames;
		}
		return;
	}
	if (M_Dropdown.bPendingClose)
	{
		CloseDropdown();
		return;
	}
	if (M_Dropdown.SettleFrames > 0)
	{
		--M_Dropdown.SettleFrames;
		return;
	}
	// The field stands on screen already, so its geometry is normally known at once.
	if (M_Dropdown.bPendingOpen && (TryOpenDropdown() || ++M_Dropdown.WaitedFrames > RTSCoopScreen::MaxWaitFrames))
	{
		M_Dropdown.bPendingOpen = false;
	}
}

FReply UW_CoopScreen::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (KeyEvent.GetKey() == EKeys::Escape && HasDialog())
	{
		DismissDialog();
		return FReply::Handled();
	}
	if (KeyEvent.GetKey() == EKeys::Escape && M_Popup)
	{
		M_Dropdown.bPendingClose = true;
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, KeyEvent);
}

void UW_CoopScreen::Press(const ERTSCoopButton Action, const int32 Value, const uint8 Seat)
{
	if (Action == ERTSCoopButton::CloseDropdown)
	{
		M_Dropdown.bPendingClose = true;
		return;
	}
	if (Action == ERTSCoopButton::OpenDropdown)
	{
		M_Dropdown.Kind = ERTSCoopButton(Value);
		M_Dropdown.Seat = Seat;
		M_Dropdown.Described.Reset();
		M_Dropdown.WaitedFrames = 0;
		M_Dropdown.bPendingOpen = not M_Popup;
		return;
	}
	M_Dropdown.bPendingClose = M_Popup != nullptr;
	Act(Action, Value, Seat);
}

void UW_CoopScreen::Hover(const ERTSCoopButton Action, const int32 Value)
{
	if (M_Popup && Action == M_Dropdown.Kind)
	{
		M_Dropdown.Described = Value;
		Describe(Value);
	}
}

void UW_CoopScreen::OpenDialog(UWidget& Dialog)
{
	using namespace RTSCoopScreen;
	RemoveDialog();
	auto* const Shade = WidgetTree->ConstructWidget<UBorder>();
	Shade->SetBrushColor(DialogShade);
	auto* const ShadeSlot = M_Root->AddChildToCanvas(Shade);
	ShadeSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	ShadeSlot->SetOffsets(FMargin(0.f));
	ShadeSlot->SetZOrder(DialogShadeLayer);
	auto* const DialogSlot = M_Root->AddChildToCanvas(&Dialog);
	DialogSlot->SetAnchors(FAnchors(0.5f, 0.5f));
	DialogSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	DialogSlot->SetAutoSize(true);
	DialogSlot->SetZOrder(DialogLayer);
	M_DialogShade = Shade;
	M_Dialog = &Dialog;
}

void UW_CoopScreen::RemoveDialog()
{
	bM_DialogClosing = false;
	if (not M_Dialog)
	{
		return;
	}
	M_DialogShade->RemoveFromParent();
	M_Dialog->RemoveFromParent();
	M_DialogShade = nullptr;
	M_Dialog = nullptr;
	// The next tick rebuilds the content, and the screen handles Escape again.
	M_LastState.Reset();
	SetKeyboardFocus();
}

UWidget* UW_CoopScreen::MakeIcon(UTexture2D* Face, const float Size)
{
	using namespace RTSCoopScreen;
	auto* const Head = Parts().MakeImage(WholeBrush(Face));
	auto* const Inset = WidgetTree->ConstructWidget<UBorder>();
	Inset->SetBrush(EmptyBrush());
	Inset->SetPadding(FMargin(IconBezel));
	Inset->SetContent(Head);
	return Parts().MakeLayers({Inset, Parts().MakeImage(SliceBrush(M_Skin.IconFrame)), Parts().MakeImage(WholeBrush(M_Skin.IconGlass))},
		FVector2D(Size, Size));
}

UWidget* UW_CoopScreen::MakePick(const ERTSCoopButton Action, const int32 Value, const FButtonStyle& Look,
	UWidget& Content, const FMargin& Inset)
{
	auto* const Pick = WidgetTree->ConstructWidget<URTSCoopButton>(URTSCoopButton::StaticClass(),
		MakeUniqueObjectName(WidgetTree, URTSCoopButton::StaticClass(),
			*FString::Printf(TEXT("CoPick_%s_V%d"), RTSCoopScreen::ActionName(Action), Value)));
	Pick->SetStyle(Look);
	Pick->Setup(this, Action, Value, M_Seat);
	Content.SetVisibility(ESlateVisibility::HitTestInvisible);
	Pick->SetContent(&Content);
	if (auto* const ContentSlot = Cast<UButtonSlot>(Content.Slot))
	{
		ContentSlot->SetPadding(Inset);
		ContentSlot->SetHorizontalAlignment(HAlign_Fill);
		ContentSlot->SetVerticalAlignment(VAlign_Fill);
	}
	return Pick;
}

void UW_CoopScreen::ShowAside(const FRTSCoopOption& Entry, const float Left)
{
	using namespace RTSCoopScreen;
	HideAside();
	auto* const Page = WidgetTree->ConstructWidget<UBorder>();
	Page->SetBrush(SliceBrush(M_Skin.Menu));
	Page->SetPadding(PopupPadding);
	Page->SetContent(MakePage(Entry));
	Page->SetVisibility(ESlateVisibility::HitTestInvisible);
	auto* const PageSlot = M_Root->AddChildToCanvas(Page);
	PageSlot->SetAnchors(FAnchors(0.5f, 0.5f));
	PageSlot->SetAlignment(FVector2D(0.f, 0.5f));
	PageSlot->SetPosition(FVector2D(Left, 0.f));
	PageSlot->SetAutoSize(true);
	PageSlot->SetZOrder(PopupLayer);
	M_Aside = Page;
}

void UW_CoopScreen::HideAside()
{
	if (M_Aside)
	{
		M_Aside->RemoveFromParent();
		M_Aside = nullptr;
	}
}

UWidget* UW_CoopScreen::MakeCard(const bool bOwn, const TOptional<FLinearColor>& TeamColour, UVerticalBox*& OutLines)
{
	using namespace RTSCoopScreen;
	auto* const Card = WidgetTree->ConstructWidget<UBorder>();
	Card->SetBrush(SliceBrush(bOwn ? M_Skin.RowOwn : M_Skin.Row));
	Card->SetPadding(CardPadding);
	auto* const Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	Card->SetContent(Columns);
	if (TeamColour.IsSet())
	{
		Columns->AddChildToHorizontalBox(Parts().MakeStripe(TeamColour.GetValue()))->SetVerticalAlignment(VAlign_Fill);
	}
	OutLines = WidgetTree->ConstructWidget<UVerticalBox>();
	auto* const LinesSlot = Columns->AddChildToHorizontalBox(OutLines);
	LinesSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LinesSlot->SetPadding(CardLinesPadding);
	return Card;
}

UWidget* UW_CoopScreen::MakeButton(const FText& Label, const ERTSCoopButton Action, const bool bEnabled,
	const bool bConfirm, const float Width, const int32 Value)
{
	using namespace RTSCoopScreen;
	auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(Width);
	Box->SetHeightOverride(ButtonHeight);
	auto* const Button = WidgetTree->ConstructWidget<URTSCoopButton>(URTSCoopButton::StaticClass(),
		MakeUniqueObjectName(WidgetTree, URTSCoopButton::StaticClass(),
			*FString::Printf(TEXT("CoBtn_%s"), ActionName(Action))));
	Button->SetStyle(ButtonLook(bConfirm ? M_Skin.ConfirmButton : M_Skin.Button));
	Button->Setup(this, Action, Value, M_Seat);
	Button->SetIsEnabled(bEnabled);
	Box->SetContent(Button);
	auto* const Text = MakeText(Label, UnitVariantSelectionWidgets::ButtonFontSize, bEnabled ? M_Skin.Bright() : M_Skin.Muted(), true);
	Button->SetContent(Text);
	if (auto* const TextSlot = Cast<UButtonSlot>(Text->Slot))
	{
		TextSlot->SetPadding(ButtonPadding);
		TextSlot->SetHorizontalAlignment(HAlign_Center);
		TextSlot->SetVerticalAlignment(VAlign_Center);
	}
	return Box;
}

UWidget* UW_CoopScreen::MakeSwatch(const FLinearColor& Colour)
{
	using namespace RTSCoopScreen;
	auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(SwatchSize);
	Box->SetHeightOverride(SwatchSize);
	auto* const Chip = WidgetTree->ConstructWidget<UImage>();
	Chip->SetBrush(RoundedBrush(Colour.A > 0.f ? Colour : CamoFill, SwatchRim));
	Box->SetContent(Chip);
	return Box;
}

void UW_CoopScreen::AddSetting(UHorizontalBox& Line, const FText& Caption, const ERTSCoopButton Kind, const uint8 Seat,
	const bool bEditable, const float Width)
{
	using namespace RTSCoopScreen;
	const auto Entries = Options(Kind, Seat);
	auto* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	constexpr float CaptionGap = 3.f;
	if (not Caption.IsEmpty())
	{
		Column->AddChildToVerticalBox(MakeText(Caption, SmallSize, M_Skin.Muted()))
			->SetPadding(FMargin(PlainTextLeft, 0.f, 0.f, CaptionGap));
	}
	auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(Width);
	Box->SetHeightOverride(FieldHeight);
	Column->AddChildToVerticalBox(Box);
	auto* const Value = MakeValue(FindOption(Entries, Chosen(Kind, Seat)), bEditable);
	if (bEditable)
	{
		Box->SetContent(MakeField(*Value, Kind, Seat));
		M_Fields.Add(FieldKey(Kind, Seat), Box);
	}
	else
	{
		Box->SetContent(Value);
	}
	Line.AddChildToHorizontalBox(Column)->SetPadding(FMargin(0.f, 0.f, CellGap, 0.f));
}

UWidget* UW_CoopScreen::MakeValue(const FRTSCoopOption* Entry, const bool bEditable)
{
	using namespace RTSCoopScreen;
	auto* const Value = WidgetTree->ConstructWidget<UHorizontalBox>();
	const bool bSwatch = Entry && Entry->Swatch.IsSet();
	if (bSwatch)
	{
		auto* const SwatchSlot = Value->AddChildToHorizontalBox(MakeSwatch(Entry->Swatch.GetValue()));
		SwatchSlot->SetVerticalAlignment(VAlign_Center);
		SwatchSlot->SetPadding(FMargin(bEditable ? FieldTextLeft : PlainTextLeft, 0.f, 0.f, 0.f));
	}
	UTexture2D* const Face = Entry ? Entry->Icon.Get() : nullptr;
	if (Face)
	{
		auto* const IconSlot = Value->AddChildToHorizontalBox(MakeIcon(Face, IconSize));
		IconSlot->SetVerticalAlignment(VAlign_Center);
		IconSlot->SetPadding(FMargin(bEditable ? IconLeft : 0.f, 0.f, 0.f, 0.f));
	}
	auto* const Text = MakeText(Entry ? Entry->Name : FText::FromString(TEXT("-")), ValueSize, M_Skin.Bright());
	Text->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	auto* const TextSlot = Value->AddChildToHorizontalBox(Text);
	TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	const float TextLeft = Face ? IconGap : bEditable || bSwatch ? FieldTextLeft : PlainTextLeft;
	TextSlot->SetPadding(FMargin(TextLeft, 0.f, bEditable ? FieldTextRight : 0.f, 0.f));
	return Value;
}

UWidget* UW_CoopScreen::MakeField(UWidget& Value, const ERTSCoopButton Kind, const uint8 Seat)
{
	using namespace RTSCoopScreen;
	auto* const Field = WidgetTree->ConstructWidget<URTSCoopButton>(URTSCoopButton::StaticClass(),
		MakeUniqueObjectName(WidgetTree, URTSCoopButton::StaticClass(),
			*FString::Printf(TEXT("CoDd_%s_S%d"), ActionName(Kind), int32(Seat))));
	Field->SetStyle(ButtonLook(SliceBrush(M_Skin.Combo), SliceBrush(M_Skin.ComboHovered), SliceBrush(M_Skin.ComboPressed)));
	Field->Setup(this, ERTSCoopButton::OpenDropdown, int32(Kind), Seat);
	Field->SetContent(&Value);
	if (auto* const ValueSlot = Cast<UButtonSlot>(Value.Slot))
	{
		ValueSlot->SetPadding(FMargin(0.f));
		ValueSlot->SetHorizontalAlignment(HAlign_Fill);
		ValueSlot->SetVerticalAlignment(VAlign_Center);
	}
	return Field;
}

UTextBlock* UW_CoopScreen::AddFooter(const FText& Status, const bool bProblem, const TArray<UWidget*>& Left,
	const TArray<UWidget*>& Right)
{
	using namespace RTSCoopScreen;
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	const auto AddButtons = [Line](const TArray<UWidget*>& Buttons)
	{
		for (auto* const Button : Buttons)
		{
			auto* const ButtonSlot = Line->AddChildToHorizontalBox(Button);
			ButtonSlot->SetVerticalAlignment(VAlign_Center);
			ButtonSlot->SetPadding(FMargin(0.f, 0.f, CellGap, 0.f));
		}
	};
	AddButtons(Left);
	auto* const Text = MakeText(Status, StatusSize, bProblem ? M_Skin.Warning() : M_Skin.Muted(), true);
	Text->SetJustification(ETextJustify::Center);
	Text->SetAutoWrapText(true);
	auto* const TextSlot = Line->AddChildToHorizontalBox(Text);
	TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	TextSlot->SetPadding(FMargin(SectionGap, 0.f));
	AddButtons(Right);
	M_Content->AddChildToVerticalBox(Line)->SetPadding(FMargin(0.f, SectionGap, 0.f, 0.f));
	return Text;
}

void UW_CoopScreen::CloseDropdown()
{
	if (M_Catcher)
	{
		M_Catcher->RemoveFromParent();
	}
	if (M_Popup)
	{
		M_Popup->RemoveFromParent();
	}
	M_Catcher = nullptr;
	M_Popup = nullptr;
	M_Pages.Reset();
	M_Dropdown = FDropdown();
}

bool UW_CoopScreen::TryOpenDropdown()
{
	using namespace RTSCoopScreen;
	const UWidget* const Field = M_Fields.FindRef(FieldKey(M_Dropdown.Kind, M_Dropdown.Seat));
	const auto Entries = Options(M_Dropdown.Kind, M_Dropdown.Seat);
	if (not IsValid(Field) || Entries.IsEmpty())
	{
		return false;
	}
	const FGeometry& FieldArea = Field->GetCachedGeometry();
	const FGeometry& RootArea = M_Root->GetCachedGeometry();
	if (FieldArea.GetLocalSize().IsNearlyZero() || RootArea.GetLocalSize().IsNearlyZero())
	{
		return false;
	}
	const FVector2D FieldTop = RootArea.AbsoluteToLocal(FieldArea.GetAbsolutePosition());
	const FVector2D FieldBottom = RootArea.AbsoluteToLocal(FieldArea.LocalToAbsolute(FieldArea.GetLocalSize()));
	AddCatcher();
	auto* const Popup = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),
		MakeUniqueObjectName(WidgetTree, UBorder::StaticClass(), TEXT("CoDdPopup")));
	Popup->SetBrush(SliceBrush(M_Skin.Menu));
	Popup->SetPadding(PopupPadding);
	auto* const Columns = WidgetTree->ConstructWidget<UHorizontalBox>();
	Popup->SetContent(Columns);
	Columns->AddChildToHorizontalBox(MakeOptionList(Entries, FieldBottom.X - FieldTop.X));
	if (not Entries[0].Description.IsEmpty())
	{
		auto* const Divider = WidgetTree->ConstructWidget<USizeBox>();
		Divider->SetWidthOverride(DividerWidth);
		Divider->SetContent(Parts().MakeImage(RoundedBrush(DividerColour, DividerColour)));
		Columns->AddChildToHorizontalBox(Divider)->SetPadding(FMargin(CellGap, 0.f));
		Columns->AddChildToHorizontalBox(MakePages(Entries));
		Describe(M_Dropdown.Described.Get(Chosen(M_Dropdown.Kind, M_Dropdown.Seat)));
	}
	M_Popup = Popup;
	PlacePopup(*Popup, FieldTop, FieldBottom);
	return true;
}

void UW_CoopScreen::AddCatcher()
{
	using namespace RTSCoopScreen;
	// An invisible full-screen button: a press outside the list closes it and changes nothing.
	auto* const Catcher = WidgetTree->ConstructWidget<URTSCoopButton>(URTSCoopButton::StaticClass(),
		MakeUniqueObjectName(WidgetTree, URTSCoopButton::StaticClass(), TEXT("CoDdCatcher")));
	Catcher->SetStyle(ButtonLook(EmptyBrush(), EmptyBrush(), EmptyBrush()));
	Catcher->Setup(this, ERTSCoopButton::CloseDropdown, 0, 0);
	auto* const CatcherSlot = M_Root->AddChildToCanvas(Catcher);
	CatcherSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	CatcherSlot->SetOffsets(FMargin(0.f));
	CatcherSlot->SetZOrder(CatcherLayer);
	M_Catcher = Catcher;
}

void UW_CoopScreen::PlacePopup(UWidget& Popup, const FVector2D& FieldTop, const FVector2D& FieldBottom)
{
	using namespace RTSCoopScreen;
	auto* const PopupSlot = M_Root->AddChildToCanvas(&Popup);
	PopupSlot->SetAutoSize(true);
	PopupSlot->SetZOrder(PopupLayer);
	Popup.ForceLayoutPrepass();
	const FVector2D Size = Popup.GetDesiredSize();
	const FVector2D Screen = M_Root->GetCachedGeometry().GetLocalSize();
	const double MaxLeft = FMath::Max<double>(ScreenMargin, Screen.X - Size.X - ScreenMargin);
	const double MaxTop = FMath::Max<double>(ScreenMargin, Screen.Y - Size.Y - ScreenMargin);
	const double Left = FMath::Clamp<double>(FieldTop.X, ScreenMargin, MaxLeft);
	double Top = FieldBottom.Y + PopupGap;
	if (Top > MaxTop)
	{
		// No room under the field: above it, or as low as the screen allows for a list taller than that.
		const double Above = FieldTop.Y - PopupGap - Size.Y;
		Top = Above >= ScreenMargin ? Above : MaxTop;
	}
	PopupSlot->SetPosition(FVector2D(Left, Top));
}

UWidget* UW_CoopScreen::MakeOptionList(const TArray<FRTSCoopOption>& Entries, const float Width)
{
	const int32 Current = Chosen(M_Dropdown.Kind, M_Dropdown.Seat);
	auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetMinDesiredWidth(Width);
	auto* const List = WidgetTree->ConstructWidget<UVerticalBox>();
	Box->SetContent(List);
	for (const auto& Entry : Entries)
	{
		List->AddChildToVerticalBox(MakeOption(Entry, Entry.Value == Current));
	}
	return Box;
}

UWidget* UW_CoopScreen::MakeOption(const FRTSCoopOption& Entry, const bool bCurrent)
{
	using namespace RTSCoopScreen;
	auto* const Option = WidgetTree->ConstructWidget<URTSCoopButton>(URTSCoopButton::StaticClass(),
		MakeUniqueObjectName(WidgetTree, URTSCoopButton::StaticClass(), *FString::Printf(TEXT("CoOpt_%s_S%d_V%d"),
			ActionName(M_Dropdown.Kind), int32(M_Dropdown.Seat), Entry.Value)));
	const FSlateBrush Hovered = SliceBrush(M_Skin.OptionHovered);
	Option->SetStyle(ButtonLook(bCurrent ? SliceBrush(M_Skin.OptionSelected) : EmptyBrush(), Hovered, Hovered));
	Option->Setup(this, M_Dropdown.Kind, Entry.Value, M_Dropdown.Seat);
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (Entry.Swatch.IsSet())
	{
		auto* const SwatchSlot = Line->AddChildToHorizontalBox(MakeSwatch(Entry.Swatch.GetValue()));
		SwatchSlot->SetVerticalAlignment(VAlign_Center);
		SwatchSlot->SetPadding(FMargin(0.f, 0.f, CellGap, 0.f));
	}
	UTexture2D* const Face = Entry.Icon.Get();
	if (Face)
	{
		auto* const IconSlot = Line->AddChildToHorizontalBox(MakeIcon(Face, IconSize));
		IconSlot->SetVerticalAlignment(VAlign_Center);
		IconSlot->SetPadding(FMargin(0.f, 0.f, CellGap, 0.f));
	}
	Line->AddChildToHorizontalBox(MakeText(Entry.Name, ValueSize, bCurrent ? M_Skin.Accent() : M_Skin.Bright(), bCurrent))
		->SetVerticalAlignment(VAlign_Center);
	Option->SetContent(Line);
	if (auto* const LineSlot = Cast<UButtonSlot>(Line->Slot))
	{
		LineSlot->SetPadding(Face ? IconOptionPadding : OptionPadding);
		LineSlot->SetHorizontalAlignment(HAlign_Left);
		LineSlot->SetVerticalAlignment(VAlign_Center);
	}
	return Option;
}

UWidget* UW_CoopScreen::MakePages(const TArray<FRTSCoopOption>& Entries)
{
	// All pages take their room at once, so the list never moves under the mouse while the player looks through it.
	auto* const Stack = WidgetTree->ConstructWidget<UOverlay>();
	Stack->SetVisibility(ESlateVisibility::HitTestInvisible);
	for (const auto& Entry : Entries)
	{
		auto* const Page = MakePage(Entry);
		Page->SetVisibility(ESlateVisibility::Hidden);
		Stack->AddChildToOverlay(Page);
		M_Pages.Add(Entry.Value, Page);
	}
	return Stack;
}

UWidget* UW_CoopScreen::MakePage(const FRTSCoopOption& Entry)
{
	using namespace RTSCoopScreen;
	const float Width = Entry.Details.IsEmpty() ? DescriptionWidth : DetailedWidth;
	auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(Width);
	auto* const Lines = WidgetTree->ConstructWidget<UVerticalBox>();
	Box->SetContent(Lines);
	UTexture2D* const Face = Entry.Icon.Get();
	auto* const Title = MakeText(Entry.Name, StatusSize, M_Skin.Accent(), true);
	auto* const About = MakeText(Entry.Description, SmallSize, M_Skin.Bright());
	if (Entry.Details.IsEmpty())
	{
		AddPictured(*Lines, Face, LargeIconSize, {Title}, Width);
		About->SetWrapTextAt(Width);
		Lines->AddChildToVerticalBox(About)->SetPadding(FMargin(0.f, CellGap, 0.f, 0.f));
		return Box;
	}
	AddPictured(*Lines, Face, LargeIconSize, {Title, About}, Width);
	for (const auto& Detail : Entry.Details)
	{
		AddPictured(*Lines, Detail.Icon.Get(), DetailIconSize, {MakeText(Detail.Name, SmallSize, M_Skin.Bright(), true),
			MakeText(Detail.Description, SmallSize, M_Skin.Muted())}, Width);
	}
	return Box;
}

void UW_CoopScreen::AddPictured(UVerticalBox& Lines, UTexture2D* Picture, const float PictureSize,
	const TArray<UTextBlock*>& Texts, const float Width)
{
	using namespace RTSCoopScreen;
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Lines.AddChildToVerticalBox(Line)->SetPadding(FMargin(0.f, 0.f, 0.f, CellGap));
	float TextWidth = Width;
	if (Picture)
	{
		Line->AddChildToHorizontalBox(MakeIcon(Picture, PictureSize))->SetPadding(FMargin(0.f, 0.f, CellGap, 0.f));
		TextWidth -= PictureSize + CellGap;
	}
	auto* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Line->AddChildToHorizontalBox(Column)->SetVerticalAlignment(VAlign_Center);
	for (auto* const Text : Texts)
	{
		// A fixed width: automatic wrapping is not known yet when the popup is measured and placed.
		Text->SetWrapTextAt(TextWidth);
		Column->AddChildToVerticalBox(Text);
	}
}

void UW_CoopScreen::Describe(const int32 Value)
{
	if (not M_Pages.Contains(Value))
	{
		return;
	}
	for (const auto& Page : M_Pages)
	{
		Page.Value->SetVisibility(Page.Key == Value ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
}

#undef LOCTEXT_NAMESPACE
