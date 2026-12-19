#include "CoopMatchContext.h"
#include "../../Net/State/RTSNetWorldRecords.h"
#include "../Players/Films/CoopFilmCatalogue.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopDeliveryTest, "RTS.Coop.Integration.OrderedWorld",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopDeliveryTest::RunTest(const FString&)
{
	using Kind = ERTSNetWorldRecordKind;
	FRTSNetHostWorldRecords Host;
	FCoopBayLook Bay;
	Bay.Generation = 5;
	Bay.Holder = Bay.ProgressOwner = 2;
	Bay.Capturer = 1;
	Bay.Phase = ESupplyPointState::PreparingSupplies;
	Bay.Deadline = 8000;
	Bay.Fraction = 32000;
	Bay.Rate = -100;
	Bay.Stamp = 200;
	const auto Supply = CoopPlayerWire::Bay(Bay).Data;
	const FCoopMissionCodec Delta{ECoopPacket::Delta, 2, 1, 2, 200,
		{{ECoopRow::Timer, 1, {2, 100, 8000, 0, 1000, 0, 8100}}}};
	CoopMissionWire::FParts Parts;
	if (not Delta.Encode(Parts) || Parts.Num() != 1)
	{
		AddError(TEXT("Missing timer delta"));
		return false;
	}
	const auto& Mission = Parts[0];
	TestFalse(TEXT("wrong family"), Host.AddCoop(Kind::RuntimeActor, Mission));
	TestFalse(TEXT("empty"), Host.AddCoop(Kind::MissionState, {}));
	TestTrue(TEXT("mission"), Host.AddCoop(Kind::MissionState, Mission));
	TestTrue(TEXT("supply"), Host.AddCoop(Kind::CoopSupplyBay, Supply));
	TArray<uint8> Bytes;
	TArray<FRTSNetWorldRecord> Rows;
	if (not Host.BuildMessage(Bytes) || not FRTSNetWorldRecordWire::TryRead(Bytes.GetData(), Bytes.Num(), Rows)
		|| Rows.Num() != 2)
	{
		AddError(TEXT("Missing co-op world records"));
		return false;
	}
	FString Expected;
	const FString File = FPaths::ProjectDir() / TEXT("Source/Tools/Multiplayer/coop_known_bytes.txt");
	TestTrue(TEXT("world vector exists"), FFileHelper::LoadFileToString(Expected, *File));
	TestEqual(TEXT("ordered wire"), BytesToHex(Bytes.GetData(), Bytes.Num()), Expected.TrimStartAndEnd());
	TestTrue(TEXT("preserve mission"), Rows[0].Kind == Kind::MissionState && Rows[0].Body == Mission);
	TestTrue(TEXT("preserve supply"), Rows[1].Kind == Kind::CoopSupplyBay && Rows[1].Body == Supply);
	TestFalse(TEXT("no resend"), Host.BuildMessage(Bytes));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopFilmJournalTest, "RTS.Coop.Integration.Ballot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopFilmJournalTest::RunTest(const FString&)
{
	FCoopPlayers Host;
	FCoopPlayers Guest;
	auto* Data = NewObject<UCoopFilmCatalogue>();
	constexpr int32 Duration = 9000;
	Data->Opening.Shots.AddDefaulted_GetRef().DurationMs = Duration;
	Host.Catalogue = Data;
	Guest.Catalogue = Data;
	Host.Films.Duration = [](uint8) { return int64(Duration); };
	Host.Clock.Generation = Host.Clock.Round = 1;
	Host.Clock.bGuestConnected = true;
	Host.Films.RequestFilm({FCoopFilmDirector::Opening, 1, 0, 0});
	Host.Films.Step(Host.Clock);
	Host.Clock.Now = FCoopFilmDirector::Lead + FCoopFilmDirector::Hold;
	Host.Films.Step(Host.Clock);
	const auto Instance = Host.Films.State().Instance;
	TestTrue(TEXT("first hold"), Host.Films.Vote(1, {Instance, 1, 1, true}));
	TestTrue(TEXT("first row"), Guest.ReadJournal(Host.JournalFilm(Host.Films.State())));
	TestTrue(TEXT("one keeps playing"), Guest.Applied.Votes == 1 && not Guest.Applied.Skip);
	FRTSControlHeader Header;
	Header.Kind = ERTSControl::CoopFilmVote;
	auto Body = CoopPlayerWire::Vote(Instance);
	TestTrue(TEXT("second hold"), CoopPlayerWire::Receive(Host.Films, Header, Body));
	TestTrue(TEXT("both row"), Guest.ReadJournal(Host.JournalFilm(Host.Films.State())));
	TestTrue(TEXT("shared skip"), Guest.Applied.Skip > Host.Clock.Now && Guest.Applied.Skip == Host.Films.State().Skip);
	Body.Data.Pop();
	TestFalse(TEXT("no incomplete hold"), CoopPlayerWire::Receive(Host.Films, Header, Body));
	return true;
}
#endif
