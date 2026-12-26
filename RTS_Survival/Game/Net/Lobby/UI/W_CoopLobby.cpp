#include "W_CoopLobby.h"
#include "../RTSCoopLobby.h"
#include "../Online/RTSLanAddress.h"
#include "Components/ScrollBox.h"
#include "UObject/UObjectArray.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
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
	constexpr float ListHeight = 376.f;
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
	// As many as fit under the commander and colour columns.
	constexpr int32 MaxThumbs = 8;
	constexpr float ThumbGap = 4.f;
	const FVector2D ThumbSize(56.f, 38.f);
	constexpr float EnergySize = 24.f;
	constexpr float LineGap = 8.f;
	constexpr float CardGap = 12.f;
	constexpr int32 NameSize = 18;
	constexpr int32 TextSize = 16;
	constexpr int32 SmallSize = 14;
	const FMargin ListingPadding(24.f, 8.f, 12.f, 8.f);
	// High enough for the drawn top and bottom edge of the row plate, 28 units each.
	const FMargin VotePadding(16.f, 10.f, 24.f, 10.f);
	const FMargin VotePickPadding(12.f, 4.f, 16.f, 4.f);
	constexpr float TickPlate = 32.f;
	// Leaves the rim of the plate free and keeps the shape of T_CoopCheck.
	const FMargin TickInset(5.f, 6.5f);
	const FLinearColor BlankFill(0.008f, 0.009f, 0.01f, 1.f);
	constexpr auto PreviewPath = TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/T_CoopPreview");
	constexpr auto ParisPreviewPath = TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Paris/T_CoopPreview");

	static void LoadPreview(const FString& Path, FSlateBrush& Brush)
	{
		if (FPackageName::DoesPackageExist(Path))
		{
			Brush.SetResourceObject(LoadObject<UTexture2D>(nullptr, *(Path + TEXT(".T_CoopPreview"))));
		}
	}

	static FText DifficultyName(const ERTSGameDifficulty Difficulty)
	{
		return Difficulty == ERTSGameDifficulty::NewToRTS ? LOCTEXT("NewToRTS", "New to RTS")
			: StaticEnum<ERTSGameDifficulty>()->GetDisplayNameTextByValue(int64(Difficulty));
	}

	// The button carries one int32. A widget serial survives ping updates and changes even if GC reuses its index.
	using FPingCells = TMap<FGuid, TObjectPtr<UTextBlock>>;

	void BindRows(FPingCells& Cells, const TArray<FRTSLobbyListing>& Listings,
		TFunctionRef<UTextBlock*(const FRTSLobbyListing&)> MakePing)
	{
		Cells.Reset();
		for (const auto& Entry : Listings)
		{
			Cells.Add(Entry.Handle, MakePing(Entry));
		}
	}

	// What the seat reads beside the vote on the cinematics.
	FText FilmVoteText(const FRTSLobbyView& View, const uint8 Seat)
	{
		constexpr uint8 BothSeats = RTSLobby::Host | RTSLobby::Guest;
		if (View.SkipFilms == BothSeats)
		{
			return LOCTEXT("FilmsSkipped", "Both players want to instantly skip all cinematics.");
		}
		if (View.SkipFilms == 0 || View.Present != BothSeats)
		{
			return LOCTEXT("FilmsNeedBoth", "Both players must choose this.");
		}
		const FText OtherName = FText::FromString(Seat == RTSLobby::Host ? View.GuestName : View.HostName);
		return View.SkipFilms == Seat
			? FText::Format(LOCTEXT("FilmsWaiting", "Waiting for {0} to agree."), OtherName)
			: FText::Format(LOCTEXT("FilmsAsked", "{0} wants to skip all cinematics."), OtherName);
	}

	int32 RowSerial(const UTextBlock& Cell)
	{
		return GUObjectArray.AllocateSerialNumber(GUObjectArray.ObjectToIndex(&Cell));
	}

	FGuid ResolveRow(const FPingCells& Cells, const int32 Serial)
	{
		for (const auto& Pair : Cells)
		{
			if (IsValid(Pair.Value) && RowSerial(*Pair.Value) == Serial)
			{
				return Pair.Key;
			}
		}
		return FGuid();
	}

	static TMap<FString, FText> MakeReasons()
	{
		const FText HostFailed = LOCTEXT("HostFailed", "Could not open a lobby. Is another game already hosting on this PC?");
		const FText SearchFailed = LOCTEXT("SearchUnavailable",
			"Network search unavailable - join by address, or restart the game");
		const FText JoinFailed = LOCTEXT("JoinFailed", "Could not reach that lobby.");
		const FText Closed = LOCTEXT("Closed", "That lobby is full or already starting.");
		const FText HostLeft = LOCTEXT("HostLeft", "The host left or the connection was lost.");
		const FText Version = LOCTEXT("Version", "Host runs a different game version.");
		return {
			{TEXT("InvalidAddress"), LOCTEXT("BadAddress", "Enter an IPv4 address or PC name, optionally followed by :port.")},
			{TEXT("LobbyGone"), LOCTEXT("Gone", "That lobby is no longer available. Choose another lobby.")},
			{TEXT("Missing Coop_Lobby"), LOCTEXT("NoLobbyMap", "The lobby map is missing from this install.")},
			{TEXT("Session provider unavailable"), LOCTEXT("NoProvider", "LAN play is not available in this build.")},
			{TEXT("ListenFailed"), HostFailed}, {TEXT("CreateFailed"), HostFailed}, {TEXT("ListingFailed"), HostFailed},
			{TEXT("SearchFailed"), SearchFailed}, {TEXT("SearchTimeout"), SearchFailed},
			{TEXT("JoinFailed"), JoinFailed}, {TEXT("TravelFailed"), JoinFailed}, {TEXT("LobbyLost"), JoinFailed},
			{TEXT("LobbyClosedOrIncompatible"), Closed}, {TEXT("SeatReserved"), Closed},
			{TEXT("HostLeft"), HostLeft}, {TEXT("HostLeftOrConnectionLost"), HostLeft},
			{TEXT("Protocol"), Version}, {TEXT("SetupHash"), Version},
			{TEXT("Host unavailable. Choose Rejoin when a return window opens."),
				LOCTEXT("HostSilent", "The host does not answer. Choose Rejoin once they host the match again.")},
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
	Browser->M_Address = RTSLan::LastAddress();
	// The Berlin smoke driver owns its own Refresh/Join sequence.
	Browser->bM_AutoSearch = RTSLobby::RunTag().IsEmpty();
	Browser->M_HiddenMenus.Hide(*Browser);
	Display(Player, Browser);
	if (auto* const Service = Browser->Lobby(); Service && Browser->bM_AutoSearch)
	{
		Service->AutoSearch(FPlatformTime::Seconds());
	}
	if (RTSPlayerName::Saved().IsEmpty())
	{
		Browser->AskForName();
	}
}

void UW_CoopBrowser::NativeDestruct()
{
	bM_AutoSearch = false;
	RTSLan::RememberAddress(M_Address);
	M_HiddenMenus.Restore();
	Super::NativeDestruct();
}

FText UW_CoopBrowser::Subtitle() const
{
	return LOCTEXT("BrowserTitle", "LAN GAMES");
}

bool UW_CoopBrowser::FollowsLobby() const
{
	const auto* const Service = Lobby();
	return not bM_Browsing || not Service || not Service->Browsing() || Service->Status() != M_DisplayedStatus;
}

void UW_CoopBrowser::Populate(URTSLobbyService& Service)
{
	using namespace RTSCoopLobbyUI;
	bM_Browsing = Service.Browsing();
	M_DisplayedStatus = Service.Status();
	AddNameLine(bM_Browsing);
	UVerticalBox* Body = nullptr;
	M_Content->AddChildToVerticalBox(MakePanel(LOCTEXT("OpenLobbies", "OPEN LOBBIES"), FText(),
		PanelSize(BrowserGaps, BrowserTurns), Body));
	AddColumnCaptions(*Body);

	// A fixed height, so the buttons below do not jump when results arrive.
	auto* const Area = WidgetTree->ConstructWidget<USizeBox>();
	Area->SetHeightOverride(ListHeight);
	M_PingCells.Reset();
	M_DisplayedNames.Reset();
	M_ListPanel = WidgetTree->ConstructWidget<UVerticalBox>();
	Area->SetContent(M_ListPanel);
	Body->AddChildToVerticalBox(Area);
	UpdateListings(Service);
	AddAddressLine(*Body, bM_Browsing);
	AddBrowserFooter(Service, bM_Browsing);
}

bool UW_CoopBrowser::GetIsValidListPanel() const
{
	if (IsValid(M_ListPanel))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, TEXT("M_ListPanel"), TEXT("GetIsValidListPanel"), this);
	return false;
}

