// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_SkirmishLobby.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "RTS_Survival/FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Lobby/UI/W_CoopLobby.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Game/UserSettings/LobbyProfile/RTSLobbyProfile.h"
#include "RTS_Survival/Game/UserSettings/PlayerName/RTSPlayerName.h"
#include "RTS_Survival/GameUI/LobbyProfile/W_LobbyProfile.h"
#include "RTS_Survival/Skirmish/SkirmishLanSetup.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/SkirmishLobbyRules.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

#define LOCTEXT_NAMESPACE "SkirmishLobby"

// Sizes are on the 1920x1080 layout and follow the co-op lobby.
namespace SkirmishLobbyUI
{
	using EButton = ERTSCoopButton;

	// Stands behind the German armies in the faction list; no ERTSFaction has this value.
	constexpr int32 ShieldRailsArmy = 1000;
	constexpr int32 MapGaps = 4;
	constexpr int32 PlayersGaps = 7;
	constexpr int32 PanelTurns = 94;
	constexpr float PanelGap = 12.f;
	constexpr float LineGap = 8.f;
	constexpr float CardGap = 12.f;
	constexpr float PictureSize = 376.f;
	constexpr float MapWidth = 190.f;
	constexpr float DifficultyWidth = 146.f;
	constexpr float BalanceWidth = 138.f;
	constexpr float FactionWidth = 248.f;
	constexpr float CommanderWidth = 304.f;
	constexpr float ColourWidth = 186.f;
	constexpr float ArmyWidth = 196.f;
	constexpr float PersonalityWidth = 148.f;
	constexpr float FocusWidth = 160.f;
	constexpr float TeamWidth = 84.f;
	constexpr float StartWidth = 150.f;
	constexpr float ButtonWidth = 186.f;
	constexpr float WideButtonWidth = 206.f;
	constexpr int32 NameSize = 18;
	constexpr int32 TextSize = 16;
	constexpr int32 SmallSize = 14;
	constexpr int32 MarkSize = 15;
	const FMargin MarkPadding(9.f, 3.f);
	const FVector2D Middle(0.5, 0.5);
	const FLinearColor MarkFill(0.01f, 0.012f, 0.015f, 0.85f);
	const FLinearColor MarkFillHovered(0.08f, 0.09f, 0.1f, 0.95f);
	const FLinearColor CamoMark(0.35f, 0.36f, 0.3f, 1.f);
	const FLinearColor FreeMark(0.12f, 0.12f, 0.12f, 1.f);

	static uint32 ProfileKey(const FRTSLobbyProfile& Profile)
	{
		uint32 Key = HashCombine(GetTypeHash(int32(Profile.Faction)), GetTypeHash(int32(Profile.Commander)));
		Key = HashCombine(Key, GetTypeHash(Profile.Palette));
		for (const FUnitVariantSelection& Entry : Profile.Variants)
		{
			Key = HashCombine(Key, GetTypeHash(int32(Entry.Unit.UnitType)));
			Key = HashCombine(Key, GetTypeHash(Entry.Unit.SubtypeValue));
			Key = HashCombine(Key, GetTypeHash(int32(Entry.Variant)));
		}
		return Key;
	}

	static FText StartName(const USkirmishMapDefinition& Map, const int32 Start)
	{
		return Map.StartPositions.IsValidIndex(Start)
			? FText::Format(LOCTEXT("StartName", "{0} - {1}"), Start + 1, Map.StartPositions[Start].DisplayName)
			: LOCTEXT("RandomStart", "Random");
	}
}

UW_SkirmishLobby* UW_SkirmishLobby::Show(APlayerController* Player, const TArray<USkirmishMapDefinition*>& Maps,
	const FSkirmishMatchSetup& Setup, const bool bCanOpenToLan)
{
	auto* const Widget = IsValid(Player) && not Maps.IsEmpty() ? CreateWidget<UW_SkirmishLobby>(Player, StaticClass()) : nullptr;
	if (not IsValid(Widget))
	{
		return nullptr;
	}
	Widget->M_Maps.Append(Maps);
	Widget->M_Setup = Setup;
	if (Widget->GetMapIndex() == INDEX_NONE)
	{
		Widget->M_Setup = Maps[0]->MakeDefaultSetup();
	}
	Widget->bM_CanOpenToLan = bCanOpenToLan;
	if (const auto* const GameInstance = Cast<URTSGameInstance>(Player->GetGameInstance()))
	{
		const FRTSGameDifficulty Last = GameInstance->GetSelectedGameDifficulty();
		Widget->M_Difficulty = Last.bIsInitialized ? Last.DifficultyLevel : ERTSGameDifficulty::Normal;
		Widget->M_Balance = GameInstance->GetVehicleBalance();
	}
	auto* const Viewport = Player->GetWorld()->GetGameViewport();
	Widget->bM_GameHadInput = IsValid(Viewport) && not Viewport->IgnoreInput();
	Widget->LoadArmy();
	Display(Player, Widget);
	Widget->M_HiddenMenus.Hide(*Widget);
	return Widget;
}

