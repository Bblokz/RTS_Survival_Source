#include "RTSOrderResolver.h"
#include "../Garrison/RTSGarrison.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentGarrisonSelectable.h"
#include "RTSOrderRules.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "../State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/MasterObjects/HealthBase/HpPawnMaster.h"
#include "GameFramework/Info.h"
#include "GameFramework/HUD.h"
#include "Camera/PlayerCameraManager.h"
#include "../Resume/RTSResumeBindings.h"
#include "RTS_Survival/Buildings/BarbedWireLine/RTSBarbedWireLine.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrderNet.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "UObject/UObjectHash.h"
#include "GameFramework/Controller.h"
#include "EngineUtils.h"
#include "Engine/Level.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"

namespace RTSOrderOwnership
{
	// Squad controllers have pawn addresses but no movement stream. Their puppets get ownership from the roster.
	// The gun of a team weapon is a unit of its own, so its health bar and icons need its owner as well.
	bool CarriesOwner(const AActor& Actor)
	{
		return Actor.IsA<ASquadController>() || Actor.IsA<ATeamWeapon>() || FRTSNetHostPawnRegistry::GetIsUnitPawn(Actor);
	}
}

int32 FRTSOrderResolver::Owner(const AActor& Actor)
{
	if (const auto* const Trench = Cast<ARTSFieldTrench>(&Actor))
	{
		return Trench->GetOwningPlayer();
	}
	if (const auto* const Line = Cast<ARTSBarbedWireLine>(&Actor))
	{
		return Line->GetOwningPlayer();
	}
	return FRTSPlayers::GetOwningPlayerOfActor(&Actor);
}

TArray<UTrainerComponent*> FRTSOrderResolver::Trainers(AActor& Actor)
{
	TArray<UTrainerComponent*> Result;
	Actor.GetComponents(Result);
	Result.Sort([](const UTrainerComponent& First, const UTrainerComponent& Second)
	{
		return First.GetName() < Second.GetName();
	});
	return Result;
}

TArray<UWeaponState*> FRTSOrderResolver::Weapons(AActor& Actor)
{
	TArray<UWeaponState*> Result;
	ForEachObjectWithOuter(&Actor, [&Result, &Actor](UObject* Object)
	{
		auto* const State = Cast<UWeaponState>(Object);
		if (IsValid(State) && State->GetTypedOuter<AActor>() == &Actor)
		{
			Result.Add(State);
		}
	}, true);
	Result.Sort([](const UWeaponState& First, const UWeaponState& Second)
	{
		const auto FirstName = First.GetRawWeaponData().WeaponName;
		const auto SecondName = Second.GetRawWeaponData().WeaponName;
		return FirstName == SecondName ? First.GetWeaponSocket().LexicalLess(Second.GetWeaponSocket()) : FirstName < SecondName;
	});
	return Result;
}

uint32 FRTSOrderResolver::Features(AActor& Actor)
{
	return FeaturesWithMounts(Actor, Weapons(Actor));
}

