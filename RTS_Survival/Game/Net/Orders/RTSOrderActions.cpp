#include "../Start/RTSMatchStart.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/DamageType.h"
#include "RTS_Survival/Game/Coop/Contracts/CoopMatchContext.h"
#include "RTSOrderExecutor.h"
#include "RTSOrderRules.h"
#include "../Lobby/RTSLobbyService.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/Missions/TrainingRestriction/MissionTrainingRestrictionSubsystem.h"
#include "RTSPlacementValidator.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/TrenchModificationTypes.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Game/Net/Players/RTSSeatAuthority.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/SpiesInfiltration/GA_SpiesInfiltration.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Requirement/RTSRequirement.h"
#include "RTS_Survival/TechTree/TechItem/TechItem.h"
#include "RTS_Survival/TechTree/TechTreeBaseWidget/TechTree.h"
#include "RTS_Survival/Units/Variants/UnitVariantPrices.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace RTSOrderActions
{
	using T = ERTSPlayerCommandType;
	using B = EBuildingExpansionType;

	int32 QueueSize(const UTrainerComponent* Trainer, const FTrainingOption& Option)
	{
		if (not IsValid(Trainer))
		{
			return INDEX_NONE;
		}
		int32 ActiveIndex = INDEX_NONE;
		int32 Remaining = 0;
		bool bPaused = false;
		const auto Counts = Trainer->GetCurrentTrainingQueueState(ActiveIndex, Remaining, bPaused);
		return Counts.Contains(Option) ? Counts.FindRef(Option) : INDEX_NONE;
	}

	TMap<ERTSResourceType, int32> BasePrice(const ACPPGameState& State, const uint8 Owner, const FTrainingOption& Option)
	{
		const auto Subtype = Option.SubtypeValue;
		switch (Option.UnitType)
		{
		case EAllUnitType::UNType_Squad:
			return State.GetSquadDataOfPlayer(Owner, ESquadSubtype(Subtype)).Cost.ResourceCosts;
		case EAllUnitType::UNType_Tank:
		case EAllUnitType::UNType_Harvester:
			return State.GetTankDataOfPlayer(Owner, ETankSubtype(Subtype)).Cost.ResourceCosts;
		case EAllUnitType::UNType_Nomadic:
			return State.GetNomadicDataOfPlayer(Owner, ENomadicSubtype(Subtype)).Cost.ResourceCosts;
		case EAllUnitType::UNType_Aircraft:
			return State.GetAircraftDataOfPlayer(EAircraftSubtype(Subtype), Owner).Cost.ResourceCosts;
		case EAllUnitType::UNType_BuildingExpansion:
			return State.GetBxpDataOfPlayer(Owner, B(Subtype), nullptr).Cost.ResourceCosts;
		default:
			return {};
		}
	}

	TMap<ERTSResourceType, int32> Price(const ACPPGameState& State, const uint8 Owner, const FTrainingOption& Option)
	{
		TMap<ERTSResourceType, int32> Costs = BasePrice(State, Owner, Option);
		// Squads and vehicles only, the types the training menu prices per version.
		if (Option.UnitType != EAllUnitType::UNType_BuildingExpansion)
		{
			UnitVariantPrices::ApplyEquipped(&State, Owner, Option, Costs);
		}
		return Costs;
	}

	bool Weapon(AActor& Actor, const FRTSOrderIntent& Order, FRTSPlayerCommand& Command)
	{
		const auto Slots = FRTSOrderResolver::Weapons(Actor);
		auto* const State = Slots.IsValidIndex(Order.Component) ? Slots[Order.Component] : nullptr;
		if (not IsValid(State) || uint32(State->GetRawWeaponData().WeaponName) != Order.Option
			|| not State->GetRawWeaponData().ShellTypes.Contains(EWeaponShellType(Order.Subtype)))
		{
			return false;
		}
		Command.SubObject.LocalObjectPointer = State;
		Command.WeaponName = Order.Option;
		return true;
	}

	bool Modification(ARTSFieldTrench& Trench, FRTSPlayerCommand& Command)
	{
		const auto Type = B(Command.CustomType);
		const auto* const Definition = TrenchModifications::FindDefinition(Type);
		const auto* const State = Trench.GetWorld()->GetGameState<ACPPGameState>();
		if (not Definition || Definition->Kit != Trench.GetKit() || not TrenchModifications::GetPlayerTypes().Contains(Type)
			|| not State || not Trench.GetCanAddModification(Command.PieceIndex, Command.Location))
		{
			return false;
		}
		Command.ResourceCosts = State->GetBxpDataOfPlayer(Command.IssuingPlayer, Type, nullptr).Cost.ResourceCosts;
		auto* const Funds = FRTSPlayerStates::GetResourceManagerOfPlayer(&Trench, Command.IssuingPlayer);
		Command.SubObject.LocalObjectPointer = Funds;
		return Funds && FRTSPlacementValidator::ValidCost(Command.ResourceCosts, 1)
			&& Funds->GetCanPayForCost(Command.ResourceCosts) == EPlayerError::Error_None;
	}
}

