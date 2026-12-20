#include "CoopLoadDrive.h"

#if RTS_WITH_MAP_TESTS
#include "CoopCosts.h"
#include "../../Net/Orders/RTSPlacementValidator.h"
#include "Engine/StaticMesh.h"
#include "../../Players/RTSPlayerStates.h"
#include "../../Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"
#include "../../Net/Start/RTSMatchStart.h"
#include "../../Net/Lobby/RTSLobbyService.h"
#include "../../Net/State/RTSNetStateChannel.h"
#include "../../Net/Smoke/RTSNetSmokeScaleLines.h"
#include "../../Net/Smoke/RTSNetSmokeDriveSite.h"
#include "../../Net/Smoke/RTSNetSmokeFight.h"
#include "NavigationSystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace CoopLoadScenario
{
	constexpr int32 Squads = 36;
	constexpr int32 Tanks = 24;
	constexpr int32 PerSeat = Squads + Tanks;
	constexpr uint32 Second = 1000;
	constexpr uint32 MeasuredWar = 180 * Second;
	constexpr uint32 PlayedWar = 1800 * Second;
	constexpr uint32 AfterWar = 10 * Second;
	constexpr uint32 AttackSpacing = 20 * Second;
	const FName Attack(TEXT("LoadAttack"));

	bool Ground(UWorld& World, FVector& Place)
	{
		auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation Location;
		const FVector Search(650, 650, 2500);
		if (not Navigation || not Navigation->ProjectPointToNavigation(Place, Location, Search))
		{
			return false;
		}
		Place = Location.Location;
		return true;
	}
}

bool FCoopLoadDrive::Played()
{
	static const bool bPlayed = FParse::Param(FCommandLine::Get(), TEXT("NetSmokePlay"));
	return bPlayed;
}

uint32 FCoopLoadDrive::War()
{
	return Played() ? CoopLoadScenario::PlayedWar : CoopLoadScenario::MeasuredWar;
}

uint32 FCoopLoadDrive::Duration()
{
	return Muster + War() + CoopLoadScenario::AfterWar;
}

bool FCoopLoadDrive::FindSite(UWorld& World, ANomadicVehicle& Truck, const int32 Seat, FVector& OutPoint)
{
	auto* Mesh = Truck.GetPreviewMesh();
	if (not IsValid(Mesh))
	{
		return false;
	}
	// Nav projection alone can leave a corner outside the playable terrain.
	FRTSPlayerCommand Placement;
	Placement.IssuingPlayer = Seat;
	Placement.Units.AddDefaulted_GetRef().Unit.Actor = &Truck;
	const FVector2D Sites[] = {{Rear, Flank}, {Rear, 3900.}, {-4700., 4100.}, {-6500., 2800.}, {-6500., 1200.},
		{-7800., 3400.}, {-8000., 1500.}, {0., 4200.}};
	constexpr int32 SiteCount = UE_ARRAY_COUNT(Sites);
	for (int32 Offset = 0; Offset < SiteCount; ++Offset)
	{
		const int32 Index = (M_NextSite[Seat - 1] + Offset) % SiteCount;
		const FVector2D& Site = Sites[Index];
		Placement.Location = M_Anchor + FVector(Site.X, Seat == 1 ? -Site.Y : Site.Y, 0.);
		if (not CoopLoadScenario::Ground(World, Placement.Location))
		{
			continue;
		}
		Placement.Location = Placement.Location.GridSnap(1.);
		const bool bGround = FRTSPlacementValidator::Ground(World, Placement.Location);
		if (not bGround || not FRTSPlacementValidator::Site(World, Placement, *Mesh, false))
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LOAD_SITE seat=%d rejected=%s at=%s"),
				Seat, bGround ? TEXT("footprint") : TEXT("ground"), *Placement.Location.ToString());
			continue;
		}
		M_NextSite[Seat - 1] = (Index + 1) % SiteCount;
		OutPoint = Placement.Location;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LOAD_SITE seat=%d at=%s"), Seat, *OutPoint.ToString());
		return true;
	}
	return false;
}

