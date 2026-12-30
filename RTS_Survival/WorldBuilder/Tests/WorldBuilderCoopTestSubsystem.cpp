// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCoopTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/ShieldRail/Tests/ShieldRailCoopChecks.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopLobby.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/UserSettings/LobbyProfile/RTSLobbyProfile.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Skirmish/SkirmishOutcomeSubsystem.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopDirector.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopStatus.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMissionSubsystem.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderPlaySubsystem.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/SupplyCratePickup.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderCoopHud.h"
#include "WorldBuilderEditorTestPlaces.h"
#include "WorldBuilderOwnedUnitChecks.h"
#include "WorldBuilderTestChecks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "WorldBuilderTriggerTestParts.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldBuilderCoopTest, Log, All);

namespace WorldBuilderCoopTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("RTSWorldBuilderCoopTest");
	const TCHAR* const EndArgument = TEXT("RTSWorldBuilderCoopEnd=");
	const TCHAR* const MapArgument = TEXT("RTSCustomCoopMap=");
	const TCHAR* const Defeat = TEXT("defeat");
	const TCHAR* const Lobby = TEXT("lobby");

	constexpr double LobbySettleSeconds = 4.0;
	constexpr double MapSeconds = 6.0;
	constexpr double ForcesSeconds = 75.0;
	constexpr double RailSeconds = 77.0;
	constexpr double EndSeconds = 80.0;
	constexpr double ResultSeconds = 110.0;
	// The guest leaves first, so the host's exit does not cut its last checks short.
	constexpr double GuestExitDelay = 3.0;
	constexpr double HostExitDelay = 25.0;

	FString GetArgument(const TCHAR* const Key)
	{
		FString Value;
		FParse::Value(FCommandLine::Get(), Key, Value);
		return Value;
	}

	int32 CountCrates(const UWorld& World)
	{
		constexpr double NearCm = 2500.0;
		int32 Count = 0;
		for (TActorIterator<ASupplyCratePickup> Crate(&World); Crate; ++Crate)
		{
			const FVector2D Place(Crate->GetActorLocation());
			Count += FVector2D::Distance(Place, WorldBuilderEditorTestPlaces::CoopCratePlace) < NearCm ? 1 : 0;
		}
		return Count;
	}

	/** @return Null in co-op. */
	const FRTSCoopSkirmish* GetSkirmish(const UWorld& World)
	{
		const FRTSCoopMatchSetup* const Setup = URTSLobbyService::Frozen(&World);
		return Setup && Setup->Shared.IsSkirmish() ? &Setup->Shared.Skirmish : nullptr;
	}

	/** @return Whether a player must fall for the asked end: victory or defeat of the host, decided for both people. */
	bool GetMustFall(const FRTSCoopSkirmish& Skirmish, const int32 Player, const bool bHostLoses)
	{
		const uint8 HostTeam = Skirmish.At(1).Team;
		const uint8 GuestTeam = Skirmish.At(2).Team;
		const uint8 Team = Skirmish.At(Player).Team;
		if (not bHostLoses)
		{
			return Team != HostTeam;
		}
		return GuestTeam == HostTeam ? Team == HostTeam : Team != GuestTeam;
	}

	ANomadicVehicle* FindHeadquarters(const UWorld& World, const int32 Player)
	{
		for (TActorIterator<ANomadicVehicle> It(&World); It; ++It)
		{
			if (FRTSPlayers::GetOwningPlayerOfActor(*It) == Player)
			{
				return *It;
			}
		}
		return nullptr;
	}
}

bool UWorldBuilderCoopTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), WorldBuilderCoopTestPrivate::TestSwitch);
}

TStatId UWorldBuilderCoopTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderCoopTestSubsystem, STATGROUP_Tickables);
}

bool UWorldBuilderCoopTestSubsystem::GetIsHost() const
{
	return GetWorld()->GetNetMode() != NM_Client;
}

void UWorldBuilderCoopTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Details)
{
	M_FailedChecks += bCondition ? 0 : 1;
	UE_LOG(LogRTSWorldBuilderCoopTest, Display, TEXT("RTS_WORLDBUILDER_COOP_TEST check %s %s %s | %s"),
	       GetIsHost() ? TEXT("host") : TEXT("guest"), bCondition ? TEXT("ok") : TEXT("FAILED"), *Name, *Details);
}

