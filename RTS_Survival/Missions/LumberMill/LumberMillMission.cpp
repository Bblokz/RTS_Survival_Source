// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Missions/LumberMill/LumberMillMission.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/BoxComponent.h"
#include "NavAreas/NavArea_Null.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Environment/OreHeapStation/OreHeapStation.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace Mill
{
    constexpr int32 FuelPerSection = 100;
    constexpr int32 FuelPerSecond = 4;
    constexpr float CaptureRadius = 5500.f;
    constexpr float LandingRadius = 2000.f;
    constexpr uint8 Player = 1;

    APawn* SpawnPlayerVehicle(UWorld& World, UClass* VehicleClass, const FVector& Position)
    {
        const FTransform Transform(FRotator::ZeroRotator, Position);
        APawn* Vehicle = World.SpawnActorDeferred<APawn>(VehicleClass, Transform, nullptr, nullptr,
            ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
        if (Vehicle)
        {
            if (URTSComponent* Ownership = Vehicle->FindComponentByClass<URTSComponent>())
            {
                Ownership->SetOwningPlayerRuntime(Player);
            }
            Vehicle->FinishSpawning(Transform);
            Vehicle->SpawnDefaultController();
        }
        return Vehicle;
    }
}

void UMillFuelIntake::OpenBay(UMeshComponent* Bay)
{
    InitResourceDropOff({{ERTSResourceType::Resource_Radixite, MAX_int32}}, Bay, TEXT("UnloadingBay"));
    SetIsDropOffActive(true);
}

FVector UMillFuelIntake::GetDropOffLocationNotThreadSafe() const
{
    FVector Center, Extent;
    GetOwner()->GetActorBounds(true, Center, Extent);
    return FVector(Center.X - Extent.X - 500.f, Center.Y, Center.Z - Extent.Z + 30.f);
}

int32 UMillFuelIntake::AddDroppedOffResources(const ERTSResourceType ResourceType, const int32 Amount)
{
    if (ResourceType != ERTSResourceType::Resource_Radixite || not GetIsDropOffActive() || Amount <= 0)
    {
        return Amount;
    }
    const int32 Accepted = FMath::Min(Amount, MAX_int32 - M_Fuel);
    M_Fuel += Accepted;
    return Amount - Accepted;
}

int32 UMillFuelIntake::ConsumeFuel(const int32 Requested)
{
    const int32 Used = FMath::Min(M_Fuel, Requested);
    M_Fuel -= Used;
    return Used;
}

ALumberMillMission::ALumberMillMission()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = 1.f;
    UnloadingBay = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("UnloadingBay"));
    SetRootComponent(UnloadingBay);
    Intake = CreateDefaultSubobject<UMillFuelIntake>(TEXT("MillResourceDropOff"));
    CreateDefaultSubobject<UOreHeapStationRTSComponent>(TEXT("RTSComponent"));
    MillSign = CreateDefaultSubobject<UTextRenderComponent>(TEXT("MillStatus"));
    MillSign->SetupAttachment(UnloadingBay);
    MillSign->SetAbsolute(false, true, true);
    MillSign->SetWorldRotation(FRotator(90, 180, 0));
    MillSign->SetRelativeLocation(FVector(0,0,180));
    MillSign->SetWorldSize(110);
    MillSign->SetHorizontalAlignment(EHTA_Center);
}

void ULumberMillLevelSubsystem::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (UGameplayStatics::GetCurrentLevelName(&World) != TEXT("Ger_LumberMill"))
    {
        return;
    }
    for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("MillMachine"))) continue;
        const FTransform Transform = It->GetActorTransform();
        ALumberMillMission* Mission = World.SpawnActorDeferred<ALumberMillMission>(
            ALumberMillMission::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (Mission && Mission->BindLevel(**It))
        {
            It->SetActorHiddenInGame(true);
            It->SetActorEnableCollision(false);
            Mission->FinishSpawning(Transform);
        }
        else if (Mission)
        {
            Mission->Destroy();
        }
        return;
    }
}

