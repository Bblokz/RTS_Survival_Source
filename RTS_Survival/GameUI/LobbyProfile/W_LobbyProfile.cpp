#include "W_LobbyProfile.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "RTS_Survival/FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h"
#include "RTS_Survival/Game/UserSettings/LobbyProfile/RTSLobbyProfile.h"
#include "RTS_Survival/Game/UserSettings/PlayerName/RTSPlayerName.h"

#define LOCTEXT_NAMESPACE "RTSLobbyProfile"

// Sizes are on the 1920x1080 layout.
namespace RTSLobbyProfileUI
{
	using EButton = ERTSCoopButton;
	// Over the lobby screens, under the loading screen.
	constexpr int32 LayersUp = 50;
	// Panel sizes as rivet gaps across and rope turns down (UW_CoopScreen::PanelSize).
	constexpr int32 PlayerGaps = 2;
	constexpr int32 UnitsGaps = 11;
	constexpr int32 PanelTurns = 122;
	constexpr float PanelGap = 12.f;
	constexpr float FieldWidth = 292.f;
	const FMargin PlayerInset(14.f, 0.f, 0.f, 0.f);

	constexpr float FactionHeight = 62.f;
	constexpr float FlagSize = 42.f;
	const FMargin FactionPadding(12.f, 4.f, 10.f, 4.f);
	constexpr int32 CommanderColumns = 4;
	constexpr float FaceSize = 66.f;
	constexpr float FaceGap = 8.f;
	constexpr float PickRim = 3.f;

	constexpr int32 UnitColumns = 2;
	constexpr float ListHeight = 722.f;
	constexpr float CardWidth = 634.f;
	// Room for a version name on two lines under its picture.
	constexpr float CardHeight = 156.f;
	constexpr float CardGap = 6.f;
	constexpr float CardSpacing = 16.f;
	constexpr float NameWidth = 170.f;
	constexpr float BarWidth = 10.f;
	const FMargin CardPadding(16.f, 8.f, 10.f, 8.f);
	constexpr int32 RoomyVersions = 3;
	constexpr int32 SmallVersions = 4;
	constexpr float VersionGap = 4.f;
	const FVector2D PictureSize(132.f, 84.f);
	const FVector2D SmallPictureSize(100.f, 66.f);
	// Five versions take the width of four small ones.
	const FVector2D TightPictureSize(78.f, 52.f);
	const FVector2D CheckSize(30.f, 26.f);
	// Inside the picture, clear of the lit frame around it.
	const FMargin CheckInset(0.f, 8.f, 10.f, 0.f);
	constexpr float LabelHeight = 36.f;
	constexpr int32 FactionSize = 16;

	constexpr float CaptionGap = 4.f;
	constexpr float BlockGap = 12.f;
	constexpr float SectionGap = 10.f;
	constexpr float ButtonWidth = 206.f;
	constexpr float ResetWidth = 280.f;
	constexpr int32 HeadingSize = 19;
	constexpr int32 NameSize = 18;
	constexpr int32 TextSize = 16;
	constexpr int32 SmallSize = 14;
	constexpr auto FlagPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/FactionFlags/T_Faction_");

	static int32 VersionValue(const int32 Index, const EUnitVariant Variant)
	{
		return Index * UnitVariants::MaxVariantsPerUnit + int32(Variant);
	}

	static FSlateBrush Ring(const FLinearColor& Colour)
	{
		FSlateBrush Brush = RTSSteel::RoundedBrush(FLinearColor::Transparent, Colour);
		Brush.OutlineSettings.Width = PickRim;
		return Brush;
	}

	// The chosen one carries the red rim, the others light up under the mouse.
	static FButtonStyle PickLook(const FRTSSteelSkin& Skin, const bool bChosen)
	{
		const FSlateBrush Chosen = Ring(Skin.Accent().GetSpecifiedColor());
		const FSlateBrush Lit = Ring(Skin.Muted().GetSpecifiedColor());
		return bChosen ? RTSSteel::ButtonLook(Chosen, Chosen, Chosen) : RTSSteel::ButtonLook(RTSSteel::EmptyBrush(), Lit, Chosen);
	}

