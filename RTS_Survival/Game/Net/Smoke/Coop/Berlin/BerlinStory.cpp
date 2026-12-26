#include "BerlinRun.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "Engine/OverlapResult.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace BerlinCheck
{
	static FString GuestFlag(const ASupplyPoint& Point, const FRTSCoopChoices& Choices)
	{
		const auto* Slots = URTSPlayerStatesSubsystem::Match(Point.GetWorld());
		const auto* Seat = Slots ? Slots->Find(Guest) : nullptr;
		if (not Seat || Seat->Faction != Choices.Faction || Seat->Palette != Choices.Palette)
		{
			return FString();
		}
		const FLinearColor Expected = Slots->Paint(Guest);
		constexpr int32 Start = FRTS_TeamColor::TeamColorPrimitiveDataIndex;
		constexpr int32 Channels = 4;
		constexpr int32 Banner = 0;
		const TInlineComponentArray<UMeshComponent*> Meshes(&Point);
		for (const auto* Mesh : Meshes)
		{
			if (not IsValid(Mesh) || Mesh->GetFName() != TEXT("Flag"))
			{
				continue;
			}
			const auto& Data = Mesh->GetCustomPrimitiveData().Data;
			auto* Material = Mesh->GetMaterial(Banner);
			if (not IsValid(Material) || Data.Num() < Start + Channels)
			{
				return FString();
			}
			const FLinearColor Actual(Data[Start], Data[Start + 1], Data[Start + 2], Data[Start + 3]);
			return Actual == Expected && Actual.A > 0 ? Material->GetPathName() : FString();
		}
		return FString();
	}

	static AActor* TruckActor(const FBerlinFrame& Frame, const FRTSNetAddress Address)
	{
		if (not Frame.Context.Start.bHost)
		{
			return Frame.Stream.OrderActor(Address);
		}
		for (TActorIterator<ATankMaster> Tank(&Frame.World); Tank; ++Tank)
		{
			if (Frame.Stream.OrderAddress(**Tank).Key() == Address.Key())
			{
				return *Tank;
			}
		}
		return nullptr;
	}

	static ASquadUnit* Visit(const FBerlinFrame& Frame, const uint8 Owner, const FVector2D Centre)
	{
		constexpr double PlacementTolerance = 150;
		for (TActorIterator<ASquadUnit> Soldier(&Frame.World); Soldier; ++Soldier)
		{
			if (not Soldier->IsUnitAlive() || FRTSPlayers::GetOwningPlayerOfActor(*Soldier) != Owner)
			{
				continue;
			}
			const FVector Goal(Centre, Soldier->GetActorLocation().Z);
			if (FVector::Dist2D(Goal, Soldier->GetActorLocation()) <= PlacementTolerance)
			{
				return *Soldier;
			}
			bool bProjected = false;
			const FVector Surface = RTSFunctionLibrary::GetLocationProjected(&Frame.World, Goal, true, bProjected);
			// The capsule's centre: on the surface itself the soldier sinks through the ground.
			const FVector Lift = FVector::UpVector * Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			Soldier->SetActorLocation(bProjected ? Surface + Lift : Goal, false, nullptr, ETeleportType::TeleportPhysics);
			return *Soldier;
		}
		return nullptr;
	}

	/** @return The units the crane's capture sphere sees, as name:owner, the same query ASupplyPoint makes. */
	static FString PresentAtCrane(const ASupplyPoint& Point)
	{
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
		Objects.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
		TArray<FOverlapResult> Overlaps;
		Point.GetWorld()->OverlapMultiByObjectType(Overlaps, Point.GetActorLocation(), FQuat::Identity, Objects,
			FCollisionShape::MakeSphere(Point.GetSupplyPointSettings().CaptureRadius),
			FCollisionQueryParams(TEXT("BerlinSupplyTrace"), false, &Point));
		TSet<const AActor*> Seen;
		FString Present;
		for (const FOverlapResult& Overlap : Overlaps)
		{
			const AActor* Actor = Overlap.GetActor();
			if (not Actor || Seen.Contains(Actor) || not (Actor->IsA<ASquadUnit>() || Actor->IsA<ATankMaster>()))
			{
				continue;
			}
			Seen.Add(Actor);
			Present += FString::Printf(TEXT("%s%s:%d"), Present.IsEmpty() ? TEXT("") : TEXT(","), *Actor->GetName(),
				FRTSPlayers::GetOwningPlayerOfActor(Actor));
		}
		return Present;
	}

	static void TraceSupply(FBerlinRun& Run, const FBerlinFrame& Frame, const ASquadUnit* Visitor,
		const FCoopBayLook& Look, const bool bReadable)
	{
		const auto* Point = Frame.Context.Players.Crane.Get();
		if (not Point)
		{
			return;
		}
		const bool bInside = IsValid(Visitor) && FVector::Dist(Visitor->GetActorLocation(), Point->GetActorLocation())
			<= Point->GetSupplyPointSettings().CaptureRadius;
		const float Progress = Point->GetCaptureProgress();
		const TCHAR* Flag = Progress <= 0.f ? TEXT("down") : Progress >= 1.f ? TEXT("up") : TEXT("partial");
		FString State = FString::Printf(TEXT("visitor=%s inside=%d owner=%u flag=%s capturer=%u rate=%d ")
			TEXT("readable=%d holder=%u generation=%u phase=%d lease=%u"),
			*GetNameSafe(Visitor), bInside, Point->GetOwningPlayer(), Flag, Look.Capturer, Look.Rate,
			bReadable, Look.Holder, Look.Generation, int32(Look.Phase), Look.Lease);
		if (Run.bHost)
		{
			State += TEXT(" present=") + PresentAtCrane(*Point);
		}
		if (Run.bHost)
		{
			const auto Live = Frame.Context.Players.Bay->Capture([&Frame](ATankMaster* Truck)
			{
				return Frame.Stream.OrderAddress(*Truck).Key();
			});
			State += FString::Printf(TEXT(" liveTrips=%u,%u"), Live.Trucks[0].Trip, Live.Trucks[1].Trip);
		}
		for (const auto& Truck : Look.Trucks)
		{
			const FRTSNetAddress Address{Truck.Actor >> 2, ERTSNetAddressKind(Truck.Actor & 3)};
			const bool bResolved = Run.Trips.Contains(Truck.Trip)
				|| (Truck.Actor && IsValid(TruckActor(Frame, Address)));
			State += FString::Printf(TEXT(" trip=%u actor=%llu truckPhase=%d resolved=%d"), Truck.Trip, Truck.Actor,
				int32(Truck.Phase), bResolved);
		}
		if (Run.LastSupplyState != State)
		{
			Run.LastSupplyState = State;
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_SUPPLY side=%s %s"), *Run.Side, *State);
		}
	}

	/** Takes the visitor out of the cover he held elsewhere, which would pull him back there every frame. */
	static void SendVisitor(FBerlinRun& Run, ASquadUnit* const Visitor)
	{
		if (not Visitor || Run.SupplyVisitor == Visitor)
		{
			return;
		}
		Run.SupplyVisitor = Visitor;
		if (ASquadController* const Squad = Visitor->GetSquadControllerChecked().Get())
		{
			Squad->MoveToLocation(Visitor->GetActorLocation(), true, FRotator::ZeroRotator);
		}
	}

	static void VisitStage(const FBerlinFrame& Frame, const uint8 Owner, const EBerlinStage Id)
	{
		auto* Manager = Frame.Context.Manager.Get();
		const auto* Stage = Manager ? Manager->FindStage(int32(Id)) : nullptr;
		if (Stage && Stage->RadiusCm > 0)
		{
			Visit(Frame, Owner, Stage->Centre);
		}
	}

	// Seat zero holds the pre-grant snapshot, including squads still loading.
	constexpr uint8 BeforeGrants = 0;

	static void SnapshotSquads(FBerlinRun& Run, UWorld& World)
	{
		auto& Existing = Run.RewardsSeen.FindOrAdd(BeforeGrants);
		for (TActorIterator<ASquadController> Actor(&World); Actor; ++Actor)
		{
			Existing.Add(FObjectKey(*Actor));
		}
	}

	static bool HasReplica(FBerlinRun& Run, const FBerlinFrame& Frame, const ASquadController& Squad,
		const uint8 Expected)
	{
		const auto& Replicas = Frame.Stream.GetClientSquads();
		const auto& Table = Replicas.GetTable();
		bool bFound = false;
		for (int32 Index = 0; Index < Table.Num(); ++Index)
		{
			const auto& Soldier = Table.GetSoldier(Index);
			if (Replicas.FindSquadActor(Soldier.SlotId.SquadId) != &Squad)
			{
				continue;
			}
			auto* Puppet = Cast<ASquadUnit>(Soldier.Puppet.Get());
			const int32 Owner = IsValid(Puppet) ? FRTSPlayers::GetOwningPlayerOfActor(Puppet) : INDEX_NONE;
			if (Owner <= 0)
			{
				return false;
			}
			if (Owner != Expected)
			{
				Run.Check(TEXT("reward_replica_owner"), false,
					FString::Printf(TEXT("expected=%u actual=%d"), Expected, Owner));
				return false;
			}
			bFound = true;
		}
		return bFound;
	}

	static bool RewardSquads(FBerlinRun& Run, const FBerlinFrame& Frame)
	{
		using Squad = ESquadSubtype;
		for (TActorIterator<ASquadController> Actor(&Frame.World); Actor; ++Actor)
		{
			const FObjectKey Identity(*Actor);
			if (Run.RewardsSeen.FindChecked(BeforeGrants).Contains(Identity))
			{
				continue;
			}
			const auto* Unit = Actor->FindComponentByClass<URTSComponent>();
			const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(*Actor);
			if (not IsValid(Unit) || (Run.bHost ? not Actor->GetIsSquadFullyLoaded() : Owner <= 0))
			{
				continue;
			}
			const auto Type = Unit->GetSubtypeAsSquadSubtype();
			const uint8 Expected = Type == Squad::Squad_Ger_Burrowers ? Host :
				Type == Squad::Squad_Ger_JagerTruppKar98k ? Guest : 0;
			// A guest learns a fresh squad's owner with its binding, which comes with its soldiers' rows.
			if (not Expected || (not Run.bHost && not HasReplica(Run, Frame, **Actor, Expected)))
			{
				continue;
			}
			if (Owner != Expected)
			{
				Run.Check(TEXT("reward_owner"), false, FString::Printf(TEXT("squad=%s expected=%u actual=%d"),
					*Actor->GetName(), Expected, Owner));
				return false;
			}
			Run.RewardsSeen.FindOrAdd(Expected).Add(Identity);
		}
		const int32 First = Run.RewardsSeen.FindOrAdd(Host).Num();
		const int32 SecondCount = Run.RewardsSeen.FindOrAdd(Guest).Num();
		if (First > 1 || SecondCount > 1)
		{
			Run.Check(TEXT("duplicate_grant"), false);
		}
		return First == 1 && SecondCount == 1;
	}
}

