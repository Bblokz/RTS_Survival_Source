#include "RTSLobbyService.h"
#include "Online/RTSLanAddress.h"
#include "../Resume/RTSReturnLobby.h"
#include "../Resume/RTSResumeSession.h"
#include "../Start/RTSMatchStart.h"
#include "RTSCoopLobby.h"
#include "RTSLobbySmoke.h"
#include "UI/W_CoopLobby.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/NetworkVersion.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/Game/UserSettings/LobbyProfile/RTSLobbyProfile.h"
#include "RTS_Survival/Game/UserSettings/PlayerName/RTSPlayerName.h"
#include "RTS_Survival/Skirmish/SkirmishLauncher.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

namespace RTSLobbyService
{
	constexpr double ManualSearchOnly = -1.0;

	// The saved choices as this seat can have them now.
	static FRTSCoopChoices Wanted(const FRTSLobbyView& View, const uint8 Seat)
	{
		const auto& Profile = RTSLobbyProfile::Get();
		const uint8 Other = View.Setup.Row(Seat == RTSLobby::Host ? RTSLobby::Guest : RTSLobby::Host).Choices.Palette;
		auto Result = View.Setup.Row(Seat).Choices;
		Result.Faction = Profile.Faction;
		Result.Commander = Profile.Commander;
		Result.Support = Profile.Support;
		Result.Variants = RTSLobbyProfile::Variants(Profile, Profile.Faction);
		// Camo or a colour another side has: the seat keeps its own, and the profile keeps what was chosen.
		if (Profile.Palette && Profile.Palette != Other && not View.Setup.Shared.UsesColour(Profile.Palette))
		{
			Result.Palette = Profile.Palette;
		}
		return Result;
	}
}

bool URTSLobbyService::CloseLeftMatch()
{
	if (not M_Backend || M_State != ERTSLobbyState::InMatch || not GetWorld() || Frozen(GetWorld()))
	{
		return false;
	}
	// The escape menu left the match without telling this service. Close the old session before a new one opens.
	if (Return && not bM_Host)
	{
		// Keep the seat on disk, so that Rejoin still works for a guest who left by choice.
		Return->Remove(*GetWorld());
		Return.Reset();
	}
	Leave(FString());
	return true;
}

void URTSLobbyService::Open()
{
	bM_FromSkirmish = false;
	if (CloseLeftMatch() || M_Backend || not GetWorld())
	{
		return;
	}
	Connect();
	Browser();
}

bool URTSLobbyService::HostSkirmish(const FRTSCoopShared& First, FString& OutReason)
{
	if (CloseLeftMatch())
	{
		// Pump opens the new lobby once the old session is gone.
		M_FirstShared = First;
		bM_FromSkirmish = true;
		return true;
	}
	if (M_Backend || not GetWorld())
	{
		OutReason = TEXT("CreateFailed");
		return false;
	}
	if (not Connect())
	{
		OutReason = M_Status;
		M_Status.Reset();
		return false;
	}
	M_FirstShared = First;
	Host();
	bM_FromSkirmish = M_State == ERTSLobbyState::Creating;
	if (not bM_FromSkirmish)
	{
		OutReason = M_Status;
		M_FirstShared.Reset();
		Back();
	}
	return bM_FromSkirmish;
}

bool URTSLobbyService::TakeFirstSetup(FRTSCoopShared& OutShared)
{
	const bool bHasOne = M_FirstShared.IsSet() && M_FirstShared->Legal();
	if (bHasOne)
	{
		OutShared = *M_FirstShared;
	}
	M_FirstShared.Reset();
	return bHasOne;
}

void URTSLobbyService::ShowMenuScreen(UWorld& World)
{
	if (not bM_FromSkirmish)
	{
		Browser();
		return;
	}
	if (M_FirstShared.IsSet())
	{
		Host();
		if (M_State == ERTSLobbyState::Creating)
		{
			return;
		}
	}
	const FText Notice = RTSCoopLobbyUI::Explain(M_Status);
	bM_FromSkirmish = false;
	M_FirstShared.Reset();
	Back();
	USkirmishLauncher::ReopenSkirmishSetup(&World, Notice);
}

