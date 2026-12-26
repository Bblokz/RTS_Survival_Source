// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RailDrumStockComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "TimerManager.h"

namespace RailDrumStockConstants
{
	constexpr float SearchIntervalSeconds = 0.5f;
	constexpr float ArcStartHeight = 150.f;
	// Used when a clip is missing or shorter than the moment it has to reach.
	constexpr float SecondsAfterMoment = 0.1f;
	constexpr int32 AbilityType = static_cast<int32>(EBehaviourAbilityType::RailDrumSwap);

	TArray<ACPPTurretsMaster*> GetTurretsOf(AActor& Actor)
	{
		if (const ATankMaster* const Tank = Cast<ATankMaster>(&Actor))
		{
			return Tank->GetTurrets();
		}
		if (const ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(&Actor))
		{
			return Expansion->GetTurrets();
		}
		return {};
	}

	bool GetIsRailGun(const UWeaponState& Weapon)
	{
		return Weapon.IsA<URailgunWeaponState>()
			|| Weapon.GetRawWeaponData().ShellType == EWeaponShellType::Shell_Railgun;
	}
}

URailDrumStockComponent::URailDrumStockComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URailDrumStockComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Tank = Cast<ATrackedTankMaster>(GetOwner());
	if (not GetIsValidTank())
	{
		return;
	}
	BeginPlay_FindParts();
	M_Rack.Fill(M_Places.Num());
	if (FRTSNetRole::GetIsConnectedClient(*M_Tank))
	{
		M_Tank->OnDeployedPartsChanged.AddUObject(this, &URailDrumStockComponent::NetCopy_OnPartsChanged);
		NetCopy_OnPartsChanged();
		return;
	}
	SetTimer(M_RefillTimer, &URailDrumStockComponent::TryRefill, M_RefillSeconds, true);
}

void URailDrumStockComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	if (M_Tank.IsValid())
	{
		M_Tank->OnDeployedPartsChanged.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void URailDrumStockComponent::BeginPlay_FindParts()
{
	M_Crane = M_Tank->FindComponentByTag<USkeletalMeshComponent>(M_CraneTag);
	bool bIsComplete = M_Crane.IsValid() && not M_Places.IsEmpty() && M_Places.Num() <= FRailDrumRack::MaxPlaces;
	for (const FRailDrumPlace& Place : M_Places)
	{
		UStaticMeshComponent* const Drum = M_Tank->FindComponentByTag<UStaticMeshComponent>(Place.DrumTag);
		bIsComplete &= IsValid(Drum);
		M_Drums.Add(Drum);
	}
	if (not bIsComplete)
	{
		RTSFunctionLibrary::ReportError("Rail drum stock on " + GetNameSafe(GetOwner()) + " needs a crane with tag "
			+ M_CraneTag.ToString() + " and one to eight places, each with the tag of a drum mesh on the vehicle.");
	}
}

bool URailDrumStockComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_Tank (the owner must be a tracked vehicle)", "URailDrumStockComponent::GetIsValidTank", GetOwner());
	return false;
}

bool URailDrumStockComponent::GetCanWork() const
{
	return M_Tank.IsValid() && M_Tank->IsUnitAlive() && not FRTSNetRole::GetIsConnectedClient(*M_Tank);
}

void URailDrumStockComponent::SetTimer(FTimerHandle& Timer, void (URailDrumStockComponent::*Step)(),
                                       const float Seconds, const bool bLoops)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().SetTimer(Timer, this, Step, FMath::Max(Seconds, UE_KINDA_SMALL_NUMBER), bLoops);
	}
}

// ------------------------------------------------------------------------------------------------ one swap

void URailDrumStockComponent::BeginSwap(const TSubclassOf<UBehaviour> SwapBehaviour)
{
	if (M_SwapState != ERailDrumSwapState::Idle || not GetCanWork())
	{
		return;
	}
	using namespace RailDrumStockConstants;
	M_SwapBehaviour = SwapBehaviour;
	M_SwapState = ERailDrumSwapState::Fetching;
	if (M_Rack.GetIsEmpty())
	{
		// Called while the behaviour is being added, so it can only be taken off afterwards.
		SetTimer(M_StepTimer, &URailDrumStockComponent::EndSwap, SecondsAfterMoment);
		return;
	}
	M_Tank->SetDeployedPart(DeployedPartChannels::External, true);
	const float ClipSeconds = PlayFetchClip();
	SetTimer(M_RackTimer, &URailDrumStockComponent::TakeDrumFromRack, M_DrumTakenSeconds);
	SetTimer(M_StepTimer, &URailDrumStockComponent::BeginWaiting,
	         FMath::Max(ClipSeconds, M_DrumTakenSeconds + SecondsAfterMoment));
}

void URailDrumStockComponent::TakeDrumFromRack()
{
	if (GetCanWork())
	{
		M_Rack.Take();
		OnRackChanged();
	}
}

