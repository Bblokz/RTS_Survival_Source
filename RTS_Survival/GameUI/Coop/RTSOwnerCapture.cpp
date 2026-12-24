#include "RTSOwnerView.h"
#include "RTSOwnerModes.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Players/RTSSeatAuthority.h"
#include "RTS_Survival/Game/Net/Players/RTSControllerBinding.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPoint.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"

namespace RTSOwnerCapture
{
	constexpr int32 Second = 1000;
	constexpr int32 TimerTolerance = 90;

	uint32 Millis(const float Seconds)
	{
		return uint32(FMath::Max(0, FMath::RoundToInt(Seconds * Second)));
	}

	uint32 Option(const FTrainingOption& Item)
	{
		return (uint32(Item.UnitType) << 8) | Item.SubtypeValue;
	}

	FOwnerValue Location(const AActor& Actor)
	{
		const auto Position = Actor.GetActorLocation();
		return { FMath::RoundToInt32(Position.X), FMath::RoundToInt32(Position.Y), FMath::RoundToInt32(Position.Z) };
	}
}

void FRTSOwnerView::SetTimer(const FOwnerKey& Key, const uint32 Duration, const uint32 Left, const bool bHeld)
{
	if (not Duration)
	{
		return;
	}
	auto& Timer = Frame.Values.FindOrAdd(Key).Timer;
	const uint32 Elapsed = Duration - FMath::Min(Left, Duration);
	const auto* Old = M_Timers.Find(Key);
	if (Old && Old->Duration == Duration && Old->bHeld == bHeld
		&& FMath::Abs(int64(Old->Display(Frame.Stamp)) - Elapsed) <= RTSOwnerCapture::TimerTolerance)
	{
		Timer = *Old;
		return;
	}
	Timer = {Frame.Stamp, Duration, Elapsed, RTSOwnerWire::Unity, bHeld, Old ? Old->Revision + 1 : 1};
	Timer.End = Timer.Deadline();
}

bool FRTSOwnerView::Capture(FRTSMatchStart& Start, const bool bFull)
{
	auto* World = Start.World.Get();
	const auto* Seat = ARTSSeatAuthority::Find(World);
	if (not Start.bHost || not Start.Orders || not IsValid(Seat) || not IsValid(Seat->Resources)
		|| not IsValid(Seat->Tech) || not IsValid(Seat->Cards) || not IsValid(Seat->Abilities)
		|| not Seat->Cards->Choices.Legal())
	{
		return false;
	}
	for (auto It = M_Queues.CreateIterator(); It; ++It)
	{
		if (not It.Key().Get())
		{
			It.RemoveCurrent();
		}
	}
	Frame.Stamp = Simulation(Start);
	auto& Rows = Frame.Values;
	Swap(Rows, M_Scratch);
	Rows.Reset();
	const auto& Choices = Seat->Cards->Choices;
	Rows.Add({EOwnerField::Commander}, FOwnerValue{int32(Choices.Commander), int32(Choices.Faction)});
	Rows.Add({EOwnerField::Card, 0, uint32(Choices.Armour)}, FOwnerValue{1});
	Rows.Add({EOwnerField::Card, 0, uint32(Choices.Support)}, FOwnerValue{1});
	Rows.Add({EOwnerField::Variant, 0, uint32(Choices.Armour)}, FOwnerValue{int32(Choices.Variant(
		FTrainingOption(EAllUnitType::UNType_Tank, uint8(ETankSubtype::Tank_Pz38t))))});
	for (const auto& Pair : Seat->Resources->M_PlayerResources)
	{
		Rows.Add({EOwnerField::Resource, 0, uint32(Pair.Key)}, FOwnerValue{Pair.Value.Amount, Pair.Value.Storage});
	}
	Rows.Add({EOwnerField::Energy}, FOwnerValue{Seat->Resources->M_EnergySupply, Seat->Resources->M_EnergyDemand});
	const auto* State = World->GetGameState<ACPPGameState>();
	if (State)
	{
		Rows.Add({EOwnerField::Modifier}, FOwnerValue{int32(FMath::AsUInt(
			State->GetPlayerFieldDefenseCostMlt(FRTSMatchSlots::Guest)))});
	}
	CaptureTech(*Seat->Tech);
	CaptureGlobals(*Seat->Abilities);
	MergeCapture(0);
	auto& Resolver = Start.Orders->Resolver;
	TSet<uint64> AddressesToCapture;
	// Independent readback views used by resume proofs must not consume publisher invalidations.
	if (Start.Owner && &Start.Owner->View == this)
	{
		Swap(AddressesToCapture, Resolver.DirtyGuest);
	}
	if (bFull)
	{
		// Snapshot proof and takeover sample every binding at this exact simulation stamp.
		AddressesToCapture.Append(M_AuditRing);
		for (const auto& Pair : Resolver.Bindings)
		{
			if (Pair.Value.Owner == FRTSMatchSlots::Guest)
			{
				AddressesToCapture.Add(Pair.Key);
			}
		}
	}
	for (const auto& Actor : M_QueueOwners)
	{
		if (const auto* Address = Resolver.Reverse.Find(Actor))
		{
			AddressesToCapture.Add(*Address);
		}
	}
	M_QueueOwners.Reset();
	for (const uint64 Address : AddressesToCapture)
	{
		CaptureAddress(Resolver, Address);
	}
	return Rows.Num() <= RTSOwnerWire::MaxRows;
}

