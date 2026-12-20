#include "CoopFixture.h"
#include "CoopLoadDrive.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopCosts.h"
#if RTS_WITH_MAP_TESTS
#include "../../Net/Start/RTSMatchStart.h"
#include "../../Net/Lobby/RTSLobbyService.h"
#include "../../Net/Smoke/RTSNetSmokeDriveSite.h"
#include "../../Players/RTSPlayerStates.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Utils/RTS_Statics/SubSystems/EnemyControllerSubsystem/EnemyControllerSubsystem.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPointSubsystem.h"
#include "RTS_Survival/SupplyPoints/SupplyTruckComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

namespace CoopMatchDrive
{
	constexpr uint32 Second = 1000;
	constexpr uint32 First = 4 * Second;
	constexpr uint32 Last = 8 * Second;
	constexpr uint32 Long = 45 * Second;
	constexpr double Pitch = 950.;
	using Unit = EBerlinArrivalUnit;

	FTrainingOption Option(const Unit Pick)
	{
		using Kind = EAllUnitType;
		using Tank = ETankSubtype;
		static const TMap<Unit,FTrainingOption> Types =
		{
			{Unit::HQ, {Kind::UNType_Nomadic, uint8(ENomadicSubtype::Nomadic_GerHq)}},
			{Unit::IIIJ, {Kind::UNType_Tank, uint8(Tank::Tank_PzIII_J)}},
			{Unit::IIICommander, {Kind::UNType_Tank, uint8(Tank::Tank_PzIII_J_Commander)}},
			{Unit::Wespe, {Kind::UNType_Tank, uint8(Tank::Tank_Wespe)}},
			{Unit::IVF1, {Kind::UNType_Tank, uint8(Tank::Tank_PzIV_F1)}},
			{Unit::IVCommander, {Kind::UNType_Tank, uint8(Tank::Tank_PzIV_F1_Commander)}},
			{Unit::Mortar, {Kind::UNType_Tank, uint8(Tank::Tank_Sdkfz251_Mortar)}},
			{Unit::Harvester, {Kind::UNType_Tank, uint8(Tank::Tank_PzI_Harvester)}},
			{Unit::Scavengers, {Kind::UNType_Squad, uint8(ESquadSubtype::Squad_Ger_Scavengers)}},
			{Unit::PaK38, {Kind::UNType_Squad, uint8(ESquadSubtype::Squad_Ger_PaK38)}}
		};
		return Types.FindRef(Pick);
	}

	bool Grant(const FCoopFixture& Drive, UWorld& World, const uint8 Owner)
	{
		auto* Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(&World, Owner);
		if (not IsValid(Wallet))
		{
			return false;
		}
		using Resource = ERTSResourceType;
		const TMap<Resource,int32> Grants =
		{
			{Resource::Resource_Radixite, FCoopOpening::Radixite},
			{Resource::Resource_Metal, FCoopOpening::Metal},
			{Resource::Resource_VehicleParts, FCoopOpening::Parts}
		};
		for (const auto& Pair : Grants)
		{
			Wallet->CheatAddStorage(Pair.Key, Pair.Value);
			if (Wallet->GetResourceAmount(Pair.Key) != Pair.Value)
			{
				return false;
			}
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE COOP_WALLET run=%s owner=%u radixite=%d metal=%d parts=%d"),
			*Drive.Run, uint32(Owner), Wallet->GetResourceAmount(Resource::Resource_Radixite),
			Wallet->GetResourceAmount(Resource::Resource_Metal), Wallet->GetResourceAmount(Resource::Resource_VehicleParts));
		return true;
	}