bool FCoopLoadDrive::Train(UWorld& World, const int32 Seat, const bool bDeploy)
{
	auto* Producer = M_Bases[Seat - 1].Get();
	auto* Controller = FRTS_Statics::GetRTSController(&World);
	if (not Producer || not IsValid(Controller))
	{
		return false;
	}
	auto* Start = FRTSMatchStart::Find(&World);
	auto* Channel = Start ? Start->Channel.Get() : nullptr;
	FRTSOrderIntent Intent;
	if (not Channel || not Start->Orders || not Start->Orders->Resolver.Lookup(*Channel, Producer,
		Intent.Sources.AddDefaulted_GetRef()))
	{
		return false;
	}
	const auto Submit = [&]()
	{
		return Seat == 1 ? Start->Orders->Enqueue(*Start, Intent, Controller) != 0
			: Start->Orders->SendFixture(*Start, Intent);
	};
	if (bDeploy)
	{
		// NomadicVehicle enables its production component only when expansion finishes.
		Intent.Type = ERTSPlayerCommandType::UnitOrder;
		Intent.Kind = ERTSUnitOrderKind::CreateBuildingAtLocation;
		Intent.Flags = RTSPlayerCommandFlags::ResetQueue;
		auto* Truck = Cast<ANomadicVehicle>(Producer);
		return Truck && FindSite(World, *Truck, Seat, Intent.Point) && Submit();
	}
	const auto Trainers = FRTSOrderResolver::Trainers(*Producer);
	for (auto* Trainer : Trainers)
	{
		if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain())
		{
			continue;
		}
		const auto Options = Trainer->GetTrainingOptions();
		const auto* Option = Options.FindByPredicate([](const FTrainingOption& Item)
		{
			return Item.UnitType == EAllUnitType::UNType_Tank;
		});
		if (not Option)
		{
			continue;
		}
		Intent.Type = ERTSPlayerCommandType::TrainerQueueAdd;
		Intent.Option = uint16(Option - Options.GetData());
		Intent.Component = uint16(Trainers.IndexOfByKey(Trainer));
		return Submit();
	}
	return false;
}

bool FCoopLoadDrive::Reinforce(UWorld& World)
{
	using namespace CoopLoadScenario;
	const int32 Index = M_Requested / 2;
	const int32 Seat = M_Requested % 2 + 1;
	const bool bSquad = Index < Squads;
	const int32 Slot = bSquad ? Index : Index - Squads;
	constexpr int32 Columns = 6;
	const double Pitch = bSquad ? 420. : 690.;
	const double Front = bSquad ? 1600. : -1750.;
	FVector Place = M_Anchor + FVector(Front + (bSquad ? Pitch : -Pitch) * (Slot % Columns),
		(Seat == 1 ? -1. : 1.) * Pitch * (Slot / Columns + 1), 0);
	auto* Spawner = FRTS_Statics::GetAsyncSpawner(&World);
	if (not IsValid(Spawner) || not Ground(World, Place))
	{
		return false;
	}
	const auto Option = bSquad
		? FTrainingOption(EAllUnitType::UNType_Squad, uint8(ESquadSubtype::Squad_Ger_JagerTruppKar98k))
		: FTrainingOption(EAllUnitType::UNType_Tank, uint8(ETankSubtype::Tank_PzIII_J));
	const TWeakPtr<FCoopLoadDrive> Weak = AsShared();
	return Spawner->AsyncSpawnOptionForPlayer(Seat, Option, Place, TWeakObjectPtr<UObject>(&World), M_Requested++,
		[Weak, Seat](const FTrainingOption&, AActor* Unit, int32)
		{
			const auto Drive = Weak.Pin();
			if (Drive && IsValid(Unit) && FRTSPlayers::GetOwningPlayerOfActor(Unit) == Seat)
			{
				Drive->M_Force[Seat - 1].Add(Unit);
			}
		}, FRotator::ZeroRotator, Seat);
}

void FCoopLoadDrive::Count(const uint8 Seat) const
{
	int32 Soldiers = 0;
	int32 Vehicles = 0;
	for (const auto& Unit : M_Force[Seat - 1])
	{
		const auto* Squad = Cast<ASquadController>(Unit.Get());
		if (Squad)
		{
			Soldiers += Squad->GetSquadUnitsForNetRoster().Num();
		}
		Vehicles += Cast<ATankMaster>(Unit.Get()) != nullptr;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LOAD_FORCE seat=%u soldiers=%d vehicles=%d"),
		uint32(Seat), Soldiers, Vehicles);
}