void UW_SkirmishLobby::NativeDestruct()
{
	M_HiddenMenus.Restore();
	Super::NativeDestruct();
}

void UW_SkirmishLobby::NativeTick(const FGeometry& Geometry, const float Delta)
{
	// The profile screen lies over this one and saves every press at once.
	const uint32 Profile = SkirmishLobbyUI::ProfileKey(RTSLobbyProfile::Get());
	if (Profile != M_ShownProfile)
	{
		M_ShownProfile = Profile;
		Rebuild();
	}
	Super::NativeTick(Geometry, Delta);
}

FReply UW_SkirmishLobby::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	// An open list takes Escape first.
	FReply Reply = Super::NativeOnKeyDown(Geometry, KeyEvent);
	if (Reply.IsEventHandled() || KeyEvent.GetKey() != EKeys::Escape || bM_Leaving)
	{
		return Reply;
	}
	Close();
	return FReply::Handled();
}

FText UW_SkirmishLobby::Title() const
{
	return LOCTEXT("Title", "SKIRMISH");
}

FText UW_SkirmishLobby::Subtitle() const
{
	const USkirmishMapDefinition* const Map = GetMap();
	TArray<FSkirmishResolvedPlayer> Players;
	FText Reason;
	if (not Map)
	{
		return FText::GetEmpty();
	}
	return GetCanStart(Players, Reason) && Map->GetUsesSkirmishAI()
		? FText::Format(LOCTEXT("MatchLabel", "{0}  \u00B7  {1}"), FSkirmishMatchSetup::GetMatchLabel(Players), Map->DisplayName)
		: Map->DisplayName;
}

const USkirmishMapDefinition* UW_SkirmishLobby::GetMap() const
{
	const int32 Index = GetMapIndex();
	return M_Maps.IsValidIndex(Index) ? M_Maps[Index].Get() : nullptr;
}

int32 UW_SkirmishLobby::GetMapIndex() const
{
	const USkirmishMapDefinition* const Map = M_Setup.MapDefinition.Get();
	return Map ? M_Maps.IndexOfByPredicate([Map](const TObjectPtr<USkirmishMapDefinition>& Entry)
	{
		return Entry.Get() == Map;
	}) : INDEX_NONE;
}

bool UW_SkirmishLobby::GetUsesRails() const
{
	const int32 Human = M_Setup.GetHumanSlotIndex();
	return M_Setup.Slots.IsValidIndex(Human) && M_Setup.Slots[Human].bHumanUsesShieldRails;
}

bool UW_SkirmishLobby::GetCanStart(TArray<FSkirmishResolvedPlayer>& OutPlayers, FText& OutReason) const
{
	const USkirmishMapDefinition* const Map = GetMap();
	return Map && M_Setup.Resolve(Map->StartPositions.Num(), OutPlayers, OutReason);
}

// ------------------------------------------------------------------------------------------------ Content

void UW_SkirmishLobby::Populate(URTSLobbyService& Service)
{
	using namespace SkirmishLobbyUI;
	M_ShownProfile = ProfileKey(RTSLobbyProfile::Get());
	auto* const Body = WidgetTree->ConstructWidget<UHorizontalBox>();
	Body->AddChildToHorizontalBox(MakeMapPanel())->SetPadding(FMargin(0.f, 0.f, PanelGap, 0.f));
	Body->AddChildToHorizontalBox(MakePlayersPanel());
	M_Content->AddChildToVerticalBox(Body);

	TArray<FSkirmishResolvedPlayer> Players;
	FText Reason;
	const bool bCanStart = GetCanStart(Players, Reason) && not bM_Leaving;
	constexpr bool bConfirm = true;
	TArray<UWidget*> Right;
	if (bM_CanOpenToLan)
	{
		Right.Add(MakeLanButton());
	}
	Right.Add(MakeButton(LOCTEXT("Start", "START"), EButton::Start, bCanStart, bConfirm, WideButtonWidth));
	const FText Status = Reason.IsEmpty() ? M_Notice : Reason;
	AddFooter(Status, not Status.IsEmpty(),
		{MakeButton(LOCTEXT("Back", "BACK"), EButton::Back, not bM_Leaving, not bConfirm, ButtonWidth),
			MakeButton(LOCTEXT("Profile", "EDIT PROFILE"), EButton::OpenProfile, not bM_Leaving, not bConfirm, WideButtonWidth)},
		Right);
}

