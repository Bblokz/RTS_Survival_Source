// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailRoundhouseComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailNetwork.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSpur.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Pooling/Manager/RTSTimedProgressBarManager.h"
#include "RTS_Survival/GameUI/Pooled_TimedProgressBars/Pooling/WorldSubSystem/RTSTimedProgressBarWorldSubsystem.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "ShieldRailTrain.h"
#include "ShieldRailTrainSettings.h"
#include "ShieldRailTrainTexts.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailRoundhouse, Log, All);

namespace ShieldRailRoundhousePrivate
{
	// Repairs are paid in steps, so that they stop when the metal is gone.
	constexpr int32 RepairStepsPerWagon = 10;
	constexpr double ProgressHeight = 700.0;
}

UShieldRailRoundhouseComponent::UShieldRailRoundhouseComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

UShieldRailRoundhouseComponent* UShieldRailRoundhouseComponent::FindOrAdd(
	AActor& Building, AShieldRailBase& Base, const int32 RegionId)
{
	UShieldRailRoundhouseComponent* Roundhouse = Building.FindComponentByClass<UShieldRailRoundhouseComponent>();
	if (not IsValid(Roundhouse))
	{
		Roundhouse = NewObject<UShieldRailRoundhouseComponent>(&Building);
		Roundhouse->RegisterComponent();
		Building.AddInstanceComponent(Roundhouse);
	}
	Roundhouse->M_Base = &Base;
	Roundhouse->M_RegionId = RegionId;
	return Roundhouse;
}

UShieldRailRoundhouseComponent* UShieldRailRoundhouseComponent::FindForPlayer(const UWorld* World, const int32 Player)
{
	const AShieldRailBase* Base = AShieldRailBase::FindForPlayer(World, Player);
	if (not IsValid(Base))
	{
		return nullptr;
	}
	for (const FShieldRailTenant& Tenant : Base->GetTenants())
	{
		AActor* Building = Tenant.Building.Get();
		UShieldRailRoundhouseComponent* Roundhouse =
			IsValid(Building) ? Building->FindComponentByClass<UShieldRailRoundhouseComponent>() : nullptr;
		if (IsValid(Roundhouse) && not Roundhouse->bM_IsLost)
		{
			return Roundhouse;
		}
	}
	return nullptr;
}

void UShieldRailRoundhouseComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickEnabled(not FRTSNetRole::GetIsConnectedClient(*this));
}

void UShieldRailRoundhouseComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		OnBuildingLost();
	}
	Super::EndPlay(EndPlayReason);
}

int32 UShieldRailRoundhouseComponent::GetPlayer() const
{
	return FRTSPlayers::GetOwningPlayerOfActor(GetOwner());
}

bool UShieldRailRoundhouseComponent::GetIsStanding() const
{
	ABuildingExpansion* Building = Cast<ABuildingExpansion>(GetOwner());
	return not bM_IsLost && RTSFunctionLibrary::RTSIsValid(Building) && Building->GetIsStanding();
}

const TArray<FShieldRailTrainHome>& UShieldRailRoundhouseComponent::GetHomes() const
{
	const AShieldRailBase* Base = M_Base.Get();
	if (IsValid(Base) && M_HomesRevision != Base->GetState().GetTravelRevision())
	{
		M_HomesRevision = Base->GetState().GetTravelRevision();
		UpdateHomes(*Base);
	}
	return M_Homes;
}

void UShieldRailRoundhouseComponent::UpdateHomes(const AShieldRailBase& Base) const
{
	M_Homes.Reset();
	const FShieldRailNetwork& Network = Base.GetState().GetNetwork();
	const FShieldRailPlatform* Platform = Base.GetState().FindPlatform(M_RegionId);
	if (Platform == nullptr)
	{
		return;
	}
	const FShieldRailTrack* Exits[] = {
		ShieldRailSpur::Find(Network, Platform->Region), ShieldRailSpur::FindSecond(Network, Platform->Region)
	};
	for (int32 ExitIndex = 0; ExitIndex < UE_ARRAY_COUNT(Exits); ++ExitIndex)
	{
		const FShieldRailTrack* Track = Exits[ExitIndex];
		const FShieldRailStretch* Stretch = Track == nullptr ? nullptr : Network.FindStretchOnTrack(Track->Id, 0.0);
		if (Stretch == nullptr || not Track->bIsBuilt)
		{
			continue;
		}
		const double Height = Stretch->Curve.GetLocation(0.0).Z;
		M_Homes.Add({Track->Id, {Stretch->Id, 0.0}, FVector(FVector2D(GetOwner()->GetActorLocation()), Height), ExitIndex});
	}
}

