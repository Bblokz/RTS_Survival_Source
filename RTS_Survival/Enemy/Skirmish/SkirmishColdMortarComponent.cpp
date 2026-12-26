// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishColdMortarComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetFeedback.h"
#include "RTS_Survival/Game/Net/RTSNetRuntimeActorNotes.h"
#include "RTS_Survival/Weapons/Net/VolleyWire.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/FreezeStrike/ColdMortar/ColdMortarLaunchShell.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSettings.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSubsystem.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

namespace SkirmishColdMortarConstants
{
	// How often the component looks for its mortar and whether a strike is due; a strike is a rare event.
	constexpr float ThinkSeconds = 1.f;
	// Socket on the building mesh at the mouth of the barrel, X along the barrel.
	const FName MuzzleSocketName = TEXT("Muzzle");
	// A new mortar this close to the wreck of the last one is going up on it: the wreck makes room.
	constexpr float WreckClearRadius = 2600.f;
}

USkirmishColdMortarComponent::USkirmishColdMortarComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void USkirmishColdMortarComponent::BeginPlay()
{
	Super::BeginPlay();
	const ASkirmishEnemyController* const Controller = Cast<ASkirmishEnemyController>(GetOwner());
	// The Strike Division builds German structures: it never has a Cold Mortar to fire.
	if (not IsValid(Controller) || Controller->GetIsStrikeDivision())
	{
		return;
	}
	constexpr bool bLoop = true;
	GetWorld()->GetTimerManager().SetTimer(M_ThinkTimerHandle, this, &USkirmishColdMortarComponent::Think,
	                                       SkirmishColdMortarConstants::ThinkSeconds, bLoop);
}

void USkirmishColdMortarComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ThinkTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void USkirmishColdMortarComponent::Think()
{
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->War())
	{
		return;
	}
	const ASkirmishEnemyController* const Controller = Cast<ASkirmishEnemyController>(GetOwner());
	if (not IsValid(Controller) || not Controller->GetMayAttack())
	{
		return;
	}
	const UFreezeStrikeSettings* const Settings = GetDefault<UFreezeStrikeSettings>();
	const float Now = GetWorld()->GetTimeSeconds();
	const int32 Player = Controller->GetControlledPlayer();
	constexpr bool bMustStand = true;
	ABuildingExpansion* const Mortar = FindMortar(Player, bMustStand);
	if (Mortar != M_Mortar.Get() || IsValid(Mortar) != bM_HadMortar)
	{
		OnMortarChanged(Mortar, Player);
	}
	RemoveWreckWhenRebuilding(Player);
	NoteVisibleWreck();
	if (not IsValid(Mortar) || Now < M_NextStrikeSeconds || UShieldRailSupplyComponent::GetIsCutOff(Mortar))
	{
		return;
	}

	if (not TryFireStrike(*Mortar, Player))
	{
		// Nothing to aim at: look again a little later instead of every think.
		M_NextStrikeSeconds = Now + Settings->NoTargetRetrySeconds;
		return;
	}
	M_NextStrikeSeconds = Now + Settings->SkirmishMortarSecondsBetweenStrikes
		+ FMath::FRandRange(0.f, FMath::Max(Settings->SkirmishMortarStrikeTimeJitterSeconds, 0.f));
}

void USkirmishColdMortarComponent::OnMortarChanged(ABuildingExpansion* NewMortar, const int32 Player)
{
	const bool bHasMortar = IsValid(NewMortar);
	if (bM_HadMortar && not bHasMortar)
	{
		SpawnWreck();
	}
	if (bHasMortar)
	{
		M_MortarTransform = NewMortar->GetActorTransform();
	}
	// A new or rebuilt mortar waits its first-strike time; a destroyed one takes its memory with it.
	M_Mortar = NewMortar;
	bM_HadMortar = bHasMortar;
	M_RecentTargets.Reset();
	M_NextStrikeSeconds = GetWorld()->GetTimeSeconds()
		+ GetDefault<UFreezeStrikeSettings>()->SkirmishMortarFirstStrikeDelaySeconds;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_COLDMORTAR player=%d mortar=%s"), Player, *GetNameSafe(NewMortar));
}