FCoopDispatch FCoopLoadDrive::Wave(const int32 Number) const
{
	RTS_COOP_COST(Wave);
	FCoopDispatch Recipe;
	constexpr int32 BaseUnits = 10;
	constexpr int32 Scaled = BaseUnits * 14 / 10;
	constexpr double Pitch = 570.;
	for (int32 Index = 0; Index < Scaled; ++Index)
	{
		auto& Unit = Recipe.Units.AddDefaulted_GetRef();
		const bool bTank = Index < 4;
		Unit.Type = bTank ? FTrainingOption(EAllUnitType::UNType_Tank, uint8(ETankSubtype::Tank_T34_76))
			: FTrainingOption(EAllUnitType::UNType_Squad, uint8(ESquadSubtype::Squad_Rus_Mosin));
		Unit.Sector = 1 + Index % 2;
		Unit.CV = bTank ? 10 : 4;
		Unit.Spawn = M_Home + FVector(-2000 - Pitch * (Index / 6),
			(Unit.Sector == 1 ? -1. : 1.) * Pitch * (1 + Index / 2 % 3), 0);
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LOAD_WAVE number=%d base=%d resolved=%d"), Number, BaseUnits, Recipe.Units.Num());
	return Recipe;
}

void FCoopLoadDrive::Bind(FCoopEnemyBindings& Map)
{
	// These callbacks are retained by the policy until context shutdown. The fixture owns the drive throughout.
	Map.AliveMask = [this]()
	{
		return uint8((M_Bases[0].Get() ? 1 : 0) | (M_Bases[1].Get() ? 2 : 0));
	};
	Map.HQ = [this](const uint8 Seat)
	{
		const auto* Base = Seat == 1 || Seat == 2 ? M_Bases[Seat - 1].Get() : nullptr;
		return Base ? Base->GetActorLocation() : M_Anchor;
	};
	Map.Route = [this](FName, FVector, const uint8 Seat)
	{
		if (Seat == 1 || Seat == 2)
		{
			++M_Dispatches[Seat - 1];
		}
		return TArray<FVector>();
	};
	Map.Resolve = [this](FName, ERTSGameDifficulty, uint32, uint32, int32 Number, const TArray<FTrainingOption>&)
	{
		return Wave(Number);
	};
	Map.RollTank = [](FName, uint32, int32, int32)
	{
		return FTrainingOption();
	};
	Map.Value = [](const FTrainingOption& Option)
	{
		return Option.UnitType == EAllUnitType::UNType_Tank ? 10 : 4;
	};
	Map.Fault = [this](FName Site, FString Reason)
	{
		M_Error = Site.ToString() + TEXT(" ") + Reason;
	};
	Map.LessThreatened = [this]()
	{
		return uint8(M_Dispatches[0] <= M_Dispatches[1] ? 1 : 2);
	};
	Map.StrikeCV = [](FName)
	{
		return 10;
	};
	Map.AtForecourt = [](AActor&)
	{
		return false;
	};
	Map.AcceptedSequence = [](uint8, UGlobalAbility*)
	{
		return TOptional<uint64>();
	};
	Map.RunwayFree = []()
	{
		return int64(0);
	};
	Map.SourceEnded = [](FName, uint32)
	{
	};
	Map.Phase = [](ECoopEnemyPhase, FCoopDiscoveryFact)
	{
	};
	Map.AlarmRaised = [](FCoopDiscoveryFact)
	{
	};
	Map.RequestFilm = [](AActor&, const FAircraftRunwayTakeOffRoute&, int64)
	{
	};
	Map.RunnerSet = [](TArray<TWeakObjectPtr<AActor>>)
	{
	};
	Map.RailProgress = [](FCoopRailProgress)
	{
	};
}

bool FCoopLoadDrive::StartWar(FCoopMatchContext& Context)
{
	using namespace CoopLoadScenario;
	auto& World = *Context.Start.World.Get();
	const auto* Setup = URTSLobbyService::Frozen(&World);
	M_Home = M_Anchor + FVector(8400, 0, 0);
	if (not Setup || not Ground(World, M_Home))
	{
		return false;
	}
	FCoopEnemyBindings Map;
	Map.ControllerClass = LoadClass<ASkirmishEnemyController>(nullptr,
		TEXT("/Game/RTS_Survival/Maps/Skirmish/SK_Domruine/BP_DOM_SkirmishAI.BP_DOM_SkirmishAI_C"));
	Map.Home = FTransform(FRotator(0, 180, 0), M_Home);
	Map.Bounds = FBox::BuildAABB(M_Home, FVector(4800, 5500, 4000));
	Bind(Map);
	for (uint8 Seat = 1; Seat <= 2; ++Seat)
	{
		Count(Seat);
		Map.Starts.Add(Map.HQ(Seat));
	}
	auto& AttackSource = Map.Sources.AddDefaulted_GetRef();
	AttackSource.Id = Attack;
	AttackSource.Kind = ECoopSource::Repeat;
	AttackSource.Count = War() / AttackSpacing;
	AttackSource.Interval = AttackSpacing;
	AttackSource.bAddsSupply = true;
	Map.Alarm.Phase = ECoopEnemyPhase::ActiveWar;
	Map.Alarm.Fact = {ECoopDiscovery::Forecourt, M_Anchor, Context.Now, Context.Start.SimulationTick(), 0};
	Context.Enemy = MakeShared<FCoopEnemyPolicy>();
	M_WarStart = Context.Now;
	if (not Context.Enemy->Start(World, *Setup, MoveTemp(Map)) || not Context.Enemy->War())
	{
		return false;
	}
	// Repeating jobs stop when their production site dies. Use the actual HQ spawned by Opening.
	for (TActorIterator<ANomadicVehicle> It(&World); It; ++It)
	{
		const auto* Component = It->FindComponentByClass<URTSComponent>();
		if (IsValid(Component) && Component->GetOwningPlayer() == CoopEnemy::Soviet
			&& Component->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_RusHq)
		{
			if (Context.Enemy->M_Map.Sources.IsEmpty())
			{
				return false;
			}
			Context.Enemy->M_Map.Sources[0].Factory = *It;
			return Context.Enemy->StartSource(Attack, 1, Context.Now);
		}
	}
	return false;
}

void FCoopLoadDrive::March(UWorld& World, const uint32 Time)
{
	using namespace CoopLoadScenario;
	if (Played() || Time < M_NextOrder || Time >= Muster + War())
	{
		return;
	}
	constexpr uint32 OrderSpacing = 100;
	M_NextOrder = Time + OrderSpacing;
	const int32 Side = M_NextUnit % 2;
	const int32 Index = (M_NextUnit / 2) % PerSeat;
	const bool bForward = (M_NextUnit++ / (2 * PerSeat)) % 2 == 0;
	auto* Controller = FRTS_Statics::GetRTSController(&World);
	auto* Unit = M_Force[Side].IsValidIndex(Index) ? M_Force[Side][Index].Get() : nullptr;
	if (not Unit || not Unit->IsUnitAlive() || not IsValid(Controller))
	{
		return;
	}
	const auto* Squad = Cast<ASquadController>(Unit);
	if (Squad && not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return;
	}
	constexpr double Spacing = 530;
	const double Lane = Squad ? 2400 : -2600;
	FVector Target = M_Anchor + FVector(Lane + (bForward ? 1 : -1) * 950 + Spacing * (Index % 4),
		(Side ? 1 : -1) * Spacing * (Index % 6 + 1), 0);
	if (not Ground(World, Target))
	{
		return;
	}
	FRTSPlayerCommand Command;
	Command.Type = ERTSPlayerCommandType::MoveUnits;
	Command.Location = Target;
	Command.SetFlag(RTSPlayerCommandFlags::ResetQueue, true);
	auto& Member = Command.Units.AddDefaulted_GetRef();
	Member.Unit.Actor = Unit;
	Member.Location = Target;
	Member.Rotation = FRotator::ZeroRotator;
	FRTSOrderSession::DriveMovement(*Controller, Command, Side + 1);
}

void FCoopLoadDrive::SubmitProduction(FCoopMatchContext& Context, const uint32 Time)
{
	using namespace CoopLoadScenario;
	constexpr uint32 TrainerReady = 3 * Second;
	constexpr uint32 Retry = 2 * Second;
	for (int32 Index = 0; Index < 2 && Time >= TrainerReady; ++Index)
	{
		auto* Truck = Cast<ANomadicVehicle>(M_Bases[Index].Get());
		if (not Truck || not Context.Start.Orders)
		{
			continue;
		}
		const uint32 Refusals = Context.Start.Orders->TrainingRefusals[Index];
		if (bM_TrainingSubmitted[Index] && M_TrainingRefusals[Index] == Refusals)
		{
			continue;
		}
		if (Truck->GetIsInTruckMode() && Time >= M_NextDeploy[Index]
			&& not Truck->GetHasCommandInQueue(EAbilityID::IdCreateBuilding))
		{
			M_NextDeploy[Index] = Time + Retry;
			Train(*Context.Start.World.Get(), Index + 1, true);
			break;
		}
		if (Truck->GetNomadicStatus() == ENomadStatus::Building && Train(*Context.Start.World.Get(), Index + 1, false))
		{
			M_TrainingRefusals[Index] = Refusals;
			bM_TrainingSubmitted[Index] = true;
			break;
		}
	}
}

void FCoopLoadDrive::BeginStand(FCoopMatchContext& Context)
{
	// Stop movement as well as triggers. Otherwise cover exits and aim continue through both samples.
	Context.Enemy->Freeze(true);
	for (int32 Index = 0; Index < CoopLoadScenario::PerSeat; ++Index)
	{
		for (const auto& Force : M_Force)
		{
			if (Force.IsValidIndex(Index))
			{
				M_Stand.Add(Force[Index]);
			}
		}
	}
	if (not Context.Start.Orders)
	{
		return;
	}
	for (const auto& Pair : Context.Start.Orders->Resolver.Bindings)
	{
		const auto& Binding = Pair.Value;
		auto* Unit = Binding.Actor.Get();
		if (Binding.Owner == FRTSPlayers::EnemySeat() && Unit
			&& (Unit->IsA<ASquadController>() || Unit->IsA<ATankMaster>()))
		{
			M_Stand.Add(Binding.Actor);
		}
	}
}

void FCoopLoadDrive::Stand(UWorld& World)
{
	if (M_Stand.IsEmpty())
	{
		return;
	}
	auto* Unit = M_Stand.Pop(EAllowShrinking::No).Get();
	if (not Unit || not Unit->IsUnitAlive())
	{
		return;
	}
	const auto* Squad = Cast<ASquadController>(Unit);
	if (Squad && not Squad->GetIsSquadFullyLoadedAndInitialized())
	{
		return;
	}
	const int32 Seat = FRTSPlayers::GetOwningPlayerOfActor(Unit);
	if (Seat == FRTSPlayers::EnemySeat())
	{
		if (auto* Commands = Cast<ICommands>(Unit))
		{
			Commands->StopCommand();
		}
		return;
	}
	auto* Controller = FRTS_Statics::GetRTSController(&World);
	if (not IsValid(Controller) || not FRTSPlayers::IsHumanPlayer(Seat))
	{
		return;
	}
	FRTSPlayerCommand Command;
	Command.Type = ERTSPlayerCommandType::UnitOrder;
	Command.UnitOrderKind = ERTSUnitOrderKind::StopCommand;
	Command.Units.AddDefaulted_GetRef().Unit.Actor = Unit;
	FRTSOrderSession::DriveMovement(*Controller, Command, Seat);
}

bool FCoopLoadDrive::Step(FCoopMatchContext& Context, FCoopFixture& Fixture, const uint32 Time)
{
	RTS_COOP_COST(Harness);
	using namespace CoopLoadScenario;
	if (not M_Error.IsEmpty())
	{
		Context.Error = M_Error;
		return false;
	}
	if (Time < Muster)
	{
		M_Anchor = Fixture.Anchor;
		M_Bases[0] = Fixture.Bases[0];
		M_Bases[1] = Fixture.Bases[1];
		SubmitProduction(Context, Time);
		if (Time >= M_NextSpawn && M_Requested < PerSeat * 2)
		{
			M_NextSpawn += 150;
			return Reinforce(*Context.Start.World.Get());
		}
		return true;
	}
	if (not Context.Enemy)
	{
		if (not StartWar(Context))
		{
			return false;
		}
		Fixture.Alarm = Context.Enemy->Alarm();
	}
	March(*Context.Start.World.Get(), Time);
	if (not bM_Stopped && Context.Now - M_WarStart >= War())
	{
		const auto& Stats = Context.Enemy->M_Stats;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LOAD_END start=%u ms=%u active=%d built=%d trained=%d first=%d second=%d"),
			M_WarStart, Context.Now - M_WarStart, int32(Context.Enemy->War()), Stats.Built, Stats.Trained,
			Stats.FirstFormations, Stats.SecondFormations);
		Context.Enemy->StopSource(Attack, 1);
		bM_Stopped = true;
		FRTSNetSmokeFight::bLoadCease = true;
		Fixture.bStandingDown = true;
		BeginStand(Context);
	}
	Stand(*Context.Start.World.Get());
	return true;
}

