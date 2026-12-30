// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrain.h"

#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/GameState/GameExplosionManager/ExplosionManager.h"
#include "RTS_Survival/Game/GameState/GameExplosionManager/ExplosionTypeSystems.h/ExplosionTypeSystems.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "ShieldRailLauncherMount.h"
#include "ShieldRailRoundhouseComponent.h"
#include "ShieldRailTrainSettings.h"
#include "ShieldRailTrainTexts.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailTrain, Log, All);

namespace ShieldRailTrainPrivate
{
	constexpr double SinkSpeed = 70.0;
	constexpr double SinkSeconds = 7.0;
	// Of the middle of a hull, for effects.
	constexpr double HullHeight = 200.0;
	constexpr int32 BogieCount = 2;
	// A train that comes out always has something left.
	constexpr double SmallestHealth = 0.01;
	constexpr double LongestHold = 30.0;
	constexpr double HeldRoom = 60.0;
	constexpr double SecondsBeforeNextTryHome = 25.0;

	/** @brief The stand of the gun is hidden in its Blueprint, because the vehicle it was made for has one of its own. */
	void ShowStand(const ACPPTurretsMaster& Turret)
	{
		TArray<UStaticMeshComponent*> Parts;
		Turret.GetComponents<UStaticMeshComponent>(Parts);
		for (UStaticMeshComponent* Part : Parts)
		{
			Part->SetHiddenInGame(false);
			Part->SetVisibility(true);
		}
	}
}

AShieldRailTrain::AShieldRailTrain(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
}

void AShieldRailTrain::BeginPlay()
{
	// Not that of ATrainUnit, which looks for its road spline.
	ATankMaster::BeginPlay();
	SwapAbility(EAbilityID::IdReverseMove, EAbilityID::IdPatrol);
}

AShieldRailTrain* AShieldRailTrain::FindForPlayer(const UWorld* World, const int32 Player)
{
	if (not IsValid(World))
	{
		return nullptr;
	}
	for (TActorIterator<AShieldRailTrain> Train(World); Train; ++Train)
	{
		if (IsValid(*Train) && Train->IsUnitAlive() && Train->GetPlayer() == Player)
		{
			return *Train;
		}
	}
	return nullptr;
}

AShieldRailTrain* AShieldRailTrain::SpawnTrain(
	UWorld& World, const int32 Player, const FTransform& Place, const TArray<EShieldRailWagonKind>& Kinds,
	const double Health)
{
	UClass* TrainClass = GetDefault<UShieldRailTrainSettings>()->TrainClass.LoadSynchronous();
	if (not IsValid(TrainClass) || Kinds.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(TEXT("Rail train: no class or no wagons."));
		return nullptr;
	}
	AShieldRailTrain* Train = Cast<AShieldRailTrain>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		World, TrainClass, Place, static_cast<uint8>(Player), ESpawnActorCollisionHandlingMethod::AlwaysSpawn));
	if (IsValid(Train))
	{
		Train->SetUpWagons(Kinds, Health);
	}
	return Train;
}

int32 AShieldRailTrain::GetPlayer() const
{
	return FRTSPlayers::GetOwningPlayerOfActor(this);
}

AShieldRailBase* AShieldRailTrain::FindBase() const
{
	return AShieldRailBase::FindForPlayer(GetWorld(), GetPlayer());
}

bool AShieldRailTrain::GetCanDrive() const
{
	const AShieldRailBase* Base = FindBase();
	return IsValid(Base) && not Base->GetState().GetIsHQLost();
}

const TArray<FShieldRailTrainHome>& AShieldRailTrain::GetHomes()
{
	const UShieldRailRoundhouseComponent* Roundhouse = M_Roundhouse.Get();
	if (IsValid(Roundhouse))
	{
		M_LastHomes = Roundhouse->GetHomes();
	}
	return M_LastHomes;
}

void AShieldRailTrain::SetRoundhouse(UShieldRailRoundhouseComponent* Roundhouse)
{
	M_Roundhouse = Roundhouse;
}

void AShieldRailTrain::OnRoundhouseLost()
{
	M_Roundhouse.Reset();
	const bool bWasGoingHome = M_Pilot.GetOrder() == EShieldRailTrainOrder::Home;
	if (bM_IsShunting || bWasGoingHome)
	{
		StartPatrol();
	}
}

