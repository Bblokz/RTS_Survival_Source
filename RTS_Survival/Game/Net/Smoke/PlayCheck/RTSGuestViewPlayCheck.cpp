#include "RTSGuestViewPlayCheck.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "RTS_Survival/Units/Aircraft/GliderDelivery/GliderTankDelivery.h"
#include "RTS_Survival/Missions/MissionProps/SovietCargoTrain/SovietCargoTrain.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/Tests/TrenchPositionTestHelpers.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Missions/EnemyMissionPlayers.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

namespace RTSGuestViewSchedule
{
	constexpr float StartDelay = 30.f;
	constexpr float Hold = 4.f;
	constexpr float Timeout = 45.f;
	// The trucks drive to their places and unfold there.
	constexpr float BuildTimeout = 180.f;
	constexpr float Settle = 1.5f;
	constexpr int32 LastRow = 33;
	constexpr int32 Rail = 1;
	constexpr int32 ColdMortar = 11;
	constexpr int32 Converter = 20;
	constexpr int32 Ambush = 23;
	constexpr int32 Structure = 24;
	constexpr int32 Dropship = 30;
	constexpr int32 Crane = 33;
	constexpr const TCHAR* Accepted = TEXT("accepted");

	void Protect(AActor& Actor)
	{
		// The same private switch as the sale map test keeps incidental combat from erasing rejoin evidence.
		auto* const Health = Actor.FindComponentByClass<UHealthComponent>();
		const auto* const Flag = FindFProperty<FBoolProperty>(UHealthComponent::StaticClass(), TEXT("bIsInvulnerable"));
		if (IsValid(Health) && Flag)
		{
			Flag->SetPropertyValue_InContainer(Health, true);
		}
	}

	void ProtectSoldiers(AActor& Actor)
	{
		const auto* const Squad = Cast<ASquadController>(&Actor);
		if (not Squad)
		{
			return;
		}
		for (auto* const Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			if (IsValid(Soldier))
			{
				Protect(*Soldier);
			}
		}
	}
}

FGuestViewSeat& URTSGuestViewPlayCheck::Seat(const uint8 Player)
{
	return Player == FRTSMatchSlots::Guest ? M_Guest : M_Host;
}

void FGuestViewSeat::ResetRow()
{
	Load.Reset();
	Result = nullptr;
	Waiting = TEXT("spawn_timeout");
	Stage = 0;
	Next = 0;
	Before = 0;
}

void FGuestViewSeat::Finish(const bool bAccepted, const TCHAR* const Reason)
{
	Result = bAccepted ? RTSGuestViewSchedule::Accepted : Reason;
}

AActor* FGuestViewSeat::Live(const EUnit Key) const
{
	auto* const Actor = Units.FindRef(Key).Get();
	return IsValid(Actor) && Actor->IsUnitAlive() ? Actor : nullptr;
}

bool FGuestViewSeat::Failed(const EUnit Key) const
{
	return ReadyAt.Contains(Key) && not Live(Key);
}

void FGuestViewSeat::Remember(const EUnit Key, AActor* const Actor)
{
	Units.Add(Key, Actor);
	if (not IsValid(Actor))
	{
		ReadyAt.Add(Key, 0);
		return;
	}
	RTSGuestViewSchedule::Protect(*Actor);
	if (Key == EUnit::Ambusher || Key == EUnit::Bait)
	{
		if (auto* const TankActor = Cast<ATankMaster>(Actor))
		{
			TankActor->AcquireMountedWeaponLock(Actor->GetWorld()->GetSubsystem<URTSGuestViewPlayCheck>());
		}
	}
	ReadyAt.Add(Key, Actor->GetWorld()->GetTimeSeconds() + RTSGuestViewSchedule::Settle);
}

void FGuestViewSeat::HoldFire(UWorld& World) const
{
	// A return shot could spend the warning on damage, or change the ammunition saved for rejoin.
	auto* const Check = World.GetSubsystem<URTSGuestViewPlayCheck>();
	const auto Fixtures = Units;
	for (const auto& Entry : Fixtures)
	{
		auto* const Vehicle = Cast<ATankMaster>(Entry.Value.Get());
		if (IsValid(Vehicle) && Vehicle->IsUnitAlive())
		{
			Vehicle->AcquireMountedWeaponLock(Check);
		}
	}
}

