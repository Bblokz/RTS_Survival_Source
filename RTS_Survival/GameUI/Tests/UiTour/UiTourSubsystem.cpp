// Copyright (C) Bas Blokzijl - All rights reserved.

#include "UiTourSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "Blueprint/UserWidget.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/RichTextBlock.h"
#include "Engine/DataTable.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Layout/Children.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Styling/WidgetStyle.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "RTS_Survival/Game/UserSettings/RTSGameUserSettings.h"
#include "Widgets/SWindow.h"
#include "RTS_Survival/CardSystem/CardUI/CardMenu/W_CardMenu.h"
#include "RTS_Survival/CardSystem/DeckBuilder/W_DeckBuilderMenu.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/FactionSystem/FactionSelection/CommanderSelection/W_CommanderSelectionMenu.h"
#include "RTS_Survival/FactionSystem/FactionSelection/FactionPlayerController.h"
#include "RTS_Survival/FactionSystem/FactionSelection/UnitVariantSelection/W_UnitVariantSelectionMenu.h"
#include "RTS_Survival/FactionSystem/FactionSelection/W_FactionPopup.h"
#include "RTS_Survival/FactionSystem/FactionSelection/W_FactionSelectionMenu.h"
#include "RTS_Survival/Game/Difficulty/GameDifficultySettings/RTSGameDifficultySettings.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Lobby/UI/W_CoopLobby.h"
#include "RTS_Survival/Game/Net/Lobby/UI/W_CoopScreen.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GameUI/Archive/W_Archive/W_Archive.h"
#include "RTS_Survival/GameUI/EscapeMenu/EscapeMenuSettings/W_EscapeMenuSettings.h"
#include "RTS_Survival/GameUI/EscapeMenu/KeyBindings/W_EscapeMenuKeyBindings.h"
#include "RTS_Survival/GameUI/EscapeMenu/W_EscapeMenu.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/GameUI/LobbyProfile/W_LobbyProfile.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/MiniMap/FullMapView/W_FullMapView.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuWidget/W_TrainingMenu.h"
#include "RTS_Survival/GlobalAbilitySystem/RTSCommanders/RTSCommander.h"
#include "RTS_Survival/Missions/MissionDebrief/W_MissionEnd.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Skirmish/UI/W_SkirmishSetupMenu.h"
#include "RTS_Survival/TechTree/TechTreeBaseWidget/TechTree.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/AsyncWorldGeneration/W_AsyncWorldGeneration.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/CampaignHUD/W_WorldCampaignHUD.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/TechWheel/W_WorldTechWheel.h"
#include "RTS_Survival/WorldCampaign/WorldMapUI/W_WorldMenu.h"

namespace RTSUiTourPrivate
{
	constexpr double Timeout = 60.0;
	constexpr double Settle = 3.0;
	constexpr float PollInterval = 0.25f;
	constexpr ERTSFaction Faction = ERTSFaction::GerBreakthroughDoctrine;
	const TCHAR* const StartMap = TEXT("/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame");
	const TCHAR* const FactionMap = TEXT("/Game/RTS_Survival/FactionSelection/RTS_FactionSelection");
	const TCHAR* const CampaignMap = TEXT("/Game/RTS_Survival/Maps/Campaign/RTS_WorldCampaign");
	const TCHAR* const MissionMap = TEXT("/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin");

	enum class EUiTourScreen : uint8
	{
		Main, Browser, Lobby, Profile, Skirmish, Factions, Commander, Variants,
		Campaign, Deck, Tech, Headquarters, Training, Map, Escape,
		Settings, SettingsGraphics, SettingsAudio, SettingsControls, KeyBindings, Archive, Victory, Count
	};

	const TCHAR* const TourNames[] =
	{
		TEXT("main_menu"), TEXT("coop_browser"), TEXT("coop_lobby"), TEXT("roster"),
		TEXT("skirmish"), TEXT("faction"), TEXT("commander"), TEXT("variants"),
		TEXT("campaign_hud"), TEXT("deck_builder"), TEXT("tech_tree"), TEXT("hq"), TEXT("training"),
		TEXT("full_map"), TEXT("escape"), TEXT("settings_gameplay"), TEXT("settings_graphics"), TEXT("settings_audio"),
		TEXT("settings_controls"), TEXT("key_bindings"), TEXT("archive"), TEXT("victory")
	};
	static_assert(UE_ARRAY_COUNT(TourNames) == static_cast<int32>(EUiTourScreen::Count));