void AShieldRailTrain::SetUpWagons(const TArray<EShieldRailWagonKind>& Kinds, const double Health)
{
	using namespace ShieldRailTrainPrivate;
	const UShieldRailTrainSettings* Settings = GetDefault<UShieldRailTrainSettings>();
	const int32 FirstBurnt = Kinds.Num() - ShieldRailTrainDamage::GetBurntCount(Health, Kinds.Num());
	float HealthSum = 0.f;
	for (int32 Index = 0; Index < Kinds.Num(); ++Index)
	{
		const FShieldRailWagonDesign& Design = Settings->GetDesign(Kinds[Index]);
		HealthSum += Design.Health;
		FShieldRailTrainWagon& Wagon = M_Wagons.AddDefaulted_GetRef();
		Wagon.Kind = Kinds[Index];
		Wagon.bIsBurnt = Index >= FirstBurnt;
		Wagon.Hull = AddPart((Wagon.bIsBurnt ? Design.BurntHull : Design.Hull).LoadSynchronous(), true);
		for (int32 Bogie = 0; Bogie < BogieCount; ++Bogie)
		{
			Wagon.Bogies.Add(AddPart(Settings->Bogie.LoadSynchronous(), false));
		}
		if (not Wagon.bIsBurnt)
		{
			AddTurrets(Wagon);
		}
	}
	if (IsValid(HealthComponent))
	{
		HealthComponent->SetMaxHealth(HealthSum);
		HealthComponent->SetCurrentHealth(HealthSum * FMath::Max(Health, SmallestHealth));
	}
	// Who sends out a damaged train wants it out.
	bM_HasFledHome = Health <= Settings->GoesHomeAtHealth;
	FRTS_TeamColor::ApplyPlayerTeamColorToActor(this);
}

UStaticMeshComponent* AShieldRailTrain::AddPart(UStaticMesh* Mesh, const bool bIsHull)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetStaticMesh(Mesh);
	Part->SetCanEverAffectNavigation(false);
	Part->SetReceivesDecals(false);
	Part->SetupAttachment(GetRootComponent());
	// Every wagon has its own place on the track.
	Part->SetUsingAbsoluteLocation(true);
	Part->SetUsingAbsoluteRotation(true);
	Part->SetUsingAbsoluteScale(true);
	AddInstanceComponent(Part);
	Part->RegisterComponent();
	if (bIsHull)
	{
		SetupTrainMeshCollision({Part});
	}
	else
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	return Part;
}

void AShieldRailTrain::AddTurrets(FShieldRailTrainWagon& Wagon)
{
	const FShieldRailWagonDesign& Design = GetDefault<UShieldRailTrainSettings>()->GetDesign(Wagon.Kind);
	UClass* TurretClass = Design.Turret.LoadSynchronous();
	if (not IsValid(TurretClass))
	{
		RTSFunctionLibrary::ReportError(TEXT("Rail train: no turret ") + Design.Turret.ToString());
		return;
	}
	UMaterialInterface* Paint = Design.TurretPaint.LoadSynchronous();
	for (const FVector& Place : Design.Mounts)
	{
		UChildActorComponent* Mount = NewObject<UChildActorComponent>(this);
		Mount->SetChildActorClass(TurretClass);
		Mount->SetupAttachment(Wagon.Hull);
		Mount->SetRelativeLocation(Place);
		Mount->SetCanEverAffectNavigation(false);
		AddInstanceComponent(Mount);
		// Registering spawns the turret, which begins play at once.
		Mount->RegisterComponent();
		Wagon.Mounts.Add(Mount);
		if (ACPPTurretsMaster* Turret = Cast<ACPPTurretsMaster>(Mount->GetChildActor()))
		{
			if (UShieldRailLauncherMount* LauncherMount = UShieldRailLauncherMount::MountIfNeeded(*this, *Turret))
			{
				Wagon.LauncherMounts.Add(LauncherMount);
			}
			// Does nothing without a paint.
			Turret->ApplyMaterialToAllMeshComponents(Paint);
			if (Design.bShowGunStand)
			{
				ShieldRailTrainPrivate::ShowStand(*Turret);
			}
			Turret->DisableTurret();
		}
	}
}

void AShieldRailTrain::RemoveTurrets(FShieldRailTrainWagon& Wagon)
{
	SetIsArmed(Wagon, false);
	for (UChildActorComponent* Mount : Wagon.Mounts)
	{
		if (IsValid(Mount))
		{
			Mount->DestroyComponent();
		}
	}
	Wagon.Mounts.Reset();
	for (UShieldRailLauncherMount* LauncherMount : Wagon.LauncherMounts)
	{
		if (IsValid(LauncherMount))
		{
			LauncherMount->DestroyComponent();
		}
	}
	Wagon.LauncherMounts.Reset();
}

