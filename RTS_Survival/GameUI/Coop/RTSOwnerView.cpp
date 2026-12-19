#include "RTSOwnerView.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSubsystem.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeBindings.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPoint.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"

#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderResolver.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace RTSOwnerDisplay
{
	constexpr float Second = 1000.f;
	constexpr uint32 ByteMask = 255;

	int32 Remaining(const FOwnerTimer& Timer, const uint64 Now)
	{
		return FMath::CeilToInt((Timer.Duration - Timer.Display(Now)) / Second);
	}
}

uint64 FRTSOwnerView::Simulation(const FRTSMatchStart& Start)
{
	const auto* World = Start.World.Get();
	if (not World)
	{
		return 0;
	}
	if (Start.bHost)
	{
		return uint64(World->GetTimeSeconds() * RTSOwnerDisplay::Second);
	}
	if (World->IsPaused() || not Start.RateMilli)
	{
		return Start.SimulationMs;
	}
	const int64 Movement = int64((double(RTSStart::Now()) / RTSStart::Second - Start.Origin) * RTSOwnerDisplay::Second);
	const uint64 Delta = uint64(FMath::Max<int64>(0, Movement - Start.MovementMs));
	return Start.SimulationMs + Delta * Start.RateMilli / RTSOwnerWire::Unity;
}

FRTSOwnerView* FRTSOwnerView::MatchReplica(const UObject* Context)
{
	auto* Session = FRTSControllerBinding::ReadOnly(Context) ? FRTSOwnerSession::Find(Context->GetWorld()) : nullptr;
	return Session ? &Session->View : nullptr;
}

FRTSOwnerView* FRTSOwnerView::MatchGuest(const UObject* Context)
{
	if (not FRTSStartGate::Matches || not IsValid(Context))
	{
		return nullptr;
	}
	auto* World = Context->GetWorld();
	if (World && FRTSResumeBindings::EconomicOwner(*World, FRTSMatchSlots::Host) == FRTSMatchSlots::Guest)
	{
		auto* Owners = FRTSOwnerSession::Find(World);
		return Owners ? &Owners->View : nullptr;
	}
	return Replica(Context);
}

AActor* FRTSOwnerView::Resolve(ARTSNetStateChannel& Stream, const uint64 Address)
{
	constexpr uint64 KindMask = 3;
	const FRTSNetAddress Key{Address >> 2, ERTSNetAddressKind(Address & KindMask)};
	return Key.Id && Key.IsWellFormed() ? Stream.OrderActor(Key) : nullptr;
}

void FRTSOwnerView::Receipt(const uint32 Id, const uint32 Revision)
{
	if (Revision && Revision <= Frame.Revision)
	{
		Pending.Remove(Id);
		return;
	}
	Pending.Add(Id, Revision);
}

void FRTSOwnerView::Present(FRTSMatchStart& Start, const FOwnerFrame& Current, const TArray<FOwnerKey>* Changes)
{
#if RTS_WITH_MAP_TESTS
	// Catch local writes even if the next delivery would overwrite them before a periodic probe.
	if (Start.Smoke.Live && not Start.bHost && Frame.Revision)
	{
		const auto* Wallet = FRTSPlayerStates::GetResourceManagerOfPlayer(Start.World.Get(), FRTSMatchSlots::Guest);
		for (const auto& Pair : Frame.Values)
		{
			if (Pair.Key.Field != EOwnerField::Resource)
			{
				continue;
			}
			const int32 Amount = IsValid(Wallet) ? Wallet->GetResourceAmount(ERTSResourceType(Pair.Key.Id)) : INDEX_NONE;
			if (Amount != Pair.Value.Amount)
			{
				UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE LIVE drift rev=%u resource=%u expected=%d actual=%d"),
					Frame.Revision, Pair.Key.Id, Pair.Value.Amount, Amount);
			}
		}
	}
#endif
	InstallFrame(Current, Changes);
	for (auto It = Pending.CreateIterator(); It; ++It)
	{
		if (It.Value() && It.Value() <= Frame.Revision)
		{
			It.RemoveCurrent();
		}
	}
	auto* Controller = FRTSPlayerStates::GetControllerOfPlayer(Start.World.Get(), FRTSMatchSlots::Guest);
	if (not IsValid(Controller) || not Controller->IsLocalController())
	{
		return;
	}
	if (auto* Resources = Controller->GetPlayerResourceManager())
	{
		PresentResources(*Resources);
	}
	Refresh(Start);
	M_DirtyActors.Reset();
	Changed.Broadcast(Frame.Revision);
}