void FBerlinRun::Rewards(const FBerlinFrame& Frame)
{
	using namespace BerlinCheck;
	const auto* Cellar = Frame.Row(ECoopRow::Grant, uint32(EBerlinGrant::Cellar));
	const auto* Crash = Frame.Row(ECoopRow::Grant, uint32(EBerlinGrant::Crash));
	if (bHost && not Cellar)
	{
		VisitStage(Frame, Host, EBerlinStage::CellarPeople);
		return;
	}
	if (bHost && not Crash)
	{
		VisitStage(Frame, Guest, EBerlinStage::Ju52Crash);
		return;
	}
	if (not Cellar || not Crash)
	{
		return;
	}
	if (not RewardsSeen.Contains(BeforeGrants) || not RewardSquads(*this, Frame))
	{
		return;
	}
	if (Cellar->Fields[FCoopRow::Recipient] != Host || Crash->Fields[FCoopRow::Recipient] != Guest)
	{
		Check(TEXT("grants"), false);
		return;
	}
	FirstReward = FirstReward ? FirstReward : Frame.Context.Now;
	constexpr uint32 ObserveDuplicates = 5 * Second;
	if (Frame.Context.Now >= FirstReward + ObserveDuplicates)
	{
		Check(TEXT("grants"), true, FString::Printf(TEXT("cellar=%u crash=%u"),
			Cellar->Fields[FCoopRow::GrantedAt], Crash->Fields[FCoopRow::GrantedAt]));
		Check(TEXT("delivery"), true, TEXT("burrowers=1 jager=1"));
	}
}

