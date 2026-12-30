// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDAbility_Settle.h"

#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySpawn.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilitySubsystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDCloudComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDFogBlindBehaviour.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDFogCoverComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDSporeFog.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDSwarm.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace PDAbilitySettleStatics
{
	// ---- Balance: first values, not looked at by the owner yet. ----
	constexpr int32 CooldownSeconds = 45;
	// Shorter than the cooldown, so one Spore Fog keeps one bank at most.
	constexpr float BankSeconds = 20.f;
	static_assert(BankSeconds < CooldownSeconds);
	// As wide as the Spore Fog itself, for damage, blinding and hiding.
	constexpr float RadiusCm = PDUnitNumbers::SporeFog::EffectRadiusCm;

	// Glass spicules. A Jäger has 160 health and loses 120 if he stays the whole time; a Purple Swarm does 22 a second.
	constexpr float SpiculeSoldierDamagePerSecond = 6.f;
	// Heavy armour with a flat damage reduction shrugs most of this off.
	constexpr float SpiculeVehicleDamagePerSecond = 3.f;
	constexpr float PulseSeconds = 1.f;
	static_assert(PulseSeconds < PDUnitNumbers::SporeFog::HideSeconds && PulseSeconds < PDUnitNumbers::SporeFog::BlindSeconds);

	// The two small swarms, one after the other.
	constexpr float FirstSwarmSeconds = 5.f;
	constexpr float SecondSwarmSeconds = 12.f;
	constexpr float SwarmLifeSeconds = 20.f;
	constexpr float SwarmScale = 0.6f;
	// Shares of a grown Purple Swarm.
	constexpr float SwarmHealthShare = 0.35f;
	constexpr float SwarmBiteShare = 0.4f;
	constexpr float SwarmSideCm = 250.f;

	// ---- Looks ----
	constexpr float SettleSeconds = 2.f;
	// Lower and thinner than the drifting body, so the two can be told apart.
	constexpr float SettledShare = 0.75f;
	constexpr float ThinOutSeconds = 4.f;
	// The cloud glows like fire from a loss of 0.01 at once.
	constexpr float MostLossPerStep = 0.009f;
	// The same as the Spore Fog: its own side sees what stands in it, the others hardly.
	constexpr float VeilForFriends = 0.55f;
	constexpr float VeilForHostiles = 0.9f;
	// The same as APDSporeFog::GetLook.
	constexpr float CellCm = 150.f;
	constexpr float LookRadiusCm = 75.f;
	constexpr float ClearanceCm = 150.f;

	const TCHAR* const SwarmBlueprint = TEXT("PurpleSwarm/BP_PD_PurpleSwarm");
}

namespace
{
	const FPDAbilityRegistrar GRegisterPDSettle(
		[](const AActor& Actor) { return Actor.IsA<APDSporeFog>(); },
		[]() -> UClass* { return UPDAbility_Settle::StaticClass(); });
}

FName PDAbilitySettleRules::GetSmallSwarmTag()
{
	return FName(TEXT("PDSmallSwarm"));
}

float PDAbilitySettleRules::GetBankSeconds()
{
	return PDAbilitySettleStatics::BankSeconds;
}

float PDAbilitySettleRules::GetCooldownSeconds()
{
	return PDAbilitySettleStatics::CooldownSeconds;
}

float PDAbilitySettleRules::GetSwarmSeconds(const int32 Index)
{
	return Index <= 0 ? PDAbilitySettleStatics::FirstSwarmSeconds : PDAbilitySettleStatics::SecondSwarmSeconds;
}

float PDAbilitySettleRules::GetDamagePerSecond(const bool bIsSoldier, const bool bIsVehicle)
{
	if (bIsSoldier)
	{
		return PDAbilitySettleStatics::SpiculeSoldierDamagePerSecond;
	}
	return bIsVehicle ? PDAbilitySettleStatics::SpiculeVehicleDamagePerSecond : 0.f;
}

float PDAbilitySettleRules::GetShareWanted(const float AgeSeconds)
{
	using namespace PDAbilitySettleStatics;
	const float ThinFrom = BankSeconds - ThinOutSeconds;
	if (AgeSeconds >= ThinFrom)
	{
		return FMath::Lerp(SettledShare, 0.f, FMath::Clamp((AgeSeconds - ThinFrom) / ThinOutSeconds, 0.f, 1.f));
	}
	return FMath::Lerp(1.f, SettledShare, FMath::Clamp(AgeSeconds / SettleSeconds, 0.f, 1.f));
}

float PDAbilitySettleRules::StepShare(const float Current, const float AgeSeconds)
{
	return FMath::Max(GetShareWanted(AgeSeconds), Current - PDAbilitySettleStatics::MostLossPerStep);
}