void AShieldRailTrain::SetIsArmed(FShieldRailTrainWagon& Wagon, const bool bIsArmed)
{
	if (Wagon.bIsArmed == bIsArmed)
	{
		return;
	}
	Wagon.bIsArmed = bIsArmed;
	for (const UChildActorComponent* Mount : Wagon.Mounts)
	{
		ACPPTurretsMaster* Turret = IsValid(Mount) ? Cast<ACPPTurretsMaster>(Mount->GetChildActor()) : nullptr;
		if (not IsValid(Turret))
		{
			continue;
		}
		// Orders and automatic fire go to the turrets in the list of the unit only.
		if (bIsArmed)
		{
			SetupTurret(Turret);
			Turret->SetAutoEngageTargets(false);
			continue;
		}
		RemoveTurret(Turret);
		Turret->DisableTurret();
	}
}

void AShieldRailTrain::PlaceWagon(const FShieldRailTrainWagon& Wagon, const FShieldRailWagonSeat& Seat) const
{
	if (not IsValid(Wagon.Hull))
	{
		return;
	}
	Wagon.Hull->SetWorldLocationAndRotation(Seat.Body.GetLocation(), Seat.Body.GetRotation());
	for (int32 Bogie = 0; Bogie < Wagon.Bogies.Num(); ++Bogie)
	{
		Wagon.Bogies[Bogie]->SetWorldLocationAndRotation(Seat.Bogies[Bogie].GetLocation(), Seat.Bogies[Bogie].GetRotation());
	}
}

void AShieldRailTrain::PlaceLooseWagon(const int32 Index, const FShieldRailWagonSeat& Seat)
{
	if (not M_Wagons.IsValidIndex(Index))
	{
		return;
	}
	SetIsArmed(M_Wagons[Index], false);
	PlaceWagon(M_Wagons[Index], Seat);
	if (Index == 0 && M_Motion.GetWagonCount() == 0)
	{
		SetActorLocationAndRotation(Seat.Body.GetLocation(), Seat.Body.GetRotation());
	}
}

void AShieldRailTrain::PlaceCoupledWagons()
{
	const int32 Count = FMath::Min(M_Motion.GetWagonCount(), M_Wagons.Num());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		PlaceWagon(M_Wagons[Index], M_Motion.GetSeat(Index));
		SetIsArmed(M_Wagons[Index], not M_Wagons[Index].bIsBurnt);
	}
	if (Count > 0)
	{
		// What aims at the unit aims at its middle, and that has to be on a wagon.
		const FTransform Middle = M_Motion.GetSeat(Count / 2).Body;
		SetActorLocationAndRotation(Middle.GetLocation(), Middle.GetRotation());
	}
}

void AShieldRailTrain::KeepWagons(const int32 Count)
{
	if (Count <= 0 || Count >= M_Wagons.Num() || not IsValid(HealthComponent))
	{
		return;
	}
	float LargestHealth = 0.f;
	for (int32 Index = 0; Index < M_Wagons.Num(); ++Index)
	{
		if (Index < Count)
		{
			LargestHealth += GetDefault<UShieldRailTrainSettings>()->GetDesign(M_Wagons[Index].Kind).Health;
			continue;
		}
		DestroyWagon(M_Wagons[Index]);
	}
	M_Wagons.SetNum(Count);
	// The lost wagons were at the back, where the damage was.
	const float Left = FMath::Min(HealthComponent->GetCurrentHealth(), LargestHealth);
	HealthComponent->SetMaxHealth(LargestHealth);
	HealthComponent->SetCurrentHealth(Left);
}

void AShieldRailTrain::DestroyWagon(FShieldRailTrainWagon& Wagon)
{
	RemoveTurrets(Wagon);
	if (IsValid(Wagon.Smoke))
	{
		Wagon.Smoke->DestroyComponent();
	}
	for (UStaticMeshComponent* Bogie : Wagon.Bogies)
	{
		Bogie->DestroyComponent();
	}
	Wagon.Hull->DestroyComponent();
}

int32 AShieldRailTrain::GetBurntCount() const
{
	int32 Count = 0;
	for (const FShieldRailTrainWagon& Wagon : M_Wagons)
	{
		Count += Wagon.bIsBurnt ? 1 : 0;
	}
	return Count;
}