	bool OutputDirectory(FString& Directory)
	{
		if (not FParse::Value(FCommandLine::Get(), TEXT("-RTSUiTour="), Directory) || Directory.IsEmpty())
		{
			return false;
		}
		FPaths::NormalizeDirectoryName(Directory);
		return not FPaths::IsRelative(Directory);
	}

	// Follow the attached Slate hierarchy, including nested user widgets and only the active switcher child.
	void Collect(SWidget& Widget, TSet<const SWidget*>& Visible)
	{
		if (not Widget.GetVisibility().IsVisible() || Widget.GetRenderOpacity() <= 0 || Visible.Contains(&Widget))
		{
			return;
		}
		Visible.Add(&Widget);
		FChildren* Children = Widget.GetChildren();
		if (not Children)
		{
			return;
		}
		for (int32 Index = 0; Index < Children->Num(); ++Index)
		{
			Collect(Children->GetChildAt(Index).Get(), Visible);
		}
	}

	// A snapshot lives only for the current ticker callback. Never keep a widget across a click or travel.
	struct FUiTourFrame
	{
		TArray<UWidget*> Elements;
		int32 Widgets = 0;

		explicit FUiTourFrame(SWindow& Window)
		{
			TSet<const SWidget*> Visible;
			Collect(Window, Visible);
			for (TObjectIterator<UWidget> It; It; ++It)
			{
				if (IsValid(*It) && Visible.Contains(It->GetCachedWidget().Get()))
				{
					Elements.Add(*It);
					Widgets += It->IsA<UUserWidget>() ? 1 : 0;
				}
			}
		}

		template <typename T>
		T* Find() const
		{
			for (UWidget* Element : Elements)
			{
				if (T* Match = Cast<T>(Element))
				{
					return Match;
				}
			}
			return nullptr;
		}

		bool HasStartMenu() const
		{
			for (const UWidget* Element : Elements)
			{
				if (Element->IsA<UUserWidget>() && Element->GetClass()->GetName() == TEXT("StartGameUI_C"))
				{
					return true;
				}
			}
			return false;
		}
	};

	struct FUiTourAudit
	{
		const TCHAR* Step;
		int32 Brushes = 0;
		int32 Missing = 0;

		void Check(const UWidget& Element, const FSlateBrush& Brush, const FString& State)
		{
			if (Brush.GetDrawType() == ESlateBrushDrawType::NoDrawType || Brush.GetTint(FWidgetStyle()).A <= 0)
			{
				return;
			}
			const UObject* Resource = Brush.GetResourceObject();
			// A Slate filename or a solid colour needs no UObject. Cooked package references do.
			if (not Resource && not Brush.HasUObject())
			{
				const FString Name = Brush.GetResourceName().ToString();
				if (not Name.StartsWith(TEXT("/Game/")) && not Name.StartsWith(TEXT("/Engine/Engine")))
				{
					return;
				}
			}
			++Brushes;
			const FString Path = IsValid(Resource) ? Resource->GetOutermost()->GetName() : FString();
			if (not Path.IsEmpty() && Path != TEXT("/Engine/EngineResources/DefaultTexture")
				&& Path != TEXT("/Engine/EngineResources/WhiteSquareTexture")
				&& Path != TEXT("/Engine/EngineMaterials/DefaultMaterial")
				&& Path != TEXT("/Engine/EngineMaterials/WorldGridMaterial"))
			{
				return;
			}
			++Missing;
			const UUserWidget* Owner = Element.GetTypedOuter<UUserWidget>();
			UE_LOG(LogTemp, Display, TEXT("RTS_UI_TOUR MISSING step=%s widget=%s element=%s reason=%s:%s"),
				Step, Owner ? *Owner->GetClass()->GetName() : TEXT("Unknown"), *Element.GetName(),
				*State, Path.IsEmpty() ? TEXT("missing_resource") : *Path);
		}