bool URTSLobbyService::Connect()
{
	M_PreviousProtocol = FNetworkVersion::GetGameNetworkProtocolVersion();
	M_PreviousCompatible = FNetworkVersion::GetGameCompatibleNetworkProtocolVersion();
	bM_VersionSet = true;
	FNetworkVersion::SetGameNetworkProtocolVersion(FRTSNetWireSetup::CurrentProtocolVersion);
	FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(FRTSNetWireSetup::CurrentProtocolVersion);
	M_Backend = IRTSSessionBackend::MakeProvider(*GetWorld());
	if (not M_Backend)
	{
		Unbind();
		Error(TEXT("Session provider unavailable"));
		return false;
	}
	WatchMenu();
	M_Failure = GEngine->OnNetworkFailure().AddUObject(this, &URTSLobbyService::NetworkFailure);
	M_TravelFailure = GEngine->OnTravelFailure().AddUObject(this, &URTSLobbyService::TravelFailure);
	M_Pump = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &URTSLobbyService::Pump));
	if (RTSLobby::Fixture())
	{
		M_Smoke = MakeShared<FRTSLobbySmoke>();
	}
	return true;
}

void URTSLobbyService::Browser()
{
	if (not M_Smoke)
	{
		UW_CoopBrowser::Show(*GetWorld());
	}
}

void URTSLobbyService::Back()
{
	if (M_State == ERTSLobbyState::Searching)
	{
		Cancel();
	}
	if (M_State == ERTSLobbyState::Idle || M_State == ERTSLobbyState::Results)
	{
		Unbind();
		M_Backend.Reset();
		M_List.Reset();
		M_Status.Reset();
		M_State = ERTSLobbyState::Idle;
	}
}

void URTSLobbyService::WatchMenu()
{
	if (M_MenuWidgetAdded.IsValid())
	{
		return;
	}
	// On return the StartGame controller focuses its Blueprint root before the browser opens.
	// Network failure may browse there immediately, ahead of the session teardown callbacks.
	if (auto* const Viewport = UGameViewportSubsystem::Get())
	{
		M_MenuWidgetAdded = Viewport->OnWidgetAdded.AddWeakLambda(this, [this](UWidget* Widget, ULocalPlayer*)
		{
			auto* const Menu = Cast<UUserWidget>(Widget);
			static const FName MenuClass(TEXT("StartGameUI_C"));
			if (not IsValid(Menu) || Menu->GetWorld() != GetWorld() || Menu->GetClass()->GetFName() != MenuClass)
			{
				return;
			}
			Menu->SetIsFocusable(true);
		});
	}
}

void URTSLobbyService::StopWatchingMenu()
{
	if (not M_MenuWidgetAdded.IsValid())
	{
		return;
	}
	if (auto* const Viewport = GEngine ? UGameViewportSubsystem::Get() : nullptr)
	{
		Viewport->OnWidgetAdded.Remove(M_MenuWidgetAdded);
	}
	M_MenuWidgetAdded.Reset();
}

void URTSLobbyService::Unbind()
{
	StopWatchingMenu();
	M_NextSearch = 0;
	if (bM_VersionSet)
	{
		FNetworkVersion::SetGameNetworkProtocolVersion(M_PreviousProtocol);
		FNetworkVersion::SetGameCompatibleNetworkProtocolVersion(M_PreviousCompatible);
		bM_VersionSet = false;
	}
	M_Operation.Cancel();
	if (M_Backend)
	{
		M_Backend->Cancel();
	}
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(M_Failure);
		GEngine->OnTravelFailure().Remove(M_TravelFailure);
	}
	FTSTicker::GetCoreTicker().RemoveTicker(M_Pump);
	M_Pump.Reset();
}

void URTSLobbyService::Deinitialize()
{
	if (not M_Backend)
	{
		Super::Deinitialize();
		return;
	}
	Unbind();
	const auto Backend = MoveTemp(M_Backend);
	Backend->End([Backend](bool)
	{
		Backend->Destroy([](bool)
		{
		});
	});
	M_Smoke.Reset();
	ResetSetup();
	Super::Deinitialize();
}

URTSLobbyService::FCallback URTSLobbyService::Wait(void (URTSLobbyService::*Handler)(bool))
{
	const uint64 Ticket = M_Operation.Begin(FPlatformTime::Seconds());
	return [Weak = TWeakObjectPtr<URTSLobbyService>(this), Ticket, Handler](const bool bSuccess)
	{
		auto* const Service = Weak.Get();
		if (not Service || Ticket != Service->M_Operation.Generation)
		{
			return;
		}
		if (Service->M_Operation.Expired(FPlatformTime::Seconds()))
		{
			Service->Timeout();
			return;
		}
		if (Service->M_Operation.Finish(Ticket))
		{
			(Service->*Handler)(bSuccess);
		}
	};
}

