// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_Undermine.h"

#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LandscapeProxy.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpVeterancy/BxpVeterancy.h"
#include "RTS_Survival/Environment/DestructableEnvActor/GarrisonableBuilding/GarrisonableBuilding.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDBurrower.h"
#include "RTS_Survival/Units/PurpleDeath/Worms/PDWormNumbers.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

namespace PDAbilityUndermineStatics
{
	// Balance. The Burrower's bite does 130 per 2.4 s; the burst of a Burster does 400.
	constexpr float BaseDamage = 500.f;
	// Added to the base, so that a big bunker also feels it. Reinforced concrete then keeps 30% and 25 points off.
	constexpr float MaxHealthShare = 0.3f;
	constexpr int32 CooldownSeconds = 45;
	// Longer than a dive (PDWormNumbers::Burrower::DiveSeconds), so it is under before it comes up.
	constexpr float TunnelSeconds = 1.8f;
	constexpr float ExposedSeconds = 8.f;
	// The longest it waits under ground for room to come up, such as for a tank to leave the wall of a bunker.
	constexpr float MaxWaitForRoomSeconds = 3.f;
	// It gives up when it has not arrived by then.
	constexpr float MaxTravelSeconds = 90.f;

	constexpr float StepSeconds = 0.1f;
	constexpr float PuffEverySeconds = 0.25f;
	constexpr float PuffScale = 1.f;
	constexpr float EruptionScale = 2.5f;
	// A structure whose lowest part is this far above the landscape stands on a roof, a truck or a wall.
	constexpr float MaxAboveGroundCm = 200.f;
	constexpr float TraceBelowCm = 5000.f;
	// A turret or gun may be a child of a child of the structure.
	constexpr int32 MaxParentSteps = 4;

	/** Expansions that are mounted on a building or a wall: there is no soil under them to come up through. */
	bool GetIsMountedOnBuilding(const EBuildingExpansionType Type)
	{
		switch (Type)
		{
		case EBuildingExpansionType::BTX_GerHQRadar:
		case EBuildingExpansionType::BTX_GerHQPlatform:
		case EBuildingExpansionType::BTX_GerHQTower:
		case EBuildingExpansionType::BTX_GerHQLaser:
		case EBuildingExpansionType::BTX_GerCommMG42Nests:
		case EBuildingExpansionType::BTX_GerCommObservationPost:
		case EBuildingExpansionType::BTX_RefFlakStand:
		case EBuildingExpansionType::BTX_GerForgeSchreckFrame:
		case EBuildingExpansionType::BTX_GerBarracksSniperLoft:
		case EBuildingExpansionType::BTX_GerExperimentalPantherturm:
		case EBuildingExpansionType::BTX_GerGammaRadixiteCannon:
		case EBuildingExpansionType::BTX_RusWallPlatform:
			return true;
		default:
			return false;
		}
	}

	const FPDAbilityRegistrar GRegisterPDUndermine(
		[](const AActor& Actor) { return Actor.IsA<APDBurrower>(); },
		[]() -> UClass* { return UPDAbility_Undermine::StaticClass(); });
}

bool FPDUndermineRules::GetIsDefensiveExpansion(const EBuildingExpansionType Type, const bool bHasWeapon)
{
	// Walls are not pits or bunkers, and would make every breach free.
	if (Type == EBuildingExpansionType::BTX_RusWall || Type == EBuildingExpansionType::BTX_RusGate
		|| PDAbilityUndermineStatics::GetIsMountedOnBuilding(Type))
	{
		return false;
	}
	return bHasWeapon || FBxpVeterancy::GetVeterancyClass(Type) != EBxpVeterancyClass::None;
}

float FPDUndermineRules::GetDamage(const float MaxHealth)
{
	using namespace PDAbilityUndermineStatics;
	return BaseDamage + FMath::Max(MaxHealth, 0.f) * MaxHealthShare;
}

float FPDUndermineRules::GetTunnelSeconds()
{
	return PDAbilityUndermineStatics::TunnelSeconds;
}

float FPDUndermineRules::GetStrikeDelaySeconds()
{
	// It comes up first, then its mouth arrives.
	return PDWormNumbers::Burrower::RiseSeconds
		+ PDWormNumbers::Burrower::StrikeSeconds * UPDWormAnimInstance::GetStrikeHitFraction();
}

float FPDUndermineRules::GetExposedSeconds()
{
	return PDAbilityUndermineStatics::ExposedSeconds;
}