void FBerlinRun::Supply(const FBerlinFrame& Frame)
{
	using namespace BerlinCheck;
	auto& Players = Frame.Context.Players;
	auto* Point = Players.Crane.Get();
	if (Passed.Contains(TEXT("supply")))
	{
		return;
	}
	if (not Point || not Players.Bay)
	{
		Check(TEXT("supply"), false, Point ? TEXT("reason=no_bay") : TEXT("reason=no_crane"));
		return;
	}
	if (not bSupplyStarted)
	{
		SupplyGapSeconds = (SupplyTrips - 1) * Point->GetSupplyPointSettings().TimeBetweenTrucks;
		bSupplyStarted = true;
		ClearCraneGuards(Frame);
		if (not Players.Crane.Get() || not Players.Bay)
		{
			return;
		}
	}
	// A Soviet flag must first be lowered. Keep a guest soldier present through both halves.
	auto* const Visitor = bHost && Point->GetOwningPlayer() != Guest
		? Visit(Frame, Guest, FVector2D(Point->GetActorLocation())) : nullptr;
	SendVisitor(*this, Visitor);
	if (Visitor)
	{
		// Soviet reinforcements keep walking into the circle and contest it; the case tests the trucks, not the fight.
		ClearCraneCircle(Frame, Point->GetActorLocation(), Point->GetSupplyPointSettings().CaptureRadius);
	}
	FCoopBayLook Look = Players.Previous;
	const bool bReadable = bHost || Players.Bay->Readback(Look, Frame.Stream);
	TraceSupply(*this, Frame, Visitor, Look, bReadable);
	if (not bReadable || Look.Holder != Guest || Point->GetOwningPlayer() != Guest)
	{
		return;
	}
	for (const auto& Truck : Look.Trucks)
	{
		if (not Truck.Trip || Trips.Contains(Truck.Trip))
		{
			bLastTruckLoaded |= Truck.Trip && Truck.Trip == Trips.Last() && Truck.bLoaded;
			continue;
		}
		const FRTSNetAddress Address{Truck.Actor >> 2, ERTSNetAddressKind(Truck.Actor & 3)};
		auto* Unit = TruckActor(Frame, Address);
		if (not IsValid(Unit))
		{
			continue;
		}
		const int32 Owner = FRTSPlayers::GetOwningPlayerOfActor(Unit);
		// Turns alternate within one capture; a recapture (new generation) restarts them with the capturer, and the
		// driver always captures with the guest (FCoopSupplyQueue::Capture).
		if (Trips.IsEmpty() || Look.Generation != TripGeneration)
		{
			TripTurn = 0;
		}
		else if (not bLastTruckLoaded)
		{
			// Shot on the way there: its owner keeps the turn (FCoopSupplyQueue::Commit moves it on only at the crane).
			--TripTurn;
		}
		bLastTruckLoaded = false;
		const uint8 Expected = TripTurn % CoopBerlin::Seats ? Host : Guest;
		++TripTurn;
		TripGeneration = Look.Generation;
		Check(FString::Printf(TEXT("truck%d"), Trips.Num() + 1), Owner == Expected
			&& (Trips.IsEmpty() || Truck.Trip == Trips.Last() + 1),
			FString::Printf(TEXT("owner=%d trip=%u"), Owner, Truck.Trip));
		Trips.Add(Truck.Trip);
		// Each delivered truck is progress: during the war a round trip takes minutes, so the step's time limit runs
		// from the last truck rather than from the step's start. A stalled supply still times out.
		Waiting = FPlatformTime::Seconds();
	}
	if (Trips.Num() >= SupplyTrips)
	{
		Check(TEXT("supply"), true, FString::Printf(TEXT("generation=%u"), Look.Generation));
	}
}