void URTSLobbyService::Host()
{
	if (M_State == ERTSLobbyState::Searching)
	{
		Cancel();
	}
	if (not M_Backend || not Browsing())
	{
		return;
	}
	if (not RTSLobby::Fixture() && not FPackageName::DoesPackageExist(RTSLobby::LobbyMap))
	{
		Error(TEXT("Missing Coop_Lobby"));
		return;
	}
	M_State = ERTSLobbyState::Creating;
	M_Status = TEXT("Opening lobby");
	bM_Host = true;
	M_Deadline = FPlatformTime::Seconds() + RTSLobby::Timeout;
	M_Backend->OpenLobby(*GetWorld());
}

void URTSLobbyService::Enter(ARTSCoopLobbyPlayerController& Player)
{
	if (not M_Backend || Player.GetWorld() != GetWorld())
	{
		return;
	}
	M_Deadline = 0;
	M_List.Reset();
	M_Status.Reset();
	if (bM_Host && M_State == ERTSLobbyState::Creating)
	{
		const auto* const State = GetWorld()->GetGameState<ARTSCoopLobbyGameState>();
		if (not State || State->View.Present != RTSLobby::Host || GetWorld()->GetNetMode() != NM_ListenServer)
		{
			Leave(TEXT("ListenFailed"));
			return;
		}
		M_Backend->Create(State->View, Wait(&URTSLobbyService::Created));
	}
	else if (not bM_Host && M_State == ERTSLobbyState::Joining)
	{
		M_State = ERTSLobbyState::Lobby;
	}
	if (not M_Smoke)
	{
		UW_CoopLobby::Show(Player);
	}
	if (not RTSLobby::Fixture() && RTSLobby::RunTag().IsEmpty())
	{
		SendProfile();
	}
}

void URTSLobbyService::Created(const bool bSuccess)
{
	if (not bSuccess)
	{
		Leave(TEXT("CreateFailed"));
		return;
	}
	M_State = ERTSLobbyState::Lobby;
	if (M_Smoke)
	{
		M_Smoke->Listening();
	}
}

bool URTSLobbyService::Browsing() const
{
	return M_State == ERTSLobbyState::Idle || M_State == ERTSLobbyState::Results || M_State == ERTSLobbyState::Searching;
}

void URTSLobbyService::AutoSearch(const double Now)
{
	if (M_Backend && Browsing() && not bM_Host && M_State != ERTSLobbyState::Searching
		&& not M_Operation.Deadline && M_NextSearch != RTSLobbyService::ManualSearchOnly && Now >= M_NextSearch)
	{
		Search(Now);
	}
}

void URTSLobbyService::Refresh()
{
	if (not M_Backend || not Browsing())
	{
		return;
	}
	if (M_State == ERTSLobbyState::Searching)
	{
		Cancel();
	}
	M_Status.Reset();
	Search(FPlatformTime::Seconds());
}

void URTSLobbyService::Search(const double Now)
{
	constexpr double SearchIntervalSeconds = 4.0;
	M_NextSearch = Now + SearchIntervalSeconds;
	M_State = ERTSLobbyState::Searching;
	M_Backend->Find(Wait(&URTSLobbyService::Found));
}

void URTSLobbyService::Found(const bool bSuccess)
{
	M_State = ERTSLobbyState::Results;
	++M_SearchRevision;
	if (not bSuccess)
	{
		M_NextSearch = RTSLobbyService::ManualSearchOnly;
		Error(TEXT("SearchFailed"));
		return;
	}
	M_List = M_Backend->Results();
	// Keep a refusal visible across automatic refreshes until the player takes another action.
	if (M_Status.IsEmpty() || M_Status == TEXT("SearchFailed") || M_Status == TEXT("SearchTimeout")
		|| M_Status == TEXT("Left lobby") || M_Status == TEXT("Cancelled"))
	{
		M_Status.Reset();
	}
}

void URTSLobbyService::Join(const FGuid Handle)
{
	if (not M_Backend || not Browsing())
	{
		return;
	}
	if (not M_List.ContainsByPredicate([Handle](const FRTSLobbyListing& Listing)
	{
		return Listing.Handle == Handle && Listing.bCompatible && Listing.OpenSeats > 0;
	}))
	{
		Error(TEXT("LobbyGone"));
		return;
	}
	if (M_State == ERTSLobbyState::Searching)
	{
		Cancel();
	}
	M_State = ERTSLobbyState::Joining;
	M_Status = TEXT("Joining");
	M_Backend->Join(Handle, Wait(&URTSLobbyService::Joined));
}