bool FRTSOrderExecutor::BuildAction(AActor* Actor)
{
	using namespace RTSOrderActions;
	if (Order.Type == T::ExecuteGlobalAbility)
	{
		return Ability();
	}
	if (Order.Type == T::StartResearch)
	{
		return Research();
	}
	if (not IsValid(Actor))
	{
		return false;
	}
	Command.SubObject.Owner.Actor = Actor;
	if (Order.Type == T::SetWeaponShellType)
	{
		return Weapon(*Actor, Order, Command);
	}
	if (Order.Type >= T::StartBxpConstruction)
	{
		return FRTSPlacementValidator::Expansion(*Actor, Order, Command, Reservation);
	}
	if (Order.Type != T::SellActor && Order.Type != T::SetTrenchModification)
	{
		return BuildTrainer(*Actor);
	}
	Command.Target.Actor = Actor;
	auto* const Trench = Cast<ARTSFieldTrench>(Actor);
	if (not Trench)
	{
		return Order.Type == T::SellActor && not Order.Option;
	}
	if (not Trench->GetPieces().IsValidIndex(Order.Option))
	{
		return false;
	}
	Command.PieceIndex = Order.Option;
	if (Order.Type == T::SellActor)
	{
		Command.SubObject.LocalObjectPointer = Trench->GetPieces()[Order.Option].Component.Get();
		return Command.SubObject.LocalObjectPointer.Get() != nullptr;
	}
	return Order.Revision == Order.Sources[0].Capability && Modification(*Trench, Command);
}

bool FRTSOrderExecutor::BuildTrainer(AActor& Actor)
{
	using namespace RTSOrderActions;
	const auto Slots = Resolver.Trainers(Actor);
	auto* const Trainer = Slots.IsValidIndex(Order.Component) ? Slots[Order.Component] : nullptr;
	const auto* const State = World.GetGameState<ACPPGameState>();
	const auto* const Seat = ARTSSeatAuthority::Find(&World);
	if (not IsValid(Trainer) || not State || not Seat || not Trainer->GetIsAbleToTrain())
	{
		return false;
	}
	Command.SubObject.LocalObjectPointer = Trainer;
	if (Order.Type == T::SetRallyPoint)
	{
		return Trainer->GetUsesRallyPoint() && (not Order.Subtype ||
			RallyAllowed(Actor, Command.Target.Resolve(), uint8(Order.Subtype), false));
	}
	const auto Options = Trainer->GetTrainingOptions();
	const bool bLine = Order.Type == T::StartFieldTrench || Order.Type == T::StartBarrierLine;
	const auto LineType = Order.Type == T::StartFieldTrench ? B::BTX_GerFieldTrench
		: Order.Subtype ? B::BTX_GerHedgehogLine : B::BTX_GerBarbedWireLine;
	const int32 Index = bLine ? Options.IndexOfByKey(FTrainingOption(EAllUnitType::UNType_BuildingExpansion, uint8(LineType))) : Order.Option;
	if (not Options.IsValidIndex(Index) || Options[Index].IsNone())
	{
		return false;
	}
	Command.TrainingOption = Options[Index];
	const int32 Existing = bLine ? 0 : QueueSize(Trainer, Command.TrainingOption);
	if (Order.Type == T::TrainerQueueRemoveLast)
	{
		return Existing > 0 && Trainer->GetIsOptionOnHold(Command.TrainingOption);
	}
	if (Order.Type == T::TrainerSetOptionOnHold)
	{
		return Existing > 0 && Trainer->GetIsOptionOnHold(Command.TrainingOption) != Command.HasFlag(RTSPlayerCommandFlags::Enable);
	}
	if ((not bLine && (Existing < 0 || not FRTSOwnerView::CanAppend(*Trainer))) || not IsValid(Seat->Training))
	{
		return false;
	}
	return BuildPurchase(*Trainer, *State, *Seat, Index, Existing, bLine);
}

