// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlayerTestSubsystem.h"

#if RTS_WITH_MAP_TESTS
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/World.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailBaseControls.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailConstructionComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/SupplyLine/ShieldRailSupplyTrain.h"
#include "RTS_Survival/Buildings/ShieldRail/SupplyLine/ShieldRailSupplyTrainSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/Works/ShieldRailWorksComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"

namespace ShieldRailPlayerSupply
{
	enum EPhase : int32 { Build, Come, Unload, Leave, Blocked, Repaired, Lose, Wreck };

	// Looks at a cut line, at which no train may come.
	constexpr int32 BlockedLooks = 12;
}

void UShieldRailPlayerTestSubsystem::BuildSupply()
{
	AShieldRailBase* Base = FindBase();
	const double Start = FPlatformTime::Seconds();
	const FShieldRailBuildingPlan Plan =
		FindBuildingPlan(*Base, *ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusResearchCenter));
	const double Milliseconds = (FPlatformTime::Seconds() - Start) * 1000.0;
	LogPlanTimes(*Base, Plan);
	// The one that this building gets.
	M_SupplyRegionId = Base->GetState().GetNextRegionId();
	ABuildingExpansion* Building =
		Plan.GetIsAllowed() ? UShieldRailConstructionComponent::FindOrAdd(*Base)->StartBuilding(Plan) : nullptr;
	if (not IsValid(Building))
	{
		Finish(false, TEXT("no place or class for the tier 2 building"));
		return;
	}
	M_SupplyDrum = Building;
	M_WorksPlace = Building->GetActorLocation();
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER drum=%s at=%s search=%.1fms"), *Building->GetName(),
	       *M_WorksPlace.ToCompactString(), Milliseconds);
	EnterStep(EStep::WatchSupply);
}

void UShieldRailPlayerTestSubsystem::LogPlanTimes(AShieldRailBase& Base, const FShieldRailBuildingPlan& Plan)
{
	const FVector Place = Plan.Site.GetLocation();
	double Longest = 0.0;
	double Sum = 0.0;
	constexpr int32 Tries = 12;
	const double Begin = FPlatformTime::Seconds();
	Base.BeginPlanning();
	const double Look = FPlatformTime::Seconds() - Begin;
	for (int32 Index = 0; Index < Tries; ++Index)
	{
		// As a mouse that moves on a little, round a building that fits.
		const FVector2D Moved = FVector2D(Place) + FVector2D(60.0 * Index, 0.0).GetRotated(30.0 * Index);
		const double Start = FPlatformTime::Seconds();
		(void)Base.PlanBuilding(*ShieldRailBuildings::Find(EBuildingExpansionType::BTX_RusResearchCenter), Moved,
		                        Plan.Site.Rotator().Yaw);
		const double Seconds = FPlatformTime::Seconds() - Start;
		Longest = FMath::Max(Longest, Seconds);
		Sum += Seconds;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER plan look=%.1fms mean=%.1fms longest=%.1fms"), Look * 1000.0,
	       Sum * 1000.0 / Tries, Longest * 1000.0);
	Base.BeginPlanning();
}

FIntPoint UShieldRailPlayerTestSubsystem::GetStock() const
{
	const UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager();
	return FIntPoint(Resources->GetResourceAmount(ERTSResourceType::Resource_Radixite),
	                 Resources->GetResourceAmount(ERTSResourceType::Resource_Metal));
}

const FShieldRailTrack* UShieldRailPlayerTestSubsystem::FindSupplyTrack() const
{
	return FindBase()->GetState().GetNetwork().GetTracks().FindByPredicate([](const FShieldRailTrack& Track)
	{
		return Track.Source == EShieldRailTrackSource::Supply;
	});
}

void UShieldRailPlayerTestSubsystem::WatchSupply()
{
	using namespace ShieldRailPlayerSupply;
	if (M_SupplyPhase == Wreck)
	{
		if (not M_SupplyDrum.IsValid() && CheckWorksWreck())
		{
			Finish(true, TEXT("the supply train came, paid, stopped for a cut, came again, and the building left a wreck"));
		}
		return;
	}
	AShieldRailSupplyTrain* Train = AShieldRailSupplyTrain::Find(*FindBase(), M_SupplyRegionId);
	ABuildingExpansion* Drum = M_SupplyDrum.Get();
	if (not IsValid(Train) || not IsValid(Drum) || FindSupplyTrack() == nullptr)
	{
		Finish(false, TEXT("the building, its line or its train is gone"));
		return;
	}
	const UShieldRailWorksComponent* Works = Drum->FindComponentByClass<UShieldRailWorksComponent>();
	if (not IsValid(Works))
	{
		Finish(false, TEXT("the tier 2 building has no machines"));
		return;
	}
	const EShieldRailSupplyStage Stage = Train->GetRun().GetStage();
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER supply phase=%d stage=%d tunnel=%d working=%d heard=%d deliveries=%d stock=%s"),
	       M_SupplyPhase, static_cast<int32>(Stage), Train->GetIsTunnelShown() ? 1 : 0, Works->GetIsWorking() ? 1 : 0,
	       Works->GetIsHeard() ? 1 : 0, Train->GetDeliveryCount(), *GetStock().ToString());
	if (Works->GetIsWorking() && Stage != EShieldRailSupplyStage::Unloading && M_SupplyTries++ > 3)
	{
		Finish(false, TEXT("the crane works without a train"));
		return;
	}
	StepSupply(*Train, *Drum, Works->GetIsWorking());
}