void URTSLobbyService::JoinAddress(const FString& Address)
{
	if (not M_Backend || not Browsing())
	{
		return;
	}
	const FString Route = RTSLan::ParseAddress(Address);
	if (Route.IsEmpty())
	{
		Error(TEXT("InvalidAddress"));
		return;
	}
	if (M_State == ERTSLobbyState::Searching)
	{
		Cancel();
	}
	RTSLan::RememberAddress(Address);
	M_DirectRoute = Route;
	M_State = ERTSLobbyState::Joining;
	M_Status = TEXT("Joining");
	Joined(true);
}

void URTSLobbyService::Joined(const bool bSuccess)
{
	const FString Name = RTSLobby::Fixture() ? FString() : RTSPlayerName::Saved();
	if (not bSuccess || not GetWorld() || not M_Backend->Reconnect(*GetWorld(), Name, M_DirectRoute))
	{
		Leave(TEXT("JoinFailed"));
		return;
	}
	M_Deadline = FPlatformTime::Seconds() + RTSLobby::Timeout;
}

void URTSLobbyService::Publish(const FRTSLobbyView& View)
{
	if (not M_Backend || not bM_Host || M_State != ERTSLobbyState::Lobby)
	{
		return;
	}
	if (M_Operation.Deadline)
	{
		bM_UpdatePending = true;
		return;
	}
	if (View.bLocked)
	{
		M_State = ERTSLobbyState::Locking;
		M_Deadline = FPlatformTime::Seconds() + RTSLobby::Timeout;
	}
	M_Backend->Update(View, Wait(&URTSLobbyService::Updated));
}

void URTSLobbyService::Updated(const bool bSuccess)
{
	auto* const Mode = GetWorld()->GetAuthGameMode<ARTSCoopLobbyGameMode>();
	if (not Mode || (not bSuccess && M_State != ERTSLobbyState::Locking))
	{
		Leave(TEXT("ListingFailed"));
		return;
	}
	if (not bSuccess)
	{
		Mode->Abort(TEXT("CloseFailed"));
		return;
	}
	if (bM_UpdatePending)
	{
		bM_UpdatePending = false;
		Publish(Mode->GetGameState<ARTSCoopLobbyGameState>()->View);
		return;
	}
	if (M_State == ERTSLobbyState::Locking)
	{
		Mode->Freeze();
	}
}

bool URTSLobbyService::Cache(const FRTSCoopMatchSetup& Setup, const uint32 Revision, const FString& Hash)
{
	if ((M_State != ERTSLobbyState::Locking && M_State != ERTSLobbyState::Lobby)
		|| not Setup.Hash().Equals(Hash, ESearchCase::CaseSensitive) || not Setup.HasContent())
	{
		return false;
	}
	M_State = ERTSLobbyState::Locking;
	M_Setup = Setup;
	M_Revision = Revision;
	M_Bytes = Setup.Bytes();
	M_Hash = Hash;
	if (not bM_Host)
	{
		M_Deadline = FPlatformTime::Seconds() + RTSLobby::Timeout;
	}
	if (M_Smoke)
	{
		M_Smoke->Row(TEXT("Channels"), TEXT("0"), LexToString(M_Smoke->Channels()));
		M_Smoke->Row(TEXT("FrozenHash"), Hash, Hash);
	}
	return true;
}

bool URTSLobbyService::Grant(const FGuid Match, const uint8 Seat, const FString& Hash, const FGuid Handle)
{
	if (M_State != ERTSLobbyState::Locking || not M_Setup || M_Setup->MatchNonce != Match
		|| M_Hash != Hash || Seat != (bM_Host ? RTSLobby::Host : RTSLobby::Guest)
		|| not Handle.IsValid() || M_Handle.IsValid())
	{
		return false;
	}
	M_Handle = Handle;
	if (M_Smoke)
	{
		M_Smoke->Row(TEXT("Grant"), LexToString(int32(Seat)), LexToString(int32(Seat)));
	}
	return true;
}

void URTSLobbyService::Start()
{
	if (M_State == ERTSLobbyState::Locking && bM_Host && M_Lock.Receipts == 3 && not M_Operation.Deadline)
	{
		M_Backend->Start(Wait(&URTSLobbyService::Started));
	}
}