bool UShieldRailRoundhouseComponent::GetIsOnPlate(const FVector& Location) const
{
	const AShieldRailBase* Base = M_Base.Get();
	const FShieldRailPlatform* Platform = IsValid(Base) ? Base->GetState().FindPlatform(M_RegionId) : nullptr;
	return Platform != nullptr && Platform->Region.GetOutline().GetDistance(FVector2D(Location)) <= 0.0;
}

double UShieldRailRoundhouseComponent::GetExitYaw(const FShieldRailTrainHome& Home) const
{
	const AShieldRailBase* Base = M_Base.Get();
	const FVector InnerEnd = ShieldRailTravel::GetLocation(Base->GetState().GetNetwork(), Home.InnerEnd);
	return FRotator::NormalizeAxis((InnerEnd - Home.TableCentre).Rotation().Yaw - GetOwner()->GetActorRotation().Yaw);
}

double UShieldRailRoundhouseComponent::GetRailHeight() const
{
	return GetHomes().IsEmpty()
		       ? ShieldRailRoundhouseKit::PlateTop
		       : GetHomes()[0].TableCentre.Z - GetOwner()->GetActorLocation().Z;
}

FText UShieldRailRoundhouseComponent::CheckWagon(const EShieldRailWagonKind Kind) const
{
	if (not GetIsStanding())
	{
		return ShieldRailTrainTexts::GetNotStandingText();
	}
	if (UShieldRailSupplyComponent::GetIsCutOff(GetOwner()))
	{
		return ShieldRailTrainTexts::GetCutOffText();
	}
	return ShieldRailTrainTexts::GetRefusalText(M_Yard.CheckWagon(Kind));
}

TMap<ERTSResourceType, int32> UShieldRailRoundhouseComponent::GetWagonCosts(const EShieldRailWagonKind Kind) const
{
	const UShieldRailTrainSettings* Settings = GetDefault<UShieldRailTrainSettings>();
	const FShieldRailWagonDesign& Design = Settings->GetDesign(Kind);
	const float Share = M_Yard.FindBurnt(Kind) == INDEX_NONE ? 1.f : Settings->BurntWagonPriceShare;
	return {
		{ERTSResourceType::Resource_Radixite, FMath::RoundToInt32(Design.Radixite * Share)},
		{ERTSResourceType::Resource_Metal, FMath::RoundToInt32(Design.Metal * Share)}
	};
}

bool UShieldRailRoundhouseComponent::AddWagon(const EShieldRailWagonKind Kind)
{
	if (not CheckWagon(Kind).IsEmpty())
	{
		return false;
	}
	const float Seconds = GetDefault<UShieldRailTrainSettings>()->GetDesign(Kind).BuildSeconds;
	const int32 Stall = M_Yard.AddWagon(Kind, Seconds);
	if (Stall == INDEX_NONE)
	{
		return false;
	}
	ShowBuildProgress(Stall, Kind, Seconds);
	UE_LOG(LogShieldRailRoundhouse, Log, TEXT("SHIELD_TRAIN_WAGON player=%d kind=%d stall=%d seconds=%.0f"), GetPlayer(),
	       static_cast<int32>(Kind), Stall, Seconds);
	return true;
}

void UShieldRailRoundhouseComponent::ShowBuildProgress(
	const int32 Stall, const EShieldRailWagonKind Kind, const float Seconds) const
{
	using namespace ShieldRailRoundhouseKit;
	const URTSTimedProgressBarWorldSubsystem* Bars = GetWorld()->GetSubsystem<URTSTimedProgressBarWorldSubsystem>();
	URTSTimedProgressBarManager* Manager = IsValid(Bars) ? Bars->GetTimedProgressBarManager() : nullptr;
	if (not IsValid(Manager) || GetPlayer() != FRTSPlayerStates::GetLocalPlayer(this))
	{
		return;
	}
	const FVector Offset = FRotator(0.0, GetStallYaw(Stall), 0.0).RotateVector(
		FVector(StallRadius, 0.0, ShieldRailRoundhousePrivate::ProgressHeight));
	Manager->ActivateTimedProgressBarAnchored(
		GetOwner()->GetRootComponent(), Offset, 0.f, Seconds, true, ERTSProgressBarType::Default, true,
		ShieldRailTrainTexts::GetWagonName(Kind).ToString(), 1.f);
}

