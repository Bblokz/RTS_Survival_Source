#include "RTSOrderExecutor.h"
#include "../Garrison/RTSGarrison.h"
#include "RTSOrderRules.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "../Players/RTSControllerBinding.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowAbilityTypes/TowAbilityTypes.h"
#include "RTSOrderSession.h"
#include "../Start/RTSMatchStart.h"
#include "../Vision/RTSVisionBindings.h"
#include "RTSPlacementValidator.h"
#include "RTSOrderSale.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ResearchTechnologyAbilityComponent/ResearchTechnologyAbilityComp.h"
#include "RTS_Survival/CaptureMechanic/CaptureMechanicHelpers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Game/Players/Visibility/RTSHostVisibilitySubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/Scavenging/ScavengeObject/ScavengableObject.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrder.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeOrderNet.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"

namespace RTSOrderChecks
{
	using K = ERTSUnitOrderKind;
	using T = ERTSPlayerCommandType;
	using A = EAbilityID;
	using E = ECommandQueueError;

	struct FDispatch
	{
		AActor* Source = nullptr;
		uint8 Owner = 0;
		uint8 Viewer = 0;
		K Kind = K::None;
	};
	static thread_local FDispatch Active;

	bool Live(const AActor* Actor)
	{
		if (not IsValid(Actor) || Actor->IsActorBeingDestroyed() || FRTSNetRole::GetIsLingeringDeadPawn(Actor))
		{
			return false;
		}
		const auto* const Health = Actor->FindComponentByClass<UHealthComponent>();
		return not Health || Health->GetCurrentHealth() > 0;
	}

	bool Visible(AActor* Target, const int32 Owner)
	{
		return Live(Target) && Owner >= RTSVision::Host && Owner <= RTSVision::Guest
			&& FRTSVisionBindings::CanOrder(*Target, uint8(Owner));
	}

	bool CanEnter(AActor& Source, AActor& Target)
	{
		const auto* const Cargo = Target.FindComponentByClass<UCargo>();
		const auto* const Squad = Cast<ASquadController>(&Source);
		return Cargo && Squad && Cargo->GetIsEnabledAndVacant() && Cargo->GetCanFitSquadPure(Squad);
	}

	bool IsDeployedAirfield(const AActor& Target)
	{
		const auto* const Base = Cast<ANomadicVehicle>(&Target);
		return Base && Base->GetNomadicStatus() == ENomadStatus::Building && IsValid(Base->GetAircraftOwnerComp());
	}

	/** @return Whether the queue entries of this order name the target the order was given. */
	bool NamesOrderTarget(const K Kind)
	{
		// A new home is taken at once; what is queued is the flight back, which names no target.
		return FRTSOrderCodec::ActorTarget(Kind) && Kind != K::ChangeHomeAirfield;
	}

	A Card(const FRTSOrderIntent& Order)
	{
		switch (Order.Kind)
		{
		case K::None:
			return A::IdMove;
		case K::AttackGround:
			return A::IdAttack;
		case K::ReturnCargo:
		case K::ReturnCargoToDropOff:
			return A::IdHarvestResource;
		case K::ChangeHomeAirfield:
			// An aircraft that lost its home has no return ability left, and is the one that needs a new home most.
			return A::IdMove;
		case K::MarchToLocation:
			return A::IdPatrol;
		default:
			return FRTSOrderCodec::Ability(Order.Kind);
		}
	}
}