void URTSLobbyService::Started(const bool bSuccess)
{
	auto* const Mode = GetWorld()->GetAuthGameMode<ARTSCoopLobbyGameMode>();
	if (not Mode)
	{
		Leave(TEXT("LobbyLost"));
		return;
	}
	if (not bSuccess || not Mode->Full() || not M_Setup || M_Lock.Receipts != 3)
	{
		Mode->Abort(TEXT("StartFailed"));
		return;
	}
	BeginTravel();
	if (M_Smoke)
	{
		M_Smoke->Row(TEXT("Travel"), TEXT("1"), TEXT("1"));
	}
	if (not M_Backend->Travel(*GetWorld(), *M_Setup))
	{
		Leave(TEXT("TravelFailed"));
	}
}

bool URTSLobbyService::IsMatchTravel(const FString& URL) const
{
	return M_Backend && M_Backend->IsMatchTravel(URL);
}

bool URTSLobbyService::Compatible(const FString& Options, const FGuid Lobby) const
{
	return M_Backend && M_Backend->Compatible(Options, Lobby);
}

FString URTSLobbyService::LoginProof(const FString& Challenge) const
{
	if (Return && Return->bRetrying && not bM_Host)
	{
		return Return->Proof(Challenge);
	}
	return M_Backend && not bM_Host && (M_State == ERTSLobbyState::Locking || M_State == ERTSLobbyState::Travelling)
		? M_Backend->LoginOptions(M_Handle, M_Hash, Challenge) : FString();
}

bool URTSLobbyService::Admit(const FString& Options, const UNetConnection* Connection, const bool bConsume)
{
	if (not bM_Host || not M_Backend || M_State != ERTSLobbyState::Travelling || not M_Setup || M_Lock.Receipts != 3
		|| not M_Lock.GuestGrant.IsValid() || M_Lock.HostGrant.IsValid() || M_Setup->Hash() != M_Hash
		|| not GetWorld() || bConsume != (Connection != nullptr)
		|| not M_Backend->Authorize(*GetWorld(), Options, Connection, M_Lock.GuestGrant, M_Hash))
	{
		return false;
	}
	return not bConsume || M_Lock.Consume(RTSLobby::Guest, M_Lock.GuestGrant);
}

void URTSLobbyService::GuestTravel()
{
	if (bM_Host || M_State != ERTSLobbyState::Locking || not M_Handle.IsValid())
	{
		return;
	}
	BeginTravel();
}

void URTSLobbyService::BeginTravel()
{
	constexpr double LoadSeconds = 300;
	M_State = ERTSLobbyState::Travelling;
	M_Deadline = FPlatformTime::Seconds() + LoadSeconds;
}

void URTSLobbyService::Unlock(const FString& Reason)
{
	if (not M_Backend || M_State == ERTSLobbyState::Leaving)
	{
		return;
	}
	M_Operation.Cancel();
	M_Backend->Cancel();
	ResetSetup();
	M_State = ERTSLobbyState::Lobby;
	Error(Reason);
}

void URTSLobbyService::ResetSetup()
{
	ClearReturn();
	M_Lock = FRTSLobbyLock();
	M_Setup.Reset();
	M_Hash.Reset();
	M_Handle.Invalidate();
	M_Bytes.Reset();
	M_Revision = 0;
	bM_ProfilePending = false;
	M_Deadline = 0;
	bM_UpdatePending = false;
}

void URTSLobbyService::Cancel()
{
	if (M_State == ERTSLobbyState::Searching)
	{
		M_Operation.Cancel();
		M_Backend->Cancel();
		M_State = M_List.IsEmpty() ? ERTSLobbyState::Idle : ERTSLobbyState::Results;
		return;
	}
	if (M_State == ERTSLobbyState::Creating || M_State == ERTSLobbyState::Joining)
	{
		Leave(TEXT("Cancelled"));
	}
}

void URTSLobbyService::Leave(const FString& Reason)
{
	if (not M_Backend || M_State == ERTSLobbyState::Leaving)
	{
		return;
	}
	M_State = ERTSLobbyState::Leaving;
	M_FirstShared.Reset();
	WatchMenu();
	ClearReturn();
	Error(Reason);
	M_Operation.Cancel();
	M_Backend->Cancel();
	ResetSetup();
	auto* const World = GetWorld();
	if (auto* const Mode = World ? World->GetAuthGameMode<ARTSCoopLobbyGameMode>() : nullptr)
	{
		Mode->Close();
	}
	if (not M_Pump.IsValid())
	{
		M_Pump = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &URTSLobbyService::Pump));
	}
	M_Backend->End(Wait(&URTSLobbyService::Ended));
}

