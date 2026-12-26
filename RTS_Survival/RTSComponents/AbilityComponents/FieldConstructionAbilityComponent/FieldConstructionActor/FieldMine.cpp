// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/Game/Net/Vision/RTSVisionBindings.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/WorldSubSystem/AnimatedTextWorldSubsystem.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/RTSVerticalAnimatedText/RTSVerticalAnimatedText.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
// Used for weak pointer capture from GetEnemyController.
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleDamageEvent.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "TimerManager.h"
#include "RTS_Survival/Navigation/RTSNavAgents/IRTSNavAgent/IRTSNavAgent.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

AFieldMine::AFieldMine(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void AFieldMine::ConcealMine()
{
	if (FRTSVisionBindings::Enabled(*this))
	{
		return;
	}
	if (not GetIsValidFieldConstructionMesh())
	{
		return;
	}
	FieldConstructionMesh->SetHiddenInGame(true);
	FieldConstructionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AFieldMine::BeginPlay()
{
	Super::BeginPlay();

	BeginPlay_SetupMineMeshCollision();
	if (FRTSVisionBindings::Matches)
	{
		if (auto* Vision = FRTSVisionBindings::Find(GetWorld()))
		{
			Vision->Track(*this);
		}
	}
	BeginPlay_CacheAnimatedTextSubsystem();
	BeginPlay_SetupTriggerSphere();

	if (not GetIsValidRTSComponent())
	{
		return;
	}
	const int32 OwningPlayer = M_RTSComponent->GetOwningPlayer();
	if (FRTSPlayers::IsHumanPlayer(OwningPlayer))
	{
		M_DamageCauserController = FRTSPlayerStates::GetControllerOfPlayer(this, OwningPlayer);
		return;
	}
	// The controller of the AI player that laid the mine; an unset owner keeps using the first AI player's.
	const int32 ControllerPlayer = FRTSPlayers::IsValidAIPlayer(OwningPlayer) ? OwningPlayer : FRTSPlayers::EnemySeat();
	M_DamageCauserController = FRTS_Statics::GetEnemyControllerForPlayer(this, ControllerPlayer);
}

void AFieldMine::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	M_RTSComponent = FindComponentByClass<URTSComponent>();
	M_TriggerSphere = FindComponentByClass<USphereComponent>();
}

void AFieldMine::OnUnitDies(const ERTSDeathType /*DeathType*/)
{
	if (not IsUnitAlive())
	{
		return;
	}

	// Do not call Super because mines use their normal detonation path for death handling.
	SetUnitDying();
	HandleMineDetonation();
}

void AFieldMine::BeginPlay_SetupMineMeshCollision()
{
	if (not GetIsValidFieldConstructionMesh())
	{
		return;
	}

	if (not GetIsValidRTSComponent())
	{
		return;
	}

	constexpr bool bBlockAlliedProjectiles = true;
	constexpr bool bOverlapTanks = false;
	FRTS_CollisionSetup::SetupFieldConstructionMeshCollision(
		FieldConstructionMesh,
		M_RTSComponent->GetOwningPlayer(),
		bBlockAlliedProjectiles,
		bOverlapTanks);
	FieldConstructionMesh->SetCollisionResponseToChannel(COLLISION_OBJ_PROJECTILE, ECR_Block);
}

void AFieldMine::BeginPlay_CacheAnimatedTextSubsystem()
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(TEXT("AFieldMine::BeginPlay_CacheAnimatedTextSubsystem - World is invalid."));
		return;
	}

	UAnimatedTextWorldSubsystem* Subsystem = World->GetSubsystem<UAnimatedTextWorldSubsystem>();
	if (not IsValid(Subsystem))
	{
		RTSFunctionLibrary::ReportError(TEXT("AFieldMine failed to cache AnimatedTextWorldSubsystem."));
		return;
	}

	M_AnimatedTextSubsystem = Subsystem;
}