void FCoopLoadDrive::SampleCombat(FCoopMatchContext& Context) const
{
	auto& Shooters = FRTSNetSmokeFight::LoadShooters;
	const auto* Controller = Context.Start.World->GetFirstPlayerController();
	const auto* Camera = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	auto* Channel = Context.Start.Channel.Get();
	if (Shooters.IsEmpty() || not IsValid(Camera) || not Channel || not Context.Start.Orders)
	{
		Shooters.Reset();
		return;
	}
	const FVector Origin = Camera->GetCameraLocation();
	const FVector Look = Camera->GetCameraRotation().Vector();
	// Inscribe a conservative cone in the 16:9 view. Never count the always-relevant radius.
	constexpr float ViewFraction = 0.25f;
	const float Threshold = FMath::Cos(FMath::DegreesToRadians(Camera->GetFOVAngle() * ViewFraction));
	const auto& Bindings = Context.Start.Orders->Resolver.Bindings;
	for (const auto& Address : Shooters)
	{
		const auto* Entry = Context.Start.bHost ? Bindings.Find(Address.Key()) : nullptr;
		const auto* Shooter = Entry ? Entry->Actor.Get() : Channel->OrderActor(Address);
		if (IsValid(Shooter) && FVector::DotProduct(Look, (Shooter->GetActorLocation() - Origin).GetSafeNormal()) >= Threshold)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LOAD_VIEW ms=%u shooter=%llu"), Context.Now, Address.Key());
			break;
		}
	}
	Shooters.Reset();
}