	bool Column(FCoopFixture& Drive, UWorld& World, const FVector Anchor, const uint8 Owner)
	{
		auto* Spawner = FRTS_Statics::GetAsyncSpawner(&World);
		const auto* Setup = URTSLobbyService::Frozen(&World);
		if (not Setup || not IsValid(Spawner))
		{
			return false;
		}
		const bool bStart = Drive.Case == TEXT("CoopStart") || Drive.Load.IsValid();
		const bool bStrike = Setup->Row(Owner).Choices.Faction == ERTSFaction::GerStrikeDivision;
		auto Picks = bStart ? UCoopBerlinArrival::Reviewed(bStrike) : TArray<Unit>();
		Picks.Insert(Unit::HQ, 0);
		int32 Harvesters = 0;
		int32 Index = 0;
		for (const auto Pick : Picks)
		{
			auto* Class = Pick == Unit::Siege ? LoadClass<AActor>(nullptr, *UCoopBerlinArrival::SiegePath()) :
				Spawner->GetTrainingOptionClassForPlayer(Option(Pick), Owner).LoadSynchronous();
			constexpr int32 Width = 3;
			const double Side = Owner == 1 ? -1. : 1.;
			// Give each mobile HQ a clear approach outside the reinforcement lanes.
			const FVector Offset = Drive.Load && Pick == Unit::HQ
				? FVector(FCoopLoadDrive::Rear, Side * (FCoopLoadDrive::Flank - Pitch), 0.)
				: FVector((Index % Width - 1) * Pitch, Side * (Index / Width + 1) * Pitch, 0.);
			const auto Position = Anchor + Offset;
			auto* Actor = Class ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, Class, FTransform(Position), Owner) : nullptr;
			if (not IsValid(Actor) || FRTSPlayers::GetOwningPlayerOfActor(Actor) != Owner)
			{
				return false;
			}
			if (Pick == Unit::Mortar)
			{
				const auto* const Component = Actor->FindComponentByClass<URTSComponent>();
				if (not Component || Component->GetSubtypeAsTankSubtype() != ETankSubtype::Tank_Sdkfz251_Mortar)
				{
					return false;
				}
			}
			if (Pick == Unit::HQ)
			{
				Drive.Bases[Owner - 1] = Actor;
			}
			Harvesters += Pick == Unit::Harvester;
			++Index;
		}
		if (not bStart)
		{
			return true;
		}
		Drive.Progress += Index;
		Drive.Target += Harvesters;
		return Harvesters == 2 && Grant(Drive, World, Owner);
	}

	const FCoopRow* Row(const FCoopRows& Rows, const ECoopRow Kind, const uint32 Id = 1)
	{
		return Rows.Find((uint64(Kind) << 32) | Id);
	}
}

bool FCoopFixture::Requested()
{
	FString Name;
	return FParse::Value(FCommandLine::Get(), TEXT("CoopCase="), Name)
		&& (Name == TEXT("CoopStart") || Name == TEXT("CoopAlarm") || Name == TEXT("CoopSupply")
			|| Name == TEXT("CoopMission") || Name == TEXT("CoopMissionLoss") || Name == TEXT("CoopSkip")
			|| Name == TEXT("CoopResume") || Name == TEXT("CoopLoad"));
}

bool FCoopFixture::Release(FCoopMatchContext& Context, UWorld& World, const FRTSCoopMatchSetup& Setup)
{
	Hash = Setup.Hash();
	Alarm.Watch = 0;
	Context.Players.Films.Duration = [](uint8)
	{
		return int64(CoopMatchDrive::Long);
	};
	if (not FParse::Value(FCommandLine::Get(), TEXT("CoopCase="), Case))
	{
		return false;
	}
	if (Case == TEXT("CoopLoad"))
	{
		Load = MakeShared<FCoopLoadDrive>();
	}
	return FParse::Value(FCommandLine::Get(), TEXT("NetSmokeRunId="), Run)
		&& World.GetMapName().EndsWith(TEXT("RTS_ToCopySmall")) && FRTSPlayers::EnemySeat() == CoopEnemy::Soviet
		&& Setup.Host.Choices.Palette != Setup.Guest.Choices.Palette;
}

bool FCoopFixture::Spawn(FCoopMatchContext& Context)
{
	RTS_COOP_COST(Harness);
	auto& World = *Context.Start.World.Get();
	if (Case != TEXT("CoopResume"))
	{
		auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (not Nav)
		{
			return true;
		}
		const auto& Site = RTSNetSmoke::GetSmallDriveSite(World, *Nav, FPlatformTime::Seconds());
		if (not Site.bIsFound)
		{
			return true;
		}
		Anchor = Site.Anchor;
		if (Load)
		{
			// This fixture replaces the map AI with the ActiveWar controller for the same seat.
			auto* Registry = World.GetSubsystem<UEnemyControllerSubsystem>();
			auto* Placed = Registry ? Registry->GetEnemyControllerForPlayer(CoopEnemy::Soviet) : nullptr;
			if (IsValid(Placed))
			{
				Registry->ClearEnemyController(Placed);
				Placed->Destroy();
			}
		}
		if (not CoopMatchDrive::Column(*this, World, Site.Anchor, 1) || not CoopMatchDrive::Column(*this, World, Site.Anchor, 2))
		{
			return false;
		}
	}
	if (Case == TEXT("CoopAlarm") || Case == TEXT("CoopStart"))
	{
		FCoopClaim Claim;
		Claim.Issuer = ECoopIssuer::ScriptPatrol;
		Claim.Charge.CV = 10;
		Patrol = Claims.Allocate(Claim);
		if (not SpawnPatrol(World))
		{
			return false;
		}
	}
	StartMs = Context.Now;
	bSpawned = true;
	Queue.Capture(2, true);
	if (Case == TEXT("CoopResume"))
	{
		auto& Bay = Context.Players.Previous;
		Bay.Generation = Queue.Generation;
		Bay.Holder = Queue.Next;
		Bay.Phase = ESupplyPointState::PreparingSupplies;
		Bay.Stamp = StartMs;
		Bay.Deadline = Bay.Stamp + CoopMatchDrive::Long;
	}
	return (Case != TEXT("CoopSkip") && Case != TEXT("CoopResume"))
		|| Context.Players.Films.RequestFilm({FCoopFilmDirector::Opening, 1, Context.Now, 0});
}