uint32 FRTSOrderResolver::FeaturesWithMounts(AActor& Actor, const TArray<UWeaponState*>& Mounts)
{
	uint32 Signature = Actor.GetUniqueID();
	if (const auto* const Squad = Cast<ASquadController>(&Actor))
	{
		for (const auto* const Soldier : Squad->GetSquadUnitsForNetRoster())
		{
			Signature = HashCombineFast(Signature, IsValid(Soldier) ? Soldier->GetUniqueID() : 0);
		}
	}
	if (const auto* const Trench = Cast<ARTSFieldTrench>(&Actor))
	{
		Signature = HashCombineFast(Signature, Trench->GetPieceCount());
		Signature = HashCombineFast(Signature, Trench->GetModificationCount());
		for (const auto& Piece : Trench->GetPieces())
		{
			Signature = HashCombineFast(Signature, GetTypeHash(Piece.GroundTransform.GetLocation()));
		}
	}
	for (const auto* Mount : Mounts)
	{
		Signature = RTSOrderRules::WithIdentity(Signature, Mount);
		Signature = HashCombineFast(Signature, GetTypeHash(Mount->GetWeaponSocket()));
	}
	if (const auto* Truck = Cast<ANomadicVehicle>(&Actor))
	{
		const auto& Sockets = Truck->GetBuildingExpansions();
		for (const auto& Slot : Sockets)
		{
			Signature = HashCombineFast(Signature, GetTypeHash(Slot.BxpConstructionRules.SocketName));
			Signature = RTSOrderRules::WithIdentity(Signature, Slot.Expansion);
			Signature = HashCombineFast(Signature, uint32(Slot.ExpansionType));
			Signature = HashCombineFast(Signature, uint32(Slot.ExpansionStatus));
		}
	}
	const auto Producers = Trainers(Actor);
	for (auto* const Producer : Producers)
	{
		Signature = HashCombineFast(Signature, Producer->GetUniqueID());
		const auto Options = Producer->GetTrainingOptions();
		for (const auto& Option : Options)
		{
			Signature = HashCombineFast(Signature, GetTypeHash(Option));
		}
	}
	return Signature;
}

void FRTSOrderResolver::IndexMap(UWorld& World)
{
	MapIds.Reset();
	MapActors.Reset();
	const auto* const Table = FRTSNetMapIds::Get(&World);
	if (not Table || not Table->BindingsComplete())
	{
		return;
	}
	for (int32 Index = 0; Index < Table->Actors.Num(); ++Index)
	{
		const auto Actor = Table->Actors[Index];
		if (Actor.Get())
		{
			MapIds.Add(Actor, Index + 1);
			MapActors.Add(Index + 1, Actor);
		}
	}
	constexpr uint32 Additional = 1u << 31;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		auto* const Actor = *It;
		if (not Actor->IsNetStartupActor() || MapIds.Contains(Actor)
			|| (not Cast<ICommands>(Actor) && not Actor->FindComponentByClass<UTrainerComponent>()
				&& not Actor->FindComponentByClass<UResourceDropOff>()))
		{
			continue;
		}
		const uint32 Id = Additional | FCrc::StrCrc32(*Actor->GetPathName());
		if (auto* const Occupant = MapActors.Find(Id))
		{
			MapIds.Remove(*Occupant);
			Occupant->Reset();
			continue;
		}
		MapIds.Add(Actor, Id);
		MapActors.Add(Id, Actor);
	}
}

AActor* FRTSOrderResolver::ClientActor(ARTSNetStateChannel& Stream, const FRTSNetAddress& Address) const
{
	if (Address.Kind == ERTSNetAddressKind::Map)
	{
		return MapActors.FindRef(uint32(Address.Id)).Get();
	}
	return Stream.OrderActor(Address);
}

void FRTSOrderResolver::Track(AActor* Actor)
{
	// Do not make a paused snapshot wait for host-only controllers, camera or transport GUIDs.
	if (not IsValid(Actor) || Actor->IsA<AController>() || Actor->IsA<AInfo>() || Actor->IsA<AHUD>()
		|| Actor->IsA<APlayerCameraManager>() || Actor->IsA<ARTSMatchLink>() || Actor->IsA<ARTSNetStateChannel>())
	{
		return;
	}
	Candidates.Add(Actor);
	if (Actor->IsA<APawn>() || RTSOrderOwnership::CarriesOwner(*Actor))
	{
		NewOwned.Add(Actor);
	}
}