void FCoopLoadDrive::Sample(FCoopMatchContext& Context)
{
	if (Context.Now < M_NextTrack)
	{
		return;
	}
	auto* Channel = Context.Start.Channel.Get();
	if (not Channel)
	{
		return;
	}
	auto& World = *Context.Start.World.Get();
	const double Now = FPlatformTime::Seconds();
	M_NextTrack = Context.Now + 200;
	SampleCombat(Context);
	if (Context.Start.bHost)
	{
		RTSNetSmoke::LogScaleHostTracks(World, *Channel, TConstArrayView<FRTSNetSmokeScaleUnit>(), Now);
	}
	else
	{
		RTSNetSmoke::LogScaleClientTracks(World, *Channel, Now);
		if (not bM_Camera)
		{
			TArray<FVector> Locations;
			if (RTSNetSmoke::GetScaleClientUnitPlaces(World, *Channel, Locations) >= 100)
			{
				bM_Camera = RTSNetSmoke::PlaceHostCameraOnDriveSite(World, FBox(Locations).GetCenter(), Now, TEXT("load_guest"));
			}
		}
		RTSNetSmoke::TickDriveSiteCamera(World, Now);
	}
	if (Context.Now >= M_NextSample)
	{
		M_NextSample = Context.Now + CoopLoadScenario::Second;
		constexpr uint32 SettleMs = 217000;
		constexpr uint32 EndMs = 222000;
		const bool bSettled = not bM_Settled && Context.Now >= SettleMs;
		const bool bEnd = not bM_End && Context.Now >= EndMs;
		bM_Settled |= bSettled;
		bM_End |= bEnd;
		FRTSNetSmokeFight::LoadTotals(World, *Channel, Context.Now / 1000., bSettled ? 3 : bEnd ? 2 : 0);
	}
}
#endif
