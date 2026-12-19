#include "W_CoopLobby.h"
#include "../RTSCoopLobby.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "RTS_Survival/FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h"

namespace RTSCoopUI
{
	using EButton = ERTSCoopButton;
	constexpr int32 Layer = 10000;
	constexpr float Gap = 6.f;
	constexpr float Padding = 32.f;
	constexpr float Icon = 26.f;
	constexpr float Preview = 156.f;
	constexpr int32 TitleSize = 21;
	constexpr int32 BodySize = 13;
	const FLinearColor Aqua(0.33f, 0.94f, 1.f);
	const FLinearColor Glass(0.035f, 0.16f, 0.20f);
	constexpr auto PreviewPath = TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/T_CoopPreview");

	static FString Colour(const uint8 Index)
	{
		const auto Colours = FactionTeamColorPickerLayout::GetTeamColorOptions();
		return Colours.IsValidIndex(Index) ? Colours[Index].Name.ToString() : TEXT("Invalid");
	}

	template<typename T>
	FString Label(const T Value)
	{
		return StaticEnum<T>()->GetDisplayNameTextByValue(int64(Value)).ToString();
	}

	template<typename T>
	T Next(const T Value, const T Last, const T First = T(0))
	{
		return Value == Last ? First : T(uint8(Value) + 1);
	}

	static void CycleColour(FRTSLobbyRequest& Input, const FRTSLobbyView& View, const uint8 Seat, const bool bEnemy)
	{
		auto& Palette = bEnemy ? Input.Shared.EnemyPalette : Input.Self.Palette;
		const uint8 First = bEnemy ? 0 : 1;
		const uint8 Exclude = bEnemy ? View.Setup.Host.Choices.Palette : View.Setup.Shared.EnemyPalette;
		const uint8 Other = View.Setup.Row(bEnemy || Seat == 1 ? 2 : 1).Choices.Palette;
		do
		{
			Palette = Next(Palette, RTSLobby::LastColour, First);
		}
		while (Palette == Exclude || Palette == Other);
	}

	static void Edit(FRTSLobbyRequest& Input, const EButton Action, const FRTSLobbyView& View, const uint8 Seat)
	{
		auto& Shared = Input.Shared;
		auto& Self = Input.Self;
		switch (Action)
		{
		case EButton::Map:
			Shared.Map = Next(Shared.Map, ERTSCoopMap::Fixture, ERTSCoopMap::Berlin);
			break;
		case EButton::Difficulty:
			Shared.Difficulty = Next(Shared.Difficulty, ERTSGameDifficulty::Ironman);
			break;
		case EButton::Personality:
			Shared.Personality = Next(Shared.Personality, ESkirmishPersonality::Steamroller);
			break;
		case EButton::Enemy:
		case EButton::Colour:
			CycleColour(Input, View, Seat, Action == EButton::Enemy);
			break;
		case EButton::Faction:
			Self.Faction = Next(Self.Faction, ERTSFaction::GerItalianFaction, ERTSFaction::GerBreakthroughDoctrine);
			break;
		case EButton::Commander:
			Self.Commander = Next(Self.Commander, ERTSCommander::SkyDropQuartermaster, ERTSCommander::BalancedCommander);
			break;
		case EButton::Cards:
			Self.Support = Self.Support == ERTSCard::Card_Train_Scavengers
				? ERTSCard::Card_Train_JagerKar98 : ERTSCard::Card_Train_Scavengers;
			break;
		case EButton::Variant:
			Self.Pz38t = Next(Self.Pz38t, EUnitVariant::VariantB);
			break;
		default:
			break;
		}
	}

	static void Display(APlayerController* Player, UUserWidget* Widget)
	{
		if (not IsValid(Player) || not IsValid(Widget))
		{
			return;
		}
		Widget->SetIsFocusable(true);
		Widget->AddToViewport(Layer);
		Player->SetShowMouseCursor(true);
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(Widget->TakeWidget());
		Player->SetInputMode(InputMode);
	}
}

void URTSCoopLauncher::OpenCoop(APlayerController* Player)
{
	if (not IsValid(Player) || not Player->IsLocalController())
	{
		return;
	}
	Player->GetGameInstance()->GetSubsystem<URTSLobbyService>()->Open();
}

void UW_CoopBrowser::Show(UWorld& World)
{
	auto* const Player = World.GetFirstPlayerController();
	if (not IsValid(Player))
	{
		return;
	}
	RTSCoopUI::Display(Player, CreateWidget<UW_CoopBrowser>(Player, StaticClass()));
}

void UW_CoopLobby::Show(APlayerController& Player)
{
	RTSCoopUI::Display(&Player, CreateWidget<UW_CoopLobby>(&Player, StaticClass()));
}