void FRTSOwnerView::CaptureTech(const UPlayerTechManager& Tech)
{
	using namespace RTSOwnerCapture;
	for (const auto Key : Tech.M_ResearchedTechs)
	{
		Frame.Values.Add({EOwnerField::Research, 0, uint32(Key)}, FOwnerValue{1});
	}
	for (const auto Key : Tech.M_TechnologiesWaitingForEffectLoad)
	{
		Frame.Values.Add({EOwnerField::Pending, 0, uint32(Key)}, FOwnerValue{1});
	}
	for (const auto& Pair : Tech.M_ResearchesInProgress)
	{
		const auto& Research = Pair.Value;
		const auto& Timers = Tech.GetWorld()->GetTimerManager();
		const float Fraction = FMath::Max(0.f, Timers.GetTimerElapsed(Research.M_ResearchTimerHandle));
		SetTimer({EOwnerField::Pending, 0, uint32(Pair.Key)}, Millis(Research.M_ResearchTime),
			Millis(Research.M_ResearchTime - Research.M_ElapsedResearchTime - Fraction),
			Timers.IsTimerPaused(Research.M_ResearchTimerHandle));
	}
}

void FRTSOwnerView::CaptureGlobals(const UGlobalAbilitiesManager& Manager)
{
	using namespace RTSOwnerCapture;
	const float Fraction = FMath::Max(0.f, Manager.GetWorld()->GetTimerManager().GetTimerElapsed(Manager.M_CooldownTimerHandle));
	const auto Abilities = Manager.GetLoadedAbilities();
	for (const auto& Ability : Abilities)
	{
		if (not IsValid(Ability))
		{
			continue;
		}
		const FOwnerKey Key{EOwnerField::Global, 0, uint32(Ability->GetAbilityType())};
		const auto& Cost = Ability->GetAbilityCosts();
		auto& Value = Frame.Values.FindOrAdd(Key);
		Value.Amount = Ability->GetRemainingCharges();
		Value.Capacity = Cost.CoolDownTime;
		Value.Reserved = int32(Ability->M_AbilityState);
		Value.Income = Manager.QueryRequirementForAbility(Ability);
		Value.Drain = Manager.QueryCostsForAbility(Ability);
		if (Cost.CoolDownRemaining > 0)
		{
			SetTimer(Key, Millis(Cost.CoolDownTime), Millis(Cost.CoolDownRemaining - Fraction), false);
		}
		for (const auto& Pair : Cost.Costs.ResourceCosts)
		{
			Frame.Values.Add({EOwnerField::Price, 0, Key.Id, uint32(Pair.Key)}, FOwnerValue{Pair.Value});
		}
	}
}