bool FGuestViewSeat::Ground(UWorld& World, const EUnit Key, FVector& Out) const
{
	const auto* const Home = EnemyMissionPlayers::LivingHQ(&World, Player);
	auto* const Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (not IsValid(Home) || not IsValid(Nav))
	{
		return false;
	}
	constexpr int32 Columns = 5;
	constexpr double Pitch = 1300.;
	constexpr double FirstRow = 1500.;
	// Later rows find the first side full of earlier fixtures, so go on along the two other sides.
	constexpr int32 RowsPerSide = 10;
	constexpr int32 Attempts = 3 * RowsPerSide;
	constexpr double Clearance = 950.;
	const FVector Extent(475, 475, 1400);
	if (Key == EUnit::Bottle)
	{
		// The bottle has to come from behind the tank, within 9 m.
		const auto* const Target = Live(EUnit::Bait);
		constexpr double Behind = 650.;
		FNavLocation Point;
		const bool bFound = Target && Nav->ProjectPointToNavigation(
			Target->GetActorLocation() - Target->GetActorForwardVector() * Behind, Point, Extent);
		Out = Point.Location;
		return bFound;
	}
	if (Key == EUnit::Ambusher)
	{
		const auto* const Target = Live(EUnit::Bait);
		constexpr double Separation = 1750.;
		FNavLocation Point;
		if (not Target || not Nav->ProjectPointToNavigation(Target->GetActorLocation() + FVector::ForwardVector * Separation,
			Point, Extent))
		{
			return false;
		}
		Out = Point.Location;
		return true;
	}
	if (Key == EUnit::Shrapnel)
	{
		// Well inside the gun's range of 21 m.
		const auto* const Target = Live(EUnit::Bait);
		constexpr double Distance = 1200.;
		FNavLocation Point;
		const bool bFound = Target && Nav->ProjectPointToNavigation(
			Target->GetActorLocation() + FVector::RightVector * Distance, Point, Extent);
		Out = Point.Location;
		return bFound;
	}
	const int32 Cell = int32(Key);
	const double Side = Player == FRTSMatchSlots::Host ? 1. : -1.;
	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		const double Across = (Cell % Columns - Columns / 2) * Pitch;
		const double Along = FirstRow + (Cell / Columns + Attempt % RowsPerSide) * Pitch;
		const int32 Turn = Attempt / RowsPerSide;
		FNavLocation Point;
		const FVector Offset = Turn == 0 ? FVector(Across, Side * Along, 0)
			: FVector(Turn == 1 ? Along : -Along, Across, 0);
		const FVector Desired = Home->GetActorLocation() + Offset;
		if (not Nav->ProjectPointToNavigation(Desired, Point, Extent))
		{
			continue;
		}
		Out = Point.Location;
		bool bClear = true;
		for (const auto& Entry : Units)
		{
			const auto* const Other = Entry.Value.Get();
			bClear &= not Other || FVector::DistSquared2D(Out, Other->GetActorLocation()) > FMath::Square(Clearance);
		}
		if (bClear)
		{
			return true;
		}
	}
	return false;
}

bool FGuestViewSeat::Begin(UWorld& World, const EUnit Key, const FTrainingOption& Option)
{
	const bool bSoviet = Key == EUnit::Ambusher || Key == EUnit::Bottle;
	const uint8 Owner = bSoviet ? FRTSMatchSlots::Soviet : Player;
	if (Units.Contains(Key))
	{
		if (Failed(Key))
		{
			Finish(false, TEXT("unit_unavailable"));
			return false;
		}
		if (not ReadyAt.Contains(Key) || World.GetTimeSeconds() < ReadyAt.FindRef(Key))
		{
			return false;
		}
		auto* const Actor = Live(Key);
		if (not Actor || FRTSPlayers::GetOwningPlayerOfActor(Actor) != Owner)
		{
			Finish(false, TEXT("wrong_owner"));
			return false;
		}
		RTSGuestViewSchedule::ProtectSoldiers(*Actor);
		return true;
	}
	auto* const Spawner = FRTS_Statics::GetAsyncSpawner(&World);
	FVector Spot;
	if (not IsValid(Spawner) || not Ground(World, Key, Spot))
	{
		Finish(false, TEXT("no_spawner_or_ground"));
		return false;
	}
	const TWeakObjectPtr<URTSGuestViewPlayCheck> Check(World.GetSubsystem<URTSGuestViewPlayCheck>());
	constexpr double Lift = 100.;
	const FRotator Facing = Key == EUnit::Ambusher ? (-FVector::ForwardVector).Rotation() : FRotator::ZeroRotator;
	// A cached class can call back inline. Never hold a map reference across the request.
	Units.Add(Key);
	const bool bAsked = Spawner->AsyncSpawnOptionForPlayer(Owner, Option, Spot + FVector::UpVector * Lift,
		Check.Get(), int32(Key), [Check, Key, SeatId = Player](const FTrainingOption&, AActor* Actor, int32)
		{
			if (Check.IsValid())
			{
				Check->Seat(SeatId).Remember(Key, Actor);
			}
		}, Facing, Owner);
	if (not bAsked)
	{
		Remember(Key, nullptr);
		Finish(false, TEXT("spawn_refused"));
	}
	return false;
}