bool FRTSOrderExecutor::ValidTarget(AActor& Source, AActor* Target, const ERTSUnitOrderKind Kind, const int32 OwnerId, const int32 ViewerId)
{
	using namespace RTSOrderChecks;
	if (not Visible(Target, ViewerId == INDEX_NONE ? OwnerId : ViewerId) || &Source == Target || Source.GetWorld() != Target->GetWorld())
	{
		return false;
	}
	if (Kind == K::PDMerge)
	{
		const int32 Driver = ViewerId == INDEX_NONE ? OwnerId : ViewerId;
		return Live(&Source) && Source.IsA<ASquadController>() && PDMergeOrders::IsGiftHost(Target)
			&& FRTSOrderResolver::Owner(Source) == OwnerId && FRTSOrderResolver::Owner(*Target) == OwnerId
			&& Visible(&Source, Driver)
			&& PDMergeOrders::HasOrderControl(URTSPlayerStatesSubsystem::Match(Source.GetWorld()), uint8(Driver), OwnerId);
	}
	const bool bAlly = FRTSPlayers::IsActorAlliedToPlayer(Target, OwnerId);
	const bool bHostile = FRTSPlayers::IsActorHostileToPlayer(Target, OwnerId);
	switch (Kind)
	{
	case K::AttackActor:
		return bHostile && Target->FindComponentByClass<UHealthComponent>();
	case K::RepairActor:
		return bAlly && Target->FindComponentByClass<UHealthComponent>();
	case K::HealTarget:
		return bAlly && Target->IsA<ASquadController>();
	case K::HarvestResource:
		return Target->IsA<ACPPResourceMaster>();
	case K::ScavengeObject:
		return Target->IsA<AScavengeableObject>() && CastChecked<AScavengeableObject>(Target)->GetCanScavenge();
	case K::PickupItem:
		return Target->IsA<AItemsMaster>();
	case K::CaptureActor:
		return not bAlly && FCaptureMechanicHelpers::GetValidCaptureInterface(Target)
			&& Cast<ICommands>(&Source) && Cast<ICommands>(&Source)->GetCanCaptureUnits();
	case K::EnterCargo:
		return CanEnter(Source, *Target) && RTSOrderRules::CargoAccess(bHostile, Target->FindComponentByClass<UCargo>()->HasHostileOccupant(OwnerId));
	case K::ManAbandonedTeamWeapon:
		return Source.IsA<ASquadController>() && Target->IsA<ATeamWeapon>()
			&& FAbilityHelpers::GetCanSquadRemanAbandonedTeamWeapon(Cast<ASquadController>(&Source), Cast<ATeamWeapon>(Target));
	case K::TowActor:
		return TowAllowed(Source, Target, uint8(Target->IsA<ATeamWeapon>()
			? ETowedActorTarget::TowTeamWeapon : ETowedActorTarget::TowVehicle));
	case K::ReturnCargoToDropOff:
		return FRTSOrderResolver::Owner(*Target) == OwnerId && Target->FindComponentByClass<UResourceDropOff>();
	case K::ChangeHomeAirfield:
		return Source.IsA<AAircraftMaster>() && FRTSOrderResolver::Owner(*Target) == OwnerId && IsDeployedAirfield(*Target);
	default:
		return false;
	}
}

void FRTSOrderExecutor::Stamp(AActor* Source, FQueueCommand& Entry)
{
	const auto& Active = RTSOrderChecks::Active;
	if (Source && Source == Active.Source)
	{
		Entry.OrderSeat = Active.Owner;
		Entry.OrderViewer = Active.Viewer;
		Entry.OrderKind = uint8(Active.Kind);
	}
}

bool FRTSOrderExecutor::StillAllowed(AActor* Source, const FQueueCommand& Entry)
{
	if (not Entry.OrderSeat)
	{
		return true;
	}
	const auto Kind = ERTSUnitOrderKind(Entry.OrderKind);
	if (Kind == ERTSUnitOrderKind::PDMerge)
	{
		return RTSOrderChecks::Live(Source) && RTSOrderChecks::Live(Entry.TargetActor.Get())
			&& PDMergeOrders::CanStartAcceptedMerge(Source, Entry);
	}
	return RTSOrderChecks::Live(Source) && (Kind != ERTSUnitOrderKind::ConvertToVehicle || PackAllowed(Source)) && FRTSOrderResolver::Owner(*Source) == Entry.OrderSeat
		&& (not RTSOrderChecks::NamesOrderTarget(Kind) || ValidTarget(*Source, Entry.TargetActor.Get(), Kind, Entry.OrderSeat, Entry.OrderViewer));
}