void FRTSOwnerView::CaptureUnit(AActor& Actor, const uint64 Address, const FRTSOrderResolver& Resolver)
{
	using namespace RTSOwnerCapture;
	if (auto* Commands = Cast<ICommands>(&Actor))
	{
		if (auto* Data = Commands->GetIsValidCommandData())
		{
			CaptureCommands(*Data, Address, Resolver);
			FRTSOwnerModes::Capture(Actor, Frame.Values.FindOrAdd({EOwnerField::Choice, Address}));
		}
	}
	const auto Trainers = Resolver.Trainers(Actor);
	for (int32 Index = 0; Index < Trainers.Num(); ++Index)
	{
		if (IsValid(Trainers[Index]))
		{
			CaptureTrainer(*Trainers[Index], Address, Index, Resolver);
		}
	}
	const auto& Weapons = Resolver.Bindings.FindChecked(Address).Mounts;
	for (int32 Index = 0; Index < Weapons.Num(); ++Index)
	{
		auto* Weapon = Weapons[Index].Get();
		if (not IsValid(Weapon))
		{
			continue;
		}
		const FOwnerKey Ammo{EOwnerField::Ammo, Address, uint32(Index)};
		if (auto* Session = FRTSOwnerSession::Find(Actor.GetWorld()))
		{
			Session->WatchAmmo(*Weapon, Ammo);
		}
		CaptureMagazine(Actor, *Weapon, Ammo);
	}
	if (const auto* Radius = Actor.FindComponentByClass<UBuildRadiusComp>(); Radius && Radius->GetIsEnabled())
	{
		auto Position = Location(Actor);
		Position.Income = int32(FMath::AsUInt(Radius->GetRadius()));
		Frame.Values.Add({EOwnerField::Zone, Address}, Position);
	}
	if (const auto* Storage = Actor.FindComponentByClass<UResourceDropOff>())
	{
		const auto Slots = Storage->GetResourceDropOffCapacity();
		for (const auto& Pair : Slots)
		{
			Frame.Values.Add({EOwnerField::Storage, Address, uint32(Pair.Key)},
				FOwnerValue{Pair.Value.CurrentAmount, Pair.Value.MaxCapacity});
		}
	}
	const auto* Building = Cast<ANomadicVehicle>(&Actor);
	if (not IsValid(Building))
	{
		return;
	}
	CaptureSockets(*Building, Address);
	if (FRTSControllerBinding::Headquarters(&Actor, FRTSMatchSlots::Guest) == &Actor)
	{
		Frame.Values.Add({EOwnerField::Headquarters, Address}, Location(Actor));
	}
}

void FRTSOwnerView::CaptureCommands(const UCommandData& Data, const uint64 Address, const FRTSOrderResolver& Resolver)
{
	using namespace RTSOwnerCapture;
	const auto& Abilities = Data.GetAbilities();
	for (int32 Index = 0; Index < Abilities.Num(); ++Index)
	{
		const auto& Entry = Abilities[Index];
		const FOwnerKey Key{EOwnerField::Command, Address, uint32(Index)};
		Frame.Values.Add(Key, FOwnerValue{int32(Entry.AbilityId), Entry.CustomType, Entry.CooldownDuration});
		if (Entry.CooldownRemaining > 0)
		{
			SetTimer(Key, Millis(Entry.CooldownDuration), Millis(Entry.CooldownRemaining), false);
		}
		for (const auto& Pair : Entry.Costs.ResourceCosts)
		{
			Frame.Values.Add({EOwnerField::Price, Address, Key.Id, uint32(Pair.Key)}, FOwnerValue{Pair.Value});
		}
	}
	const int32 First = FMath::Max(0, Data.CurrentIndex);
	Frame.Values.Add({EOwnerField::Choice, Address}, FOwnerValue{Abilities.Num(), Data.CurrentIndex >= 0});
	const int32 Count = FMath::Min(Data.NumCommands, int32(UE_ARRAY_COUNT(Data.M_TCommands)));
	for (int32 Index = First; Index < Count; ++Index)
	{
		const auto& Order = Data.M_TCommands[Index];
		const uint64 Serial = Order.OwnerSerial;
		const int32 Position = Index - First;
		Frame.Values.Add({EOwnerField::Order, Address, uint32(Serial), uint32(Serial >> 32)},
			FOwnerValue{int32(Order.CommandType), Order.CustomType, Position, Order.bIsAttackMove, 0,
				Resolver.Reverse.FindRef(Order.TargetActor)});
		const auto& Point = Order.TargetLocation;
		const auto& Rotation = Order.TargetRotator;
		const uint64 Tilt = uint64(FRotator::CompressAxisToShort(Rotation.Pitch))
			| (uint64(FRotator::CompressAxisToShort(Rotation.Roll)) << 16);
		Frame.Values.Add({EOwnerField::OrderPose, Address, uint32(Serial), uint32(Serial >> 32)},
			FOwnerValue{FMath::RoundToInt32(Point.X), FMath::RoundToInt32(Point.Y), FMath::RoundToInt32(Point.Z),
				FRotator::CompressAxisToShort(Rotation.Yaw), Order.OrderKind, Tilt});
	}
}