		void RichText(const URichTextBlock& Block)
		{
			const UDataTable* Styles = Block.GetTextStyleSet();
			if (not IsValid(Styles) || Styles->GetRowStruct() != FRichTextStyleRow::StaticStruct())
			{
				return;
			}
			for (const auto& Row : Styles->GetRowMap())
			{
				const FTextBlockStyle& Style = reinterpret_cast<const FRichTextStyleRow*>(Row.Value)->TextStyle;
				const FString Prefix = Row.Key.ToString();
				Check(Block, Style.HighlightShape, Prefix + TEXT(".Highlight"));
				Check(Block, Style.StrikeBrush, Prefix + TEXT(".Strike"));
				Check(Block, Style.UnderlineBrush, Prefix + TEXT(".Underline"));
			}
		}

		void Inspect(const UWidget& Element)
		{
			if (const auto* Image = Cast<UImage>(&Element); Image && Image->GetColorAndOpacity().A > 0)
			{
				Check(Element, Image->GetBrush(), TEXT("Image"));
			}
			else if (const auto* Button = Cast<UButton>(&Element); Button && Button->GetBackgroundColor().A > 0)
			{
				const FButtonStyle& Style = Button->GetStyle();
				Check(Element, Style.Normal, TEXT("Normal"));
				Check(Element, Style.Hovered, TEXT("Hovered"));
				Check(Element, Style.Pressed, TEXT("Pressed"));
				Check(Element, Style.Disabled, TEXT("Disabled"));
			}
			else if (const auto* Border = Cast<UBorder>(&Element); Border && Border->GetBrushColor().A > 0)
			{
				Check(Element, Border->Background, TEXT("Background"));
			}
			else if (const auto* Bar = Cast<UProgressBar>(&Element))
			{
				const FProgressBarStyle& Style = Bar->GetWidgetStyle();
				Check(Element, Style.BackgroundImage, TEXT("Background"));
				if (Bar->GetFillColorAndOpacity().A > 0)
				{
					Check(Element, Style.FillImage, TEXT("Fill"));
				}
				Check(Element, Style.MarqueeImage, TEXT("Marquee"));
			}
			else if (const auto* Block = Cast<URichTextBlock>(&Element))
			{
				RichText(*Block);
			}
		}
	};