bool FRTSOrderResolver::PollNewOwned(ARTSNetStateChannel& Stream, FRTSStartWire& Wire)
{
	constexpr int32 ScanBudget = 64;
	if (Serial == MAX_uint32)
	{
		return false;
	}
	for (int32 Index = 0; Index < FMath::Min(ScanBudget, NewOwned.Num());)
	{
		auto* const Actor = NewOwned[Index].Get();
		if (not Actor || Reverse.Contains(NewOwned[Index]) || not RTSOrderOwnership::CarriesOwner(*Actor)
			|| Actor->bOnlyRelevantToOwner || not Actor->GetIsReplicated())
		{
			NewOwned.RemoveAt(Index, 1, EAllowShrinking::No);
			continue;
		}
		const auto Address = Stream.OrderAddress(*Actor);
		if (Address.Kind != ERTSNetAddressKind::Pawn || not Address.Id || not Address.IsWellFormed())
		{
			++Index;
			continue;
		}
		NewOwned.RemoveAt(Index, 1, EAllowShrinking::No);
		if (Publish(Actor, Address, Wire))
		{
			return true;
		}
	}
	return false;
}

bool FRTSOrderResolver::Poll(ARTSNetStateChannel& Stream, FRTSStartWire& Wire, bool& bRemove)
{
	if (Candidates.IsEmpty() || Serial == MAX_uint32)
	{
		return false;
	}
	Next %= Candidates.Num();
	const auto Weak = Candidates[Next];
	auto* const Actor = Weak.Get();
	const uint64 Old = Reverse.FindRef(Weak);
	auto Address = Actor ? Stream.OrderAddress(*Actor) : FRTSNetAddress();
	// The driver's GUID cache outlives connections. Private actors are never shared order targets.
	if (Actor && Address.Kind == ERTSNetAddressKind::Pawn && (Actor->bOnlyRelevantToOwner || not Actor->GetIsReplicated()))
	{
		Address = FRTSNetAddress();
	}
	if (Actor && not Address.Id && MapIds.Contains(Weak))
	{
		Address.Kind = ERTSNetAddressKind::Map;
		Address.Id = MapIds.FindRef(Weak);
	}
	if (not Actor)
	{
		Candidates.RemoveAtSwap(Next, 1, EAllowShrinking::No);
	}
	else
	{
		++Next;
	}
	bRemove = Old && (Old != Address.Key() || not Actor);
	if (bRemove)
	{
		Reverse.Remove(Weak);
		FBinding Previous;
		if (not Bindings.RemoveAndCopyValue(Old, Previous))
		{
			return false;
		}
		if (Previous.Owner == FRTSMatchSlots::Guest)
		{
			DirtyOwner(Old);
		}
		Previous.Key.Write(Wire);
		return true;
	}
	if (not Actor || not Address.Id || not Address.IsWellFormed())
	{
		return false;
	}
	return Publish(Actor, Address, Wire);
}

bool FRTSOrderResolver::Publish(AActor* Actor, const FRTSNetAddress Address, FRTSStartWire& Wire)
{
	const int32 CurrentOwner = Owner(*Actor);
	const auto Mounts = Weapons(*Actor);
	const uint32 CurrentFeatures = FeaturesWithMounts(*Actor, Mounts);
	auto& Entry = Bindings.FindOrAdd(Address.Key());
	if (Entry.Actor.Get() == Actor && Entry.Owner == CurrentOwner && Entry.Features == CurrentFeatures)
	{
		return false;
	}
	if (Entry.Actor.Get() && Entry.Actor.Get() != Actor)
	{
		return false;
	}
	if (Entry.Actor.Get() != Actor)
	{
		Reverse.Remove(Entry.Actor);
		Entry.Key.Incarnation = Serial + 1;
	}
	Entry.Key.Address = Address;
	Entry.Key.Ownership = Entry.Key.Capability = ++Serial;
	Entry.Actor = Actor;
	if (CurrentOwner == FRTSMatchSlots::Guest || Entry.Owner == FRTSMatchSlots::Guest)
	{
		DirtyOwner(Address.Key());
	}
	Entry.Owner = CurrentOwner;
	Entry.Features = CurrentFeatures;
	Entry.Mounts.Reset(Mounts.Num());
	for (auto* Mount : Mounts)
	{
		Entry.Mounts.Emplace(Mount);
	}
	Reverse.Add(Actor, Address.Key());
	FBinding Layout;
	Layout.Key = Entry.Key;
	Layout.Owner = Entry.Owner;
	if (Address.Kind == ERTSNetAddressKind::Pawn && not RTSOrderOwnership::CarriesOwner(*Actor))
	{
		Layout.Owner = INDEX_NONE;
	}
	Layout.WriteLayout(Wire);
	return true;
}

