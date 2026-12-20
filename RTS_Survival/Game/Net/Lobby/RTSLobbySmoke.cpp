#include "RTSLobbySmoke.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTSLobbyService.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTSCoopLobby.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

namespace RTSLobbyDrive
{
	constexpr uint32 Initial = 2;
	constexpr uint32 SharedCount = 4;
	constexpr uint32 Edits = 8;
	constexpr uint32 Last = Initial + Edits;
	constexpr double Milliseconds = 1000;
	constexpr double Limit = 120;

	static FTrainingOption Pz38t()
	{
		return FTrainingOption(EAllUnitType::UNType_Tank, uint8(ETankSubtype::Tank_Pz38t));
	}

	static FString Snapshot(const FRTSLobbyView& View)
	{
		const auto& Shared = View.Setup.Shared;
		const auto& Guest = View.Setup.Guest.Choices;
		return FString::Printf(TEXT("%u-%u-%u-%u-%u-%u-%u-%u-%u-%u-%u"), View.Revision,
			View.Ready, View.Present, uint8(Shared.Difficulty), uint8(Shared.Personality), Shared.EnemyPalette,
			uint8(Guest.Faction), Guest.Palette, uint8(Guest.Commander), uint8(Guest.Support), uint8(Guest.Variant(Pz38t())));
	}

#if RTS_WITH_MAP_TESTS
	static uint8 PlayEnemyPalette()
	{
		// Stable lobby indices in picker order. Localised display names must never decide wire bytes.
		constexpr uint8 Camo = 0;
		constexpr uint8 Red = 1;
		constexpr uint8 Green = 3;
		constexpr uint8 Orange = 5;
		constexpr uint8 Purple = 6;
		constexpr uint8 Teal = 7;
		constexpr uint8 White = 8;
		static const TMap<FString, uint8> Choices =
		{
			{TEXT("Red"), Red}, {TEXT("Green"), Green}, {TEXT("Orange"), Orange},
			{TEXT("Purple"), Purple}, {TEXT("Teal"), Teal}, {TEXT("White"), White}
		};
		FString Name;
		return FParse::Value(FCommandLine::Get(), TEXT("NetSmokeEnemyColor="), Name) ? Choices.FindRef(Name) : Camo;
	}

	static void ApplyPlayPalette(FRTSLobbyRequest& Input, const uint32 Step)
	{
		// Each edit must advance the revision, even for camo or green. Keep the guest's initial blue
		// and split the support and tank choices between its two edits.
		constexpr uint32 HostColourStep = 0;
		constexpr uint32 FinalEnemyStep = 3;
		constexpr uint32 GuestColourStep = 5;
		constexpr uint8 Blue = 2;
		constexpr uint8 Yellow = 4;
		switch (Step)
		{
		case HostColourStep:
			Input.Action = ERTSLobbyAction::EditSelf;
			Input.Self.Palette = Yellow;
			break;
		case FinalEnemyStep:
			Input.Shared.Difficulty = ERTSGameDifficulty::Hard;
			Input.Shared.EnemyPalette = PlayEnemyPalette();
			break;
		case GuestColourStep:
			Input.Self.Palette = Blue;
			Input.Self.Support = ERTSCard::Card_Train_JagerKar98;
			break;
		default:
			break;
		}
	}
#endif

	static FRTSLobbyRequest Edit(const FRTSLobbyView& View, const uint8 Seat)
	{
		const uint32 Step = View.Revision - Initial;
		auto Input = View.Request(Seat, Step < SharedCount ? ERTSLobbyAction::EditShared : ERTSLobbyAction::EditSelf);
		switch (Step)
		{
		case 0:
			Input.Shared.Difficulty = ERTSGameDifficulty::Hard;
			break;
		case 1:
			Input.Shared.Personality = ESkirmishPersonality::Aggressive;
			break;
		case 2:
			Input.Shared.EnemyPalette = 3;
			break;
		case 3:
			Input.Shared.EnemyPalette = 0;
			break;
		case 4:
			Input.Self.Faction = ERTSFaction::GerStrikeDivision;
			break;
		case 5:
			Input.Self.Palette = 4;
			break;
		case 6:
			Input.Self.Commander = ERTSCommander::LuftwaffeLiaison;
			break;
		case 7:
			Input.Self.Support = ERTSCard::Card_Train_JagerKar98;
			Input.Self.Choose(Pz38t(), EUnitVariant::VariantA);
			break;
		default:
			Input.Action = ERTSLobbyAction::Start;
			break;
		}
#if RTS_WITH_MAP_TESTS
		if (FParse::Param(FCommandLine::Get(), TEXT("NetSmokePlay")))
		{
			ApplyPlayPalette(Input, Step);
		}
#endif
		return Input;
	}
}

ARTSCoopBrowserMode::ARTSCoopBrowserMode()
{
	DefaultPawnClass = nullptr;
	bStartPlayersAsSpectators = true;
	HUDClass = nullptr;
}

