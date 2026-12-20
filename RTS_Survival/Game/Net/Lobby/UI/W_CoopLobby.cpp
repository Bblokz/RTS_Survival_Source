#include "W_CoopLobby.h"
#include "../RTSCoopLobby.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Sound/SoundAttenuation.h"
#include "Styling/CoreStyle.h"
#include "RTS_Survival/FactionSystem/FactionSelection/TeamColorPicker/FactionTeamColorPickerLayout.h"
#include "RTS_Survival/Game/UserSettings/PlayerName/RTSPlayerName.h"
#include "RTS_Survival/GameUI/LobbyProfile/W_LobbyProfile.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"

#define LOCTEXT_NAMESPACE "RTSCoopLobby"

// Sizes are on the 1920x1080 layout.
namespace RTSCoopLobbyUI
{
	using EButton = ERTSCoopButton;
	// Panel sizes as rivet gaps across and rope turns down (UW_CoopScreen::PanelSize).
	constexpr int32 BrowserGaps = 8;
	constexpr int32 BrowserTurns = 78;
	constexpr int32 NameGaps = 5;
	constexpr int32 NameTurns = 27;
	constexpr float NameFieldHeight = 46.f;
	constexpr int32 MapGaps = 4;
	constexpr int32 PlayersGaps = 7;
	constexpr int32 LobbyTurns = 94;
	constexpr float ListHeight = 444.f;
	// Holds the widest name of RTSPlayerName::MaxLength letters.
	constexpr float HostColumn = 360.f;
	constexpr float MapColumn = 180.f;
	constexpr float SeatColumn = 140.f;
	constexpr float PingColumn = 90.f;
	constexpr float JoinWidth = 156.f;
	constexpr float ButtonWidth = 206.f;
	constexpr float RejoinWidth = 246.f;
	constexpr float PanelGap = 12.f;
	constexpr float WideField = 248.f;
	// The longest commander name beside its portrait; the enemy card uses it to line up below.
	constexpr float CommanderField = 304.f;
	constexpr float NarrowField = 186.f;
	constexpr float ProfileWidth = 220.f;
	constexpr int32 MaxThumbs = 4;
	constexpr float ThumbGap = 4.f;
	const FVector2D ThumbSize(56.f, 38.f);
	constexpr float EnergySize = 24.f;
	constexpr float LineGap = 8.f;
	constexpr float CardGap = 12.f;
	constexpr int32 NameSize = 18;
	constexpr int32 TextSize = 16;
	constexpr int32 SmallSize = 14;
	const FMargin ListingPadding(24.f, 8.f, 12.f, 8.f);
	const FLinearColor BlankFill(0.008f, 0.009f, 0.01f, 1.f);
	constexpr auto PreviewPath = TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/T_CoopPreview");

	static FText DifficultyName(const ERTSGameDifficulty Difficulty)
	{
		return Difficulty == ERTSGameDifficulty::NewToRTS ? LOCTEXT("NewToRTS", "New to RTS")
			: StaticEnum<ERTSGameDifficulty>()->GetDisplayNameTextByValue(int64(Difficulty));
	}

	static TMap<FString, FText> MakeReasons()
	{
		const FText HostFailed = LOCTEXT("HostFailed", "Could not open a lobby. Is another game already hosting on this PC?");
		const FText SearchFailed = LOCTEXT("SearchFailed", "The search failed. Check the network connection and try again.");
		const FText JoinFailed = LOCTEXT("JoinFailed", "Could not reach that lobby.");
		const FText Closed = LOCTEXT("Closed", "That lobby is full or already starting.");
		const FText HostLeft = LOCTEXT("HostLeft", "The host left or the connection was lost.");
		const FText Version = LOCTEXT("Version", "Both players need the same version of the game.");
		return {
			{TEXT("Missing Coop_Lobby"), LOCTEXT("NoLobbyMap", "The lobby map is missing from this install.")},
			{TEXT("Session provider unavailable"), LOCTEXT("NoProvider", "LAN play is not available in this build.")},
			{TEXT("ListenFailed"), HostFailed}, {TEXT("CreateFailed"), HostFailed}, {TEXT("ListingFailed"), HostFailed},
			{TEXT("SearchFailed"), SearchFailed}, {TEXT("SearchTimeout"), SearchFailed},
			{TEXT("JoinFailed"), JoinFailed}, {TEXT("TravelFailed"), JoinFailed}, {TEXT("LobbyLost"), JoinFailed},
			{TEXT("LobbyClosedOrIncompatible"), Closed}, {TEXT("SeatReserved"), Closed},
			{TEXT("HostLeft"), HostLeft}, {TEXT("HostLeftOrConnectionLost"), HostLeft},
			{TEXT("Protocol"), Version}, {TEXT("SetupHash"), Version},
			{TEXT("GuestLeft"), LOCTEXT("GuestLeft", "The other player left.")},
			{TEXT("Content"), LOCTEXT("ContentMissing", "The co-op map is missing on one of the two PCs.")},
			{TEXT("NotReady"), LOCTEXT("NotReady", "Both players must be ready.")},
			{TEXT("Colour"), LOCTEXT("ColourTaken", "That colour is already taken.")},
			{TEXT("HostOnly"), LOCTEXT("HostOnly", "Only the host can change that.")},
			{TEXT("Stale"), LOCTEXT("Stale", "The lobby just changed. Try again.")},
			{TEXT("Locked"), LOCTEXT("Locked", "The match is already starting.")},
			{TEXT("MatchStartFailed"), LOCTEXT("StartFailed", "The match could not start.")},
			{TEXT("No compatible reserved match"), LOCTEXT("NoMatch", "There is no interrupted match to return to.")},
			// What the player just did needs no message, and the progress texts stand elsewhere on the screen.
			{TEXT("Left lobby"), FText()}, {TEXT("Cancelled"), FText()}, {TEXT("No open lobbies"), FText()},
			{TEXT("Select a lobby"), FText()}, {TEXT("Opening lobby"), FText()}, {TEXT("Searching LAN"), FText()},
			{TEXT("Joining"), FText()}
		};
	}