FText UPDAbility_Undermine::GetDisplayName() const
{
	return FText::FromString(TEXT("Undermine"));
}

FText UPDAbility_Undermine::GetDescription() const
{
	return FText::FromString(FString::Printf(TEXT("Tunnels to a hostile weapon pit, bunker or occupied building and "
		"erupts beneath it for heavy damage. It then stands above ground for %d seconds and cannot dive or move."),
		FMath::RoundToInt(PDAbilityUndermineStatics::ExposedSeconds)));
}

int32 UPDAbility_Undermine::GetCooldownSeconds() const
{
	return PDAbilityUndermineStatics::CooldownSeconds;
}

APDBurrower* UPDAbility_Undermine::GetBurrower() const
{
	return Cast<APDBurrower>(GetOwner());
}

bool UPDAbility_Undermine::CanActivate(const FVector& Point, const AActor* Target) const
{
	const APDBurrower* const Burrower = GetBurrower();
	return IsValid(Burrower) && not Burrower->GetIsLyingDead() && M_Stage != EPDUndermineStage::Exposed
		&& IsValid(FindStructure(const_cast<AActor*>(Target)));
}

AActor* UPDAbility_Undermine::FindStructure(AActor* Clicked) const
{
	AActor* Structure = Clicked;
	for (int32 Depth = 0; Depth < PDAbilityUndermineStatics::MaxParentSteps; ++Depth)
	{
		if (not IsValid(Structure) || GetIsDefensiveStructure(*Structure))
		{
			break;
		}
		AActor* const Parent = Structure->GetParentActor();
		Structure = IsValid(Parent) ? Parent : Structure->GetAttachParentActor();
	}
	if (not IsValid(Structure) || not GetIsDefensiveStructure(*Structure))
	{
		return nullptr;
	}
	const UHealthComponent* const Health = Structure->FindComponentByClass<UHealthComponent>();
	if (not IsValid(Health) || Health->GetCurrentHealth() <= 0.f || not GetIsHeldByEnemy(*Structure))
	{
		return nullptr;
	}
	return GetStandsOnGround(*Structure) ? Structure : nullptr;
}

bool UPDAbility_Undermine::GetIsHeldByEnemy(const AActor& Structure) const
{
	// A garrisoned house stays neutral itself: its soldiers say whose it is.
	if (Structure.IsA<AGarrisonableBuilding>())
	{
		const UCargo* const Cargo = Structure.FindComponentByClass<UCargo>();
		return IsValid(Cargo) && Cargo->HasHostileOccupant(GetOwnerPlayer());
	}
	const URTSComponent* const RTS = Structure.FindComponentByClass<URTSComponent>();
	return IsValid(RTS) && FRTSPlayers::AreHostile(GetOwnerPlayer(), RTS->GetOwningPlayer());
}

bool UPDAbility_Undermine::GetIsDefensiveStructure(const AActor& Actor) const
{
	if (const ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(&Actor))
	{
		return Expansion->GetIsStanding() && FPDUndermineRules::GetIsDefensiveExpansion(
			Expansion->GetBuildingExpansionType(),
			not Expansion->GetTurrets().IsEmpty() || not Expansion->GetAllWeapons().IsEmpty());
	}
	if (Actor.IsA<AStandaloneTurret>())
	{
		// An attached one rides on a rail car or a wall.
		return Actor.GetAttachParentActor() == nullptr;
	}
	// Empty ones fail GetIsHeldByEnemy.
	return Actor.IsA<AGarrisonableBuilding>();
}