	static FScrollBarStyle BarLook()
	{
		const FSlateBrush Thumb = RTSSteel::RoundedBrush(RTSSteel::DividerColour, RTSSteel::PlainRim);
		FScrollBarStyle Look;
		Look.SetVerticalBackgroundImage(RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainFill));
		Look.SetNormalThumbImage(Thumb);
		Look.SetHoveredThumbImage(RTSSteel::RoundedBrush(RTSSteel::PlainRim, RTSSteel::PlainRim));
		Look.SetDraggedThumbImage(RTSSteel::RoundedBrush(RTSSteel::PlainRim, RTSSteel::PlainRim));
		return Look;
	}
}

void UW_LobbyProfile::Show(APlayerController* Player, UUserWidget* Opener)
{
	auto* const Menu = CreateWidget<UW_LobbyProfile>(Player, StaticClass());
	if (not IsValid(Menu))
	{
		return;
	}
	Menu->LoadArmy();
	for (const auto& Flag : {TPair<ERTSFaction, const TCHAR*>(ERTSFaction::GerBreakthroughDoctrine, TEXT("Breakthrough")),
		TPair<ERTSFaction, const TCHAR*>(ERTSFaction::GerStrikeDivision, TEXT("StrikeDivision"))})
	{
		Menu->M_Flags.Add(Flag.Key, LoadObject<UTexture2D>(nullptr,
			*FString::Printf(TEXT("%s%s.T_Faction_%s"), RTSLobbyProfileUI::FlagPath, Flag.Value, Flag.Value)));
		Menu->M_FlagPaints.Add(Flag.Key, LoadObject<UTexture2D>(nullptr,
			*FString::Printf(TEXT("%s%s_Team.T_Faction_%s_Team"), RTSLobbyProfileUI::FlagPath, Flag.Value, Flag.Value)));
	}
	const auto* const Service = Menu->Lobby();
	Menu->bM_FromLobby = Service && Service->State() == ERTSLobbyState::Lobby;
	Menu->M_Opener = Opener;
	Menu->M_HiddenMenus.Hide(*Menu);
	Display(Player, Menu, RTSLobbyProfileUI::LayersUp);
}

void UW_LobbyProfile::NativeDestruct()
{
	M_HiddenMenus.Restore();
	if (M_Opener.IsValid() && M_Opener->IsInViewport())
	{
		M_Opener->SetKeyboardFocus();
	}
	Super::NativeDestruct();
}

void UW_LobbyProfile::NativeTick(const FGeometry& Geometry, const float Delta)
{
	Super::NativeTick(Geometry, Delta);
	// The choices are frozen once the match is starting, and the players must see the lobby count down.
	const auto* const Service = Lobby();
	if (bM_Closing || (bM_FromLobby && (not Service || Service->State() != ERTSLobbyState::Lobby)))
	{
		RemoveFromParent();
		return;
	}
	for (const int32 Index : M_StaleCards)
	{
		if (M_Cards.IsValidIndex(Index) && M_Cards[Index])
		{
			M_Cards[Index]->SetContent(MakeUnitCard(Index));
		}
	}
	M_StaleCards.Reset();
}

FReply UW_LobbyProfile::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	const FReply Reply = Super::NativeOnKeyDown(Geometry, KeyEvent);
	if (Reply.IsEventHandled() || KeyEvent.GetKey() != EKeys::Escape)
	{
		return Reply;
	}
	bM_Closing = true;
	return FReply::Handled();
}

FText UW_LobbyProfile::Title() const
{
	return LOCTEXT("Title", "PLAYER PROFILE");
}

FText UW_LobbyProfile::Subtitle() const
{
	return LOCTEXT("Subtitle", "SKIRMISH AND CO-OP");
}

bool UW_LobbyProfile::IsSolid() const
{
	// The lobby map is an empty level.
	const auto* const World = GetWorld();
	return URTSLobbyService::IsLobby(World);
}

void UW_LobbyProfile::Populate(URTSLobbyService&)
{
	using namespace RTSLobbyProfileUI;
	HideAside();
	M_StaleCards.Reset();
	M_Units = RTSLobbyProfile::Units(RTSLobbyProfile::Get().Faction);
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Line->AddChildToHorizontalBox(MakePlayerPanel())->SetPadding(FMargin(0.f, 0.f, PanelGap, 0.f));
	Line->AddChildToHorizontalBox(MakeUnitsPanel());
	M_Content->AddChildToVerticalBox(Line);
	constexpr bool bEnabled = true;
	constexpr bool bConfirm = false;
	constexpr bool bProblem = false;
	AddFooter(FText(), bProblem,
		{MakeButton(LOCTEXT("Back", "BACK"), EButton::Back, bEnabled, bConfirm, ButtonWidth)},
		{MakeButton(LOCTEXT("Reset", "RESET TO STANDARD"), EButton::ResetVariants, not M_Units.IsEmpty(), bConfirm, ResetWidth)});
}