	bool SaveWindow(const TSharedRef<SWindow>& Window, const FString& File)
	{
		TArray<FColor> Pixels;
		FIntVector Size = FIntVector::ZeroValue;
		if (not FSlateApplication::Get().TakeScreenshot(Window, Pixels, Size))
		{
			return false;
		}
		for (FColor& Pixel : Pixels)
		{
			Pixel.A = MAX_uint8;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
		return not Png.IsEmpty() && FFileHelper::SaveArrayToFile(Png, *File);
	}

	void PrepareGame(URTSGameInstance& Game, const EUiTourScreen Screen)
	{
		Game.ResetPreGameLaunchRequest();
		Game.ResetWorldMissionContext();
		Game.SetPlayerFaction(Faction);
		Game.SetPlayerCommander(ERTSCommander::LuftwaffeLiaison);
		FRTSGameDifficulty Difficulty;
		Difficulty.bIsInitialized = true;
		Difficulty.DifficultyLevel = ERTSGameDifficulty::Normal;
		Difficulty.DifficultyPercentage = GetDefault<URTSGameDifficultySettings>()->DifficultyPercentageByLevel
			.FindRef(Difficulty.DifficultyLevel);
		Game.SetSelectedGameDifficulty(Difficulty);
		if (Screen == EUiTourScreen::Campaign)
		{
			constexpr int32 Seed = 1337;
			FCampaignGenerationSettings Settings;
			Settings.bNeedsToGenerateCampaign = true;
			Settings.bAreSettingsLoaded = true;
			Settings.GenerationSeed = Seed;
			Game.SetCampaignGenerationSettings(Settings);
		}
	}

	bool Menu(const EUiTourScreen Screen, URTSGameInstance& Game, const FUiTourFrame& Frame, bool& bIssued)
	{
		URTSLobbyService* Service = Game.GetSubsystem<URTSLobbyService>();
		UW_CoopBrowser* Browser = Frame.Find<UW_CoopBrowser>();
		UW_CoopLobby* Lobby = Frame.Find<UW_CoopLobby>();
		if (Screen == EUiTourScreen::Main)
		{
			return Frame.HasStartMenu();
		}
		if (Screen == EUiTourScreen::Browser && not bIssued && Frame.HasStartMenu() && IsValid(Service))
		{
			URTSCoopLauncher::OpenCoop(Game.GetWorld()->GetFirstPlayerController());
			bIssued = true;
		}
		if (Screen == EUiTourScreen::Lobby && not bIssued && Browser && IsValid(Service))
		{
			Browser->Press(ERTSCoopButton::Host, 0, 0);
			bIssued = true;
		}
		if (Screen == EUiTourScreen::Profile && not bIssued && Lobby)
		{
			Lobby->Press(ERTSCoopButton::OpenProfile, 0, 0);
			bIssued = true;
		}
		// After a lobby the service opens the browser one tick after the start menu, so it can also cover a skirmish menu
		// that this step has opened already. Back restores the menus below it.
		if (Screen == EUiTourScreen::Skirmish && Browser)
		{
			Browser->Press(ERTSCoopButton::Back, 0, 0);
			return false;
		}
		if (Screen == EUiTourScreen::Skirmish && not bIssued && Frame.HasStartMenu())
		{
			USkirmishLauncher::OpenSkirmishSetup(&Game);
			bIssued = true;
		}
		return (Screen == EUiTourScreen::Browser && Browser) || (Screen == EUiTourScreen::Lobby && Lobby)
			|| (Screen == EUiTourScreen::Profile && Frame.Find<UW_LobbyProfile>())
			|| (Screen == EUiTourScreen::Skirmish && Frame.Find<UW_SkirmishSetupMenu>());
	}

	bool Selection(const EUiTourScreen Screen, URTSGameInstance& Game, const FUiTourFrame& Frame, bool& bIssued)
	{
		auto* Player = Cast<AFactionPlayerController>(Game.GetWorld()->GetFirstPlayerController());
		if (not IsValid(Player))
		{
			return false;
		}
		if (auto* Popup = Frame.Find<UW_FactionPopup>())
		{
			Popup->OnPopupAccepted.Broadcast();
			return false;
		}
		auto* MenuWidget = Frame.Find<UW_FactionSelectionMenu>();
		auto* Commander = Frame.Find<UW_CommanderSelectionMenu>();
		if (Screen == EUiTourScreen::Factions && MenuWidget && not bIssued)
		{
			MenuWidget->ShowFaction(Faction);
			bIssued = true;
		}
		if (Screen == EUiTourScreen::Commander && MenuWidget && not bIssued)
		{
			// Return via Back to preview variants without confirming and writing a player loadout.
			Game.SetAllowUnitVariantSelection(false);
			Player->HandleLaunchCampaignRequested(Faction);
			bIssued = true;
		}
		if (Screen == EUiTourScreen::Variants && Commander && not bIssued)
		{
			Game.SetAllowUnitVariantSelection(true);
			Player->HandleCommanderSelectionBack();
			bIssued = true;
		}
		return (Screen == EUiTourScreen::Factions && MenuWidget) || (Screen == EUiTourScreen::Commander && Commander)
			|| (Screen == EUiTourScreen::Variants && Frame.Find<UW_UnitVariantSelectionMenu>());
	}

	bool Campaign(const EUiTourScreen Screen, const FUiTourFrame& Frame, bool& bIssued)
	{
		auto* WorldMenu = Frame.Find<UW_WorldMenu>();
		if (not WorldMenu || Frame.Find<UW_AsyncWorldGeneration>())
		{
			return false;
		}
		if (Screen == EUiTourScreen::Campaign)
		{
			return Frame.Find<UW_WorldCampaignHUD>() != nullptr;
		}
		if (not bIssued)
		{
			WorldMenu->UpdateMenuForNewFocus(Screen == EUiTourScreen::Deck
				? EWorldUIFocusState::CardMenu : EWorldUIFocusState::TechTree);
			bIssued = true;
			return false;
		}
		return Screen == EUiTourScreen::Deck ? Frame.Find<UW_DeckBuilderMenu>() || Frame.Find<UW_CardMenu>()
			: Frame.Find<UW_WorldTechWheel>() || Frame.Find<UTechTree>();
	}

	bool Headquarters(ACPPController& Player, const FUiTourFrame& Frame)
	{
		if (auto* Picker = Frame.Find<UW_GameDifficultyPicker>())
		{
			auto* Normal = Cast<UButton>(Picker->GetWidgetFromName(TEXT("M_NormalDifficultyButton")));
			if (IsValid(Normal) && Normal->GetIsEnabled())
			{
				Normal->OnClicked.Broadcast();
			}
			return false;
		}
		auto* Start = Player.FindComponentByClass<UPlayerStartGameControl>();
		if (IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
		{
			Start->PlayerStartedGame();
			return false;
		}
		ANomadicVehicle* HeadquartersUnit = Player.GetPlayerHq();
		if (not IsValid(HeadquartersUnit) || not Frame.Find<UMainGameUI>())
		{
			return false;
		}
		if (Player.GetPrimarySelectedUnit() == HeadquartersUnit)
		{
			return true;
		}
		Player.SelectSingleUnitFromUI(HeadquartersUnit);
		return false;
	}

	bool ShowVictory(ACPPController& Player, UMainGameUI& Hud, const FUiTourFrame& Frame)
	{
		if (Frame.Find<UW_Archive>())
		{
			Hud.OnCloseArchive();
			return false;
		}
		auto* Manager = FRTS_Statics::GetGameMissionManager(&Player);
		if (not IsValid(Manager))
		{
			return false;
		}
		Manager->TriggerVictory(true);
		return true;
	}

	bool ShowTraining(UMainGameUI& Hud, const FUiTourFrame& Frame)
	{
		if (not Frame.Find<UW_TrainingMenu>() || not IsValid(Hud.GetTrainingMenuManager()))
		{
			return false;
		}
		constexpr int32 FirstTab = 0;
		Hud.GetTrainingMenuManager()->OnSubSectionTabClicked(FirstTab);
		return true;
	}

	bool ShowSettingsTab(const FUiTourFrame& Frame, const TCHAR* ButtonName)
	{
		auto* Menu = Frame.Find<UW_EscapeMenuSettings>();
		auto* Tab = Menu ? Cast<UButton>(Menu->GetWidgetFromName(ButtonName)) : nullptr;
		if (not IsValid(Tab))
		{
			return false;
		}
		Tab->OnClicked.Broadcast();
		return true;
	}

	bool OpenMissionScreen(const EUiTourScreen Screen, ACPPController& Player, UMainGameUI& Hud, const FUiTourFrame& Frame)
	{
		switch (Screen)
		{
		case EUiTourScreen::Training:
			return ShowTraining(Hud, Frame);
		case EUiTourScreen::Map:
			Hud.OpenFullMapView();
			break;
		case EUiTourScreen::Escape:
			Hud.CloseFullMapView();
			Player.OpenEscapeMenu();
			break;
		case EUiTourScreen::Settings:
			Hud.OnEscapeMenuOpenSettings();
			break;
		case EUiTourScreen::SettingsGraphics:
			return ShowSettingsTab(Frame, TEXT("M_GraphicsSettings"));
		case EUiTourScreen::SettingsAudio:
			return ShowSettingsTab(Frame, TEXT("M_AudioSettings"));
		case EUiTourScreen::SettingsControls:
			return ShowSettingsTab(Frame, TEXT("M_ControlSettings"));
		case EUiTourScreen::KeyBindings:
			Player.CloseEscapeMenuSettings();
			Hud.OnEscapeMenuOpenKeyBindings();
			break;
		case EUiTourScreen::Archive:
			Player.CloseEscapeMenuKeyBindings();
			Hud.OnEscapeMenuOpenArchive();
			break;
		case EUiTourScreen::Victory:
			return ShowVictory(Player, Hud, Frame);
		default:
			return false;
		}
		return true;
	}

	bool Mission(const EUiTourScreen Screen, UWorld& World, const FUiTourFrame& Frame, bool& bIssued)
	{
		auto* Player = Cast<ACPPController>(World.GetFirstPlayerController());
		if (not IsValid(Player) || not IsValid(Player->GetMainMenuUI()))
		{
			return false;
		}
		if (Screen == EUiTourScreen::Headquarters)
		{
			return Headquarters(*Player, Frame);
		}
		if (not bIssued)
		{
			bIssued = OpenMissionScreen(Screen, *Player, *Player->GetMainMenuUI(), Frame);
			return false;
		}
		switch (Screen)
		{
		case EUiTourScreen::Training:
			return Frame.Find<UW_TrainingMenu>() != nullptr;
		case EUiTourScreen::Map:
			return Frame.Find<UW_FullMapView>() != nullptr;
		case EUiTourScreen::Escape:
			return Frame.Find<UW_EscapeMenu>() != nullptr;
		case EUiTourScreen::Settings:
		case EUiTourScreen::SettingsGraphics:
		case EUiTourScreen::SettingsAudio:
		case EUiTourScreen::SettingsControls:
			return Frame.Find<UW_EscapeMenuSettings>() != nullptr;
		case EUiTourScreen::KeyBindings:
			return Frame.Find<UW_EscapeMenuKeyBindings>() != nullptr;
		case EUiTourScreen::Archive:
			return Frame.Find<UW_Archive>() != nullptr;
		case EUiTourScreen::Victory:
			return Frame.Find<UW_MissionEnd>() != nullptr;
		default:
			return false;
		}
	}

	bool Ready(const EUiTourScreen Screen, URTSGameInstance& Game, const FUiTourFrame& Frame, bool& bIssued)
	{
		UWorld& World = *Game.GetWorld();
		const FString Map = World.GetOutermost()->GetName();
		if (Screen <= EUiTourScreen::Skirmish)
		{
			return (Map == StartMap || Screen == EUiTourScreen::Lobby || Screen == EUiTourScreen::Profile)
				&& Menu(Screen, Game, Frame, bIssued);
		}
		if (Screen <= EUiTourScreen::Variants)
		{
			return Map == FactionMap && Selection(Screen, Game, Frame, bIssued);
		}
		if (Screen <= EUiTourScreen::Tech)
		{
			return Map == CampaignMap && Campaign(Screen, Frame, bIssued);
		}
		return Map == MissionMap && Mission(Screen, World, Frame, bIssued);
	}
}

bool UUiTourSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	FString Directory;
	return Outer->IsA<URTSGameInstance>() && RTSUiTourPrivate::OutputDirectory(Directory);
}

void UUiTourSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	RTSUiTourPrivate::OutputDirectory(M_Output);
	IFileManager::Get().MakeDirectory(*M_Output, true);
	RTSFunctionLibrary::PushModalDialogSuppression();
	M_Step.Started = FPlatformTime::Seconds();
	M_Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UUiTourSubsystem::Poll),
		RTSUiTourPrivate::PollInterval);
}

void UUiTourSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(M_Ticker);
	RTSFunctionLibrary::PopModalDialogSuppression();
	Super::Deinitialize();
}

void UUiTourSubsystem::Advance()
{
	using namespace RTSUiTourPrivate;
	URTSGameInstance& Game = *CastChecked<URTSGameInstance>(GetGameInstance());
	const EUiTourScreen Previous = static_cast<EUiTourScreen>(M_Step.Index);
	M_Step = FProgress{M_Step.Index + 1, FPlatformTime::Seconds()};
	const EUiTourScreen Next = static_cast<EUiTourScreen>(M_Step.Index);
	// Use a transient first-run name so the mandatory dialog does not cover the browser.
	auto* Settings = URTSGameUserSettings::GetMutable();
	if (Next == EUiTourScreen::Browser && IsValid(Settings) && Settings->GetPlayerName().IsEmpty())
	{
		Settings->SetPlayerName(TEXT("UI Tour"));
		bM_TemporaryName = true;
	}
	if (Previous == EUiTourScreen::Skirmish && bM_TemporaryName && IsValid(Settings))
	{
		Settings->SetPlayerName(FString());
	}
	if (Previous == EUiTourScreen::Profile)
	{
		if (auto* Service = Game.GetSubsystem<URTSLobbyService>(); Service && Service->State() == ERTSLobbyState::Lobby)
		{
			Service->Leave(TEXT("Left lobby"));
		}
	}
	if (Next == EUiTourScreen::Factions || Next == EUiTourScreen::Campaign || Next == EUiTourScreen::Headquarters)
	{
		PrepareGame(Game, Next);
		const TCHAR* Destination = Next == EUiTourScreen::Factions ? FactionMap
			: Next == EUiTourScreen::Campaign ? CampaignMap : MissionMap;
		UGameplayStatics::OpenLevel(&Game, FName(Destination), true);
	}
}