bool FRTSOrderExecutor::BuildPurchase(UTrainerComponent& Producer, const ACPPGameState& Catalogue,
	const ARTSSeatAuthority& Authority, const int32 Index, const int32 Existing, const bool bLine)
{
	using namespace RTSOrderActions;
	auto* const Trainer = &Producer;
	const auto* const State = &Catalogue;
	const auto* Restrictions = World.GetSubsystem<UMissionTrainingRestrictionSubsystem>();
	if (Restrictions && not Restrictions->GetIsOptionAllowed(Command.TrainingOption))
	{
		return false;
	}
	const auto* const Row = Authority.Training->M_TrainingOptionsMap.Find(Command.TrainingOption);
	if (not Row || (not bLine && (Row->TrainingTime <= 0 || Trainer->GetIsOptionOnHold(Command.TrainingOption))))
	{
		return false;
	}
	URTSRequirement* const Requirement = Row->RTSRequirement;
	auto& Item = Command.TrainingItem;
	Item.ItemID = Command.TrainingOption;
	Item.TotalTrainingTime = Item.RemainingTrainingTime = int32(Row->TrainingTime);
	Item.WidgetIndex = Index;
	Item.TotalResourceCosts = Item.RemainingResourceCosts = Price(*State, Owner, Item.ItemID);
	if (not FRTSPlacementValidator::ValidCost(Item.TotalResourceCosts, 1)
		|| (IsValid(Requirement) && not Requirement->CheckIsRequirementMet(Trainer, false)))
	{
		return false;
	}
	if (bLine)
	{
		Command.ResourceCosts = Item.TotalResourceCosts;
		return FRTSPlacementValidator::Line(World, Order, Command);
	}
	if (Order.Type == T::TrainerQueueFieldDefense)
	{
		Command.SecondSubObject.LocalObjectPointer = Requirement;
		return Trainer->GetCanPlanFieldDefense() && Item.ItemID.UnitType == EAllUnitType::UNType_BuildingExpansion
			&& Item.ItemID.SubtypeValue == Order.Subtype && FRTSPlacementValidator::Static(World, Command, Refusal);
	}
	if (Item.ItemID.UnitType == EAllUnitType::UNType_BuildingExpansion)
	{
		return false;
	}
	TrainingCount = Existing;
	if (not IsValid(Requirement))
	{
		Item.RequirementKey = INDEX_NONE;
		return true;
	}
	Item.RequirementKey = Trainer->RegisterRequirementSnapshot(DuplicateObject<URTSRequirement>(Requirement, Trainer));
	if (Item.RequirementKey == INDEX_NONE)
	{
		return false;
	}
	Reservation.Acquire([Weak = TWeakObjectPtr<UTrainerComponent>(Trainer), Key = Item.RequirementKey]()
	{
		if (auto* const Live = Weak.Get())
		{
			Live->UnregisterRequirementSnapshot(Key);
		}
	});
	return true;
}

bool FRTSOrderExecutor::TrainingAccepted() const
{
	// Confirm the accepted job changed this exact trainer and option.
	auto* const Trainer = Cast<UTrainerComponent>(Command.SubObject.LocalObjectPointer.Get());
	return TrainingCount >= 0 && RTSOrderActions::QueueSize(Trainer, Command.TrainingOption) == TrainingCount + 1;
}