void FRTSOwnerView::InstallFrame(const FOwnerFrame& Current, const TArray<FOwnerKey>* Changes)
{
	M_DirtyActors.Reset();
	if (not Changes || not Frame.Revision || bM_Restoring)
	{
		Frame = Current;
		M_NextFullDisplay = 0;
		M_UnresolvedActors.Reset();
		IndexRows();
		return;
	}
	bool bReindex = false;
	for (const auto& Key : *Changes)
	{
		M_DirtyActors.Add(Key.Address);
		if (Key.Field == EOwnerField::Headquarters)
		{
			M_DirtyActors.Add(0);
		}
		const auto* Next = Current.Values.Find(Key);
		if (not Next)
		{
			Frame.Values.Remove(Key);
			M_UnresolvedActors.Remove(Key.Address);
			bReindex = true;
			continue;
		}
		auto* Old = Frame.Values.Find(Key);
		if (not Old)
		{
			bReindex = true;
			Frame.Values.Add(Key, *Next);
			continue;
		}
		bReindex |= Old->Timer.Duration != Next->Timer.Duration || Old->Timer.bHeld != Next->Timer.bHeld;
		*Old = *Next;
	}
	Frame.Revision = Current.Revision;
	Frame.Stamp = Current.Stamp;
	if (bReindex)
	{
		IndexRows();
	}
}

void FRTSOwnerView::IndexRows()
{
	M_ByActor.Reset();
	M_UnitRows.Reset();
	M_TimedActors.Reset();
	TSet<uint64> Equipment;
	for (const auto& Pair : Frame.Values)
	{
		const auto& Key = Pair.Key;
		M_ByActor.Add(Key.Address, Key);
		if (Pair.Value.Timer.Duration && not Pair.Value.Timer.bHeld)
		{
			M_TimedActors.Add(Key.Address);
		}
		const bool bEquipment = Key.Field == EOwnerField::Storage || Key.Field == EOwnerField::Ammo;
		if (Key.Field == EOwnerField::Producer || Key.Field == EOwnerField::Choice
			|| (bEquipment && not Equipment.Contains(Key.Address)))
		{
			M_UnitRows.Add(Key);
		}
		if (bEquipment)
		{
			Equipment.Add(Key.Address);
		}
	}
}

void FRTSOwnerView::PresentResources(UPlayerResourceManager& Manager) const
{
	for (auto& Pair : Manager.M_PlayerResources)
	{
		const auto Row = Frame.Values.FindRef({EOwnerField::Resource, 0, uint32(Pair.Key)});
		Pair.Value.Amount = Row.Amount;
		Pair.Value.Storage = Row.Capacity;
	}
	const auto Power = Frame.Values.FindRef({EOwnerField::Energy});
	Manager.M_EnergySupply = Power.Amount;
	Manager.M_EnergyDemand = Power.Capacity;
}

void FRTSOwnerView::Refresh(FRTSMatchStart& Start)
{
	auto* Controller = FRTSPlayerStates::GetControllerOfPlayer(Start.World.Get(), FRTSMatchSlots::Guest);
	auto* Stream = Start.Channel.Get();
	if (Start.bHost || not Stream || not Frame.Revision || not IsValid(Controller))
	{
		return;
	}
	const double Clock = FPlatformTime::Seconds();
	bM_FullDisplay = Clock >= M_NextFullDisplay;
	if (bM_FullDisplay)
	{
		// Periodic retry for cross-channel resolution and asynchronously loaded cards.
		constexpr double RetrySeconds = 0.5;
		M_NextFullDisplay = Clock + RetrySeconds;
	}
	const uint64 Now = FMath::Max(Frame.Stamp, Simulation(Start));
	if (Start.Owner && Start.Owner->Smoke.bEnabled)
	{
		Start.Owner->Smoke.DisplayListeners.Reset();
	}
	if (not bM_FullDisplay && not M_DirtyActors.Contains(0) && not M_TimedActors.Contains(0))
	{
		PresentUnits(*Stream, Now);
		DisplayUpdated.Broadcast();
		return;
	}
	if (auto* Tech = Controller->GetPlayerTechManager())
	{
		PresentTech(*Tech, Now);
	}
	if (auto* Manager = Controller->GetGlobalAbilitiesManager())
	{
		PresentGlobal(*Manager, Now);
	}
	ANomadicVehicle* Headquarters = nullptr;
	for (const auto& Pair : Frame.Values)
	{
		if (Pair.Key.Field == EOwnerField::Headquarters)
		{
			Headquarters = Cast<ANomadicVehicle>(Resolve(*Stream, Pair.Key.Address));
			break;
		}
	}
	Controller->M_PlayerHQ = Headquarters;
	PresentUnits(*Stream, Now);
	DisplayUpdated.Broadcast();
}

