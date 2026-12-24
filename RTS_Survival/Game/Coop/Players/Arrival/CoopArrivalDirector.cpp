#include "CoopArrivalDirector.h"

#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Players/RTSSeatAuthority.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

namespace CoopArrival
{
	constexpr int64 OrderDelay = 750;
	constexpr int64 DeployDelay = 500;
	constexpr int64 SetupLimit = 90000;
	constexpr int64 LaneDelay = 1000;
	constexpr int64 SpawnSpacing = 2500;
	constexpr double Side = 350;
	constexpr double Spacing = 900;
	constexpr int32 Columns = 2;

	bool ValidField(const FCoopStartArea& Area, const UWorld& World)
	{
		for (const auto& Member : Area.Resources)
		{
			const auto* Resource = Member.Get();
			if (not Resource && Area.bMayLackResources)
			{
				continue;
			}
			if (not Resource || Resource->GetWorld() != &World || not IsValid(Resource->GetResourceComponent())
				|| Resource->GetResourceComponent()->GetResourceType() != ERTSResourceType::Resource_Radixite)
			{
				return false;
			}
		}
		const bool bHasSame = Area.Resources[0].IsValid() && Area.Resources[0] == Area.Resources[1];
		return not bHasSame && Area.Camera.IsValid();
	}

	bool Project(UWorld& World, FTransform& Transform)
	{
		if (not Transform.IsValid())
		{
			return false;
		}
		bool bSuccess = false;
		const FVector Point = RTSFunctionLibrary::GetLocationProjected(&World, Transform.GetLocation(), true, bSuccess);
		Transform.SetLocation(Point);
		return bSuccess && Transform.IsValid();
	}

	bool Matches(AActor& Actor, const EBerlinArrivalUnit Pick)
	{
		const auto* Component = Actor.FindComponentByClass<URTSComponent>();
		if (not IsValid(Component))
		{
			return false;
		}
		switch (Pick)
		{
		case EBerlinArrivalUnit::HQ: return Component->GetSubtypeAsNomadicSubtype() == ENomadicSubtype::Nomadic_GerHq;
		case EBerlinArrivalUnit::Scavengers: return Component->GetSubtypeAsSquadSubtype() == ESquadSubtype::Squad_Ger_Scavengers;
		case EBerlinArrivalUnit::PaK38: return Component->GetSubtypeAsSquadSubtype() == ESquadSubtype::Squad_Ger_PaK38;
		case EBerlinArrivalUnit::IIIJ: return Component->GetSubtypeAsTankSubtype() == ETankSubtype::Tank_PzIII_J;
		case EBerlinArrivalUnit::IIICommander: return Component->GetSubtypeAsTankSubtype() == ETankSubtype::Tank_PzIII_J_Commander;
		case EBerlinArrivalUnit::Wespe: return Component->GetSubtypeAsTankSubtype() == ETankSubtype::Tank_Wespe;
		case EBerlinArrivalUnit::IVF1: return Component->GetSubtypeAsTankSubtype() == ETankSubtype::Tank_PzIV_F1;
		case EBerlinArrivalUnit::IVCommander: return Component->GetSubtypeAsTankSubtype() == ETankSubtype::Tank_PzIV_F1_Commander;
		case EBerlinArrivalUnit::Mortar: return Component->GetSubtypeAsTankSubtype() == ETankSubtype::Tank_Sdkfz251_Mortar;
		case EBerlinArrivalUnit::Siege: return Component->GetSubtypeAsTankSubtype() == ETankSubtype::Tank_PzIV_70;
		case EBerlinArrivalUnit::Harvester: return Component->GetSubtypeAsTankSubtype() == ETankSubtype::Tank_PzI_Harvester
			&& IsValid(Actor.FindComponentByClass<UHarvester>());
		default: return false;
		}
	}
}