double AShieldRailTrain::GetHealthShare() const
{
	return IsValid(HealthComponent) && HealthComponent->GetMaxHealth() > 0.f ? HealthComponent->GetHealthPercentage() : 0.0;
}

void AShieldRailTrain::SetIsShunting(const bool bIsShunting)
{
	bM_IsShunting = bIsShunting;
	if (bIsShunting || not bM_WantsPatrol)
	{
		return;
	}
	StartPatrol();
}

EShieldRailTrainFault AShieldRailTrain::StartPatrol()
{
	if (not GetCanDrive())
	{
		return EShieldRailTrainFault::BaseLost;
	}
	bM_WantsPatrol = bM_IsShunting;
	M_SecondsUntilHome = 0.0;
	if (not bM_IsShunting)
	{
		M_Pilot.Order(EShieldRailTrainOrder::Patrol);
	}
	const FShieldRailBaseState& State = FindBase()->GetState();
	const EShieldRailTrainFault Fault =
		FShieldRailTrainPilot::CheckLoop(State.GetNetwork(), FVector2D(GetActorLocation()), M_Wagons.Num());
	// The one who gave the order shows it.
	M_ShownFault = Fault;
	M_PatrolRevision = State.GetTravelRevision();
	return Fault;
}

EShieldRailTrainFault AShieldRailTrain::GoHome()
{
	if (not GetCanDrive())
	{
		return EShieldRailTrainFault::BaseLost;
	}
	if (not M_Roundhouse.IsValid())
	{
		return EShieldRailTrainFault::NoRoundhouse;
	}
	bM_WantsPatrol = false;
	if (not bM_IsShunting)
	{
		M_Pilot.Order(EShieldRailTrainOrder::Home);
	}
	return EShieldRailTrainFault::None;
}

FShieldRailTrainPresence AShieldRailTrain::MakePresence() const
{
	const bool bDrives = not bM_IsDying && GetCanDrive() && GetWantsToDrive();
	return FShieldRailTrainPresence::Make(M_Motion, bDrives);
}

bool AShieldRailTrain::GetWantsToDrive() const
{
	return bM_IsShunting ||
		(not M_Pilot.GetIsDone() && not M_Pilot.GetIsStuck() && M_Pilot.GetFault() == EShieldRailTrainFault::None);
}

void AShieldRailTrain::ExecuteMoveCommand(const FVector MoveToLocation)
{
	SetTurretsToAutoEngage(true);
	bM_WantsPatrol = false;
	bM_HasMoveOrder = true;
	const UShieldRailRoundhouseComponent* Roundhouse = M_Roundhouse.Get();
	const bool bGoesHome = IsValid(Roundhouse) && Roundhouse->GetIsOnPlate(MoveToLocation);
	const EShieldRailTrainFault Fault = bGoesHome ? GoHome() : EShieldRailTrainFault::None;
	if (Fault != EShieldRailTrainFault::None)
	{
		ShieldRailTrainTexts::ShowFault(*this, Fault);
	}
	if (Fault != EShieldRailTrainFault::None || bM_IsShunting)
	{
		OnOrderDone();
		return;
	}
	if (not bGoesHome)
	{
		M_SecondsUntilHome = 0.0;
		M_Pilot.Order(EShieldRailTrainOrder::GoTo, FVector2D(MoveToLocation));
	}
}

// The next order says where it goes; an attack order leaves the drive alone.
void AShieldRailTrain::TerminateMoveCommand()
{
	bM_HasMoveOrder = false;
}

void AShieldRailTrain::ExecutePatrolCommand(const FVector PatrolToLocation)
{
	SetTurretsToAutoEngage(true);
	ShieldRailTrainTexts::ShowFault(*this, StartPatrol());
}

void AShieldRailTrain::TerminatePatrolCommand()
{
}

void AShieldRailTrain::ExecuteStopCommand()
{
	SetTurretsToAutoEngage(false);
	bM_WantsPatrol = false;
	M_SecondsUntilHome = 0.0;
	if (not bM_IsShunting)
	{
		M_Pilot.Order(EShieldRailTrainOrder::Stand);
	}
}

void AShieldRailTrain::OnOrderDone()
{
	if (not bM_HasMoveOrder)
	{
		return;
	}
	bM_HasMoveOrder = false;
	DoneExecutingCommand(EAbilityID::IdMove);
}