void FRTSOrderExecutor::Execute(UWorld& World, const FRTSOrderResolver& Resolver, const uint8 Driver, FRTSOrderWork& Work)
{
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(&World);
	uint8 Focus = Driver;
	const auto* const Start = FRTSMatchStart::Find(&World);
	if (Start && Start->Resume && Start->bHost
		&& Driver == FRTSMatchSlots::Host && Start->Resume->Host.Phase == ERTSReturnPhase::Delegated)
	{
		uint8 Requested = Driver;
		if (Start->Resume->FocusByRequest.RemoveAndCopyValue(Work.Id, Requested)
			&& Work.Intent.Sources.IsEmpty() && Slots && Slots->Controls(Driver, Requested))
		{
			Focus = Requested;
		}
	}
	auto& Result = Work.Result;
	Result.Reason = ERTSOrderReason::Unavailable;
	if (Work.Intent.Kind > ERTSUnitOrderKind::PDGift)
	{
		return;
	}
	const bool bHeld = Start ? Start->CoopBlocked() || Start->HeldByPause() : World.IsPaused();
	if (bHeld || not Slots || FRTSNetRole::GetIsConnectedClient(&World) || not Slots->Controls(Driver, Driver))
	{
		return;
	}
	int32 OwnerId = INDEX_NONE;
	for (const auto& Key : Work.Intent.Sources)
	{
		auto* const Actor = Resolver.Resolve(Key);
		if (not RTSOrderChecks::Live(Actor) || Actor->GetWorld() != &World)
		{
			Result.Reason = ERTSOrderReason::Stale;
			return;
		}
		const int32 Current = Resolver.Owner(*Actor);
		if (not Slots->Controls(Driver, Current) || (OwnerId != INDEX_NONE && Current != OwnerId))
		{
			Result.Reason = ERTSOrderReason::Foreign;
			return;
		}
		OwnerId = Current;
	}
	bool bAdmitted = Start && Start->Owner;
#if RTS_WITH_MAP_TESTS
	// A spectator can only return a single exact request scripted by this host.
	if (Driver == FRTSMatchSlots::Guest && Start && Start->Orders && not bAdmitted)
	{
		bAdmitted = Start->Orders->ConsumeFixture(Work.Intent);
	}
#endif
	if (Driver == FRTSMatchSlots::Guest && not bAdmitted)
	{
		return;
	}
	const uint8 Issuer = uint8(OwnerId == INDEX_NONE ? Focus : OwnerId);
	if (Start && Start->CustomCoop && Start->CustomCoop->GetIsOut(Issuer))
	{
		return;
	}
	FRTSOrderExecutor Executor{World, Resolver, Work.Intent, Issuer, Driver, FRTSPlayerCommand()};
	if (Executor.Build())
	{
		if (Driver == FRTSMatchSlots::Guest && Work.Intent.Kind == ERTSUnitOrderKind::PDMerge
			&& (not Start || not PDMergeOrders::BindGuestMergeRequest(Executor, Start->Slots.Generation, Work.Id, Start->Resume.Get())))
		{
			Result.Reason = ERTSOrderReason::Stale;
			return;
		}
		Executor.Run(Result);
	}
	else if (Work.Intent.Type <= ERTSPlayerCommandType::MoveSquadsPlanned && Work.Intent.Subtype == FRTSGarrison::WindowMove)
	{
		Result.Reason = ERTSOrderReason::Placement;
	}
	else
	{
		Result.Reason = Executor.Refusal;
	}
}

