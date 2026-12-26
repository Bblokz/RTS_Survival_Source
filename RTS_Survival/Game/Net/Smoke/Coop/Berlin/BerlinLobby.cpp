#include "RTSCoopBerlinCheckSubsystem.h"

#if RTS_WITH_MAP_TESTS
#include "BerlinLan.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopLobby.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"
#include "RTS_Survival/Game/Coop/Players/Films/CoopFilmPresenter.h"
#include "RTS_Survival/Game/UserSettings/LobbyProfile/RTSLobbyProfile.h"

namespace BerlinLobby
{
	static FString Option(const TCHAR* Key)
	{
		FString Value;
		FParse::Value(FCommandLine::Get(), Key, Value);
		return Value;
	}

	static ERTSFaction Faction(const bool bHost)
	{
		const FString Name = Option(bHost ? TEXT("BerlinHostFaction=") : TEXT("BerlinGuestFaction="));
		if (Name.Contains(TEXT("Strike")))
		{
			return ERTSFaction::GerStrikeDivision;
		}
		return Name.Contains(TEXT("Italian")) ? ERTSFaction::GerItalianFaction : ERTSFaction::GerBreakthroughDoctrine;
	}

	// Test switches for a custom skirmish map: a team digit for each of the four players and the AI armies by enum name.
	// "-RTSSkirmishTeams=1122 -RTSSkirmishAI=Soviet+StrikeDivision"
	static FRTSCoopSkirmish Skirmish(const int32 StartCount)
	{
		FRTSCoopSkirmish Result = FRTSCoopSkirmish::MakeFor(StartCount);
		const FString Teams = Option(TEXT("RTSSkirmishTeams="));
		if (Teams.IsEmpty())
		{
			return Result;
		}
		Result.RemoveAI(FRTSCoopSkirmish::FirstAI);
		TArray<FString> Armies;
		Option(TEXT("RTSSkirmishAI=")).ParseIntoArray(Armies, TEXT("+"));
		for (int32 Index = 0; Index < Armies.Num(); ++Index)
		{
			constexpr uint8 FirstAIColour = 5;
			Result.AddAI(FRTSCoopSkirmish::FirstAI + Index, ESkirmishAIFaction(StaticEnum<ESkirmishAIFaction>()
				->GetValueByNameString(Armies[Index])), uint8(FirstAIColour + Index));
		}
		for (int32 Index = 0; Index < Teams.Len(); ++Index)
		{
			Result.SetTeam(Index + 1, uint8(Teams[Index] - TEXT('0')));
		}
		return Result;
	}

	// Different commanders load different global abilities, which is what a real pair of players usually has.
	static ERTSCommander Commander(const bool bHost, const ERTSCommander Current)
	{
		const FString Name = Option(bHost ? TEXT("BerlinHostCommander=") : TEXT("BerlinGuestCommander="));
		const int64 Value = Name.IsEmpty() ? INDEX_NONE : StaticEnum<ERTSCommander>()->GetValueByNameString(Name);
		return Value == INDEX_NONE ? Current : ERTSCommander(Value);
	}

	static FRTSCoopShared Settings()
	{
		static const TArray<FString> Colours =
		{
			TEXT("Camo"), TEXT("Red"), TEXT("Blue"), TEXT("Green"), TEXT("Yellow"),
			TEXT("Orange"), TEXT("Purple"), TEXT("Teal"), TEXT("White")
		};
		FRTSCoopShared Result;
		Result.EnemyPalette = uint8(Colours.IndexOfByKey(Option(TEXT("BerlinEnemyColor="))));
		Result.Difficulty = ERTSGameDifficulty(StaticEnum<ERTSGameDifficulty>()->GetValueByNameString(
			Option(TEXT("BerlinDifficulty="))));
		Result.Personality = ESkirmishPersonality(StaticEnum<ESkirmishPersonality>()->GetValueByNameString(
			Option(TEXT("BerlinPersonality="))));
		const FString CustomMap = Option(TEXT("RTSCustomCoopMap="));
		const TArray<FRTSCoopCustomMap> Maps = CustomMap.IsEmpty() ? TArray<FRTSCoopCustomMap>() : FRTSCoopCustomMapSource::GetMaps();
		if (const auto* const Map = Maps.FindByPredicate([&CustomMap](const FRTSCoopCustomMap& Each) { return Each.Name == CustomMap; }))
		{
			Result.Map = ERTSCoopMap::Custom;
			Result.Custom = *Map;
			Result.Skirmish = Skirmish(Map->StartCount);
		}
		// "-RTSParisCoop" plays the same check match in Paris.
		if (FParse::Param(FCommandLine::Get(), TEXT("RTSParisCoop")))
		{
			Result.Map = ERTSCoopMap::Paris;
		}
		return Result;
	}

