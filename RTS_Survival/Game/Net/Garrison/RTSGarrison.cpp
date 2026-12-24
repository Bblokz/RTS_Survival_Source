#include "RTSGarrison.h"

#include "../Events/RTSNetMapIds.h"
#include "../Events/RTSNetEventNotes.h"
#include "../Orders/RTSOrderCodec.h"
#include "Components/CapsuleComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentGarrisonSelectable.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderWorldSubsystem.h"
#include "NavigationSystem.h"
#include "Engine/World.h"

namespace RTSWindows
{
	AApartmentDestructibleActor* Resolve(UWorld& World, const uint32 Id)
	{
		return Cast<AApartmentDestructibleActor>(FRTSNetMapIds::Resolve(World, Id));
	}
}

TArray<uint8> FRTSGarrison::Encode(const uint32 Apartment, const uint16 Socket)
{
	return {uint8(Apartment), uint8(Apartment >> 8), uint8(Apartment >> 16), uint8(Apartment >> 24),
		uint8(Socket), uint8(Socket >> 8)};
}

void FRTSGarrison::Publish(AApartmentDestructibleActor& Apartment, ASquadUnit& Soldier, const bool bOccupied)
{
	const uint32 Id = FRTSNetMapIds::Find(Apartment);
	if (not Id)
	{
		return;
	}
	const int32 Index = bOccupied ? Apartment.CoverSockets.IndexOfByPredicate([&](const FApartmentCoverSocket& Socket)
	{
		return Soldier.GetIsHoldingCoverSocketAt((Socket.LocalTransform * Apartment.GetActorTransform()).GetLocation());
	}) : INDEX_NONE;
	if (bOccupied && (Index < 0 || Index >= MAX_uint16))
	{
		UE_LOG(LogTemp, Error, TEXT("Unresolved apartment socket on %s"), *Apartment.GetName());
		return;
	}
	const auto Body = Encode(bOccupied ? Id : 0, uint16(Index + 1));
	FRTSNetEventNotes::NoteObjectState(Soldier, uint8(ERTSNetFacet::Garrison), Body);
}

bool FRTSGarrison::Apply(AActor& Actor, const TConstArrayView<uint8> Bytes)
{
	auto* const Soldier = Cast<ASquadUnit>(&Actor);
	if (not Soldier || Bytes.Num() != 6 || not Soldier->GetWorld())
	{
		return false;
	}
	const uint32 Id = Bytes[0] | (uint32(Bytes[1]) << 8) | (uint32(Bytes[2]) << 16) | (uint32(Bytes[3]) << 24);
	const uint16 Window = Bytes[4] | (uint16(Bytes[5]) << 8);
	auto& Visual = Soldier->M_NetVisual;
	auto* const Next = Id ? RTSWindows::Resolve(*Soldier->GetWorld(), Id) : nullptr;
	if ((not Id && Window) || (Id && (not IsValid(Next) || not Next->CoverSockets.IsValidIndex(int32(Window) - 1))))
	{
		return false;
	}
	auto* const Old = RTSWindows::Resolve(*Soldier->GetWorld(), Visual.Apartment);
	if (IsValid(Old) && Old != Next)
	{
		Old->OnSoldierCoverSocketChanged(Soldier, false);
	}
	Visual.Apartment = Id;
	Visual.Window = Window;
	if (IsValid(Next))
	{
		Next->OnSoldierCoverSocketChanged(Soldier, true);
		Soldier->SetActorLocation(Position(*Soldier, Soldier->GetActorLocation()), false, nullptr, ETeleportType::TeleportPhysics);
	}
	Soldier->NetCopy_WakePose();
	return true;
}

bool FRTSGarrison::Observe(AActor& Actor, TArray<uint8>& Out)
{
	auto* const Soldier = Cast<ASquadUnit>(&Actor);
	if (not Soldier)
	{
		return false;
	}
	const auto& Visual = Soldier->M_NetVisual;
	auto* const Home = RTSWindows::Resolve(*Soldier->GetWorld(), Visual.Apartment);
	if (Visual.Window && (not IsValid(Home) || not Home->M_Garrison.M_Soldiers.Contains(Soldier)
		|| not Home->CoverSockets.IsValidIndex(Visual.Window - 1)))
	{
		return false;
	}
	Out = Encode(Home ? FRTSNetMapIds::Find(*Home) : 0, Visual.Window);
	return true;
}

FVector FRTSGarrison::Position(const ASquadUnit& Soldier, const FVector& Sample)
{
	const auto& Visual = Soldier.M_NetVisual;
	if (not Visual.Window)
	{
		return Sample;
	}
	auto* const Home = RTSWindows::Resolve(*Soldier.GetWorld(), Visual.Apartment);
	const auto* const Capsule = Soldier.GetCapsuleComponent();
	if (not IsValid(Home) || not Capsule || not Home->CoverSockets.IsValidIndex(Visual.Window - 1))
	{
		return Sample;
	}
	const FTransform Socket = Home->CoverSockets[Visual.Window - 1].LocalTransform * Home->GetActorTransform();
	return Socket.GetLocation() + FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight();
}