void FRTSOrderResolver::FBinding::WriteLayout(FRTSStartWire& Wire) const
{
	Key.Write(Wire);
	if (Key.Address.Kind == ERTSNetAddressKind::Pawn)
	{
		Wire.Put(Owner == INDEX_NONE ? MAX_uint8 : uint8(Owner), 1);
	}
}

void FRTSOrderResolver::ApplyPawnOwners(ARTSNetStateChannel& Stream)
{
	if (PendingPawnOwners.IsEmpty() || Stream.HasAuthority())
	{
		return;
	}
	const auto Waiting = PendingPawnOwners.Array();
	for (const uint64 Id : Waiting)
	{
		const auto* Binding = Bindings.Find(Id);
		auto* const Actor = Binding ? Stream.OrderActor(Binding->Key.Address) : nullptr;
		if (not Actor || not Actor->HasActorBegunPlay())
		{
			continue;
		}
		const auto* const Pawn = Cast<AHpPawnMaster>(Actor);
		auto* const Component = Pawn ? Pawn->GetRTSComponent() : Actor->FindComponentByClass<URTSComponent>();
		if (not IsValid(Component) || not RTSOrderOwnership::CarriesOwner(*Actor))
		{
			continue;
		}
		const uint8 Player = uint8(Binding->Owner);
		PendingPawnOwners.Remove(Id);
		Component->SetOwningPlayerRuntime(Player);
	}
}

bool FRTSOrderResolver::Apply(FRTSStartWire Wire, const bool bRemove)
{
	const auto Key = FRTSOrderAddress::Read(Wire);
	const uint8 Player = not bRemove && Key.Address.Kind == ERTSNetAddressKind::Pawn
		? uint8(Wire.Read(1)) : MAX_uint8;
	if (not Wire.Complete() || not Key.Valid() || (Player != MAX_uint8 && not FRTSMatchSlots::ValidOwner(Player)))
	{
		return false;
	}
	const uint64 Id = Key.Address.Key();
	if (bRemove)
	{
		const auto* const Existing = Bindings.Find(Id);
		if (not Existing || not Existing->Key.Matches(Key))
		{
			return false;
		}
		if (Existing->Actor.Get())
		{
			Reverse.Remove(Existing->Actor);
		}
		PendingPawnOwners.Remove(Id);
		Bindings.Remove(Id);
		return true;
	}
	if (Key.Capability <= Serial)
	{
		return false;
	}
	Serial = Key.Capability;
	auto& Entry = Bindings.FindOrAdd(Id);
	Entry.Key = Key;
	Entry.Owner = Player == MAX_uint8 ? INDEX_NONE : int32(Player);
	PendingPawnOwners.Remove(Id);
	if (Player != MAX_uint8)
	{
		PendingPawnOwners.Add(Id);
	}
	return true;
}

AActor* FRTSOrderResolver::Resolve(const FRTSOrderAddress& Key) const
{
	const auto* const Entry = Bindings.Find(Key.Address.Key());
	auto* const Actor = Entry && Entry->Key.Matches(Key) ? Entry->Actor.Get() : nullptr;
	if (not Actor || Actor->IsActorBeingDestroyed() || Entry->Owner != Owner(*Actor) || Entry->Features != Features(*Actor))
	{
		return nullptr;
	}
	return Actor;
}