EShieldRailTrainFault UShieldRailRoundhouseComponent::SendOut()
{
	const AShieldRailBase* Base = M_Base.Get();
	const TArray<int32> Stalls = M_Yard.GetTrain();
	if (not GetIsStanding() || Stalls.IsEmpty() || M_Yard.GetIsOut())
	{
		return EShieldRailTrainFault::NotBuilt;
	}
	if (not IsValid(Base) || Base->GetState().GetIsHQLost())
	{
		return EShieldRailTrainFault::BaseLost;
	}
	const double RoomForTrain = ShieldRailRoundhouseKit::SpurInnerEnd + ShieldRailTrainKit::GetTrainLength(Stalls.Num());
	for (const FShieldRailTrainHome& Home : GetHomes())
	{
		const FShieldRailTrainLine WayOut = FShieldRailTrainPilot::MakeWayOut(Base->GetState().GetNetwork(), Home);
		if (WayOut.GetLength() < RoomForTrain)
		{
			UE_LOG(LogShieldRailRoundhouse, Log, TEXT("SHIELD_TRAIN_NO_WAY_OUT player=%d exit=%d way=%.0f needed=%.0f ends=%s unbuilt=%d"),
			       GetPlayer(), Home.ExitIndex, WayOut.GetLength(), RoomForTrain,
			       WayOut.Points.IsEmpty() ? TEXT("-") : *WayOut.Points.Last().ToCompactString(),
			       Base->GetState().GetNetwork().GetTracks().FilterByPredicate([](const FShieldRailTrack& Track)
			       {
				       return not Track.bIsBuilt;
			       }).Num());
			continue;
		}
		TArray<EShieldRailWagonKind> Kinds;
		for (const int32 Stall : Stalls)
		{
			Kinds.Add(M_Yard.GetStalls()[Stall].Kind);
		}
		AShieldRailTrain* Train = AShieldRailTrain::SpawnTrain(
			*GetWorld(), GetPlayer(), GetOwner()->GetActorTransform(), Kinds, M_Yard.GetTrainHealth());
		if (not IsValid(Train))
		{
			return EShieldRailTrainFault::NoWay;
		}
		M_Train = Train;
		M_TrainStalls = Stalls;
		M_Yard.SetIsOut(true);
		Train->SetRoundhouse(this);
		Train->SetIsShunting(true);
		Train->StartPatrol();
		M_Shunter.StartOut(Stalls, GetExitYaw(Home), WayOut);
		PlaceLooseWagons();
		UE_LOG(LogShieldRailRoundhouse, Log, TEXT("SHIELD_TRAIN_LEAVES player=%d wagons=%d exit=%d"), GetPlayer(),
		       Stalls.Num(), Home.ExitIndex);
		return EShieldRailTrainFault::None;
	}
	return EShieldRailTrainFault::NoExit;
}

EShieldRailTrainFault UShieldRailRoundhouseComponent::ToggleTrain()
{
	AShieldRailTrain* Train = M_Train.Get();
	if (not IsValid(Train))
	{
		return SendOut();
	}
	const bool bIsComingHome = Train->GetPilot().GetOrder() == EShieldRailTrainOrder::Home && not Train->GetIsShunting();
	return bIsComingHome ? Train->StartPatrol() : Train->GoHome();
}

void UShieldRailRoundhouseComponent::OnTrainArrived(const int32 ExitIndex)
{
	AShieldRailTrain* Train = M_Train.Get();
	const FShieldRailTrainHome* Home = GetHomes().FindByPredicate([ExitIndex](const FShieldRailTrainHome& Candidate)
	{
		return Candidate.ExitIndex == ExitIndex;
	});
	if (not IsValid(Train) || Home == nullptr || not GetIsStanding())
	{
		return;
	}
	Train->SetIsShunting(true);
	M_Shunter.StartHome(M_TrainStalls, GetExitYaw(*Home));
	UE_LOG(LogShieldRailRoundhouse, Log, TEXT("SHIELD_TRAIN_ARRIVES player=%d wagons=%d exit=%d"), GetPlayer(),
	       M_TrainStalls.Num(), ExitIndex);
}

void UShieldRailRoundhouseComponent::OnTrainLost()
{
	M_Shunter.Abort();
	for (const int32 Stall : M_TrainStalls)
	{
		M_Yard.ClearStall(Stall);
	}
	M_TrainStalls.Reset();
	M_Yard.SetIsOut(false);
	M_Train.Reset();
}

void UShieldRailRoundhouseComponent::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not GetIsStanding())
	{
		if (bM_IsOpen)
		{
			OnBuildingLost();
		}
		return;
	}
	if (not bM_IsOpen)
	{
		Open();
	}
	Shunt(DeltaTime);
	PlaceParts();
	if (UShieldRailSupplyComponent::GetIsCutOff(GetOwner()))
	{
		return;
	}
	if (M_Yard.Advance(DeltaTime))
	{
		UE_LOG(LogShieldRailRoundhouse, Log, TEXT("SHIELD_TRAIN_WAGON_READY player=%d train=%d"), GetPlayer(),
		       M_Yard.GetTrain().Num());
	}
	Repair(DeltaTime);
}