void FRTSOwnerView::PresentTech(UPlayerTechManager& Tech, const uint64 Now) const
{
	Tech.M_ResearchedTechs.Reset();
	Tech.M_ResearchesInProgress.Reset();
	Tech.M_TechnologiesWaitingForEffectLoad.Reset();
	for (auto It = M_ByActor.CreateConstKeyIterator(0); It; ++It)
	{
		const auto& RowKey = It.Value();
		const auto Key = ETechnology(RowKey.Id);
		if (RowKey.Field == EOwnerField::Research)
		{
			Tech.M_ResearchedTechs.Add(Key);
			continue;
		}
		if (RowKey.Field != EOwnerField::Pending)
		{
			continue;
		}
		const auto& Timer = Frame.Values.FindChecked(RowKey).Timer;
		if (not Timer.Duration)
		{
			Tech.M_TechnologiesWaitingForEffectLoad.Add(Key);
			continue;
		}
		auto& Research = Tech.M_ResearchesInProgress.Add(Key);
		Research.M_ResearchTime = Timer.Duration / RTSOwnerDisplay::Second;
		Research.M_ElapsedResearchTime = Timer.Display(Now) / RTSOwnerDisplay::Second;
	}
}

void FRTSOwnerView::PresentGlobal(UGlobalAbilitiesManager& Manager, const uint64 Now) const
{
	const auto Abilities = Manager.GetLoadedAbilities();
	for (const auto& Ability : Abilities)
	{
		if (not IsValid(Ability))
		{
			continue;
		}
		const auto* Found = Frame.Values.Find({EOwnerField::Global, 0, uint32(Ability->GetAbilityType())});
		const FOwnerValue Value = Found ? *Found : FOwnerValue();
		if (Found)
		{
			Ability->M_AbilityState = EGlobalAbilityState(Value.Reserved);
		}
		Ability->M_RemainingCharges = Value.Amount;
		Ability->M_AbilityCosts.CoolDownTime = Value.Capacity;
		Ability->M_AbilityCosts.Costs.ResourceCosts.Reset();
		for (auto It = M_ByActor.CreateConstKeyIterator(0); It; ++It)
		{
			const auto& Key = It.Value();
			if (Key.Field == EOwnerField::Price && Key.Id == uint32(Ability->GetAbilityType()))
			{
				Ability->M_AbilityCosts.Costs.ResourceCosts.Add(ERTSResourceType(Key.Sub), Frame.Values.FindRef(Key).Amount);
			}
		}
		Ability->M_AbilityCosts.CoolDownRemaining = RTSOwnerDisplay::Remaining(Value.Timer, Now);
		if (Manager.M_GlobalAbilityPanel.Get())
		{
			Manager.UpdateAbilityItemAvailability(Ability,
				Found && Value.Income && Value.Drain && not Value.Timer.Duration && Value.Amount != 0, not Value.Income);
		}
	}
}

void FRTSOwnerView::PresentUnits(ARTSNetStateChannel& Stream, const uint64 Now)
{
	// Keep all rows of a newly resolved actor eligible until this pass is complete.
	TSet<uint64> Retry = MoveTemp(M_UnresolvedActors);
	M_UnresolvedActors.Reset();
	for (const auto& Key : M_UnitRows)
	{
		const bool bEquipment = Key.Field == EOwnerField::Storage || Key.Field == EOwnerField::Ammo;
		if (not bM_FullDisplay && not M_DirtyActors.Contains(Key.Address) && not Retry.Contains(Key.Address)
			&& (bEquipment || not M_TimedActors.Contains(Key.Address))
			&& (Key.Field != EOwnerField::Producer || M_DirtyActors.IsEmpty()))
		{
			continue;
		}
		auto* Actor = Resolve(Stream, Key.Address);
		if (not IsValid(Actor) || FRTSOrderResolver::Owner(*Actor) != FRTSMatchSlots::Guest)
		{
			M_UnresolvedActors.Add(Key.Address);
			continue;
		}
		if (bEquipment)
		{
			PresentEquipment(*Actor, Key.Address);
			continue;
		}
		if (Key.Field == EOwnerField::Choice)
		{
			auto* Commands = Cast<ICommands>(Actor);
			auto* Data = Commands ? Commands->GetIsValidCommandData() : nullptr;
			if (IsValid(Data))
			{
				PresentOrders(*Data, Stream, Key);
				PresentCard(*Data, Key.Address, Now);
			}
			continue;
		}
		const auto Trainers = FRTSOrderResolver::Trainers(*Actor);
		if (Key.Id < uint32(Trainers.Num()) && IsValid(Trainers[int32(Key.Id)]))
		{
			auto* Trainer = Trainers[int32(Key.Id)];
			PresentRally(*Trainer, Stream, Key);
			if (IsValid(Trainer))
			{
				PresentTrainer(*Trainer, Key, Now);
			}
		}
	}
}