struct FRTSTrainingSnapshot
{
	TArray<FTrainingQueueItem> Jobs;
};

bool FRTSOwnerView::FitsQueue(const int32 Count, const int32 AllJobs, const int32 OtherRows)
{
	constexpr int32 RowsPerJob = 12;
	constexpr int32 Reserve = 512;
	return Count >= 0 && Count < int32(DeveloperSettings::GamePlay::Training::MaxTrainingQueueSize)
		&& AllJobs >= Count && AllJobs < (RTSOwnerWire::MaxRows - Reserve - OtherRows) / RowsPerJob;
}

bool FRTSOwnerView::CanAppend(UTrainerComponent& Trainer)
{
	auto Count = [](const UTrainerComponent& Producer)
	{
		int32 Total = 0;
		for (const auto& Pair : Producer.M_TQueueCounts)
		{
			Total += Pair.Value;
		}
		return Total;
	};
	const int32 Current = Count(Trainer);
	if (FRTSPlayers::GetOwningPlayerOfActor(Trainer.GetOwner()) != FRTSMatchSlots::Guest)
	{
		return FitsQueue(Current, Current, 0);
	}
	const auto* const Start = FRTSMatchStart::Find(Trainer.GetWorld());
	if (not Start || not Start->Orders || not Start->Owner)
	{
		return false;
	}
	int32 Total = Current;
	const auto& Resolver = Start->Orders->Resolver;
	for (const auto& Pair : Resolver.Bindings)
	{
		auto* const Actor = Pair.Value.Actor.Get();
		if (not Actor || Pair.Value.Owner != FRTSMatchSlots::Guest)
		{
			continue;
		}
		const auto Producers = Resolver.Trainers(*Actor);
		for (const auto* Producer : Producers)
		{
			Total += Producer && Producer != &Trainer ? Count(*Producer) : 0;
		}
	}
	int32 Other = 0;
	for (const auto& Pair : Start->Owner->View.Frame.Values)
	{
		Other += int32(Pair.Key.Field != EOwnerField::Job && Pair.Key.Field != EOwnerField::Paid);
	}
	return FitsQueue(Current, Total, Other);
}

void FRTSOwnerView::InvalidateQueue(UTrainerComponent& Trainer)
{
	if (auto* const Session = FRTSOwnerSession::Find(Trainer.GetWorld()))
	{
		Session->View.M_QueueOwners.Add(Trainer.GetOwner());
		Session->View.M_Queues.Remove(&Trainer);
		Session->View.bQueueChanged = true;
	}
}

