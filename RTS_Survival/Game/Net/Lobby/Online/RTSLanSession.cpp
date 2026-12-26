#include "IRTSSessionBackend.h"
#include "RTSLanAddress.h"
#include "../RTSLobbyService.h"
#include "../../Resume/RTSReturnLobby.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystemUtils.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Kismet/GameplayStatics.h"
THIRD_PARTY_INCLUDES_START
// OpenSSL's UI typedef collides with Unreal's UI namespace in ObjectMacros.h.
#pragma push_macro("UI")
#undef UI
#define UI RTSOpenSSLUI
#include <openssl/hmac.h>
#pragma pop_macro("UI")
THIRD_PARTY_INCLUDES_END

namespace RTSLan
{
	// UE passes only the options to PreLogin but stores the full map URL on the connection.
	static FString RequestProof(const FString& RequestURL)
	{
		int32 FirstOption = INDEX_NONE;
		return RequestURL.FindChar(TEXT('?'), FirstOption)
			? UGameplayStatics::ParseOption(RequestURL.Mid(FirstOption), TEXT("RTSProof")) : FString();
	}

	static FString Proof(const FGuid Handle, const FString& Hash, const FString& Challenge)
	{
		if (not Handle.IsValid() || Challenge.IsEmpty())
		{
			return {};
		}
		const FTCHARToUTF8 Secret(*Handle.ToString());
		const FTCHARToUTF8 Message(*(Hash + TEXT("/") + Challenge));
		uint8 Digest[EVP_MAX_MD_SIZE];
		unsigned int Count = 0;
		if (not HMAC(EVP_sha256(), Secret.Get(), Secret.Length(),
			reinterpret_cast<const uint8*>(Message.Get()), Message.Length(), Digest, &Count))
		{
			return {};
		}
		return BytesToHex(Digest, Count);
	}
}


#include "Engine/World.h"
#include "IPAddress.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"
#include "RTS_Survival/Game/UserSettings/PlayerName/RTSPlayerName.h"
#include "RTS_Survival/Game/Net/Smoke/Coop/Berlin/BerlinLan.h"

namespace RTSLan
{
	/** @return The port that the host listens on, or 0. */
	static int32 GetListenPort(const UWorld& World)
	{
		UNetDriver* const Driver = World.GetNetDriver();
		const TSharedPtr<const FInternetAddr> Local = Driver ? Driver->GetLocalAddr() : nullptr;
		return Local ? Local->GetPort() : 0;
	}

	const FName SessionName(TEXT("RTSCoop"));
	constexpr int32 LocalUser = 0;
	constexpr int32 Limit = 64;
	constexpr auto Mode = TEXT("Coop");
	constexpr auto Open = TEXT("Lobby");
	constexpr auto Closed = TEXT("Locked");

	FString Key()
	{
		return FString::Printf(TEXT("%s-%u-%u-%s-%s"), Mode, FRTSNetWireSetup::CurrentProtocolVersion,
			RTSLobby::Schema, *RTSLobby::Content(), *RTSLobby::RunTag());
	}

	bool MatchesKey(const FString& Options)
	{
		return UGameplayStatics::ParseOption(Options, TEXT("RTSKey")).Equals(Key(), ESearchCase::CaseSensitive);
	}

	bool Compatible(const FString& Options, const FGuid Lobby)
	{
		if (not Lobby.IsValid() || not MatchesKey(Options))
		{
			return false;
		}
		if (UGameplayStatics::HasOption(Options, TEXT("RTSDirect")))
		{
			return not UGameplayStatics::HasOption(Options, TEXT("RTSLobby"))
				&& UGameplayStatics::ParseOption(Options, TEXT("RTSDirect")) == TEXT("1");
		}
		return UGameplayStatics::ParseOption(Options, TEXT("RTSLobby")) == Lobby.ToString();
	}