TSharedRef<SWidget> UW_CoopBrowser::RebuildWidget()
{
	using namespace RTSCoopUI;
	M_LastState.Reset();
	M_Glass.SetResourceObject(LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/RTS_Survival/Skirmish/UI/MI_SkGlass_Panel.MI_SkGlass_Panel")));
	M_Energy.SetResourceObject(LoadObject<UTexture2D>(nullptr,
		TEXT("/Game/RTS_Survival/Textures/Resources/T_EnergyBlueprint_Icon.T_EnergyBlueprint_Icon")));
	if (FPackageName::DoesPackageExist(PreviewPath))
	{
		M_Preview.SetResourceObject(LoadObject<UTexture2D>(nullptr, *(FString(PreviewPath) + TEXT(".T_CoopPreview"))));
	}
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.005f, 0.013f, 0.02f, 0.96f)).Padding(Padding)
		[
			SNew(SBorder).BorderImage(&M_Glass).Padding(Padding)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(M_Body, SVerticalBox)
				]
			]
		];
}

void UW_CoopBrowser::ReleaseSlateResources(const bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	M_Body.Reset();
}

void UW_CoopBrowser::NativeTick(const FGeometry& Geometry, const float Delta)
{
	Super::NativeTick(Geometry, Delta);
	auto* const Service = GetGameInstance()->GetSubsystem<URTSLobbyService>();
	const auto* const State = GetWorld()->GetGameState<ARTSCoopLobbyGameState>();
	const auto* const Player = Cast<ARTSCoopLobbyPlayerController>(GetOwningPlayer());
	const uint8 Seat = Player ? Player->Seat() : 0;
	if (not M_Body || (M_LastState.IsSet() && M_LastState.GetValue() == Service->State()
		&& M_LastStatus == Service->Status() && Seat == M_Seat && (not State || State->View == M_View)))
	{
		return;
	}
	M_Seat = Seat;
	M_LastState = Service->State();
	M_LastStatus = Service->Status();
	M_View = State ? State->View : FRTSLobbyView();
	M_Body->ClearChildren();
	Populate(*Service);
	Text(*Line(), M_LastStatus);
}

TSharedRef<SHorizontalBox> UW_CoopBrowser::Line()
{
	const auto Row = SNew(SHorizontalBox);
	M_Body->AddSlot().AutoHeight().Padding(RTSCoopUI::Gap)[Row];
	return Row;
}

void UW_CoopBrowser::Text(SHorizontalBox& Row, const FString& Label, const bool bTitle)
{
	using namespace RTSCoopUI;
	Row.AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Gap)
	[
		SNew(STextBlock).Text(FText::FromString(Label)).ColorAndOpacity(bTitle ? Aqua : FLinearColor::White)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", bTitle ? TitleSize : BodySize))
	];
}

void UW_CoopBrowser::Button(SHorizontalBox& Row, const FString& Label, const ERTSCoopButton Action,
	const bool bEnabled, const FGuid Handle)
{
	using namespace RTSCoopUI;
	Row.AddSlot().AutoWidth().Padding(Gap)
	[
		SNew(SButton).Text(FText::FromString(Label)).ContentPadding(FMargin(Gap * 2, Gap))
			.ButtonColorAndOpacity(Glass).ForegroundColor(FLinearColor::White).IsEnabled(bEnabled)
			.OnClicked(FOnClicked::CreateUObject(this, &UW_CoopBrowser::Press, Action, Handle))
	];
}

void UW_CoopBrowser::Populate(URTSLobbyService& Service)
{
	using namespace RTSCoopUI;
	Text(*Line(), TEXT("COOP   /   LAN"), true);
	const bool bFree = Service.State() == ERTSLobbyState::Idle || Service.State() == ERTSLobbyState::Results;
	const auto Controls = Line();
	Button(*Controls, TEXT("Refresh"), EButton::Refresh, bFree);
	Button(*Controls, TEXT("Rejoin"), EButton::Recover, bFree);
	Button(*Controls, TEXT("Host"), EButton::Host, bFree);
	Button(*Controls, TEXT("Cancel"), EButton::Cancel, not bFree && Service.State() != ERTSLobbyState::Leaving);
	Button(*Controls, TEXT("Back"), EButton::Back, bFree);
	for (const auto& Result : Service.Listings())
	{
		const auto Row = Line();
		Text(*Row, FString::Printf(TEXT("%s    %s    %d seat open    %d ms"), *Result.Name,
			*Result.Map, Result.OpenSeats, Result.Latency));
		Button(*Row, TEXT("Join"), EButton::Join, bFree && Result.bCompatible && Result.OpenSeats > 0, Result.Handle);
	}
}

FReply UW_CoopBrowser::Press(const ERTSCoopButton Action, const FGuid Handle)
{
	using namespace RTSCoopUI;
	auto* const Service = GetGameInstance()->GetSubsystem<URTSLobbyService>();
	switch (Action)
	{
	case EButton::Host:
		Service->Host();
		break;
	case EButton::Recover:
		Service->RecoverReturn();
		break;
	case EButton::Refresh:
		Service->Refresh();
		break;
	case EButton::Join:
		Service->Join(Handle);
		break;
	case EButton::Cancel:
		Service->Cancel();
		break;
	case EButton::Back:
		Service->Back();
		RemoveFromParent();
		break;
	default:
		break;
	}
	return FReply::Handled();
}