void UShieldRailRoundhouseComponent::Open()
{
	const UShieldRailTrainSettings* Settings = GetDefault<UShieldRailTrainSettings>();
	bM_IsOpen = true;
	M_Rim = AddPart(Settings->Rim.LoadSynchronous());
	M_Table = AddPart(Settings->Table.LoadSynchronous());
	UStaticMesh* PanelMesh = Settings->DoorPanel.LoadSynchronous();
	for (int32 Panel = 0; Panel < ShieldRailRoundhouseKit::StallCount * ShieldRailRoundhouseKit::PanelsPerDoor; ++Panel)
	{
		M_DoorPanels.Add(AddPart(PanelMesh));
	}
	if (not GetHomes().IsEmpty())
	{
		M_Shunter.SetRestYaw(GetExitYaw(GetHomes()[0]));
	}
	AdoptTrain();
}

UStaticMeshComponent* UShieldRailRoundhouseComponent::AddPart(UStaticMesh* Mesh)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(GetOwner());
	Part->SetStaticMesh(Mesh);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetupAttachment(GetOwner()->GetRootComponent());
	GetOwner()->AddInstanceComponent(Part);
	Part->RegisterComponent();
	return Part;
}

void UShieldRailRoundhouseComponent::RemoveParts()
{
	TArray<UStaticMeshComponent*> Parts = {M_Rim, M_Table};
	Parts.Append(M_DoorPanels);
	for (UStaticMeshComponent* Part : Parts)
	{
		if (IsValid(Part))
		{
			Part->DestroyComponent();
		}
	}
	M_Rim = nullptr;
	M_Table = nullptr;
	M_DoorPanels.Reset();
}

void UShieldRailRoundhouseComponent::AdoptTrain()
{
	AShieldRailTrain* Train = AShieldRailTrain::FindForPlayer(GetWorld(), GetPlayer());
	if (not IsValid(Train))
	{
		return;
	}
	M_Yard.Clear();
	M_TrainStalls.Reset();
	for (const FShieldRailTrainWagon& Wagon : Train->GetWagons())
	{
		M_TrainStalls.Add(M_Yard.AddWagon(Wagon.Kind, 0.0));
	}
	M_Yard.Advance(0.0);
	M_Yard.SetIsOut(true);
	M_Train = Train;
	Train->SetRoundhouse(this);
}

void UShieldRailRoundhouseComponent::OnBuildingLost()
{
	if (bM_IsLost)
	{
		return;
	}
	bM_IsLost = true;
	RemoveParts();
	M_Yard.Clear();
	AShieldRailTrain* Train = M_Train.Get();
	M_Train.Reset();
	if (not IsValid(Train))
	{
		return;
	}
	const int32 CoupledCount = Train->GetMotion().GetWagonCount();
	const bool bWasShunting = Train->GetIsShunting();
	M_Shunter.Abort();
	Train->OnRoundhouseLost();
	if (not bWasShunting)
	{
		return;
	}
	if (CoupledCount == 0)
	{
		Train->UnitDies(ERTSDeathType::Kinetic);
		return;
	}
	Train->KeepWagons(CoupledCount);
	Train->SetIsShunting(false);
}

void UShieldRailRoundhouseComponent::Shunt(const double Seconds)
{
	AShieldRailTrain* Train = M_Train.Get();
	if (IsValid(Train) && not Train->GetIsShunting() && Train->GetPilot().GetOrder() == EShieldRailTrainOrder::Home)
	{
		const int32 Exit = Train->GetPilot().GetHomeExit();
		for (const FShieldRailTrainHome& Home : GetHomes())
		{
			if (Home.ExitIndex == Exit)
			{
				M_Shunter.SetRestYaw(GetExitYaw(Home));
			}
		}
	}
	const UShieldRailTrainSettings* Settings = GetDefault<UShieldRailTrainSettings>();
	const FShieldRailShunterSpeeds Speeds = {
		Settings->TableDegreesPerSecond, Settings->CouplingSpeed, Settings->DoorSeconds
	};
	FShieldRailTrainMotion NoTrain;
	const bool bIsShunting = IsValid(Train) && Train->GetIsShunting();
	const bool bIsDone = M_Shunter.Advance(
		Seconds, Speeds, bIsShunting ? Train->GetMotion() : NoTrain,
		bIsShunting ? Train->GetRoomAhead() : TNumericLimits<double>::Max());
	if (not bIsShunting)
	{
		return;
	}
	PlaceLooseWagons();
	if (bIsDone)
	{
		OnShuntingDone();
	}
}