UWidget* UW_LobbyProfile::MakePlayerPanel()
{
	using namespace RTSLobbyProfileUI;
	UVerticalBox* Outer = nullptr;
	auto* const Panel = MakePanel(LOCTEXT("Player", "PLAYER"), FText::FromString(RTSPlayerName::Saved()),
		PanelSize(PlayerGaps, PanelTurns), Outer);
	auto* const Body = WidgetTree->ConstructWidget<UVerticalBox>();
	Outer->AddChildToVerticalBox(Body)->SetPadding(PlayerInset);
	AddFactions(*Body);
	AddCommanders(*Body);
	const auto AddField = [this, Body](const FText& Caption, const EButton Kind)
	{
		constexpr uint8 NoSeat = 0;
		constexpr bool bEditable = true;
		auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
		AddSetting(*Line, Caption, Kind, NoSeat, bEditable, FieldWidth);
		Body->AddChildToVerticalBox(Line)->SetPadding(FMargin(0.f, SectionGap, 0.f, 0.f));
	};
	AddField(LOCTEXT("Colour", "TEAM COLOUR"), EButton::SetColour);
	AddField(LOCTEXT("Infantry", "STARTING INFANTRY (CO-OP)"), EButton::SetSupport);
	return Panel;
}

void UW_LobbyProfile::AddFactions(UVerticalBox& Body)
{
	using namespace RTSLobbyProfileUI;
	const int32 Current = Chosen(EButton::SetFaction, 0);
	const auto Colours = FactionTeamColorPickerLayout::GetTeamColorOptions();
	const int32 ColourIndex = Chosen(ERTSCoopButton::SetColour, 0);
	const FLinearColor TeamColor = Colours.IsValidIndex(ColourIndex) ? Colours[ColourIndex].Color : FLinearColor::Transparent;
	Body.AddChildToVerticalBox(MakeText(LOCTEXT("Faction", "FACTION"), SmallSize, Muted()))
		->SetPadding(FMargin(0.f, 0.f, 0.f, CaptionGap));
	for (const auto& Entry : ArmyOptions(EButton::SetFaction))
	{
		const bool bChosen = Entry.Value == Current;
		auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
		auto* const FlagBox = WidgetTree->ConstructWidget<USizeBox>();
		FlagBox->SetWidthOverride(FlagSize);
		FlagBox->SetHeightOverride(FlagSize);
		if (auto* const Flag = M_Flags.FindRef(ERTSFaction(Entry.Value)).Get())
		{
			TArray<UWidget*> Layers = {Parts().MakeImage(RTSSteel::WholeBrush(Flag))};
			auto* const FlagPaint = M_FlagPaints.FindRef(ERTSFaction(Entry.Value)).Get();
			if (FlagPaint && TeamColor.A > 0.f)
			{
				FSlateBrush Paint = RTSSteel::WholeBrush(FlagPaint);
				Paint.TintColor = TeamColor.CopyWithNewOpacity(1.f);
				Layers.Add(Parts().MakeImage(Paint));
			}
			FlagBox->SetContent(Parts().MakeLayers(Layers, FVector2D(FlagSize, FlagSize)));
		}
		Line->AddChildToHorizontalBox(FlagBox)->SetVerticalAlignment(VAlign_Center);
		auto* const NameSlot = Line->AddChildToHorizontalBox(
			MakeText(Entry.Name, FactionSize, bChosen ? Accent() : Bright(), bChosen));
		NameSlot->SetVerticalAlignment(VAlign_Center);
		NameSlot->SetPadding(FMargin(SectionGap, 0.f, 0.f, 0.f));
		const FSlateBrush Plate = RTSSteel::SliceBrush(bChosen ? M_Skin.RowOwn : M_Skin.Row);
		const FSlateBrush Lit = RTSSteel::SliceBrush(M_Skin.RowOwn);
		auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(FieldWidth);
		Box->SetHeightOverride(FactionHeight);
		Box->SetContent(MakePick(EButton::SetFaction, Entry.Value, RTSSteel::ButtonLook(Plate, Lit, Lit), *Line,
			FactionPadding));
		Body.AddChildToVerticalBox(Box)->SetPadding(FMargin(0.f, 0.f, 0.f, CardGap));
	}
}