bool UW_CoopBrowser::UpdateExistingRows(const TArray<FRTSLobbyListing>& Listings) const
{
	if (Listings.IsEmpty() || Listings.Num() != M_PingCells.Num())
	{
		return false;
	}
	for (const auto& Entry : Listings)
	{
		const auto Cell = M_PingCells.FindRef(Entry.Handle);
		if (not IsValid(Cell) || M_DisplayedNames.FindRef(Entry.Handle) != Entry.Name)
		{
			return false;
		}
		Cell->SetText(FText::Format(LOCTEXT("Ping", "{0} ms"), Entry.Latency));
	}
	return true;
}

void UW_CoopBrowser::UpdateListings(const URTSLobbyService& Service)
{
	if (not GetIsValidListPanel())
	{
		return;
	}
	M_SearchRevision = Service.SearchRevision();
	const auto& Listings = Service.Listings();
	if (UpdateExistingRows(Listings))
	{
		return;
	}
	auto* const Previous = Cast<UScrollBox>(M_ListPanel->GetChildAt(0));
	const float Offset = Previous ? Previous->GetScrollOffset() : 0.f;
	RTSCoopLobbyUI::BindRows(M_PingCells, Listings, [this](const FRTSLobbyListing& Entry)
	{
		return MakeText(FText::Format(LOCTEXT("Ping", "{0} ms"), Entry.Latency), RTSCoopLobbyUI::TextSize, Bright());
	});
	M_DisplayedNames.Reset();
	M_ListPanel->ClearChildren();
	if (Listings.IsEmpty())
	{
		AddHint(*M_ListPanel, Service.State());
		return;
	}
	auto* const Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	M_ListPanel->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	auto* const List = WidgetTree->ConstructWidget<UVerticalBox>();
	Scroll->AddChild(List);
	Scroll->SetScrollOffset(Offset);
	for (const auto& Entry : Listings)
	{
		const auto Ping = M_PingCells.FindRef(Entry.Handle);
		if (IsValid(Ping))
		{
			AddListing(*List, Entry, RTSCoopLobbyUI::RowSerial(*Ping), bM_Browsing);
		}
	}
}