void FRTSOwnerView::PresentCard(UCommandData& Data, const uint64 Address, const uint64 Now) const
{
	// Clear stale slots, then apply all prices in one pass regardless of map iteration order.
	for (int32 Index = 0; Index < Data.M_Abilities.Num(); ++Index)
	{
		auto& Entry = Data.M_Abilities[Index];
		const auto* const Value = Frame.Values.Find({EOwnerField::Command, Address, uint32(Index)});
		if (not Value)
		{
			Entry = FUnitAbilityEntry();
			continue;
		}
		Entry.AbilityId = EAbilityID(Value->Amount);
		Entry.CustomType = Value->Capacity;
		Entry.CooldownDuration = Value->Reserved;
		Entry.CooldownRemaining = RTSOwnerDisplay::Remaining(Value->Timer, Now);
		Entry.Costs.ResourceCosts.Reset();
	}
	for (auto It = M_ByActor.CreateConstKeyIterator(Address); It; ++It)
	{
		const auto& Price = It.Value();
		if (Price.Field == EOwnerField::Price && Data.M_Abilities.IsValidIndex(int32(Price.Id)))
		{
			Data.M_Abilities[int32(Price.Id)].Costs.ResourceCosts.Add(ERTSResourceType(Price.Sub), Frame.Values.FindChecked(Price).Amount);
		}
	}
}

void FRTSOwnerView::PresentTrainer(UTrainerComponent& Trainer, const FOwnerKey& Key, const uint64 Now) const
{
	using namespace RTSOwnerDisplay;
	const auto Flags = Frame.Values.FindRef(Key);
	Trainer.M_TrainingEnabled.bIsAbleToTrain = Flags.Amount != 0;
	Trainer.M_TrainingEnabled.bIsQueueOnPause = Flags.Capacity != 0;
	Trainer.M_ActiveItemShortfall = EPlayerError(Flags.Reserved);
	Trainer.bM_AtInsufficientResources = Trainer.M_ActiveItemShortfall != EPlayerError::Error_None;
	const bool bRebuild = bM_Restoring || Trainer.M_LastOwnerJob != Frame.Revision;
	if (bRebuild)
	{
		RebuildQueue(Trainer, Key, Now);
	}
	if (auto* Active = Trainer.M_TTrainingQueue.Peek())
	{
		const auto Job = Frame.Values.FindRef({EOwnerField::Job, Key.Address, Active->OwnerJob, Key.Id});
		Active->RemainingTrainingTime = Remaining(Job.Timer, Now);
		Trainer.M_OwnerSecondsLeft = (Job.Timer.Duration - Job.Timer.Display(Now)) / Second;
		Trainer.bM_OwnerRunning = not Job.Timer.bHeld;
	}
	if (bRebuild && IsValid(Trainer.M_TrainingMenuManager))
	{
		Trainer.M_TrainingMenuManager->RequestRefreshTrainingUI(&Trainer);
	}
}