void UW_LobbyProfile::AddCommanders(UVerticalBox& Body)
{
	using namespace RTSLobbyProfileUI;
	const int32 Current = Chosen(EButton::SetCommander, 0);
	Body.AddChildToVerticalBox(MakeText(LOCTEXT("Commander", "COMMANDER"), SmallSize, Muted()))
		->SetPadding(FMargin(0.f, BlockGap, 0.f, CaptionGap));
	UHorizontalBox* Line = nullptr;
	FText Name;
	int32 Count = 0;
	for (const auto& Entry : ArmyOptions(EButton::SetCommander))
	{
		const bool bChosen = Entry.Value == Current;
		Name = bChosen ? Entry.Name : Name;
		if (Count++ % CommanderColumns == 0)
		{
			Line = WidgetTree->ConstructWidget<UHorizontalBox>();
			Body.AddChildToVerticalBox(Line)->SetPadding(FMargin(0.f, 0.f, 0.f, FaceGap));
		}
		Line->AddChildToHorizontalBox(MakePick(EButton::SetCommander, Entry.Value, PickLook(M_Skin, bChosen),
			*MakeIcon(Entry.Icon.Get(), FaceSize - 2.f * PickRim), FMargin(PickRim)))->SetPadding(FMargin(0.f, 0.f, FaceGap, 0.f));
	}
	Body.AddChildToVerticalBox(MakeText(Name, HeadingSize, Accent(), true));
	Body.AddChildToVerticalBox(MakeText(LOCTEXT("HoverHelp", "Hover a commander for the abilities."), SmallSize, Muted()));
}

UScrollBox* UW_LobbyProfile::MakeScroll()
{
	using namespace RTSLobbyProfileUI;
	auto* const Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(),
		MakeUniqueObjectName(WidgetTree, UScrollBox::StaticClass(), TEXT("CoUnitList")));
	Scroll->SetWidgetBarStyle(BarLook());
	Scroll->SetScrollbarThickness(FVector2D(BarWidth, BarWidth));
	Scroll->SetAnimateWheelScrolling(true);
	// Without this the box draws its own shadows over the first and last card.
	FScrollBoxStyle Plain;
	Plain.SetTopShadowBrush(RTSSteel::EmptyBrush());
	Plain.SetBottomShadowBrush(RTSSteel::EmptyBrush());
	Scroll->SetWidgetStyle(Plain);
	return Scroll;
}

UWidget* UW_LobbyProfile::MakeUnitsPanel()
{
	using namespace RTSLobbyProfileUI;
	UVerticalBox* Body = nullptr;
	auto* const Panel = MakePanel(LOCTEXT("Units", "UNIT VARIANTS"), FText(), PanelSize(UnitsGaps, PanelTurns), Body);
	auto* const Area = WidgetTree->ConstructWidget<USizeBox>();
	Area->SetHeightOverride(ListHeight);
	M_Scroll = MakeScroll();
	Area->SetContent(M_Scroll);
	Body->AddChildToVerticalBox(Area);
	M_Cards.Reset();
	UHorizontalBox* Line = nullptr;
	for (int32 Index = 0; Index < M_Units.Num(); ++Index)
	{
		if (Index % UnitColumns == 0)
		{
			Line = WidgetTree->ConstructWidget<UHorizontalBox>();
			M_Scroll->AddChild(Line);
		}
		auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(CardWidth);
		Box->SetHeightOverride(CardHeight);
		Box->SetContent(MakeUnitCard(Index));
		M_Cards.Add(Box);
		const bool bLast = Index % UnitColumns == UnitColumns - 1;
		Line->AddChildToHorizontalBox(Box)->SetPadding(FMargin(0.f, 0.f, bLast ? 0.f : CardSpacing, CardGap));
	}
	if (M_Units.IsEmpty())
	{
		M_Scroll->AddChild(MakeText(LOCTEXT("NoUnits", "This faction has no unit variants yet."), TextSize, Muted()));
	}
	M_Scroll->SetScrollOffset(M_Offset);
	return Panel;
}