void FRTSOwnerView::CaptureTrainer(UTrainerComponent& Trainer, const uint64 Address,
	const uint32 Component, const FRTSOrderResolver& Resolver)
{
	using namespace RTSOwnerCapture;
	auto& Rows = Frame.Values;
	CaptureRequirements(Trainer, Address, Component);
	Rows.Add({EOwnerField::Producer, Address, Component}, FOwnerValue{Trainer.GetIsAbleToTrain(),
		Trainer.GetIsPaused(), int32(Trainer.GetActiveItemShortfall()), int32(Trainer.M_LastOwnerJob)});
	if (const auto* Rally = Trainer.M_RallyPointActor.Get())
	{
		auto Value = Location(*Rally);
		Value.Income = int32(Rally->GetRallyAction());
		Value.Target = Resolver.Reverse.FindRef(Rally->GetRallyTarget());
		Rows.Add({EOwnerField::Rally, Address, Component}, Value);
	}
	if (Trainer.M_TTrainingQueue.IsEmpty())
	{
		return;
	}
	const float Left = Trainer.GetActiveItemClockSecondsLeft();
	const bool bRunning = Trainer.GetIsActiveItemCountingDown();
	auto& Cached = M_Queues.FindOrAdd(&Trainer);
	if (not Cached || (Cached->Jobs.IsEmpty() != Trainer.M_TTrainingQueue.IsEmpty()))
	{
		Cached = MakeShared<FRTSTrainingSnapshot>();
		FTrainingQueueItem Item;
		while (Trainer.M_TTrainingQueue.Dequeue(Item))
		{
			Cached->Jobs.Add(MoveTemp(Item));
		}
		for (const auto& Copy : Cached->Jobs)
		{
			Trainer.M_TTrainingQueue.Enqueue(Copy);
		}
	}
	auto& Jobs = Cached->Jobs;
	if (Jobs.Num())
	{
		Jobs[0] = *Trainer.M_TTrainingQueue.Peek();
	}
	for (int32 Index = 0; Index < Jobs.Num(); ++Index)
	{
		const auto& Job = Jobs[Index];
		const FOwnerKey Key{EOwnerField::Job, Address, Job.OwnerJob, Component};
		Rows.Add(Key, FOwnerValue{int32(Option(Job.ItemID)), Index, Job.WidgetIndex,
			Trainer.GetIsOptionOnHold(Job.ItemID), Job.FieldDefenseId});
		SetTimer(Key, Millis(Job.TotalTrainingTime), Millis(Index ? float(Job.RemainingTrainingTime) : Left),
			Index != 0 || not bRunning);
		for (const auto& Cost : Job.TotalResourceCosts)
		{
			const uint32 Sub = (Component << 8) | uint8(Cost.Key);
			Rows.Add({EOwnerField::Paid, Address, Job.OwnerJob, Sub},
				FOwnerValue{Cost.Value - Job.RemainingResourceCosts.FindRef(Cost.Key), Cost.Value});
		}
	}
}

void FRTSOwnerView::CaptureSockets(const ANomadicVehicle& Building, const uint64 Address)
{
	const auto* Mesh = Building.GetBuildingStaticMesh();
	if (not IsValid(Mesh))
	{
		return;
	}
	const auto& Slots = Building.GetBuildingExpansions();
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		const auto& Slot = Slots[Index];
		const FName SocketName = Slot.BxpConstructionRules.SocketName;
		const int32 Socket = SocketName.IsNone() ? INDEX_NONE : Mesh->Sockets.IndexOfByPredicate(
			[SocketName](const UStaticMeshSocket* Entry)
			{
				return IsValid(Entry) && Entry->SocketName == SocketName;
			});
		Frame.Values.Add({EOwnerField::Socket, Address, uint32(Index)},
			FOwnerValue{Socket, int32(Slot.ExpansionType), int32(Slot.ExpansionStatus)});
	}
}

// Reconcile fields without a gameplay delegate in bounded slices, including passive
// reloads, attachments and zones. Never walk the resolver to find guest units here.
void FRTSOwnerView::AuditUnits(FRTSMatchStart& Start)
{
	constexpr int32 Batch = 2;
	constexpr uint64 AuditPeriodMs = 250;
	const uint64 Now = Simulation(Start);
	if (M_AuditRing.IsEmpty() || Now < M_NextAuditMs)
	{
		return;
	}
	Frame.Stamp = Now;
	if (M_AuditIndex >= M_AuditRing.Num())
	{
		M_AuditIndex = 0;
	}
	const int32 Slices = FMath::DivideAndRoundUp(M_AuditRing.Num(), Batch);
	M_NextAuditMs = Now + AuditPeriodMs / uint64(Slices);
	for (int32 Index = 0; Index < Batch && M_AuditRing.IsValidIndex(M_AuditIndex); ++Index)
	{
		CaptureAddress(Start.Orders->Resolver, M_AuditRing[M_AuditIndex++]);
	}
}