	FOnlineSessionSettings Settings(const FRTSLobbyView& View)
	{
		FOnlineSessionSettings Result;
		Result.bIsLANMatch = true;
		Result.NumPublicConnections = 2;
		Result.bAllowJoinInProgress = false;
		Result.bAllowInvites = false;
		Result.bShouldAdvertise = not View.bLocked;
		const auto Via = EOnlineDataAdvertisementType::ViaOnlineService;
		Result.Set(FName(TEXT("RTSKey")), Key(), Via);
		Result.Set(FName(TEXT("RTSId")), View.Lobby.ToString(), Via);
		Result.Set(FName(TEXT("RTSName")), View.HostName, Via);
		Result.Set(FName(TEXT("RTSMap")), View.Setup.Shared.Label(), Via);
		Result.Set(FName(TEXT("RTSPhase")), FString(View.bLocked ? Closed : Open), Via);
		Result.Set(FName(TEXT("RTSSeats")), int32(not View.bLocked && View.Present == RTSLobby::Host), Via);
		return Result;
	}

	bool ReadSettings(const FOnlineSessionSettings& Settings, FRTSLobbyListing& Out, FString& Lobby)
	{
		FString Phase, Build, Name;
		FGuid Nonce;
		if (not Settings.bIsLANMatch || not Settings.bShouldAdvertise
			|| Settings.NumPublicConnections != 2 || Settings.bAllowJoinInProgress
			|| not Settings.Get(FName(TEXT("RTSKey")), Build) || Build != Key()
			|| not Settings.Get(FName(TEXT("RTSId")), Lobby) || not FGuid::ParseExact(Lobby, EGuidFormats::Digits, Nonce)
			|| not Nonce.IsValid() || not Settings.Get(FName(TEXT("RTSPhase")), Phase) || Phase != Open
			|| not Settings.Get(FName(TEXT("RTSSeats")), Out.OpenSeats) || Out.OpenSeats != 1
			|| not Settings.Get(FName(TEXT("RTSMap")), Out.Map)
			|| (Out.Map != TEXT("Berlin") && Out.Map != RTSLobby::ParisLabel && Out.Map != RTSLobby::CustomMapLabel
				&& (not RTSLobby::Fixture() || Out.Map != TEXT("Fixture")))
			|| not Settings.Get(FName(TEXT("RTSName")), Name))
		{
			return false;
		}
		Out.Name = RTSLobby::CleanName(Name);
		Out.bCompatible = true;
		Out.Handle = Nonce;
		return true;
	}

	static bool Read(const FOnlineSessionSearchResult& Entry, FRTSLobbyListing& Out, FString& Lobby)
	{
		Out.Latency = Entry.PingInMs;
		return Entry.IsValid() && ReadSettings(Entry.Session.SessionSettings, Out, Lobby);
	}

	/** @brief Keep create/join completion ownership even after the service cancels its request. */
	struct FSessionClaim
	{
		bool bSettled = false;
		IRTSSessionBackend::FComplete Done;

		void Cancel()
		{
			Done = nullptr;
		}

		void Settle(const bool bSuccess, TFunctionRef<void()> Destroy)
		{
			if (bSettled)
			{
				return;
			}
			bSettled = true;
			auto Notify = MoveTemp(Done);
			if (Notify)
			{
				Notify(bSuccess);
				return;
			}
			if (bSuccess)
			{
				Destroy();
			}
		}

		FDelegateHandle Handle;
	};

	/** @brief Keep Null search objects alive until the selected opaque handle has joined. */
	class FBackend final : public IRTSSessionBackend, public TSharedFromThis<FBackend>
	{
	public:
		template <typename TSessionsPtr>
		static void FinishClaim(TSessionsPtr Sessions, TSharedPtr<FSessionClaim> Claim,
			const FName Name, const bool bSuccess, const bool bJoin)
		{
			if (Name != SessionName || not Sessions || Claim->bSettled)
			{
				return;
			}
			if (bJoin)
			{
				Sessions->ClearOnJoinSessionCompleteDelegate_Handle(Claim->Handle);
			}
			else
			{
				Sessions->ClearOnCreateSessionCompleteDelegate_Handle(Claim->Handle);
			}
			Claim->Settle(bSuccess, [&Sessions]()
			{
				Sessions->DestroySession(SessionName);
			});
		}

		explicit FBackend(IOnlineSessionPtr Sessions) : M_Sessions(MoveTemp(Sessions))
		{
		}

		virtual ~FBackend() override
		{
			Cancel();
		}

		virtual bool Compatible(const FString& Options, const FGuid Lobby) const override
		{
			return RTSLan::Compatible(Options, Lobby);
		}