UWidget* UW_SkirmishLobby::MakeLanButton()
{
	using namespace SkirmishLobbyUI;
	const USkirmishMapDefinition* const Map = GetMap();
	FRTSCoopShared Shared;
	FText Tip;
	const bool bCanOpen = not bM_Leaving && Map && SkirmishLanSetup::TryMake(M_Setup, *Map, M_Difficulty, Shared, Tip);
	if (bCanOpen && Shared.IsSkirmish())
	{
		Tip = LOCTEXT("LanTip", "The other player gets a free start on your team, or on a full map the place of the last AI "
			"player. You can change that in the lobby. AI players then use the normal build focus.");
	}
	constexpr bool bConfirm = false;
	auto* const Button = MakeButton(LOCTEXT("OpenToLan", "OPEN TO LAN"), EButton::OpenToLan, bCanOpen, bConfirm, WideButtonWidth);
	Button->SetToolTipText(Tip);
	return Button;
}

UWidget* UW_SkirmishLobby::MakeMapPanel()
{
	using namespace SkirmishLobbyUI;
	const USkirmishMapDefinition* const Map = GetMap();
	UVerticalBox* Body = nullptr;
	auto* const Panel = MakePanel(LOCTEXT("MapHeading", "MAP"),
		Map ? FText::Format(LOCTEXT("MapPlayers", "{0} PLAYERS"), Map->GetUsesSkirmishAI() ? Map->GetMaxPlayers() : 1) : FText(),
		PanelSize(MapGaps, PanelTurns), Body);
	if (not Map)
	{
		return Panel;
	}
	Body->AddChildToVerticalBox(Parts().MakeMapFrame(*MakeMapPicture(*Map), PictureSize))
		->SetHorizontalAlignment(HAlign_Center);
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	constexpr bool bEditable = true;
	constexpr uint8 NoSeat = 0;
	AddSetting(*Line, LOCTEXT("MapChoice", "MAP"), EButton::SetMap, NoSeat, bEditable, MapWidth);
	AddSetting(*Line, LOCTEXT("Difficulty", "DIFFICULTY"), EButton::SetDifficulty, NoSeat, bEditable, DifficultyWidth);
	AddSetting(*Line, LOCTEXT("Balance", "VEHICLES"), EButton::SetBalance, NoSeat, bEditable, BalanceWidth);
	Body->AddChildToVerticalBox(Line)->SetPadding(FMargin(CardGap, CardGap, 0.f, 0.f));
	auto* const About = MakeText(Map->Description, SmallSize, Muted());
	About->SetAutoWrapText(true);
	Body->AddChildToVerticalBox(About)->SetPadding(FMargin(CardGap, CardGap, CardGap, 0.f));
	return Panel;
}