bool FCoopFixture::SpawnPatrol(UWorld& World)
{
	auto* Spawner = FRTS_Statics::GetAsyncSpawner(&World);
	if (not IsValid(Spawner))
	{
		return false;
	}
	const FTrainingOption Type(EAllUnitType::UNType_Tank, uint8(ETankSubtype::Tank_T34_76));
	auto* Class = Spawner->GetTrainingOptionClassForPlayer(Type, CoopEnemy::Soviet).LoadSynchronous();
	// Patrol handoff is scripted. Do not start a firefight inside the arrival formation.
	constexpr double Separation = 13500.;
	const FVector Offset = FVector(-Anchor.X, -Anchor.Y, 0).GetSafeNormal() * Separation;
	auto* const Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	FNavLocation Site;
	if (not Nav || not Nav->ProjectPointToNavigation(Anchor + Offset, Site, FVector(2000., 2000., 3000.)))
	{
		return false;
	}
	auto* Tank = Class ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, Class, FTransform(Site.Location), CoopEnemy::Soviet) : nullptr;
	return IsValid(Tank) && FRTSPlayers::GetOwningPlayerOfActor(Tank) == CoopEnemy::Soviet && Claims.Bind(Patrol, Tank);
}

bool FCoopFixture::PrepareTruck(UWorld& World)
{
	auto Preview = Queue;
	for (int32 Index = 0; Index < Trucks.Num(); ++Index)
	{
		Preview.Lease = Preview.Select(FCoopSupplyQueue::Humans, 0);
		if (not Preview.Commit(Preview.Generation, Preview.Lease))
		{
			return false;
		}
		Preview.Lease = 0;
		Preview.bCommitted = false;
	}
	const uint8 Seat = Preview.Select(FCoopSupplyQueue::Humans, 0);
	auto* System = World.GetSubsystem<USupplyPointSubsystem>();
	constexpr double Centre = 1.5;
	const FVector Site = Anchor + FVector((double(Trucks.Num()) - Centre) * CoopMatchDrive::Pitch, 0, 0);
	auto* Truck = System && Seat ? System->SpawnSupplyTruck(Seat, FTransform(Site)) : nullptr;
	Trucks.Emplace(Truck);
	return IsValid(Truck) && Truck->GetTruckOwningPlayer() == Seat;
}

bool FCoopFixture::DispatchTruck()
{
	auto* Truck = Trucks.IsValidIndex(int32(Count)) ? Trucks[int32(Count)].Get() : nullptr;
	return IsValid(Truck) && Truck->GetTruckOwningPlayer() == Queue.Lease
		&& Queue.Commit(Queue.Generation, Queue.Lease);
}