TArray<EBerlinArrivalUnit> UCoopBerlinArrival::Reviewed(const bool bStrike)
{
	TArray<EBerlinArrivalUnit> Result;
	Result.Add(bStrike ? EBerlinArrivalUnit::IIIJ : EBerlinArrivalUnit::IVF1);
	Result.Add(bStrike ? EBerlinArrivalUnit::IIICommander : EBerlinArrivalUnit::IVCommander);
	if (bStrike)
	{
		Result.Add(EBerlinArrivalUnit::Wespe);
	}
	Result.Add(EBerlinArrivalUnit::Harvester);
	Result.Add(EBerlinArrivalUnit::Harvester);
	Result.Add(EBerlinArrivalUnit::Scavengers);
	Result.Add(EBerlinArrivalUnit::PaK38);
	Result.Add(bStrike ? EBerlinArrivalUnit::Mortar : EBerlinArrivalUnit::Siege);
	return Result;
}

UCoopBerlinArrival::UCoopBerlinArrival()
{
	Strike = Reviewed(true);
	Other = Reviewed(false);
}

FString UCoopBerlinArrival::SiegePath()
{
	return TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/JagdPanzerIV70/Ger_Vehicle_JagdPanzerIV70_Siege.Ger_Vehicle_JagdPanzerIV70_Siege_C");
}

bool UCoopBerlinArrival::Ready() const
{
	for (uint8 Index = 0; Index <= uint8(EBerlinArrivalUnit::Siege); ++Index)
	{
		if (not Classes.FindRef(EBerlinArrivalUnit(Index)).Get())
		{
			return false;
		}
	}
	return Strike == Reviewed(true) && Other == Reviewed(false)
		&& Classes.FindRef(EBerlinArrivalUnit::Siege).ToSoftObjectPath().ToString() == SiegePath();
}

const TArray<EBerlinArrivalUnit>& UCoopBerlinArrival::PicksFor(const ERTSFaction Faction) const
{
	return Faction == ERTSFaction::GerStrikeDivision ? Strike : Other;
}

bool FCoopOpening::ClaimGrant()
{
	if (bGranted || Phase == ECoopHQPhase::Destroyed)
	{
		return false;
	}
	bGranted = true;
	return true;
}

bool FCoopOpening::Settled() const
{
	return (bGranted || Phase == ECoopHQPhase::Destroyed)
		&& not Slots.ContainsByPredicate([](const FCoopOpeningSlot& Slot)
		{
			return not Slot.bOrdered;
		});
}

bool FCoopArrivalDirector::Start(UWorld& World, const UCoopBerlinArrival& Data,
	const TConstArrayView<FCoopStartArea> Areas, const int64 Now)
{
	if (M_Seats[0].Owner || World.GetNetMode() == NM_Client || not Data.Ready() || Areas.Num() != 2
		|| not IsValid(ARTSSeatAuthority::Find(&World)) || not FRTSOwnerSession::Find(&World))
	{
		return false;
	}
	for (const auto& Member : Areas[0].Resources)
	{
		if (Member.IsValid() && (Member == Areas[1].Resources[0] || Member == Areas[1].Resources[1]))
		{
			return false;
		}
	}
	M_Start = Now;
	M_World = &World;
	M_Data = &Data;
	for (int32 Index = 0; Index < Areas.Num(); ++Index)
	{
		auto& Job = M_Seats[Index];
		Job.Owner = uint8(Index + 1);
		Job.Area = Areas[Index];
		if (not Prepare(Job, FRTSPlayerStates::FactionFor(&World, Job.Owner)))
		{
			Failure = FString::Printf(TEXT("Invalid arrival area %d"), Job.Owner);
			return false;
		}
	}
	return Step(Now);
}

bool FCoopArrivalDirector::Prepare(FCoopOpening& Job, const ERTSFaction Faction) const
{
	using namespace CoopArrival;
	const bool bStrike = Faction == ERTSFaction::GerStrikeDivision;
	if (not ValidField(Job.Area, *M_World.Get()) || (not bStrike && Faction != ERTSFaction::GerItalianFaction
		&& Faction != ERTSFaction::GerBreakthroughDoctrine))
	{
		return false;
	}
	return MakeSlots(*M_World.Get(), *M_Data.Get(), Job.Area, Faction, M_Start, Job.Slots);
}