// ---- The bank ----

APDSettledFogBank::APDSettledFogBank()
{
	PrimaryActorTick.bCanEverTick = true;
	SetCanBeDamaged(false);
	M_Cloud = CreateDefaultSubobject<UPDCloudComponent>(TEXT("Cloud"));
	SetRootComponent(M_Cloud);
}

void APDSettledFogBank::SettleFrom(APDSporeFog& Body, const uint8 Player)
{
	M_Player = Player;
	M_Body = &Body;
	if (const UPDCloudComponent* const Source = Body.GetCloud(); IsValid(Source))
	{
		SettleFrom_CopyLook(*Source);
	}
	SetLifeSpan(PDAbilitySettleStatics::BankSeconds);
	SettleFrom_StartTimers();
}

void APDSettledFogBank::SettleFrom_CopyLook(const UPDCloudComponent& Source)
{
	using namespace PDAbilitySettleStatics;
	if (not IsValid(M_Cloud))
	{
		return;
	}
	// Without a mesh the bank is only not seen; it works the same.
	M_Cloud->SetStaticMesh(Source.GetStaticMesh());
	for (int32 Slot = 0; Slot < Source.GetNumMaterials(); ++Slot)
	{
		// The body's skins are its own live instances: sharing them would draw the body where the bank is.
		UMaterialInterface* Skin = Source.GetMaterial(Slot);
		if (const UMaterialInstanceDynamic* const Live = Cast<UMaterialInstanceDynamic>(Skin))
		{
			Skin = Live->Parent;
		}
		M_Cloud->SetMaterial(Slot, Skin);
	}
	FPDCloudLook Look;
	Look.CellCm = CellCm;
	Look.LookRadiusCm = LookRadiusCm;
	Look.ClearanceCm = ClearanceCm;
	Look.bLiesOverWalls = false;
	// Another number than the body's, so the two do not roll alike.
	constexpr int32 Numbers = 500;
	M_Cloud->StartCloud(Look, static_cast<int32>(GetUniqueID() % Numbers));
	const bool bIsHostile = FRTSPlayers::AreHostile(M_Player, FRTSPlayerStates::GetLocalPlayer(this));
	M_Cloud->SetVeil(bIsHostile ? VeilForHostiles : VeilForFriends);
}

void APDSettledFogBank::SettleFrom_StartTimers()
{
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	FTimerManager& Timers = World->GetTimerManager();
	Timers.SetTimer(M_PulseTimer, this, &APDSettledFogBank::Pulse, PDAbilitySettleStatics::PulseSeconds, true);
	for (int32 Index = 0; Index < PDAbilitySettleRules::NumSwarms; ++Index)
	{
		Timers.SetTimer(M_SwarmTimers[Index],
		                FTimerDelegate::CreateUObject(this, &APDSettledFogBank::SpawnSmallSwarm, Index),
		                PDAbilitySettleRules::GetSwarmSeconds(Index), false);
	}
	Pulse();
}

void APDSettledFogBank::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	M_AgeSeconds += DeltaSeconds;
	if (not IsValid(M_Cloud))
	{
		return;
	}
	M_Share = PDAbilitySettleRules::StepShare(M_Share, M_AgeSeconds);
	M_Cloud->SetHealthShare(M_Share);
	M_Cloud->UpdateCloud(DeltaSeconds);
}

void APDSettledFogBank::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	Super::EndPlay(EndPlayReason);
}

void APDSettledFogBank::Pulse()
{
	using namespace PDAbilitySettleStatics;
	const TWeakObjectPtr<APDSettledFogBank> WeakThis = this;
	// A unit is found once for each of its parts.
	const TSharedRef<TSet<TWeakObjectPtr<AActor>>> Pricked = MakeShared<TSet<TWeakObjectPtr<AActor>>>();
	FRTS_AOE::ApplyToActorsAsync(this, GetActorLocation(), RadiusCm, FAoeInstigator::HostilesOf(M_Player),
	                             [WeakThis, Pricked](AActor& Unit)
	                             {
		                             if (WeakThis.IsValid() && not Pricked->Contains(&Unit))
		                             {
			                             Pricked->Add(&Unit);
			                             UPDFogBlindBehaviour::ApplyTo(Unit);
			                             WeakThis->Prick(Unit);
		                             }
	                             });
	FRTS_AOE::ApplyToActorsAsync(this, GetActorLocation(), RadiusCm, FAoeInstigator::AlliesOf(M_Player),
	                             [](AActor& Unit) { UPDFogCoverComponent::Cover(Unit); });
}