void UWorldBuilderCoopTestSubsystem::Tick(const float DeltaTime)
{
	using namespace WorldBuilderCoopTestPrivate;
	const double Now = FPlatformTime::Seconds();
	if (M_ExitSeconds > 0.0)
	{
		if (Now > M_ExitSeconds)
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	KeepCameraStill();
	const FRTSMatchStart* const Start = FRTSMatchStart::Find(GetWorld());
	const UWorldBuilderPlaySubsystem* const Play = GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>();
	WatchLobby(Now);
	if (not Start || not Start->bReleased || not IsValid(Play) || not IsValid(Play->GetTerrain()))
	{
		return;
	}
	M_MatchStartSeconds = M_MatchStartSeconds > 0.0 ? M_MatchStartSeconds : Now;
	struct FStage
	{
		double Seconds = 0.0;
		void (UWorldBuilderCoopTestSubsystem::*Run)() = nullptr;
	};
	// "-RTSWorldBuilderCoopMore=300" plays that many seconds longer before the end, for a base to grow.
	const double MoreSeconds = FCString::Atod(*GetArgument(TEXT("RTSWorldBuilderCoopMore=")));
	const FStage Stages[] = {
		{MapSeconds, &UWorldBuilderCoopTestSubsystem::CheckMap},
		{ForcesSeconds, &UWorldBuilderCoopTestSubsystem::CheckForces},
		{RailSeconds + MoreSeconds, &UWorldBuilderCoopTestSubsystem::CheckRailBases},
		{EndSeconds + MoreSeconds, &UWorldBuilderCoopTestSubsystem::EndMatch},
		{ResultSeconds + MoreSeconds, &UWorldBuilderCoopTestSubsystem::CheckEnd}
	};
	WatchMessage();
	if (bM_DestroysBases)
	{
		DestroyBases();
	}
	if (Now - M_MatchStartSeconds > Stages[M_NextStage].Seconds)
	{
		(this->*Stages[M_NextStage++].Run)();
	}
}

void UWorldBuilderCoopTestSubsystem::WatchLobby(const double Now)
{
	using namespace WorldBuilderCoopTestPrivate;
	const ARTSCoopLobbyGameState* const State = GetWorld()->GetGameState<ARTSCoopLobbyGameState>();
	if (not IsValid(State))
	{
		return;
	}
	// With two players the match starts at once: the lobby is then gone before it has been laid out.
	if (GetArgument(EndArgument) != Lobby || bM_HasLobbyPicture)
	{
		return;
	}
	if (State->View.Setup.Shared.Map != ERTSCoopMap::Custom)
	{
		PickMapAlone();
		return;
	}
	M_LobbySeconds = M_LobbySeconds > 0.0 ? M_LobbySeconds : Now;
	if (Now - M_LobbySeconds < LobbySettleSeconds)
	{
		return;
	}
	bM_HasLobbyPicture = true;
	TakePicture(TEXT("lobby"));
	Finish();
}

void UWorldBuilderCoopTestSubsystem::PickMapAlone() const
{
	using namespace WorldBuilderCoopTestPrivate;
	const ARTSCoopLobbyGameState* const State = GetWorld()->GetGameState<ARTSCoopLobbyGameState>();
	ARTSCoopLobbyPlayerController* const Player = Cast<ARTSCoopLobbyPlayerController>(GetWorld()->GetFirstPlayerController());
	const TArray<FRTSCoopCustomMap> Maps = FRTSCoopCustomMapSource::GetMaps();
	const FRTSCoopCustomMap* const Map = Maps.FindByPredicate([](const FRTSCoopCustomMap& Each)
	{
		return Each.Name == GetArgument(MapArgument);
	});
	if (not Map || not IsValid(Player) || Player->Seat() != RTSLobby::Host)
	{
		return;
	}
	auto Input = State->View.Request(RTSLobby::Host, ERTSLobbyAction::EditShared);
	Input.Shared.Map = ERTSCoopMap::Custom;
	Input.Shared.Custom = *Map;
	Input.Shared.Skirmish = FRTSCoopSkirmish::MakeFor(Map->StartCount);
	if (Map->bIsSkirmish && Map->StartCount == RTSPlayers::MaxPlayers)
	{
		Input.Shared.Skirmish.AddAI(RTSPlayers::MaxPlayers, ESkirmishAIFaction::StrikeDivision, State->View.Setup.FreeColour());
	}
	Player->ServerRequest(Input);
}

void UWorldBuilderCoopTestSubsystem::KeepCameraStill() const
{
	// The mouse of whoever uses this PC would scroll the camera off the base; the minimap switches scrolling on again.
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (UPlayerCameraController* const Camera = IsValid(Player) ? Player->FindComponentByClass<UPlayerCameraController>() : nullptr)
	{
		Camera->SetIsEdgeScrollSuppressed(true);
	}
}

void UWorldBuilderCoopTestSubsystem::CheckView()
{
	const APawn* const Pawn = WorldBuilderTestChecks::GetPlayerCamera(*GetWorld());
	constexpr int32 HostPlayer = 1;
	constexpr int32 GuestPlayer = 2;
	const ANomadicVehicle* const Base =
		WorldBuilderCoopTestPrivate::FindHeadquarters(*GetWorld(), GetIsHost() ? HostPlayer : GuestPlayer);
	const bool bHasBoth = IsValid(Pawn) && IsValid(Base);
	constexpr double NearCm = 4000.0;
	const double Distance = bHasBoth ? FVector::Dist2D(Pawn->GetActorLocation(), Base->GetActorLocation()) : -1.0;
	const UWorldBuilderPlaySubsystem* const Play = GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>();
	const WorldBuilderTestChecks::FViewResult View = WorldBuilderTestChecks::MeasureView(*GetWorld(), *Play->GetTerrain());
	Check(bHasBoth && Distance < NearCm && View.GetIsGood(), TEXT("camera_is_at_the_base"),
	      FString::Printf(TEXT("%.0f cm away, %s"), Distance, *View.Details));
}

void UWorldBuilderCoopTestSubsystem::CheckMap()
{
	const UWorldBuilderPlaySubsystem* const Play = GetWorld()->GetSubsystem<UWorldBuilderPlaySubsystem>();
	const FString MapName = WorldBuilderCoopTestPrivate::GetArgument(WorldBuilderCoopTestPrivate::MapArgument);
	const TSharedPtr<FWorldBuilderDocument> Document = WorldBuilderTestChecks::LoadMapNamed(MapName);
	Check(Document.IsValid(), TEXT("map_file"), MapName);
	// A map of the game has no terrain data to compare its ground with.
	if (Play->GetTerrain()->GetIsBound())
	{
		const WorldBuilderTestChecks::FGroundResult Ground = WorldBuilderTestChecks::MeasureGround(*GetWorld(), *Play->GetTerrain());
		Check(Ground.GetIsGood(), TEXT("ground_collides"), Ground.ToString());
	}
	const FString Missing = Document.IsValid()
		                        ? WorldBuilderTestChecks::ListMissingObjects(*Document, Play->GetObjectActors())
		                        : FString();
	Check(Missing.IsEmpty(), TEXT("objects_are_visible"), Missing);
	const int32 Roads = Play->GetRoadMeshes() ? Play->GetRoadMeshes()->GetShownCount() : 0;
	Check(Document.IsValid() && Roads == Document->Roads.Num(), TEXT("roads_are_visible"), FString::FromInt(Roads));
	// The maps that the builder test makes have fog, lights and cloud masks, so none at all is a failure there.
	const bool bNeedsFog = MapName.StartsWith(TEXT("WB"));
	const int32 Fog = Play->GetFogSheets() ? Play->GetFogSheets()->GetShownCount() : 0;
	Check(Document.IsValid() && Fog == WorldBuilderTestChecks::CountFogAtStart(*Document) && (Fog > 0 || not bNeedsFog), TEXT("fog_is_visible"), FString::FromInt(Fog));
	const int32 Lamps = Play->GetLampLights() ? Play->GetLampLights()->GetShownCount() : 0;
	Check(Document.IsValid() && Lamps == WorldBuilderTestChecks::CountLampsAtStart(*Document) && (Lamps > 0 || not bNeedsFog), TEXT("lamps_are_visible"),
	      FString::FromInt(Lamps));
	const FString Clouds = WorldBuilderTestChecks::GetSunClouds(*GetWorld());
	Check(Clouds == TEXT("M_WB_CloudMasks") || not bNeedsFog, TEXT("sun_has_the_light_function"), Clouds);
	TakePicture(TEXT("start"));
}

void UWorldBuilderCoopTestSubsystem::CheckForces()
{
	using namespace WorldBuilderCoopTestPrivate;
	CheckView();
	for (const int32 Player : {1, 2})
	{
		const ANomadicVehicle* const Base = FindHeadquarters(*GetWorld(), Player);
		Check(IsValid(Base), TEXT("headquarters_is_there"),
		      FString::Printf(TEXT("player %d at %s"), Player, IsValid(Base) ? *Base->GetActorLocation().ToCompactString() : TEXT("none")));
		const int32 Units = WorldBuilderTestChecks::CountActorsOfPlayer(*GetWorld(), Player);
		constexpr int32 ArrivingUnits = 7;
		Check(Units >= ArrivingUnits, TEXT("columns_arrived"), FString::Printf(TEXT("player %d has %d"), Player, Units));
	}
	const AWorldBuilderCoopStatus* const Status = GetWorld()->GetSubsystem<UWorldBuilderCoopDirector>()->GetStatus();
	if (GetSkirmish(*GetWorld()))
	{
		CheckSkirmishForces();
	}
	else
	{
		CheckCoopForces(Status);
	}
	CheckPlacedUnits();
	Check(IsValid(Status) && not Status->GetIsOver(), TEXT("match_runs"));
	TakePicture(TEXT("forces"));
}

void UWorldBuilderCoopTestSubsystem::CheckPlacedUnits()
{
	const TSharedPtr<FWorldBuilderDocument> Document =
		WorldBuilderTestChecks::LoadMapNamed(WorldBuilderCoopTestPrivate::GetArgument(WorldBuilderCoopTestPrivate::MapArgument));
	// Only the host spawns them; the guest counts what its own player got.
	if (not GetIsHost() || not Document.IsValid())
	{
		return;
	}
	constexpr bool bMayBeFought = true;
	const FString Wrong = WorldBuilderOwnedUnitChecks::CheckMatch(*GetWorld(), *Document, bMayBeFought);
	Check(Wrong.IsEmpty(), TEXT("placed_units_are_right"), Wrong);
}

void UWorldBuilderCoopTestSubsystem::CheckSkirmishForces()
{
	using namespace WorldBuilderCoopTestPrivate;
	const FRTSCoopSkirmish& Skirmish = *GetSkirmish(*GetWorld());
	const TSharedPtr<FWorldBuilderDocument> Document = WorldBuilderTestChecks::LoadMapNamed(GetArgument(MapArgument));
	for (int32 Player = 1; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		const FRTSCoopSkirmishPlayer& Choice = Skirmish.At(Player);
		const int32 Units = WorldBuilderTestChecks::CountActorsOfPlayer(*GetWorld(), Player);
		Check(Choice.bPlays == (Units > 1), TEXT("player_has_units"), FString::Printf(TEXT("player %d has %d"), Player, Units));
		for (int32 Other = 1; Other <= RTSPlayers::MaxPlayers; ++Other)
		{
			if (Player == Other || not Choice.bPlays || not Skirmish.At(Other).bPlays)
			{
				continue;
			}
			Check(FRTSPlayers::AreHostile(Player, Other) == (Choice.Team != Skirmish.At(Other).Team), TEXT("teams_fight"),
			      FString::Printf(TEXT("players %d and %d"), Player, Other));
		}
	}
	for (const int32 Player : {1, 2})
	{
		constexpr double NearCm = 3000.0;
		const ANomadicVehicle* const Base = FindHeadquarters(*GetWorld(), Player);
		const int32 Start = Skirmish.At(Player).Start;
		const bool bIsAtStart = IsValid(Base) && Document.IsValid() && Document->Header.Starts.IsValidIndex(Start)
			&& FVector2D::Distance(FVector2D(Base->GetActorLocation()), Document->Header.Starts[Start].Position) < NearCm;
		Check(bIsAtStart, TEXT("headquarters_at_its_start"), FString::Printf(TEXT("player %d start %d"), Player, Start + 1));
	}
}

void UWorldBuilderCoopTestSubsystem::CheckCoopForces(const AWorldBuilderCoopStatus* const Status)
{
	const int32 Enemies = WorldBuilderTestChecks::CountActorsOfPlayer(*GetWorld(), RTSPlayers::MatchEnemy);
	Check(Enemies > 1, TEXT("enemy_is_there"), FString::FromInt(Enemies));
	// The map asks to destroy, to survive half a minute, which is over by now, and to protect a building.
	const TArray<int32> Left = IsValid(Status) ? Status->GetObjectivesLeft() : TArray<int32>();
	const bool bIsRight = Left.Num() == 3 && Left[0] > 0 && Left[1] == FWorldBuilderObjectiveProgress::Done && Left[2] == 1;
	Check(bIsRight, TEXT("objectives_shown"), FString::JoinBy(Left, TEXT(" "), [](const int32 Each) { return FString::FromInt(Each); }));
	// The first trigger happens at the start, the second one when a target falls.
	const uint32 Happened = IsValid(Status) ? Status->GetHappenedTriggers() : 0u;
	Check(Happened == 1u, TEXT("triggers_shared"), FString::Printf(TEXT("%x"), Happened));
	Check(bM_HasSeenMessage, TEXT("trigger_shows_its_message"));
	// Both people have one, and each PC must show both.
	constexpr int32 WantedCrates = 2;
	const int32 Crates = WorldBuilderCoopTestPrivate::CountCrates(*GetWorld());
	Check(Crates == WantedCrates, TEXT("crates_come_down"), FString::FromInt(Crates));
	Check(GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>()->GetScreen().GetHasCountdown(), TEXT("trigger_shows_its_countdown"));
	const TSharedPtr<FWorldBuilderDocument> Document =
		WorldBuilderTestChecks::LoadMapNamed(WorldBuilderCoopTestPrivate::GetArgument(WorldBuilderCoopTestPrivate::MapArgument));
	const FWorldBuilderGroup* const Own = Document.IsValid()
		                                      ? Document->Mission.Groups.FindByPredicate([](const FWorldBuilderGroup& Group) { return Group.GetIsOwn(); })
		                                      : nullptr;
	constexpr int32 GuestPlayer = 2;
	constexpr double NearCm = 2500.0;
	const int32 Near = Own ? WorldBuilderTestChecks::CountUnitsNear(*GetWorld(), GuestPlayer, Own->Position, NearCm) : 0;
	Check(Own && Near >= Own->GetUnitCount(), TEXT("second_player_has_units_of_the_map"), FString::FromInt(Near));
	if (not GetIsHost())
	{
		return;
	}
	for (const int32 Player : {1, 2})
	{
		const UPlayerResourceManager* const Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(this, Player);
		const int32 Radixite = IsValid(Wallet) ? Wallet->GetResourceAmount(ERTSResourceType::Resource_Radixite) : 0;
		const int32 Storage = IsValid(Wallet) ? Wallet->GetResourceStorage(ERTSResourceType::Resource_Radixite) : 0;
		const bool bHasMap = Document.IsValid() && Document->Mission.Triggers.Num() > 0;
		const int32 Gift = bHasMap
			                   ? WorldBuilderTriggerTestParts::FindAction(Document->Mission.Triggers[0], EWorldBuilderStatementKind::GiveResource).Amount
			                   : 0;
		const int32 Expected = bHasMap ? Document->Mission.PlayerRules.Radixite + Gift : 0;
		Check(bHasMap && Radixite >= FMath::Min(Storage, Expected), TEXT("starting_resources_and_gift"),
		      FString::Printf(TEXT("player %d has %d Radixite of %d, storage %d"), Player, Radixite, Expected, Storage));
	}
}

void UWorldBuilderCoopTestSubsystem::WatchMessage()
{
	using namespace WorldBuilderCoopTestPrivate;
	if (bM_HasSeenMessage || GetSkirmish(*GetWorld()))
	{
		return;
	}
	if (not M_WatchedMap.IsValid())
	{
		M_WatchedMap = WorldBuilderTestChecks::LoadMapNamed(GetArgument(MapArgument));
	}
	if (not M_WatchedMap.IsValid() || M_WatchedMap->Mission.Triggers.IsEmpty())
	{
		return;
	}
	const FString Shown = WorldBuilderTestChecks::GetShownMessage(*GetWorld());
	const FWorldBuilderMission& Mission = M_WatchedMap->Mission;
	const FString Text = WorldBuilderTriggerTestParts::FindAction(Mission.Triggers[0], EWorldBuilderStatementKind::ShowMessage).Text;
	bM_HasSeenMessage = WorldBuilderTestChecks::GetIsEndOf(Shown, WorldBuilderVariableTexts::FillStart(Text, Mission.Variables));
	if (bM_HasSeenMessage)
	{
		TakePicture(TEXT("trigger_message"));
	}
}

int32 UWorldBuilderCoopTestSubsystem::DestroyBases() const
{
	using namespace WorldBuilderCoopTestPrivate;
	const FRTSCoopSkirmish& Skirmish = *GetSkirmish(*GetWorld());
	const USkirmishOutcomeSubsystem* const Outcome = GetWorld()->GetSubsystem<USkirmishOutcomeSubsystem>();
	const bool bHostLoses = GetArgument(EndArgument) == Defeat;
	int32 Destroyed = 0;
	for (int32 Player = 1; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (not Skirmish.At(Player).bPlays || not GetMustFall(Skirmish, Player, bHostLoses))
		{
			continue;
		}
		for (AActor* const Asset : Outcome->GetProductionAssets(Player))
		{
			WorldBuilderTestChecks::DestroyUnit(*Asset);
			++Destroyed;
		}
	}
	return Destroyed;
}

FString UWorldBuilderCoopTestSubsystem::ListProduction() const
{
	FString Text;
	const USkirmishOutcomeSubsystem* const Outcome = GetWorld()->GetSubsystem<USkirmishOutcomeSubsystem>();
	for (int32 Player = 1; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		for (const AActor* const Asset : Outcome->GetProductionAssets(Player))
		{
			Text += FString::Printf(TEXT(" %d:%s"), Player, *Asset->GetName());
		}
	}
	return Text;
}

void UWorldBuilderCoopTestSubsystem::CheckRailBases()
{
	const FRTSCoopSkirmish* const Skirmish = WorldBuilderCoopTestPrivate::GetSkirmish(*GetWorld());
	// A base needs minutes for its bays, so only a longer match can ask for them.
	if (not Skirmish || WorldBuilderCoopTestPrivate::GetArgument(TEXT("RTSWorldBuilderCoopMore=")).IsEmpty())
	{
		return;
	}
	for (int32 Player = 1; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		const FRTSCoopSkirmishPlayer& Choice = Skirmish->At(Player);
		if (Choice.bPlays && Choice.Faction == ESkirmishAIFaction::SovietShieldRails)
		{
			const FString Fault = ShieldRailCoopChecks::FindFault(*GetWorld(), Player);
			Check(Fault.IsEmpty(), TEXT("rail_base_is_complete"), FString::Printf(TEXT("player %d %s"), Player, *Fault));
		}
	}
}

void UWorldBuilderCoopTestSubsystem::EndMatch()
{
	using namespace WorldBuilderCoopTestPrivate;
	if (not GetIsHost())
	{
		return;
	}
	if (GetSkirmish(*GetWorld()))
	{
		// The AI goes on building, and a player with one factory left is not out.
		const int32 Destroyed = DestroyBases();
		bM_DestroysBases = true;
		Check(Destroyed > 0, TEXT("bases_found"), FString::FromInt(Destroyed));
		return;
	}
	constexpr int32 GuestPlayer = 2;
	if (GetArgument(EndArgument) == Defeat)
	{
		ANomadicVehicle* const Base = FindHeadquarters(*GetWorld(), GuestPlayer);
		Check(IsValid(Base), TEXT("guest_headquarters_found"));
		if (IsValid(Base))
		{
			WorldBuilderTestChecks::DestroyUnit(*Base);
		}
		return;
	}
	const TSharedPtr<FWorldBuilderDocument> Document = WorldBuilderTestChecks::LoadMapNamed(GetArgument(MapArgument));
	const UWorldBuilderMissionSubsystem* const Mission = GetWorld()->GetSubsystem<UWorldBuilderMissionSubsystem>();
	int32 Destroyed = 0;
	for (int32 Index = 0; Document.IsValid() && Index < Document->Mission.Objectives.Num(); ++Index)
	{
		const FWorldBuilderObjective& Objective = Document->Mission.Objectives[Index];
		if (Objective.Kind != EWorldBuilderObjectiveKind::Destroy)
		{
			continue;
		}
		for (const int32 Key : Objective.Targets)
		{
			for (AActor* const Target : Mission->GetActors(Key))
			{
				WorldBuilderTestChecks::DestroyUnit(*Target);
				++Destroyed;
			}
		}
	}
	Check(Destroyed > 0, TEXT("targets_found"), FString::FromInt(Destroyed));
}

void UWorldBuilderCoopTestSubsystem::CheckEnd()
{
	using namespace WorldBuilderCoopTestPrivate;
	const FRTSCoopSkirmish* const Skirmish = GetSkirmish(*GetWorld());
	const int32 Viewer = GetIsHost() ? 1 : 2;
	// The argument says how it ends for the host; a rival sees the opposite.
	const bool bIsRival = Skirmish && Skirmish->At(Viewer).Team != Skirmish->At(1).Team;
	const EWorldBuilderCoopResult Expected = (GetArgument(EndArgument) == Defeat) != bIsRival
		                                         ? EWorldBuilderCoopResult::Defeat
		                                         : EWorldBuilderCoopResult::Victory;
	const AWorldBuilderCoopStatus* const Status = GetWorld()->GetSubsystem<UWorldBuilderCoopDirector>()->GetStatus();
	const int32 Result = IsValid(Status) ? static_cast<int32>(Status->GetResultOf(Viewer)) : INDEX_NONE;
	Check(Result == static_cast<int32>(Expected), TEXT("result"), FString::FromInt(Result) + ListProduction());
	// In this test a match is only lost with a headquarters, and that keeps the words of the game.
	const bool bWantsWords = not Skirmish && Expected == EWorldBuilderCoopResult::Victory;
	const bool bHasWords = WorldBuilderTestChecks::GetIsShown(*GetWorld(), *UW_WorldBuilderCoopHud::StaticClass(),
	                                                          WorldBuilderEditorTestPlaces::EndWords);
	Check(bHasWords == bWantsWords, TEXT("end_screen_says_the_words"), FString::Printf(TEXT("shown %d"), bHasWords));
	TakePicture(TEXT("end"));
	Finish();
}

void UWorldBuilderCoopTestSubsystem::TakePicture(const FString& Name) const
{
	WorldBuilderTestChecks::TakePicture((GetIsHost() ? TEXT("host_") : TEXT("guest_")) + Name);
}

void UWorldBuilderCoopTestSubsystem::Finish()
{
	using namespace WorldBuilderCoopTestPrivate;
	UE_LOG(LogRTSWorldBuilderCoopTest, Display, TEXT("RTS_WORLDBUILDER_COOP_TEST RESULT %s failed_checks=%d"),
	       M_FailedChecks == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedChecks);
	M_ExitSeconds = FPlatformTime::Seconds() + (GetIsHost() ? HostExitDelay : GuestExitDelay);
}

#else

bool UWorldBuilderCoopTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UWorldBuilderCoopTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UWorldBuilderCoopTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderCoopTestSubsystem, STATGROUP_Tickables);
}

#endif