void FRTSOwnerView::CaptureAddress(const FRTSOrderResolver& Resolver, const uint64 Address)
{
	const auto* Binding = Resolver.Bindings.Find(Address);
	auto* Actor = Binding ? Binding->Actor.Get() : nullptr;
	Swap(Frame.Values, M_Scratch);
	Frame.Values.Reset();
	if (Actor && Binding->Owner == FRTSMatchSlots::Guest && FRTSOrderResolver::Owner(*Actor) == Binding->Owner)
	{
		if (not M_CapturedKeys.Contains(Address))
		{
			M_AuditRing.Add(Address);
		}
		CaptureUnit(*Actor, Address, Resolver);
		MergeCapture(Address);
		return;
	}
	MergeCapture(Address);
	M_CapturedKeys.Remove(Address);
	M_AuditRing.RemoveSwap(Address);
}

void FRTSOwnerView::MergeCapture(const uint64 Address)
{
	Swap(Frame.Values, M_Scratch);
	auto& Keys = M_CapturedKeys.FindOrAdd(Address);
	for (const auto& Key : Keys)
	{
		if (not M_Scratch.Contains(Key))
		{
			CaptureChanges.Add(Key);
			Frame.Values.Remove(Key);
			M_ReloadHandles.Remove(Key);
		}
		M_Timers.Remove(Key);
	}
	Keys.Reset();
	for (const auto& Pair : M_Scratch)
	{
		Keys.Add(Pair.Key);
		const auto* Previous = Frame.Values.Find(Pair.Key);
		if (not Previous || *Previous != Pair.Value)
		{
			CaptureChanges.Add(Pair.Key);
			Frame.Values.Add(Pair.Key, Pair.Value);
		}
		if (Pair.Value.Timer.Duration)
		{
			M_Timers.Add(Pair.Key, Pair.Value.Timer);
		}
	}
}

void FRTSOwnerView::CaptureMagazine(const AActor& Actor, const UWeaponState& Weapon, const FOwnerKey& Key)
{
	using namespace RTSOwnerCapture;
	auto& Row = Frame.Values.Add(Key, FOwnerValue{Weapon.GetCurrentMagCapacity(), Weapon.GetRawWeaponData().MagCapacity,
		int32(Weapon.GetRawWeaponData().ShellType)});
	const auto* const World = Actor.GetWorld();
	if (Weapon.GetIsReloading() && World)
	{
		const auto& Timers = World->GetTimerManager();
		const auto Handle = Weapon.M_WeaponTimerHandle;
		const float Left = Timers.GetTimerRemaining(Handle);
		if (Left > 0.f)
		{
			CaptureReload(Key, Handle, Millis(Timers.GetTimerRate(Handle)), Millis(Left), Timers.IsTimerPaused(Handle));
		}
	}
	if (not Row.Timer.Duration)
	{
		M_ReloadHandles.Remove(Key);
	}
	const auto* const Previous = M_Timers.Find(Key);
	if (Previous ? *Previous != Row.Timer : Row.Timer.Duration != 0)
	{
		FRTSNetCues::Proof(&Actor, TEXT("Reload"), FString::Printf(TEXT("%u/%u"), Key.Id, Row.Timer.Duration));
	}
}

void FRTSOwnerView::CaptureReload(const FOwnerKey& Key, const FTimerHandle Handle, const uint32 Duration,
                                  const uint32 Left, const bool bHeld)
{
	const auto* const Old = M_Timers.Find(Key);
	const auto* const OldHandle = M_ReloadHandles.Find(Key);
	if (Old && OldHandle && *OldHandle == Handle && Old->Duration == Duration && Old->bHeld == bHeld)
	{
		Frame.Values.FindChecked(Key).Timer = *Old;
		return;
	}
	// A new part of a magazine can start within the usual SetTimer drift tolerance.
	M_ReloadHandles.Add(Key, Handle);
	M_Timers.Remove(Key);
	SetTimer(Key, Duration, Left, bHeld);
}