void AShieldRailTrain::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not IsUnitAlive())
	{
		SinkWreck(DeltaSeconds);
		return;
	}
	if (M_Wagons.IsEmpty())
	{
		return;
	}
	if (not bM_IsShunting)
	{
		Drive(DeltaSeconds);
	}
	PlaceCoupledWagons();
	CheckHealth();
}

void AShieldRailTrain::Drive(const double Seconds)
{
	if (not GetCanDrive())
	{
		// Like all cars it stops when the HQ is lost, but it still shoots.
		M_Motion.Advance(Seconds, 0.0, M_RoomAhead);
		return;
	}
	const bool bWasDone = M_Pilot.GetIsDone();
	const FShieldRailBaseState& State = FindBase()->GetState();
	M_Pilot.Drive(State.GetNetwork(), State.GetTravelRevision(), GetHomes(), Seconds, M_RoomAhead, M_Motion);
	ShowNewFault();
	CheckIsHeld(Seconds);
	if (bWasDone || not M_Pilot.GetIsDone())
	{
		return;
	}
	UShieldRailRoundhouseComponent* Roundhouse = M_Roundhouse.Get();
	if (M_Pilot.GetOrder() == EShieldRailTrainOrder::Home && IsValid(Roundhouse))
	{
		Roundhouse->OnTrainArrived(M_Pilot.GetHomeExit());
	}
	OnOrderDone();
}

EShieldRailTrainFault AShieldRailTrain::FindFault()
{
	if (M_Pilot.GetIsStuck())
	{
		return EShieldRailTrainFault::StuckOnCut;
	}
	const FShieldRailBaseState& State = FindBase()->GetState();
	const bool bIsPatrol = M_Pilot.GetOrder() == EShieldRailTrainOrder::Patrol;
	if (M_Pilot.GetFault() != EShieldRailTrainFault::None || not bIsPatrol)
	{
		return M_Pilot.GetFault();
	}
	if (M_PatrolRevision == State.GetTravelRevision())
	{
		return M_ShownFault;
	}
	M_PatrolRevision = State.GetTravelRevision();
	return FShieldRailTrainPilot::CheckLoop(State.GetNetwork(), FVector2D(GetActorLocation()), M_Wagons.Num());
}

void AShieldRailTrain::CheckIsHeld(const double Seconds)
{
	using namespace ShieldRailTrainPrivate;
	if (M_SecondsUntilHome > 0.0)
	{
		M_SecondsUntilHome -= Seconds;
		if (M_SecondsUntilHome <= 0.0)
		{
			GoHome();
		}
	}
	const bool bIsHeld = GetWantsToDrive() && M_Motion.GetIsStanding() && M_RoomAhead < HeldRoom &&
		M_Motion.GetTrackAhead() > HeldRoom;
	M_HeldSeconds = bIsHeld ? M_HeldSeconds + Seconds : 0.0;
	if (M_HeldSeconds < LongestHold)
	{
		return;
	}
	M_HeldSeconds = 0.0;
	UE_LOG(LogShieldRailTrain, Log, TEXT("SHIELD_TRAIN_TURNS_BACK player=%d order=%d front=%s room=%.0f"), GetPlayer(),
	       static_cast<int32>(M_Pilot.GetOrder()),
	       *M_Motion.GetLine().GetLocation(M_Motion.GetFront()).ToCompactString(), M_RoomAhead);
	if (M_Pilot.GetOrder() == EShieldRailTrainOrder::GoTo)
	{
		M_Pilot.Order(EShieldRailTrainOrder::Stand);
		ShieldRailTrainTexts::ShowTrackTaken(*this);
		OnOrderDone();
		return;
	}
	if (M_Pilot.GetOrder() == EShieldRailTrainOrder::Home)
	{
		M_Pilot.Order(EShieldRailTrainOrder::Patrol);
		M_SecondsUntilHome = SecondsBeforeNextTryHome;
	}
	M_Pilot.TurnBack();
}

void AShieldRailTrain::LeaveTrackForOthers()
{
	const bool bCanLeave = not bM_IsShunting && M_Pilot.GetOrder() != EShieldRailTrainOrder::Home && M_SecondsUntilHome <= 0.0;
	if (bCanLeave && GoHome() == EShieldRailTrainFault::None)
	{
		ShieldRailTrainTexts::ShowMakesRoom(*this);
	}
}