void FBerlinRun::Relay(const FBerlinFrame& Frame)
{
	using namespace BerlinCheck;
	if (bHost && not Passed.Contains(TEXT("relay")))
	{
		VisitStage(Frame, Guest, Frame.Active(EBerlinStage::ReachLeitturm)
			? EBerlinStage::ReachLeitturm : EBerlinStage::HoldRelay);
	}
	auto* Root = FCoopMapValidator::Bindings(Frame.World);
	auto* Point = Root ? Cast<ASupplyPoint>(Root->Source(TEXT("BP_Berlin_RelayFlag")).Get()) : nullptr;
	// After the alarm (Full) Soviet squads hold the relay and shoot every visitor; the case tests the relay, not
	// the fight, as Supply does at the crane. The Relay case alone runs before the war and stays contested.
	if (bHost && Point && Steps.Contains(TEXT("war")) && not Passed.Contains(TEXT("relay")))
	{
		// Every patrol and wave comes to defend the relay (UBerlinRelayDefenceSubsystem), tanks with a long reach too.
		constexpr float DefenderReachCm = 12000.f;
		ClearCraneCircle(Frame, Point->GetActorLocation(), Point->GetSupplyPointSettings().CaptureRadius, DefenderReachCm);
	}
	const auto* Timer = Frame.Row(ECoopRow::Timer, uint32(EBerlinStage::HoldRelay));
	const auto* Stage = Frame.Row(ECoopRow::Stage, uint32(EBerlinStage::HoldRelay));
	const FString State = FString::Printf(TEXT("owner=%d duration=%d target=%d material=%s"),
		Point ? int32(Point->GetOwningPlayer()) : -1, Timer ? int32(Timer->Fields[FCoopRow::Duration]) : -1,
		Stage ? int32(Stage->Fields[FCoopRow::Target]) : -1,
		Point ? *GuestFlag(*Point, Frame.Setup.Guest.Choices) : TEXT(""));
	if (State != LastRelayState)
	{
		LastRelayState = State;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE BERLIN_RELAY side=%s %s"), *Side, *State);
	}
	if (Frame.Context.bFinished && not Passed.Contains(TEXT("relay")))
	{
		// The hold can complete in the frame the match ends: judge the flag as it stands then.
		const bool bHeld = Point && Point->GetOwningPlayer() == Guest
			&& not GuestFlag(*Point, Frame.Setup.Guest.Choices).IsEmpty();
		Check(TEXT("relay"), bHeld, (bHeld ? TEXT("at_end ") : TEXT("reason=missing_guest_flag ")) + State);
		return;
	}
	if (not Point || Point->GetOwningPlayer() != Guest || not Timer || not Stage
		|| Timer->Fields[FCoopRow::Duration] == Stage->Fields[FCoopRow::Target])
	{
		return;
	}
	const auto& Choices = Frame.Setup.Guest.Choices;
	const FString Material = GuestFlag(*Point, Choices);
	if (Material.IsEmpty())
	{
		return;
	}
	Check(TEXT("relay"), true, FString::Printf(TEXT("owner=%u palette=%u material=%s"),
		Point->GetOwningPlayer(), Choices.Palette, *Material));
}

