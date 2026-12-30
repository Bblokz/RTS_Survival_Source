// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailSupplyTrain.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSpur.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Works/ShieldRailWorksComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Works/ShieldRailWorksSettings.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "ShieldRailSupplyRoute.h"
#include "ShieldRailSupplyTrainSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailSupplyTrain, Log, All);

namespace ShieldRailSupplyTrainPrivate
{
	// From the inner end of the spur on to where the front stops: a hand before the other side of the drum.
	constexpr double DockLength = 1800.0;
	// Of the line on both sides of a crossing, clear of the middle of a car.
	constexpr double HalfCrossing = 430.0;
	constexpr double TakesCrossingFrom = 300.0;
	constexpr double GapBeforeCut = 150.0;
	constexpr double PointStep = 100.0;
	constexpr float FadeSeconds = 0.6f;

	TArray<const FShieldRailStretch*> GetStretches(const FShieldRailNetwork& Network, const int32 TrackId)
	{
		TArray<const FShieldRailStretch*> Stretches;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			if (Stretch.TrackId == TrackId)
			{
				Stretches.Add(&Stretch);
			}
		}
		Stretches.Sort([](const FShieldRailStretch& Left, const FShieldRailStretch& Right)
		{
			return Left.TrackStart < Right.TrackStart;
		});
		return Stretches;
	}

	/** @return The track itself and the way on over the spur, up to where the front of the train stops. */
	TArray<FVector> GetPoints(const TArray<const FShieldRailStretch*>& Stretches)
	{
		TArray<FVector> Points;
		for (const FShieldRailStretch* Stretch : Stretches)
		{
			const double Length = Stretch->Curve.GetLength();
			const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / PointStep));
			for (int32 Step = Points.IsEmpty() ? 0 : 1; Step <= StepCount; ++Step)
			{
				Points.Add(Stretch->Curve.GetLocation(Length * Step / StepCount));
			}
		}
		if (Points.Num() > 1)
		{
			// The spur runs on in the same line, set in the floor of the plate.
			Points.Add(Points.Last() + (Points.Last() - Points[Points.Num() - 2]).GetSafeNormal2D() * DockLength);
		}
		return Points;
	}
}

AShieldRailSupplyTrain::AShieldRailSupplyTrain()
{
	PrimaryActorTick.bCanEverTick = true;
	SetCanBeDamaged(false);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AShieldRailSupplyTrain* AShieldRailSupplyTrain::Find(const AShieldRailBase& Base, const int32 RegionId)
{
	for (TActorIterator<AShieldRailSupplyTrain> It(Base.GetWorld()); It; ++It)
	{
		if (It->M_Base == &Base && It->M_RegionId == RegionId)
		{
			return *It;
		}
	}
	return nullptr;
}

AShieldRailSupplyTrain* AShieldRailSupplyTrain::FindOrSpawn(AShieldRailBase& Base, const int32 RegionId)
{
	if (AShieldRailSupplyTrain* Known = Find(Base, RegionId))
	{
		return Known;
	}
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShieldRailSupplyTrain* Train = Base.GetWorld()->SpawnActor<AShieldRailSupplyTrain>(
		StaticClass(), FTransform::Identity, Parameters);
	if (IsValid(Train))
	{
		Train->M_Base = &Base;
		Train->M_RegionId = RegionId;
		Train->MakeMeshes();
	}
	return Train;
}

void AShieldRailSupplyTrain::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const AShieldRailBase* Base = M_Base.Get(); IsValid(Base) && IsValid(Base->GetTraffic()))
	{
		Base->GetTraffic()->SetHeldCrossings(this, {});
	}
	Super::EndPlay(EndPlayReason);
}