void UShieldRailRoundhouseComponent::OnShuntingDone()
{
	AShieldRailTrain* Train = M_Train.Get();
	UE_LOG(LogShieldRailRoundhouse, Log, TEXT("SHIELD_TRAIN_%s player=%d wagons=%d health=%.2f"),
	       M_Shunter.GetIsGoingOut() ? TEXT("COUPLED") : TEXT("PUT_AWAY"), GetPlayer(), M_TrainStalls.Num(),
	       Train->GetHealthShare());
	if (M_Shunter.GetIsGoingOut())
	{
		Train->SetIsShunting(false);
		return;
	}
	M_Yard.SetTrainHealth(M_TrainStalls, Train->GetHealthShare());
	M_Yard.SetIsOut(false);
	M_TrainStalls.Reset();
	M_Train.Reset();
	Train->Destroy();
}

void UShieldRailRoundhouseComponent::PlaceLooseWagons() const
{
	AShieldRailTrain* Train = M_Train.Get();
	const FTransform Building = GetOwner()->GetActorTransform();
	const double Height = GetRailHeight();
	for (int32 Index = 0; Index < M_Shunter.GetWagons().Num(); ++Index)
	{
		const FShieldRailLooseWagon& Wagon = M_Shunter.GetWagons()[Index];
		if (Wagon.bIsCoupled)
		{
			continue;
		}
		FShieldRailWagonSeat Seat =
			ShieldRailRoundhouseKit::GetWagonSeat(Wagon.TrackYaw, Wagon.Radius, Wagon.WagonYaw, Height);
		Seat.Body *= Building;
		Seat.Bogies[0] *= Building;
		Seat.Bogies[1] *= Building;
		Train->PlaceLooseWagon(Index, Seat);
	}
}

void UShieldRailRoundhouseComponent::PlaceParts()
{
	using namespace ShieldRailRoundhouseKit;
	if (IsValid(M_Table) && M_ShownTableYaw != M_Shunter.GetTableYaw())
	{
		M_ShownTableYaw = M_Shunter.GetTableYaw();
		M_Table->SetRelativeRotation(FRotator(0.0, M_ShownTableYaw, 0.0));
	}
	for (int32 Stall = 0; Stall < StallCount && M_DoorPanels.Num() == StallCount * PanelsPerDoor; ++Stall)
	{
		const double Openness = M_Shunter.GetDoorOpenness(Stall);
		if (M_ShownDoors[Stall] == Openness)
		{
			continue;
		}
		M_ShownDoors[Stall] = Openness;
		for (int32 Panel = 0; Panel < PanelsPerDoor; ++Panel)
		{
			M_DoorPanels[Stall * PanelsPerDoor + Panel]->SetRelativeTransform(GetDoorPanel(Stall, Panel, Openness));
		}
	}
}

void UShieldRailRoundhouseComponent::Repair(const double Seconds)
{
	using namespace ShieldRailRoundhousePrivate;
	if (M_Yard.GetIsOut() || not M_Yard.GetNeedsRepair())
	{
		M_RepairSeconds = 0.0;
		return;
	}
	const UShieldRailTrainSettings* Settings = GetDefault<UShieldRailTrainSettings>();
	const double StepSeconds = Settings->RepairSecondsPerWagon / RepairStepsPerWagon;
	M_RepairSeconds += Seconds;
	if (M_RepairSeconds < StepSeconds)
	{
		return;
	}
	M_RepairSeconds = 0.0;
	if (TryPayForRepair(FMath::DivideAndRoundUp(Settings->RepairMetalPerWagon, RepairStepsPerWagon)))
	{
		M_Yard.Repair(1.0 / RepairStepsPerWagon);
	}
}

bool UShieldRailRoundhouseComponent::TryPayForRepair(const int32 Metal) const
{
	if (GetPlayer() != FRTSPlayerStates::GetLocalPlayer(this))
	{
		// The enemy AI has books of its own.
		return true;
	}
	UPlayerResourceManager* Resources = FRTS_Statics::GetPlayerResourceManager(this);
	const TMap<ERTSResourceType, int32> Costs = {{ERTSResourceType::Resource_Metal, Metal}};
	return IsValid(Resources) && Resources->GetCanPayForCost(Costs) == EPlayerError::Error_None &&
		Resources->PayForCosts(Costs);
}