UWidget* UW_SkirmishLobby::MakeMapPicture(const USkirmishMapDefinition& Map)
{
	using namespace SkirmishLobbyUI;
	auto* const Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	if (UTexture2D* const Texture = Map.PreviewImage.LoadSynchronous())
	{
		M_Picture = RTSSteel::WholeBrush(Texture);
		UCanvasPanelSlot* const PictureSlot = Canvas->AddChildToCanvas(Parts().MakeImage(M_Picture));
		PictureSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
		PictureSlot->SetOffsets(FMargin(0.f));
	}
	for (int32 Start = 0; Map.GetUsesSkirmishAI() && Start < Map.GetMaxPlayers(); ++Start)
	{
		const int32 Holder = SkirmishLobbyRules::FindSlotOnStart(M_Setup, Start);
		FLinearColor Rim = Holder == INDEX_NONE ? FreeMark : SkirmishSetup::GetSlotColor(Holder);
		if (Holder != INDEX_NONE && Holder == M_Setup.GetHumanSlotIndex())
		{
			const uint8 Palette = RTSLobbyProfile::Get().Palette;
			Rim = Palette == 0 ? CamoMark : RTSArmy::PaletteColour(Palette);
		}
		const FSlateBrush Hovered = RTSSteel::RoundedBrush(MarkFillHovered, Rim);
		const FButtonStyle Look = RTSSteel::ButtonLook(RTSSteel::RoundedBrush(MarkFill, Rim), Hovered, Hovered);
		UWidget* const Mark = MakePick(EButton::PressStart, Start, Look,
			*MakeText(FText::AsNumber(Start + 1), MarkSize, Bright(), true), MarkPadding);
		Mark->SetToolTipText(Map.StartPositions[Start].DisplayName);
		const FVector2D Place = Map.WorldToPreviewUV(Map.StartPositions[Start].Location);
		UCanvasPanelSlot* const MarkSlot = Canvas->AddChildToCanvas(Mark);
		MarkSlot->SetAnchors(FAnchors(Place.X, Place.Y));
		MarkSlot->SetAlignment(Middle);
		MarkSlot->SetAutoSize(true);
		MarkSlot->SetPosition(FVector2D::ZeroVector);
	}
	return Canvas;
}

UWidget* UW_SkirmishLobby::MakePlayersPanel()
{
	using namespace SkirmishLobbyUI;
	const USkirmishMapDefinition* const Map = GetMap();
	const bool bUsesAI = Map && Map->GetUsesSkirmishAI();
	UVerticalBox* Body = nullptr;
	auto* const Panel = MakePanel(LOCTEXT("PlayersHeading", "PLAYERS"),
		bUsesAI ? FText::Format(LOCTEXT("PlayerCount", "{0} of {1}"), M_Setup.GetOccupiedSlotCount(), Map->GetMaxPlayers())
			: FText::GetEmpty(),
		PanelSize(PlayersGaps, PanelTurns), Body);
	const int32 Human = M_Setup.GetHumanSlotIndex();
	TArray<UWidget*> Cards;
	if (M_Setup.Slots.IsValidIndex(Human))
	{
		Cards.Add(MakeOwnCard(static_cast<uint8>(Human)));
	}
	for (int32 SlotIndex = 0; bUsesAI && SlotIndex < M_Setup.Slots.Num(); ++SlotIndex)
	{
		if (SlotIndex != Human)
		{
			Cards.Add(MakeAICard(static_cast<uint8>(SlotIndex)));
		}
	}
	for (UWidget* const Card : Cards)
	{
		Body->AddChildToVerticalBox(Card)->SetPadding(FMargin(0.f, 0.f, 0.f, LineGap));
	}
	return Panel;
}

void UW_SkirmishLobby::AddSideSettings(UHorizontalBox& Line, const uint8 SlotIndex, const bool bCaptions)
{
	using namespace SkirmishLobbyUI;
	const USkirmishMapDefinition* const Map = GetMap();
	constexpr bool bEditable = true;
	if (Map && Map->GetSupportsTeams())
	{
		AddSetting(Line, bCaptions ? LOCTEXT("Team", "TEAM") : FText(), EButton::SetTeam, SlotIndex, bEditable, TeamWidth);
	}
	AddSetting(Line, bCaptions ? LOCTEXT("StartCaption", "START") : FText(), EButton::SetStart, SlotIndex, bEditable, StartWidth);
}