bool ALumberMillMission::BindLevel(AStaticMeshActor& Machine)
{
    UnloadingBay->SetStaticMesh(Machine.GetStaticMeshComponent()->GetStaticMesh());
    FindComponentByClass<URTSComponent>()->SetOwningPlayerRuntime(Mill::Player);
    BridgeSections.SetNum(3);
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* Actor = *It;
        if (Actor->ActorHasTag(TEXT("MillGarrison"))) Garrison.Add(CastChecked<ASquadController>(Actor));
        if (Actor->ActorHasTag(TEXT("LumberMillCounterattack"))) Waves.Add(CastChecked<AEnemyWaveSpawner>(Actor));
        if (Actor->ActorHasTag(TEXT("hq_floor"))) BaseSite = Actor->GetActorLocation() + FVector(0, 0, 80);
        if (Actor->ActorHasTag(TEXT("depot"))) DepotSite = Actor->GetActorLocation() + FVector(0, 0, 80);
        if (Actor->ActorHasTag(TEXT("rally"))) RallyPoint = Actor->GetActorLocation();
        for (int32 Index = 0; Index < BridgeSections.Num(); ++Index)
        {
            if (Actor->ActorHasTag(FName(*FString::Printf(TEXT("MillSpan%d"), Index + 1)))) BridgeSections[Index] = Actor;
        }
    }
    HeadquartersClass = LoadClass<ANomadicVehicle>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughHQ/Ger_HQ_Truck_Breakthrough.Ger_HQ_Truck_Breakthrough_C"));
    HarvesterClass = LoadClass<AActor>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer1/Ger_Harvester_Panzer1.Ger_Harvester_Panzer1_C"));
    RefineryClass = LoadClass<AActor>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerEco/OpelBlitz_Ref/Ger_Refinery_Truck.Ger_Refinery_Truck_C"));
    return ensureMsgf(!BridgeSections.Contains(nullptr) && Garrison.Num() == 5 && Waves.Num() == 3 &&
        !BaseSite.IsZero() && !DepotSite.IsZero() && !RallyPoint.IsZero() &&
        HeadquartersClass && HarvesterClass && RefineryClass, TEXT("Incomplete lumber mill mission bindings"));
}

void ALumberMillMission::BeginPlay()
{
    Super::BeginPlay();
    Intake->SetIsDropOffActive(false);
    for (int32 Index = 0; Index < BridgeSections.Num(); ++Index)
    {
        AActor* Section = BridgeSections[Index];
        if (not IsValid(Section))
        {
            M_ClosedSpanModifiers.Add(nullptr);
            continue;
        }
        FVector Center;
        FVector Extent;
        Section->GetActorBounds(false, Center, Extent);
        UBoxComponent* Blocker = NewObject<UBoxComponent>(this);
        Blocker->SetBoxExtent(Extent + FVector(50, 50, 400));
        Blocker->SetCollisionProfileName(TEXT("BlockAll"));
        Blocker->bDynamicObstacle = true;
        Blocker->SetAreaClassOverride(UNavArea_Null::StaticClass());
        Blocker->SetWorldLocation(Center);
        Blocker->SetCanEverAffectNavigation(true);
        AddInstanceComponent(Blocker);
        Blocker->RegisterComponent();
        M_ClosedSpanModifiers.Add(Blocker);
        SetBridgeSection(Index, false);
    }
    SetSign(TEXT("Clear the mill garrison"));
}

bool ALumberMillMission::HasPlayerSquadNear(const FVector& Site, const float Radius) const
{
    for (TActorIterator<ASquadController> Squad(GetWorld()); Squad; ++Squad)
    {
        const URTSComponent* SquadOwnership = Squad->FindComponentByClass<URTSComponent>();
        if (IsValid(SquadOwnership) && SquadOwnership->GetOwningPlayer() == Mill::Player && Squad->GetCurrentAliveSquadUnitCountPure() > 0
            && FVector::DistSquared2D(Squad->GetSquadLocation(), Site) <= FMath::Square(Radius))
        {
            return true;
        }
    }
    return false;
}

bool ALumberMillMission::GarrisonCleared() const
{
    return not Garrison.IsEmpty() && not Garrison.ContainsByPredicate([](const ASquadController* Guard)
    {
        return IsValid(Guard) && Guard->GetCurrentAliveSquadUnitCountPure() > 0;
    });
}