void URTSLobbyService::Ended(bool)
{
	bM_Destroying = true;
	M_Backend->Destroy(Wait(&URTSLobbyService::Destroyed));
}

void URTSLobbyService::Destroyed(const bool bSuccess)
{
	bM_Destroying = false;
	M_DirectRoute.Reset();
	if (M_NextSearch != RTSLobbyService::ManualSearchOnly)
	{
		M_NextSearch = 0;
	}
	bM_Host = false;
	M_List.Reset();
	if (not bSuccess)
	{
		Error(TEXT("DestroyFailed"));
	}
	bM_TravelPending = true;
}

void URTSLobbyService::SendProfile()
{
	bM_ProfilePending = true;
	M_ProfileRevision.Reset();
}

bool URTSLobbyService::ProfileRefused(const FString& Reason)
{
	if (not bM_ProfilePending)
	{
		return false;
	}
	// The newer view that caused these two is on its way and is answered by SubmitProfile.
	bM_ProfilePending = Reason == TEXT("Stale") || Reason == TEXT("Colour");
	return bM_ProfilePending;
}

void URTSLobbyService::SubmitProfile(UWorld& World)
{
	const auto* const State = World.GetGameState<ARTSCoopLobbyGameState>();
	auto* const Player = Cast<ARTSCoopLobbyPlayerController>(World.GetFirstPlayerController());
	const uint8 Seat = IsValid(Player) ? Player->Seat() : 0;
	if (not bM_ProfilePending || M_State != ERTSLobbyState::Lobby || not IsValid(State) || not Seat
		|| not (State->View.Present & Seat) || State->View.bLocked)
	{
		return;
	}
	auto Input = State->View.Request(Seat, ERTSLobbyAction::EditSelf);
	Input.Self = RTSLobbyService::Wanted(State->View, Seat);
	if (Input.Self == State->View.Setup.Row(Seat).Choices)
	{
		bM_ProfilePending = false;
		UE_LOG(LogTemp, Display, TEXT("RTS_LOBBY_PROFILE in seat %d: faction=%d commander=%d palette=%d variants=%d"),
			int32(Seat), int32(Input.Self.Faction), int32(Input.Self.Commander), int32(Input.Self.Palette),
			Input.Self.Variants.Num());
		return;
	}
	if (M_ProfileRevision == Input.Revision)
	{
		return;
	}
	M_ProfileRevision = Input.Revision;
	Player->ServerRequest(Input);
}

void URTSLobbyService::WatchFilmVotes(const UWorld& World)
{
	const auto* const State = World.GetGameState<ARTSCoopLobbyGameState>();
	if (not IsValid(State))
	{
		// Between two lobbies nobody has voted.
		M_FilmVotes = 0;
		return;
	}
	if (M_FilmVotes == State->View.SkipFilms)
	{
		return;
	}
	M_FilmVotes = State->View.SkipFilms;
	UE_LOG(LogTemp, Display, TEXT("RTS_LOBBY skip_films votes=%d"), int32(M_FilmVotes));
}

void URTSLobbyService::VoteFromCommandLine(UWorld& World)
{
#if RTS_WITH_MAP_TESTS
	// The scripted lobby fixture counts revisions, and its match has no films.
	static const bool bBoth = FParse::Param(FCommandLine::Get(), TEXT("CoopSkipFilms"));
	// One vote alone: the other player is told, and the films still play.
	static const bool bHostOnly = FParse::Param(FCommandLine::Get(), TEXT("CoopSkipFilmsHost"));
	if (not (bBoth || bHostOnly) || RTSLobby::Fixture() || M_State != ERTSLobbyState::Lobby)
	{
		return;
	}
	const auto* const State = World.GetGameState<ARTSCoopLobbyGameState>();
	auto* const Player = Cast<ARTSCoopLobbyPlayerController>(World.GetFirstPlayerController());
	const uint8 Seat = IsValid(Player) ? Player->Seat() : 0;
	if (not IsValid(State) || not (State->View.Present & Seat) || State->View.bLocked || (not bBoth && Seat != RTSLobby::Host)
		|| M_VotedLobby == State->View.Lobby)
	{
		return;
	}
	M_VotedLobby = State->View.Lobby;
	auto Input = State->View.Request(Seat, ERTSLobbyAction::SetSkipFilms);
	Input.bSkipFilms = true;
	Player->ServerRequest(Input);
#endif
}