	static void Advance(ARTSCoopLobbyPlayerController& Player, const FRTSLobbyView& View)
	{
		constexpr uint8 Yellow = 4;
		constexpr uint8 Blue = 2;
		constexpr uint8 Both = RTSLobby::Host | RTSLobby::Guest;
		const uint8 Seat = Player.Seat();
		const bool bHost = Seat == RTSLobby::Host;
		if (not Seat || View.bLocked || View.Present != Both)
		{
			return;
		}
		if (not bHost && (View.Setup.Host.Choices.Palette != Yellow || View.Setup.Host.Choices.Faction != Faction(true)))
		{
			return;
		}
		auto Input = View.Request(Seat, ERTSLobbyAction::EditSelf);
		Input.Self.Faction = Faction(bHost);
		Input.Self.Commander = Commander(bHost, Input.Self.Commander);
		if (RTSLobbyProfile::IsStored())
		{
			// With -RTSLobbyProfile= the variants of that saved profile play along.
			Input.Self.Variants = RTSLobbyProfile::Variants(RTSLobbyProfile::Get(), Input.Self.Faction);
		}
		Input.Self.Palette = bHost ? Yellow : Blue;
		if (not (Input.Self == View.Setup.Row(Seat).Choices))
		{
			Player.ServerRequest(Input);
			return;
		}
		static const FRTSCoopShared Shared = Settings();
		if (not (Shared == View.Setup.Shared) && bHost)
		{
			Input.Action = ERTSLobbyAction::EditShared;
			Input.Shared = Shared;
			Player.ServerRequest(Input);
			return;
		}
		if (not (Shared == View.Setup.Shared) || View.Setup.Host.Choices.Faction != Faction(true)
			|| View.Setup.Guest.Choices.Faction != Faction(false) || View.Setup.Host.Choices.Palette != Yellow
			|| View.Setup.Guest.Choices.Palette != Blue)
		{
			return;
		}
		if ((View.Ready & Seat) == 0)
		{
			Player.ServerRequest(View.Request(Seat, ERTSLobbyAction::SetReady));
		}
		else if (bHost && View.Ready == Both)
		{
			Player.ServerRequest(View.Request(Seat, ERTSLobbyAction::Start));
		}
	}

	static void Skip(FRTSMatchStart& Start)
	{
		if (not Start.bReleased || not Start.Coop || not Start.Coop->Berlin
			|| not FParse::Param(FCommandLine::Get(), TEXT("BerlinSkipOpening")))
		{
			return;
		}
		const auto& Film = Start.Coop->Players.Applied;
		auto* Presenter = Start.Coop->Players.Presenter.Get();
		const uint8 Expected = Start.bHost ? 0 : RTSLobby::Host;
		if (Presenter && Film.Cue == FCoopFilmDirector::Opening && Film.Phase == ECoopFilmPhase::Playing
			&& Film.Votes == Expected)
		{
			constexpr double HoldSeconds = 1.25;
			Presenter->DriveHold(HoldSeconds);
		}
	}
}
#endif

bool URTSCoopBerlinPlaySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	return Super::ShouldCreateSubsystem(Outer) && FParse::Param(FCommandLine::Get(), TEXT("CoopBerlinPlay"));
#else
	return false;
#endif
}

TStatId URTSCoopBerlinPlaySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSCoopBerlinPlaySubsystem, STATGROUP_Tickables);
}

void URTSCoopBerlinPlaySubsystem::Tick(float)
{
#if RTS_WITH_MAP_TESTS
	auto* World = GetWorld();
	if (not World || not World->HasBegunPlay() || not World->GetGameInstance())
	{
		return;
	}
	if (auto* Start = FRTSMatchStart::Find(World); Start && Start->Coop)
	{
		if (not FParse::Param(FCommandLine::Get(), TEXT("CoopBerlinCheck")))
		{
			BerlinLobby::Skip(*Start);
		}
		return;
	}
	const double Now = FPlatformTime::Seconds();
	auto* Service = World->GetGameInstance()->GetSubsystem<URTSLobbyService>();
	if (not Service || Now < M_NextRequest || URTSLobbyService::Frozen(World))
	{
		return;
	}
	constexpr double RetrySeconds = 0.4;
	M_NextRequest = Now + RetrySeconds;
	const bool bHost = FParse::Param(FCommandLine::Get(), TEXT("BerlinHost"));
	if (World->GetOutermost()->GetName() == TEXT("/Engine/Maps/Entry") && not bM_Started
		&& Service->State() == ERTSLobbyState::Idle)
	{
		bM_Started = true;
		if (BerlinLan::RunTag().IsEmpty() || RTSLobby::RunTag() != BerlinLan::RunTag())
		{
			UE_LOG(LogTemp, Error, TEXT("Berlin LAN run tag missing. Integrate the map-test branch in RTSLobby::RunTag."));
			FPlatformMisc::RequestExitWithStatus(false, 1);
			return;
		}
		Service->Open();
		bHost ? Service->Host() : Service->Refresh();
		return;
	}
	if (not bHost && Service->State() == ERTSLobbyState::Results)
	{
		const auto& Games = Service->Listings();
		Games.Num() == 1 ? Service->Join(Games[0].Handle) : Service->Refresh();
		return;
	}
	auto* State = World->GetGameState<ARTSCoopLobbyGameState>();
	auto* Player = Cast<ARTSCoopLobbyPlayerController>(World->GetFirstPlayerController());
	if (not State || not Player || Service->State() != ERTSLobbyState::Lobby)
	{
		return;
	}
	if (bHost && not bM_Listening)
	{
		bM_Listening = true;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_READY run=%s"), *BerlinLobby::Option(TEXT("NetSmokeRunId=")));
	}
	BerlinLobby::Advance(*Player, State->View);
#endif
}