bool FCoopArrivalDirector::MakeSlots(UWorld& World, const UCoopBerlinArrival& Data, const FCoopStartArea& Area,
	const ERTSFaction Faction, const int64 Start, TArray<FCoopOpeningSlot>& OutSlots)
{
	using namespace CoopArrival;
	auto& Base = OutSlots.AddDefaulted_GetRef();
	Base.Spawn = Area.Headquarters;
	Base.Alternate = Area.Alternate;
	Base.Due = Start;
	const auto CanStand = [&World, &Area](FTransform& Place)
	{
		const FTransform Wanted = Place;
		if (Project(World, Place))
		{
			return true;
		}
		Place = Wanted;
		return Area.bAcceptsAnyGround;
	};
	if (not CanStand(Base.Spawn) || not CanStand(Base.Alternate))
	{
		return false;
	}
	int32 Lane = 0;
	int32 Ordinal = 0;
	const auto& Picks = Data.PicksFor(Faction);
	for (const auto Pick : Picks)
	{
		if ((Pick == EBerlinArrivalUnit::Harvester && Lane == 0) || Pick == EBerlinArrivalUnit::PaK38)
		{
			++Lane;
			Ordinal = 0;
		}
		auto& Slot = OutSlots.AddDefaulted_GetRef();
		Slot.Unit = Pick;
		Slot.FieldSlot = Pick == EBerlinArrivalUnit::Harvester ? Ordinal : INDEX_NONE;
		Slot.Due = Start + LaneDelay * (Lane + 1) + SpawnSpacing * Ordinal;
		Slot.Spawn = Area.Entry[Lane];
		Slot.Alternate = Slot.Spawn;
		const FVector Offset = Slot.Spawn.GetRotation().GetRightVector() * (Ordinal % Columns ? -Side : Side);
		Slot.Spawn.AddToTranslation(Offset);
		Slot.Alternate.AddToTranslation(-Offset);
		Slot.Goal = Area.Line[Lane];
		Slot.Goal.AddToTranslation(Slot.Goal.GetRotation().RotateVector(
			FVector(-Spacing * (Ordinal / Columns), Spacing * (Ordinal % Columns - 0.5), 0)));
		++Ordinal;
		if (not CanStand(Slot.Spawn) || not CanStand(Slot.Alternate) || not CanStand(Slot.Goal))
		{
			return false;
		}
	}
	return true;
}

bool FCoopArrivalDirector::Spawn(FCoopOpening& Job, FCoopOpeningSlot& Slot, const int64 Now) const
{
	UWorld* World = M_World.Get();
	UClass* Type = M_Data->Classes.FindRef(Slot.Unit).Get();
	if (not IsValid(Type))
	{
		return false;
	}
	Slot.bIssued = true;
	Slot.Due = Now;
	constexpr auto Collision = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	AActor* Actor = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, Type, Slot.Spawn, Job.Owner, Collision);
	if (not IsValid(Actor))
	{
		Actor = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, Type, Slot.Alternate, Job.Owner, Collision);
	}
	if (not IsValid(Actor))
	{
		// Tank hulls touch the ground they start on, so like the wave spawner the last attempt accepts contact.
		Actor = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, Type, Slot.Spawn, Job.Owner,
			ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	}
	if (not IsValid(Actor) || Actor->GetClass() != Type || FRTSPlayers::GetOwningPlayerOfActor(Actor) != Job.Owner
		|| not CoopArrival::Matches(*Actor, Slot.Unit))
	{
		return false;
	}
	Slot.Actor = Actor;
	if (Slot.Unit != EBerlinArrivalUnit::HQ)
	{
		return true;
	}
	auto* Base = Cast<ANomadicVehicle>(Actor);
	auto* Session = FRTSOwnerSession::Find(World);
	auto* Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(World, Job.Owner);
	if (not Base || not Session || not IsValid(Wallet) || FRTSControllerBinding::Headquarters(World, Job.Owner) != Base)
	{
		return false;
	}
	Job.Base = Base;
	Slot.bOrdered = true;
	Wallet->SetupPlayerHQDropOffReference(Base);
	if (Job.Owner == FRTSMatchSlots::Host && Session->Local.Endpoint.IsValid())
	{
		Session->Local.Endpoint->RegisterPlayerHQ(Base);
	}
	Change(Job, ECoopHQPhase::Registered);
	return true;
}