void ARTSCoopBrowserMode::StartPlay()
{
	Super::StartPlay();
	if (RTSLobby::Fixture())
	{
		// Deliberately disagree before freezing to catch either seat using its local preference.
		if (auto* const Instance = Cast<URTSGameInstance>(GetGameInstance()))
		{
			Instance->SetVehicleBalance(FParse::Param(FCommandLine::Get(), TEXT("NetSmokeHost"))
				? ERTSVehicleBalance::Arcade : ERTSVehicleBalance::Realistic);
		}
		GetGameInstance()->GetSubsystem<URTSLobbyService>()->Open();
	}
}

FRTSLobbySmoke::FRTSLobbySmoke()
{
	FParse::Value(FCommandLine::Get(), TEXT("M3Case="), M_Case);
	bM_Host = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeHost"));
	M_Start = FPlatformTime::Seconds();
}

void FRTSLobbySmoke::Row(const FString& Check, const FString& Expected, const FString& Observed)
{
	const double HostMs = bM_Host ? FPlatformTime::Seconds() * RTSLobbyDrive::Milliseconds : 0;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE M3 stage=Lobby run=%s case=%s side=%s round=1 generation=1 tick=0 host_ms=%.3f sequence=%u check=%s expected=%s observed=%s"),
		*RTSLobby::RunTag(), *M_Case, bM_Host ? TEXT("host") : TEXT("client"), HostMs, ++M_Sequence,
		*Check, *Expected, *Observed);
}

void FRTSLobbySmoke::Listening()
{
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LOBBY_READY run=%s"), *RTSLobby::RunTag());
}

void FRTSLobbySmoke::Discover(URTSLobbyService& Service)
{
	if (Service.State() == ERTSLobbyState::Idle && not bM_Started)
	{
		bM_Started = true;
		if (not bM_Host && FParse::Param(FCommandLine::Get(), TEXT("NetSmokeRecover")))
		{
			const bool bRecovered = Service.RecoverReturn();
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE recovery ok=%d pid=%u"), int32(bRecovered), FPlatformProcess::GetCurrentProcessId());
			return;
		}
		bM_Host ? Service.Host() : Service.Refresh();
		return;
	}
	if (Service.State() != ERTSLobbyState::Results || bM_Host || M_Searches >= 2)
	{
		return;
	}
	Row(TEXT("Search") + LexToString(++M_Searches), TEXT("1"), LexToString(Service.Listings().Num()));
	if (M_Searches == 1)
	{
		Service.Refresh();
		return;
	}
	if (Service.Listings().Num() == 1)
	{
		Service.Join(Service.Listings()[0].Handle);
	}
}

void FRTSLobbySmoke::Probe(ARTSCoopLobbyPlayerController& Player, const FRTSLobbyView& View)
{
	bM_Probed = true;
	if (bM_Host)
	{
		Player.ServerRequest(View.Request(Player.Seat(), ERTSLobbyAction::Start));
		return;
	}
	auto Input = View.Request(Player.Seat(), ERTSLobbyAction::EditShared);
	Input.Shared.Difficulty = ERTSGameDifficulty::Ironman;
	Player.ServerRequest(Input);
	Player.ServerRequest(View.Request(Player.Seat(), ERTSLobbyAction::Start));
	Input = View.Request(Player.Seat(), ERTSLobbyAction::EditSelf);
	Input.Self.Palette = View.Setup.Host.Choices.Palette;
	Player.ServerRequest(Input);
	Input.Self.Palette = 0;
	Player.ServerRequest(Input);
	Input.Self.Palette = 3;
	--Input.Revision;
	Player.ServerRequest(Input);
}

void FRTSLobbySmoke::Rejected(const FString& Reason, const bool bUnchanged)
{
	Row(TEXT("Reject") + LexToString(++M_Rejected), TEXT("unchanged"), bUnchanged ? Reason : TEXT("Mutation"));
}

void FRTSLobbySmoke::Refused(const FString& Reason, const uint32 Revision)
{
	if (bM_Finished)
	{
		return;
	}
	Row(TEXT("Refusal") + LexToString(++M_Refused), LexToString(Revision), Reason);
	bM_Aborted = Reason == TEXT("SetupHash");
}