UWidget* UW_SkirmishLobby::MakeOwnCard(const uint8 SlotIndex)
{
	using namespace SkirmishLobbyUI;
	const FRTSLobbyProfile& Profile = RTSLobbyProfile::Get();
	const USkirmishMapDefinition* const Map = GetMap();
	UVerticalBox* Lines = nullptr;
	constexpr bool bOwn = true;
	constexpr bool bEditable = true;
	auto* const Card = MakeCard(bOwn, RTSArmy::PaletteColour(Profile.Palette), Lines);
	auto* const Heading = WidgetTree->ConstructWidget<UHorizontalBox>();
	const FString Saved = RTSPlayerName::Saved();
	auto* const NameSlot = Heading->AddChildToHorizontalBox(
		MakeText(Saved.IsEmpty() ? LOCTEXT("You", "You") : FText::FromString(Saved), NameSize, Bright(), true));
	NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	NameSlot->SetVerticalAlignment(VAlign_Center);
	if (Map && Map->GetUsesSkirmishAI())
	{
		constexpr bool bCaptions = false;
		AddSideSettings(*Heading, SlotIndex, bCaptions);
	}
	Lines->AddChildToVerticalBox(Heading);

	auto* const Army = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddSetting(*Army, LOCTEXT("Faction", "FACTION"), EButton::SetFaction, SlotIndex, bEditable, FactionWidth);
	if (not GetUsesRails())
	{
		AddSetting(*Army, LOCTEXT("Commander", "COMMANDER"), EButton::SetCommander, SlotIndex, bEditable, CommanderWidth);
	}
	AddSetting(*Army, LOCTEXT("TeamColour", "TEAM COLOUR"), EButton::SetColour, SlotIndex, bEditable, ColourWidth);
	Lines->AddChildToVerticalBox(Army)->SetPadding(FMargin(0.f, LineGap, 0.f, 0.f));
	if (not GetUsesRails())
	{
		Lines->AddChildToVerticalBox(MakeChangedUnits(RTSLobbyProfile::Variants(Profile, Profile.Faction), SlotIndex))
			->SetPadding(FMargin(0.f, LineGap, 0.f, 0.f));
	}
	return Card;
}

UWidget* UW_SkirmishLobby::MakeAICard(const uint8 SlotIndex)
{
	using namespace SkirmishLobbyUI;
	const bool bPlays = M_Setup.Slots[SlotIndex].GetIsOccupied();
	const TOptional<FLinearColor> Stripe = bPlays
		? TOptional<FLinearColor>(SkirmishSetup::GetSlotColor(SlotIndex)) : TOptional<FLinearColor>();
	UVerticalBox* Lines = nullptr;
	constexpr bool bOwn = false;
	constexpr bool bEditable = true;
	auto* const Card = MakeCard(bOwn, Stripe, Lines);
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Lines->AddChildToVerticalBox(Line);
	AddSetting(*Line, bPlays ? LOCTEXT("AIArmy", "AI PLAYER") : FText(), EButton::SetAI, SlotIndex, bEditable, ArmyWidth);
	if (bPlays)
	{
		AddSetting(*Line, LOCTEXT("Personality", "PERSONALITY"), EButton::SetAIPersonality, SlotIndex, bEditable, PersonalityWidth);
		AddSetting(*Line, LOCTEXT("Focus", "BUILD FOCUS"), EButton::SetFocus, SlotIndex, bEditable, FocusWidth);
		constexpr bool bCaptions = true;
		AddSideSettings(*Line, SlotIndex, bCaptions);
	}
	return Card;
}

// ------------------------------------------------------------------------------------------------ Choices

TArray<FRTSCoopOption> UW_SkirmishLobby::Options(const ERTSCoopButton Kind, const uint8 SlotIndex) const
{
	using namespace SkirmishLobbyUI;
	TArray<FRTSCoopOption> Result;
	switch (Kind)
	{
	case EButton::SetFaction:
		Result = ArmyOptions(Kind);
		Result.Add({ShieldRailsArmy, SkirmishSetup::GetAIFactionName(ESkirmishAIFaction::SovietShieldRails)});
		return Result;
	case EButton::SetColour:
		for (const FFactionTeamColorOption& Colour : FactionTeamColorPickerLayout::GetTeamColorOptions())
		{
			Result.Add({Result.Num(), Colour.Name, FText(), Colour.Color});
		}
		return Result;
	case EButton::SetCommander:
		return ArmyOptions(Kind);
	default:
		AddMatchOptions(Kind, SlotIndex, Result);
		return Result;
	}
}

