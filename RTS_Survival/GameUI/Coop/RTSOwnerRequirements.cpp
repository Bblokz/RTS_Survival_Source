#include "RTSOwnerView.h"
#include "RTS_Survival/Requirement/RTSRequirement.h"

#include "RTS_Survival/Game/Net/Start/RTSMatchStart.h"
#include "RTS_Survival/Game/Net/Orders/RTSOrderSession.h"
#include "RTS_Survival/Game/Net/Players/RTSSeatAuthority.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingUIWidget/TrainingItemState/TrainingWidgetState.h"
#include "RTS_Survival/Missions/TrainingRestriction/MissionTrainingRestrictionSubsystem.h"
#include "RTS_Survival/Requirement/DoubleRequirement/DoubleRequirement.h"
#include "RTS_Survival/Requirement/OrRequirement/OrDoubleRequirement.h"
#include "Engine/World.h"

namespace RTSOwnerRequirements
{
	constexpr uint64 FirstMet = 1u << 16;
	constexpr uint64 SecondMet = 1u << 17;

	int32 Pack(const FTrainingOption& Option)
	{
		return (int32(Option.UnitType) << 8) | Option.SubtypeValue;
	}

	FTrainingOption Unpack(const int32 Code)
	{
		return FTrainingOption(EAllUnitType(Code >> 8), uint8(Code));
	}

	template<class TComposite>
	void Secondary(const TComposite& Both, FOwnerValue& Row)
	{
		Row.Income = Pack(Both.GetSecondaryRequiredUnit());
		Row.Drain = int32(Both.GetSecondaryRequiredTech());
		Row.Target |= uint64(Both.GetSecondaryRequirementStatus()) << 8;
		Row.Target |= Both.IsFirstRequirementMet() ? FirstMet : 0;
		Row.Target |= Both.IsSecondRequirementMet() ? SecondMet : 0;
	}

	FOwnerValue Evaluate(URTSRequirement* Rule, UTrainerComponent& Trainer)
	{
		FOwnerValue Row{int32(ETrainingItemStatus::TS_Unlocked)};
		if (not IsValid(Rule))
		{
			return Row;
		}
		const bool bMet = Rule->CheckIsRequirementMet(&Trainer, false);
		Row.Amount = int32(bMet ? ETrainingItemStatus::TS_Unlocked : Rule->GetTrainingStatusWhenRequirementNotMet());
		Row.Capacity = Pack(Rule->GetRequiredUnit());
		Row.Reserved = int32(Rule->GetRequiredTechnology());
		Row.Target = uint64(Rule->GetRequirementCount());
		if (const auto* Both = Cast<UDoubleRequirement>(Rule))
		{
			Secondary(*Both, Row);
		}
		else if (const auto* Either = Cast<UOrDoubleRequirement>(Rule))
		{
			Secondary(*Either, Row);
		}
		else
		{
			Row.Target |= uint64(ETrainingItemStatus::TS_Unlocked) << 8;
			Row.Target |= bMet ? FirstMet : 0;
		}
		return Row;
	}
}

void FRTSOwnerView::CaptureRequirements(UTrainerComponent& Trainer, const uint64 Address, const uint32 Component)
{
	using namespace RTSOwnerRequirements;
	const auto* Seat = ARTSSeatAuthority::Find(&Trainer);
	if (not Seat || not IsValid(Seat->Training))
	{
		return;
	}
	const auto* Restrictions = Trainer.GetWorld()->GetSubsystem<UMissionTrainingRestrictionSubsystem>();
	const auto Options = Trainer.GetTrainingOptions();
	for (const auto& Option : Options)
	{
		if (Option.IsNone())
		{
			continue;
		}
		const auto* Entry = Seat->Training->M_TrainingOptionsMap.Find(Option);
		const bool bLocked = not Entry || (Restrictions && not Restrictions->GetIsOptionAllowed(Option));
		const auto Value = bLocked ? FOwnerValue{int32(ETrainingItemStatus::TS_LockedByMission)}
			: Evaluate(Entry->RTSRequirement, Trainer);
		Frame.Values.Add({EOwnerField::Requirement, Address, uint32(Pack(Option)), Component}, Value);
	}
}

bool FRTSOwnerView::PresentRequirement(UTrainerComponent* Trainer, FTrainingWidgetState& State)
{
	using namespace RTSOwnerRequirements;
	const auto* View = Guest(Trainer);
	if (not View || not IsValid(Trainer) || not IsValid(Trainer->GetOwner()))
	{
		return false;
	}
	auto* Start = FRTSMatchStart::Find(Trainer->GetWorld());
	if (not Start || Start->bHost)
	{
		return false;
	}
	// A late binding or missing row must never unlock the button from local simulation.
	State.TrainingStatus = ETrainingItemStatus::TS_LockedByMission;
	FRTSOrderAddress Key;
	if (not Start->Orders || not Start->Channel.Get()
		|| not Start->Orders->Resolver.Lookup(*Start->Channel.Get(), Trainer->GetOwner(), Key))
	{
		return true;
	}
	const int32 Component = FRTSOrderResolver::Trainers(*Trainer->GetOwner()).IndexOfByKey(Trainer);
	const auto* Row = View->Frame.Values.Find({EOwnerField::Requirement, Key.Address.Key(),
		uint32(Pack(State.ItemID)), uint32(Component)});
	if (not Row)
	{
		return true;
	}
	State.TrainingStatus = ETrainingItemStatus(Row->Amount);
	// A satisfied OR, a plain unlock and a mission lock all hide the secondary requirement.
	if (State.TrainingStatus == ETrainingItemStatus::TS_Unlocked
		|| State.TrainingStatus == ETrainingItemStatus::TS_LockedByMission)
	{
		State.TrainingStatusSecondRequirement = ETrainingItemStatus::TS_Unlocked;
		return true;
	}
	State.RequiredUnit = Unpack(Row->Capacity);
	State.RequiredTech = ETechnology(Row->Reserved);
	State.SecondaryRequiredUnit = Unpack(Row->Income);
	State.SecondaryRequiredTech = ETechnology(Row->Drain);
	State.RequirementCount = ERequirementCount(uint8(Row->Target));
	State.TrainingStatusSecondRequirement = ETrainingItemStatus(uint8(Row->Target >> 8));
	State.bIsFirstRequirementMet = (Row->Target & FirstMet) != 0;
	State.bIsSecondRequirementMet = (Row->Target & SecondMet) != 0;
	return true;
}
