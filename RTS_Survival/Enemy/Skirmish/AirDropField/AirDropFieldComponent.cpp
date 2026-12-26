// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Enemy/Skirmish/AirDropField/AirDropFieldComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementTypes.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace AirDropFieldConstants
{
	// How often the field checks whether it stands, whether a drop is due and whether the pad needs clearing.
	constexpr float ThinkSeconds = 1.f;
	// The pad is cleared less often than the field thinks: it walks every unit of the world.
	constexpr int32 ThinksPerPadCheck = 2;
	// Units moved off the pad spread along a row this far apart.
	constexpr float MoveOffSpacing = 450.f;
	constexpr int32 MoveOffRowLength = 5;
	const TCHAR* const DefaultSettingsPath =
		TEXT("/Game/RTS_Survival/Blueprints/Player/EnemySkirmish/DA_SkirmishAirDropField.DA_SkirmishAirDropField");
}

UAirDropFieldComponent::UAirDropFieldComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Settings = TSoftObjectPtr<USkirmishAirDropFieldSettings>(FSoftObjectPath(AirDropFieldConstants::DefaultSettingsPath));
}

void UAirDropFieldComponent::BeginPlay()
{
	Super::BeginPlay();
	if (not GetOwner() || not GetOwner()->HasAuthority() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (not Cast<ABuildingExpansion>(GetOwner()))
	{
		RTSFunctionLibrary::ReportError("UAirDropFieldComponent on " + GetNameSafe(GetOwner())
			+ " is not on a building expansion; the field drops nothing.");
		return;
	}
	constexpr bool bLoop = true;
	GetWorld()->GetTimerManager().SetTimer(M_ThinkTimerHandle, this, &UAirDropFieldComponent::Think,
	                                       AirDropFieldConstants::ThinkSeconds, bLoop);
}

void UAirDropFieldComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ThinkTimerHandle);
	}
	StopDrops();
	Super::EndPlay(EndPlayReason);
}

FVector UAirDropFieldComponent::GetLandingPoint() const
{
	const AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return FVector::ZeroVector;
	}
	TInlineComponentArray<USceneComponent*> SceneComponents(Owner);
	for (const USceneComponent* Component : SceneComponents)
	{
		if (Component->GetFName() == PadComponentName)
		{
			return Component->GetComponentLocation();
		}
	}
	return Owner->GetActorTransform().TransformPosition(LandingPointOffset);
}

#if RTS_WITH_MAP_TESTS
void UAirDropFieldComponent::SetTestDropInterval(const float IntervalSeconds)
{
	M_TestDropInterval = FMath::Max(IntervalSeconds, 1.f);
	if (bM_IsActive)
	{
		M_NextDropSeconds = FMath::Min(M_NextDropSeconds, GetWorld()->GetTimeSeconds() + M_TestDropInterval);
	}
}
#endif

// ------------------------------------------------------------------
// Think
// ------------------------------------------------------------------

void UAirDropFieldComponent::Think()
{
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->War())
	{
		return;
	}
	int32 Player = INDEX_NONE;
	const ABuildingExpansion* const Field = GetActiveField(Player);
	if (not IsValid(Field))
	{
		if (bM_IsActive)
		{
			StopDrops();
		}
		return;
	}
	if (not bM_IsActive)
	{
		StartDrops(Player);
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (UShieldRailSupplyComponent::GetIsCutOff(Field))
	{
		// The wait stands still with the field.
		M_NextDropSeconds += GetWorld()->GetTimerManager().GetTimerRate(M_ThinkTimerHandle);
		return;
	}
	if (++M_ThinkCount % AirDropFieldConstants::ThinksPerPadCheck == 0)
	{
		ClearPad(Player, Now);
	}
	if (Now < M_NextDropSeconds || M_ActiveAirDrop.IsValid())
	{
		// A drop still on its way holds the next one back until it is done.
		return;
	}
	TryLaunchDrop(Player);
	ScheduleNextDrop(Now);
}

ABuildingExpansion* UAirDropFieldComponent::GetActiveField(int32& OutPlayer) const
{
	ABuildingExpansion* const Field = Cast<ABuildingExpansion>(GetOwner());
	if (not IsValid(Field) || not Field->IsUnitAlive() || not Field->GetIsStanding())
	{
		return nullptr;
	}
	OutPlayer = FRTSPlayers::GetOwningPlayerOfActor(Field);
	return FRTSPlayers::IsValidAIPlayer(OutPlayer) ? Field : nullptr;
}