void URTSLobbyService::Error(const FString& Reason)
{
	M_Status = Reason;
}

FString URTSLobbyService::JoinFailure(const FString& Message) const
{
	if (Message == TEXT("LobbyVersion") || Message == TEXT("Protocol")
		|| Message == NSLOCTEXT("Engine", "ClientOutdated", "The match you are trying to join is running an incompatible version of the game.  Please try upgrading your game version.").ToString())
	{
		return TEXT("Protocol");
	}
	if (Message == TEXT("LobbyClosedOrIncompatible") || Message == TEXT("SeatReserved")
		|| Message == TEXT("MatchRunning") || Message == TEXT("Reservation"))
	{
		return TEXT("SeatReserved");
	}
	if (M_DirectRoute.IsEmpty())
	{
		return TEXT("JoinFailed");
	}
	FString Address = M_DirectRoute;
	Address.RemoveFromStart(RTSLan::TravelPrefix);
	return TEXT("No co-op host answered at ") + Address;
}

void URTSLobbyService::NetworkFailure(UWorld* World, UNetDriver*, const ENetworkFailure::Type Type, const FString& Message)
{
	if ((World && World->GetGameInstance() != GetGameInstance()) || M_State == ERTSLobbyState::Leaving
		|| M_State == ERTSLobbyState::Idle || M_State == ERTSLobbyState::Results || M_State == ERTSLobbyState::Searching)
	{
		return;
	}
	if (bM_Host && (M_State == ERTSLobbyState::Lobby || M_State == ERTSLobbyState::Locking
		|| M_State == ERTSLobbyState::InMatch))
	{
		return;
	}
	const bool bVersion = Type == ENetworkFailure::OutdatedClient || Type == ENetworkFailure::OutdatedServer;
	if (M_State == ERTSLobbyState::Joining)
	{
		Leave(bVersion ? FString(TEXT("Protocol")) : JoinFailure(Message));
		return;
	}
	// The host can also drop only this player, for example after too much unsent data, and play on. Only its own closing
	// text ends the match. A host in another language is caught by the first unanswered return instead.
	const bool bClosingText = Message == NSLOCTEXT("NetworkErrors", "HostClosedConnection", "Host closed the connection.").ToString();
	// These answers come from a lobby, never from a match: the host has left the old match and opened a new game.
	const bool bNewLobby = Message == TEXT("LobbyClosedOrIncompatible") || Message == TEXT("LobbyVersion");
	const bool bHostClosed = M_State == ERTSLobbyState::InMatch && Return
		&& (bNewLobby || (bClosingText && Type == ENetworkFailure::FailureReceived && Return->ClosedByHost()))
		&& not FRTSResumeSession::InDebrief(FRTSMatchStart::Find(GetWorld()));
	if (bHostClosed)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_RETURN stop: the host closed the match"));
	}
	if (not bVersion && not bHostClosed && RetryReturn())
	{
		return;
	}
	Leave(bVersion ? TEXT("Protocol") : TEXT("HostLeftOrConnectionLost"));
}

void URTSLobbyService::TravelFailure(UWorld* World, ETravelFailure::Type, const FString& Message)
{
	if (World && World->GetGameInstance() == GetGameInstance() && not RetryReturn())
	{
		Leave(M_State == ERTSLobbyState::Joining ? JoinFailure(Message) : FString(TEXT("TravelFailed")));
	}
}