void UW_CoopBrowser::NativeTick(const FGeometry& Geometry, const float Delta)
{
	Super::NativeTick(Geometry, Delta);
	if (auto* const Service = Lobby(); Service && Service->Browsing() && IsVisible() && IsInViewport())
	{
		if (bM_AutoSearch)
		{
			Service->AutoSearch(FPlatformTime::Seconds());
		}
		if (M_SearchRevision != Service->SearchRevision())
		{
			UpdateListings(*Service);
		}
	}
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

static UEditableTextBox* MakeLobbyField(UWidgetTree& Tree, const FRTSSteelSkin& Skin, const FName BaseName)
{
	using namespace RTSCoopLobbyUI;
	const FMargin TextPadding(16.f, 8.f);
	auto* const Field = Tree.ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(),
		MakeUniqueObjectName(&Tree, UEditableTextBox::StaticClass(), BaseName));
	FTextBlockStyle Letters;
	Letters.SetFont(FCoreStyle::GetDefaultFontStyle("Bold", NameSize));
	Letters.SetColorAndOpacity(Skin.Bright());
	auto& Look = Field->WidgetStyle;
	Look.SetTextStyle(Letters);
	Look.SetBackgroundImageNormal(RTSSteel::SliceBrush(Skin.Field));
	Look.SetBackgroundImageHovered(RTSSteel::SliceBrush(Skin.Field));
	Look.SetBackgroundImageFocused(RTSSteel::SliceBrush(Skin.FieldFocused));
	Look.SetBackgroundColor(FLinearColor::White);
	Look.SetForegroundColor(Skin.Bright());
	Look.SetFocusedForegroundColor(Skin.Bright());
	Look.SetPadding(TextPadding);
	return Field;
}