void APDSettledFogBank::Prick(AActor& Victim)
{
	const float DamagePerSecond = PDAbilitySettleRules::GetDamagePerSecond(Victim.IsA<ASquadUnit>(),
	                                                                      Victim.IsA<ATankMaster>());
	if (DamagePerSecond <= 0.f)
	{
		return;
	}
	const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	AActor* const Causer = M_Body.IsValid() ? M_Body.Get() : this;
	(void)Victim.TakeDamage(DamagePerSecond * PDAbilitySettleStatics::PulseSeconds, DamageEvent, nullptr, Causer);
}

void APDSettledFogBank::SpawnSmallSwarm(const int32 Index)
{
	using namespace PDAbilitySettleStatics;
	UWorld* const World = GetWorld();
	UClass* const SwarmClass = PDAbilitySpawn::LoadUnitClass(SwarmBlueprint);
	if (World == nullptr || SwarmClass == nullptr)
	{
		RTSFunctionLibrary::ReportError(TEXT("Settle: no Blueprint for the small Purple Swarm"));
		return;
	}
	// Not PDAbilitySpawn::SpawnShortLived: that needs a living parent, and the bank outlives its body.
	const FVector Side(0.f, Index == 0 ? SwarmSideCm : -SwarmSideCm, 0.f);
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AActor* const Swarm = World->SpawnActor<AActor>(SwarmClass, FTransform(GetActorLocation() + Side), Parameters);
	if (IsValid(Swarm))
	{
		MakeSmall(*Swarm);
	}
}

void APDSettledFogBank::MakeSmall(AActor& Swarm) const
{
	using namespace PDAbilitySettleStatics;
	// Before anything else: the abilities are handed out a moment later and leave the tagged ones alone.
	Swarm.Tags.AddUnique(PDAbilitySettleRules::GetSmallSwarmTag());
	if (URTSComponent* const RTS = Swarm.FindComponentByClass<URTSComponent>())
	{
		RTS->SetOwningPlayerRuntime(M_Player);
	}
	Swarm.SetActorScale3D(FVector(SwarmScale));
	Swarm.SetLifeSpan(SwarmLifeSeconds);
	if (UHealthComponent* const Health = Swarm.FindComponentByClass<UHealthComponent>())
	{
		Health->SetMaxHealth(Health->GetMaxHealth() * SwarmHealthShare);
	}
	APDSwarm* const Brood = Cast<APDSwarm>(&Swarm);
	if (Brood == nullptr)
	{
		return;
	}
	Brood->SetBiteShare(SwarmBiteShare);
	const UPDCloudComponent* const Cloud = Brood->GetCloud();
	if (not IsValid(Cloud))
	{
		return;
	}
	// The shader places the bodies itself and ignores the actor's scale; "Spread" does nothing until it has it.
	for (int32 Slot = 0; Slot < Cloud->GetNumMaterials(); ++Slot)
	{
		if (UMaterialInstanceDynamic* const Skin = Cast<UMaterialInstanceDynamic>(Cloud->GetMaterial(Slot)))
		{
			Skin->SetScalarParameterValue(TEXT("Spread"), SwarmScale);
		}
	}
}

// ---- The ability ----

FText UPDAbility_Settle::GetDisplayName() const
{
	return NSLOCTEXT("PDAbility", "SettleName", "Settle");
}

FText UPDAbility_Settle::GetDescription() const
{
	return NSLOCTEXT("PDAbility", "SettleText",
	                 "Leaves a fog bank behind. Its glass spicules hurt the enemies in it and it brings up two small swarms.");
}

int32 UPDAbility_Settle::GetCooldownSeconds() const
{
	return PDAbilitySettleStatics::CooldownSeconds;
}

bool UPDAbility_Settle::CanActivate(const FVector& Point, const AActor* Target) const
{
	APDSporeFog* const Body = Cast<APDSporeFog>(GetOwner());
	return IsValid(Body) && Body->IsUnitAlive();
}

bool UPDAbility_Settle::DoAbility(const FVector& Point, AActor* Target)
{
	APDSporeFog* const Body = Cast<APDSporeFog>(GetOwner());
	UWorld* const World = GetWorld();
	if (not IsValid(Body) || World == nullptr)
	{
		return false;
	}
	const UPDCloudComponent* const Cloud = Body->GetCloud();
	const FVector Place = IsValid(Cloud) ? Cloud->GetComponentLocation() : Body->GetActorLocation();
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APDSettledFogBank* const Bank = World->SpawnActor<APDSettledFogBank>(Place, FRotator::ZeroRotator, Parameters);
	if (not IsValid(Bank))
	{
		return false;
	}
	Bank->SettleFrom(*Body, GetOwnerPlayer());
	return true;
}