void FRTSLobbySmoke::Accepted(const FRTSLobbyView& Before, const FRTSLobbyView& After,
	const uint8 Seat, const ERTSLobbyAction Action)
{
	using namespace RTSLobbyDrive;
	if (After.Revision != Before.Revision)
	{
		M_EditTime = FPlatformTime::Seconds();
		M_Observed = After.Revision;
		Row(TEXT("View") + LexToString(After.Revision - Initial), TEXT("0"), Snapshot(After));
		Row(TEXT("Edit") + LexToString(After.Revision - Initial), LexToString(int32(Before.Ready)),
			FString::Printf(TEXT("%d-%d-%d"), Seat, int32(Action), After.Ready));
	}
	if (Seat != RTSLobby::Guest || Action != ERTSLobbyAction::SetReady)
	{
		return;
	}
	if (M_EditTime > 0)
	{
		Row(TEXT("Converge") + LexToString(After.Revision - Initial), TEXT("2000"),
			LexToString((FPlatformTime::Seconds() - M_EditTime) * Milliseconds));
		M_EditTime = 0;
	}
	if (Before.Ready == 3 && After.Ready == 3)
	{
		M_Confirmed = After.Revision;
		if (M_Confirmed >= Initial + SharedCount && M_Confirmed < Last && M_Both != M_Confirmed)
		{
			M_Both = M_Confirmed;
			Row(TEXT("Both") + LexToString(M_Confirmed - Initial), TEXT("3"), LexToString(int32(After.Ready)));
		}
	}
}

void FRTSLobbySmoke::Advance(ARTSCoopLobbyPlayerController& Player, const FRTSLobbyView& View)
{
	using namespace RTSLobbyDrive;
	if (View.Revision < Initial || View.Revision > Last || View.bLocked)
	{
		return;
	}
	if (M_Observed != View.Revision)
	{
		M_Observed = View.Revision;
		Row(TEXT("View") + LexToString(View.Revision - Initial), TEXT("0"), Snapshot(View));
	}
	if (not bM_Probed)
	{
		Probe(Player, View);
		return;
	}
	if (M_Refused < (bM_Host ? 1 : 5))
	{
		return;
	}
	if (M_Acted != View.Revision && View.Ready == (bM_Host ? RTSLobby::Guest : 0))
	{
		M_Acted = View.Revision;
		Player.ServerRequest(View.Request(Player.Seat(), ERTSLobbyAction::SetReady));
		return;
	}
	if (View.Ready != 3 || M_Both == View.Revision)
	{
		return;
	}
	if (bM_Host && M_Confirmed != View.Revision)
	{
		return;
	}
	M_Both = View.Revision;
	Row(TEXT("Both") + LexToString(View.Revision - Initial), TEXT("3"), LexToString(int32(View.Ready)));
	if (not bM_Host)
	{
		auto Confirm = View.Request(Player.Seat(), ERTSLobbyAction::SetReady);
		Confirm.bReady = true;
		Player.ServerRequest(Confirm);
		return;
	}
	if (View.Revision - Initial < SharedCount || View.Revision == Last)
	{
		Player.ServerRequest(Edit(View, Player.Seat()));
	}
}

void FRTSLobbySmoke::Drive(URTSLobbyService& Service, UWorld& World)
{
	using namespace RTSLobbyDrive;
	if (bM_Finished || Service.State() == ERTSLobbyState::InMatch || URTSLobbyService::Frozen(&World))
	{
		return;
	}
	if (FPlatformTime::Seconds() - M_Start > Limit)
	{
		bM_Finished = true;
		Row(TEXT("Timeout"), TEXT("0"), TEXT("1"));
		FPlatformMisc::RequestExitWithStatus(false, 1);
		return;
	}
	Discover(Service);
	auto* const State = World.GetGameState<ARTSCoopLobbyGameState>();
	auto* const Player = Cast<ARTSCoopLobbyPlayerController>(World.GetFirstPlayerController());
	if (not State || not Player || not Player->Seat() || State->View.Present != 3)
	{
		return;
	}
	for (TActorIterator<ARTSNetStateChannel> Channel(&World); Channel; ++Channel)
	{
		++M_Channels;
	}
	const FRTSLobbyView View = State->View;
	if (bM_Aborted && not View.bLocked && View.Ready == 0 && View.Revision == Last + 1)
	{
		Finish();
		return;
	}
	Advance(*Player, View);
	if (not bM_Host && M_Both == View.Revision && View.Revision >= Initial + SharedCount
		&& View.Revision < Last && M_Confirmed != View.Revision)
	{
		M_Confirmed = View.Revision;
		Player->ServerRequest(Edit(View, Player->Seat()));
	}
}

void FRTSLobbySmoke::Finish()
{
	bM_Finished = true;
	Row(TEXT("Unlocked"), TEXT("0"), LexToString(M_Channels));
	const int32 Ensures = int32(FDebug::GetNumEnsureFailures());
	const int32 Failed = int32(Ensures != 0 || M_Channels != 0 || not BadHash());
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE RESULT %s run=%s side=%s checks_failed=%d ensures=%d digests=0 units=0"),
		Failed ? TEXT("FAIL") : TEXT("PASS"), *RTSLobby::RunTag(), bM_Host ? TEXT("host") : TEXT("client"),
		Failed, Ensures);
	constexpr float HostDelay = 4.f;
	constexpr float GuestDelay = 2.f;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Failed](float)
	{
		FPlatformMisc::RequestExitWithStatus(false, uint8(Failed));
		return false;
	}), bM_Host ? HostDelay : GuestDelay);
}