void UW_CoopBrowser::AddAddressLine(UVerticalBox& Body, const bool bFree)
{
	using namespace RTSCoopLobbyUI;
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* const Address = MakeLobbyField(*WidgetTree, M_Skin, TEXT("CoAddress"));
	Address->SetText(FText::FromString(M_Address));
	Address->SetHintText(LOCTEXT("AddressHint", "Host IP or PC name, e.g. 192.168.1.20:7777"));
	Address->SetIsEnabled(bFree);
	Address->SetSelectAllTextWhenFocused(true);
	Address->OnTextChanged.AddUniqueDynamic(this, &UW_CoopBrowser::AddressTyped);
	Address->OnTextCommitted.AddUniqueDynamic(this, &UW_CoopBrowser::AddressCommitted);
	auto* const FieldSlot = Line->AddChildToHorizontalBox(Address);
	FieldSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	FieldSlot->SetPadding(FMargin(0.f, 0.f, LineGap, 0.f));
	Line->AddChildToHorizontalBox(MakeButton(LOCTEXT("JoinAddress", "JOIN ADDRESS"),
		EButton::JoinAddress, bFree, true, RejoinWidth));
	auto* const Bounds = WidgetTree->ConstructWidget<USizeBox>();
	Bounds->SetMaxDesiredWidth(PanelSize(BrowserGaps, BrowserTurns).X);
	Bounds->SetContent(Line);
	Body.AddChildToVerticalBox(Bounds)->SetPadding(FMargin(LineGap, LineGap, LineGap, 0.f));
}

void UW_CoopBrowser::AddressTyped(const FText& Text)
{
	M_Address = Text.ToString();
}

void UW_CoopBrowser::AddressCommitted(const FText& Text, const ETextCommit::Type Method)
{
	M_Address = Text.ToString();
	if (Method == ETextCommit::OnEnter)
	{
		Act(ERTSCoopButton::JoinAddress, INDEX_NONE, 0);
	}
}

UWidget* UW_CoopBrowser::MakeNameField()
{
	using namespace RTSCoopLobbyUI;
	M_NameBox = MakeLobbyField(*WidgetTree, M_Skin, TEXT("CoNameBox"));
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
	const auto Ping = M_PingCells.FindRef(Entry.Handle);
	if (not IsValid(Ping))
	{
		return;
	}
	auto* const Card = WidgetTree->ConstructWidget<UBorder>();
	Card->SetBrush(RTSSteel::SliceBrush(M_Skin.Row));
	Card->SetPadding(ListingPadding);
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Card->SetContent(Line);
	const auto AddCell = [this, Line](UTextBlock* const Cell, const float Width)
	{
		auto* const Box = WidgetTree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(Width);
		Cell->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		Box->SetContent(Cell);
		Line->AddChildToHorizontalBox(Box)->SetVerticalAlignment(VAlign_Center);
	};
	AddCell(MakeText(FText::FromString(Entry.Name), NameSize, Bright(), true), HostColumn);
	AddCell(MakeText(FText::FromString(Entry.Map), TextSize, Bright(), false), MapColumn);
	AddCell(MakeText(FText::AsNumber(Entry.OpenSeats), TextSize, Bright(), false), SeatColumn);
	AddCell(Ping, PingColumn);
	M_DisplayedNames.Add(Entry.Handle, Entry.Name);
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
		? LOCTEXT("SearchHint", "Searching your network for lobbies...")
		: State == ERTSLobbyState::Results
		? LOCTEXT("NoneHint", "No open lobbies found. Both PCs must be on the same network.\nNot listed? Allow the game through Windows Firewall on the host (Private networks), or join by address.")
		: LOCTEXT("IdleHint", "Choose HOST to open your own lobby.");
	auto* const Message = MakeText(Hint, RTSCoopLobbyUI::TextSize, Muted());
	Message->SetJustification(ETextJustify::Center);
	Message->SetAutoWrapText(true);
	auto* const HintSlot = List.AddChildToVerticalBox(Message);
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
	// The space between the footer buttons is too narrow for an address.
	auto* const Message = MakeText(Status, TextSize, bProblem && bFree ? Warning() : Muted(), true);
	Message->SetJustification(ETextJustify::Center);
	Message->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	auto* const StatusArea = WidgetTree->ConstructWidget<USizeBox>();
	StatusArea->SetWidthOverride(PanelSize(BrowserGaps, BrowserTurns).X);
	StatusArea->SetHeightOverride(NameFieldHeight);
	StatusArea->SetContent(Message);
	M_Content->AddChildToVerticalBox(StatusArea);
	AddFooter(FText(), false,
		{MakeButton(LOCTEXT("Back", "BACK"), EButton::Back, bFree, false, ButtonWidth),
			MakeButton(LOCTEXT("Recover", "REJOIN MATCH"), EButton::Recover, bFree, false, RejoinWidth)},
		{bCanCancel ? MakeButton(LOCTEXT("Cancel", "CANCEL"), EButton::Cancel, true, false, ButtonWidth)
				: MakeButton(LOCTEXT("Refresh", "REFRESH"), EButton::Refresh, bFree, false, ButtonWidth),
			MakeButton(LOCTEXT("Host", "HOST"), EButton::Host, bFree, true, ButtonWidth)});
}