bool URTSLobbyService::Pump(float)
{
	// An accepted travel may leave the instance between worlds until the deadline.
	if (M_State == ERTSLobbyState::Travelling && M_Deadline && FPlatformTime::Seconds() >= M_Deadline)
	{
		Leave(TEXT("TravelTimeout"));
		return true;
	}
	auto* const World = GetWorld();
	if (Return && Return->bRetrying && World && not World->bIsTearingDown)
	{
		Return->Pump(*World);
		return true;
	}
	if (not World || World->bIsTearingDown)
	{
		return true;
	}
	if (bM_TravelPending)
	{
		bM_TravelPending = false;
		bM_Return = true;
		UGameplayStatics::OpenLevel(World, FName(RTSLobby::Menu), true);
		return true;
	}
	if (bM_Return && World->GetOutermost()->GetName() == RTSLobby::Menu && World->HasBegunPlay())
	{
		bM_Return = false;
		StopWatchingMenu();
		M_State = ERTSLobbyState::Idle;
		ShowMenuScreen(*World);
		if (not M_Backend)
		{
			return false;
		}
	}
	const double Now = FPlatformTime::Seconds();
	if (M_Operation.Expired(Now) || (M_Deadline && Now >= M_Deadline))
	{
		Timeout();
	}
	SubmitProfile(*World);
	VoteFromCommandLine(*World);
	WatchFilmVotes(*World);
	if (M_Smoke)
	{
		M_Smoke->Drive(*this, *World);
	}
	return true;
}

void URTSLobbyService::Timeout()
{
	M_Operation.Cancel();
	M_Backend->Cancel();
	if (M_State == ERTSLobbyState::Leaving)
	{
		bM_Destroying ? Destroyed(false) : Ended(false);
		return;
	}
	if (M_State == ERTSLobbyState::Searching)
	{
		Found(false);
		Error(TEXT("SearchTimeout"));
		return;
	}
	if (M_State == ERTSLobbyState::Joining)
	{
		Leave(JoinFailure(FString()));
		return;
	}
	auto* const World = GetWorld();
	auto* const Mode = World ? World->GetAuthGameMode<ARTSCoopLobbyGameMode>() : nullptr;
	if (Mode && M_State == ERTSLobbyState::Locking)
	{
		Mode->Abort(TEXT("SetupTimeout"));
		return;
	}
	Leave(M_State == ERTSLobbyState::Travelling ? TEXT("TravelTimeout") : TEXT("Timeout"));
}

bool URTSLobbyService::IsLobby(const UWorld* World)
{
	if (not World)
	{
		return false;
	}
	static const FName LobbyPackage(RTSLobby::LobbyMap);
	static const FName EntryPackage(TEXT("/Engine/Maps/Entry"));
	const FName Package = World->GetOutermost()->GetFName();
	return Package == LobbyPackage || (Package == EntryPackage && RTSLobby::Fixture())
		|| World->GetAuthGameMode<ARTSCoopLobbyGameMode>() || World->GetGameState<ARTSCoopLobbyGameState>();
}

URTSLobbyService* URTSLobbyService::Active(const UWorld* World)
{
	auto* const Instance = World ? World->GetGameInstance() : nullptr;
	auto* const Service = Instance ? Instance->GetSubsystem<URTSLobbyService>() : nullptr;
	return Service && Service->M_Backend && Instance->GetWorld() == World ? Service : nullptr;
}

const FRTSCoopMatchSetup* URTSLobbyService::Frozen(const UWorld* World)
{
	const auto* const Service = Active(World);
	if (not Service || not Service->M_Setup || World->GetOutermost()->GetName() != Service->M_Setup->Shared.Package())
	{
		return nullptr;
	}
	return &Service->M_Setup.GetValue();
}

bool URTSLobbyService::Verify(UWorld& World)
{
	const auto* const Setup = Frozen(&World);
	if (Return && Return->bRetrying && not bM_Host)
	{
		return Setup && Setup->Legal() && Setup->Bytes() == M_Bytes && Setup->Hash() == M_Hash;
	}
	if ((M_Deadline && FPlatformTime::Seconds() >= M_Deadline)
		|| not Setup || not Setup->Legal() || Setup->Bytes() != M_Bytes || Setup->Hash() != M_Hash
		|| (M_State != ERTSLobbyState::Travelling && M_State != ERTSLobbyState::Locking))
	{
		return false;
	}
	if (bM_Host ? not M_Lock.Consume(RTSLobby::Host, M_Handle) : not M_Handle.IsValid())
	{
		return false;
	}
	M_Handle.Invalidate();
	M_State = ERTSLobbyState::Travelling;
	M_Deadline = 0;
	if (M_Smoke)
	{
		M_Smoke->Row(TEXT("DestinationHash"), M_Hash, Setup->Hash());
	}
	return true;
}

void URTSLobbyService::Released()
{
	M_State = ERTSLobbyState::InMatch;
	FTSTicker::GetCoreTicker().RemoveTicker(M_Pump);
	M_Pump.Reset();
}

void URTSLobbyService::Failed()
{
	Leave(TEXT("MatchStartFailed"));
}