bool FGuestViewSeat::Tank(UWorld& World, const EUnit Key, const ETankSubtype Type)
{
	return Begin(World, Key, FTrainingOption(EAllUnitType::UNType_Tank, uint8(Type)));
}

bool FGuestViewSeat::Squad(UWorld& World, const EUnit Key, const ESquadSubtype Type)
{
	return Begin(World, Key, FTrainingOption(EAllUnitType::UNType_Squad, uint8(Type)));
}

void FGuestViewSeat::Advance(UWorld& World, const int32 Row)
{
	if (Result || World.GetTimeSeconds() < Next)
	{
		return;
	}
	switch (Row)
	{
	case 1:
		return Train(World);
	case 2:
		return Swap(World);
	case 3:
		return Research(World);
	case 4:
		return Trench(World);
	case 5:
		return Flare(World);
	case 6:
		return Grenades(World);
	case 7:
		return Airburst(World);
	case 8:
		return Rockets(World);
	case 9:
		return Glider(World);
	case 10:
		return Sell(World);
	case 11:
		return Mortar(World);
	case 12:
		return Power(World);
	case 13:
		return Income(World);
	case 14:
		return Harvest(World);
	case 15:
		return TeamWeapon(World);
	case 16:
		return Bars(World);
	case 17:
		return Reload(World);
	case 18:
		return Experience(World);
	case 19:
		return Ammo(World);
	case 20:
		return Converter(World);
	case 21:
		return Voice(World, false);
	case 22:
		return Voice(World, true);
	case 23:
		return Ambush(World);
	case 24:
		return Placement(World);
	case 25:
		return Rally(World);
	case 26:
		return Promotion(World);
	case 27:
		return CalledBack(World);
	case 28:
		return Splitter(World);
	case 29:
		return PiercingLaser(World);
	case 30:
		return Dropship(World);
	case 31:
		return Shrapnel(World);
	case 32:
		return Bottle(World);
	case 33:
		return CraneDeath(World);
	}
}

void URTSGuestViewPlayCheck::RunRow(UWorld& World)
{
	using namespace RTSGuestViewSchedule;
	if (M_Row > LastRow)
	{
		bM_Done = true;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE GUESTVIEW done ok=%d failed=%d"), M_Passed, LastRow - M_Passed);
		return;
	}
	const bool bHost = M_Row != Converter && M_Row != Crane;
	const bool bGuest = M_Row != Rail && M_Row != ColdMortar && M_Row != Ambush
		&& (M_Row <= Dropship || M_Row == Crane);
	if (bHost)
	{
		M_Host.Advance(World, M_Row);
	}
	if (bGuest)
	{
		M_Guest.Advance(World, M_Row);
	}
	const float Limit = M_Row == Structure || M_Row == Dropship ? BuildTimeout : Timeout;
	if (((bHost && not M_Host.Result) || (bGuest && not M_Guest.Result)) && M_Elapsed - M_Start < Limit)
	{
		return;
	}
	const auto* const First = M_Host.Result ? M_Host.Result : M_Host.Waiting;
	const auto* const Second = M_Guest.Result ? M_Guest.Result : M_Guest.Waiting;
	const auto* const Why = bHost && First != Accepted ? First : (bGuest ? Second : Accepted);
	const bool bOk = Why == Accepted;
	UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE GUESTVIEW trigger row=%d ok=%d why=%s"), M_Row, int32(bOk), Why);
	M_Passed += int32(bOk);
	++M_Row;
	M_Start = M_Elapsed + Hold;
	if (M_Row >= Ambush)
	{
		M_Host.HoldFire(World);
		M_Guest.HoldFire(World);
	}
	M_Host.ResetRow();
	M_Guest.ResetRow();
}
TArray<uint8> FGuestViewSeat::Look(const AActor& Actor, const ERTSNetLookField Field)
{
	constexpr int32 BufferSize = FRTSNetEvent::Capacity;
	uint8 Bytes[BufferSize] = {};
	const auto Readers = FRTSNetLookFields::Get(Field);
	for (const auto& Reader : Readers)
	{
		const int32 Size = Reader.Read ? Reader.Read(Actor, uint8(Field), MakeArrayView(Bytes)) : 0;
		if (Size > 0 && Size <= BufferSize)
		{
			return TArray<uint8>(Bytes, Size);
		}
	}
	return {};
}