void FBerlinRun::Story(const FBerlinFrame& Frame)
{
	const FString& Step = Steps[Index];
	if (bHost && HoldWarSeconds() > 0)
	{
		// Nobody defends the bases in a performance run, and a lost HQ would end the measurement.
		KeepHeadquartersAlive(Frame.World);
	}
	if (bHost && not Frame.Context.bFinished && (not Passed.Contains(TEXT("quiet")) || Steps.Contains(TEXT("alarm"))
		|| Index <= Steps.IndexOfByKey(TEXT("quiet"))))
	{
		War(Frame);
	}
	if (bFailed)
	{
		return;
	}
	// Both peers reach quiet before the host can visit either reward site.
	if (Step == TEXT("quiet") && Steps.Contains(TEXT("grants")))
	{
		BerlinCheck::SnapshotSquads(*this, Frame.World);
	}
	if (Step == TEXT("grants"))
	{
		Rewards(Frame);
	}
	if (Step == TEXT("supply"))
	{
		Supply(Frame);
	}
	if (Step == TEXT("relay"))
	{
		const bool bHeldBack = FPlatformTime::Seconds() - Waiting < HoldWarSeconds();
		if (bHost && IsRepeatAsked())
		{
			RepeatWar(Frame);
		}
		else if (bHeldBack && bHost)
		{
			FeedWar(Frame.World);
		}
		if (not bHeldBack)
		{
			Relay(Frame);
		}
	}
	if (bHost && Step == TEXT("loss"))
	{
		Loss(Frame);
	}
	if (Step != TEXT("win"))
	{
		return;
	}
	const auto* Counter = Frame.Row(ECoopRow::Stage, uint32(EBerlinStage::Counterattack));
	if (not Counter || Counter->Fields[FCoopRow::State] != uint32(ECoopStageState::Completed))
	{
		return;
	}
	const uint32 Cleared = Counter->Fields[FCoopRow::Progress];
	Check(TEXT("cleared"), Cleared && Cleared == Counter->Fields[FCoopRow::Target],
		FString::Printf(TEXT("waves=%u"), Cleared));
	if (bHost)
	{
		uint32 Defeated = 0;
		for (const auto& Entry : Frame.Context.Rail)
		{
			Defeated += Entry.Value.Defeated;
		}
		Check(TEXT("kills"), Kills > 0 && Defeated > 0, FString::Printf(TEXT("count=%d defeated=%u"), Kills, Defeated));
	}
	if (not Frame.Context.bFinished)
	{
		Relay(Frame);
	}
}
#endif