void URailDrumStockComponent::BeginWaiting()
{
	M_SwapState = ERailDrumSwapState::Waiting;
	PlayWaitClip();
	SetTimer(M_StepTimer, &URailDrumStockComponent::SearchTarget, RailDrumStockConstants::SearchIntervalSeconds, true);
	SearchTarget();
}

void URailDrumStockComponent::SearchTarget()
{
	const URTSComponent* const RTSComponent = GetCanWork() ? M_Tank->GetRTSComponent() : nullptr;
	if (not IsValid(RTSComponent))
	{
		return;
	}
	const TWeakObjectPtr<URailDrumStockComponent> WeakThis(this);
	FRTS_AOE::ApplyToActorsAsync(
		M_Tank.Get(), M_Tank->GetActorLocation(), M_ChargeRadius,
		FAoeInstigator::AlliesOf(RTSComponent->GetOwningPlayer()),
		[WeakThis](AActor& Actor)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnActorInReach(Actor);
			}
		});
}

void URailDrumStockComponent::OnActorInReach(AActor& Actor)
{
	// One search reports every unit in reach; the first gun that needs a charge gets the drum.
	if (M_SwapState != ERailDrumSwapState::Waiting || not GetCanWork())
	{
		return;
	}
	for (ACPPTurretsMaster* const Turret : RailDrumStockConstants::GetTurretsOf(Actor))
	{
		if (IsValid(Turret) && GetNeedsCharge(*Turret))
		{
			BeginDelivery(*Turret);
			return;
		}
	}
}

bool URailDrumStockComponent::GetNeedsCharge(ACPPTurretsMaster& Turret) const
{
	return Turret.GetWeapons().ContainsByPredicate([](const UWeaponState* const Weapon)
	{
		return IsValid(Weapon) && RailDrumStockConstants::GetIsRailGun(*Weapon) && not Weapon->IsWeaponFullyLoaded();
	});
}

void URailDrumStockComponent::BeginDelivery(ACPPTurretsMaster& Turret)
{
	M_SwapState = ERailDrumSwapState::Delivering;
	M_TargetTurret = &Turret;
	M_Tank->SetDeployedPart(DeployedPartChannels::External, false);
	const float ClipSeconds = PlayCraneClip(M_DeliverAnimation, false);
	SetTimer(M_RackTimer, &URailDrumStockComponent::GiveCharge, M_ChargeGivenSeconds);
	SetTimer(M_StepTimer, &URailDrumStockComponent::EndSwap,
	         FMath::Max(ClipSeconds, M_ChargeGivenSeconds + RailDrumStockConstants::SecondsAfterMoment));
}

void URailDrumStockComponent::GiveCharge()
{
	// The gun can be destroyed while the drum is lowered; the drum is spent then.
	if (not M_TargetTurret.IsValid() || not GetCanWork())
	{
		return;
	}
	for (UWeaponState* const Weapon : M_TargetTurret->GetWeapons())
	{
		if (IsValid(Weapon) && RailDrumStockConstants::GetIsRailGun(*Weapon))
		{
			Weapon->ForceInstantReload();
		}
	}
	FRTSNetCue Cue;
	Cue.Kind = ERTSNetCue::RailDrumCharge;
	Cue.Point = GetArcStart();
	Cue.End = M_TargetTurret->GetActorLocation();
	ShowArc(Cue.Point.GetValue(), Cue.End.GetValue());
	FRTSNetCues::Note(*M_Tank, Cue, ERTSNetCueAudience::Seers);
}

void URailDrumStockComponent::EndSwap()
{
	M_SwapState = ERailDrumSwapState::Idle;
	M_TargetTurret.Reset();
	if (not GetCanWork())
	{
		return;
	}
	UBehaviourComp* const Behaviours = M_Tank->FindComponentByClass<UBehaviourComp>();
	if (IsValid(Behaviours) && M_SwapBehaviour)
	{
		Behaviours->RemoveBehaviour(M_SwapBehaviour);
	}
	UpdateButton();
}

// ------------------------------------------------------------------------------------------------ the rack

void URailDrumStockComponent::TryRefill()
{
	const URTSComponent* const RTSComponent = GetCanWork() ? M_Tank->GetRTSComponent() : nullptr;
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(this);
	if (M_SwapState != ERailDrumSwapState::Idle || M_Rack.GetIsFull() || not IsValid(RTSComponent)
		|| not IsValid(UnitManager))
	{
		return;
	}
	// The owner's headquarters and not the local player's: in co-op those differ.
	const ANomadicVehicle* const Headquarters =
		UnitManager->GetHQForPlayer(static_cast<uint8>(RTSComponent->GetOwningPlayer()));
	if (not IsValid(Headquarters)
		|| FVector::Dist2D(Headquarters->GetActorLocation(), M_Tank->GetActorLocation()) > M_RefillRadius)
	{
		return;
	}
	M_Rack.Refill();
	OnRackChanged();
	UpdateButton();
}

void URailDrumStockComponent::OnRackChanged()
{
	ApplyRack();
	M_Tank->SetLostPlates(M_Rack.GetEmptyPlaces());
}