void UAirDropFieldComponent::StartDrops(const int32 Player)
{
	const USkirmishAirDropFieldSettings* const FieldSettings = GetSettings();
	if (not IsValid(FieldSettings))
	{
		RTSFunctionLibrary::ReportError("Air drop field " + GetNameSafe(GetOwner()) + " has no settings asset ("
			+ Settings.ToString() + "); it drops nothing.");
		// Stops the next think from reporting again.
		GetWorld()->GetTimerManager().ClearTimer(M_ThinkTimerHandle);
		return;
	}
	if (not EnemyPlacement::TryGetGameDifficulty(this, M_Difficulty))
	{
		M_Difficulty = ERTSGameDifficulty::Normal;
	}
	bM_IsActive = true;
	float FirstDelay = FieldSettings->GetForDifficulty(M_Difficulty).FirstDropDelaySeconds;
#if RTS_WITH_MAP_TESTS
	if (M_TestDropInterval > 0.f)
	{
		FirstDelay = M_TestDropInterval;
	}
#endif
	M_NextDropSeconds = GetWorld()->GetTimeSeconds() + FirstDelay;
	UE_LOG(LogTemp, Display, TEXT("RTS_AIRDROPFIELD start field=%s player=%d difficulty=%s firstDrop=%.0fs"),
	       *GetNameSafe(GetOwner()), Player, *UEnum::GetValueAsString(M_Difficulty), FirstDelay);
}

void UAirDropFieldComponent::StopDrops()
{
	if (not bM_IsActive && not M_ActiveAirDrop.IsValid())
	{
		return;
	}
	bM_IsActive = false;
	M_IdleOnPadSince.Reset();
	// A drop not yet on its way is called off; aircraft already flying still deliver, and the air drop removes
	// itself once they are gone (SetDestroyWhenFinished).
	if (AEnemyAirDrop* const AirDrop = M_ActiveAirDrop.Get())
	{
		AirDrop->OnAirDropFinished.RemoveDynamic(this, &UAirDropFieldComponent::OnAirDropFinished);
		AirDrop->StopAirDrop();
	}
	M_ActiveAirDrop.Reset();
	UE_LOG(LogTemp, Display, TEXT("RTS_AIRDROPFIELD stop field=%s dropsStarted=%d"), *GetNameSafe(GetOwner()),
	       M_DropsStarted);
}

void UAirDropFieldComponent::ScheduleNextDrop(const float Now)
{
	const USkirmishAirDropFieldSettings* const FieldSettings = GetSettings();
	if (not IsValid(FieldSettings))
	{
		return;
	}
	const FSkirmishAirDropDifficultySettings& DifficultySettings = FieldSettings->GetForDifficulty(M_Difficulty);
	float Interval = DifficultySettings.DropIntervalSeconds
		+ FMath::FRandRange(0.f, FMath::Max(DifficultySettings.IntervalJitterSeconds, 0.f));
#if RTS_WITH_MAP_TESTS
	if (M_TestDropInterval > 0.f)
	{
		Interval = M_TestDropInterval;
	}
#endif
	M_NextDropSeconds = Now + FMath::Max(Interval, 1.f);
}

// ------------------------------------------------------------------
// Launch
// ------------------------------------------------------------------

const USkirmishAirDropFieldSettings* UAirDropFieldComponent::GetSettings() const
{
	if (not IsValid(M_LoadedSettings))
	{
		const_cast<UAirDropFieldComponent*>(this)->M_LoadedSettings = Settings.LoadSynchronous();
	}
	return M_LoadedSettings;
}

const FSkirmishAirDropPackage* UAirDropFieldComponent::PickPackage(
	const USkirmishAirDropFieldSettings& FieldSettings) const
{
#if RTS_WITH_MAP_TESTS
	if (bM_TestAlternateKinds)
	{
		const ESkirmishAirDropPackageKind WantedKind = M_TestNextKind;
		M_TestNextKind = WantedKind == ESkirmishAirDropPackageKind::Paratroopers
			                 ? ESkirmishAirDropPackageKind::RopeSlungVehicle
			                 : ESkirmishAirDropPackageKind::Paratroopers;
		for (const FSkirmishAirDropPackage& Package : FieldSettings.GetForDifficulty(M_Difficulty).Packages)
		{
			if (Package.Kind == WantedKind && Package.GetIsUsable())
			{
				return &Package;
			}
		}
	}
#endif
	return FieldSettings.PickPackage(M_Difficulty);
}