	// Service and refusal codes in words the player can act on; an unknown one is shown as it is.
	static FText Explain(const FString& Code)
	{
		static const TMap<FString, FText> Reasons = MakeReasons();
		if (const FText* const Reason = Reasons.Find(Code))
		{
			return *Reason;
		}
		return Code.EndsWith(TEXT("Timeout")) ? LOCTEXT("Timeout", "The connection took too long.") : FText::FromString(Code);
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

void URTSCoopLauncher::OpenPlayerProfile(APlayerController* Player)
{
	if (IsValid(Player) && Player->IsLocalController())
	{
		UW_LobbyProfile::Show(Player, nullptr);
	}
}

void UW_CoopBrowser::Show(UWorld& World)
{
	auto* const Player = World.GetFirstPlayerController();
	if (not IsValid(Player))
	{
		return;
	}
	auto* const Browser = CreateWidget<UW_CoopBrowser>(Player, StaticClass());
	if (not IsValid(Browser))
	{
		return;
	}
	Browser->M_HiddenMenus.Hide(*Browser);
	Display(Player, Browser);
	if (RTSPlayerName::Saved().IsEmpty())
	{
		Browser->AskForName();
	}
}

void UW_CoopBrowser::NativeDestruct()
{
	M_HiddenMenus.Restore();
	Super::NativeDestruct();
}

FText UW_CoopBrowser::Subtitle() const
{
	return LOCTEXT("BrowserTitle", "LAN GAMES");
}

void UW_CoopBrowser::Populate(URTSLobbyService& Service)
{
	using namespace RTSCoopLobbyUI;
	const auto State = Service.State();
	const bool bFree = State == ERTSLobbyState::Idle || State == ERTSLobbyState::Results;
	const auto& Listings = Service.Listings();
	const FText Note = State == ERTSLobbyState::Searching ? LOCTEXT("Searching", "Searching...")
		: State == ERTSLobbyState::Results ? FText::Format(LOCTEXT("Found", "{0} found"), Listings.Num()) : FText();
	AddNameLine(bFree);
	UVerticalBox* Body = nullptr;
	M_Content->AddChildToVerticalBox(MakePanel(LOCTEXT("OpenLobbies", "OPEN LOBBIES"), Note,
		PanelSize(BrowserGaps, BrowserTurns), Body));
	AddColumnCaptions(*Body);

	// A fixed height, so the buttons below do not jump when results arrive.
	auto* const Area = WidgetTree->ConstructWidget<USizeBox>();
	Area->SetHeightOverride(ListHeight);
	auto* const List = WidgetTree->ConstructWidget<UVerticalBox>();
	Area->SetContent(List);
	Body->AddChildToVerticalBox(Area);
	M_Rows.Reset();
	for (const auto& Entry : Listings)
	{
		const int32 Row = M_Rows.Add(Entry.Handle);
		AddListing(*List, Entry, Row, bFree);
	}
	if (Listings.IsEmpty())
	{
		AddHint(*List, State);
	}
	AddBrowserFooter(Service, bFree);
}

void UW_CoopBrowser::NativeTick(const FGeometry& Geometry, const float Delta)
{
	Super::NativeTick(Geometry, Delta);
	if (not bM_FocusName || not HasDialog() || not M_NameBox)
	{
		return;
	}
	M_NameBox->SetKeyboardFocus();
	bM_FocusName = not M_NameBox->HasKeyboardFocus();
}

void UW_CoopBrowser::AddNameLine(const bool bFree)
{
	using namespace RTSCoopLobbyUI;
	auto* const Card = WidgetTree->ConstructWidget<UBorder>();
	Card->SetBrush(RTSSteel::SliceBrush(M_Skin.Row));
	Card->SetPadding(ListingPadding);
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Card->SetContent(Line);
	auto* const CaptionSlot = Line->AddChildToHorizontalBox(
		MakeText(LOCTEXT("PlayingAs", "PLAYING AS"), SmallSize, Muted()));
	CaptionSlot->SetVerticalAlignment(VAlign_Center);
	CaptionSlot->SetPadding(FMargin(0.f, 0.f, CardGap, 0.f));
	auto* const NameSlot = Line->AddChildToHorizontalBox(
		MakeText(FText::FromString(RTSPlayerName::Saved()), NameSize, Bright(), true));
	NameSlot->SetVerticalAlignment(VAlign_Center);
	NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	auto* const RenameSlot = Line->AddChildToHorizontalBox(MakeButton(LOCTEXT("ChangeName", "CHANGE NAME"),
		EButton::ChangeName, bFree, false, RejoinWidth));
	RenameSlot->SetVerticalAlignment(VAlign_Center);
	RenameSlot->SetPadding(FMargin(0.f, 0.f, LineGap, 0.f));
	Line->AddChildToHorizontalBox(MakeButton(LOCTEXT("EditProfile", "EDIT PROFILE"), EButton::OpenProfile, bFree, false,
		ProfileWidth))->SetVerticalAlignment(VAlign_Center);
	M_Content->AddChildToVerticalBox(Card)->SetPadding(FMargin(0.f, 0.f, 0.f, LineGap));
}

void UW_CoopBrowser::AskForName()
{
	using namespace RTSCoopLobbyUI;
	const bool bFirst = RTSPlayerName::Saved().IsEmpty();
	UVerticalBox* Body = nullptr;
	auto* const Panel = MakePanel(LOCTEXT("NameHeading", "YOUR NAME"), FText(), PanelSize(NameGaps, NameTurns), Body);
	Body->AddChildToVerticalBox(MakeText(
		LOCTEXT("NameAbout", "Other players see this name in the lobby and in the game list."), TextSize, Muted()))->SetPadding(FMargin(LineGap, 0.f));
	Body->AddChildToVerticalBox(MakeNameField())->SetPadding(FMargin(LineGap, CardGap, LineGap, 0.f));
	Body->AddChildToVerticalBox(MakeNameNotes())->SetPadding(FMargin(LineGap, LineGap, LineGap, 0.f));
	auto* const Buttons = WidgetTree->ConstructWidget<UHorizontalBox>();
	constexpr bool bEnabled = true;
	auto* const LeftSlot = Buttons->AddChildToHorizontalBox(MakeButton(
		bFirst ? LOCTEXT("Back", "BACK") : LOCTEXT("Cancel", "CANCEL"), EButton::CancelName, bEnabled, false, ButtonWidth));
	LeftSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LeftSlot->SetHorizontalAlignment(HAlign_Left);
	Buttons->AddChildToHorizontalBox(MakeButton(
		bFirst ? LOCTEXT("Continue", "CONTINUE") : LOCTEXT("SaveName", "SAVE"), EButton::AcceptName, bEnabled, true, ButtonWidth));
	Body->AddChildToVerticalBox(Buttons)->SetPadding(FMargin(LineGap, CardGap, LineGap, 0.f));
	OpenDialog(*Panel);
	bM_FocusName = true;
}

UWidget* UW_CoopBrowser::MakeNameField()
{
	using namespace RTSCoopLobbyUI;
	const FMargin TextPadding(16.f, 8.f);
	M_NameBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(),
		MakeUniqueObjectName(WidgetTree, UEditableTextBox::StaticClass(), TEXT("CoNameBox")));
	FTextBlockStyle Letters;
	Letters.SetFont(FCoreStyle::GetDefaultFontStyle("Bold", NameSize));
	Letters.SetColorAndOpacity(Bright());
	auto& Look = M_NameBox->WidgetStyle;
	Look.SetTextStyle(Letters);
	Look.SetBackgroundImageNormal(RTSSteel::SliceBrush(M_Skin.Field));
	Look.SetBackgroundImageHovered(RTSSteel::SliceBrush(M_Skin.Field));
	Look.SetBackgroundImageFocused(RTSSteel::SliceBrush(M_Skin.FieldFocused));
	Look.SetBackgroundColor(FLinearColor::White);
	Look.SetForegroundColor(Bright());
	Look.SetFocusedForegroundColor(Bright());
	Look.SetPadding(TextPadding);
	M_NameBox->SetText(FText::FromString(RTSPlayerName::Saved()));
	M_NameBox->SetHintText(LOCTEXT("NameHint", "Type your name"));
	M_NameBox->SetClearKeyboardFocusOnCommit(false);
	// A changed name is typed over the old one.
	M_NameBox->SetSelectAllTextWhenFocused(true);
	M_NameBox->OnTextChanged.AddUniqueDynamic(this, &UW_CoopBrowser::NameTyped);
	M_NameBox->OnTextCommitted.AddUniqueDynamic(this, &UW_CoopBrowser::NameCommitted);
	auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetHeightOverride(NameFieldHeight);
	Box->SetContent(M_NameBox);
	return Box;
}

UWidget* UW_CoopBrowser::MakeNameNotes()
{
	using namespace RTSCoopLobbyUI;
	auto* const Notes = WidgetTree->ConstructWidget<UHorizontalBox>();
	M_NameHint = MakeText(FText(), SmallSize, Muted());
	Notes->AddChildToHorizontalBox(M_NameHint)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	M_NameLength = MakeText(FText(), SmallSize, Muted());
	Notes->AddChildToHorizontalBox(M_NameLength);
	ShowNameRule(RTSPlayerName::Saved().Len());
	return Notes;
}

void UW_CoopBrowser::ShowNameRule(const int32 Length)
{
	M_NameHint->SetText(LOCTEXT("NameRule", "Letters, numbers, spaces and - _ . '"));
	M_NameHint->SetColorAndOpacity(Muted());
	M_NameLength->SetText(FText::Format(LOCTEXT("NameLength", "{0} / {1}"), Length, RTSPlayerName::MaxLength));
	M_NameLength->SetColorAndOpacity(Length >= RTSPlayerName::MaxLength ? Accent() : Muted());
}

void UW_CoopBrowser::NameTyped(const FText& Text)
{
	const FString Typed = Text.ToString();
	const FString Allowed = RTSPlayerName::Filter(Typed);
	if (not Allowed.Equals(Typed, ESearchCase::CaseSensitive))
	{
		M_NameBox->SetText(FText::FromString(Allowed));
	}
	ShowNameRule(Allowed.Len());
}

void UW_CoopBrowser::NameCommitted(const FText&, const ETextCommit::Type Method)
{
	if (Method == ETextCommit::OnEnter && HasDialog())
	{
		AcceptName();
	}
}

void UW_CoopBrowser::AcceptName()
{
	if (RTSPlayerName::Save(M_NameBox->GetText().ToString()))
	{
		CloseDialog();
		return;
	}
	M_NameHint->SetText(LOCTEXT("NameMissing", "Type a name with at least one letter or number."));
	M_NameHint->SetColorAndOpacity(Warning());
	bM_FocusName = true;
}

void UW_CoopBrowser::DismissDialog()
{
	if (not RTSPlayerName::Saved().IsEmpty())
	{
		CloseDialog();
		return;
	}
	// Co-op needs a name, so without one the only way is back to the menu.
	if (auto* const Service = Lobby())
	{
		Service->Back();
	}
	RemoveFromParent();
}

void UW_CoopBrowser::AddColumnCaptions(UVerticalBox& Body)
{
	using namespace RTSCoopLobbyUI;
	auto* const Captions = WidgetTree->ConstructWidget<UHorizontalBox>();
	const auto AddCaption = [this, Captions](const FText& Text, const float Width)
	{
		auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(Width);
		Box->SetContent(MakeText(Text, SmallSize, Muted()));
		Captions->AddChildToHorizontalBox(Box);
	};
	AddCaption(LOCTEXT("CapHost", "HOST"), HostColumn);
	AddCaption(LOCTEXT("CapMap", "MAP"), MapColumn);
	AddCaption(LOCTEXT("CapSeats", "OPEN SEATS"), SeatColumn);
	AddCaption(LOCTEXT("CapPing", "PING"), PingColumn);
	Body.AddChildToVerticalBox(Captions)->SetPadding(FMargin(ListingPadding.Left, 0.f, 0.f, LineGap));
}

void UW_CoopBrowser::AddListing(UVerticalBox& List, const FRTSLobbyListing& Entry, const int32 Row, const bool bFree)
{
	using namespace RTSCoopLobbyUI;
	auto* const Card = WidgetTree->ConstructWidget<UBorder>();
	Card->SetBrush(RTSSteel::SliceBrush(M_Skin.Row));
	Card->SetPadding(ListingPadding);
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Card->SetContent(Line);
	const auto AddCell = [this, Line](const FText& Text, const float Width, const bool bBold)
	{
		auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(Width);
		auto* const Cell = MakeText(Text, bBold ? NameSize : TextSize, Bright(), bBold);
		Cell->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		Box->SetContent(Cell);
		Line->AddChildToHorizontalBox(Box)->SetVerticalAlignment(VAlign_Center);
	};
	AddCell(FText::FromString(Entry.Name), HostColumn, true);
	AddCell(FText::FromString(Entry.Map), MapColumn, false);
	AddCell(FText::AsNumber(Entry.OpenSeats), SeatColumn, false);
	AddCell(FText::Format(LOCTEXT("Ping", "{0} ms"), Entry.Latency), PingColumn, false);
	auto* const JoinSlot = Line->AddChildToHorizontalBox(MakeButton(LOCTEXT("Join", "JOIN"), EButton::Join,
		bFree && Entry.bCompatible && Entry.OpenSeats > 0, true, JoinWidth, Row));
	JoinSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	JoinSlot->SetHorizontalAlignment(HAlign_Right);
	JoinSlot->SetVerticalAlignment(VAlign_Center);
	List.AddChildToVerticalBox(Card)->SetPadding(FMargin(0.f, 0.f, 0.f, LineGap));
}

void UW_CoopBrowser::AddHint(UVerticalBox& List, const ERTSLobbyState State)
{
	const FText Hint = State == ERTSLobbyState::Searching
		? LOCTEXT("SearchHint", "Looking for lobbies on your network...")
		: State == ERTSLobbyState::Results
		? LOCTEXT("NoneHint", "No open lobbies found. Both PCs must be on the same network.")
		: LOCTEXT("IdleHint", "Press REFRESH to look for lobbies on your network, or HOST to open your own.");
	auto* const HintSlot = List.AddChildToVerticalBox(MakeText(Hint, RTSCoopLobbyUI::TextSize, Muted()));
	HintSlot->SetHorizontalAlignment(HAlign_Center);
	HintSlot->SetVerticalAlignment(VAlign_Center);
	HintSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
}

void UW_CoopBrowser::AddBrowserFooter(const URTSLobbyService& Service, const bool bFree)
{
	using namespace RTSCoopLobbyUI;
	FText Status = Explain(Service.Status());
	const bool bProblem = not Status.IsEmpty();
	const auto State = Service.State();
	if (State == ERTSLobbyState::Creating)
	{
		Status = LOCTEXT("Creating", "Opening your lobby...");
	}
	else if (State == ERTSLobbyState::Joining)
	{
		Status = LOCTEXT("Joining", "Joining...");
	}
	else if (State == ERTSLobbyState::Leaving)
	{
		Status = LOCTEXT("Leaving", "Leaving the lobby...");
	}
	const bool bCanCancel = not bFree && State != ERTSLobbyState::Leaving;
	AddFooter(Status, bProblem && bFree,
		{MakeButton(LOCTEXT("Back", "BACK"), EButton::Back, bFree, false, ButtonWidth),
			MakeButton(LOCTEXT("Recover", "REJOIN MATCH"), EButton::Recover, bFree, false, RejoinWidth)},
		{bCanCancel ? MakeButton(LOCTEXT("Cancel", "CANCEL"), EButton::Cancel, true, false, ButtonWidth)
				: MakeButton(LOCTEXT("Refresh", "REFRESH"), EButton::Refresh, bFree, false, ButtonWidth),
			MakeButton(LOCTEXT("Host", "HOST"), EButton::Host, bFree, true, ButtonWidth)});
}

void UW_CoopBrowser::Act(const ERTSCoopButton Action, const int32 Value, uint8)
{
	using namespace RTSCoopLobbyUI;
	auto* const Service = Lobby();
	const bool bForDialog = Action == EButton::AcceptName || Action == EButton::CancelName;
	// Nothing behind the dialog may react, or a player could enter a lobby without a name.
	if (not Service || HasDialog() != bForDialog)
	{
		return;
	}
	switch (Action)
	{
	case EButton::ChangeName:
		AskForName();
		break;
	case EButton::OpenProfile:
		UW_LobbyProfile::Show(GetOwningPlayer(), this);
		break;
	case EButton::AcceptName:
		AcceptName();
		break;
	case EButton::CancelName:
		DismissDialog();
		break;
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
		if (M_Rows.IsValidIndex(Value))
		{
			Service->Join(M_Rows[Value]);
		}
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
}

void UW_CoopLobby::Show(APlayerController& Player)
{
	auto* const Widget = CreateWidget<UW_CoopLobby>(&Player, StaticClass());
	if (not IsValid(Widget))
	{
		return;
	}
	Widget->M_Energy.SetResourceObject(LoadObject<UTexture2D>(nullptr,
		TEXT("/Game/RTS_Survival/Textures/Resources/T_EnergyBlueprint_Icon.T_EnergyBlueprint_Icon")));
	if (FPackageName::DoesPackageExist(RTSCoopLobbyUI::PreviewPath))
	{
		Widget->M_Preview.SetResourceObject(LoadObject<UTexture2D>(nullptr,
			*(FString(RTSCoopLobbyUI::PreviewPath) + TEXT(".T_CoopPreview"))));
	}
	Widget->LoadArmy();
	Display(&Player, Widget);
}

FText UW_CoopLobby::Subtitle() const
{
	return M_View.bLocked ? LOCTEXT("Starting", "STARTING MATCH")
		: M_Seat == RTSLobby::Host ? LOCTEXT("YourLobby", "YOUR LOBBY") : LOCTEXT("LobbyTitle", "LOBBY");
}

void UW_CoopLobby::Populate(URTSLobbyService& Service)
{
	using namespace RTSCoopLobbyUI;
	const bool bEditing = Service.State() == ERTSLobbyState::Lobby && not M_View.bLocked && M_Seat != 0;
	const bool bContent = FPackageName::DoesPackageExist(M_View.Setup.Shared.Package());
	auto* const Body = WidgetTree->ConstructWidget<UHorizontalBox>();
	Body->AddChildToHorizontalBox(MakeMapPanel(bContent))->SetPadding(FMargin(0.f, 0.f, PanelGap, 0.f));
	Body->AddChildToHorizontalBox(MakePlayersPanel(bEditing));
	M_Content->AddChildToVerticalBox(Body);

	const FText Reason = Explain(Service.Status());
	const bool bHost = M_Seat == RTSLobby::Host;
	const bool bReady = (M_View.Ready & M_Seat) != 0;
	TArray<UWidget*> Forward;
	Forward.Add(MakeButton(bReady ? LOCTEXT("Unready", "NOT READY") : LOCTEXT("Ready", "READY"), EButton::Ready,
		bEditing && bContent, not bHost, ButtonWidth));
	if (bHost)
	{
		constexpr uint8 BothSeats = RTSLobby::Host | RTSLobby::Guest;
		Forward.Add(MakeButton(LOCTEXT("Start", "START"), EButton::Start,
			bEditing && bContent && M_View.Ready == BothSeats, true, ButtonWidth));
	}
	AddFooter(Reason.IsEmpty() ? WaitingFor(bContent) : Reason, not bContent || not Reason.IsEmpty(),
		{MakeButton(LOCTEXT("Leave", "LEAVE"), EButton::Leave, Service.State() != ERTSLobbyState::Leaving, false, ButtonWidth)},
		Forward);
}

FText UW_CoopLobby::WaitingFor(const bool bContent) const
{
	constexpr uint8 BothSeats = RTSLobby::Host | RTSLobby::Guest;
	if (not bContent)
	{
		return LOCTEXT("NoContent", "This map is not in your game yet, so the match cannot start.");
	}
	if (M_View.bLocked)
	{
		return LOCTEXT("Confirming", "Both PCs are confirming the setup...");
	}
	if (M_View.Present != BothSeats)
	{
		return LOCTEXT("WaitingGuest", "Waiting for a second player to join.");
	}
	if (M_View.Ready == BothSeats)
	{
		return M_Seat == RTSLobby::Host ? LOCTEXT("CanStart", "Both players are ready.")
			: LOCTEXT("HostStarts", "Waiting for the host to start.");
	}
	return (M_View.Ready & M_Seat) ? LOCTEXT("WaitingOther", "Waiting for the other player to be ready.")
		: LOCTEXT("PressReady", "Press READY when you are done.");
}

UWidget* UW_CoopLobby::MakeMapPanel(const bool bContent)
{
	using namespace RTSCoopLobbyUI;
	UVerticalBox* Body = nullptr;
	auto* const Panel = MakePanel(LOCTEXT("MapHeading", "MAP"), FText::FromString(M_View.Setup.Shared.Label()),
		PanelSize(MapGaps, LobbyTurns), Body);
	Body->AddChildToVerticalBox(Parts().MakeMapFrame(*MakePreview(bContent)))->SetHorizontalAlignment(HAlign_Center);
	auto* const About = MakeText(LOCTEXT("BerlinAbout", "Two commanders, two bases, one Soviet army. The match is lost "
		"only when both headquarters have fallen."), SmallSize, Muted());
	About->SetAutoWrapText(true);
	Body->AddChildToVerticalBox(About)->SetPadding(FMargin(LineGap, CardGap, LineGap, 0.f));
	return Panel;
}

UWidget* UW_CoopLobby::MakePreview(const bool bContent)
{
	using namespace RTSCoopLobbyUI;
	if (M_Preview.GetResourceObject() && M_View.Setup.Shared.Map == ERTSCoopMap::Berlin)
	{
		auto* const Image = WidgetTree->ConstructWidget<UImage>();
		Image->SetBrush(M_Preview);
		return Image;
	}
	auto* const Blank = WidgetTree->ConstructWidget<UBorder>();
	Blank->SetBrushColor(BlankFill);
	Blank->SetHorizontalAlignment(HAlign_Center);
	Blank->SetVerticalAlignment(VAlign_Center);
	Blank->SetContent(MakeText(bContent ? LOCTEXT("NoPicture", "No picture yet") : LOCTEXT("MapMissing", "Map not installed"),
		TextSize, bContent ? Muted() : Warning()));
	return Blank;
}

UWidget* UW_CoopLobby::MakePlayersPanel(const bool bEditing)
{
	UVerticalBox* Body = nullptr;
	auto* const Panel = MakePanel(LOCTEXT("PlayersHeading", "PLAYERS"),
		FText::Format(LOCTEXT("PlayerCount", "{0} of 2"), FMath::CountBits(M_View.Present)),
		PanelSize(RTSCoopLobbyUI::PlayersGaps, RTSCoopLobbyUI::LobbyTurns), Body);
	for (auto* const Card : {MakeSeatCard(RTSLobby::Host, bEditing), MakeSeatCard(RTSLobby::Guest, bEditing),
		MakeEnemyCard(bEditing && M_Seat == RTSLobby::Host)})
	{
		Body->AddChildToVerticalBox(Card)->SetPadding(FMargin(0.f, 0.f, 0.f, RTSCoopLobbyUI::CardGap));
	}
	return Panel;
}

UWidget* UW_CoopLobby::MakeSeatCard(const uint8 Seat, const bool bEditing)
{
	using namespace RTSCoopLobbyUI;
	const bool bPresent = (M_View.Present & Seat) != 0;
	const TOptional<FLinearColor> TeamColour = bPresent
		? TOptional<FLinearColor>(RTSArmy::PaletteColour(M_View.Setup.Row(Seat).Choices.Palette)) : TOptional<FLinearColor>();
	UVerticalBox* Lines = nullptr;
	auto* const Card = MakeCard(M_Seat == Seat, TeamColour, Lines);
	auto* const Heading = WidgetTree->ConstructWidget<UHorizontalBox>();
	Lines->AddChildToVerticalBox(Heading);
	if (Seat == RTSLobby::Host)
	{
		AddHostMark(*Heading);
	}
	if (not bPresent)
	{
		Heading->AddChildToHorizontalBox(MakeText(LOCTEXT("OpenSeat", "Open seat - waiting for a player"), TextSize, Muted()));
		return Card;
	}
	AddSeatHeading(*Heading, Seat);

	const bool bEditable = bEditing && M_Seat == Seat;
	auto* const Army = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddSetting(*Army, LOCTEXT("Faction", "FACTION"), EButton::SetFaction, Seat, bEditable, WideField);
	AddSetting(*Army, LOCTEXT("Commander", "COMMANDER"), EButton::SetCommander, Seat, bEditable,
		CommanderField);
	AddSetting(*Army, LOCTEXT("TeamColour", "TEAM COLOUR"), EButton::SetColour, Seat, bEditable, NarrowField);
	Lines->AddChildToVerticalBox(Army)->SetPadding(FMargin(0.f, LineGap, 0.f, 0.f));
	auto* const Support = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddSetting(*Support, LOCTEXT("Support", "STARTING INFANTRY"), EButton::SetSupport, Seat, bEditable, WideField);
	Support->AddChildToHorizontalBox(MakeVariants(Seat));
	if (M_Seat == Seat)
	{
		auto* const EditSlot = Support->AddChildToHorizontalBox(
			MakeButton(LOCTEXT("EditProfile", "EDIT PROFILE"), EButton::OpenProfile, bEditable, false, ProfileWidth));
		EditSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		EditSlot->SetHorizontalAlignment(HAlign_Right);
		EditSlot->SetVerticalAlignment(VAlign_Bottom);
	}
	Lines->AddChildToVerticalBox(Support)->SetPadding(FMargin(0.f, LineGap, 0.f, 0.f));
	return Card;
}

UWidget* UW_CoopLobby::MakeVariants(const uint8 Seat)
{
	using namespace RTSCoopLobbyUI;
	const auto& Changed = M_View.Setup.Row(Seat).Choices.Variants;
	auto* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Column->AddChildToVerticalBox(MakeText(LOCTEXT("Variants", "UNIT VARIANTS"), SmallSize, Muted()))
		->SetPadding(FMargin(0.f, 0.f, 0.f, ThumbGap));
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
	Box->SetHeightOverride(ThumbSize.Y);
	Box->SetContent(Line);
	Column->AddChildToVerticalBox(Box);
	for (int32 Index = 0; Index < Changed.Num() && Index < MaxThumbs; ++Index)
	{
		Line->AddChildToHorizontalBox(MakePicture(Changed[Index].Unit, Changed[Index].Variant, ThumbSize, true))
			->SetPadding(FMargin(0.f, 0.f, ThumbGap, 0.f));
	}
	const FText Count = Changed.IsEmpty() ? LOCTEXT("AllStandard", "All standard")
		: FText::Format(LOCTEXT("Changed", "{0} changed"), Changed.Num());
	auto* const CountSlot = Line->AddChildToHorizontalBox(MakeText(Count, SmallSize, Bright()));
	CountSlot->SetVerticalAlignment(VAlign_Center);
	CountSlot->SetPadding(FMargin(Changed.IsEmpty() ? 0.f : LineGap, 0.f, 0.f, 0.f));
	return Column;
}

void UW_CoopLobby::AddHostMark(UHorizontalBox& Heading)
{
	using namespace RTSCoopLobbyUI;
	auto* const Mark = WidgetTree->ConstructWidget<USizeBox>();
	Mark->SetWidthOverride(EnergySize);
	Mark->SetHeightOverride(EnergySize);
	Mark->SetToolTipText(FText::FromString(RTSLobby::HostTip));
	auto* const Icon = WidgetTree->ConstructWidget<UImage>();
	Icon->SetBrush(M_Energy);
	Mark->SetContent(Icon);
	auto* const MarkSlot = Heading.AddChildToHorizontalBox(Mark);
	MarkSlot->SetVerticalAlignment(VAlign_Center);
	MarkSlot->SetPadding(FMargin(0.f, 0.f, LineGap, 0.f));
}

void UW_CoopLobby::AddSeatHeading(UHorizontalBox& Heading, const uint8 Seat)
{
	using namespace RTSCoopLobbyUI;
	const bool bHost = Seat == RTSLobby::Host;
	auto* const Name = MakeText(FText::FromString(bHost ? M_View.HostName : M_View.GuestName), NameSize, Bright(), true);
	Heading.AddChildToHorizontalBox(Name)->SetVerticalAlignment(VAlign_Center);
	auto* const YouSlot = Heading.AddChildToHorizontalBox(
		MakeText(M_Seat == Seat ? LOCTEXT("You", "You") : FText(), SmallSize, Accent()));
	YouSlot->SetVerticalAlignment(VAlign_Center);
	YouSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	YouSlot->SetPadding(FMargin(CardGap, 0.f, 0.f, 0.f));
	const bool bReady = (M_View.Ready & Seat) != 0;
	Heading.AddChildToHorizontalBox(MakeText(bReady ? LOCTEXT("IsReady", "READY") : LOCTEXT("NotYet", "Not ready"),
		SmallSize, bReady ? Accept() : Muted(), bReady))->SetVerticalAlignment(VAlign_Center);
}

UWidget* UW_CoopLobby::MakeEnemyCard(const bool bEditing)
{
	using namespace RTSCoopLobbyUI;
	UVerticalBox* Lines = nullptr;
	constexpr bool bOwn = false;
	auto* const Card = MakeCard(bOwn, RTSArmy::PaletteColour(M_View.Setup.Shared.EnemyPalette), Lines);
	Lines->AddChildToVerticalBox(MakeText(LOCTEXT("Enemy", "Soviet AI"), NameSize, Bright(), true));
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	AddSetting(*Line, LOCTEXT("Difficulty", "DIFFICULTY"), EButton::SetDifficulty, 0, bEditing, WideField);
	AddSetting(*Line, LOCTEXT("Personality", "PERSONALITY"), EButton::SetPersonality, 0, bEditing,
		CommanderField);
	AddSetting(*Line, LOCTEXT("EnemyColour", "TEAM COLOUR"), EButton::SetEnemyColour, 0, bEditing, NarrowField);
	Lines->AddChildToVerticalBox(Line)->SetPadding(FMargin(0.f, LineGap, 0.f, 0.f));
	return Card;
}

TArray<FRTSCoopOption> UW_CoopLobby::FreeColours(const ERTSCoopButton Kind, const uint8 Seat) const
{
	const auto& Setup = M_View.Setup;
	TArray<uint8> Taken;
	if (Kind == ERTSCoopButton::SetEnemyColour)
	{
		Taken = {Setup.Host.Choices.Palette, Setup.Guest.Choices.Palette};
	}
	else
	{
		// Both players need a real colour; only the enemy may keep its camo (colour zero).
		const uint8 OtherSeat = Seat == RTSLobby::Host ? RTSLobby::Guest : RTSLobby::Host;
		Taken = {0, Setup.Shared.EnemyPalette, Setup.Row(OtherSeat).Choices.Palette};
	}
	TArray<FRTSCoopOption> Result;
	const auto Colours = FactionTeamColorPickerLayout::GetTeamColorOptions();
	for (int32 Index = 0; Index < Colours.Num() && Index <= RTSLobby::LastColour; ++Index)
	{
		if (not Taken.Contains(uint8(Index)))
		{
			Result.Add({Index, Colours[Index].Name, FText(), Colours[Index].Color});
		}
	}
	return Result;
}

TArray<FRTSCoopOption> UW_CoopLobby::Options(const ERTSCoopButton Kind, const uint8 Seat) const
{
	using namespace RTSCoopLobbyUI;
	TArray<FRTSCoopOption> Result;
	switch (Kind)
	{
	case EButton::SetColour:
	case EButton::SetEnemyColour:
		return FreeColours(Kind, Seat);
	case EButton::SetDifficulty:
		for (int32 Value = 0; Value <= int32(ERTSGameDifficulty::Ironman); ++Value)
		{
			Result.Add({Value, DifficultyName(ERTSGameDifficulty(Value))});
		}
		break;
	case EButton::SetPersonality:
		for (int32 Value = 0; Value <= int32(ESkirmishPersonality::Steamroller); ++Value)
		{
			const auto Personality = ESkirmishPersonality(Value);
			Result.Add({Value, SkirmishSetup::GetPersonalityName(Personality),
				SkirmishSetup::GetPersonalityDescription(Personality)});
		}
		break;
	default:
		return ArmyOptions(Kind);
	}
	return Result;
}

int32 UW_CoopLobby::Chosen(const ERTSCoopButton Kind, const uint8 Seat) const
{
	using namespace RTSCoopLobbyUI;
	const auto& Shared = M_View.Setup.Shared;
	const auto& Choices = M_View.Setup.Row(Seat).Choices;
	switch (Kind)
	{
	case EButton::SetColour: return Choices.Palette;
	case EButton::SetFaction: return int32(Choices.Faction);
	case EButton::SetCommander: return int32(Choices.Commander);
	case EButton::SetSupport: return int32(Choices.Support);
	case EButton::SetEnemyColour: return Shared.EnemyPalette;
	case EButton::SetDifficulty: return int32(Shared.Difficulty);
	case EButton::SetPersonality: return int32(Shared.Personality);
	default: return INDEX_NONE;
	}
}

void UW_CoopLobby::Act(const ERTSCoopButton Action, const int32 Value, uint8)
{
	using namespace RTSCoopLobbyUI;
	auto* const Service = Lobby();
	if (not Service)
	{
		return;
	}
	if (Action == EButton::Leave)
	{
		Service->Leave(TEXT("Left lobby"));
		return;
	}
	if (Action == EButton::OpenProfile)
	{
		UW_LobbyProfile::Show(GetOwningPlayer(), this);
		return;
	}
	if (TryChangeProfile(Action, Value))
	{
		Service->Error(FString());
		return;
	}
	auto* const Player = Cast<ARTSCoopLobbyPlayerController>(GetOwningPlayer());
	if (not IsValid(Player))
	{
		return;
	}
	const auto Kind = Action == EButton::Ready ? ERTSLobbyAction::SetReady
		: Action == EButton::Start ? ERTSLobbyAction::Start
		: ERTSLobbyAction::EditShared;
	auto Input = M_View.Request(M_Seat, Kind);
	switch (Action)
	{
	case EButton::SetDifficulty: Input.Shared.Difficulty = ERTSGameDifficulty(Value); break;
	case EButton::SetPersonality: Input.Shared.Personality = ESkirmishPersonality(Value); break;
	case EButton::SetEnemyColour: Input.Shared.EnemyPalette = uint8(Value); break;
	case EButton::Ready:
	case EButton::Start: break;
	default: return;
	}
	Service->Error(FString());
	Player->ServerRequest(Input);
}

#undef LOCTEXT_NAMESPACE