		virtual bool IsMatchTravel(const FString& URL) const override
		{
			int32 Start = INDEX_NONE;
			return URL.FindChar(TEXT('?'), Start) && UGameplayStatics::HasOption(URL.Mid(Start), TEXT("RTSCoop"));
		}

		virtual FString LoginOptions(const FGuid Grant, const FString& Hash, const FString& Challenge) const override
		{
			const FString Credential = Proof(Grant, Hash, Challenge);
			return Credential.IsEmpty() ? FString() : TEXT("RTSProof=") + Credential;
		}

		virtual bool Authorize(UWorld& World, const FString& Options, const UNetConnection* Connection,
			const FGuid Grant, const FString& Hash) const override
		{
			const FString Credential = RequestProof(Options);
			const auto* const Driver = World.GetNetDriver();
			if (Credential.IsEmpty() || not Driver)
			{
				return false;
			}
			if (Connection)
			{
				return Credential.Equals(Proof(Grant, Hash, Connection->Challenge), ESearchCase::CaseSensitive);
			}
			for (const auto& Candidate : Driver->ClientConnections)
			{
				if (Candidate && RequestProof(Candidate->RequestURL).Equals(Credential, ESearchCase::CaseSensitive)
					&& Credential.Equals(Proof(Grant, Hash, Candidate->Challenge), ESearchCase::CaseSensitive))
				{
					return true;
				}
			}
			return false;
		}

		virtual void OpenLobby(UWorld& World) override
		{
			const FString Map = RTSLobby::Fixture() ? TEXT("/Engine/Maps/Entry") : RTSLobby::LobbyMap;
			UGameplayStatics::OpenLevel(&World, FName(*Map), true,
				TEXT("listen?game=/Script/RTS_Survival.RTSCoopLobbyGameMode?RTSLobby"));
		}

		virtual void Create(const FRTSLobbyView& View, FComplete Done) override
		{
			const auto Claim = Acquire(MoveTemp(Done));
			if (not Claim)
			{
				return;
			}
			const TWeakPtr<IOnlineSession, ESPMode::ThreadSafe> Weak = M_Sessions;
			Claim->Handle = M_Sessions->AddOnCreateSessionCompleteDelegate_Handle(
				FOnCreateSessionCompleteDelegate::CreateLambda([Claim, Weak](FName Name, bool bSuccess)
				{
					FinishClaim(Weak.Pin(), Claim, Name, bSuccess, false);
				}));
			if (not M_Sessions->CreateSession(LocalUser, SessionName, Settings(View)))
			{
				FinishClaim(M_Sessions, Claim, SessionName, false, false);
			}
		}

		virtual void Find(FComplete Done) override
		{
			Begin(MoveTemp(Done));
			M_Search = MakeShared<FOnlineSessionSearch>();
			M_Search->bIsLanQuery = true;
			M_Search->MaxSearchResults = Limit;
			M_Find = M_Sessions->AddOnFindSessionsCompleteDelegate_Handle(
				FOnFindSessionsCompleteDelegate::CreateSP(this, &FBackend::Found, M_Generation));
			CheckStarted(M_Generation, [this]()
			{
				// Null also returns true when a retained failed search blocks this fresh request.
				const auto Request = M_Search.ToSharedRef();
				return M_Sessions->FindSessions(LocalUser, Request)
					&& Request->SearchState != EOnlineAsyncTaskState::NotStarted;
			});
		}

		virtual TArray<FRTSLobbyListing> Results() const override
		{
			return M_List;
		}

		virtual void Join(const FGuid Handle, FComplete Done) override
		{
			const auto* const Entry = M_Entries.Find(Handle);
			FRTSLobbyListing Listing;
			if (not Entry || not Read(*Entry, Listing, M_Lobby))
			{
				Done(false);
				return;
			}
			const FOnlineSessionSearchResult Selected = *Entry;
			const auto Claim = Acquire(MoveTemp(Done));
			if (not Claim)
			{
				return;
			}
			const TWeakPtr<IOnlineSession, ESPMode::ThreadSafe> Weak = M_Sessions;
			Claim->Handle = M_Sessions->AddOnJoinSessionCompleteDelegate_Handle(
				FOnJoinSessionCompleteDelegate::CreateLambda([Claim, Weak](FName Name, EOnJoinSessionCompleteResult::Type Result)
				{
					FinishClaim(Weak.Pin(), Claim, Name, Result == EOnJoinSessionCompleteResult::Success, true);
				}));
			if (not M_Sessions->JoinSession(LocalUser, SessionName, Selected))
			{
				FinishClaim(M_Sessions, Claim, SessionName, false, true);
			}
		}