void ALumberMillMission::OpenBaseSite()
{
    ACPPController* Controller = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
    if (not IsValid(Controller))
    {
        return;
    }
    ANomadicVehicle* Headquarters = Cast<ANomadicVehicle>(Mill::SpawnPlayerVehicle(*GetWorld(), HeadquartersClass, BaseSite));
    if (not IsValid(Headquarters))
    {
        return;
    }
    Controller->RegisterPlayerHQ(Headquarters);
    Controller->MissionOnHqSpawned(FUnitCost());
    Mill::SpawnPlayerVehicle(*GetWorld(), RefineryClass, DepotSite);
    for (const double Offset : {-950., 950.})
    {
        Mill::SpawnPlayerVehicle(*GetWorld(), HarvesterClass, BaseSite + FVector(-2000, Offset, 0));
    }
    M_Phase = EPhase::Deploy;
    SetSign(TEXT("Deploy the headquarters in the production hall"));
}

void ALumberMillMission::StartDefence()
{
    for (TActorIterator<ANomadicVehicle> Vehicle(GetWorld(), HeadquartersClass); Vehicle; ++Vehicle)
    {
        if (FRTSNetRole::GetIsLingeringDeadPawn(*Vehicle))
        {
            continue;
        }
        if (Vehicle->GetNomadicStatus() != ENomadStatus::Building ||
            FVector::DistSquared2D(Vehicle->GetActorLocation(), BaseSite) > FMath::Square(Mill::CaptureRadius))
        {
            continue;
        }
        Intake->OpenBay(UnloadingBay);
        for (AEnemyWaveSpawner* Wave : Waves)
        {
            if (IsValid(Wave))
            {
                Wave->StartSpawner();
            }
        }
        M_Phase = EPhase::Defend;
        return;
    }
}

void ALumberMillMission::CutTimber()
{
    const int32 Total = Mill::FuelPerSection * BridgeSections.Num();
    M_Work += Intake->ConsumeFuel(FMath::Min(Mill::FuelPerSecond, Total - M_Work));
    for (int32 Index = 0; Index < M_Work / Mill::FuelPerSection; ++Index)
    {
        SetBridgeSection(Index, true);
    }
    SetSign(FString::Printf(TEXT("Engine fuel %d | Timber %d / %d"), Intake->GetFuel(), M_Work, Total));
    if (M_Work < Total || Total == 0)
    {
        return;
    }
    Intake->SetIsDropOffActive(false);
    for (AEnemyWaveSpawner* Wave : Waves)
    {
        if (IsValid(Wave))
        {
            Wave->StopSpawner();
        }
    }
    M_Phase = EPhase::Cross;
    SetSign(TEXT("Bridge ready | Rally a squad on the far bank"));
}

void ALumberMillMission::SetBridgeSection(const int32 Index, const bool bBuilt) const
{
    AActor* Section = BridgeSections[Index];
    if (IsValid(Section))
    {
        if (bBuilt && M_ClosedSpanModifiers.IsValidIndex(Index) && IsValid(M_ClosedSpanModifiers[Index]))
        {
            M_ClosedSpanModifiers[Index]->SetCanEverAffectNavigation(false);
            M_ClosedSpanModifiers[Index]->DestroyComponent();
        }
        // DynamicModifiersOnly can reopen baked polygons, but cannot create a missing deck.
        // The temporary solid blocker closes the physical crossing and its navigation together.
        Section->SetActorHiddenInGame(not bBuilt);
    }
}

void ALumberMillMission::SetSign(const FString& Text) const
{
    MillSign->SetText(FText::FromString(Text));
}

void ALumberMillMission::Tick(const float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    switch (M_Phase)
    {
    case EPhase::Capture:
        if (HasPlayerSquadNear(BaseSite, Mill::CaptureRadius) && GarrisonCleared())
        {
            OpenBaseSite();
        }
        break;
    case EPhase::Deploy:
        StartDefence();
        break;
    case EPhase::Defend:
        CutTimber();
        break;
    case EPhase::Cross:
        if (HasPlayerSquadNear(RallyPoint, Mill::LandingRadius))
        {
            if (AMissionManager* Manager = FRTS_Statics::GetGameMissionManager(this))
            {
                M_Phase = EPhase::Complete;
                Manager->TriggerVictory(true);
            }
        }
        break;
    case EPhase::Complete:
        break;
    }
}