bool FCoopArrivalDirector::Grant(FCoopOpening& Job) const
{
	auto* Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(M_World.Get(), Job.Owner);
	auto* Drop = Job.Base->GetResourceDropOff();
	if (not IsValid(Wallet) || not IsValid(Drop) || not Wallet->GetIsHQDropOffReadyForResources())
	{
		return true;
	}
	const TArray<TPair<ERTSResourceType, int32>> Grants =
	{
		{ERTSResourceType::Resource_Radixite, Resources.Radixite},
		{ERTSResourceType::Resource_Metal, Resources.Metal},
		{ERTSResourceType::Resource_VehicleParts, Resources.Parts}
	};
	const auto Capacity = Drop->GetResourceDropOffCapacity();
	for (const auto& GrantRow : Grants)
	{
		const auto* Storage = Capacity.Find(GrantRow.Key);
		if (not Storage || Wallet->GetResourceAmount(GrantRow.Key) != 0)
		{
			return false;
		}
	}
	// The S5 batch grows both HQ and wallet storage by the full grant before the first publication.
	if (not Job.ClaimGrant())
	{
		return false;
	}
	Wallet->AddCustomResourceBonuses(Grants);
	Wallet->OnPlayerProfileLoaded_SetupHQResourceBonuses();
	for (const auto& GrantRow : Grants)
	{
		if (not IsValid(Wallet) || Wallet->GetResourceAmount(GrantRow.Key) != GrantRow.Value
			|| Wallet->GetResourceStorage(GrantRow.Key) < GrantRow.Value)
		{
			return false;
		}
	}
	return true;
}

void FCoopArrivalDirector::Change(FCoopOpening& Job, const ECoopHQPhase Phase) const
{
	if (Job.Phase != Phase)
	{
		Job.Phase = Phase;
		if (HQChanged)
		{
			HQChanged(Job.Owner, Phase);
		}
	}
}

bool FCoopArrivalDirector::Deploy(FCoopOpening& Job, const int64 Now) const
{
	auto* Base = Job.Base.Get();
	if (not RTSFunctionLibrary::RTSIsValid(Base))
	{
		Change(Job, ECoopHQPhase::Destroyed);
		return true;
	}
	if (Base->GetNomadicStatus() == ENomadStatus::Building)
	{
		if (not Job.bGranted && not Grant(Job))
		{
			return false;
		}
		if (Job.bGranted)
		{
			Change(Job, ECoopHQPhase::Ready);
		}
		return true;
	}
	if (Job.bGranted)
	{
		Change(Job, ECoopHQPhase::Mobile);
		return true;
	}
	if (Job.Phase != ECoopHQPhase::Registered || Now < M_Start + CoopArrival::DeployDelay)
	{
		return true;
	}
	#if RTS_WITH_MAP_TESTS
	if (Job.Owner == 1 && bDelayFirstBase)
	{
		return true;
	}
#endif
	Change(Job, ECoopHQPhase::Deploying);
	return IsValid(Base) && (not Base->GetIsInTruckMode()
		|| Base->CreateBuildingAtLocation(Base->GetActorLocation(), Base->GetActorRotation(), true)
			== ECommandQueueError::NoError);
}