void AShieldRailTrain::ShowNewFault()
{
	const EShieldRailTrainFault Fault = FindFault();
	if (Fault == M_ShownFault)
	{
		return;
	}
	M_ShownFault = Fault;
	ShieldRailTrainTexts::ShowFault(*this, Fault);
	if (M_Pilot.GetOrder() == EShieldRailTrainOrder::GoTo && Fault == EShieldRailTrainFault::NoWay)
	{
		OnOrderDone();
	}
}

void AShieldRailTrain::CheckHealth()
{
	const double Health = GetHealthShare();
	const int32 FirstBurnt = M_Wagons.Num() - ShieldRailTrainDamage::GetBurntCount(Health, M_Wagons.Num());
	for (int32 Index = FirstBurnt; Index < M_Wagons.Num(); ++Index)
	{
		if (not M_Wagons[Index].bIsBurnt)
		{
			BurnWagon(M_Wagons[Index]);
		}
	}
	const bool bFlees = Health > 0.0 && Health <= GetDefault<UShieldRailTrainSettings>()->GoesHomeAtHealth;
	if (not bFlees || bM_HasFledHome || bM_IsShunting)
	{
		return;
	}
	bM_HasFledHome = true;
	if (M_Pilot.GetOrder() != EShieldRailTrainOrder::Home && GoHome() == EShieldRailTrainFault::None)
	{
		ShieldRailTrainTexts::ShowGoesHome(*this);
	}
}

void AShieldRailTrain::BurnWagon(FShieldRailTrainWagon& Wagon)
{
	using namespace ShieldRailTrainPrivate;
	const UShieldRailTrainSettings* Settings = GetDefault<UShieldRailTrainSettings>();
	RemoveTurrets(Wagon);
	Wagon.bIsBurnt = true;
	Wagon.Hull->EmptyOverrideMaterials();
	Wagon.Hull->SetStaticMesh(Settings->GetDesign(Wagon.Kind).BurntHull.LoadSynchronous());
	const FVector Middle = Wagon.Hull->GetComponentLocation() + FVector(0.0, 0.0, HullHeight);
	if (UGameExplosionsManager* Explosions = FRTS_Statics::GetGameExplosionsManager(this); IsValid(Explosions))
	{
		Explosions->SpawnRTSExplosionAtLocation(ERTS_ExplosionType::Tank_Large, Middle, true);
	}
	UE_LOG(LogShieldRailTrain, Log, TEXT("SHIELD_TRAIN_WAGON_BURNT player=%d kind=%d health=%.2f"), GetPlayer(),
	       static_cast<int32>(Wagon.Kind), GetHealthShare());
	if (UNiagaraSystem* Smoke = Settings->WagonSmoke.LoadSynchronous())
	{
		Wagon.Smoke = UNiagaraFunctionLibrary::SpawnSystemAttached(
			Smoke, Wagon.Hull, NAME_None, FVector(0.0, 0.0, HullHeight), FRotator::ZeroRotator,
			EAttachLocation::KeepRelativeOffset, true);
	}
}

void AShieldRailTrain::UnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive())
	{
		return;
	}
	bM_IsDying = true;
	for (FShieldRailTrainWagon& Wagon : M_Wagons)
	{
		if (not Wagon.bIsBurnt)
		{
			BurnWagon(Wagon);
		}
		Wagon.Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (IsValid(SelectionComponent))
	{
		SelectionComponent->SetCanBeSelected(false);
	}
	if (UShieldRailRoundhouseComponent* Roundhouse = M_Roundhouse.Get())
	{
		Roundhouse->OnTrainLost();
	}
	UE_LOG(LogShieldRailTrain, Log, TEXT("SHIELD_TRAIN_LOST player=%d"), GetPlayer());
	Super::UnitDies(DeathType);
}

void AShieldRailTrain::SinkWreck(const double Seconds)
{
	using namespace ShieldRailTrainPrivate;
	const double WholeSeconds = GetDefault<UShieldRailTrainSettings>()->WreckSeconds;
	M_WreckSeconds += Seconds;
	if (M_WreckSeconds < WholeSeconds)
	{
		return;
	}
	const FVector Down(0.0, 0.0, -SinkSpeed * Seconds);
	for (const FShieldRailTrainWagon& Wagon : M_Wagons)
	{
		Wagon.Hull->AddWorldOffset(Down);
		for (UStaticMeshComponent* Bogie : Wagon.Bogies)
		{
			Bogie->AddWorldOffset(Down);
		}
	}
	if (M_WreckSeconds > WholeSeconds + SinkSeconds)
	{
		Destroy();
	}
}
