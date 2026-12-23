#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "RTSLobbyService.h"
#include "Online/RTSLanAgreement.h"
#include "Online/RTSLanAddress.h"
#include "OnlineSessionSettings.h"
#include "Engine/EngineBaseTypes.h"
#include "RTSCoopLobby.h"
#include "UI/W_CoopLobby.h"
#include "Engine/GameInstance.h"
#include "Components/TextBlock.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/UserSettings/PlayerName/RTSPlayerName.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace RTSLan
{
	FOnlineSessionSettings Settings(const FRTSLobbyView& View);
	bool ReadSettings(const FOnlineSessionSettings& Settings, FRTSLobbyListing& Out, FString& Lobby);
}

namespace RTSCoopLobbyUI
{
	void BindRows(TMap<FGuid, TObjectPtr<UTextBlock>>& Cells, const TArray<FRTSLobbyListing>& Listings,
		TFunctionRef<UTextBlock*(const FRTSLobbyListing&)> MakePing);
	int32 RowSerial(const UTextBlock& Cell);
	FGuid ResolveRow(const TMap<FGuid, TObjectPtr<UTextBlock>>& Cells, int32 Serial);
	FText FilmVoteText(const FRTSLobbyView& View, uint8 Seat);
}

namespace RTSLobbyTests
{
	static FRTSLobbyView Pair()
	{
		FRTSLobbyView View;
		View.Lobby = FGuid::NewGuid();
		View.Occupy(1, TEXT("Host"));
		View.Occupy(2, TEXT("Guest"));
		return View;
	}