void UW_CoopBrowser::JoinRow(URTSLobbyService& Service, const int32 Row)
{
	const FGuid Handle = RTSCoopLobbyUI::ResolveRow(M_PingCells, Row);
	if (Handle.IsValid())
	{
		Service.Join(Handle);
	}
}

void UW_CoopBrowser::Act(const ERTSCoopButton Action, const int32 Value, uint8)
{
	using namespace RTSCoopLobbyUI;
	auto* const Service = Lobby();
	const bool bForDialog = Action == EButton::AcceptName || Action == EButton::CancelName;
	// Nothing behind the dialog may react, or a player could enter a lobby without a name.
	if (not Service || HasDialog() != bForDialog || (not Service->Browsing() && Action != EButton::Cancel))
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
		Service->Cancel();
		Service->RecoverReturn();
		break;
	case EButton::Refresh:
		Service->Refresh();
		break;
	case EButton::Join:
		JoinRow(*Service, Value);
		break;
	case EButton::JoinAddress:
		Service->JoinAddress(M_Address);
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
	RTSCoopLobbyUI::LoadPreview(RTSCoopLobbyUI::PreviewPath, Widget->M_Preview);
	RTSCoopLobbyUI::LoadPreview(RTSCoopLobbyUI::ParisPreviewPath, Widget->M_ParisPreview);
	if (Player.HasAuthority() && Player.GetWorld())
	{
		Widget->M_HostAddresses = RTSLan::HostAddresses(*Player.GetWorld());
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
	const bool bContent = M_View.Setup.Shared.Installed();
	auto* const Body = WidgetTree->ConstructWidget<UHorizontalBox>();
	Body->AddChildToHorizontalBox(MakeMapPanel(bContent))->SetPadding(FMargin(0.f, 0.f, PanelGap, 0.f));
	Body->AddChildToHorizontalBox(MakePlayersPanel(bEditing));
	M_Content->AddChildToVerticalBox(Body);
	if (M_View.Setup.Shared.Map != ERTSCoopMap::Custom)
	{
		// A custom map has no films.
		AddFilmVote(bEditing);
	}

	const FText Reason = Explain(Service.Status());
	const bool bHost = M_Seat == RTSLobby::Host;
	const bool bReady = (M_View.Ready & M_Seat) != 0;
	TArray<UWidget*> Forward;
	Forward.Add(MakeButton(bReady ? LOCTEXT("Unready", "NOT READY") : LOCTEXT("Ready", "READY"), EButton::Ready,
		bEditing && bContent, not bHost, ButtonWidth));
	if (bHost)
	{
		AddHostAddresses();
		constexpr uint8 BothSeats = RTSLobby::Host | RTSLobby::Guest;
		Forward.Add(MakeButton(LOCTEXT("Start", "START"), EButton::Start,
			bEditing && bContent && M_View.Ready == BothSeats, true, ButtonWidth));
	}
	AddFooter(Reason.IsEmpty() ? WaitingFor(bContent) : Reason, not bContent || not Reason.IsEmpty(),
		{MakeButton(LOCTEXT("Leave", "LEAVE"), EButton::Leave, Service.State() != ERTSLobbyState::Leaving, false, ButtonWidth),
			MakeButton(LOCTEXT("EditProfile", "EDIT PROFILE"), EButton::OpenProfile, bEditing, false, ProfileWidth)},
		Forward);
}

void UW_CoopLobby::AddHostAddresses()
{
	using namespace RTSCoopLobbyUI;
	if (M_HostAddresses.IsEmpty())
	{
		return;
	}
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	auto* const Caption = Line->AddChildToHorizontalBox(
		MakeText(LOCTEXT("YourAddress", "Your address:"), TextSize, Bright()));
	Caption->SetVerticalAlignment(VAlign_Center);
	Caption->SetPadding(FMargin(LineGap, 0.f, CardGap, 0.f));
	auto* const Addresses = WidgetTree->ConstructWidget<UScrollBox>();
	Addresses->SetOrientation(Orient_Horizontal);
	Line->AddChildToHorizontalBox(Addresses)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	for (const FString& Address : M_HostAddresses)
	{
		auto* const Field = MakeLobbyField(*WidgetTree, M_Skin, TEXT("CoHostAddress"));
		Field->SetIsReadOnly(true);
		Field->SetSelectAllTextWhenFocused(true);
		Field->SetText(FText::FromString(Address));
		Addresses->AddChild(Field);
	}
	auto* const Area = WidgetTree->ConstructWidget<USizeBox>();
	Area->SetWidthOverride(PanelSize(MapGaps, LobbyTurns).X + PanelGap + PanelSize(PlayersGaps, LobbyTurns).X);
	Area->SetContent(Line);
	M_Content->AddChildToVerticalBox(Area)->SetPadding(FMargin(0.f, LineGap, 0.f, 0.f));
}

FSlateColor UW_CoopLobby::FilmVoteColour() const
{
	constexpr uint8 BothSeats = RTSLobby::Host | RTSLobby::Guest;
	if (M_View.SkipFilms == BothSeats)
	{
		return Accept();
	}
	// Only the other player's wish asks something of this one.
	return (M_View.SkipFilms & ~M_Seat) != 0 ? Accent() : Muted();
}

UWidget* UW_CoopLobby::MakeTick(const bool bTicked)
{
	using namespace RTSCoopLobbyUI;
	TArray<UWidget*> Layers = {Parts().MakeImage(RTSSteel::RoundedBrush(BlankFill, BlankFill)),
		Parts().MakeImage(RTSSteel::SliceBrush(M_Skin.IconFrame))};
	if (bTicked)
	{
		auto* const Inset = WidgetTree->ConstructWidget<UBorder>();
		Inset->SetBrush(RTSSteel::EmptyBrush());
		Inset->SetPadding(TickInset);
		// Without the stamped check a filled plate still tells yes from no.
		Inset->SetContent(Parts().MakeImage(IsValid(M_Skin.CheckMark) ? RTSSteel::WholeBrush(M_Skin.CheckMark)
			: RTSSteel::RoundedBrush(Accept().GetSpecifiedColor(), Accept().GetSpecifiedColor())));
		Layers.Add(Inset);
	}
	return Parts().MakeLayers(Layers, FVector2D(TickPlate, TickPlate));
}

void UW_CoopLobby::AddFilmVote(const bool bEditing)
{
	using namespace RTSCoopLobbyUI;
	auto* const Card = WidgetTree->ConstructWidget<UBorder>();
	Card->SetBrush(RTSSteel::SliceBrush(M_Skin.Row));
	Card->SetPadding(VotePadding);
	auto* const Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	Card->SetContent(Line);

	auto* const Label = WidgetTree->ConstructWidget<UHorizontalBox>();
	Label->AddChildToHorizontalBox(MakeTick((M_View.SkipFilms & M_Seat) != 0))->SetVerticalAlignment(VAlign_Center);
	auto* const LabelSlot = Label->AddChildToHorizontalBox(
		MakeText(LOCTEXT("SkipFilms", "Skip all cinematics"), TextSize, bEditing ? Bright() : Muted(), true));
	LabelSlot->SetVerticalAlignment(VAlign_Center);
	LabelSlot->SetPadding(FMargin(CardGap, 0.f, 0.f, 0.f));
	const FSlateBrush Lit = RTSSteel::SliceBrush(M_Skin.OptionHovered);
	FButtonStyle Look = RTSSteel::ButtonLook(RTSSteel::EmptyBrush(), Lit, Lit);
	Look.SetDisabled(RTSSteel::EmptyBrush());
	auto* const Pick = MakePick(EButton::SkipFilms, 0, Look, *Label, VotePickPadding);
	Pick->SetIsEnabled(bEditing);
	Line->AddChildToHorizontalBox(Pick)->SetVerticalAlignment(VAlign_Center);

	auto* const Status = MakeText(FilmVoteText(M_View, M_Seat), TextSize, FilmVoteColour());
	Status->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	auto* const StatusSlot = Line->AddChildToHorizontalBox(Status);
	StatusSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	StatusSlot->SetVerticalAlignment(VAlign_Center);
	StatusSlot->SetPadding(FMargin(CardGap, 0.f, 0.f, 0.f));
	M_Content->AddChildToVerticalBox(Card)->SetPadding(FMargin(0.f, LineGap, 0.f, 0.f));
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
	LoadCustomMaps();
	Body->AddChildToVerticalBox(Parts().MakeMapFrame(*MakePreview(bContent), GetPictureSize()))
		->SetHorizontalAlignment(HAlign_Center);
	AddMapChoice(*Body);
	auto* const About = MakeText(AboutMap(), SmallSize, Muted());
	About->SetAutoWrapText(true);
	Body->AddChildToVerticalBox(About)->SetPadding(FMargin(LineGap, CardGap, LineGap, 0.f));
	return Panel;
}

UWidget* UW_CoopLobby::MakePreview(const bool bContent)
{
	using namespace RTSCoopLobbyUI;
	const ERTSCoopMap Map = M_View.Setup.Shared.Map;
	const FSlateBrush& Preview = Map == ERTSCoopMap::Paris ? M_ParisPreview : M_Preview;
	if (Preview.GetResourceObject() && (Map == ERTSCoopMap::Berlin || Map == ERTSCoopMap::Paris))
	{
		auto* const Image = WidgetTree->ConstructWidget<UImage>();
		Image->SetBrush(Preview);
		return Image;
	}
	if (UWidget* const Custom = MakeCustomPreview())
	{
		return Custom;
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
	TArray<UWidget*> Cards = {MakeSeatCard(RTSLobby::Host, bEditing), MakeSeatCard(RTSLobby::Guest, bEditing)};
	const bool bIsHost = bEditing && M_Seat == RTSLobby::Host;
	const bool bIsSkirmish = M_View.Setup.Shared.IsSkirmish();
	if (not bIsSkirmish)
	{
		Cards.Add(MakeEnemyCard(bIsHost));
	}
	for (int32 Player = FRTSCoopSkirmish::FirstAI; bIsSkirmish && Player <= M_View.Setup.Shared.Custom.StartCount; ++Player)
	{
		Cards.Add(MakeAICard(static_cast<uint8>(Player), bIsHost));
	}
	const float Gap = bIsSkirmish ? RTSCoopLobbyUI::LineGap : RTSCoopLobbyUI::CardGap;
	for (UWidget* const Card : Cards)
	{
		Body->AddChildToVerticalBox(Card)->SetPadding(FMargin(0.f, 0.f, 0.f, Gap));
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
	Support->AddChildToHorizontalBox(MakeVariants(Seat))->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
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
	const int32 Shown = FMath::Min(Changed.Num(), MaxThumbs);
	// The name carries the count for the lobby tests; the screen shows only the pictures.
	auto* const Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),
		*FString::Printf(TEXT("CoThumbs_S%d_N%d"), Seat, Changed.Num()));
	Box->SetHeightOverride(ThumbSize.Y);
	Box->SetClipping(EWidgetClipping::ClipToBounds);
	Box->SetContent(Line);
	Column->AddChildToVerticalBox(Box);
	for (int32 Index = 0; Index < Shown; ++Index)
	{
		Line->AddChildToHorizontalBox(MakePicture(Changed[Index].Unit, Changed[Index].Variant, ThumbSize, true))
			->SetPadding(FMargin(0.f, 0.f, ThumbGap, 0.f));
	}
	if (Changed.IsEmpty())
	{
		Line->AddChildToHorizontalBox(MakeText(LOCTEXT("AllStandard", "All standard"), SmallSize, Bright()))
			->SetVerticalAlignment(VAlign_Center);
	}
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
	if (M_View.Setup.Shared.IsSkirmish())
	{
		AddSideSettings(Heading, Seat, M_Seat == RTSLobby::Host && not M_View.bLocked);
	}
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
	if (M_View.Setup.Shared.Map != ERTSCoopMap::Custom)
	{
		// A custom map brings its own.
		AddSetting(*Line, LOCTEXT("Personality", "PERSONALITY"), EButton::SetPersonality, 0, bEditing,
			CommanderField);
	}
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
	else if (Kind == ERTSCoopButton::SetAIColour)
	{
		const int32 OtherAI = Seat == FRTSCoopSkirmish::FirstAI ? RTSPlayers::MaxPlayers : FRTSCoopSkirmish::FirstAI;
		Taken = {Setup.Host.Choices.Palette, Setup.Guest.Choices.Palette};
		if (Setup.Shared.Skirmish.At(OtherAI).bPlays)
		{
			Taken.Add(Setup.Shared.AIPalette(OtherAI));
		}
	}
	else
	{
		// Both players need a real colour; only the enemy may keep its camo (colour zero).
		const uint8 OtherSeat = Seat == RTSLobby::Host ? RTSLobby::Guest : RTSLobby::Host;
		Taken = {0, Setup.Shared.AIPalette(FRTSCoopSkirmish::FirstAI), Setup.Shared.AIPalette(RTSPlayers::MaxPlayers),
			Setup.Row(OtherSeat).Choices.Palette};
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
	case EButton::SetAIColour:
		return FreeColours(Kind, Seat);
	case EButton::SetMap:
		return MapOptions();
	case EButton::SetAI:
	case EButton::SetTeam:
	case EButton::SetStart:
		return SkirmishOptions(Kind, Seat);
	case EButton::SetDifficulty:
		for (int32 Value = 0; Value <= int32(ERTSGameDifficulty::Ironman); ++Value)
		{
			Result.Add({Value, DifficultyName(ERTSGameDifficulty(Value))});
		}
		break;
	case EButton::SetPersonality:
	case EButton::SetAIPersonality:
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
	case EButton::SetMap: return ChosenMap();
	default: return SkirmishChosen(Kind, Seat);
	}
}

void UW_CoopLobby::Act(const ERTSCoopButton Action, const int32 Value, const uint8 Seat)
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
		: Action == EButton::SkipFilms ? ERTSLobbyAction::SetSkipFilms
		: ERTSLobbyAction::EditShared;
	auto Input = M_View.Request(M_Seat, Kind);
	switch (Action)
	{
	case EButton::SetDifficulty: Input.Shared.Difficulty = ERTSGameDifficulty(Value); break;
	case EButton::SetPersonality: Input.Shared.Personality = ESkirmishPersonality(Value); break;
	case EButton::SetEnemyColour: Input.Shared.EnemyPalette = uint8(Value); break;
	case EButton::SetMap: ChooseMap(Value, Input.Shared); break;
	case EButton::Ready:
	case EButton::SkipFilms:
	case EButton::Start: break;
	default:
		auto Setup = M_View.Setup;
		if (not TryChangeSkirmish(Action, Value, Seat, Setup))
		{
			return;
		}
		Input.Shared = Setup.Shared;
	}
	Service->Error(FString());
	Player->ServerRequest(Input);
}

#undef LOCTEXT_NAMESPACE