void URailDrumStockComponent::ApplyRack() const
{
	for (int32 Place = 0; Place < M_Drums.Num(); ++Place)
	{
		if (M_Drums[Place].IsValid())
		{
			constexpr bool bWithChildren = true;
			M_Drums[Place]->SetVisibility(Place >= M_Rack.GetNextPlace(), bWithChildren);
		}
	}
}

void URailDrumStockComponent::UpdateButton()
{
	if (not M_Rack.GetIsEmpty())
	{
		if (M_RemovedButton.IsSet())
		{
			(void)M_Tank->AddAbility(M_RemovedButton.GetValue(), M_RemovedButtonSlot);
			M_RemovedButton.Reset();
		}
		return;
	}
	const TArray<FUnitAbilityEntry> Card = M_Tank->GetUnitAbilityEntries();
	const int32 Slot = Card.IndexOfByPredicate([](const FUnitAbilityEntry& Entry)
	{
		return Entry.AbilityId == EAbilityID::IdApplyBehaviour
			&& Entry.CustomType == RailDrumStockConstants::AbilityType;
	});
	if (Slot == INDEX_NONE)
	{
		return;
	}
	const FUnitAbilityEntry Button = Card[Slot];
	if (M_Tank->RemoveAbility(Button.AbilityId, Button.CustomType))
	{
		M_RemovedButton = Button;
		// Nothing counts a cooldown down while the button is off the card.
		M_RemovedButton->CooldownRemaining = 0;
		M_RemovedButtonSlot = Slot;
	}
}

// ------------------------------------------------------------------------------------------------ looks

float URailDrumStockComponent::PlayFetchClip() const
{
	const int32 Place = M_Rack.GetNextPlace();
	return M_Places.IsValidIndex(Place) ? PlayCraneClip(M_Places[Place].FetchAnimation, false) : 0.f;
}

void URailDrumStockComponent::PlayWaitClip()
{
	(void)PlayCraneClip(M_WaitAnimation, true);
}

float URailDrumStockComponent::PlayCraneClip(UAnimSequence* const Clip, const bool bLoops) const
{
	if (not M_Crane.IsValid() || not IsValid(Clip))
	{
		return 0.f;
	}
	M_Crane->PlayAnimation(Clip, bLoops);
	return Clip->GetPlayLength();
}

FVector URailDrumStockComponent::GetArcStart() const
{
	return M_Tank->GetActorLocation() + FVector::UpVector * RailDrumStockConstants::ArcStartHeight;
}

void URailDrumStockComponent::ShowArc(const FVector& Start, const FVector& End) const
{
	if (not IsValid(M_ChargeArc))
	{
		return;
	}
	UNiagaraComponent* const Arc = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, M_ChargeArc, Start);
	if (IsValid(Arc))
	{
		Arc->SetVectorParameter(M_ArcEndParameter, End);
	}
}

// ------------------------------------------------------------------------------------------------ networked match

void URailDrumStockComponent::NetCopy_OnPartsChanged()
{
	if (not M_Tank.IsValid())
	{
		return;
	}
	const bool bWasBusy = M_SwapState == ERailDrumSwapState::Fetching;
	const bool bIsBusy = M_Tank->GetIsPartDeployed(DeployedPartChannels::External);
	if (bIsBusy && not bWasBusy)
	{
		M_SwapState = ERailDrumSwapState::Fetching;
		// Before the rack is read: the drum that the crane takes now is still in it.
		SetTimer(M_StepTimer, &URailDrumStockComponent::PlayWaitClip, PlayFetchClip());
	}
	if (not bIsBusy && bWasBusy)
	{
		M_SwapState = ERailDrumSwapState::Idle;
		if (UWorld* const World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(M_StepTimer);
		}
		(void)PlayCraneClip(M_DeliverAnimation, false);
	}
	uint8 EmptyPlaces = 0;
	for (int32 Place = 0; Place < FRailDrumRack::MaxPlaces; ++Place)
	{
		EmptyPlaces |= M_Tank->GetIsPlateLost(Place) ? static_cast<uint8>(1 << Place) : 0;
	}
	M_Rack.SetEmptyPlaces(EmptyPlaces);
	ApplyRack();
}

void URailDrumStockComponent::NetCopy_ShowCharge(const FRTSNetCuePlayArgs& Args)
{
	const URailDrumStockComponent* const Stock =
		IsValid(Args.Target) ? Args.Target->FindComponentByClass<URailDrumStockComponent>() : nullptr;
	if (IsValid(Stock) && not Args.bEndStateOnly && Args.Cue.Point.IsSet() && Args.Cue.End.IsSet())
	{
		Stock->ShowArc(Args.Cue.Point.GetValue(), Args.Cue.End.GetValue());
	}
}

namespace RailDrumReplay
{
	const bool Registered = []()
	{
		FRTSNetCues::Register(ERTSNetCue::RailDrumCharge, URailDrumStockComponent::NetCopy_ShowCharge);
		return true;
	}();
}