		virtual bool Reconnect(UWorld& World, const FString& PlayerName, const FString& DirectRoute) override
		{
			auto* const Player = World.GetFirstPlayerController();
			FString Route = DirectRoute;
			if (not IsValid(Player) || (Route.IsEmpty() && not M_Sessions->GetResolvedConnectString(SessionName, Route)))
			{
				return false;
			}
#if RTS_WITH_MAP_TESTS
			if (DirectRoute.IsEmpty() && not BerlinLan::ResolveLocal(Route))
			{
				return false;
			}
#endif
			const FString Target = DirectRoute.IsEmpty() ? TEXT("?RTSLobby=") + M_Lobby : FString(TEXT("?RTSDirect=1"));
			// A lobby may already have travelled. Let the match distinguish a reserved seat from an old build.
			const FString Protocol = LexToString(int32(FRTSNetWireSetup::CurrentProtocolVersion));
			Player->ClientTravel(Route + TEXT("?RTSKey=") + Key() + Target + TEXT("?RTSProtocol=") + Protocol
				+ TEXT("?RTSName=") + RTSPlayerName::Encode(PlayerName), TRAVEL_Absolute);
			return true;
		}

		virtual void Update(const FRTSLobbyView& View, FComplete Done) override
		{
			Begin(MoveTemp(Done));
			M_Update = M_Sessions->AddOnUpdateSessionCompleteDelegate_Handle(
				FOnUpdateSessionCompleteDelegate::CreateSP(this, &FBackend::Complete, M_Generation));
			CheckStarted(M_Generation, [this, &View]()
			{
				auto Updated = Settings(View);
				return M_Sessions->GetNamedSession(SessionName) && M_Sessions->UpdateSession(SessionName, Updated);
			});
		}

		virtual void Start(FComplete Done) override
		{
			Begin(MoveTemp(Done));
			M_Start = M_Sessions->AddOnStartSessionCompleteDelegate_Handle(
				FOnStartSessionCompleteDelegate::CreateSP(this, &FBackend::Complete, M_Generation));
			CheckStarted(M_Generation, [this]()
			{
				return M_Sessions->StartSession(SessionName);
			});
		}

		virtual void End(FComplete Done) override
		{
			Begin(MoveTemp(Done));
			if (HasPendingClaim() || M_Sessions->GetSessionState(SessionName) != EOnlineSessionState::InProgress)
			{
				Complete(SessionName, true, M_Generation);
				return;
			}
			M_End = M_Sessions->AddOnEndSessionCompleteDelegate_Handle(
				FOnEndSessionCompleteDelegate::CreateSP(this, &FBackend::Complete, M_Generation));
			CheckStarted(M_Generation, [this]()
			{
				return M_Sessions->EndSession(SessionName);
			});
		}

		virtual void Destroy(FComplete Done) override
		{
			Begin(MoveTemp(Done));
			if (HasPendingClaim() || not M_Sessions->GetNamedSession(SessionName))
			{
				Complete(SessionName, true, M_Generation);
				return;
			}
			M_Destroy = M_Sessions->AddOnDestroySessionCompleteDelegate_Handle(
				FOnDestroySessionCompleteDelegate::CreateSP(this, &FBackend::Complete, M_Generation));
			CheckStarted(M_Generation, [this]()
			{
				return M_Sessions->DestroySession(SessionName);
			});
		}

		virtual void Cancel() override
		{
			if (HasPendingClaim())
			{
				M_Claim->Cancel();
			}
			const bool bSearching = M_Find.IsValid();
			++M_Generation;
			Clear();
			M_Done = nullptr;
			if (bSearching && M_Search && M_Search->SearchState == EOnlineAsyncTaskState::InProgress)
			{
				M_Sessions->CancelFindSessions();
			}
		}