void AFieldMine::BeginPlay_SetupTriggerSphere()
{
	if (not GetIsValidRTSComponent())
	{
		return;
	}

	if (not GetIsValidTriggerSphere())
	{
		return;
	}

	if (FRTSVisionBindings::Enabled(*this) && FRTSNetRole::GetIsConnectedClient(*this))
	{
		M_TriggerSphere->SetGenerateOverlapEvents(false);
		M_TriggerSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return;
	}
	FRTS_CollisionSetup::SetupFieldMineTriggerCollision(M_TriggerSphere);
	M_TriggerSphere->OnComponentBeginOverlap.AddDynamic(this, &AFieldMine::OnMineTriggerOverlap);
}

void AFieldMine::OnMineTriggerOverlap(UPrimitiveComponent* /*OverlappedComponent*/, AActor* OtherActor,
                                      UPrimitiveComponent* OtherComp, int32 /*OtherBodyIndex*/, bool /*bFromSweep*/,
                                      const FHitResult& /*SweepResult*/)
{
	// A client sets off no mine: the mine stays armed until the host's detonation arrives.
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (bM_HasTriggered)
	{
		return;
	}

	if (not IsValid(OtherActor))
	{
		return;
	}

	if (OtherActor == this)
	{
		return;
	}

	// The trigger sees the units of every player; only those the mine's owner fights right now set it off.
	if (not FRTSPlayerCollision::IsHitDamageableByPlayer(OtherActor, OtherComp, GetMineOwningPlayer()))
	{
		return;
	}

	if (not DoesNavAgentTriggerMine(*OtherActor))
	{
		return;
	}

	TriggerMineForActor(OtherActor);
}

void AFieldMine::TriggerMineForActor(AActor* TriggeringActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		FRTSNetEventNotes::NoteOneShot(ERTSNetOneShot::MineTrigger, this, GetActorLocation(), 0);
		if (auto* Vision = FRTSVisionBindings::Find(GetWorld()))
		{
			Vision->NoteTrigger(false);
			// Contact is the first physical reveal. Merely seeing terrain never grants mine knowledge.
			const int32 Viewer = FRTSPlayers::GetOwningPlayerOfActor(TriggeringActor);
			if (FRTSPlayers::IsOnHumanTeam(Viewer))
			{
				Vision->Reveal(*this, uint8(Viewer), 0);
			}
		}
	}
	bM_HasTriggered = true;
	M_TargetActor = TriggeringActor;
	M_CachedDamage = CalculateMineDamage();

	if (GetIsValidTriggerSphere())
	{
		M_TriggerSphere->SetGenerateOverlapEvents(false);
		M_TriggerSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	const float TriggerDelaySeconds = PlayTriggerSound() - MineSettings.SubtractedTime;
	if (TriggerDelaySeconds <= 0.f)
	{
		HandleMineDetonation();
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		RTSFunctionLibrary::ReportError(TEXT("AFieldMine::TriggerMineForActor - World invalid when arming mine."));
		return;
	}

	World->GetTimerManager().SetTimer(
		M_DetonationTimerHandle,
		this,
		&AFieldMine::HandleMineDetonation,
		TriggerDelaySeconds,
		false);
}

bool AFieldMine::DetonateUnderRoller(AActor& RollerVehicle)
{
	if (bM_HasTriggered || not IsUnitAlive()
		|| (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld())))
	{
		return false;
	}
	bM_HasTriggered = true;
	// The target is left out of the blast; without damage for it, it takes no direct hit either.
	M_TargetActor = &RollerVehicle;
	M_CachedDamage = 0.f;
	if (GetIsValidTriggerSphere())
	{
		M_TriggerSphere->SetGenerateOverlapEvents(false);
		M_TriggerSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	HandleMineDetonation();
	return true;
}

void AFieldMine::HandleMineDetonation()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (FRTSVisionBindings::Matches)
	{
		if (auto* Vision = FRTSVisionBindings::Find(GetWorld()))
		{
			Vision->Retire(*this);
		}
	}
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		FRTSNetEventNotes::NoteDeath(*this, FRTSNetDeathLook());
	}
	// No damage: a mine roller set it off, so there is no hit and no number to show.
	if (M_TargetActor.IsValid() && M_CachedDamage > 0.f)
	{
		const FVector Location = M_TargetActor->GetActorLocation();
		ApplyDirectDamage(*M_TargetActor.Get());
		ShowMineDamageText(Location);
		if (FRTSPlayerStates::NetworkWorlds && M_TargetActor.IsValid())
		{
			FRTSNetCue Cue;
			Cue.Kind = ERTSNetCue::MineDamage;
			Cue.Amount = FMath::RoundToInt(M_CachedDamage);
			Cue.Point = Location;
			FRTSNetCues::Note(*M_TargetActor.Get(), Cue, ERTSNetCueAudience::Seers);
		}
	}

	ApplyAoeDamage(GetActorLocation());
	SpawnCollapseFx();

	Destroy();
}