bool UAirDropFieldComponent::TryLaunchDrop(const int32 Player)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	const USkirmishAirDropFieldSettings* const FieldSettings = GetSettings();
	if (not IsValid(FieldSettings) || not FieldSettings->GetForDifficulty(M_Difficulty).bEnabled)
	{
		return false;
	}
	const FSkirmishAirDropPackage* const Package = PickPackage(*FieldSettings);
	if (Package == nullptr)
	{
		RTSFunctionLibrary::ReportError("Air drop field " + GetNameSafe(GetOwner()) + ": "
			+ GetNameSafe(FieldSettings) + " has no usable package on " + UEnum::GetValueAsString(M_Difficulty) + ".");
		return false;
	}

	// One aircraft per drop: all squads ride the one paratrooper transport, and a cargo transport carries one
	// vehicle (the aircraft drop ability flies one aircraft per vehicle).
	FEnemyAirDropUnitEntry Entry;
	FEnemyAirDropDeliverySettings Delivery;
	Delivery.CargoPlaneAbility = FieldSettings->CargoPlaneAbility;
	Delivery.ParachuteAbility = FieldSettings->ParachuteAbility;
	Delivery.bWarnPlayer = FieldSettings->bWarnPlayer;
	Delivery.bHandUnitsToEnemyAI = true;
	const bool bParatroopers = Package->Kind == ESkirmishAirDropPackageKind::Paratroopers;
	if (bParatroopers)
	{
		for (const ESquadSubtype Squad : Package->SquadOptions)
		{
			if (Squad != ESquadSubtype::Squad_None)
			{
				Entry.UnitOptions.Add(FEnemyPlacementUnit::MakeSquad(Squad));
			}
		}
		Entry.Count = FMath::Clamp(Package->SquadCount, 1, 6);
		Delivery.Delivery = EEnemyAirDropDelivery::Parachute;
	}
	else
	{
		for (const ETankSubtype Vehicle : Package->VehicleOptions)
		{
			if (Vehicle != ETankSubtype::Tank_None)
			{
				Entry.UnitOptions.Add(FEnemyPlacementUnit::MakeVehicle(Vehicle));
			}
		}
		Entry.Count = 1;
		Delivery.Delivery = EEnemyAirDropDelivery::CargoPlane;
		Delivery.bRopeSlungVehicles = true;
		Delivery.bUseFixedApproach = true;
		Delivery.ApproachFromYaw = GetApproachFromYaw();
	}
	FEnemyAirDropUnits Units;
	Units.BaseUnits = {Entry};

	const FTransform SpawnTransform(GetLandingPoint());
	AEnemyAirDrop* const AirDrop = GetWorld()->SpawnActorDeferred<AEnemyAirDrop>(
		AEnemyAirDrop::StaticClass(), SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(AirDrop))
	{
		RTSFunctionLibrary::ReportError("Air drop field " + GetNameSafe(GetOwner()) + " could not spawn its air drop.");
		return false;
	}
	// The drop runs on this field owner's enemy controller, so players 3 and 4 get their own units.
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->ReserveDrop(*AirDrop,Units))
	{
		AirDrop->Destroy();
		return false;
	}
	AirDrop->EnemyPlayer = Player;
	const FName AirDropId(*FString::Printf(TEXT("AirDropField_%u_%d"), GetUniqueID(), M_DropsStarted + 1));
	constexpr float NoDelay = 0.f;
	AirDrop->InitRuntimeAirDrop(AirDropId, Units, Delivery, NoDelay);
	AirDrop->SetDestroyWhenFinished(true);
	AirDrop->OnAirDropFinished.AddDynamic(this, &UAirDropFieldComponent::OnAirDropFinished);
	M_ActiveAirDrop = AirDrop;
	++M_DropsStarted;
	if (bParatroopers)
	{
		++M_ParatrooperDrops;
	}
	else
	{
		++M_VehicleDrops;
	}
	AirDrop->FinishSpawning(SpawnTransform);
	UE_LOG(LogTemp, Display, TEXT("RTS_AIRDROPFIELD drop field=%s player=%d number=%d kind=%s units=%d"),
	       *GetNameSafe(GetOwner()), Player, M_DropsStarted, bParatroopers ? TEXT("paratroopers") : TEXT("vehicle"),
	       Entry.Count);
	return true;
}