namespace RTSGuestViewSchedule
{
	const FSoftObjectPath TrainClass(TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/DataAssets/Train/"
		"BP_SovietCargoTrain.BP_SovietCargoTrain_C"));
	const FSoftObjectPath CargoMesh(TEXT("/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin/DataAssets/Train/"
		"SM_CargoTank_T3476.SM_CargoTank_T3476"));
	const FSoftObjectPath GliderClass(TEXT("/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/Mammut/"
		"BP_GliderTankDelivery_Mammut.BP_GliderTankDelivery_Mammut_C"));

	bool Loaded(FGuestViewSeat& Seat, const TArray<FSoftObjectPath>& Assets)
	{
		if (not Seat.Load)
		{
			Seat.Waiting = TEXT("asset_timeout");
			Seat.Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(Assets, FStreamableDelegate());
		}
		if (not Seat.Load)
		{
			Seat.Finish(false, TEXT("asset_refused"));
			return false;
		}
		return Seat.Load->HasLoadCompleted();
	}

	ASovietCargoTrain* StartRail(UWorld& World, const FVector& Stop)
	{
		auto* const Class = Cast<UClass>(TrainClass.ResolveObject());
		auto* const Cargo = Cast<UStaticMesh>(CargoMesh.ResolveObject());
		if (not IsValid(Class) || not Class->IsChildOf(ASovietCargoTrain::StaticClass()) || not IsValid(Cargo))
		{
			return nullptr;
		}
		constexpr double RunLength = 4800.;
		const FVector Start = Stop - FVector::ForwardVector * RunLength;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* const Train = World.SpawnActor<ASovietCargoTrain>(Class, Start, FRotator::ZeroRotator, Params);
		if (not IsValid(Train))
		{
			return nullptr;
		}
		constexpr int32 GoodsWagons = 1;
		Train->StartRun({Start, Stop}, Stop, {Cargo}, GoodsWagons);
		return IsValid(Train) && not Train->GetCargoWorldLocations().IsEmpty() ? Train : nullptr;
	}

	bool AddPosition(ARTSFieldTrench& Line, const int32 Piece, const EBuildingExpansionType Type)
	{
		const auto& Pieces = Line.GetPieces();
		if (not Pieces.IsValidIndex(Piece))
		{
			return false;
		}
		const FVector Near = Pieces[Piece].GroundTransform.GetLocation();
		auto* const Position = Line.GetCanAddModification(Piece, Near) ? Line.AddModification(Piece, Type, Near) : nullptr;
		return IsValid(Position) && Position->GetModificationType() == Type
			&& (Type != EBuildingExpansionType::BTX_GerTrenchMG42 || IsValid(Position->GetGun()));
	}
}

void FGuestViewSeat::Train(UWorld& World)
{
	if (not Units.Contains(EUnit::Train))
	{
		if (not RTSGuestViewSchedule::Loaded(*this, {RTSGuestViewSchedule::TrainClass, RTSGuestViewSchedule::CargoMesh}))
		{
			return;
		}
		FVector Stop;
		auto* const Rail = Ground(World, EUnit::Train, Stop) ? RTSGuestViewSchedule::StartRail(World, Stop) : nullptr;
		Units.Add(EUnit::Train, Rail);
		Waiting = TEXT("arrival_timeout");
	}
	auto* const Rail = Cast<ASovietCargoTrain>(Units.FindRef(EUnit::Train).Get());
	if (not IsValid(Rail))
	{
		return Finish(false, TEXT("train_unavailable"));
	}
	if (not Rail->GetHasArrived())
	{
		return;
	}
	if (Stage == 0)
	{
		Rail->HideCargo();
		Next = World.GetTimeSeconds() + RTSGuestViewSchedule::Hold;
		++Stage;
		return;
	}
	Rail->Depart();
	Finish(IsValid(Rail) && not Rail->GetHasArrived(), TEXT("depart_refused"));
}