bool AFieldMine::DoesNavAgentTriggerMine(const AActor& OtherActor) const
{
	const IRTSNavAgentInterface* NavAgentInterface = Cast<IRTSNavAgentInterface>(&OtherActor);
	if (not NavAgentInterface)
	{
		return false;
	}

	return ShouldTriggerForNavAgent(*NavAgentInterface);
}

bool AFieldMine::ShouldTriggerForNavAgent(const IRTSNavAgentInterface& NavAgentInterface) const
{
	const ERTSNavAgents NavAgentType = NavAgentInterface.GetRTSNavAgentType();
	if (MineSettings.TriggeringNavAgents.Num() <= 0)
	{
		return true;
	}

	return MineSettings.TriggeringNavAgents.Contains(NavAgentType);
}

int32 AFieldMine::GetMineOwningPlayer() const
{
	if (not GetIsValidRTSComponent())
	{
		// No match owner means no hostile targets.
		return FRTSPlayers::CommandOwner(INDEX_NONE);
	}

	return M_RTSComponent->GetOwningPlayer();
}

float AFieldMine::PlayTriggerSound() const
{
	if (not IsValid(MineSettings.TriggerSound))
	{
		return 0.f;
	}

	const float TriggerDuration = FMath::Max(MineSettings.TriggerSound->GetDuration(), 0.f);
	UGameplayStatics::PlaySoundAtLocation(
		this,
		MineSettings.TriggerSound,
		GetActorLocation(),
		FRotator::ZeroRotator,
		1.f,
		1.f,
		0.f,
		MineSettings.SoundAttenuation,
		MineSettings.SoundConcurrency);

	return TriggerDuration;
}

float AFieldMine::CalculateMineDamage() const
{
	using DeveloperSettings::GameBalance::Weapons::DamageFluxPercentage;
	return FRTSWeaponHelpers::GetDamageWithFlux(
		MineSettings.AverageDamage,
		static_cast<int32>(DamageFluxPercentage));
}

void AFieldMine::ApplyDirectDamage(AActor& TargetActor)
{
	if (M_CachedDamage <= 0.f)
	{
		return;
	}

	FDamageEvent BasicDamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	UArmorCalculation* TargetArmor = TargetActor.FindComponentByClass<UArmorCalculation>();
	RTS_MAPTEST_DAMAGE_ATTACKER_SCOPE(GetMineOwningPlayer());
	if (not IsValid(TargetArmor))
	{
		TargetActor.TakeDamage(M_CachedDamage, BasicDamageEvent, GetInstigatorController(), this);
		return;
	}

	// Direct mine hit: the running gear nearest the mine rolls once, after the accepted hull damage.
	FVehicleModuleDamageEvent MineDamageEvent = FVehicleModuleDamageEvent::MakeExplosionEvent(
		TargetArmor, EVehicleModuleDelivery::Mine, GetActorLocation(), M_CachedDamage, GetUniqueID(),
		BasicDamageEvent.DamageTypeClass);
	TargetActor.TakeDamage(M_CachedDamage, MineDamageEvent, GetInstigatorController(), this);
}

void AFieldMine::ApplyAoeDamage(const FVector& Epicenter)
{
	if (MineSettings.AOERange <= 0.f)
	{
		return;
	}

	if (MineSettings.AOEDamage <= 0.f)
	{
		return;
	}

	const TArray<TWeakObjectPtr<AActor>> ActorsToIgnore = BuildActorsToIgnore();

	FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(
		M_DamageCauserController.IsValid() ? M_DamageCauserController.Get() : this,
		Epicenter,
		MineSettings.AOERange,
		MineSettings.AOEDamage,
		MineSettings.AOEFallOffScaler,
		MineSettings.FullArmorPen,
		MineSettings.ArmorPenFallOff,
		MineSettings.MaxArmorPen,
		ERTSDamageType::Kinetic,
		FAoeInstigator::HostilesOf(GetMineOwningPlayer()),
		EShieldDamageSource::Mine,
		ActorsToIgnore,
		// The mine splash is opt-in; the directly triggered victim is excluded from the AOE.
		EVehicleModuleSplashPolicy::DamageExternalModules);
}