float UAirDropFieldComponent::GetApproachFromYaw() const
{
	const AActor* const Owner = GetOwner();
	const FVector Away = GetLandingPoint() - Owner->GetActorLocation();
	return Away.IsNearlyZero() ? Owner->GetActorRotation().Yaw : Away.Rotation().Yaw;
}

void UAirDropFieldComponent::OnAirDropFinished(AEnemyAirDrop* AirDrop)
{
	if (AirDrop != M_ActiveAirDrop.Get())
	{
		return;
	}
	if (FCoopEnemyPolicy::AppliesTo(this) && IsValid(AirDrop))
	{
		FCoopEnemyPolicy::Active->EndDrop(*AirDrop);
	}
	++M_DropsFinished;
	M_ActiveAirDrop.Reset();
	UE_LOG(LogTemp, Display, TEXT("RTS_AIRDROPFIELD finished field=%s dropsFinished=%d"), *GetNameSafe(GetOwner()),
	       M_DropsFinished);
}

// ------------------------------------------------------------------
// Pad clearing
// ------------------------------------------------------------------

void UAirDropFieldComponent::ClearPad(const int32 Player, const float Now)
{
	const USkirmishAirDropFieldSettings* const FieldSettings = GetSettings();
	if (not IsValid(FieldSettings))
	{
		return;
	}
	const FTransform PadTransform(GetOwner()->GetActorRotation(), GetLandingPoint());
	const auto IsOnPad = [this, &PadTransform](const FVector& Location)
	{
		const FVector Local = PadTransform.InverseTransformPosition(Location);
		return FMath::Abs(Local.X) <= PadHalfExtent && FMath::Abs(Local.Y) <= PadHalfExtent;
	};
	TMap<TWeakObjectPtr<AActor>, float> StillOnPad;
	int32 MovedThisCheck = 0;
	const auto Consider = [&](AActor& Unit, const FVector& Location, ICommands& Commands)
	{
		if (FRTSPlayers::GetOwningPlayerOfActor(&Unit) != Player || not IsOnPad(Location)
			|| not Commands.GetIsUnitIdle())
		{
			return;
		}
		const float* const Since = M_IdleOnPadSince.Find(&Unit);
		const float FirstSeen = Since ? *Since : Now;
		if (Now - FirstSeen < FieldSettings->ClearPadAfterSeconds)
		{
			StillOnPad.Add(&Unit, FirstSeen);
			return;
		}
		ClearPad_MoveOff(Unit, Location, MovedThisCheck++);
	};
	for (TActorIterator<ATankMaster> Tank(GetWorld()); Tank; ++Tank)
	{
		if (Tank->IsUnitAlive())
		{
			Consider(**Tank, Tank->GetActorLocation(), **Tank);
		}
	}
	for (TActorIterator<ASquadController> Squad(GetWorld()); Squad; ++Squad)
	{
		if (Squad->GetSquadUnitsCount() > 0)
		{
			Consider(**Squad, Squad->GetSquadLocation(), **Squad);
		}
	}
	M_IdleOnPadSince = MoveTemp(StillOnPad);
}

void UAirDropFieldComponent::ClearPad_MoveOff(AActor& Unit, const FVector& UnitLocation, const int32 UnitIndex)
{
	ICommands* const Commands = Cast<ICommands>(&Unit);
	if (Commands == nullptr)
	{
		return;
	}
	// Off the pad on its far side from the tower, in a row across that side.
	const FVector Pad = GetLandingPoint();
	const FVector Away = (Pad - GetOwner()->GetActorLocation()).GetSafeNormal2D();
	const FVector Across(-Away.Y, Away.X, 0.f);
	const int32 Slot = (M_UnitsMovedOffPad + UnitIndex) % AirDropFieldConstants::MoveOffRowLength;
	const float Sideways = (Slot - AirDropFieldConstants::MoveOffRowLength / 2) * AirDropFieldConstants::MoveOffSpacing;
	const FVector Target = EnemyPlacement::ProjectToNavigationIfPossible(
		GetWorld(), Pad + Away * ClearPadDistance + Across * Sideways);
	constexpr bool bSetUnitToIdle = true;
	Commands->MoveToLocation(Target, bSetUnitToIdle, Away.Rotation());
	++M_UnitsMovedOffPad;
	UE_LOG(LogTemp, Display, TEXT("RTS_AIRDROPFIELD clear_pad unit=%s from=%s to=%s"), *Unit.GetName(),
	       *UnitLocation.ToCompactString(), *Target.ToCompactString());
}