void UW_SkirmishLobby::AddMatchOptions(const ERTSCoopButton Kind, const uint8 SlotIndex, TArray<FRTSCoopOption>& OutOptions) const
{
	using namespace SkirmishLobbyUI;
	const USkirmishMapDefinition* const Map = GetMap();
	const int32 MaxPlayers = Map ? Map->GetMaxPlayers() : 0;
	switch (Kind)
	{
	case EButton::SetMap:
		for (const USkirmishMapDefinition* const Entry : M_Maps)
		{
			OutOptions.Add({OutOptions.Num(), Entry->DisplayName, Entry->Description});
		}
		break;
	case EButton::SetDifficulty:
		for (int32 Value = 0; Value <= int32(ERTSGameDifficulty::Ironman); ++Value)
		{
			OutOptions.Add({Value, RTSArmy::DifficultyName(ERTSGameDifficulty(Value))});
		}
		break;
	case EButton::SetBalance:
		OutOptions.Add({int32(ERTSVehicleBalance::Arcade), LOCTEXT("Arcade", "Arcade"), LOCTEXT("ArcadeText",
			"Vehicles have health pools and take multiple shots. Combat is slower, with more time to react.")});
		OutOptions.Add({int32(ERTSVehicleBalance::Realistic), LOCTEXT("Realistic", "Realistic"), LOCTEXT("RealisticText",
			"High velocity shells can overpower armour and destroy vehicles in single shots. Fuel and ammo detonate more often.")});
		break;
	case EButton::SetAI:
		OutOptions.Add({SkirmishLobbyRules::NoAI, LOCTEXT("NoAI", "Closed"), LOCTEXT("NoAIText", "Nobody plays here.")});
		for (int32 Value = 0; Value <= int32(ESkirmishAIFaction::Random); ++Value)
		{
			const auto Army = ESkirmishAIFaction(Value);
			OutOptions.Add({Value, SkirmishSetup::GetAIFactionName(Army), SkirmishSetup::GetAIFactionDescription(Army)});
		}
		break;
	case EButton::SetAIPersonality:
		for (int32 Value = 0; Value <= int32(ESkirmishPersonality::Steamroller); ++Value)
		{
			const auto Personality = ESkirmishPersonality(Value);
			OutOptions.Add({Value, SkirmishSetup::GetPersonalityName(Personality),
				SkirmishSetup::GetPersonalityDescription(Personality)});
		}
		break;
	case EButton::SetFocus:
		for (int32 Value = 0; Value <= int32(ESkirmishBuildFocus::Turtle); ++Value)
		{
			const auto Focus = ESkirmishBuildFocus(Value);
			OutOptions.Add({Value, SkirmishSetup::GetBuildFocusName(Focus), SkirmishSetup::GetBuildFocusDescription(Focus)});
		}
		break;
	case EButton::SetTeam:
		for (int32 Team = 0; Team <= MaxPlayers; ++Team)
		{
			OutOptions.Add({Team, SkirmishSetup::GetTeamName(Team)});
		}
		break;
	case EButton::SetStart:
		for (int32 Start = INDEX_NONE; Start < MaxPlayers; ++Start)
		{
			OutOptions.Add({Start, StartName(*Map, Start)});
		}
		break;
	default:
		break;
	}
}

int32 UW_SkirmishLobby::Chosen(const ERTSCoopButton Kind, const uint8 SlotIndex) const
{
	using namespace SkirmishLobbyUI;
	const FRTSLobbyProfile& Profile = RTSLobbyProfile::Get();
	if (not M_Setup.Slots.IsValidIndex(SlotIndex))
	{
		return INDEX_NONE;
	}
	const FSkirmishSlotSetup& Entry = M_Setup.Slots[SlotIndex];
	switch (Kind)
	{
	case EButton::SetMap: return GetMapIndex();
	case EButton::SetDifficulty: return int32(M_Difficulty);
	case EButton::SetBalance: return int32(M_Balance);
	case EButton::SetFaction: return GetUsesRails() ? ShieldRailsArmy : int32(Profile.Faction);
	case EButton::SetCommander: return int32(Profile.Commander);
	case EButton::SetColour: return Profile.Palette;
	case EButton::SetAI: return Entry.GetIsOccupied() ? int32(Entry.AIFaction) : SkirmishLobbyRules::NoAI;
	case EButton::SetAIPersonality: return int32(Entry.Personality);
	case EButton::SetFocus: return int32(Entry.BuildFocus);
	case EButton::SetTeam: return Entry.Team;
	case EButton::SetStart: return Entry.StartPosition;
	default: return INDEX_NONE;
	}
}