bool FRTSOrderExecutor::Research()
{
	auto* const Manager = FRTSPlayerStates::GetTechManagerOfPlayer(&World, Owner);
	const auto Technology = ETechnology(Order.Subtype);
	if (not IsValid(Manager) || Technology == ETechnology::Tech_NONE || Manager->GetIsTechnologyResearchedOrPending(Technology))
	{
		return false;
	}
	// The authored tree is the canonical price table. Do not construct UI on the authority seat.
	// The three German co-op loadouts share the host's configured tree. Filter it by the
	// frozen seat and the effects actually registered for this game, never by loaded classes.
	const auto* Setup = URTSLobbyService::Frozen(&World);
	auto* HostController = FRTSPlayerStates::GetControllerOfPlayer(&World, FRTSMatchSlots::Host);
	auto* UI = IsValid(HostController) ? HostController->GetMainMenuUI() : nullptr;
	const auto* const Slots = URTSPlayerStatesSubsystem::Match(&World);
	const auto* const SeatChoice = Slots ? Slots->Find(Owner) : nullptr;
	if (not Setup || not SeatChoice || not IsValid(UI) || not RTSOrderRules::AllowResearch(
		Setup->Row(Owner).Choices.Legal(), not HostController->GetTechnologyEffectsMap().FindRef(Technology).IsNull(),
		SeatChoice->Faction == Setup->Row(Owner).Choices.Faction))
	{
		return false;
	}
	auto* Tree = Cast<UWidgetBlueprintGeneratedClass>(UI->TechTreeClass.LoadSynchronous());
	if (not Tree || not Tree->GetWidgetTreeArchetype())
	{
		return false;
	}
	const UTechItem* Match = nullptr;
	TArray<UWidget*> Widgets;
	Tree->GetWidgetTreeArchetype()->GetAllWidgets(Widgets);
	for (const auto* Widget : Widgets)
	{
		const auto* Item = Cast<UTechItem>(Widget);
		if (not Item || Item->Technology != Technology)
		{
			continue;
		}
		if (Match)
		{
			return false;
		}
		Match = Item;
	}
	if (not Match)
	{
		return false;
	}
	for (const auto& Required : Match->Requirements)
	{
		if (not IsValid(Required) || not Manager->HasTechResearched(Required->Technology))
		{
			return false;
		}
	}
	Command.SubObject.LocalObjectPointer = Manager;
	Command.Duration = Match->TechCost.M_TechTime;
	Command.ResourceCosts = Match->TechCost.M_ResourceCostsMap;
	return FMath::IsFinite(Command.Duration) && Command.Duration > 0 && FRTSPlacementValidator::ValidCost(Command.ResourceCosts, 1);
}

bool FRTSOrderExecutor::Ability()
{
	const auto* const Seat = ARTSSeatAuthority::Find(&World);
	const auto* const Controller = FRTSPlayerStates::GetControllerOfPlayer(&World, Owner);
	const auto* const Manager = Owner == FRTSMatchSlots::Guest && Seat ? Seat->Abilities.Get()
		: Controller ? Controller->GetGlobalAbilitiesManager() : nullptr;
	if (not Manager)
	{
		return false;
	}
	for (const auto& Loaded : Manager->GetLoadedAbilities())
	{
		if (not IsValid(Loaded) || uint8(Loaded->GetAbilityType()) != Order.Subtype)
		{
			continue;
		}
		const auto& Area = Loaded->GetAimSettings().AreaAim;
		const bool bLine = Command.HasFlag(RTSPlayerCommandFlags::AbilityLine);
		if (bLine != (Area.Shape == EGlobalAbilityAimShape::Strip))
		{
			return false;
		}
		Command.SubObject.LocalObjectPointer = Loaded.Get();
		if (Loaded->IsA<UGA_SpiesInfiltration>())
		{
			return not bLine && RTSOrderRules::Targetless(Order);
		}
		if (not FRTSPlacementValidator::Ground(World, Command.Location)
			|| not Manager->GetIsTargetInSight(*Loaded, Command.Location))
		{
			return false;
		}
		if (not bLine)
		{
			return true;
		}
		Command.SecondLocation = Order.Anchors[0];
		const double Length = FVector::Dist2D(Command.Location, Command.SecondLocation);
		constexpr double Quantization = 2.;
		return Length + Quantization >= Area.MinStripLength && Length <= Area.MaxStripLength + Quantization
			&& FRTSPlacementValidator::Ground(World, Command.SecondLocation);
	}
	return false;
}

bool FRTSOrderExecutor::Activate()
{
	auto* const Global = Cast<UGlobalAbility>(Command.SubObject.LocalObjectPointer.Get());
	if (not IsValid(Global) || not Global->TryStartClickedExecution())
	{
		return false;
	}
	const bool bLine = Command.HasFlag(RTSPlayerCommandFlags::AbilityLine);
	Global->BroadcastPlayerAbilityAimed(Command.Location, bLine ? Command.SecondLocation : Command.Location);
	if (not IsValid(Global))
	{
		return false;
	}
	if (bLine)
	{
		Global->ExecuteAbilityAlongLine(Command.Location, Command.SecondLocation);
	}
	else
	{
		Global->ExecuteAbilityAtLocation(Command.Location);
	}
	if (IsValid(Global))
	{
		Global->FinishClickedExecution();
		auto* Start = FRTSMatchStart::Find(&World);
		if (Start && Start->Coop && Start->Coop->Enemy && IsValid(Global))
		{
			auto& Context = *Start->Coop;
			Context.Enemy->Aimed(Owner, ++Context.Accepted, Global, Command.Location,
				bLine ? Command.SecondLocation : Command.Location);
		}
	}
	return true;
}