bool FRTSOrderResolver::Lookup(ARTSNetStateChannel& Stream, AActor* Actor, FRTSOrderAddress& Key)
{
	if (not IsValid(Actor) || Actor->GetWorld() != Stream.GetWorld())
	{
		return false;
	}
	if (Stream.HasAuthority())
	{
		const auto* const Found = Bindings.Find(Reverse.FindRef(Actor));
		if (not Found)
		{
			return false;
		}
		Key = Found->Key;
		return Resolve(Key) == Actor;
	}
	const auto* const Cached = Bindings.Find(Reverse.FindRef(Actor));
	if (Cached && ClientActor(Stream, Cached->Key.Address) == Actor)
	{
		Key = Cached->Key;
		return true;
	}
	for (auto& Pair : Bindings)
	{
		if (ClientActor(Stream, Pair.Value.Key.Address) == Actor)
		{
			Key = Pair.Value.Key;
			Pair.Value.Actor = Actor;
			Reverse.Add(Actor, Pair.Key);
			return true;
		}
	}
	return false;
}

namespace RTSOrderBuild
{
	using T = ERTSPlayerCommandType;
	bool Producer(const FRTSPlayerCommand& Input, AActor& Source, FRTSOrderIntent& Order)
	{
		auto* const Trainer = Cast<UTrainerComponent>(Input.SubObject.LocalObjectPointer.Get());
		const int32 Slot = FRTSOrderResolver::Trainers(Source).IndexOfByKey(Trainer);
		if (not IsValid(Trainer) || Slot < 0 || Slot > MAX_uint16)
		{
			return false;
		}
		Order.Component = uint16(Slot);
		if (Order.Type == T::SetRallyPoint || Order.Type == T::StartFieldTrench || Order.Type == T::StartBarrierLine)
		{
			return true;
		}
		const auto& Option = Input.TrainingItem.ItemID.IsNone() ? Input.TrainingOption : Input.TrainingItem.ItemID;
		const int32 Index = Trainer->GetTrainingOptions().IndexOfByKey(Option);
		if (Index < 0 || Index > MAX_uint16)
		{
			return false;
		}
		Order.Option = uint16(Index);
		return true;
	}

	bool Action(const FRTSPlayerCommand& Input, AActor& Source, FRTSOrderIntent& Order)
	{
		if (Order.Type == T::SetWeaponShellType)
		{
			const int32 Slot = FRTSOrderResolver::Weapons(Source).IndexOfByKey(Cast<UWeaponState>(Input.SubObject.LocalObjectPointer.Get()));
			if (Slot < 0 || Slot > MAX_uint16 || Input.WeaponName > MAX_uint16)
			{
				return false;
			}
			Order.Component = uint16(Slot);
			Order.Option = uint16(Input.WeaponName);
			return true;
		}
		if (Order.Type == T::SellActor || Order.Type == T::SetTrenchModification)
		{
			auto* const Trench = Cast<ARTSFieldTrench>(&Source);
			if (not Trench)
			{
				return Order.Type == T::SellActor;
			}
			const int32 Piece = Order.Type == T::SellActor
				? Trench->FindPieceIndexOfComponent(Cast<UPrimitiveComponent>(Input.SubObject.LocalObjectPointer.Get()))
				: Input.PieceIndex;
			Order.Option = uint16(Piece);
			if (Order.Type == T::SetTrenchModification)
			{
				Order.Revision = Order.Sources[0].Capability;
			}
			return Piece >= 0 && Piece <= MAX_uint16;
		}
		if (Order.Type >= T::StartBxpConstruction)
		{
			if (Order.Type == T::StartBxpConstruction)
			{
				if (Input.PieceIndex < 0 || Input.PieceIndex > MAX_uint16)
				{
					return false;
				}
				Order.Option = uint16(Input.PieceIndex);
			}
			Order.Revision = Order.Sources[0].Capability;
			return true;
		}
		return Producer(Input, Source, Order);
	}
	bool Group(TFunctionRef<bool(AActor*, FRTSOrderAddress&)> ResolveSource, const FRTSPlayerCommand& Input, FRTSOrderIntent& Order)
	{
		if (Input.Units.IsEmpty() || Input.Units.Num() > RTSOrders::MaxSources)
		{
			return false;
		}
		const bool bSharedPoint = Input.Type <= T::MoveSquadsPlanned || Input.UnitOrderKind == ERTSUnitOrderKind::RotateTowards
			|| Input.UnitOrderKind == ERTSUnitOrderKind::PatrolToLocation || Input.UnitOrderKind == ERTSUnitOrderKind::MarchToLocation;
		Order.Point = bSharedPoint ? Input.Location : FVector::ZeroVector;
		Order.Yaw = Input.Units[0].Rotation.Yaw;
		for (const auto& Unit : Input.Units)
		{
			if (Unit.Location.ContainsNaN() || Unit.Rotation.ContainsNaN() || not ResolveSource(Unit.Unit.Resolve(), Order.Sources.AddDefaulted_GetRef()))
			{
				return false;
			}
			if (not bSharedPoint)
			{
				Order.Point += Unit.Location / Input.Units.Num();
			}
		}
		return true;
	}
}