void AFieldMine::ShowMineDamageText(const FVector& TextLocation) const
{
	if (not GetIsValidAnimatedTextSubsystem())
	{
		return;
	}
	ShowDamageText(*M_AnimatedTextSubsystem.Get(), FMath::RoundToInt(M_CachedDamage), TextLocation);
}

void AFieldMine::ShowDamageText(const UAnimatedTextWorldSubsystem& Texts, const int32 RoundedDamage,
                                const FVector& TextLocation)
{
	UAnimatedTextWidgetPoolManager* AnimatedTextPoolManager = Texts.GetAnimatedTextWidgetPoolManager();
	if (not IsValid(AnimatedTextPoolManager))
	{
		RTSFunctionLibrary::ReportError(TEXT("AFieldMine missing AnimatedTextWidgetPoolManager."));
		return;
	}

	const FString DamageText = FString::Printf(TEXT("<Text_Bad14>%d Mine Damage</>"), RoundedDamage);
	constexpr bool bAutoWrap = false;
	constexpr float WrapWidth = 0.f;
	const TEnumAsByte<ETextJustify::Type> Justification = ETextJustify::Type::Center;
	const FRTSVerticalAnimTextSettings TextSettings;

	AnimatedTextPoolManager->ShowAnimatedText(
		DamageText,
		TextLocation,
		bAutoWrap,
		WrapWidth,
		Justification,
		TextSettings);
}

void AFieldMine::SpawnCollapseFx() const
{
	MineSettings.CollapseFX.CreateFX(this);
}

TArray<TWeakObjectPtr<AActor>> AFieldMine::BuildActorsToIgnore() const
{
	TArray<TWeakObjectPtr<AActor>> ActorsToIgnore;
	ActorsToIgnore.Add(const_cast<AFieldMine*>(this));

	if (M_TargetActor.IsValid())
	{
		ActorsToIgnore.Add(M_TargetActor);
	}

	return ActorsToIgnore;
}

bool AFieldMine::GetIsValidRTSComponent() const
{
	if (IsValid(M_RTSComponent))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_RTSComponent",
		"AFieldMine::GetIsValidRTSComponent",
		this);
	return false;
}

bool AFieldMine::GetIsValidTriggerSphere() const
{
	if (IsValid(M_TriggerSphere))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_TriggerSphere",
		"AFieldMine::GetIsValidTriggerSphere",
		this);
	return false;
}

void AFieldMine::NetCopy_ShowDamage(const FRTSNetCuePlayArgs& Args)
{
	const auto* const Texts = Args.World.GetSubsystem<UAnimatedTextWorldSubsystem>();
	if (Args.bEndStateOnly || not IsValid(Texts) || not Args.Cue.Point.IsSet())
	{
		return;
	}
	ShowDamageText(*Texts, Args.Cue.Amount, Args.Cue.Point.GetValue());
}

namespace RTSFieldMineCue
{
	const bool Registered = []
	{
		FRTSNetCues::Register(ERTSNetCue::MineDamage, AFieldMine::NetCopy_ShowDamage);
		return true;
	}();
}

bool AFieldMine::GetIsValidAnimatedTextSubsystem() const
{
	if (M_AnimatedTextSubsystem.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportError(TEXT("AFieldMine: AnimatedTextWorldSubsystem not cached correctly."));
	return false;
}

void AFieldMine::NetCopy_Trigger() const
{
	if (auto* Vision = FRTSVisionBindings::Find(GetWorld()))
	{
		Vision->NoteTrigger(true);
	}
	PlayTriggerSound();
}

void AFieldMine::NetCopy_PlayDeath(const FRTSNetDeathLook& Look, const float Late)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	SpawnCollapseFx();
	FRTSNetClientDeaths::EndActor(*this);
}