UStaticMeshComponent* AShieldRailSupplyTrain::AddPart(UStaticMesh* Mesh)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetStaticMesh(Mesh);
	Part->SetCanEverAffectNavigation(false);
	Part->SetReceivesDecals(false);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetVisibility(false);
	Part->SetupAttachment(GetRootComponent());
	AddInstanceComponent(Part);
	Part->RegisterComponent();
	return Part;
}

void AShieldRailSupplyTrain::MakeMeshes()
{
	constexpr int32 BogieCount = 2;
	const UShieldRailSupplyTrainSettings& Settings = *GetDefault<UShieldRailSupplyTrainSettings>();
	M_Tunnel = AddPart(Settings.Tunnel.LoadSynchronous());
	for (int32 Index = 0; Index < FShieldRailSupplyRun::WagonCount; ++Index)
	{
		FShieldRailSupplyWagon& Wagon = M_Wagons.AddDefaulted_GetRef();
		Wagon.Body = AddPart(Index == 0 ? Settings.Loco.LoadSynchronous() : nullptr);
		for (int32 Bogie = 0; Bogie < BogieCount; ++Bogie)
		{
			Wagon.Bogies.Add(AddPart(Settings.Bogie.LoadSynchronous()));
		}
	}
	SetIsFull(true);
	M_DriveSound = NewObject<UAudioComponent>(this);
	M_DriveSound->SetAutoActivate(false);
	M_DriveSound->SetSound(Settings.DriveSound.LoadSynchronous());
	M_DriveSound->AttenuationSettings = GetDefault<UShieldRailWorksSettings>()->Attenuation.LoadSynchronous();
	M_DriveSound->SetVolumeMultiplier(Settings.DriveVolume);
	M_DriveSound->SetupAttachment(M_Wagons[0].Body);
	AddInstanceComponent(M_DriveSound);
	M_DriveSound->RegisterComponent();
	if (const AShieldRailBase* Base = M_Base.Get(); IsValid(Base))
	{
		FRTS_TeamColor::RefreshTeamColorForOwningPlayer(this, Base->GetOwningPlayer());
	}
}

void AShieldRailSupplyTrain::SetIsFull(const bool bIsFull)
{
	const TArray<FShieldRailSupplyWagonDesign>& Designs = GetDefault<UShieldRailSupplyTrainSettings>()->Wagons;
	for (int32 Index = 1; Index < M_Wagons.Num() && not Designs.IsEmpty(); ++Index)
	{
		const FShieldRailSupplyWagonDesign& Design = Designs[(Index - 1) % Designs.Num()];
		M_Wagons[Index].Body->SetStaticMesh((bIsFull ? Design.Full : Design.Empty).LoadSynchronous());
	}
}

bool AShieldRailSupplyTrain::ReadTrack()
{
	using namespace ShieldRailSupplyTrainPrivate;
	constexpr int32 EndsOfCrossing = 3;
	const FShieldRailBaseState& State = M_Base->GetState();
	const FShieldRailPlatform* Platform = State.FindPlatform(M_RegionId);
	const FShieldRailNetwork& Network = State.GetNetwork();
	const FShieldRailTrack* Track =
		Platform == nullptr ? nullptr : ShieldRailSupplyRoute::Find(Network, Platform->Region);
	if (Track == nullptr)
	{
		return false;
	}
	M_TravelRevision = State.GetTravelRevision();
	bM_IsLineBuilt = Track->bIsBuilt;
	const TArray<const FShieldRailStretch*> Stretches = GetStretches(Network, Track->Id);
	if (not M_Run.GetHasTrack())
	{
		// It never changes its course while the region is there.
		M_Run.SetTrack(GetPoints(Stretches));
	}
	const TArray<FShieldRailSupplyCrossingPlace> Old = MoveTemp(M_Crossings);
	M_Crossings.Reset();
	M_Cuts.Reset();
	const auto AddPlace = [this, &Old](const FVector2D& Place, const FVector2D& Part)
	{
		constexpr double SamePlace = 50.0;
		const bool bIsHeld = Old.ContainsByPredicate([&Place](const FShieldRailSupplyCrossingPlace& Known)
		{
			return Known.bIsHeld && FVector2D::Distance(Known.Place, Place) < SamePlace;
		});
		M_Crossings.Add({Place, Part, bIsHeld});
	};
	for (const FShieldRailStretch* Stretch : Stretches)
	{
		const double Start = FShieldRailSupplyRun::LengthBeforeTrack + Stretch->TrackStart;
		for (const FVector2D& Cut : Network.GetCutsOnStretch(*Stretch))
		{
			M_Cuts.Add(Cut + FVector2D(Start));
		}
		if (Network.GetEndsAtNode(Stretch->StartNodeId).Num() >= EndsOfCrossing)
		{
			AddPlace(Stretch->Curve.GetPoint(0.0), {Start - HalfCrossing, Start + HalfCrossing});
		}
	}
	// The spur in the drum, where the crane may stand while it builds.
	const double SpurStart = FShieldRailSupplyRun::LengthBeforeTrack + Track->Length;
	for (const double Share : {0.25, 0.75})
	{
		AddPlace(FVector2D(M_Run.GetLine().GetLocation(SpurStart + DockLength * Share)), {SpurStart, SpurStart + DockLength});
	}
	return true;
}