bool FCoopFixture::Update(FCoopMatchContext& Context, const uint32 Time)
{
	RTS_COOP_COST(Mission);
	using namespace CoopMatchDrive;
	if (Case == TEXT("CoopAlarm"))
	{
		if (Time >= First && Alarm.Phase == ECoopEnemyPhase::Undetected)
		{
			if (not Alarm.Raise({ECoopDiscovery::Forecourt, FVector::ZeroVector, Time, Context.Start.SimulationTick(), 0})
				|| not Claims.Quarantine(Patrol))
			{
				return false;
			}
		}
		if (Time >= First + Second && Alarm.Phase == ECoopEnemyPhase::AlarmRaised)
		{
			if (not Claims.Adopt(Patrol))
			{
				return false;
			}
			Alarm.Phase = ECoopEnemyPhase::ActiveWar;
		}
		Progress = uint32(Claims.Rows.FindRef(Patrol).Issuer);
		Target = Claims.ArmyCV;
	}
	if (Case == TEXT("CoopSupply") && Trucks.Num() < 4 && Count == 0
		&& not PrepareTruck(*Context.Start.World.Get()))
	{
		return false;
	}
	if (Case == TEXT("CoopSupply") && Count < 4 && Time >= Second * (Count + 1))
	{
		Target = Queue.Representative(FCoopSupplyQueue::Humans, 2);
		Queue.Lease = Queue.Select(FCoopSupplyQueue::Humans, 0);
		if (not DispatchTruck())
		{
			return false;
		}
		Progress = Progress * 10 + Queue.Lease;
		Queue.Lease = 0;
		Queue.bCommitted = false;
		++Count;
	}
	if (Case == TEXT("CoopMissionLoss") && Count < 2 && Time >= First + Count * Second)
	{
		auto* Base = Bases[Count++].Get();
		if (not Base || not Base->Destroy())
		{
			return false;
		}
	}
	return true;
}

bool FCoopFixture::Publish(FCoopMatchContext& Context, const uint32 Time)
{
	RTS_COOP_COST(Mission);
	using namespace CoopMatchDrive;
	const uint32 Duration = Load ? FCoopLoadDrive::Duration() : Case == TEXT("CoopResume") ? Long : Last;
	const bool bLost = Case == TEXT("CoopMissionLoss") && not Bases[0].Get() && not Bases[1].Get();
	const bool bDone = bLost || Time >= Duration;
	const uint32 Stage = Time < First ? 1 : 2;
	const uint32 Active = bDone ? 0 : 1u << (Stage - 1);
	const uint32 Reason = bLost ? uint32(ECoopResult::BothDestroyed) : uint32(bDone);
	const auto& Film = Context.Players.Films.State();
	const TArray<uint32, TInlineAllocator<16>> Inputs = {
		Stage, Reason, Count, Progress, Target, uint32(Alarm.Fact.Cause), uint32(Alarm.Fact.Ms), uint32(Alarm.Phase),
		uint32(Film.Instance), uint32(Film.Cue), uint32(Film.Phase), uint32(Film.Start), uint32(Film.End),
		uint32(Film.Skip), uint32(Film.Votes)
	};
	if (PublishedInputs == Inputs)
	{
		return true;
	}
	PublishedInputs = Inputs;
	const uint32 Final = bDone ? Journal.Revision() + 1 : 0;
	Context.bFinished = bDone;
	if (not Journal.Put({ECoopRow::Match, 1, {Active, Count && Case == TEXT("CoopMissionLoss") ? 3u : 1u,
		bLost ? 3u : 1u, uint32(Alarm.Fact.Cause), uint32(Alarm.Fact.Ms), uint32(Alarm.Phase),
		bLost ? 2u : uint32(bDone), Reason, 0, Final, 0, uint32(FRTSPlayers::EnemySeat())}}))
	{
		return false;
	}
	for (uint32 Id = 1; Id <= FBerlinRules::StageCount; ++Id)
	{
		const auto Status = Id > Stage ? ECoopStageState::Dormant : Id < Stage ? ECoopStageState::Completed :
			bLost ? ECoopStageState::Failed : bDone ? ECoopStageState::Completed : ECoopStageState::Active;
		if (not Journal.Put({ECoopRow::Stage, Id, {0, Id, uint32(Status), uint32(Id <= Stage), Id, 0, 0, 0}}))
		{
			return false;
		}
	}
	if (Film.Instance && not Journal.Put({ECoopRow::Film, Film.Instance, {Film.Cue, uint32(Film.Phase),
		0, 0, 0, uint32(Film.Start), uint32(Film.End), uint32(Film.Skip), Film.Votes, 0, 0, 0, 0}}))
	{
		return false;
	}
	return Journal.Put({ECoopRow::Objective, 1, {Stage, 1, bLost ? 4u : bDone ? 3u : 2u, 1, Stage, 0, Progress, Target}})
		&& Journal.Put({ECoopRow::Timer, 1, {Stage, StartMs, Duration, 0, CoopMissionWire::NormalRate, 0, StartMs + Duration}});
}