		virtual bool Travel(UWorld& World, const FRTSCoopMatchSetup& Setup) override
		{
			if (not World.ServerTravel(Setup.Shared.Package()
				+ TEXT("?listen?game=/Script/RTS_Survival.RTSMatchGameMode?RTSCoop?RTSProtocol=")
				+ LexToString(Setup.Protocol), true))
			{
				return false;
			}
			// The lobby listens on another port when the usual one is taken, and the guest comes back to that one. The
			// engine forgets it here, and only takes it in the address that waits: it refuses a colon in ServerTravel.
			const int32 Port = RTSLan::GetListenPort(World);
			if (Port != 0 && Port != FURL::UrlConfig.DefaultPort && World.NextURL.StartsWith(TEXT("/")))
			{
				World.NextURL = FString::Printf(TEXT(":%d%s"), Port, *World.NextURL);
			}
			return true;
		}

	private:
		void Begin(FComplete Done)
		{
			Cancel();
			M_Done = MoveTemp(Done);
		}

		void CheckStarted(const uint64 Ticket, TFunctionRef<bool()> Invoke)
		{
			const auto KeepAlive = AsShared();
			if (not Invoke())
			{
				Complete(SessionName, false, Ticket);
			}
		}

		void Found(const bool bSuccess, const uint64 Ticket)
		{
			if (Ticket != M_Generation || not M_Search)
			{
				return;
			}
			if (not bSuccess)
			{
				Complete(SessionName, false, Ticket);
				return;
			}
			M_List.Reset();
			M_Entries.Reset();
			for (const auto& Entry : M_Search->SearchResults)
			{
				FRTSLobbyListing Listing;
				FString Lobby;
				if (M_List.Num() < Limit && Read(Entry, Listing, Lobby) && not M_Entries.Contains(Listing.Handle))
				{
					M_List.Add(Listing);
					M_Entries.Add(Listing.Handle, Entry);
				}
			}
			Complete(SessionName, bSuccess, Ticket);
		}

		bool HasPendingClaim() const
		{
			return M_Claim && not M_Claim->bSettled;
		}

		TSharedPtr<FSessionClaim> Acquire(FComplete Done)
		{
			// A browser may reopen with a new adapter while Null still owns the old callback.
			// This provider uses one named co-op session per process.
			static TWeakPtr<FSessionClaim> Outstanding;
			const auto Pending = Outstanding.Pin();
			if (Pending && not Pending->bSettled)
			{
				Done(false);
				return nullptr;
			}
			Cancel();
			M_Claim = MakeShared<FSessionClaim>();
			Outstanding = M_Claim;
			M_Claim->Done = MoveTemp(Done);
			return M_Claim;
		}

		void Complete(const FName Name, const bool bSuccess, const uint64 Ticket)
		{
			if (Ticket != M_Generation || Name != SessionName || not M_Done)
			{
				return;
			}
			const auto KeepAlive = AsShared();
			Clear();
			auto Notify = MoveTemp(M_Done);
			++M_Generation;
			Notify(bSuccess);
		}

		void Clear()
		{
			M_Sessions->ClearOnFindSessionsCompleteDelegate_Handle(M_Find);
			M_Sessions->ClearOnUpdateSessionCompleteDelegate_Handle(M_Update);
			M_Sessions->ClearOnStartSessionCompleteDelegate_Handle(M_Start);
			M_Sessions->ClearOnEndSessionCompleteDelegate_Handle(M_End);
			M_Sessions->ClearOnDestroySessionCompleteDelegate_Handle(M_Destroy);
		}

		IOnlineSessionPtr M_Sessions;
		TSharedPtr<FOnlineSessionSearch> M_Search;
		TArray<FRTSLobbyListing> M_List;
		TMap<FGuid, FOnlineSessionSearchResult> M_Entries;
		FString M_Lobby;
		FComplete M_Done;
		uint64 M_Generation = 0;
		TSharedPtr<FSessionClaim> M_Claim;
		FDelegateHandle M_Find, M_Update, M_Start, M_End, M_Destroy;
	};
}