void USkirmishColdMortarComponent::SpawnWreck()
{
	const UFreezeStrikeSettings* const Settings = GetDefault<UFreezeStrikeSettings>();
	UStaticMesh* const WreckMesh = Settings->MortarWreckMesh.LoadSynchronous();
	if (not IsValid(WreckMesh))
	{
		return;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UClass* const WreckClass = FRTSNetRole::GetIsNetworkedMatch(GetWorld())
		? AColdMortarRemnant::StaticClass() : AStaticMeshActor::StaticClass();
	AStaticMeshActor* const Wreck = GetWorld()->SpawnActor<AStaticMeshActor>(
		WreckClass, M_MortarTransform, SpawnParameters);
	if (not IsValid(Wreck))
	{
		return;
	}
	UStaticMeshComponent* const WreckComponent = Wreck->GetStaticMeshComponent();
	WreckComponent->SetMobility(EComponentMobility::Movable);
	// Dressing only: nothing drives against it and the next mortar may go up on the same ground.
	WreckComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WreckComponent->SetCanEverAffectNavigation(false);
	WreckComponent->SetStaticMesh(WreckMesh);
	Wreck->SetLifeSpan(Settings->MortarWreckSeconds);
	M_Wreck = Wreck;
	bM_WreckNoted = false;
}

AColdMortarRemnant::AColdMortarRemnant()
{
	auto* const Mesh = GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
}

void AColdMortarRemnant::BeginPlay()
{
	Super::BeginPlay();
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	auto* const Mesh = GetDefault<UFreezeStrikeSettings>()->MortarWreckMesh.LoadSynchronous();
	if (IsValid(Mesh) && GetStaticMeshComponent()->SetStaticMesh(Mesh))
	{
		FRTSNetCues::Proof(this, TEXT("ColdMortarWreck"), Mesh->GetName());
	}
}

void USkirmishColdMortarComponent::NoteVisibleWreck()
{
	auto* const Wreck = M_Wreck.Get();
	if (bM_WreckNoted || not Wreck || not FRTSNetRole::GetIsNetworkedMatch(GetWorld())
		|| not FRTSNetFeedback::Allowed(Wreck))
	{
		return;
	}
	// The ledger has no seers filter. Reveal the stationary wreck only upon discovery.
	FRTSNetRuntimeActorNotes::NoteRemnantSpawned(Wreck);
	bM_WreckNoted = true;
	if (const UStaticMesh* const Mesh = Wreck->GetStaticMeshComponent()->GetStaticMesh())
	{
		FRTSNetCues::Proof(Wreck, TEXT("ColdMortarWreck"), Mesh->GetName());
	}
}

void USkirmishColdMortarComponent::RemoveWreckWhenRebuilding(const int32 Player)
{
	if (not M_Wreck.IsValid())
	{
		return;
	}
	constexpr bool bMustStand = false;
	const ABuildingExpansion* const NextMortar = FindMortar(Player, bMustStand);
	if (not IsValid(NextMortar)
		|| FVector::Dist2D(NextMortar->GetActorLocation(), M_Wreck->GetActorLocation())
		> SkirmishColdMortarConstants::WreckClearRadius)
	{
		return;
	}
	M_Wreck->Destroy();
	M_Wreck = nullptr;
}

ABuildingExpansion* USkirmishColdMortarComponent::FindMortar(const int32 Player, const bool bMustStand) const
{
	for (TActorIterator<ABuildingExpansion> Building(GetWorld()); Building; ++Building)
	{
		if (Building->GetBuildingExpansionType() == EBuildingExpansionType::BTX_RusColdMortar
			&& Building->IsUnitAlive() && (not bMustStand || Building->GetIsStanding())
			&& FRTSPlayers::GetOwningPlayerOfActor(*Building) == Player)
		{
			return *Building;
		}
	}
	return nullptr;
}

bool USkirmishColdMortarComponent::TryFireStrike(const ABuildingExpansion& Mortar, const int32 Player)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	UFreezeStrikeSubsystem* const FreezeStrikes = UFreezeStrikeSubsystem::Get(this);
	if (not IsValid(FreezeStrikes))
	{
		return false;
	}
	FVector TargetLocation = FVector::ZeroVector;
	bool bIsStructureTarget = false;
	if (not TryFireStrike_PickTarget(Player, TargetLocation, bIsStructureTarget))
	{
		return false;
	}
	FFreezeStrikeOrder Order;
	Order.FiringPlayer = Player;
	Order.bAffectsStructures = true;
	const uint64 Ticket = FCoopEnemyPolicy::AppliesTo(this) ? FCoopEnemyPolicy::Active->Strike(TEXT("ColdMortar"),TargetLocation) : 0;
	if (FCoopEnemyPolicy::AppliesTo(this) && not Ticket)
	{
		return false;
	}
	if (not FreezeStrikes->FireStrikeAt(TargetLocation, Order))
	{
		if (FCoopEnemyPolicy::AppliesTo(this))
		{
			FCoopEnemyPolicy::Active->EffectEnded(Ticket);
		}
		return false;
	}

	ShowLaunch(Mortar);
	TryFireStrike_RememberTarget(TargetLocation);
	++M_StrikesFired;
	bM_WasLastStrikeAtStructure = bIsStructureTarget;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_COLDMORTAR player=%d fired strike=%d kind=%s target=(%.0f, %.0f)"),
	       Player, M_StrikesFired, bIsStructureTarget ? TEXT("structure") : TEXT("units"), TargetLocation.X,
	       TargetLocation.Y);
	return true;
}