bool FCoopFixture::Advance(FCoopMatchContext& Context, CoopMissionWire::FParts& Batch)
{
	if (not bSpawned && Context.Now >= CoopMatchDrive::Second && not Spawn(Context))
	{
		return false;
	}
	if (not bSpawned)
	{
		return true;
	}
	auto& Clock = Context.Players.Clock;
	Clock.Now = Context.Now;
	Clock.Generation = Context.Start.Resume->Host.Generation;
	Clock.Round = Context.Start.Resume->Host.Round;
	Clock.bGuestConnected = Context.Start.Link.Get() != nullptr;
	Clock.bFrozen = false;
	Context.Players.Films.Step(Clock);
	const uint32 Time = Context.Now - StartMs;
	return (not Load || Load->Step(Context, *this, Time)) && Update(Context, Time) && Publish(Context, Time) && Journal.Flush(Context.Now, Batch);
}

void FCoopFixture::Pump(FCoopMatchContext& Context)
{
	RTS_COOP_COST(Harness);
	using namespace CoopMatchDrive;
	if (Context.Start.bHost && bSpawned && Case != TEXT("CoopResume"))
	{
		RTSNetSmoke::TickDriveSiteCamera(*Context.Start.World.Get(), FPlatformTime::Seconds());
	}
	if (Load)
	{
		Load->Sample(Context);
	}
	const auto& Reader = Context.View->Reader();
	const auto& Rows = Reader.Rows();
	const auto* Match = Row(Rows, ECoopRow::Match);
	const auto* Plate = Row(Rows, ECoopRow::Objective);
	const auto* Timer = Row(Rows, ECoopRow::Timer);
	const auto* Film = Row(Rows, ECoopRow::Film);
	if (not Match || not Plate || not Timer)
	{
		return;
	}
	const bool bHost = Context.Start.bHost;
	const uint32 Votes = Film ? Film->Fields[FCoopRow::Votes] : 0;
	if (Film && not bSent && (bHost || (Case == TEXT("CoopSkip") && Votes == 1))
		&& Film->Fields[FCoopRow::FilmPhase] == uint32(ECoopFilmPhase::Playing))
	{
		HoldMs = HoldMs ? HoldMs : Context.Now;
		if (Context.Now >= HoldMs + Second + Second / 4)
		{
			const auto& Host = Context.Start.Resume->Host;
			Context.Vote({Film->Id, Host.Generation, Host.Round, true});
			bSent = true;
		}
	}
	if (Observed == Reader.Revision())
	{
		return;
	}
	Observed = Reader.Revision();
	const auto& State = Match->Fields;
	const auto& Objective = Plate->Fields;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE COOP run=%s case=%s side=%s hash=%s rev=%u crc=%u ms=%u ")
		TEXT("stage=%u state=%u time=%u duration=%u result=%u hq=%u phase=%u seat=%u progress=%u target=%u votes=%u skip=%u film=%u"),
		*Run, *Case, bHost ? TEXT("host") : TEXT("client"), *Hash, Observed, FCoopMissionCodec::Digest(Rows), Context.Now,
		Objective[FCoopRow::Parent], Objective[FCoopRow::State], Timer->DisplayElapsed(Context.Now), Timer->Fields[FCoopRow::Duration],
		State[FCoopRow::Result], State[FCoopRow::HostHQ] * 10 + State[FCoopRow::GuestHQ], State[FCoopRow::Phase],
		State[FCoopRow::Discoveries], Objective[FCoopRow::Progress], Objective[FCoopRow::Target], Votes,
		Film ? Film->Fields[FCoopRow::Skip] : 0, Film ? Film->Fields[FCoopRow::FilmPhase] : 0);
}

void FCoopFixture::LogCut(const FCoopMatchContext& Context, const FCoopMissionCut& Cut) const
{
	const auto& Bay = Context.Players.Previous;
	const auto* Film = CoopMatchDrive::Row(Context.View->Reader().Rows(), ECoopRow::Film);
	const uint32 Votes = Film ? Film->Fields[FCoopRow::Votes] : 0;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE COOP_CUT run=%s case=%s side=%s rev=%u crc=%u rows=%u generation=%u ")
		TEXT("votes=%u bay=%u holder=%u preparation=%u remaining=%lld"),
		*Run, *Case, Context.Start.bHost ? TEXT("host") : TEXT("client"), Cut.Revision, Cut.Digest,
		Cut.RowCount, Context.Start.Resume->Host.Generation, Votes, Bay.Generation, uint32(Bay.Holder), uint32(Bay.Phase),
		Bay.Deadline - int64(Context.Start.Resume->Host.Fence.Cut.Simulation));
}
#endif