ABuildingExpansion* AShieldRailSupplyTrain::FindBuilding() const
{
	const FShieldRailTenant* Tenant = M_Base->GetTenants().FindByPredicate([this](const FShieldRailTenant& Candidate)
	{
		return Candidate.RegionId == M_RegionId;
	});
	ABuildingExpansion* Building = Tenant == nullptr ? nullptr : Cast<ABuildingExpansion>(Tenant->Building.Get());
	return RTSFunctionLibrary::RTSIsValid(Building) ? Building : nullptr;
}

double AShieldRailSupplyTrain::HoldCrossings()
{
	using namespace ShieldRailSupplyTrainPrivate;
	double Room = UE_DOUBLE_BIG_NUMBER;
	UShieldRailTrafficComponent* Traffic = M_Base->GetTraffic();
	const double TakesFrom = M_Run.GetMotion().GetBrakingLength() + TakesCrossingFrom;
	TArray<FVector2D> Held;
	for (FShieldRailSupplyCrossingPlace& Crossing : M_Crossings)
	{
		// Before it sets off, no train is on the line.
		const TOptional<double> RoomTo = M_Run.GetIsOut() ? M_Run.GetRoomTo(Crossing.Part) : TOptional<double>();
		const bool bIsBehind = not M_Run.GetIsOut() || M_Run.GetHasPassed(Crossing.Part);
		if (bIsBehind)
		{
			Crossing.bIsHeld = false;
			continue;
		}
		if (RoomTo.IsSet() && not Crossing.bIsHeld)
		{
			Crossing.bIsHeld = RoomTo.GetValue() < TakesFrom && not Traffic->GetIsCrossingTaken(Crossing.Place);
			Room = Crossing.bIsHeld ? Room : FMath::Min(Room, RoomTo.GetValue());
		}
		// Under the train it stays closed, also after a change of the track.
		Crossing.bIsHeld |= not RoomTo.IsSet();
		if (Crossing.bIsHeld)
		{
			Held.Add(Crossing.Place);
		}
	}
	Traffic->SetHeldCrossings(this, Held);
	return Room;
}