bool FRTSOrderExecutor::Build()
{
	using namespace RTSOrderChecks;
	Command.IssuingPlayer = Owner;
	Command.OwningPlayer = Owner;
	Command.Type = Order.Type;
	Command.UnitOrderKind = Order.Kind;
	Command.AbilityId = FRTSOrderCodec::Ability(Order.Kind);
	Command.CustomType = Order.Subtype;
	Command.Flags = Order.Flags;
	Command.Location = Order.Point;
	if (PDMergeOrders::IsWireOrder(Order.Kind))
	{
		return PDMergeOrders::BuildResolvedOrder(*this);
	}
	if (Order.Kind == K::RetreatToLocation)
	{
		auto* const Home = FRTSControllerBinding::Headquarters(&World, Owner);
		if (not IsValid(Home) || not RTSOrderRules::HasHome(Owner, Resolver.Owner(*Home), Home->IsUnitAlive()))
		{
			return false;
		}
		constexpr float ProjectionScale = 2.f;
		bool bProjected = false;
		Command.Location = RTSFunctionLibrary::GetLocationProjected(&World, Home->GetActorLocation(), true, bProjected, ProjectionScale);
		if (not bProjected)
		{
			return false;
		}
	}
	Command.Rotation = FRotator(0, Order.Yaw, 0);
	const bool bApartment = Order.Type <= T::MoveSquadsPlanned && Order.Subtype == FRTSGarrison::WindowMove;
	// Only squads take the stairs of a ruin.
	const auto PlaceOnGround = Order.Type == T::MoveSquadsPlanned
		? &FRTSPlacementValidator::GroundOrRuinFloor
		: &FRTSPlacementValidator::Ground;
	if (not bApartment && FRTSOrderCodec::HasPoint(Order) && Order.Type != T::ExecuteGlobalAbility
		&& Order.Kind != K::RotateTowards && Order.Type != T::StartBxpConstruction
		&& not PlaceOnGround(World, Command.Location))
	{
		return false;
	}
	if (Order.Target.Address.Id)
	{
		Command.Target.Actor = Resolver.Resolve(Order.Target);
		if (Order.Kind == K::TowActor)
		{
			const auto Derived = Cast<ATeamWeapon>(Command.Target.Resolve()) ? ETowedActorTarget::TowTeamWeapon : ETowedActorTarget::TowVehicle;
			if (Order.Subtype != uint8(Derived))
			{
				return false;
			}
			Command.CustomType = int32(Derived);
		}
		if (not Visible(Command.Target.Resolve(), Viewer))
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS_ORDER target refused viewer=%u type=%u kind=%u target=%s"), Viewer,
				uint32(Order.Type), uint32(Order.Kind), *GetNameSafe(Command.Target.Resolve()));
			return false;
		}
	}
	if (Order.Type >= T::TrainerQueueAdd)
	{
		return BuildAction(Order.Sources.IsEmpty() ? nullptr : Resolver.Resolve(Order.Sources[0]));
	}
	for (const auto& Key : Order.Sources)
	{
		auto& Unit = Command.Units.AddDefaulted_GetRef();
		Unit.Unit.Actor = Resolver.Resolve(Key);
		Unit.Location = Command.Location;
		Unit.Rotation = Command.Rotation;
		if (Order.Kind == K::RotateTowards && Unit.Unit.Resolve())
		{
			Unit.Rotation = RTSOrderRules::Facing(Unit.Unit.Resolve()->GetActorLocation(), Order);
		}
	}
	if (bApartment)
	{
		return FRTSGarrison::Plan(World, Order, Command);
	}
	if (Order.Type <= T::MoveSquadsPlanned && not Order.Anchors.IsEmpty())
	{
		FVector Anchor = Order.Anchors[0];
		if (not FRTSPlacementValidator::Ground(World, Anchor))
		{
			return false;
		}
	}
	if (Order.Type == T::MoveSquadsPlanned)
	{
		return PlanSquads();
	}
	if (RTSOrderRules::UsesPlanner(Order))
	{
		return PlanMovement();
	}
	if (Order.Kind == K::FieldConstruction || Order.Kind == K::CreateBuildingAtLocation)
	{
		return Command.Units.Num() == 1 && FRTSPlacementValidator::Static(World, Command, Refusal);
	}
	return true;
}

bool FRTSOrderExecutor::PrepareResearch(AActor& Actor)
{
	TInlineComponentArray<UResearchTechnologyAbilityComp*> Components(&Actor);
	for (const auto* const Component : Components)
	{
		if (IsValid(Component) && uint8(Component->GetTechnology()) == Order.Subtype)
		{
			Command.RequiredTechnologies = Component->GetRequiredTechnologiesForCurrentTechnology();
			const auto* const Tech = FRTSPlayerStates::GetTechManagerOfPlayer(&World, Owner);
			return Tech && not Tech->GetIsTechnologyResearchedOrPending(Component->GetTechnology())
				&& Tech->HasAllRequiredTechnologies(Command.RequiredTechnologies);
		}
	}
	return false;
}