void FRTSOwnerView::RebuildQueue(UTrainerComponent& Trainer, const FOwnerKey& Key, const uint64 Now) const
{
	using namespace RTSOwnerDisplay;
	Trainer.M_LastOwnerJob = Frame.Revision;
	Trainer.M_HeldOptions.Reset();
	Trainer.M_TTrainingQueue.Empty();
	Trainer.M_OwnerSecondsLeft = 0;
	Trainer.bM_OwnerRunning = false;
	for (auto& Pair : Trainer.M_TQueueCounts)
	{
		Pair.Value = 0;
	}
	TMap<int32, FTrainingQueueItem> Items;
	for (auto It = M_ByActor.CreateConstKeyIterator(Key.Address); It; ++It)
	{
		const auto& Job = It.Value();
		if (Job.Field != EOwnerField::Job || Job.Sub != Key.Id)
		{
			continue;
		}
		const auto Value = Frame.Values.FindRef(Job);
		auto& Item = Items.Add(Value.Capacity);
		Item.ItemID = FTrainingOption(EAllUnitType(Value.Amount >> 8), uint8(Value.Amount & ByteMask));
		Item.WidgetIndex = Value.Reserved;
		Item.OwnerJob = Job.Id;
		Item.FieldDefenseId = Value.Drain;
		Item.TotalTrainingTime = FMath::RoundToInt(Value.Timer.Duration / Second);
		Item.RemainingTrainingTime = Remaining(Value.Timer, Now);
		++Trainer.M_TQueueCounts.FindOrAdd(Item.ItemID);
		if (Value.Income)
		{
			Trainer.M_HeldOptions.Add(Item.ItemID);
		}
	}
	for (auto& Pair : Items)
	{
		for (auto It = M_ByActor.CreateConstKeyIterator(Key.Address); It; ++It)
		{
			const auto& Paid = It.Value();
			if (Paid.Field != EOwnerField::Paid || Paid.Id != Pair.Value.OwnerJob || (Paid.Sub >> 8) != Key.Id)
			{
				continue;
			}
			const auto Value = Frame.Values.FindRef(Paid);
			const auto Resource = ERTSResourceType(Paid.Sub & ByteMask);
			Pair.Value.TotalResourceCosts.Add(Resource, Value.Capacity);
			Pair.Value.RemainingResourceCosts.Add(Resource, Value.Capacity - Value.Amount);
		}
	}
	Items.KeySort([](const int32 Left, const int32 Right)
	{
		return Left < Right;
	});
	for (auto& Pair : Items)
	{
		Trainer.M_TTrainingQueue.Enqueue(MoveTemp(Pair.Value));
	}
}

void FRTSOwnerView::PresentOrders(UCommandData& Data, ARTSNetStateChannel& Stream, const FOwnerKey& Key) const
{
	const auto State = Frame.Values.FindRef(Key);
	constexpr int32 MaxSlots = DeveloperSettings::GamePlay::ActionUI::MaxAbilitiesForActionUI;
	// First-tick callbacks may register abilities after a paused replica already has its card.
	Data.bM_HostCardInstalled = true;
	Data.M_Abilities.SetNum(FMath::Clamp(State.Amount, 0, MaxSlots));
	Data.NumCommands = 0;
	Data.CurrentIndex = INDEX_NONE;
	for (auto It = M_ByActor.CreateConstKeyIterator(Key.Address); It; ++It)
	{
		const auto& Job = It.Value();
		if (Job.Field != EOwnerField::Order)
		{
			continue;
		}
		const auto Value = Frame.Values.FindRef(Job);
		const int32 Index = Value.Reserved;
		if (Index < 0 || Index >= Data.MAX_COMMANDS)
		{
			continue;
		}
		auto& Command = Data.M_TCommands[Index];
		Command = FQueueCommand();
		Command.OwnerSerial = uint64(Job.Id) | (uint64(Job.Sub) << 32);
		Command.CommandType = EAbilityID(Value.Amount);
		Command.CustomType = Value.Capacity;
		Command.bIsAttackMove = Value.Income != 0;
		Command.TargetActor = Resolve(Stream, Value.Target);
		const auto Pose = Frame.Values.FindRef({EOwnerField::OrderPose, Key.Address, Job.Id, Job.Sub});
		Command.TargetLocation = FVector(Pose.Amount, Pose.Capacity, Pose.Reserved);
		Command.TargetRotator = FRotator(FRotator::DecompressAxisFromShort(uint16(Pose.Target)),
			FRotator::DecompressAxisFromShort(uint16(Pose.Income)), FRotator::DecompressAxisFromShort(uint16(Pose.Target >> 16)));
		Command.OrderKind = uint8(Pose.Drain);
		++Data.NumCommands;
	}
	Data.CurrentIndex = Data.NumCommands && State.Capacity ? 0 : INDEX_NONE;
}

