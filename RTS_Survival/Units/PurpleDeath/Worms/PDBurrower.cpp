// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDBurrower.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "LandscapeProxy.h"
#include "NavigationSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "PDRippleComponent.h"
#include "PDWormNumbers.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/NavCollision/RTSNavCollision.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDBurrower, Log, All);

namespace PDBurrowerStatics
{
	constexpr float LookSeconds = 0.1f;
	// The hull rocks a little when it stops.
	constexpr float StandingSpeedCms = 20.f;

	// Room it needs to break out. It starts above kerbs and rubble, so the ground itself is not in it.
	constexpr float RoomLength = 110.f;
	constexpr float RoomWidth = 70.f;
	constexpr float RoomHeight = 60.f;
	constexpr float RoomAboveGround = 130.f;
	const FVector NavExtent(120.f, 120.f, 300.f);

	constexpr float SoilEverySeconds = 0.3f;
	constexpr float LookFarCm = 900.f;
	const FName HullBlockerName(TEXT("HullBlocker"));
}

APDBurrower::APDBurrower(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

FPDHull APDBurrower::GetHull() const
{
	using namespace PDWormNumbers::Burrower;
	return {ETankSubtype::Tank_PD_Burrower, ArmorFront, ArmorSide, ArmorRear};
}

FPDWormBite APDBurrower::GetBiteNumbers() const
{
	using namespace PDWormNumbers::Burrower;
	FPDWormBite Numbers;
	Numbers.Weapon = TEXT("PD_BurrowerBite");
	Numbers.ReachCm = BiteReachCm;
	Numbers.WindUpSeconds = StrikeSeconds * UPDWormAnimInstance::GetStrikeHitFraction();
	return Numbers;
}

float APDBurrower::GetHuntRange() const
{
	return PDWormNumbers::Burrower::HuntRangeCm;
}

UNiagaraSystem* APDBurrower::GetUndermineBurst() const
{
	return IsValid(UndermineBurst) ? UndermineBurst.Get() : SoilBurst.Get();
}

USoundBase* APDBurrower::GetUndermineSound() const
{
	return UndermineSound;
}

bool APDBurrower::GetIsOut() const
{
	return GetIsPartDeployed(DeployedPartChannels::External);
}

void APDBurrower::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	PostInitializeComponents_CreateRipple();
	OnDeployedPartsChanged.AddUObject(this, &APDBurrower::OnOutChanged);
}

void APDBurrower::PostInitializeComponents_CreateRipple()
{
	if (not IsValid(GetRootComponent()))
	{
		return;
	}
	M_Stones = NewObject<UInstancedStaticMeshComponent>(this, TEXT("Stones"));
	M_Stones->SetupAttachment(GetRootComponent());
	UPDRippleComponent::SetupLoose(*M_Stones);
	M_Stones->SetStaticMesh(StoneMesh);
	M_Stones->RegisterComponent();
	M_Ripple = NewObject<UPDRippleComponent>(this, TEXT("Ripple"));
	M_Ripple->SetupAttachment(GetRootComponent());
	M_Ripple->SetLook(MoundMesh, MoundScale, M_Stones);
	M_Ripple->RegisterComponent();
}

bool APDBurrower::GetIsValidRipple() const
{
	if (IsValid(M_Ripple))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("M_Ripple"), TEXT("APDBurrower::GetIsValidRipple"), this);
	return false;
}

void APDBurrower::SetupWeapons(const int32 OwningPlayer)
{
	Super::SetupWeapons(OwningPlayer);
	const UWorld* const World = GetWorld();
	if (not IsValid(World) || not IsValid(Bite))
	{
		return;
	}
	if (UPDWormAnimInstance* const Body = GetWormBody())
	{
		constexpr bool bShowsHumps = false;
		Body->SetShown(bShowsHumps);
	}
	Bite->SetHoldsBack(true);
	SetIsBelow(true);
	constexpr bool bLoops = true;
	World->GetTimerManager().SetTimer(M_LookTimer, this, &APDBurrower::Look, PDBurrowerStatics::LookSeconds, bLoops);
	// A guest that joins late hears of it before this.
	OnOutChanged();
}

void APDBurrower::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_LookTimer);
		World->GetTimerManager().ClearTimer(M_BelowTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void APDBurrower::Look()
{
	if (not IsUnitAlive() || GetIsLyingDead())
	{
		return;
	}
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		DecideBurrow();
	}
	KeepBodyOut();
	UpdateSoil();
}