bool FCoopArrivalDirector::Order(FCoopOpening& Job, FCoopOpeningSlot& Slot, const int64 Now) const
{
	auto* Actor = Slot.Actor.Get();
	if (not IsValid(Actor))
	{
		Slot.bOrdered = true;
		return true;
	}
	const auto* Squad = Cast<ASquadController>(Actor);
	if (Now < Slot.Due + CoopArrival::OrderDelay || (Squad && not Squad->GetIsSquadFullyLoaded()))
	{
		return true;
	}
	auto* Commands = Cast<ICommands>(Actor);
	if (not Commands || FRTSPlayers::GetOwningPlayerOfActor(Actor) != Job.Owner)
	{
		return false;
	}
	if (Slot.FieldSlot != INDEX_NONE && Job.Phase != ECoopHQPhase::Destroyed)
	{
		if (not (M_Seats[0].bGranted || M_Seats[0].Phase == ECoopHQPhase::Destroyed)
			|| not (M_Seats[1].bGranted || M_Seats[1].Phase == ECoopHQPhase::Destroyed))
		{
			return true;
		}
		auto* Target = Job.Area.Resources[Slot.FieldSlot].Get();
		if (not Target && Job.Area.bMayLackResources)
		{
			Slot.bOrdered = true;
			return true;
		}
		Slot.bOrdered = Target && Commands->HarvestResource(Target, true) == ECommandQueueError::NoError;
		return Slot.bOrdered;
	}
	Slot.bOrdered = Commands->MoveToLocation(Slot.Goal.GetLocation(), true, Slot.Goal.Rotator())
		== ECommandQueueError::NoError;
	return Slot.bOrdered;
}

bool FCoopArrivalDirector::AdvanceColumns(FCoopOpening& Job, const int64 Now)
{
	Job.bFinishedColumns = true;
	for (auto& Slot : Job.Slots)
	{
		if (Slot.bOrdered)
		{
			continue;
		}
		Job.bFinishedColumns = false;
		if (Now < Slot.Due)
		{
			continue;
		}
		if (not Slot.bIssued && not Spawn(Job, Slot, Now))
		{
			Failure = FString::Printf(TEXT("Arrival spawn %d/%d"), Job.Owner, uint8(Slot.Unit));
			return false;
		}
		if (not Slot.bOrdered && not Order(Job, Slot, Now))
		{
			Failure = FString::Printf(TEXT("Arrival order %d/%d"), Job.Owner, uint8(Slot.Unit));
			return false;
		}
	}
	return true;
}

bool FCoopArrivalDirector::Step(const int64 Now)
{
	if (bM_Busy || not M_World.Get() || not M_Data.Get() || not Failure.IsEmpty())
	{
		return false;
	}
	TGuardValue<bool> Guard(bM_Busy, true);
	for (auto& Job : M_Seats)
	{
		if (not Job.bFinishedColumns && not AdvanceColumns(Job, Now))
		{
			return false;
		}
		if ((Job.Phase != ECoopHQPhase::Destroyed && not Deploy(Job, Now))
			|| (Now - M_Start > CoopArrival::SetupLimit && not Job.Settled()))
		{
			Failure = FString::Printf(TEXT("Arrival deployment %d"), Job.Owner);
			return false;
		}
	}
	return true;
}

const FCoopOpening* FCoopArrivalDirector::Seat(const uint8 Owner) const
{
	return Owner == 1 || Owner == 2 ? &M_Seats[Owner - 1] : nullptr;
}

FVector FCoopArrivalDirector::HQ(const uint8 Owner) const
{
	const auto* Job = Seat(Owner);
	return Job && Job->Base.Get() ? Job->Base->GetActorLocation() : FVector::ZeroVector;
}

uint8 FCoopArrivalDirector::AliveMask() const
{
	return uint8(M_Seats[0].Phase != ECoopHQPhase::Destroyed)
		| (uint8(M_Seats[1].Phase != ECoopHQPhase::Destroyed) << 1);
}

uint8 FCoopArrivalDirector::DeployedMask() const
{
	return uint8(M_Seats[0].Phase == ECoopHQPhase::Ready)
		| (uint8(M_Seats[1].Phase == ECoopHQPhase::Ready) << 1);
}

bool FCoopArrivalDirector::OpeningReady() const
{
	return M_Seats[0].Settled() && M_Seats[1].Settled();
}