void FGuestViewSeat::Glider(UWorld& World)
{
	if (not RTSGuestViewSchedule::Loaded(*this, {RTSGuestViewSchedule::GliderClass}))
	{
		return;
	}
	auto* const Class = Cast<UClass>(RTSGuestViewSchedule::GliderClass.ResolveObject());
	FGliderDeliveryOrder Order;
	if (not IsValid(Class) || not Class->IsChildOf(AGliderTankDelivery::StaticClass())
		|| not Ground(World, EUnit::Glider, Order.StopLocation))
	{
		return Finish(false, TEXT("no_glider_or_ground"));
	}
	constexpr double Skid = 1800.;
	constexpr float Approach = 5000.f;
	Order.TouchdownLocation = Order.StopLocation - FVector::ForwardVector * Skid;
	Order.ApproachDistance = Approach;
	Order.OwningPlayer = Player;
	Order.TankOption = FTrainingOption(EAllUnitType::UNType_Tank, uint8(ETankSubtype::Tank_Pz38t));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* const Plane = World.SpawnActor<AGliderTankDelivery>(Class, Order.TouchdownLocation, FRotator::ZeroRotator, Params);
	if (not IsValid(Plane))
	{
		return Finish(false, TEXT("glider_spawn"));
	}
	Plane->StartDelivery(Order);
	Units.Add(EUnit::Glider, Plane);
	Finish(IsValid(Plane) && Plane->GetDeliveryPhase() == EGliderDeliveryPhase::TowedApproach, TEXT("no_approach"));
}

void FGuestViewSeat::Trench(UWorld& World)
{
	if (not Units.Contains(EUnit::Trench))
	{
		constexpr int32 Straights = 5;
		constexpr float DigSeconds = 0.05f;
		FVector Start;
		if (not Ground(World, EUnit::Trench, Start))
		{
			return Finish(false, TEXT("no_trench_ground"));
		}
		Units.Add(EUnit::Trench, TrenchPositionTestHelpers::SpawnStraightTrench(World, Start, 0.f, Straights, Player, DigSeconds));
		Waiting = TEXT("dig_timeout");
		return;
	}
	auto* const Line = Cast<ARTSFieldTrench>(Units.FindRef(EUnit::Trench).Get());
	if (not IsValid(Line))
	{
		return Finish(false, TEXT("no_trench"));
	}
	if (not TrenchPositionTestHelpers::GetIsFullyDug(Line))
	{
		return;
	}
	constexpr int32 GunPiece = 1;
	constexpr int32 PostPiece = 5;
	const bool bGun = RTSGuestViewSchedule::AddPosition(*Line, GunPiece, EBuildingExpansionType::BTX_GerTrenchMG42);
	const bool bPost = RTSGuestViewSchedule::AddPosition(*Line, PostPiece, EBuildingExpansionType::BTX_GerTrenchObservation);
	Finish(bGun && bPost, TEXT("position_refused"));
}
#endif

#if RTS_WITH_MAP_TESTS
bool URTSGuestViewPlayCheck::GetIsAsked()
{
	return FParse::Param(FCommandLine::Get(), TEXT("NetSmokeGuestView"));
}

bool URTSGuestViewPlayCheck::RunAndGetIsDone()
{
	bM_Released = true;
	return bM_Done;
}
#endif

bool URTSGuestViewPlayCheck::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const auto* const World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && GetIsAsked()
		&& Super::ShouldCreateSubsystem(Outer);
#else
	return false;
#endif
}

TStatId URTSGuestViewPlayCheck::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URTSGuestViewPlayCheck, STATGROUP_Tickables);
}

void URTSGuestViewPlayCheck::Tick(const float DeltaTime)
{
#if RTS_WITH_MAP_TESTS
	auto* const World = GetWorld();
	const auto* const Match = FRTSMatchStart::Find(World);
	if (not Match || not Match->bReleased || FRTSStartGate::Held(World))
	{
		return;
	}
	if (not bM_Started)
	{
		bM_Started = true;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE GUESTVIEW world side=%s"), Match->bHost ? TEXT("host") : TEXT("guest"));
		M_Host.Player = FRTSMatchSlots::Host;
		M_Guest.Player = FRTSMatchSlots::Guest;
		M_Start = RTSGuestViewSchedule::StartDelay;
		bM_Done = not Match->bHost;
		// The Berlin case says when, see RunAndGetIsDone. Without it the rows start by themselves.
		bM_Released = bM_Released || not FParse::Param(FCommandLine::Get(), TEXT("CoopBerlinCheck"));
	}
	if (not Match->bHost)
	{
		M_Guest.GuestClicks(*World);
	}
	// A film refuses every order, so its time must not count as a refused row.
	if (bM_Done || not bM_Released || Match->CoopBlocked())
	{
		return;
	}
	M_Elapsed += DeltaTime;
	if (Match->bHost && M_Elapsed >= M_Start)
	{
		RunRow(*World);
	}
#endif
}