bool UPDAbility_Undermine::GetStandsOnGround(const AActor& Structure) const
{
	using namespace PDAbilityUndermineStatics;
	const UWorld* const World = GetWorld();
	const FBox Box = Structure.GetComponentsBoundingBox();
	if (World == nullptr || not Box.IsValid)
	{
		return false;
	}
	const FVector Middle = Box.GetCenter();
	TArray<FHitResult> Hits;
	const FCollisionQueryParams Params(FName(TEXT("PDUndermineGround")), false, &Structure);
	World->LineTraceMultiByObjectType(Hits, FVector(Middle.X, Middle.Y, Box.Max.Z),
	                                  FVector(Middle.X, Middle.Y, Box.Min.Z - TraceBelowCm),
	                                  FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	for (const FHitResult& Hit : Hits)
	{
		if (Cast<ALandscapeProxy>(Hit.GetActor()))
		{
			return Box.Min.Z - Hit.ImpactPoint.Z <= MaxAboveGroundCm;
		}
	}
	// No landscape under it: a map whose ground is made of meshes.
	return true;
}

bool UPDAbility_Undermine::DoAbility(const FVector& Point, AActor* Target)
{
	APDBurrower* const Burrower = GetBurrower();
	AActor* const Structure = FindStructure(Target);
	ICommands* const Commands = GetOwnerCommands();
	UWorld* const World = GetWorld();
	if (not IsValid(Burrower) || not IsValid(Structure) || Commands == nullptr || World == nullptr)
	{
		return false;
	}
	StopAbility();
	// The attack order finds the way to a building and stops beside it, which a move to its middle would not.
	if (Commands->AttackActor(Structure, true) != ECommandQueueError::NoError)
	{
		return false;
	}
	const UCommandData* const Data = Commands->GetIsValidCommandData();
	if (not IsValid(Data))
	{
		return false;
	}
	M_OrderSerial = Data->GetCurrentCommandExecutionSerial();
	M_Target = Structure;
	M_Stage = EPDUndermineStage::Travels;
	M_StageSeconds = 0.f;
	SetAbilityActive(true);
	// It does not come up for the structure by itself.
	Burrower->SetAbilityHold(EPDBurrowHold::Under);
	constexpr bool bLoops = true;
	World->GetTimerManager().SetTimer(M_StepTimer, this, &UPDAbility_Undermine::Step,
	                                  PDAbilityUndermineStatics::StepSeconds, bLoops);
	return true;
}

void UPDAbility_Undermine::OnDeactivated()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StepTimer);
	}
	M_Stage = EPDUndermineStage::Idle;
	M_Target.Reset();
	APDBurrower* const Burrower = GetBurrower();
	if (not IsValid(Burrower))
	{
		return;
	}
	Burrower->SetAbilityHold(EPDBurrowHold::None);
	Burrower->SetAbilitySoil(TOptional<FVector>());
	Burrower->ClearMobilityRestriction(this);
}

void UPDAbility_Undermine::Step()
{
	APDBurrower* const Burrower = GetBurrower();
	if (not IsValid(Burrower) || Burrower->GetIsLyingDead() || not IsValid(Burrower->GetBite()))
	{
		StopAbility();
		return;
	}
	M_StageSeconds += PDAbilityUndermineStatics::StepSeconds;
	switch (M_Stage)
	{
	case EPDUndermineStage::Travels:
		StepTravels(*Burrower);
		return;
	case EPDUndermineStage::Tunnels:
		StepTunnels(*Burrower);
		return;
	case EPDUndermineStage::Exposed:
		StepExposed(*Burrower);
		return;
	default:
		StopAbility();
	}
}

bool UPDAbility_Undermine::GetIsOrderUnchanged() const
{
	ICommands* const Commands = GetOwnerCommands();
	if (Commands == nullptr || Commands->GetActiveCommandID() != EAbilityID::IdAttack)
	{
		return false;
	}
	const UCommandData* const Data = Commands->GetIsValidCommandData();
	return IsValid(Data) && Data->GetCurrentCommandExecutionSerial() == M_OrderSerial;
}

void UPDAbility_Undermine::StepTravels(APDBurrower& Burrower)
{
	AActor* const Target = M_Target.Get();
	if (not IsValid(FindStructure(Target)) || not GetIsOrderUnchanged()
		|| M_StageSeconds >= PDAbilityUndermineStatics::MaxTravelSeconds)
	{
		StopAbility();
		return;
	}
	if (Burrower.GetBite()->GetIsBeside(*Target))
	{
		StartTunnel(Burrower);
	}
}

void UPDAbility_Undermine::StartTunnel(APDBurrower& Burrower)
{
	M_Stage = EPDUndermineStage::Tunnels;
	M_StageSeconds = 0.f;
	M_SecondsToPuff = 0.f;
	Burrower.SetMobilityRestriction(this, 0.f, 0.f, 0.f);
}