FShieldRailSupplyLeave AShieldRailSupplyTrain::GetLeave()
{
	ABuildingExpansion* Building = FindBuilding();
	FShieldRailSupplyLeave Leave;
	Leave.bMustLeave = not IsValid(Building) || M_Base->GetState().GetIsHQLost();
	Leave.bCanUnload = IsValid(Building) && Building->GetIsStanding() && not UShieldRailSupplyComponent::GetIsCutOff(Building);
	Leave.bCanSetOff = Leave.bCanUnload && bM_IsLineBuilt && M_Cuts.IsEmpty();
	Leave.RoomAhead = HoldCrossings();
	for (const FVector2D& Cut : M_Cuts)
	{
		const TOptional<double> Room = M_Run.GetIsOut() ? M_Run.GetRoomTo(Cut) : TOptional<double>();
		if (Room.IsSet())
		{
			Leave.RoomAhead = FMath::Min(
				Leave.RoomAhead, FMath::Max(0.0, Room.GetValue() - ShieldRailSupplyTrainPrivate::GapBeforeCut));
		}
	}
	return Leave;
}

void AShieldRailSupplyTrain::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AShieldRailBase* Base = M_Base.Get();
	if (not IsValid(Base))
	{
		Destroy();
		return;
	}
	if (Base->GetState().GetTravelRevision() != M_TravelRevision && not ReadTrack())
	{
		Destroy();
		return;
	}
	ShowTunnel();
	const UShieldRailSupplyTrainSettings& Settings = *GetDefault<UShieldRailSupplyTrainSettings>();
	OnEvent(M_Run.Advance(DeltaSeconds, GetLeave(), {Settings.WaitSeconds, Settings.UnloadSeconds, Settings.TopSpeed}));
	PlaceWagons();
	PlaySounds();
}

bool AShieldRailSupplyTrain::GetIsTunnelShown() const
{
	return IsValid(M_Tunnel) && M_Tunnel->IsVisible();
}

void AShieldRailSupplyTrain::ShowTunnel()
{
	if (not bM_IsLineBuilt || GetIsTunnelShown() || not IsValid(M_Tunnel))
	{
		return;
	}
	const FShieldRailTrainLine& Line = M_Run.GetLine();
	constexpr double Mouth = FShieldRailSupplyRun::LengthBeforeTrack + ShieldRailSupplyRoute::LengthInTunnel;
	const FVector2D Outward = -Line.GetDirection(Mouth);
	M_Tunnel->SetWorldLocationAndRotation(
		Line.GetLocation(Mouth), FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(Outward.Y, Outward.X)), 0.0));
	M_Tunnel->SetVisibility(true);
	M_Tunnel->SetCanEverAffectNavigation(true);
	FRTS_CollisionSetup::SetupObstacleCollision(M_Tunnel, true);
}

void AShieldRailSupplyTrain::OnEvent(const EShieldRailSupplyEvent Event)
{
	if (Event == EShieldRailSupplyEvent::None)
	{
		return;
	}
	UE_LOG(LogShieldRailSupplyTrain, Log, TEXT("SHIELD_SUPPLY_TRAIN region=%d event=%d at=%.0f"), M_RegionId,
	       static_cast<int32>(Event), GetWorld()->GetTimeSeconds());
	if (Event == EShieldRailSupplyEvent::SetOff)
	{
		SetIsFull(true);
		const UShieldRailSupplyTrainSettings& Settings = *GetDefault<UShieldRailSupplyTrainSettings>();
		constexpr double Mouth = FShieldRailSupplyRun::LengthBeforeTrack + ShieldRailSupplyRoute::LengthInTunnel;
		if (USoundBase* Horn = Settings.Horn.LoadSynchronous())
		{
			UGameplayStatics::PlaySoundAtLocation(this, Horn, M_Run.GetLine().GetLocation(Mouth), Settings.HornVolume, 1.f, 0.f,
			                                      M_DriveSound->AttenuationSettings);
		}
	}
	if (Event == EShieldRailSupplyEvent::Delivered)
	{
		++M_DeliveryCount;
		SetIsFull(false);
		Deliver();
	}
	ShowUnloading();
}

void AShieldRailSupplyTrain::ShowUnloading() const
{
	const ABuildingExpansion* Building = FindBuilding();
	UShieldRailWorksComponent* Works =
		IsValid(Building) ? Building->FindComponentByClass<UShieldRailWorksComponent>() : nullptr;
	if (IsValid(Works))
	{
		Works->SetIsUnloading(M_Run.GetStage() == EShieldRailSupplyStage::Unloading);
	}
}