	/** @brief Keep completions after cancellation to exercise stale successes and failures. */
	class FBackend final : public IRTSSessionBackend
	{
	public:
		TArray<FComplete> Pending;
		int32 Cancels = 0;
		int32 FindAttempts = 0;
		bool bFailStart = false;
		TArray<FRTSLobbyListing> Available;
		virtual bool Compatible(const FString& Options, FGuid) const override
		{
			return Options == TEXT("test");
		}
		virtual bool IsMatchTravel(const FString& URL) const override
		{
			return URL == TEXT("test");
		}
		virtual FString LoginOptions(FGuid Grant, const FString&, const FString& Challenge) const override
		{
			return Grant.IsValid() ? TEXT("mock=") + Challenge : FString();
		}
		virtual bool Authorize(UWorld&, const FString&, const UNetConnection*, FGuid, const FString&) const override
		{
			return false;
		}
		virtual void OpenLobby(UWorld&) override
		{
		}
		virtual void Create(const FRTSLobbyView&, FComplete Done) override
		{
			Pending.Add(MoveTemp(Done));
		}
		virtual void Find(FComplete Done) override
		{
			++FindAttempts;
			if (bFailStart)
			{
				Done(false);
				return;
			}
			Pending.Add(MoveTemp(Done));
		}
		virtual TArray<FRTSLobbyListing> Results() const override
		{
			return Available;
		}
		virtual void Join(FGuid, FComplete Done) override
		{
			Pending.Add(MoveTemp(Done));
		}
		virtual bool Reconnect(UWorld&, const FString&, const FString&) override
		{
			return false;
		}
		virtual void Update(const FRTSLobbyView&, FComplete Done) override
		{
			Pending.Add(MoveTemp(Done));
		}
		virtual void Start(FComplete Done) override
		{
			Pending.Add(MoveTemp(Done));
		}
		virtual void End(FComplete Done) override
		{
			Done(true);
		}
		virtual void Destroy(FComplete Done) override
		{
			Done(true);
		}
		virtual void Cancel() override
		{
			++Cancels;
		}
		virtual bool Travel(UWorld&, const FRTSCoopMatchSetup&) override
		{
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyAddressTest, "RTS.Net.Lobby.Address",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyAddressTest::RunTest(const FString&)
{
	for (const TCHAR* const Bad : {TEXT(""), TEXT(" "), TEXT("192.168.1"), TEXT("1..2.3"), TEXT("1.2.3.256"),
		TEXT("0.0.0.0"), TEXT("1.2.3.04"), TEXT("host:"), TEXT("host:0"), TEXT("host:-1"), TEXT("host:65536"),
		TEXT("host:123456789012"), TEXT("host:1:2"), TEXT("a b"), TEXT("-bad"), TEXT("pc..local"), TEXT("pc."),
		TEXT("host?RTSLobby=x"), TEXT("host/path"), TEXT("host#portal"), TEXT("unreal://host")})
	{
		TestTrue(Bad, RTSLan::ParseAddress(Bad).IsEmpty());
	}
	constexpr int32 DefaultPort = 7777;
	for (const TCHAR* const Good : {TEXT("192.168.1.20"), TEXT("game-pc"), TEXT("pc2.home.local")})
	{
		const FURL URL(nullptr, *RTSLan::ParseAddress(Good), TRAVEL_Absolute);
		TestTrue(Good, URL.Valid && URL.IsInternal() && URL.Host == Good && URL.Port == DefaultPort);
	}
	const FURL Custom(nullptr, *RTSLan::ParseAddress(TEXT(" 192.168.1.20:65535 ")), TRAVEL_Absolute);
	TestTrue(TEXT("Explicit port"), Custom.Valid && Custom.Host == TEXT("192.168.1.20") && Custom.Port == MAX_uint16);
	TestEqual(TEXT("PC with port"), RTSLan::ParseAddress(TEXT("game-pc:1")), FString(TEXT("unreal://game-pc:1")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyCompatibilityTest, "RTS.Net.Lobby.Compatibility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyCompatibilityTest::RunTest(const FString&)
{
	const FGuid Lobby = FGuid::NewGuid();
	const FString Key = TEXT("?RTSKey=") + RTSLan::Key();
	const FString Listed = Key + TEXT("?RTSLobby=") + Lobby.ToString();
	const FString Direct = TEXT("?RTSDirect=1");
	TestTrue(TEXT("Listed"), RTSLan::Compatible(Listed, Lobby));
	TestFalse(TEXT("Wrong lobby"), RTSLan::Compatible(Listed, FGuid::NewGuid()));
	TestTrue(TEXT("Direct"), RTSLan::Compatible(Key + Direct, Lobby));
	TestFalse(TEXT("Wrong key"), RTSLan::Compatible(TEXT("?RTSKey=wrong") + Direct, Lobby));
	TestFalse(TEXT("No key"), RTSLan::Compatible(Direct, Lobby));
	TestFalse(TEXT("No target"), RTSLan::Compatible(Key, Lobby));
	TestFalse(TEXT("Ambiguous target"), RTSLan::Compatible(Listed + Direct, Lobby));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyDiscoveryTest, "RTS.Net.Lobby.Discovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyDiscoveryTest::RunTest(const FString&)
{
	FRTSLobbyView View;
	View.Lobby = FGuid::NewGuid();
	View.Occupy(RTSLobby::Host, TEXT("Home"));
	FRTSLobbyListing First, Second;
	FString Id;
	TestTrue(TEXT("First result"), RTSLan::ReadSettings(RTSLan::Settings(View), First, Id));
	View.HostName = TEXT("Renamed");
	TestTrue(TEXT("Updated result"), RTSLan::ReadSettings(RTSLan::Settings(View), Second, Id));
	TestTrue(TEXT("Stable handle"), First.Handle == View.Lobby && Second.Handle == First.Handle);

	auto* const Service = NewObject<URTSLobbyService>(NewObject<UGameInstance>());
	const auto Backend = MakeShared<RTSLobbyTests::FBackend>();
	Service->M_Backend = Backend;
	Backend->Available.Add(First);
	constexpr double Now = 100;
	Service->AutoSearch(Now);
	if (not TestEqual(TEXT("Immediate search"), Backend->Pending.Num(), 1))
	{
		return false;
	}
	const double Due = Service->M_NextSearch;
	Service->AutoSearch(Due);
	TestEqual(TEXT("No overlapping find"), Backend->Pending.Num(), 1);
	Backend->Pending.Last()(true);
	Service->AutoSearch(Now);
	TestEqual(TEXT("Wait for interval"), Backend->Pending.Num(), 1);
	Service->M_State = ERTSLobbyState::Joining;
	Service->AutoSearch(Due);
	Service->M_State = ERTSLobbyState::Results;
	Service->M_Operation.Begin(Now);
	Service->AutoSearch(Due);
	TestEqual(TEXT("No join or pending operation interrupted"), Backend->Pending.Num(), 1);
	Service->M_Operation.Cancel();
	Service->AutoSearch(Due);
	if (not TestEqual(TEXT("Resumed"), Backend->Pending.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("Rows retained while searching"), Service->Listings().Num(), 1);
	Backend->Available.Reset();
	Backend->Pending.Last()(true);
	Service->Join(First.Handle);
	TestEqual(TEXT("Vanished row"), Service->Status(), FString(TEXT("LobbyGone")));
	TestEqual(TEXT("No join requested"), Backend->Pending.Num(), 2);
	Service->AutoSearch(Service->M_NextSearch);
	Backend->Pending.Last()(true);
	TestEqual(TEXT("Automatic search keeps refusal visible"), Service->Status(), FString(TEXT("LobbyGone")));
	Service->Back();
	Service->AutoSearch(Service->M_NextSearch);
	TestEqual(TEXT("Stopped after back"), Backend->Pending.Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyRowsTest, "RTS.Net.Lobby.Rows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyRowsTest::RunTest(const FString&)
{
	using namespace RTSCoopLobbyUI;
	TMap<FGuid, TObjectPtr<UTextBlock>> Cells;
	TArray<FRTSLobbyListing> Listings;
	auto& Entry = Listings.AddDefaulted_GetRef();
	const auto MakePing = [](const FRTSLobbyListing&)
	{
		return NewObject<UTextBlock>();
	};
	constexpr int32 Replacements = 100;
	int32 Previous = INDEX_NONE;
	for (int32 Generation = 0; Generation < Replacements; ++Generation)
	{
		Entry.Handle = FGuid::NewGuid();
		BindRows(Cells, Listings, MakePing);
		TestEqual(TEXT("Only current bindings"), Cells.Num(), Listings.Num());
		TestFalse(TEXT("Replaced button rejected"), ResolveRow(Cells, Previous).IsValid());
		const auto Cell = Cells.FindRef(Entry.Handle);
		if (not TestTrue(TEXT("Bound cell"), IsValid(Cell)))
		{
			return false;
		}
		Previous = RowSerial(*Cell);
		TestTrue(TEXT("Current button targets its lobby"), ResolveRow(Cells, Previous) == Entry.Handle);
	}
	Listings.Reset();
	BindRows(Cells, Listings, MakePing);
	TestTrue(TEXT("Empty results release bindings"), Cells.IsEmpty());
	TestFalse(TEXT("Last button rejected"), ResolveRow(Cells, Previous).IsValid());
	return true;
}

static void CheckLobbySearchRecovery(FAutomationTestBase& Test, URTSLobbyService& Service,
	RTSLobbyTests::FBackend& Backend)
{
	const double Later = FPlatformTime::Seconds() + RTSLobby::Timeout;
	const int32 Attempts = Backend.FindAttempts;
	Service.AutoSearch(Later);
	Test.TestEqual(TEXT("Timeout suspends auto search"), Backend.FindAttempts, Attempts);
	Backend.bFailStart = true;
	Service.Refresh();
	Test.TestEqual(TEXT("Manual retry after timeout"), Backend.FindAttempts, Attempts + 1);
	Test.TestEqual(TEXT("Failed start reported"), Service.Status(), FString(TEXT("SearchFailed")));
	Test.TestTrue(TEXT("Address join still available"), Service.Browsing());
	Service.JoinAddress(FString());
	Test.TestEqual(TEXT("Direct address validation reached"), Service.Status(), FString(TEXT("InvalidAddress")));
	Service.AutoSearch(Later);
	Test.TestEqual(TEXT("Failed start suspends even after status changes"), Backend.FindAttempts, Attempts + 1);
	Backend.bFailStart = false;
	Service.Refresh();
	Test.TestEqual(TEXT("Explicit retry after failed start"), Backend.FindAttempts, Attempts + 2);
	Backend.Pending.Last()(true);
	Test.TestTrue(TEXT("Successful retry clears error"), Service.Status().IsEmpty());
	Service.AutoSearch(Later);
	Test.TestEqual(TEXT("Successful retry resumes discovery"), Backend.FindAttempts, Attempts + 3);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyBackendTest, "RTS.Net.Lobby.Backend",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyBackendTest::RunTest(const FString&)
{
	auto* const Instance = NewObject<UGameInstance>();
	auto* const Service = NewObject<URTSLobbyService>(Instance);
	auto Backend = MakeShared<RTSLobbyTests::FBackend>();
	Service->M_Backend = Backend;
	Backend->Available.AddDefaulted();
	Service->Refresh();
	Service->Cancel();
	Service->Cancel();
	TestEqual(TEXT("Double cancel"), Backend->Cancels, 1);
	Service->Refresh();
	if (not TestEqual(TEXT("Two queued requests"), Backend->Pending.Num(), 2))
	{
		return false;
	}
	Backend->Pending[1](true);
	Backend->Pending[0](false);
	TestEqual(TEXT("Retain latest results"), Service->Listings().Num(), 1);
	Service->Refresh();
	const double Expiry = Service->M_Operation.Deadline;
	TestFalse(TEXT("Not early"), Service->M_Operation.Expired(Expiry - 1));
	TestTrue(TEXT("Timeout"), Service->M_Operation.Expired(Expiry));
	Service->Timeout();
	Backend->Available.Reset();
	Backend->Pending.Last()(true);
	TestEqual(TEXT("Stale success ignored, previous rows preserved"), Service->Listings().Num(), 1);
	TestEqual(TEXT("Named timeout"), Service->Status(), FString(TEXT("SearchTimeout")));
	CheckLobbySearchRecovery(*this, *Service, *Backend);
	Service->Back();
	Service->M_Backend = Backend;
	Service->M_DirectRoute = RTSLan::ParseAddress(TEXT("192.168.1.20:7780"));
	TestEqual(TEXT("Direct timeout"), Service->JoinFailure(FString()),
		FString(TEXT("No co-op host answered at 192.168.1.20:7780")));
	TestEqual(TEXT("Version refusal"), Service->JoinFailure(TEXT("LobbyVersion")), FString(TEXT("Protocol")));
	TestEqual(TEXT("Started match"), Service->JoinFailure(TEXT("MatchRunning")), FString(TEXT("SeatReserved")));
	Service->M_DirectRoute.Reset();
	TestTrue(TEXT("provider route"), Service->IsMatchTravel(TEXT("test")) && Service->Compatible(TEXT("test"), FGuid()));
	Service->BeginTravel();
	TestTrue(TEXT("host travel watchdog"), Service->M_Deadline > FPlatformTime::Seconds());
	Service->M_State = ERTSLobbyState::Locking;
	Service->M_Handle = FGuid::NewGuid();
	Service->M_Hash = TEXT("agreed");
	const FString FirstProof = Service->LoginProof(TEXT("first"));
	TestEqual(TEXT("provider credential"), FirstProof, FString(TEXT("mock=first")));
	TestFalse(TEXT("Proof excludes grant"), FirstProof.Contains(Service->M_Handle.ToString()));
	TestTrue(TEXT("Proof tied to challenge"), FirstProof != Service->LoginProof(TEXT("second")));
	Service->ResetSetup();
	TestTrue(TEXT("Revoked"), Service->LoginProof(TEXT("first")).IsEmpty());
	Service->BeginTravel();
	Service->M_Deadline = FPlatformTime::Seconds() - 1;
	Service->Pump(0.f);
	TestEqual(TEXT("missing destination"), Service->Status(), FString(TEXT("TravelTimeout")));
	TestTrue(TEXT("teardown completed"), Service->bM_TravelPending);
	Service->Unbind();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLauncherTest, "RTS.Net.Lobby.Launcher",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLauncherTest::RunTest(const FString&)
{
	const auto* const Function = URTSCoopLauncher::StaticClass()->FindFunctionByName(
		GET_FUNCTION_NAME_CHECKED(URTSCoopLauncher, OpenCoop));
	TestTrue(TEXT("COOP menu entry"), Function && Function->HasAllFunctionFlags(FUNC_Static | FUNC_BlueprintCallable)
		&& Function->NumParms == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyPaletteTest, "RTS.Net.Lobby.Palette",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyPaletteTest::RunTest(const FString&)
{
	int32 Count = 0;
	for (int32 Triple = 0; Triple < 1000; ++Triple)
	{
		const uint8 First = Triple / 100;
		const uint8 Second = Triple / 10 % 10;
		const uint8 Enemy = Triple % 10;
		const bool bLegal = First >= 1 && First <= 8 && Second >= 1 && Second <= 8 && Enemy <= 8
			&& First != Second && First != Enemy && Second != Enemy;
		if (RTSLobby::LegalColours(First, Second, Enemy) != bLegal)
		{
			AddError(LexToString(Triple));
			return false;
		}
		Count += int32(bLegal);
	}
	TestEqual(TEXT("Eight times seven times seven"), Count, 392);
	TestFalse(TEXT("Unknown palette"), RTSLobby::LegalColours(1, 2, MAX_uint8));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyRulesTest, "RTS.Net.Lobby.Edits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyRulesTest::RunTest(const FString&)
{
	auto View = RTSLobbyTests::Pair();
	const auto Original = View;
	auto Self = View.Request(2, ERTSLobbyAction::EditSelf);
	Self.Self.Palette = 1;
	TestEqual(TEXT("Duplicate"), View.Apply(2, Self), FString(TEXT("Colour")));
	Self.Self.Palette = 0;
	TestEqual(TEXT("Camo"), View.Apply(2, Self), FString(TEXT("Colour")));
	Self.Self.Palette = 4;
	Self.Self.Faction = ERTSFaction::NotInitialised;
	TestEqual(TEXT("Unset faction"), View.Apply(2, Self), FString(TEXT("Catalogue")));
	Self.Self.Faction = ERTSFaction::GerStrikeDivision;
	Self.Self.Commander = ERTSCommander::NoCommander;
	TestEqual(TEXT("Missing commander"), View.Apply(2, Self), FString(TEXT("Catalogue")));
	Self.Self.Commander = ERTSCommander::BalancedCommander;
	Self.Self.Support = ERTSCard::Card_INVALID;
	TestEqual(TEXT("Unknown cards"), View.Apply(2, Self), FString(TEXT("Catalogue")));
	Self.Self.Support = ERTSCard::Card_Train_Scavengers;
	const FTrainingOption Tank(EAllUnitType::UNType_Tank, uint8(ETankSubtype::Tank_Pz38t));
	const FTrainingOption Squad(EAllUnitType::UNType_Squad, uint8(ESquadSubtype::Squad_Ger_Scavengers));
	const auto Refused = [this, &View, &Self](const TCHAR* Name, const FTrainingOption& Unit, const EUnitVariant Variant)
	{
		const auto Kept = Self.Self.Variants;
		auto& Entry = Self.Self.Variants.AddDefaulted_GetRef();
		Entry.Unit = Unit;
		Entry.Variant = Variant;
		TestEqual(Name, View.Apply(2, Self), FString(TEXT("Catalogue")));
		Self.Self.Variants = Kept;
	};
	Refused(TEXT("Unknown variant"), Tank, EUnitVariant(UnitVariants::MaxVariantsPerUnit));
	Refused(TEXT("Standard is left out"), Tank, EUnitVariant::Base);
	Refused(TEXT("Building expansion"), FTrainingOption(EAllUnitType::UNType_BuildingExpansion, 1), EUnitVariant::VariantA);
	// Chosen in both orders, the list is the same.
	auto Reverse = Self.Self;
	Reverse.Choose(Squad, EUnitVariant::VariantA);
	Reverse.Choose(Tank, EUnitVariant::VariantC);
	Self.Self.Choose(Tank, EUnitVariant::VariantB);
	Self.Self.Choose(Tank, EUnitVariant::VariantC);
	Self.Self.Choose(Squad, EUnitVariant::VariantA);
	TestTrue(TEXT("One order"), Self.Self == Reverse && Self.Self.Variants.Num() == 2);
	Refused(TEXT("Unit twice"), Self.Self.Variants.Last().Unit, EUnitVariant::VariantB);
	Self.Self.Choose(Squad, EUnitVariant::Base);
	TestTrue(TEXT("Back to standard"), Self.Self.Variants.Num() == 1 && Self.Self.Variant(Tank) == EUnitVariant::VariantC);
	const auto Shared = View.Request(1, ERTSLobbyAction::EditShared);
	TestEqual(TEXT("Guest edit"), View.Apply(2, Shared), FString(TEXT("HostOnly")));
	TestEqual(TEXT("Guest start"), View.Apply(2, View.Request(2, ERTSLobbyAction::Start)), FString(TEXT("HostOnly")));
	TestEqual(TEXT("Premature"), View.Apply(1, View.Request(1, ERTSLobbyAction::Start)), FString(TEXT("NotReady")));
	TestTrue(TEXT("Atomic"), Original == View);
	View.Apply(1, View.Request(1, ERTSLobbyAction::SetReady));
	View.Apply(2, View.Request(2, ERTSLobbyAction::SetReady));
	View.Apply(1, Shared);
	TestEqual(TEXT("No-op preserves ready"), int32(View.Ready), 3);
	TestTrue(TEXT("Own loadout"), View.Apply(2, Self).IsEmpty());
	TestEqual(TEXT("Clear both"), int32(View.Ready), 0);
	TestEqual(TEXT("Revision"), View.Revision, Original.Revision + 1);
	TestEqual(TEXT("Stale"), View.Apply(2, Self), FString(TEXT("Stale")));
	TestTrue(TEXT("Same faction allowed"), Original.Setup.Guest.Choices.Faction == Original.Setup.Host.Choices.Faction);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyFreezeTest, "RTS.Net.Lobby.Freeze",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyFreezeTest::RunTest(const FString&)
{
	auto View = RTSLobbyTests::Pair();
	auto Permuted = View;
	auto Edit = View.Request(1, ERTSLobbyAction::EditShared);
	Edit.Shared.Difficulty = ERTSGameDifficulty::Hard;
	auto Self = View.Request(2, ERTSLobbyAction::EditSelf);
	Self.Self.Commander = ERTSCommander::RailEngineer;
	View.Apply(1, Edit);
	Permuted.Apply(2, Self);
	++Edit.Revision;
	++Self.Revision;
	View.Apply(2, Self);
	Permuted.Apply(1, Edit);
	TestTrue(TEXT("Field order"), View.Setup.Bytes() == Permuted.Setup.Bytes());
	View.Ready = 3;
	TestTrue(TEXT("Start"), View.Apply(1, View.Request(1, ERTSLobbyAction::Start)).IsEmpty());
	FRTSLobbyLock Lock;
	Lock.Freeze(View);
	TestTrue(TEXT("Legal"), View.Setup.Legal());
	auto Invalid = View.Setup;
	++Invalid.Protocol;
	TestFalse(TEXT("Protocol mismatch"), Invalid.Legal());
	Invalid = View.Setup;
	++Invalid.WorldFormat;
	TestFalse(TEXT("World format"), Invalid.Legal());
	Invalid = View.Setup;
	Invalid.ContentId.Invalidate();
	TestFalse(TEXT("Unknown content"), Invalid.Legal());
	Invalid = View.Setup;
	Invalid.Guest.StartId = Invalid.Host.StartId;
	TestFalse(TEXT("Start collision"), Invalid.Legal());
	Invalid = View.Setup;
	Invalid.bEvents = not Invalid.bEvents;
	TestFalse(TEXT("Event mismatch"), Invalid.Legal());
	TestTrue(TEXT("Digest covers events"), Invalid.Hash() != Lock.Hash);
	Invalid = View.Setup;
	Invalid.Balance = ERTSVehicleBalance::Arcade;
	TestTrue(TEXT("Digest covers vehicle balance"), Invalid.Hash() != Lock.Hash);
	Invalid.Balance = static_cast<ERTSVehicleBalance>(255);
	TestFalse(TEXT("Reject invalid balance"), Invalid.Legal());
	TestEqual(TEXT("Digest round trip"), FRTSLobbyDigest::From(Lock.Hash).Text(), Lock.Hash);
	TestEqual(TEXT("Locked"), View.Apply(1, Edit), FString(TEXT("Locked")));
	TestFalse(TEXT("Bad digest"), Lock.Ack(2, TEXT("bad")));
	TestTrue(TEXT("Guest first"), Lock.Ack(2, Lock.Hash));
	TestFalse(TEXT("Duplicate"), Lock.Ack(2, Lock.Hash));
	TestFalse(TEXT("Early grant"), Lock.GuestGrant.IsValid());
	TestTrue(TEXT("Host"), Lock.Ack(1, Lock.Hash));
	const auto Grant = Lock.GuestGrant;
	const auto Nonce = Lock.Nonce;
	TestFalse(TEXT("Cross-seat"), Lock.Receipt(1, Grant));
	TestTrue(TEXT("Guest receipt"), Lock.Receipt(2, Grant));
	TestFalse(TEXT("Early consume"), Lock.Consume(2, Grant));
	TestTrue(TEXT("Host receipt"), Lock.Receipt(1, Lock.HostGrant));
	TestTrue(TEXT("Consume"), Lock.Consume(2, Grant));
	TestFalse(TEXT("Replay"), Lock.Consume(2, Grant));
	View.Occupy(2, FString());
	Lock.Abort(View);
	TestFalse(TEXT("Disconnect unlocks"), View.bLocked || View.Ready || Lock.HostGrant.IsValid());
	TestFalse(TEXT("Old round"), Lock.Matches(Nonce, Edit.Revision));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyFilmVoteTest, "RTS.Net.Lobby.FilmVote",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyFilmVoteTest::RunTest(const FString&)
{
	auto View = RTSLobbyTests::Pair();
	View.Ready = 3;
	const auto Before = View;
	const auto GuestVote = View.Request(2, ERTSLobbyAction::SetSkipFilms);
	TestTrue(TEXT("Request asks for the other state"), GuestVote.bSkipFilms);
	TestTrue(TEXT("Host votes"), View.Apply(1, View.Request(1, ERTSLobbyAction::SetSkipFilms)).IsEmpty());
	TestEqual(TEXT("Only the own seat"), int32(View.SkipFilms), 1);
	TestFalse(TEXT("A vote alone is a new view"), View == Before);
	TestTrue(TEXT("Guest votes in the same moment"), View.Apply(2, GuestVote).IsEmpty());
	TestEqual(TEXT("Both"), int32(View.SkipFilms), 3);
	TestEqual(TEXT("Ready kept"), int32(View.Ready), 3);
	TestEqual(TEXT("One revision per vote"), View.Revision, Before.Revision + 2);
	View.Apply(2, GuestVote);
	TestEqual(TEXT("Same vote again changes nothing"), View.Revision, Before.Revision + 2);
	TestEqual(TEXT("Start on unseen votes"), View.Apply(1, Before.Request(1, ERTSLobbyAction::Start)), FString(TEXT("Stale")));
	auto Foreign = GuestVote;
	Foreign.Lobby = FGuid::NewGuid();
	TestEqual(TEXT("Other lobby"), View.Apply(2, Foreign), FString(TEXT("Stale")));
	const auto TakeBack = View.Request(2, ERTSLobbyAction::SetSkipFilms);
	TestTrue(TEXT("Taken back"), View.Apply(2, TakeBack).IsEmpty() && View.SkipFilms == 1 && View.Ready == 3);
	View.Apply(2, View.Request(2, ERTSLobbyAction::SetSkipFilms));
	auto Edit = View.Request(1, ERTSLobbyAction::EditShared);
	Edit.Shared.Difficulty = ERTSGameDifficulty::Hard;
	View.Apply(1, Edit);
	TestTrue(TEXT("An edit clears ready, not the votes"), View.Ready == 0 && View.SkipFilms == 3);
	View.Occupy(2, FString());
	TestEqual(TEXT("Leaving clears the own vote"), int32(View.SkipFilms), 1);
	TestEqual(TEXT("Empty seat"), View.Apply(2, View.Request(2, ERTSLobbyAction::SetSkipFilms)), FString(TEXT("Seat")));
	View.Occupy(2, TEXT("Next"));
	TestEqual(TEXT("Next guest has not voted"), int32(View.SkipFilms), 1);
	View.bLocked = true;
	TestEqual(TEXT("Locked"), View.Apply(2, View.Request(2, ERTSLobbyAction::SetSkipFilms)), FString(TEXT("Locked")));
	TestEqual(TEXT("Locked vote ignored"), int32(View.SkipFilms), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyFilmFreezeTest, "RTS.Net.Lobby.FilmFreeze",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyFilmFreezeTest::RunTest(const FString&)
{
	constexpr uint8 Both = 3;
	auto View = RTSLobbyTests::Pair();
	FRTSLobbyLock Lock;
	// From both votes down, so an earlier agreement must not survive into the next freeze.
	for (int32 Votes = Both; Votes >= 0; --Votes)
	{
		View.SkipFilms = uint8(Votes);
		Lock.Freeze(View);
		TestTrue(*FString::Printf(TEXT("Freeze votes %d"), Votes), View.Setup.bSkipFilms == (Votes == Both));
		TestTrue(TEXT("Legal"), View.Setup.Legal());
		auto Other = View.Setup;
		Other.bSkipFilms = not Other.bSkipFilms;
		TestTrue(TEXT("Digest covers the films"), Other.Hash() != Lock.Hash);
	}
	constexpr uint8 FilmSchema = 4;
	TestEqual(TEXT("Schema"), int32(View.Setup.Schema), int32(FilmSchema));
	auto Old = View.Setup;
	--Old.Schema;
	TestFalse(TEXT("Older schema"), Old.Legal());
	View.SkipFilms = Both;
	Lock.Freeze(View);
	Lock.Abort(View);
	TestTrue(TEXT("Abort keeps the votes, not the agreement"), View.SkipFilms == Both && not View.Setup.bSkipFilms);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyFilmWireTest, "RTS.Net.Lobby.FilmWire",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyFilmWireTest::RunTest(const FString&)
{
	const auto Travels = [](FRTSLobbyView View, const uint8 Present, const uint8 Votes)
	{
		View.Present = Present;
		View.SkipFilms = Votes;
		TArray<uint8> Data;
		FMemoryWriter Writer(Data);
		bool bSuccess = false;
		View.NetSerialize(Writer, nullptr, bSuccess);
		FRTSLobbyView Remote;
		FMemoryReader Reader(Data);
		Remote.NetSerialize(Reader, nullptr, bSuccess);
		return bSuccess && Reader.AtEnd() && Remote == View && Remote.SkipFilms == Votes;
	};
	const auto View = RTSLobbyTests::Pair();
	constexpr uint8 Both = 3;
	for (uint8 Votes = 0; Votes <= Both; ++Votes)
	{
		TestTrue(*FString::Printf(TEXT("Round trip %d"), int32(Votes)), Travels(View, Both, Votes));
	}
	TestFalse(TEXT("Unknown seat"), Travels(View, Both, 4));
	TestFalse(TEXT("Vote of an empty seat"), Travels(View, RTSLobby::Host, RTSLobby::Guest));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyFilmTextTest, "RTS.Net.Lobby.FilmText",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyFilmTextTest::RunTest(const FString&)
{
	auto View = RTSLobbyTests::Pair();
	const auto Reads = [&View](const uint8 Votes, const uint8 Seat)
	{
		View.SkipFilms = Votes;
		return RTSCoopLobbyUI::FilmVoteText(View, Seat).ToString();
	};
	const FString NeedBoth = TEXT("Both players must choose this.");
	const FString Skipped = TEXT("Both players want to instantly skip all cinematics.");
	TestEqual(TEXT("Nobody"), Reads(0, 1), NeedBoth);
	TestEqual(TEXT("Host waits"), Reads(1, 1), FString(TEXT("Waiting for Guest to agree.")));
	TestEqual(TEXT("Guest is asked"), Reads(1, 2), FString(TEXT("Host wants to skip all cinematics.")));
	TestEqual(TEXT("Guest waits"), Reads(2, 2), FString(TEXT("Waiting for Host to agree.")));
	TestEqual(TEXT("Host is asked"), Reads(2, 1), FString(TEXT("Guest wants to skip all cinematics.")));
	TestTrue(TEXT("Both"), Reads(3, 1) == Skipped && Reads(3, 2) == Skipped);
	View.Occupy(2, FString());
	TestEqual(TEXT("Alone"), Reads(1, 1), NeedBoth);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyViewTest, "RTS.Net.Lobby.View",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyViewTest::RunTest(const FString&)
{
	auto View = RTSLobbyTests::Pair();
	TArray<FString> Vectors;
	const FString File = FPaths::ProjectDir() / TEXT("Source/Tools/Multiplayer/lobby_known_bytes.txt");
	if (not FFileHelper::LoadFileToStringArray(Vectors, *File) || Vectors.Num() != 4)
	{
		AddError(TEXT("Missing lobby vectors"));
		return false;
	}
	View.Lobby = FGuid(1, 2, 3, 4);
	View.Setup.ContentId = View.Lobby;
	View.Setup.MatchNonce = FGuid(5, 6, 7, 8);
	View.Setup.Seed = 7;
	View.Setup.bSkipFilms = true;
	View.Setup.Guest.Choices.Choose(FTrainingOption(EAllUnitType(3), 9), EUnitVariant::VariantB);
	View.Setup.Guest.Choices.Choose(FTrainingOption(EAllUnitType(3), 5), EUnitVariant::VariantC);
	const auto SetupBytes = View.Setup.Bytes();
	TestEqual(TEXT("canonical setup"), BytesToHex(SetupBytes.GetData(), SetupBytes.Num()), Vectors[0]);
	View.Ready = 2;
	View.SkipFilms = 1;
	View.Setup.Shared.Personality = ESkirmishPersonality::Steamroller;
	TArray<uint8> Data;
	FMemoryWriter Writer(Data);
	bool bSuccess = false;
	View.NetSerialize(Writer, nullptr, bSuccess);
	TestTrue(TEXT("Write"), bSuccess);
	TestEqual(TEXT("public view"), BytesToHex(Data.GetData(), Data.Num()), Vectors[1]);
	FGuid Reservation(9, 10, 11, 12);
	const FString KeyText = TEXT("000102030405060708090A0B0C0D0E0F101112131415161718191A1B1C1D1E1F");
	auto PublicKey = FRTSLobbyDigest::From(KeyText);
	TestEqual(TEXT("public key round trip"), PublicKey.Text(), KeyText);
	TArray<uint8> GrantFields;
	FMemoryWriter GrantWriter(GrantFields);
	GrantWriter << Reservation << PublicKey.First << PublicKey.Second;
	TestEqual(TEXT("private travel fields"), BytesToHex(GrantFields.GetData(), GrantFields.Num()), Vectors[2]);
	GrantFields.Reset();
	FMemoryWriter AckWriter(GrantFields);
	AckWriter << PublicKey.First << PublicKey.Second;
	TestEqual(TEXT("guest public fields"), BytesToHex(GrantFields.GetData(), GrantFields.Num()), Vectors[3]);
	FRTSLobbyView Remote;
	FMemoryReader Reader(Data);
	Remote.NetSerialize(Reader, nullptr, bSuccess);
	TestTrue(TEXT("Atomic view"), bSuccess && Reader.AtEnd() && View == Remote);
	TestEqual(TEXT("Host"), Remote.HostName, FString(TEXT("Host")));
	TestEqual(TEXT("Host seat"), int32(Remote.Setup.Host.Seat), 1);
	TestEqual(TEXT("Tooltip"), FString(RTSLobby::HostTip),
		FString(TEXT("The host does most of the game simulation and should be the person with the most powerful PC.")));
	TestEqual(TEXT("Sanitize"), RTSLobby::CleanName(TEXT(" Hero!\n123")), FString(TEXT("Hero123")));
	TestEqual(TEXT("Nameless"), RTSLobby::CleanName(TEXT(" -?= ")), FString(TEXT("Player")));
	Data.Pop();
	FMemoryReader Truncated(Data);
	Remote.NetSerialize(Truncated, nullptr, bSuccess);
	TestFalse(TEXT("Truncated"), bSuccess);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSPlayerNameTest, "RTS.Net.Lobby.PlayerName",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRTSPlayerNameTest::RunTest(const FString&)
{
	const FString Accented = TEXT("J\u00E4ger O'Neil 7");
	TestEqual(TEXT("typing keeps the space"), RTSPlayerName::Filter(TEXT("  Old  ")), FString(TEXT("Old ")));
	TestEqual(TEXT("limit"), RTSPlayerName::Filter(FString::ChrN(40, 'W')).Len(), RTSPlayerName::MaxLength);
	TestEqual(TEXT("limit counts kept letters"), RTSPlayerName::Clean(TEXT("????????????????????Bert")), FString(TEXT("Bert")));
	TestEqual(TEXT("marks alone"), RTSPlayerName::Clean(TEXT(" -_. ")), FString());
	TestEqual(TEXT("url round trip"), RTSPlayerName::Decode(RTSPlayerName::Encode(Accented)), Accented);
	TestEqual(TEXT("hostile option"), RTSPlayerName::Decode(BytesToHex((const uint8*)"A?game=x", 8)), FString(TEXT("Agamex")));
	TestEqual(TEXT("not hex"), RTSPlayerName::Decode(TEXT("ZZ")), FString());
	TestEqual(TEXT("odd"), RTSPlayerName::Decode(TEXT("414")), FString());
	TestEqual(TEXT("too long"), RTSPlayerName::Decode(FString::ChrN(400, '4')), FString());
	TestTrue(TEXT("fits the wire"), RTSPlayerName::MaxLength <= RTSLobby::NameLimit);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLanKeyTest, "RTS.Net.Lobby.KeyAgreement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRTSLanKeyTest::RunTest(const FString&)
{
	FRTSLanAgreement Host, Guest;
	FString First, Second;
	const auto Match = FGuid::NewGuid();
	const auto Reservation = FGuid::NewGuid();
	TArray<uint8> Left, Right;
	TestTrue(TEXT("ephemeral"), Host.Generate(First) && Guest.Generate(Second) && First != Second);
	TestTrue(TEXT("same key"), Host.Derive(Second, Match, Reservation, Left)
		&& Guest.Derive(First, Match, Reservation, Right) && Left == Right);
	TestTrue(TEXT("different reservation"), Guest.Derive(First, Match, FGuid::NewGuid(), Right) && Left != Right);
	TestFalse(TEXT("reflection"), Host.Derive(First, Match, Reservation, Right));
	TestFalse(TEXT("low order"), Host.Derive(FString::ChrN(64, '0'), Match, Reservation, Right));
	return true;
}

#endif