bool USkirmishColdMortarComponent::TryFireStrike_PickTarget(const int32 Player, FVector& OutTargetLocation,
                                                            bool& bOutIsStructure) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	const UFreezeStrikeSubsystem* const FreezeStrikes = UFreezeStrikeSubsystem::Get(this);
	if (not IsValid(FreezeStrikes))
	{
		return false;
	}
	bOutIsStructure = FreezeStrikes->TryPickStructureTarget(Player, M_RecentTargets, OutTargetLocation);
	if (bOutIsStructure)
	{
		return true;
	}
	return FreezeStrikes->TryPickUnitTarget(Player, OutTargetLocation);
}

void USkirmishColdMortarComponent::TryFireStrike_RememberTarget(const FVector& TargetLocation)
{
	M_LastTargetLocation = TargetLocation;
	const int32 TargetsRemembered = FMath::Max(GetDefault<UFreezeStrikeSettings>()->RecentTargetsRemembered, 0);
	M_RecentTargets.Add(TargetLocation);
	const int32 TargetsTooMany = M_RecentTargets.Num() - TargetsRemembered;
	if (TargetsTooMany > 0)
	{
		M_RecentTargets.RemoveAt(0, TargetsTooMany);
	}
}

namespace ColdMortarReplay
{
	AColdMortarLaunchShell* Launch(UWorld& World, const FVector& Location, const FVector& Direction)
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AColdMortarLaunchShell* const LaunchShell = World.SpawnActor<AColdMortarLaunchShell>(
			AColdMortarLaunchShell::StaticClass(), Location, Direction.Rotation(), SpawnParameters);
		if (IsValid(LaunchShell))
		{
			LaunchShell->Launch(Location, Direction);
		}
		return LaunchShell;
	}

	void Play(const FRTSNetCuePlayArgs& Args)
	{
		const float Climb = GetDefault<UFreezeStrikeSettings>()->MortarShellClimbSeconds;
		if (Args.bEndStateOnly || not Args.Cue.Point.IsSet() || Args.LateSeconds >= Climb)
		{
			return;
		}
		const FVector Direction = RTSVolleyWire::Rotation(Args.Cue.Amount).Vector();
		auto* const Shell = Launch(Args.World, Args.Cue.Point.GetValue(), Direction);
		if (IsValid(Shell) && Args.LateSeconds > 0.f)
		{
			Shell->Tick(Args.LateSeconds);
			Shell->SetLifeSpan(Climb - Args.LateSeconds);
		}
	}
}

namespace ColdMortarReplay
{
	const bool Registered = []()
	{
		FRTSNetCues::Register(ERTSNetCue::ColdMortarShell, Play);
		return true;
	}();
}

void USkirmishColdMortarComponent::ShowLaunch(const ABuildingExpansion& Mortar) const
{
	FVector MuzzleLocation = FVector::ZeroVector;
	FVector LaunchDirection = FVector::UpVector;
	GetMuzzle(Mortar, MuzzleLocation, LaunchDirection);
	if (not IsValid(ColdMortarReplay::Launch(*GetWorld(), MuzzleLocation, LaunchDirection)))
	{
		return;
	}
	FRTSNetCue Cue;
	Cue.Kind = ERTSNetCue::ColdMortarShell;
	Cue.Point = MuzzleLocation;
	Cue.Amount = RTSVolleyWire::Pack(LaunchDirection.Rotation(), 0);
	FRTSNetCues::Note(Mortar, Cue, ERTSNetCueAudience::Seers);
}

void USkirmishColdMortarComponent::GetMuzzle(const ABuildingExpansion& Mortar, FVector& OutLocation,
                                             FVector& OutDirection) const
{
	const UStaticMeshComponent* const BuildingMesh = Mortar.GetBuildingMeshComponent();
	if (IsValid(BuildingMesh) && BuildingMesh->DoesSocketExist(SkirmishColdMortarConstants::MuzzleSocketName))
	{
		OutLocation = BuildingMesh->GetSocketLocation(SkirmishColdMortarConstants::MuzzleSocketName);
		OutDirection = BuildingMesh->GetSocketRotation(SkirmishColdMortarConstants::MuzzleSocketName).Vector();
		return;
	}
	FVector Origin = FVector::ZeroVector;
	FVector Extent = FVector::ZeroVector;
	constexpr bool bOnlyCollidingComponents = false;
	Mortar.GetActorBounds(bOnlyCollidingComponents, Origin, Extent);
	OutLocation = Origin + FVector(0.f, 0.f, Extent.Z);
	OutDirection = FVector::UpVector;
}