bool FRTSGarrison::ExitRequest(AActor* Proxy, TArray<ASquadController*>& Squads, FRTSOrderIntent& Intent)
{
	auto* const Home = Proxy ? Cast<AApartmentDestructibleActor>(Proxy->GetOwner()) : nullptr;
	if (not IsValid(Home) || Home->M_Garrison.M_Selectable.Get() != Proxy)
	{
		return false;
	}
	Home->GatherGarrisonedSquads(Squads);
	Intent = FRTSOrderIntent();
	Intent.Type = ERTSPlayerCommandType::MoveUnits;
	Intent.Flags = RTSPlayerCommandFlags::ResetQueue;
	Intent.Subtype = WindowMove;
	Intent.Revision = FRTSNetMapIds::Find(*Home);
	return Intent.Revision && not Squads.IsEmpty();
}

bool FRTSGarrison::Plan(UWorld& World, const FRTSOrderIntent& Intent, FRTSPlayerCommand& Command)
{
	auto* const Home = RTSWindows::Resolve(World, Intent.Revision);
	auto* const Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	if (not IsValid(Home) || not Nav || Command.Units.IsEmpty())
	{
		return false;
	}
	Command.CustomType = 0;
	if (Intent.Type == ERTSPlayerCommandType::MoveSquadsPlanned)
	{
		return Enter(*Home, Command);
	}
	for (int32 Index = 0; Index < Command.Units.Num(); ++Index)
	{
		auto& Unit = Command.Units[Index];
		auto* const Squad = Cast<ASquadController>(Unit.Unit.Resolve());
		if (not Squad || not Home->M_Garrison.M_Soldiers.ContainsByPredicate([Squad](const auto& Weak)
		{
			return Weak.IsValid() && Weak->GetSquadControllerChecked() == Squad;
		}))
		{
			return false;
		}
		FNavLocation Exit;
		const FVector DoorExtent(300., 300., 500.);
		if (not Nav->ProjectPointToNavigation(Home->GetGarrisonExitLocation(Index), Exit, DoorExtent))
		{
			return false;
		}
		Unit.Location = Exit.Location;
		Unit.Rotation = (Exit.Location - Home->GetActorLocation()).GetSafeNormal2D().Rotation();
	}
	Command.Location = Command.Units[0].Location;
	return true;
}

bool FRTSGarrison::Enter(AApartmentDestructibleActor& Home, FRTSPlayerCommand& Command)
{
	auto* const Finder = Home.GetWorld()->GetSubsystem<URTSCoverFinderWorldSubsystem>();
	auto* const Squad = Command.Units.Num() == 1 ? Cast<ASquadController>(Command.Units[0].Unit.Resolve()) : nullptr;
	if (not Finder || not Squad)
	{
		return false;
	}
	for (const auto& Weak : Home.M_Garrison.M_Soldiers)
	{
		if (Weak.IsValid() && FRTSPlayers::AreHostile(Command.OwningPlayer, FRTSPlayers::GetOwningPlayerOfActor(Weak.Get())))
		{
			return false;
		}
	}
	TSet<int64> Used;
	const auto& Points = Finder->GetCoverPointsView();
	for (auto* const Soldier : Squad->GetSquadUnitsForNetRoster())
	{
		if (not IsValid(Soldier) || not Soldier->IsUnitAlive())
		{
			continue;
		}
		const auto* const Point = Points.FindByPredicate([&](const FRTSCoverPoint& Candidate)
		{
			return Candidate.bSnapSoldierToSocket && not Used.Contains(Candidate.PointId)
				&& Finder->ResolveBlockingProvider(Candidate) == &Home
				&& Finder->GetIsCoverPointAvailableToUnit(Candidate, *Soldier);
		});
		if (not Point)
		{
			return false;
		}
		Used.Add(Point->PointId);
		auto& Member = Command.SoldierDestinations.AddDefaulted_GetRef();
		Member.SquadUnit = Soldier;
		Member.Position.Location = Point->Location;
		Member.Position.CoverPoint = *Point;
		Member.Position.Facing = -Point->CoverNormal;
		Member.Position.Type = Point->CoverType == ERTSCoverType::Prone ? ESquadPlannedPositionType::ProneCover
			: Point->CoverType == ERTSCoverType::Crouch ? ESquadPlannedPositionType::CrouchCover : ESquadPlannedPositionType::StandingCover;
	}
	if (Used.IsEmpty())
	{
		return false;
	}
	auto& Unit = Command.Units[0];
	Unit.FirstSoldierDestination = 0;
	Unit.NumSoldierDestinations = Used.Num();
	Unit.Location = Command.Location = Command.SoldierDestinations[0].Position.Location;
	Unit.Rotation = Command.SoldierDestinations[0].Position.Facing.Rotation();
	return true;
}