void AShieldRailSupplyTrain::Deliver() const
{
	const int32 Player = FRTSPlayers::CommandOwner(M_Base->GetOwningPlayer());
	const ABuildingExpansion* Building = FindBuilding();
	if (not IsValid(Building) || not FRTSPlayerStates::HasPlayerState(this, Player))
	{
		// The AI pays with building points, not with resources.
		return;
	}
	UPlayerResourceManager* Resources = FRTSPlayerStates::GetResourceManagerOfPlayer(this, Player);
	if (not IsValid(Resources))
	{
		RTSFunctionLibrary::ReportError(TEXT("Supply train: no resource manager for its player"));
		return;
	}
	const TMap<ERTSResourceType, int32>& Goods = GetDefault<UShieldRailSupplyTrainSettings>()->Goods;
	// What does not fit in the stores is lost, as with every delivery.
	(void)Resources->RefundCosts(Goods);
	UAnimatedTextWidgetPoolManager* Texts = FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(this);
	if (not IsValid(Texts) || not FRTSPlayerStates::IsLocalPlayer(this, Player))
	{
		return;
	}
	constexpr double TextHeight = 1500.0;
	constexpr double TextStep = 220.0;
	constexpr float WrapAt = 300.f;
	FVector Place = Building->GetActorLocation() + FVector(0.0, 0.0, TextHeight);
	for (const TPair<ERTSResourceType, int32>& Good : Goods)
	{
		FRTSVerticalSingleResourceTextSettings Text;
		Text.ResourceType = Good.Key;
		Text.AddOrSubtractAmount = Good.Value;
		(void)Texts->ShowSingleAnimatedResourceText(
			Text, Place, true, WrapAt, ETextJustify::Center, FRTSVerticalAnimTextSettings());
		Place.Z += TextStep;
	}
}

void AShieldRailSupplyTrain::PlaceWagons()
{
	for (int32 Index = 0; Index < M_Wagons.Num(); ++Index)
	{
		const FShieldRailSupplyWagon& Wagon = M_Wagons[Index];
		const bool bIsShown = M_Run.GetIsWagonShown(Index);
		if (Wagon.Body->IsVisible() != bIsShown)
		{
			Wagon.Body->SetVisibility(bIsShown);
			for (UStaticMeshComponent* Bogie : Wagon.Bogies)
			{
				Bogie->SetVisibility(bIsShown);
			}
		}
		// The loco carries the sound, so it moves in the dark too.
		if (not M_Run.GetIsOut() || (not bIsShown && Index > 0))
		{
			continue;
		}
		const FShieldRailWagonSeat Seat = M_Run.GetMotion().GetSeat(Index);
		Wagon.Body->SetWorldLocationAndRotation(Seat.Body.GetLocation(), Seat.Body.GetRotation());
		for (int32 Bogie = 0; Bogie < Wagon.Bogies.Num(); ++Bogie)
		{
			Wagon.Bogies[Bogie]->SetWorldLocationAndRotation(
				Seat.Bogies[Bogie].GetLocation(), Seat.Bogies[Bogie].GetRotation());
		}
	}
}

void AShieldRailSupplyTrain::PlaySounds()
{
	using namespace ShieldRailSupplyTrainPrivate;
	if (not IsValid(M_DriveSound))
	{
		return;
	}
	const bool bIsDriving = M_Run.GetIsOut() && not M_Run.GetMotion().GetIsStanding();
	if (bIsDriving == bM_IsHeard)
	{
		return;
	}
	bM_IsHeard = bIsDriving;
	if (bIsDriving)
	{
		M_DriveSound->FadeIn(FadeSeconds);
		return;
	}
	M_DriveSound->FadeOut(FadeSeconds, 0.f);
}