UWidget* UW_LobbyProfile::MakeUnitCard(const int32 Index)
{
	using namespace RTSLobbyProfileUI;
	const FTrainingOption& Unit = M_Units[Index];
	const EUnitVariant Current = RTSLobbyProfile::Get().Variant(Unit);
	const bool bChanged = Current != EUnitVariant::Base;
	auto* const Card = WidgetTree->ConstructWidget<UBorder>();
	Card->SetBrush(RTSSteel::SliceBrush(M_Skin.Row));
	Card->SetPadding(CardPadding);
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Card->SetContent(Line);

	auto* const Names = WidgetTree->ConstructWidget<UVerticalBox>();
	const auto AddName = [this, Names](const FText& Text, const int32 Size, const FSlateColor& Colour, const bool bBold)
	{
		auto* const Block = MakeText(Text, Size, Colour, bBold);
		Block->SetWrapTextAt(NameWidth);
		Names->AddChildToVerticalBox(Block)->SetPadding(FMargin(0.f, CaptionGap, 0.f, 0.f));
	};
	AddName(M_Catalogue.UnitName(Unit), HeadingSize, Bright(), true);
	AddName(M_Catalogue.VariantName(Unit, Current), TextSize, bChanged ? Accent() : Muted(), false);
	auto* const NamesBox = WidgetTree->ConstructWidget<USizeBox>();
	NamesBox->SetWidthOverride(NameWidth);
	NamesBox->SetContent(Names);
	Line->AddChildToHorizontalBox(NamesBox);

	const int32 VersionCount = M_Catalogue.Count(Unit);
	const FVector2D& VersionSize = VersionCount <= RoomyVersions
		                               ? PictureSize
		                               : VersionCount <= SmallVersions ? SmallPictureSize : TightPictureSize;
	for (int32 Value = 0; Value < UnitVariants::MaxVariantsPerUnit; ++Value)
	{
		const EUnitVariant Variant = EUnitVariant(Value);
		if (M_Catalogue.Has(Unit, Variant))
		{
			auto* const VersionSlot = Line->AddChildToHorizontalBox(
				MakeVersion(Index, Variant, VersionSize, Variant == Current));
			VersionSlot->SetPadding(FMargin(VersionGap, 0.f, 0.f, 0.f));
			VersionSlot->SetVerticalAlignment(VAlign_Top);
		}
	}
	return Card;
}

UWidget* UW_LobbyProfile::MakeVersion(const int32 Index, const EUnitVariant Variant, const FVector2D& Size,
	const bool bChosen)
{
	using namespace RTSLobbyProfileUI;
	const FTrainingOption& Unit = M_Units[Index];
	auto* const Stack = WidgetTree->ConstructWidget<UOverlay>();
	Stack->AddChildToOverlay(MakePicture(Unit, Variant, Size, bChosen));
	if (bChosen)
	{
		auto* const CheckSlot = Stack->AddChildToOverlay(MakeCheck());
		CheckSlot->SetHorizontalAlignment(HAlign_Right);
		CheckSlot->SetVerticalAlignment(VAlign_Top);
		CheckSlot->SetPadding(CheckInset);
	}
	auto* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	const FText Name = M_Catalogue.VariantName(Unit, Variant);
	Column->AddChildToVerticalBox(MakePick(EButton::SetVariant, VersionValue(Index, Variant), PickLook(M_Skin, bChosen),
		*Stack, FMargin(PickRim)));
	auto* const Label = MakeText(Name, SmallSize, bChosen ? Accent() : Muted(), bChosen);
	Label->SetJustification(ETextJustify::Center);
	// Two lines at most fit under the picture; a long name wraps instead of running into its neighbour.
	Label->SetWrapTextAt(Size.X + 2.f * PickRim);
	Label->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	auto* const LabelBox = WidgetTree->ConstructWidget<USizeBox>();
	LabelBox->SetWidthOverride(Size.X + 2.f * PickRim);
	LabelBox->SetMaxDesiredHeight(LabelHeight);
	LabelBox->SetContent(Label);
	Column->AddChildToVerticalBox(LabelBox);
	return Column;
}