void UUiTourSubsystem::Fail(const TCHAR* Reason)
{
	++M_Failures;
	UE_LOG(LogTemp, Display, TEXT("RTS_UI_TOUR FAIL step=%s reason=%s"), RTSUiTourPrivate::TourNames[M_Step.Index], Reason);
	Advance();
}

bool UUiTourSubsystem::Poll(float DeltaSeconds)
{
	using namespace RTSUiTourPrivate;
	const EUiTourScreen Screen = static_cast<EUiTourScreen>(M_Step.Index);
	if (Screen == EUiTourScreen::Count)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_UI_TOUR RESULT %s shots=%d missing=%d"),
			M_Failures || M_Missing ? TEXT("FAIL") : TEXT("PASS"), M_Shots, M_Missing);
		FPlatformMisc::RequestExit(false, TEXT("RTSUiTour"));
		return false;
	}
	const TCHAR* Step = TourNames[M_Step.Index];
	const double Now = FPlatformTime::Seconds();
	if (Now - M_Step.Started >= Timeout)
	{
		Fail(TEXT("timeout"));
		return true;
	}
	URTSGameInstance& Game = *CastChecked<URTSGameInstance>(GetGameInstance());
	UWorld* World = Game.GetWorld();
	UGameViewportClient* Viewport = Game.GetGameViewportClient();
	if (not IsValid(World) || not World->HasBegunPlay() || not IsValid(Viewport) || not Viewport->GetWindow().IsValid())
	{
		M_Step.VisibleSince = 0;
		return true;
	}
	if (Screen == EUiTourScreen::Main && not M_Step.bIssued && World->GetOutermost()->GetName() != StartMap)
	{
		UGameplayStatics::OpenLevel(World, FName(StartMap), true);
		M_Step.bIssued = true;
		return true;
	}
	const TSharedRef<SWindow> Window = Viewport->GetWindow().ToSharedRef();
	const FUiTourFrame Frame(Window.Get());
	if (not Ready(Screen, Game, Frame, M_Step.bIssued))
	{
		M_Step.VisibleSince = 0;
		return true;
	}
	M_Step.VisibleSince = M_Step.VisibleSince == 0 ? FPlatformTime::Seconds() : M_Step.VisibleSince;
	return Now - M_Step.VisibleSince < Settle || Capture(Window, Frame);
}

bool UUiTourSubsystem::Capture(const TSharedRef<SWindow>& Window, const RTSUiTourPrivate::FUiTourFrame& Frame)
{
	using namespace RTSUiTourPrivate;
	const TCHAR* Step = TourNames[M_Step.Index];
	const FString File = M_Output / FString::Printf(TEXT("%02d_%s.png"), M_Step.Index + 1, Step);
	FUiTourAudit Audit{Step};
	for (const UWidget* Element : Frame.Elements)
	{
		Audit.Inspect(*Element);
	}
	M_Missing += Audit.Missing;
	if (not SaveWindow(Window, File))
	{
		Fail(TEXT("screenshot_or_write"));
		return true;
	}
	++M_Shots;
	UE_LOG(LogTemp, Display, TEXT("RTS_UI_TOUR SHOT step=%s file=%s widgets=%d brushes=%d missing=%d"),
		Step, *File, Frame.Widgets, Audit.Brushes, Audit.Missing);
	Advance();
	return true;
}

#else

bool UUiTourSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UUiTourSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
}

void UUiTourSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

#endif