void APDBurrower::DecideBurrow()
{
	if (not IsValid(Bite))
	{
		return;
	}
	const EPDBurrowPhase Before = M_Plan.GetPhase();
	const EPDBurrowPhase Phase = M_Plan.Update(MakeLook(), PDBurrowerStatics::LookSeconds);
	if (Phase == Before)
	{
		return;
	}
	UE_LOG(LogPDBurrower, Verbose, TEXT("PD_BURROW %s phase %d"), *GetName(), static_cast<int32>(Phase));
	SetDeployedPart(DeployedPartChannels::External, M_Plan.GetIsOut());
	Bite->SetHoldsBack(not M_Plan.GetMayBite());
	if (not M_Plan.GetIsOut())
	{
		Bite->CancelBite();
	}
}

FPDBurrowLook APDBurrower::MakeLook()
{
	using namespace PDBurrowerStatics;
	FPDBurrowLook Seen;
	Seen.Hold = M_AbilityHold;
	Seen.SecondsStill = M_StandStill.Update(*this, LookSeconds, StandingSpeedCms);
	Seen.bHasPrey = IsValid(Bite->GetPreyBeside());
	Seen.bMustGo = not GetMayStartFight();
	// Only asked when it matters: it searches the world.
	const bool bIsAsking = M_Plan.GetPhase() == EPDBurrowPhase::Below && Seen.bHasPrey && not Seen.bMustGo
		&& Seen.SecondsStill > 0.f;
	Seen.bIsFreeAbove = bIsAsking && GetIsFreeAbove();
	return Seen;
}

bool APDBurrower::GetIsFreeAbove() const
{
	using namespace PDBurrowerStatics;
	UWorld* const World = GetWorld();
	const UNavigationSystemV1* const Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (not IsValid(World) || not IsValid(Navigation))
	{
		return false;
	}
	const FVector Place = GetActorLocation();
	const ANavigationData* const Paths = Navigation->GetNavDataForProps(GetNavAgentPropertiesRef(), Place);
	FNavLocation OnPath;
	if (not Navigation->ProjectPointToNavigation(Place, OnPath, NavExtent, Paths))
	{
		return false;
	}
	FCollisionObjectQueryParams Things;
	for (const ECollisionChannel Channel : {ECC_WorldStatic, ECC_Vehicle, COLLISION_OBJ_ENEMY_HULL, ECC_Destructible})
	{
		Things.AddObjectTypesToQuery(Channel);
	}
	TArray<FOverlapResult> Found;
	const FCollisionQueryParams Params(FName(TEXT("PDBurrowerRoom")), false, this);
	World->OverlapMultiByObjectType(Found, FVector(Place.X, Place.Y, OnPath.Location.Z + RoomAboveGround),
		GetActorQuat(), Things, FCollisionShape::MakeBox(FVector(RoomLength, RoomWidth, RoomHeight)), Params);
	return not Found.ContainsByPredicate([](const FOverlapResult& Thing)
	{
		const AActor* const Actor = Thing.GetActor();
		return IsValid(Actor) && not Actor->IsA<ALandscapeProxy>();
	});
}

void APDBurrower::OnOutChanged()
{
	const bool bIsOut = GetIsOut();
	UWorld* const World = GetWorld();
	if (bM_ShowsOut == bIsOut || GetIsLyingDead() || not IsValid(World))
	{
		return;
	}
	bM_ShowsOut = bIsOut;
	World->GetTimerManager().ClearTimer(M_BelowTimer);
	if (bIsOut)
	{
		M_SoilSeconds = PDWormNumbers::Burrower::RiseSeconds;
		SetIsBelow(false);
		KeepBodyOut();
		return;
	}
	M_SoilSeconds = PDWormNumbers::Burrower::DiveSeconds;
	if (UPDWormAnimInstance* const Body = GetWormBody())
	{
		Body->Dive();
	}
	TWeakObjectPtr<APDBurrower> WeakThis(this);
	constexpr bool bLoops = false;
	World->GetTimerManager().SetTimer(M_BelowTimer, FTimerDelegate::CreateLambda([WeakThis]
	{
		if (WeakThis.IsValid() && not WeakThis->GetIsLyingDead())
		{
			WeakThis->SetIsBelow(true);
		}
	}), PDWormNumbers::Burrower::DiveSeconds, bLoops);
}

void APDBurrower::KeepBodyOut()
{
	UPDWormAnimInstance* const Body = GetWormBody();
	if (not bM_ShowsOut || not IsValid(Body))
	{
		return;
	}
	const AActor* const Prey = IsValid(Bite) ? Bite->GetCurrentTargetActor() : nullptr;
	const FVector Ahead = GetActorLocation() + GetActorForwardVector() * PDBurrowerStatics::LookFarCm;
	// Guests do not know its prey; there it looks at what it strikes.
	const bool bHasPrey = IsValid(Prey);
	if (Body->GetIsCrawling())
	{
		Body->Surface(bHasPrey ? Prey->GetActorLocation() : Ahead);
	}
	else if (bHasPrey)
	{
		Body->LookAt(Prey->GetActorLocation());
	}
}