void UPDAbility_Undermine::StepTunnels(APDBurrower& Burrower)
{
	using namespace PDAbilityUndermineStatics;
	AActor* const Target = M_Target.Get();
	if (not IsValid(FindStructure(Target)) || not GetIsOrderUnchanged())
	{
		StopAbility();
		return;
	}
	// The ripple runs on from the Burrower to the foot of the structure.
	const FVector Here = Burrower.GetActorLocation();
	const float Way = FMath::Clamp(M_StageSeconds / TunnelSeconds, 0.f, 1.f);
	Burrower.SetAbilitySoil(FMath::Lerp(Here, GetNearEdge(*Target), Way));
	M_SecondsToPuff -= StepSeconds;
	if (M_SecondsToPuff <= 0.f)
	{
		M_SecondsToPuff = PuffEverySeconds;
		const FBox Box = Target->GetComponentsBoundingBox();
		Burst(Burrower, FVector(FMath::FRandRange(Box.Min.X, Box.Max.X), FMath::FRandRange(Box.Min.Y, Box.Max.Y),
		                        Here.Z), PuffScale);
	}
	// The wall it came for can itself fill its room, so it does not wait for ever.
	if (M_StageSeconds >= TunnelSeconds
		&& (Burrower.GetIsFreeAbove() || M_StageSeconds >= TunnelSeconds + MaxWaitForRoomSeconds))
	{
		StartExposed(Burrower);
	}
}

void UPDAbility_Undermine::StartExposed(APDBurrower& Burrower)
{
	using namespace PDAbilityUndermineStatics;
	M_Stage = EPDUndermineStage::Exposed;
	M_StageSeconds = 0.f;
	bM_HasLunged = false;
	bM_HasStruck = false;
	Burrower.SetAbilityHold(EPDBurrowHold::Out);
	Burrower.SetAbilitySoil(TOptional<FVector>());
	const AActor* const Target = M_Target.Get();
	if (IsValid(Target))
	{
		Burst(Burrower, GetNearEdge(*Target), EruptionScale);
	}
	if (USoundBase* const Sound = Burrower.GetUndermineSound())
	{
		UGameplayStatics::PlaySoundAtLocation(&Burrower, Sound, Burrower.GetActorLocation());
	}
}

void UPDAbility_Undermine::StepExposed(APDBurrower& Burrower)
{
	// From here it is committed: new orders wait until it can dive again.
	if (not bM_HasLunged && M_StageSeconds >= PDWormNumbers::Burrower::RiseSeconds)
	{
		Lunge(Burrower);
	}
	if (not bM_HasStruck && M_StageSeconds >= FPDUndermineRules::GetStrikeDelaySeconds())
	{
		Strike(Burrower);
	}
	if (M_StageSeconds >= PDAbilityUndermineStatics::ExposedSeconds)
	{
		StopAbility();
	}
}

void UPDAbility_Undermine::Lunge(APDBurrower& Burrower)
{
	bM_HasLunged = true;
	const AActor* const Target = M_Target.Get();
	UPDWormAnimInstance* const Body = Burrower.GetWormBody();
	if (not IsValid(Target) || not IsValid(Body))
	{
		return;
	}
	const FVector Place = GetNearEdge(*Target);
	Body->LookAt(Place);
	// Only the look of it; the damage does not wait for the animation.
	Body->Strike(Place, PDWormNumbers::Burrower::StrikeSeconds);
}

void UPDAbility_Undermine::Strike(APDBurrower& Burrower)
{
	bM_HasStruck = true;
	AActor* const Target = M_Target.Get();
	if (not IsValid(FindStructure(Target)))
	{
		return;
	}
	const UHealthComponent* const Health = Target->FindComponentByClass<UHealthComponent>();
	Burst(Burrower, GetNearEdge(*Target), PDAbilityUndermineStatics::EruptionScale);
	// Through the bite, so that a kill counts for its experience.
	Burrower.GetBite()->HurtThroughArmor(*Target, FPDUndermineRules::GetDamage(Health->GetMaxHealth()));
}

FVector UPDAbility_Undermine::GetNearEdge(const AActor& Structure) const
{
	const AActor* const Unit = GetOwner();
	if (not IsValid(Unit))
	{
		return Structure.GetActorLocation();
	}
	const FVector From = Unit->GetActorLocation();
	FVector Edge = Structure.GetComponentsBoundingBox().GetClosestPointTo(From);
	Edge.Z = From.Z;
	return Edge;
}

void UPDAbility_Undermine::Burst(const APDBurrower& Burrower, const FVector& Place, const float Scale) const
{
	if (UNiagaraSystem* const System = Burrower.GetUndermineBurst())
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(&Burrower, System, Place, FRotator::ZeroRotator,
		                                               FVector(Scale));
	}
}