bool FRTSOrderResolver::Build(ARTSNetStateChannel* Stream, const FRTSPlayerCommand& Input, FRTSOrderIntent& Order)
{
	if (PDMergeOrders::IsWireOrder(Input.UnitOrderKind))
	{
		return PDMergeOrders::BuildWireIntent(*this, Stream, Input, Order);
	}
	const auto ResolveSource = [this, Stream](AActor* Actor, FRTSOrderAddress& Key)
	{
		return Stream ? Lookup(*Stream, Actor, Key) : FRTSResumeBindings::LocalLookup(*this, Actor, Key);
	};
	using T = ERTSPlayerCommandType;
	if (Input.UnitOrderKind == ERTSUnitOrderKind::ExitCargo && Input.Units.Num() == 1
		&& Cast<AApartmentGarrisonSelectable>(Input.Units[0].Unit.Resolve()))
	{
		TArray<ASquadController*> Squads;
		if (not FRTSGarrison::ExitRequest(Input.Units[0].Unit.Resolve(), Squads, Order))
		{
			return false;
		}
		for (auto* const Squad : Squads)
		{
			if (not ResolveSource(Squad, Order.Sources.AddDefaulted_GetRef()))
			{
				return false;
			}
		}
		return true;
	}
	Order.Type = Input.Type;
	Order.Kind = Input.UnitOrderKind;
	Order.Flags = Input.Flags & FRTSOrderCodec::AllowedFlags(Input.Type);
	Order.Point = Input.Location;
	Order.Yaw = Input.Rotation.Yaw;
	Order.Anchors = Input.OrderPath;
	if (Input.CustomType < 0 || Input.CustomType > MAX_uint8 || Input.Rotation.ContainsNaN() || Input.Location.ContainsNaN())
	{
		return false;
	}
	Order.Subtype = uint16(Input.CustomType);
	if (FRTSOrderCodec::ActorTarget(Order.Kind) || (Order.Type == T::SetRallyPoint && Order.Subtype))
	{
		if (not ResolveSource(Input.Target.Resolve(), Order.Target))
		{
			return false;
		}
	}
	if (Order.Type == T::ExecuteGlobalAbility)
	{
		const auto* const Ability = Cast<UGlobalAbility>(Input.SubObject.LocalObjectPointer.Get());
		if (IsValid(Ability))
		{
			Order.Subtype = uint16(Ability->GetAbilityType());
		}
		else if (not Order.Subtype)
		{
			return false;
		}
		if (Order.Flags & RTSPlayerCommandFlags::AbilityLine)
		{
			Order.Anchors.Add(Input.SecondLocation);
		}
		return true;
	}
	if (Order.Type == T::StartResearch)
	{
		return true;
	}
	if (Order.Type >= T::TrainerQueueAdd)
	{
		const bool bTarget = Order.Type == T::SellActor || Order.Type == T::SetTrenchModification || Order.Type >= T::StartBxpConstruction;
		auto* const Source = bTarget ? Input.Target.Resolve() : Input.SubObject.Owner.Resolve();
		return ResolveSource(Source, Order.Sources.AddDefaulted_GetRef()) && RTSOrderBuild::Action(Input, *Source, Order);
	}
	return RTSOrderBuild::Group(ResolveSource, Input, Order);
}