bool UW_SkirmishLobby::TryChangeSetup(const ERTSCoopButton Kind, const int32 Value, const uint8 SlotIndex)
{
	using namespace SkirmishLobbyUI;
	const USkirmishMapDefinition* const Map = GetMap();
	if (not Map || not M_Setup.Slots.IsValidIndex(SlotIndex))
	{
		return false;
	}
	FSkirmishSlotSetup& Entry = M_Setup.Slots[SlotIndex];
	switch (Kind)
	{
	case EButton::SetMap:
		if (M_Maps.IsValidIndex(Value) && Value != GetMapIndex())
		{
			M_Setup = SkirmishLobbyRules::ChangeMap(M_Setup, *M_Maps[Value]);
		}
		return true;
	case EButton::SetDifficulty: M_Difficulty = ERTSGameDifficulty(Value); return true;
	case EButton::SetBalance: M_Balance = ERTSVehicleBalance(Value); return true;
	case EButton::SetAI: SkirmishLobbyRules::SetAI(M_Setup, SlotIndex, Value); return true;
	case EButton::SetAIPersonality: Entry.Personality = ESkirmishPersonality(Value); return true;
	case EButton::SetFocus: Entry.BuildFocus = ESkirmishBuildFocus(Value); return true;
	case EButton::SetTeam: SkirmishLobbyRules::SetTeam(M_Setup, SlotIndex, Value, *Map); return true;
	case EButton::SetStart: SkirmishLobbyRules::SetStart(M_Setup, SlotIndex, Value, *Map); return true;
	default: return false;
	}
}

void UW_SkirmishLobby::Act(const ERTSCoopButton Action, const int32 Value, const uint8 Seat)
{
	using namespace SkirmishLobbyUI;
	if (bM_Leaving)
	{
		return;
	}
	M_Notice = FText::GetEmpty();
	switch (Action)
	{
	case EButton::Back: Close(); return;
	case EButton::OpenProfile: UW_LobbyProfile::Show(GetOwningPlayer(), this); return;
	case EButton::Start: Start(); return;
	case EButton::OpenToLan: OpenToLan(); return;
	case EButton::PressStart: PressStart(Value); break;
	case EButton::SetFaction:
		if (M_Setup.Slots.IsValidIndex(Seat))
		{
			M_Setup.Slots[Seat].bHumanUsesShieldRails = Value == ShieldRailsArmy;
		}
		if (Value != ShieldRailsArmy)
		{
			TryChangeProfile(Action, Value);
		}
		break;
	default:
		if (not TryChangeSetup(Action, Value, Seat))
		{
			TryChangeProfile(Action, Value);
		}
		break;
	}
	Rebuild();
}

void UW_SkirmishLobby::PressStart(const int32 Start)
{
	const USkirmishMapDefinition* const Map = GetMap();
	const int32 Human = M_Setup.GetHumanSlotIndex();
	if (not Map || not M_Setup.Slots.IsValidIndex(Human))
	{
		return;
	}
	const bool bIsOwn = M_Setup.Slots[Human].StartPosition == Start;
	SkirmishLobbyRules::SetStart(M_Setup, Human, bIsOwn ? INDEX_NONE : Start, *Map);
}

void UW_SkirmishLobby::Start()
{
	// The level opens on a later frame; until then the lobby stays on screen without taking another press.
	bM_Leaving = USkirmishLauncher::LaunchSkirmish(this, M_Setup, M_Difficulty, M_Balance);
	Rebuild();
}

void UW_SkirmishLobby::OpenToLan()
{
	const USkirmishMapDefinition* const Map = GetMap();
	URTSLobbyService* const Service = Lobby();
	FRTSCoopShared Shared;
	if (Map && Service && SkirmishLanSetup::TryMake(M_Setup, *Map, M_Difficulty, Shared, M_Notice))
	{
		// The new lobby takes the vehicle balance from there, and this one opens with the same choices again.
		USkirmishLauncher::RememberSetup(this, M_Setup, M_Difficulty, M_Balance);
		FString Reason;
		bM_Leaving = Service->HostSkirmish(Shared, Reason);
		M_Notice = bM_Leaving ? FText::GetEmpty() : RTSCoopLobbyUI::Explain(Reason);
	}
	Rebuild();
}

void UW_SkirmishLobby::ShowNotice(const FText& Notice)
{
	M_Notice = Notice;
	Rebuild();
}

void UW_SkirmishLobby::Close()
{
	if (APlayerController* const Player = GetOwningPlayer(); bM_GameHadInput && IsValid(Player))
	{
		constexpr bool bHideCursorDuringCapture = false;
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(bHideCursorDuringCapture);
		Player->SetInputMode(InputMode);
	}
	RemoveFromParent();
}

#undef LOCTEXT_NAMESPACE
