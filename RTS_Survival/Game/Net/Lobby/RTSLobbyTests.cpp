#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "RTSLobbyService.h"
#include "Online/RTSLanAgreement.h"
#include "RTSCoopLobby.h"
#include "UI/W_CoopLobby.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/UserSettings/PlayerName/RTSPlayerName.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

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
			Pending.Add(MoveTemp(Done));
		}
		virtual TArray<FRTSLobbyListing> Results() const override
		{
			TArray<FRTSLobbyListing> Listings;
			Listings.AddDefaulted();
			return Listings;
		}
		virtual void Join(FGuid, FComplete Done) override
		{
			Pending.Add(MoveTemp(Done));
		}
		virtual bool Reconnect(UWorld&, const FString&) override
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRTSLobbyBackendTest, "RTS.Net.Lobby.Backend",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRTSLobbyBackendTest::RunTest(const FString&)
{
	auto* const Instance = NewObject<UGameInstance>();
	auto* const Service = NewObject<URTSLobbyService>(Instance);
	auto Backend = MakeShared<RTSLobbyTests::FBackend>();
	Service->M_Backend = Backend;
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
	Backend->Pending.Last()(true);
	TestTrue(TEXT("Stale success ignored"), Service->Listings().IsEmpty());
	TestEqual(TEXT("Named timeout"), Service->Status(), FString(TEXT("SearchTimeout")));
	Service->Back();
	Service->M_Backend = Backend;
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
	View.Setup.Guest.Choices.Choose(FTrainingOption(EAllUnitType(3), 9), EUnitVariant::VariantB);
	View.Setup.Guest.Choices.Choose(FTrainingOption(EAllUnitType(3), 5), EUnitVariant::VariantC);
	const auto SetupBytes = View.Setup.Bytes();
	TestEqual(TEXT("canonical setup"), BytesToHex(SetupBytes.GetData(), SetupBytes.Num()), Vectors[0]);
	View.Ready = 2;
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