void UShieldRailPlayerTestSubsystem::StepSupply(AShieldRailSupplyTrain& Train, ABuildingExpansion& Drum, const bool bIsWorking)
{
	using namespace ShieldRailPlayerSupply;
	const EShieldRailSupplyStage Stage = Train.GetRun().GetStage();
	switch (M_SupplyPhase)
	{
	case Build:
		if (Drum.GetIsStanding() && Train.GetIsTunnelShown())
		{
			SpendHalfTheStock();
			M_SupplyStock = GetStock();
			Train.ComeNow();
			++M_SupplyPhase;
		}
		return;
	case Come:
		M_SupplyPhase += Stage == EShieldRailSupplyStage::Unloading ? 1 : 0;
		return;
	case Unload:
		bM_WereMachinesSeen |= bIsWorking;
		if (Train.GetDeliveryCount() > 0)
		{
			CheckDelivery();
			++M_SupplyPhase;
		}
		return;
	case Leave:
		if (Stage == EShieldRailSupplyStage::Waiting)
		{
			CutSupplyLine();
			M_SupplyTries = 0;
			++M_SupplyPhase;
		}
		return;
	case Blocked:
		Train.ComeNow();
		if (Train.GetDeliveryCount() > 1)
		{
			Finish(false, TEXT("a train came over a cut line"));
			return;
		}
		if (++M_SupplyTries > BlockedLooks && TryRepairSupplyLine())
		{
			++M_SupplyPhase;
		}
		return;
	case Repaired:
		if (Stage == EShieldRailSupplyStage::Waiting)
		{
			Train.ComeNow();
		}
		M_SupplyPhase += Train.GetDeliveryCount() > 1 ? 1 : 0;
		return;
	default:
		Drum.TriggerDestroyActor(ERTSDeathType::Kinetic);
		M_SupplyPhase = Wreck;
	}
}

void UShieldRailPlayerTestSubsystem::SpendHalfTheStock() const
{
	UPlayerResourceManager* Resources = GetPlayer()->GetPlayerResourceManager();
	const FIntPoint Stock = GetStock();
	Resources->AddResource(ERTSResourceType::Resource_Radixite, -Stock.X / 2);
	Resources->AddResource(ERTSResourceType::Resource_Metal, -Stock.Y / 2);
}

void UShieldRailPlayerTestSubsystem::CheckDelivery()
{
	const TMap<ERTSResourceType, int32>& Goods = GetDefault<UShieldRailSupplyTrainSettings>()->Goods;
	const FIntPoint Gain = GetStock() - M_SupplyStock;
	const FIntPoint Expected(Goods.FindRef(ERTSResourceType::Resource_Radixite), Goods.FindRef(ERTSResourceType::Resource_Metal));
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER delivered=%s expected=%s"), *Gain.ToString(), *Expected.ToString());
	if (Gain != Expected)
	{
		Finish(false, TEXT("the train did not bring what it should"));
	}
	else if (not bM_WereMachinesSeen)
	{
		Finish(false, TEXT("the crane did not work while the train was unloaded"));
	}
}

void UShieldRailPlayerTestSubsystem::CutSupplyLine()
{
	const FShieldRailTrack& Track = *FindSupplyTrack();
	M_Cut = {Track.Id, Track.GetSectionCount() / 2};
	BlastTrack(M_Cut);
}

bool UShieldRailPlayerTestSubsystem::TryRepairSupplyLine()
{
	const AShieldRailBase* Base = FindBase();
	const TArray<FShieldRailCut> Cuts = Base->GetState().GetCuts();
	if (Cuts.IsEmpty())
	{
		Finish(false, TEXT("the supply line cannot be cut"));
		return false;
	}
	if (not Base->GetCanRepair(Cuts[0].Section))
	{
		return false;
	}
	FillStorage();
	UShieldRailBaseControls* Controls = GetPlayer()->FindComponentByClass<UShieldRailBaseControls>();
	if (not IsValid(Controls) || not Controls->TryRepair(Base->GetState().GetSectionLocation(Cuts[0].Section)))
	{
		Finish(false, TEXT("the click did not repair the supply line"));
		return false;
	}
	return Cuts.Num() <= 1;
}

bool UShieldRailPlayerTestSubsystem::GetIsSupplySceneReady(const FString& Name) const
{
	using namespace ShieldRailPlayerSupply;
	const AShieldRailSupplyTrain* Train = AShieldRailSupplyTrain::Find(*FindBase(), M_SupplyRegionId);
	if (Name.EndsWith(TEXT("_wreck")))
	{
		return M_SupplyPhase == Wreck && not M_SupplyDrum.IsValid();
	}
	if (not IsValid(Train))
	{
		return false;
	}
	const EShieldRailSupplyStage Stage = Train->GetRun().GetStage();
	if (Name.EndsWith(TEXT("_arrives")))
	{
		return Stage == EShieldRailSupplyStage::Arriving && Train->GetRun().GetIsWagonShown(FShieldRailSupplyRun::WagonCount - 1);
	}
	return Stage == EShieldRailSupplyStage::Unloading;
}

void UShieldRailPlayerTestSubsystem::StageSupplyPicture(const FString& Name) const
{
	constexpr float NearZoom = 5200.f;
	constexpr float FarZoom = 16000.f;
	const FShieldRailTrack* Track = FindSupplyTrack();
	if (Track != nullptr && (Name.EndsWith(TEXT("_arrives")) || Name.EndsWith(TEXT("_tunnel"))))
	{
		LookAt(FindBase()->GetState().GetSectionLocation({Track->Id, 0}), NearZoom);
		return;
	}
	if (Name.EndsWith(TEXT("_menu")) && M_SupplyDrum.IsValid())
	{
		GetPlayer()->SelectSingleUnitFromUI(M_SupplyDrum.Get());
	}
	LookAt(M_WorksPlace, Name.EndsWith(TEXT("_line")) ? FarZoom : NearZoom);
}
#endif