void UW_CoopLobby::SeatRow(const uint8 Seat, const bool bEditing)
{
	using namespace RTSCoopUI;
	const auto Heading = Line();
	const bool bHost = Seat == RTSLobby::Host;
	if (bHost)
	{
		Heading->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(Icon).HeightOverride(Icon).ToolTipText(FText::FromString(RTSLobby::HostTip))
			[
				SNew(SImage).Image(&M_Energy)
			]
		];
	}
	if ((M_View.Present & Seat) == 0)
	{
		Text(*Heading, TEXT("Waiting for player"));
		return;
	}
	Text(*Heading, bHost ? M_View.HostName : M_View.GuestName, true);
	Text(*Heading, M_View.Ready & Seat ? TEXT("READY") : TEXT("Not ready"));
	const auto& Choices = M_View.Setup.Row(Seat).Choices;
	const bool bOwn = bEditing && M_Seat == Seat;
	Button(*Heading, Colour(Choices.Palette), EButton::Colour, bOwn);
	Button(*Heading, Label(Choices.Faction), EButton::Faction, bOwn);
	const auto Kit = Line();
	Button(*Kit, Label(Choices.Commander), EButton::Commander, bOwn);
	Button(*Kit, Choices.Support == ERTSCard::Card_Train_Scavengers
		? TEXT("Scavengers + Pz 38(t)") : TEXT("Jager + Pz 38(t)"), EButton::Cards, bOwn);
	Button(*Kit, TEXT("Pz 38(t)   ") + Label(Choices.Pz38t), EButton::Variant, bOwn);
}

void UW_CoopLobby::SharedRow(const bool bEditing)
{
	using namespace RTSCoopUI;
	const auto& Shared = M_View.Setup.Shared;
	const auto Map = Line();
	if (M_Preview.GetResourceObject() && Shared.Map == ERTSCoopMap::Berlin)
	{
		Map->AddSlot().AutoWidth()
		[
			SNew(SBox).WidthOverride(Preview).HeightOverride(Preview)
			[
				SNew(SImage).Image(&M_Preview)
			]
		];
	}
	Button(*Map, Shared.Label(), EButton::Map, bEditing && RTSLobby::Fixture());
	bM_Content = FPackageName::DoesPackageExist(Shared.Package());
	if (not bM_Content)
	{
		Text(*Map, TEXT("Missing co-op map content"));
	}
	const auto Enemy = Line();
	Text(*Enemy, TEXT("SOVIET AI"));
	Button(*Enemy, Colour(Shared.EnemyPalette), EButton::Enemy, bEditing);
	Button(*Enemy, Label(Shared.Difficulty), EButton::Difficulty, bEditing);
	Button(*Enemy, Label(Shared.Personality), EButton::Personality, bEditing);
}

void UW_CoopLobby::Populate(URTSLobbyService& Service)
{
	using namespace RTSCoopUI;
	Text(*Line(), M_View.bLocked ? TEXT("COOP   /   Confirming setup") : TEXT("COOP   /   Lobby"), true);
	const bool bEditing = Service.State() == ERTSLobbyState::Lobby && not M_View.bLocked && M_Seat != 0;
	SharedRow(bEditing && M_Seat == RTSLobby::Host);
	SeatRow(RTSLobby::Host, bEditing);
	SeatRow(RTSLobby::Guest, bEditing);
	const auto Controls = Line();
	Button(*Controls, TEXT("Leave"), EButton::Leave, Service.State() != ERTSLobbyState::Leaving);
	Button(*Controls, M_View.Ready & M_Seat ? TEXT("Unready") : TEXT("Ready"), EButton::Ready, bEditing && bM_Content);
	if (M_Seat == RTSLobby::Host)
	{
		Button(*Controls, TEXT("START"), EButton::Start, bEditing && bM_Content && M_View.Ready == 3);
	}
}

FReply UW_CoopLobby::Press(const ERTSCoopButton Action, FGuid)
{
	using namespace RTSCoopUI;
	auto* const Service = GetGameInstance()->GetSubsystem<URTSLobbyService>();
	if (Action == EButton::Leave)
	{
		Service->Leave(TEXT("Left lobby"));
		return FReply::Handled();
	}
	auto* const Player = Cast<ARTSCoopLobbyPlayerController>(GetOwningPlayer());
	if (not IsValid(Player))
	{
		return FReply::Unhandled();
	}
	const auto Kind = Action == EButton::Ready ? ERTSLobbyAction::SetReady
		: Action == EButton::Start ? ERTSLobbyAction::Start
		: Action < EButton::Colour ? ERTSLobbyAction::EditShared : ERTSLobbyAction::EditSelf;
	auto Input = M_View.Request(M_Seat, Kind);
	Edit(Input, Action, M_View, M_Seat);
	Service->Error(FString());
	Player->ServerRequest(Input);
	return FReply::Handled();
}