ECommandQueueError FRTSOrderExecutor::Preflight(AActor* Actor)
{
	using namespace RTSOrderChecks;
	auto* const Commands = Cast<ICommands>(Actor);
	if (not Live(Actor) || Resolver.Owner(*Actor) != Owner)
	{
		return E::CommandDataInvalid;
	}
	if (Order.Type == T::SetAggroStance || Order.Type == T::SetTargetPreference)
	{
		return E::NoError;
	}
	if (not Commands)
	{
		return E::CommandDataInvalid;
	}
	if (PDMergeOrders::IsWireOrder(Order.Kind))
	{
		return E::NoError;
	}
	auto* const Data = Commands->GetIsValidCommandData();
	if (not IsValid(Data) || not Data->bM_IsCommandQueueEnabled)
	{
		return E::QueueInactive;
	}
	if (Order.Type == T::SetUnitToIdle)
	{
		const auto* Truck = Cast<ANomadicVehicle>(Actor);
		const auto ActiveAbility = Commands->GetCurrentActiveCommand();
		return Truck && RTSOrderRules::CanCancel(ActiveAbility, Commands->GetMustFinishActiveCommandBeforeNewOrder(), Truck->GetIsBeingSold())
			? E::NoError : E::AbilityNotAllowed;
	}
	if (Order.Type == T::SetResourceConversionEnabled)
	{
		const auto Conversion = Command.HasFlag(RTSPlayerCommandFlags::Enable) ? A::IdEnableResourceConversion : A::IdDisableResourceConversion;
		return Data->GetAbilityEntryOfCustomType(Conversion, Order.Subtype) ? E::NoError : E::AbilityNotAllowed;
	}
	if (not Commands->CanExecuteWhilePerched(Card(Order)))
	{
		return E::AbilityNotAllowed;
	}
	if (Order.Kind == K::StopCommand)
	{
		return E::NoError;
	}
	if (not Command.HasFlag(RTSPlayerCommandFlags::ResetQueue) && Data->GetCanAddAnythingNewToQueue() != E::NoError)
	{
		return Data->GetCanAddAnythingNewToQueue();
	}
	return CheckAbility(*Actor, *Commands, *Data);
}

ECommandQueueError FRTSOrderExecutor::CheckAbility(AActor& Unit, ICommands& Interface, UCommandData& Queue)
{
	using namespace RTSOrderChecks;
	auto* const Actor = &Unit;
	auto* const Commands = &Interface;
	auto* const Data = &Queue;
	const auto AbilityId = Card(Order);
	const auto* const Entry = FRTSOrderCodec::HasSubtype(Order.Kind)
		? Data->GetAbilityEntryOfCustomType(AbilityId, Order.Subtype) : Data->GetAbilityEntry(AbilityId);
	if ((not Entry && Data->IsAbilityRequiredOnCommandCard(AbilityId)) || (Order.Kind == K::ResearchTechnology && not PrepareResearch(*Actor))
		|| (Order.Kind == K::ActivateShield && not Data->GetCanQueuedShieldActivationExecute())
		|| (Order.Kind == K::ConvertToVehicle && (not Entry || not PackAllowed(Actor))))
	{
		return E::AbilityNotAllowed;
	}
	if (Entry && Entry->CooldownRemaining > 0)
	{
		return E::AbilityOnCooldown;
	}
	// Facing and formation choices are movement inputs, not command-card variants.
	const auto Cost = Commands->GetAbilityCosts(AbilityId, FRTSOrderCodec::HasSubtype(Order.Kind) ? Order.Subtype : 0);
	const auto* const Funds = FRTSPlayerStates::GetResourceManagerOfPlayer(&World, Owner);
	if (not Cost.IsEmpty() && (not Funds || Funds->GetCanPayForCost(Cost.ResourceCosts) != EPlayerError::Error_None))
	{
		return E::AbilityNotAllowed;
	}
	return E::NoError;
}