void APDBurrower::OnBiteStrikes(const FVector& WorldTarget)
{
	if (UPDWormAnimInstance* const Body = GetWormBody())
	{
		Body->LookAt(WorldTarget);
		Body->Strike(WorldTarget, PDWormNumbers::Burrower::StrikeSeconds);
	}
}

void APDBurrower::UpdateSoil()
{
	using namespace PDBurrowerStatics;
	const UPDWormAnimInstance* const Body = GetWormBody();
	if (not GetIsValidRipple() || not IsValid(Body))
	{
		return;
	}
	const TArray<FVector> Holes = Body->GetHolePlaces();
	// Up, the soil lies round its neck; below, it lies over the unit.
	M_Ripple->SetHead(M_AbilitySoil.IsSet() ? *M_AbilitySoil : Holes.IsEmpty() ? GetActorLocation() : Holes.Last());
	M_SoilSeconds -= LookSeconds;
	M_SecondsToSoil -= LookSeconds;
	if (M_SoilSeconds <= 0.f || M_SecondsToSoil > 0.f || IsHidden() || Holes.IsEmpty() || not IsValid(SoilBurst))
	{
		return;
	}
	M_SecondsToSoil = SoilEverySeconds;
	UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, SoilBurst, Holes.Last());
}

void APDBurrower::SetIsBelow(const bool bIsBelow)
{
	if (bM_IsBelow == bIsBelow)
	{
		return;
	}
	bM_IsBelow = bIsBelow;
	SetFooting(bIsBelow ? EVehicleFooting::UnderGround : EVehicleFooting::OnGround);
	SetHullPassesUnder(bIsBelow);
	if (USkeletalMeshComponent* const HitBody = GetHitBody())
	{
		HitBody->SetCollisionEnabled(bIsBelow ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
	}
	if (IsValid(RTSNavCollision) && bIsBelow)
	{
		RTSNavCollision->EnableAffectNavmesh(false);
	}
	UFowComp* const Fow = GetFowComponent();
	if (IsValid(Fow) && GetIsValidRTSComponent())
	{
		// Its enemies have to see the ripple itself. Its own side keeps the icon.
		Fow->SetIsKeptOffMiniMap(bIsBelow && FRTSPlayers::IsHostileToHuman(GetRTSComponent()->GetOwningPlayer()));
	}
}

void APDBurrower::SetHullPassesUnder(const bool bPasses)
{
	if (not IsValid(ChassisMesh))
	{
		return;
	}
	if (not bM_HasHullResponses)
	{
		bM_HasHullResponses = true;
		M_HullResponses = ChassisMesh->GetCollisionResponseToChannels();
	}
	FCollisionResponseContainer Responses = M_HullResponses;
	if (bPasses)
	{
		for (const ECollisionChannel Channel : {ECC_Pawn, ECC_Vehicle, ECC_Destructible, COLLISION_OBJ_PLAYER, COLLISION_OBJ_ENEMY})
		{
			Responses.SetResponse(Channel, ECR_Ignore);
		}
	}
	ChassisMesh->SetCollisionResponseToChannels(Responses);
	for (UPrimitiveComponent* const Part : TInlineComponentArray<UPrimitiveComponent*>(this))
	{
		if (Part->GetFName() == PDBurrowerStatics::HullBlockerName)
		{
			// Its own side it still meets, or a pack of them would end up in one place and come up there.
			const bool bIsEnemyHull = Part->GetCollisionObjectType() == COLLISION_OBJ_ENEMY_HULL;
			Part->SetCollisionResponseToChannel(bIsEnemyHull ? ECC_Vehicle : COLLISION_OBJ_ENEMY_HULL,
				bPasses ? ECR_Ignore : ECR_Block);
		}
	}
}

void APDBurrower::OnUnitIdleAndNoNewCommands()
{
	Super::OnUnitIdleAndNoNewCommands();
	if (bM_IsBelow && IsValid(RTSNavCollision))
	{
		// The parent makes room for it on the paths of others.
		RTSNavCollision->EnableAffectNavmesh(false);
	}
}

void APDBurrower::OnWormDied()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_LookTimer);
		World->GetTimerManager().ClearTimer(M_BelowTimer);
	}
	if (GetIsValidRipple())
	{
		M_Ripple->SetPushes(false);
	}
}
