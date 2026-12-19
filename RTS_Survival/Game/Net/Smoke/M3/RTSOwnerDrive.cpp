#include "RTSOwnerSmoke.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Players/RTSOwnerSession.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/TechTree/TechItem/TechItem.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"

namespace RTSOwnerDrive
{
	using T = ERTSPlayerCommandType;
	constexpr int32 LastAction = 10;
	constexpr int32 ReopenCount = 10;

	AActor* Tagged(UWorld& World, const FName Tag)
	{
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			if (It->ActorHasTag(Tag))
			{
				return *It;
			}
		}
		return nullptr;
	}

	bool Research(ACPPController& Controller, FRTSPlayerCommand& Command)
	{
		FString Name;
		if (not FParse::Value(FCommandLine::Get(), TEXT("OwnerTech="), Name))
		{
			return false;
		}
		const int64 Type = StaticEnum<ETechnology>()->GetValueByNameString(Name);
		if (Type == INDEX_NONE || Type == int64(ETechnology::Tech_NONE))
		{
			return false;
		}
		Command.Type = T::StartResearch;
		Command.CustomType = int32(Type);
		Command.SubObject.LocalObjectPointer = Controller.GetPlayerTechManager();
		return true;
	}

	bool Ability(ACPPController& Controller, FRTSPlayerCommand& Command)
	{
		auto* Manager = Controller.GetGlobalAbilitiesManager();
		auto* Target = Tagged(*Controller.GetWorld(), TEXT("OwnerTarget"));
		if (not Manager || not Target)
		{
			return false;
		}
		const auto Abilities = Manager->GetLoadedAbilities();
		for (const auto& Item : Abilities)
		{
			if (not IsValid(Item) || Item->GetAbilityCosts().CoolDownRemaining > 0)
			{
				continue;
			}
			Command.Type = T::ExecuteGlobalAbility;
			Command.SubObject.LocalObjectPointer = Item.Get();
			Command.Location = Target->GetActorLocation();
			return true;
		}
		return false;
	}

	bool Harvest(UWorld& World, FRTSPlayerCommand& Command)
	{
		auto* Harvester = Tagged(World, TEXT("OwnerHarvester"));
		auto* Resource = Tagged(World, TEXT("OwnerResource"));
		if (not Harvester || not Resource)
		{
			return false;
		}
		Command.Type = T::UnitOrder;
		Command.AbilityId = EAbilityID::IdHarvestResource;
		Command.UnitOrderKind = ERTSUnitOrderKind::HarvestResource;
		Command.Target.Actor = Resource;
		Command.Units.AddDefaulted_GetRef().Unit.Actor = Harvester;
		return true;
	}

	bool Build(FRTSMatchStart& Start, ACPPController& Controller, UTrainerComponent& Trainer,
		const int32 Action, FRTSPlayerCommand& Command)
	{
		Command.SubObject.Owner.Actor = Trainer.GetOwner();
		Command.SubObject.LocalObjectPointer = &Trainer;
		Command.TrainingOption = Start.Owner->Loadouts[FRTSMatchSlots::Guest].Support;
		switch (Action)
		{
		case 0:
			return Harvest(*Start.World.Get(), Command);
		case 1:
		case 2:
		case 3:
			Command.Type = T::TrainerQueueAdd;
			Command.TrainingItem.ItemID = Command.TrainingOption;
			break;
		case 4:
		case 6:
			Command.Type = T::TrainerSetOptionOnHold;
			Command.SetFlag(RTSPlayerCommandFlags::Enable, Action == 4);
			break;
		case 5:
			Command.Type = T::TrainerQueueRemoveLast;
			break;
		case 7:
			return Research(Controller, Command);
		case 8:
			return Ability(Controller, Command);
		default:
			return false;
		}
		return true;
	}
}

void FRTSOwnerSmoke::Drive(FRTSMatchStart& Start, ACPPController& Controller)
{
	using namespace RTSOwnerDrive;
	auto* Building = Tagged(*Start.World.Get(), TEXT("OwnerBarracks"));
	auto* Trainer = Building ? Building->FindComponentByClass<UTrainerComponent>() : nullptr;
	auto* UI = Controller.GetMainMenuUI();
	if (not IsValid(Trainer) || not IsValid(UI) || Actions != Accepted)
	{
		return;
	}
	if (Reopens < ReopenCount)
	{
		UI->RemoveFromParent();
		UI->AddToViewport();
		if (UI->IsInViewport())
		{
			++Reopens;
		}
		return;
	}
	if (Actions == LastAction)
	{
		return;
	}
	if (Actions == LastAction - 1)
	{
		auto* Rally = Tagged(*Start.World.Get(), TEXT("OwnerRally"));
		if (Rally)
		{
			Controller.SelectSingleUnitFromUI(Building);
			Controller.IssueMiniMapMoveOrder(Rally->GetActorLocation());
			++Actions;
		}
		return;
	}
	FRTSPlayerCommand Command;
	if (Build(Start, Controller, *Trainer, Actions, Command)
		&& FRTSOrderSession::SubmitIntent(Controller, Command))
	{
		++Actions;
	}
}
#else
void FRTSOwnerSmoke::Drive(FRTSMatchStart&, ACPPController&)
{
}
#endif