void FRTSOrderExecutor::Units(FRTSPlayerCommandResult& Result)
{
	using namespace RTSOrderChecks;
	const bool bTarget = FRTSOrderCodec::ActorTarget(Order.Kind);
	for (int32 Index = 0; Index < Command.Units.Num(); ++Index)
	{
		auto* const Actor = Resolver.Resolve(Order.Sources[Index]);
		auto Error = Preflight(Actor);
		if (Error == E::NoError && bTarget && not ValidTarget(*Actor, Resolver.Resolve(Order.Target), Order.Kind, Owner, Viewer))
		{
			Error = E::AbilityNotAllowed;
		}
		if (Error != E::NoError)
		{
			Result.PerUnit.Add(Error);
			continue;
		}
		FRTSPlayerCommand Single;
		Single.IssuingPlayer = Owner;
		Single.Type = Command.Type;
		Single.UnitOrderKind = Command.UnitOrderKind;
		Single.CustomType = Command.CustomType;
		Single.Target = Command.Target;
		Single.Flags = Command.Flags;
		Single.RequiredTechnologies = Command.RequiredTechnologies;
		if (PDMergeOrders::IsWireOrder(Order.Kind))
		{
			PDMergeOrders::CopyResolvedPayload(Command, Single);
		}
		auto& Slice = Single.Units.Add_GetRef(Command.Units[Index]);
		if (Slice.NumSoldierDestinations > 0)
		{
			if (not Command.SoldierDestinations.IsValidIndex(Slice.FirstSoldierDestination)
				|| Slice.NumSoldierDestinations > Command.SoldierDestinations.Num() - Slice.FirstSoldierDestination)
			{
				Result.PerUnit.Add(E::CommandDataInvalid);
				continue;
			}
			Single.SoldierDestinations.Append(Command.SoldierDestinations.GetData() + Slice.FirstSoldierDestination, Slice.NumSoldierDestinations);
			Slice.FirstSoldierDestination = 0;
		}
		FRTSPlayerCommandResult UnitResult;
		TGuardValue<FDispatch> Guard(Active, FDispatch{Actor, Owner, Viewer, Order.Kind});
		FRTSPlayerCommandRouter::ExecuteResolved(Single, UnitResult);
		Result.PerUnit.Add(UnitResult.PerUnit.Num() == 1 ? UnitResult.PerUnit[0] : E::CommandDataInvalid);
		Result.NumAccepted += UnitResult.NumAccepted;
	}
}

void FRTSOrderExecutor::CancelPaidExpansion(FRTSPlayerCommandResult& Effect)
{
	const auto* const Building = Cast<ABuildingExpansion>(Command.Target.Resolve());
	if (not IsValid(Building) || not Building->GetIsUnfinishedPaidConstruction())
	{
		return;
	}
	// Copy before teardown. Refund delegates may re-enter the owner or destroy the expansion.
	const auto Paid = Building->GetPaidConstructionCost();
	Command.SetFlag(RTSPlayerCommandFlags::Refund, false);
	FRTSPlayerCommandRouter::ExecuteResolved(Command, Effect);
	Command.SetFlag(RTSPlayerCommandFlags::Refund, true);
	Effect.bActionResult = Effect.bActionResult && FRTSPlacementValidator::Committed(Command);
	auto* const Funds = Cast<UPlayerResourceManager>(Command.SecondSubObject.LocalObjectPointer.Get());
	if (Effect.bActionResult && IsValid(Funds))
	{
		Funds->RefundCosts(Paid);
	}
}

void FRTSOrderExecutor::Run(FRTSOrderReceipt& Result)
{
	FRTSPlayerCommandResult Effect;
	if (not Command.Units.IsEmpty())
	{
		Units(Effect);
	}
	else if (Order.Type == ERTSPlayerCommandType::CancelBxpConstruction && Command.HasFlag(RTSPlayerCommandFlags::Refund))
	{
		CancelPaidExpansion(Effect);
	}
	else if (Order.Type == ERTSPlayerCommandType::ExecuteGlobalAbility)
	{
		Effect.bActionResult = Activate();
	}
	else
	{
		TGuardValue<AActor*> SaleGuard(FRTSOrderSale::Verified, Order.Type == ERTSPlayerCommandType::SellActor
			? Command.Target.Resolve() : nullptr);
		FRTSPlayerCommandRouter::ExecuteResolved(Command, Effect);
	}
	if (Order.Type == ERTSPlayerCommandType::TrainerQueueAdd)
	{
		Effect.bActionResult = Effect.bActionResult && TrainingAccepted();
	}
	if (Effect.bActionResult)
	{
		Effect.bActionResult = FRTSPlacementValidator::Committed(Command);
	}
	Result.Accepted = uint16(Effect.NumAccepted + uint32(Effect.bActionResult));
	for (const auto Error : Effect.PerUnit)
	{
		Result.Errors.Add(uint8(Error));
	}
	Result.Reason = Result.Status() == ERTSOrderStatus::Accepted ? ERTSOrderReason::None : ERTSOrderReason::Queue;
	if (Result.Accepted)
	{
		Reservation.Commit();
	}
	else
	{
		Reservation.Revert();
	}
	// Merge and Gift follow ordinary queue receipts even though their ordinals follow placement.
	if (not PDMergeOrders::IsWireOrder(Order.Kind))
	{
		FRTSPlacementValidator::Finish(Command, Result);
	}
	FRTSPlayerCommandRouter::LogResolved(&World, Command, Effect);
}