UWidget* UW_LobbyProfile::MakeCheck()
{
	using namespace RTSLobbyProfileUI;
	FSlateBrush Brush;
	Brush.SetResourceObject(M_Skin.CheckMark);
	Brush.ImageSize = CheckSize;
	if (not IsValid(M_Skin.CheckMark))
	{
		RTSFunctionLibrary::ReportError("The player profile menu has no T_CoopCheck; the chosen version shows no check.");
		Brush.DrawAs = ESlateBrushDrawType::NoDrawType;
	}
	auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetWidthOverride(CheckSize.X);
	Box->SetHeightOverride(CheckSize.Y);
	Box->SetContent(Parts().MakeImage(Brush));
	return Box;
}

void UW_LobbyProfile::Equip(const int32 Index, const EUnitVariant Variant)
{
	if (not M_Units.IsValidIndex(Index))
	{
		return;
	}
	FRTSLobbyProfile Profile = RTSLobbyProfile::Get();
	Profile.Choose(M_Units[Index], Variant);
	StoreProfile(Profile);
	M_StaleCards.Add(Index);
}

void UW_LobbyProfile::Act(const ERTSCoopButton Action, const int32 Value, uint8)
{
	using namespace RTSLobbyProfileUI;
	switch (Action)
	{
	case EButton::Back:
		bM_Closing = true;
		return;
	case EButton::SetVariant:
		Equip(Value / UnitVariants::MaxVariantsPerUnit, EUnitVariant(Value % UnitVariants::MaxVariantsPerUnit));
		return;
	case EButton::ResetVariants:
	{
		FRTSLobbyProfile Profile = RTSLobbyProfile::Get();
		for (const auto& Unit : M_Units)
		{
			Profile.Choose(Unit, EUnitVariant::Base);
		}
		StoreProfile(Profile);
		break;
	}
	default:
		if (not TryChangeProfile(Action, Value))
		{
			return;
		}
		break;
	}
	M_Offset = Action == EButton::SetFaction || not M_Scroll ? 0.f : M_Scroll->GetScrollOffset();
	Rebuild();
}

TArray<FRTSCoopOption> UW_LobbyProfile::Options(const ERTSCoopButton Kind, uint8) const
{
	if (Kind != ERTSCoopButton::SetColour)
	{
		return ArmyOptions(Kind);
	}
	TArray<FRTSCoopOption> Result;
	const auto Colours = FactionTeamColorPickerLayout::GetTeamColorOptions();
	for (int32 Index = 0; Index < Colours.Num(); ++Index)
	{
		Result.Add({Index, Colours[Index].Name, FText(), Colours[Index].Color});
	}
	return Result;
}

int32 UW_LobbyProfile::Chosen(const ERTSCoopButton Kind, uint8) const
{
	const auto& Profile = RTSLobbyProfile::Get();
	switch (Kind)
	{
	case ERTSCoopButton::SetColour: return Profile.Palette;
	case ERTSCoopButton::SetFaction: return int32(Profile.Faction);
	case ERTSCoopButton::SetCommander: return int32(Profile.Commander);
	case ERTSCoopButton::SetSupport: return int32(Profile.Support);
	default: return INDEX_NONE;
	}
}

void UW_LobbyProfile::Hover(const ERTSCoopButton Action, const int32 Value)
{
	using namespace RTSLobbyProfileUI;
	Super::Hover(Action, Value);
	if (Action != EButton::SetCommander)
	{
		return;
	}
	const auto Entries = ArmyOptions(Action);
	const auto* const Entry = Entries.FindByPredicate([Value](const FRTSCoopOption& Candidate)
	{
		return Candidate.Value == Value;
	});
	if (Entry)
	{
		// Beside the player panel, over the unit list.
		const float PlayerWidth = PanelSize(PlayerGaps, PanelTurns).X;
		const float Total = PlayerWidth + PanelGap + PanelSize(UnitsGaps, PanelTurns).X;
		ShowAside(*Entry, PlayerWidth - Total / 2.f + VersionGap);
	}
}

void UW_LobbyProfile::Unhover(const ERTSCoopButton Action, int32)
{
	if (Action == ERTSCoopButton::SetCommander)
	{
		HideAside();
	}
}

#undef LOCTEXT_NAMESPACE