bool FRTSReturnLobby::Remember(UWorld& World, FRTSReturnSeat& Seat)
{
	const auto* const Service = URTSLobbyService::Active(&World);
	if (Service && not Service->DirectRoute().IsEmpty())
	{
		Seat.BackendRoute = Service->DirectRoute();
		return true;
	}
	const auto Sessions = Online::GetSessionInterface(&World, FName(TEXT("NULL")));
	return Sessions && Sessions->GetResolvedConnectString(RTSLan::SessionName, Seat.BackendRoute);
}

bool FRTSReturnLobby::Travel(UWorld& World, const FRTSReturnSeat& Seat)
{
	auto* const Player = World.GetFirstPlayerController();
	if (not IsValid(Player) || Seat.BackendRoute.IsEmpty() || not Seat.Setup.Legal())
	{
		return false;
	}
	Player->ClientTravel(Seat.BackendRoute + TEXT("?RTSCoop?RTSReturn?RTSProtocol=")
		+ LexToString(Seat.Setup.Protocol), TRAVEL_Absolute);
	return true;
}

TSharedPtr<IRTSSessionBackend> IRTSSessionBackend::MakeProvider(UWorld& World)
{
	auto Sessions = Online::GetSessionInterface(&World, FName(TEXT("NULL")));
	if (not Sessions)
	{
		return nullptr;
	}
	return MakeShared<RTSLan::FBackend>(MoveTemp(Sessions));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyLateSessionTest, "RTS.Net.Lobby.LateSession",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyLateSessionTest::RunTest(const FString&)
{
	struct FTestProvider
	{
		int32 Created = 0;
		int32 Joined = 0;
		int32 Destroyed = 0;

		void ClearOnCreateSessionCompleteDelegate_Handle(FDelegateHandle&)
		{
			++Created;
		}
		void ClearOnJoinSessionCompleteDelegate_Handle(FDelegateHandle&)
		{
			++Joined;
		}
		void DestroySession(const FName Name)
		{
			Destroyed += int32(Name == RTSLan::SessionName);
		}
	};
	for (const bool bJoin : {false, true})
	{
		TSharedPtr<FTestProvider> Provider = MakeShared<FTestProvider>();
		auto Claim = MakeShared<RTSLan::FSessionClaim>();
		bool bNotified = false;
		Claim->Done = [&bNotified](bool)
		{
			bNotified = true;
		};
		Claim->Cancel();
		RTSLan::FBackend::FinishClaim(Provider, Claim, NAME_None, true, bJoin);
		TestFalse(TEXT("ignore unrelated session"), Claim->bSettled);
		RTSLan::FBackend::FinishClaim(Provider, Claim, RTSLan::SessionName, true, bJoin);
		RTSLan::FBackend::FinishClaim(Provider, Claim, RTSLan::SessionName, true, bJoin);
		TestEqual(TEXT("late acquire destroyed once"), Provider->Destroyed, 1);
		TestEqual(TEXT("remove create callback"), Provider->Created, int32(not bJoin));
		TestEqual(TEXT("remove join callback"), Provider->Joined, int32(bJoin));
		TestFalse(TEXT("cancel suppresses callback"), bNotified);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyRequestProofTest, "RTS.Net.Lobby.RequestProof",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyRequestProofTest::RunTest(const FString&)
{
	const FString Options = TEXT("?RTSCoop?Name=Guest?RTSProof=ABC123?SplitscreenCount=1");
	const FString Proof = TEXT("ABC123");
	const FGuid Grant = FGuid::NewGuid();
	const FString Credential = RTSLan::Proof(Grant, Proof, TEXT("first"));
	TestFalse(TEXT("nonempty proof"), Credential.IsEmpty());
	TestNotEqual(TEXT("challenge bound"), Credential, RTSLan::Proof(Grant, Proof, TEXT("second")));
	TestNotEqual(TEXT("setup bound"), Credential, RTSLan::Proof(Grant, TEXT("other"), TEXT("first")));
	TestEqual(TEXT("PreLogin options"), RTSLan::RequestProof(Options), Proof);
	TestEqual(TEXT("Connection URL"), RTSLan::RequestProof(TEXT("/Game/Map") + Options), Proof);
	TestTrue(TEXT("Missing option"), RTSLan::RequestProof(TEXT("/Game/Map?RTSCoop")).IsEmpty());
	TestTrue(TEXT("No options"), RTSLan::RequestProof(TEXT("/Game/Map")).IsEmpty());
	return true;
}
#endif