TArray<FName> FRTSOwnerView::OccupiedSockets(const ANomadicVehicle& Building, const int32 Ignore)
{
	const auto* Start = FRTSMatchStart::Find(Building.GetWorld());
	if (not Start || not Start->Owner || Start->bHost || not Start->Orders)
	{
		return Building.GetOccupiedSocketNames(Ignore);
	}
	const auto* Mesh = Building.GetBuildingStaticMesh();
	const auto& View = Start->Owner->View;
	auto* Stream = Start->Channel.Get();
	TArray<FName> Names;
	if (not IsValid(Mesh) || not Stream)
	{
		return Names;
	}
	for (const auto& Pair : View.Frame.Values)
	{
		if (Pair.Key.Field != EOwnerField::Socket || int32(Pair.Key.Id) == Ignore
			|| not Mesh->Sockets.IsValidIndex(Pair.Value.Amount) || Resolve(*Stream, Pair.Key.Address) != &Building)
		{
			continue;
		}
		const auto* Socket = Mesh->Sockets[Pair.Value.Amount].Get();
		if (IsValid(Socket))
		{
			Names.Add(Socket->SocketName);
		}
	}
	return Names;
}

void FRTSOwnerView::PresentEquipment(AActor& Actor, const uint64 Address) const
{
	auto* Storage = Actor.FindComponentByClass<UResourceDropOff>();
	const auto Weapons = FRTSOrderResolver::Weapons(Actor);
	for (auto It = M_ByActor.CreateConstKeyIterator(Address); It; ++It)
	{
		const auto& Key = It.Value();
		if (Key.Field == EOwnerField::Storage && IsValid(Storage))
		{
			const auto Value = Frame.Values.FindRef(Key);
			auto& Slot = Storage->M_ResourceDropOffCapacity.FindOrAdd(ERTSResourceType(Key.Id));
			Slot.CurrentAmount = Value.Amount;
			Slot.MaxCapacity = Value.Capacity;
		}
		if (Key.Field == EOwnerField::Ammo && Weapons.IsValidIndex(int32(Key.Id)) && IsValid(Weapons[int32(Key.Id)]))
		{
			auto* Weapon = Weapons[int32(Key.Id)];
			const int32 Amount = Frame.Values.FindRef(Key).Amount;
#if RTS_WITH_MAP_TESTS
			if (Amount != Weapon->M_CurrentMagCapacity && Frame.Revision)
			{
				if (auto* Audit = Actor.GetWorld()->GetSubsystem<URTSNetSmokeSubsystem>())
				{
					Audit->MirrorMagazine(*Weapon, Amount, Frame.Revision);
				}
			}
#endif
			Weapon->M_CurrentMagCapacity = Amount;
		}
	}
}

TArray<UBuildRadiusComp*> FRTSOwnerView::Zones(const UObject* Context) const
{
	TArray<UBuildRadiusComp*> Enabled;
	const auto* Start = FRTSMatchStart::Find(Context->GetWorld());
	auto* Stream = Start ? Start->Channel.Get() : nullptr;
	if (not Stream || Start->bHost)
	{
		return Enabled;
	}
	for (const auto& Pair : Frame.Values)
	{
		if (Pair.Key.Field != EOwnerField::Zone)
		{
			continue;
		}
		auto* Actor = Resolve(*Stream, Pair.Key.Address);
		if (not IsValid(Actor) || FRTSOrderResolver::Owner(*Actor) != FRTSMatchSlots::Guest)
		{
			continue;
		}
		auto* Radius = Actor->FindComponentByClass<UBuildRadiusComp>();
		const float Size = FMath::AsFloat(uint32(Pair.Value.Income));
		if (not IsValid(Radius) || not FMath::IsFinite(Size) || Size <= 0.f)
		{
			continue;
		}
		if (Radius->GetRadius() != Size)
		{
			Radius->UpdateRadius(Size);
		}
		Enabled.Add(Radius);
	}
	return Enabled;
}

void FRTSOwnerView::PresentRally(UTrainerComponent& Trainer, ARTSNetStateChannel& Stream, const FOwnerKey& Key) const
{
	auto* Marker = Trainer.M_RallyPointActor.Get();
	const auto* Found = Frame.Values.Find({EOwnerField::Rally, Key.Address, Key.Id});
	if (not Marker || not Found)
	{
		return;
	}
	const auto Rally = *Found;
	const FVector Position(Rally.Amount, Rally.Capacity, Rally.Reserved);
	auto* Target = Resolve(Stream, Rally.Target);
	const auto Action = IsValid(Target) ? ERallyPointAction(Rally.Income) : ERallyPointAction::None;
	constexpr double ToleranceCm = 1.0;
	if (not Marker->GetActorLocation().Equals(Position, ToleranceCm))
	{
		Marker->SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
		Trainer.UpdateRallyLine();
	}
	if (IsValid(Marker) && (Marker->GetRallyTarget() != Target || Marker->GetRallyAction() != Action))
	{
		Marker->SetRallyTarget(Action, Target);
	}
}
