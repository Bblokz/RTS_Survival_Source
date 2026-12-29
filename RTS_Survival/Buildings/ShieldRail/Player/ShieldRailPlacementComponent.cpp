// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlacementComponent.h"

#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailRoundhouseComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Roundhouse/ShieldRailTrainTexts.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBaysComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPassing.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPieceSet.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSites.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/PlacementPanel/W_PlacementPanel.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailConstructionComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCartComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Magazine/ShieldRailShellCartComponent.h"
#include "ShieldRailDepot.h"
#include "ShieldRailGhost.h"
#include "ShieldRailMarkers.h"
#include "ShieldRailOutline.h"
#include "ShieldRailPlacementTexts.h"
#include "ShieldRailWheelReachDecal.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelArm.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelReach.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"

namespace ShieldRailPlacementPrivate
{
	// From the middle of a snapped plate to the mouse.
	constexpr double PlateSnapReach = 1600.0;
	constexpr double TrackSnapReach = 700.0;
	constexpr double TurnStepDegrees = 15.0;
	// Clicking the last point again ends the track there.
	constexpr double SmallestPointGap = 150.0;
	constexpr int32 LargestRouteCount = 3;
	const FLinearColor AllowedColour(0.08f, 0.8f, 0.05f);
}

UShieldRailPlacementComponent::UShieldRailPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UShieldRailPlacementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DestroyHelpers();
	Super::EndPlay(EndPlayReason);
}

ACPPController* UShieldRailPlacementComponent::GetPlayerController() const
{
	return Cast<ACPPController>(GetOwner());
}

bool UShieldRailPlacementComponent::GetIsValidBase() const
{
	if (IsValid(M_Base))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, TEXT("M_Base"), TEXT("GetIsValidBase"), GetOwner());
	return false;
}

UW_PlacementPanel* UShieldRailPlacementComponent::GetPlacementPanel() const
{
	const ACPPController* Controller = GetPlayerController();
	const ACPPConstructionPreview* Preview = IsValid(Controller) ? Controller->CPPConstructionPreviewRef : nullptr;
	return IsValid(Preview) ? Preview->GetPlacementPanel() : nullptr;
}

const FShieldRailBuilding* UShieldRailPlacementComponent::GetDesign() const
{
	return ShieldRailDepot::GetItem(M_Type) == EShieldRailDepotItem::Plate
		       ? &ShieldRailBuildings::GetEmptyPlate()
		       : ShieldRailBuildings::Find(M_Type);
}

bool UShieldRailPlacementComponent::StartPlacement(
	UTrainerComponent* Trainer, const EBuildingExpansionType Type, const TMap<ERTSResourceType, int32>& Costs)
{
	CancelPlacement();
	const EShieldRailDepotItem Item = ShieldRailDepot::GetItem(Type);
	AShieldRailBase* Base = AShieldRailBase::FindForPlayer(GetWorld(), FRTSPlayerStates::GetLocalPlayer(this));
	if (Item == EShieldRailDepotItem::GunCar && IsValid(Base))
	{
		BuyGunCar(*Base, Type, Costs);
		return false;
	}
	if (Item == EShieldRailDepotItem::DropCart && IsValid(Base))
	{
		BuyCart(*Base, Costs);
		return false;
	}
	if (Item == EShieldRailDepotItem::WheelCart && IsValid(Base))
	{
		BuyWheelCart(*Base, Costs);
		return false;
	}
	if (Item == EShieldRailDepotItem::ShellCart && IsValid(Base))
	{
		BuyShellCart(*Base, Costs);
		return false;
	}
	if (Item == EShieldRailDepotItem::HQBay && IsValid(Base))
	{
		BuyBay(*Base, Type, Costs);
		return false;
	}
	if (Item == EShieldRailDepotItem::Wagon || Item == EShieldRailDepotItem::TrainOrder)
	{
		OrderInRoundhouse(Trainer, Type);
		return false;
	}
	if (Type == EBuildingExpansionType::BTX_RusRailRoundhouse && IsValid(
		UShieldRailRoundhouseComponent::FindForPlayer(GetWorld(), FRTSPlayerStates::GetLocalPlayer(this))))
	{
		GetPlayerController()->DisplayErrorText(ShieldRailTrainTexts::GetSecondRoundhouseText());
		return false;
	}
	const bool bIsPlaced = Item == EShieldRailDepotItem::Building || Item == EShieldRailDepotItem::Plate ||
		Item == EShieldRailDepotItem::Track || Item == EShieldRailDepotItem::Passing;
	if (not bIsPlaced || not IsValid(Trainer) || not IsValid(Base) || not Base->GetHasHeadquarters())
	{
		return false;
	}
	M_Base = Base;
	M_Trainer = Trainer;
	M_Type = Type;
	M_ItemCosts = Costs;
	M_Mode = Item == EShieldRailDepotItem::Track
		         ? EShieldRailPlacementMode::Track
		         : Item == EShieldRailDepotItem::Passing
		         ? EShieldRailPlacementMode::Passing
		         : EShieldRailPlacementMode::Plate;
	M_NextPlanSeconds = 0.0;
	bM_IsPlanOld = true;
	SpawnHelpers();
	SetComponentTickEnabled(true);
	return true;
}

void UShieldRailPlacementComponent::BuyGunCar(
	const AShieldRailBase& Base, const EBuildingExpansionType Type, const TMap<ERTSResourceType, int32>& Costs) const
{
	ACPPController* Controller = GetPlayerController();
	UShieldRailTrafficComponent* Traffic = Base.GetTraffic();
	if (not IsValid(Controller) || not IsValid(Traffic))
	{
		return;
	}
	if (not Traffic->GetCanAddGunCar())
	{
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetNoRoomForCarText(
			Traffic->GetGunCarCount(), Traffic->GetGunCarLimit()));
		return;
	}
	if (not TryPay(Costs))
	{
		return;
	}
	if (not IsValid(Traffic->AddGunCar(ShieldRailDepot::GetGunDesign(Type))))
	{
		Refund(Costs);
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetHallTakenText());
	}
}

void UShieldRailPlacementComponent::BuyBay(
	AShieldRailBase& Base, const EBuildingExpansionType Type, const TMap<ERTSResourceType, int32>& Costs) const
{
	ACPPController* Controller = GetPlayerController();
	UShieldRailHQBaysComponent* Bays = UShieldRailHQBaysComponent::FindOrAdd(Base);
	if (not IsValid(Controller) || not IsValid(Bays))
	{
		return;
	}
	const EShieldRailBayRefusal Refusal = Bays->GetRefusal(Type);
	if (Refusal != EShieldRailBayRefusal::None)
	{
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetBayRefusalText(Refusal));
		return;
	}
	if (TryPay(Costs) && not IsValid(Bays->StartBay(Type, Costs)))
	{
		Refund(Costs);
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetBayRefusalText(EShieldRailBayRefusal::NotInGame));
	}
}

bool UShieldRailPlacementComponent::CancelBay(const EBuildingExpansionType Type) const
{
	AShieldRailBase* Base = AShieldRailBase::FindForPlayer(GetWorld(), FRTSPlayerStates::GetLocalPlayer(this));
	TMap<ERTSResourceType, int32> PaidCosts;
	if (not IsValid(Base) || not UShieldRailHQBaysComponent::FindOrAdd(*Base)->CancelBay(Type, PaidCosts))
	{
		return false;
	}
	Refund(PaidCosts);
	return true;
}

void UShieldRailPlacementComponent::OrderInRoundhouse(
	const UTrainerComponent* Trainer, const EBuildingExpansionType Type) const
{
	ACPPController* Controller = GetPlayerController();
	const AActor* Building = IsValid(Trainer) ? Trainer->GetOwner() : nullptr;
	UShieldRailRoundhouseComponent* Roundhouse =
		IsValid(Building) ? Building->FindComponentByClass<UShieldRailRoundhouseComponent>() : nullptr;
	if (not IsValid(Controller) || not IsValid(Roundhouse))
	{
		return;
	}
	if (ShieldRailDepot::GetItem(Type) == EShieldRailDepotItem::TrainOrder)
	{
		ShieldRailTrainTexts::ShowFault(*Building, Roundhouse->ToggleTrain());
		return;
	}
	const EShieldRailWagonKind Kind = ShieldRailDepot::GetWagonKind(Type);
	const FText Refusal = Roundhouse->CheckWagon(Kind);
	if (not Refusal.IsEmpty())
	{
		Controller->DisplayErrorText(Refusal);
		return;
	}
	const TMap<ERTSResourceType, int32> Costs = Roundhouse->GetWagonCosts(Kind);
	if (TryPay(Costs) && not Roundhouse->AddWagon(Kind))
	{
		Refund(Costs);
	}
}

void UShieldRailPlacementComponent::BuyCart(
	const AShieldRailBase& Base, const TMap<ERTSResourceType, int32>& Costs) const
{
	ACPPController* Controller = GetPlayerController();
	UShieldRailCartComponent* Carts = Base.GetCarts();
	if (not IsValid(Controller) || not IsValid(Carts))
	{
		return;
	}
	if (Carts->GetCartCount() >= Carts->GetCartLimit())
	{
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetNoMoreCartsText(Carts->GetCartLimit()));
		return;
	}
	if (not TryPay(Costs))
	{
		return;
	}
	if (not IsValid(Carts->AddCart()))
	{
		Refund(Costs);
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetHallTakenText());
	}
}

void UShieldRailPlacementComponent::BuyWheelCart(
	const AShieldRailBase& Base, const TMap<ERTSResourceType, int32>& Costs) const
{
	ACPPController* Controller = GetPlayerController();
	UShieldRailCartComponent* Carts = Base.GetCarts();
	if (not IsValid(Controller) || not IsValid(Carts))
	{
		return;
	}
	if (Carts->GetWheelCartCount() >= UShieldRailCartComponent::GetWheelCartLimit())
	{
		Controller->DisplayErrorText(
			ShieldRailPlacementTexts::GetNoMoreWheelCartsText(UShieldRailCartComponent::GetWheelCartLimit()));
		return;
	}
	if (not Carts->GetHasOreAtTrack())
	{
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetNoOreText());
		return;
	}
	if (not TryPay(Costs))
	{
		return;
	}
	if (not IsValid(Carts->AddWheelCart()))
	{
		Refund(Costs);
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetHallTakenText());
	}
}

void UShieldRailPlacementComponent::BuyShellCart(AShieldRailBase& Base, const TMap<ERTSResourceType, int32>& Costs) const
{
	ACPPController* Controller = GetPlayerController();
	UShieldRailShellCartComponent* Carts = UShieldRailShellCartComponent::FindOrAdd(Base);
	if (not IsValid(Controller) || not IsValid(Carts))
	{
		return;
	}
	if (Carts->GetCartCount() >= UShieldRailShellCartComponent::GetCartLimit())
	{
		Controller->DisplayErrorText(
			ShieldRailPlacementTexts::GetNoMoreShellCartsText(UShieldRailShellCartComponent::GetCartLimit()));
		return;
	}
	if (not TryPay(Costs))
	{
		return;
	}
	if (not IsValid(Carts->AddCart()))
	{
		Refund(Costs);
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetHallTakenText());
	}
}

void UShieldRailPlacementComponent::SpawnHelpers()
{
	M_Markers = GetWorld()->SpawnActor<AShieldRailMarkers>();
	M_Outline = GetWorld()->SpawnActor<AShieldRailOutline>();
	if (M_Mode == EShieldRailPlacementMode::Track)
	{
		M_Reach = GetWorld()->SpawnActor<AShieldRailWheelReachDecal>();
	}
	const FShieldRailBuilding* Design = GetDesign();
	if (M_Mode != EShieldRailPlacementMode::Plate || Design == nullptr || M_Type == EBuildingExpansionType::BTX_RusRailPlate)
	{
		return;
	}
	M_Ghost = GetWorld()->SpawnActor<AShieldRailGhost>();
	if (UMaterialInstanceDynamic* Allowed = UMaterialInstanceDynamic::Create(GetRefusedMaterial(), this))
	{
		Allowed->SetVectorParameterValue(TEXT("Color"), ShieldRailPlacementPrivate::AllowedColour);
		M_AllowedMaterial = Allowed;
	}
	if (IsValid(M_Ghost))
	{
		M_Ghost->SetActorHiddenInGame(true);
		M_Ghost->ShowClass(LoadClass<ABuildingExpansion>(nullptr, *Design->GetClassPath()), M_AllowedMaterial);
	}
}

void UShieldRailPlacementComponent::DestroyHelpers()
{
	if (IsValid(M_Markers))
	{
		M_Markers->Destroy();
	}
	if (IsValid(M_Ghost))
	{
		M_Ghost->Destroy();
	}
	if (IsValid(M_Outline))
	{
		M_Outline->Destroy();
	}
	if (IsValid(M_Reach))
	{
		M_Reach->Destroy();
	}
	M_Reach = nullptr;
	M_Outline = nullptr;
	M_Markers = nullptr;
	M_Ghost = nullptr;
}

void UShieldRailPlacementComponent::CancelPlacement()
{
	if (not GetIsPlacing())
	{
		return;
	}
	M_Mode = EShieldRailPlacementMode::Idle;
	SetComponentTickEnabled(false);
	DestroyHelpers();
	if (IsValid(M_Base))
	{
		M_Base->HidePlan();
	}
	if (UW_PlacementPanel* Panel = GetPlacementPanel())
	{
		Panel->HidePanel();
	}
	M_Points.Reset();
	M_PlatePlan = FShieldRailBuildingPlan();
	M_TrackPlan = FShieldRailTrackPlan();
	M_RouteIndex = 0;
	bM_WantsRoutes = false;
	bM_HasPlan = false;
	bM_HasMouse = false;
}

void UShieldRailPlacementComponent::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not GetIsPlacing())
	{
		SetComponentTickEnabled(false);
		return;
	}
	const UTrainerComponent* Trainer = M_Trainer.Get();
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Trainer) || not Trainer->GetIsAbleToTrain() || not IsValid(M_Base))
	{
		if (IsValid(Controller))
		{
			Controller->StopShieldRailPlacement();
		}
		CancelPlacement();
		return;
	}
	if (IsValid(Controller) && Controller->WasInputKeyJustPressed(EKeys::Tab))
	{
		ShowNextRoute();
	}
	UpdateMouse();
	UpdatePlan();
	if (IsValid(M_Markers) && bM_HasMouse)
	{
		M_Markers->UpdatePlaces(*M_Base);
		M_Markers->ShowNear(M_Mouse);
	}
	UpdatePanel(DeltaTime);
}

void UShieldRailPlacementComponent::UpdateMouse()
{
#if RTS_WITH_MAP_TESTS
	if (M_MapTestCursor.IsSet())
	{
		M_Mouse = M_MapTestCursor.GetValue();
		bM_HasMouse = true;
		return;
	}
#endif
	const ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller))
	{
		bM_HasMouse = false;
		return;
	}
	const FVector Ground =
		Controller->GetCursorWorldPosition(DeveloperSettings::UIUX::SightDistanceMouse, bM_HasMouse);
	M_Mouse = bM_HasMouse ? Ground : M_Mouse;
}

void UShieldRailPlacementComponent::UpdatePlan()
{
	constexpr double SmallestMove = 50.0;
	// After a slow plan the game gets this many times as long before the next one.
	constexpr double RestFactor = 4.0;
	const bool bHasMoved = FVector::DistSquared2D(M_Mouse, M_PlannedMouse) > FMath::Square(SmallestMove);
	const bool bHasBaseChanged = M_PlannedTravelRevision != M_Base->GetState().GetTravelRevision();
	const bool bIsPlanGood = not bHasMoved && not bM_IsPlanOld && not bHasBaseChanged;
	const double StartSeconds = FPlatformTime::Seconds();
	if (not bM_HasMouse || bIsPlanGood || StartSeconds < M_NextPlanSeconds)
	{
		return;
	}
	MakePlan();
	UpdateGhost();
	UpdateOutline();
	UpdateReach();
	const double EndSeconds = FPlatformTime::Seconds();
	M_NextPlanSeconds = EndSeconds + (EndSeconds - StartSeconds) * RestFactor;
}

void UShieldRailPlacementComponent::MakePlan()
{
	if (not GetIsValidBase())
	{
		return;
	}
	M_PlannedMouse = M_Mouse;
	M_PlannedTravelRevision = M_Base->GetState().GetTravelRevision();
	bM_IsPlanOld = false;
	if (M_Mode == EShieldRailPlacementMode::Track)
	{
		MakeTrackPlan();
		return;
	}
	if (M_Mode == EShieldRailPlacementMode::Passing)
	{
		MakePassingPlan();
		return;
	}
	MakePlatePlan();
}

bool UShieldRailPlacementComponent::GetIsPlacingTrack() const
{
	return M_Mode == EShieldRailPlacementMode::Track || M_Mode == EShieldRailPlacementMode::Passing;
}

void UShieldRailPlacementComponent::MakePassingPlan()
{
	FShieldRailPassingRequest Request;
	Request.Kind = ShieldRailDepot::GetPassingKind(M_Type);
	Request.Point = FVector2D(M_Mouse);
	Request.bIsFlipped = bM_IsFlipped;
	M_Base->BeginPlanning({}, {}, {Request.Point});
	M_TrackRevision = M_Base->GetState().GetRevision();
	M_TrackPlan = M_Base->PlanPassing(Request);
	// Nothing is shown far from the track.
	bM_HasPlan = M_TrackPlan.Refusal != EShieldRailRefusal::NotConnected;
	M_Base->ShowTrackPlan(M_TrackPlan);
}

void UShieldRailPlacementComponent::MakePlatePlan()
{
	const FShieldRailBuilding* Design = GetDesign();
	if (Design == nullptr)
	{
		return;
	}
	bM_HasPlan = true;
	bM_IsIsland = false;
	M_PlatePlan = M_Base->PlanRebuild(M_Type);
	const bool bIsAtOldPlate = M_PlatePlan.bIsRebuild &&
		M_PlatePlan.Purchase.Platform.Region.GetOutline().GetDistance(FVector2D(M_Mouse)) <= 0.0;
	if (bIsAtOldPlate)
	{
		M_PlateRegion = M_PlatePlan.Purchase.Platform.Region;
		M_PlateSite = M_PlatePlan.Site;
		M_Base->ShowBuildingPlan(M_PlatePlan);
		return;
	}
	M_Base->BeginPlanning({}, {}, {FVector2D(M_Mouse)});
	FShieldRailPlanOptions Options;
	Options.LargestNewTrackLength = GetDefault<UShieldRailSettings>()->LargestPlayerLinkMetres * 100.0;
	Options.RouteIndex = M_RouteIndex;
	Options.WantedRouteCount = bM_WantsRoutes ? ShieldRailPlacementPrivate::LargestRouteCount : 1;
	const TOptional<FShieldRailSite> Snapped = FindSnappedSite(*Design);
	const FVector2D PlateCentre(M_Mouse);
	const double Yaw = Snapped.IsSet() ? Snapped->ActorYawDegrees : M_YawDegrees;
	const FVector2D ActorLocation =
		Snapped.IsSet() ? Snapped->ActorLocation : Design->GetActorLocation(PlateCentre, Yaw);
	M_PlatePlan = M_Base->PlanBuilding(*Design, ActorLocation, Yaw, Options);
	M_PlateRegion = Design->MakeRegion(M_Base->GetState().GetNextRegionId(), ActorLocation, Yaw);
	M_PlateSite = M_PlatePlan.GetIsAllowed()
		              ? M_PlatePlan.Site
		              : FTransform(FRotator(0.0, Yaw, 0.0), FVector(ActorLocation, M_Mouse.Z));
	bM_IsIsland = not Snapped.IsSet() || Snapped->Kind != EShieldRailSiteKind::Loop;
	M_Base->ShowBuildingPlan(M_PlatePlan);
}

TOptional<FShieldRailSite> UShieldRailPlacementComponent::FindSnappedSite(const FShieldRailBuilding& Design) const
{
	FShieldRailSiteQuery Query;
	Query.RegionId = M_Base->GetState().GetNextRegionId();
	TOptional<FShieldRailSite> Best;
	double BestScore = UE_DOUBLE_BIG_NUMBER;
	for (const FShieldRailSite& Site : ShieldRailSites::GetSites(Design, M_Base->GetState().GetRegions(), Query))
	{
		const double Distance = FVector2D::Distance(Site.Region.Centre, FVector2D(M_Mouse));
		if (Site.Kind == EShieldRailSiteKind::Island || Distance > ShieldRailPlacementPrivate::PlateSnapReach)
		{
			continue;
		}
		// One degree off counts as much as this many centimetres.
		constexpr double CentimetresPerDegree = 20.0;
		const double Turn = FMath::Abs(FRotator::NormalizeAxis(Site.ActorYawDegrees - M_YawDegrees));
		const double Score = Distance + Turn * CentimetresPerDegree;
		if (Score < BestScore && M_Base->GetIsGroundFree(Site.Region))
		{
			BestScore = Score;
			Best = Site;
		}
	}
	return Best;
}

TArray<FVector2D> UShieldRailPlacementComponent::GetTrackPoints() const
{
	TArray<FVector2D> Points = M_Points;
	const TOptional<FVector> OpenEnd = IsValid(M_Markers)
		                                   ? M_Markers->FindNear(FVector2D(M_Mouse), ShieldRailPlacementPrivate::TrackSnapReach)
		                                   : TOptional<FVector>();
	const FVector2D Last(OpenEnd.Get(M_Mouse));
	if (Points.IsEmpty() || FVector2D::Distance(Points.Last(), Last) >= ShieldRailPlacementPrivate::SmallestPointGap)
	{
		Points.Add(Last);
	}
	return Points;
}

void UShieldRailPlacementComponent::MakeTrackPlan()
{
	const TArray<FVector2D> Points = GetTrackPoints();
	bM_HasPlan = not M_Points.IsEmpty() && Points.Num() >= 2;
	if (not bM_HasPlan)
	{
		M_Base->HidePlan();
		return;
	}
	M_Base->BeginPlanning({}, {}, Points);
	M_TrackRevision = M_Base->GetState().GetRevision();
	M_TrackPlan = M_Base->PlanTrack(Points, ShieldRailPlacementPrivate::TrackSnapReach);
	M_Base->ShowTrackPlan(M_TrackPlan);
}

void UShieldRailPlacementComponent::Rotate(const bool bIsClockwise)
{
	const double Step = ShieldRailPlacementPrivate::TurnStepDegrees * (bIsClockwise ? 1.0 : -1.0);
	M_YawDegrees = FRotator::NormalizeAxis(M_YawDegrees + Step);
	bM_IsFlipped = not bM_IsFlipped;
	bM_IsPlanOld = true;
}

void UShieldRailPlacementComponent::ShowNextRoute()
{
	if (M_Mode != EShieldRailPlacementMode::Plate)
	{
		return;
	}
	M_RouteIndex += bM_WantsRoutes || M_PlatePlan.Purchase.RouteCount > 0 ? 1 : 0;
	bM_WantsRoutes = true;
	bM_IsPlanOld = true;
}

bool UShieldRailPlacementComponent::TryTakeBackPoint()
{
	if (M_Mode != EShieldRailPlacementMode::Track || M_Points.IsEmpty())
	{
		return false;
	}
	M_Points.Pop();
	bM_IsPlanOld = true;
	return true;
}

bool UShieldRailPlacementComponent::OnPrimaryClick(const FVector& ClickedLocation)
{
	if (not GetIsPlacing() || not GetIsValidBase())
	{
		return true;
	}
	UpdateMouse();
	M_Mouse = bM_HasMouse ? M_Mouse : ClickedLocation;
	// The preview may be a few frames behind the mouse.
	MakePlan();
	if (M_Mode == EShieldRailPlacementMode::Passing)
	{
		return BuyPassing();
	}
	return M_Mode == EShieldRailPlacementMode::Track ? ClickTrack() : BuyPlate();
}

bool UShieldRailPlacementComponent::BuyPassing()
{
	if (not bM_HasPlan)
	{
		return false;
	}
	if (not M_TrackPlan.GetIsAllowed())
	{
		ShowRefusal(M_TrackPlan.Refusal);
		return false;
	}
	return BuyTrack();
}

bool UShieldRailPlacementComponent::BuyPlate()
{
	if (not M_PlatePlan.GetIsAllowed())
	{
		ShowRefusal(M_PlatePlan.Purchase.Refusal);
		return false;
	}
	const TMap<ERTSResourceType, int32> Costs = GetTotalCosts();
	if (not TryPay(Costs))
	{
		return false;
	}
	const bool bIsPlate = ShieldRailDepot::GetItem(M_Type) == EShieldRailDepotItem::Plate;
	const bool bIsPlaced = bIsPlate
		                       ? M_Base->CommitPlate(M_PlatePlan)
		                       : IsValid(UShieldRailConstructionComponent::FindOrAdd(*M_Base)->StartBuilding(M_PlatePlan));
	if (not bIsPlaced)
	{
		Refund(Costs);
		ShowRefusal(EShieldRailRefusal::Blocked);
	}
	return bIsPlaced;
}

bool UShieldRailPlacementComponent::ClickTrack()
{
	const TArray<FVector2D> Points = GetTrackPoints();
	const bool bIsSamePoint = Points.Num() == M_Points.Num();
	if (M_Points.IsEmpty())
	{
		M_Points = Points;
		bM_IsPlanOld = true;
		return false;
	}
	if (not bM_HasPlan)
	{
		return false;
	}
	if (not M_TrackPlan.GetIsAllowed())
	{
		ShowRefusal(M_TrackPlan.Refusal);
		return false;
	}
	// The last point lies on track of the base, or was clicked twice.
	if (bIsSamePoint && GetIsTrackLoose())
	{
		if (ACPPController* Controller = GetPlayerController())
		{
			Controller->DisplayErrorText(ShieldRailPlacementTexts::GetLooseTrackText());
		}
		return false;
	}
	if (bIsSamePoint || M_TrackPlan.EndJoin.GetIsJoined())
	{
		return BuyTrack();
	}
	M_Points = Points;
	bM_IsPlanOld = true;
	return false;
}

bool UShieldRailPlacementComponent::GetIsTrackLoose() const
{
	return bM_HasPlan && not M_TrackPlan.StartJoin.GetIsJoined() && not M_TrackPlan.EndJoin.GetIsJoined();
}

bool UShieldRailPlacementComponent::BuyTrack()
{
	const TMap<ERTSResourceType, int32> Costs = GetTotalCosts();
	if (not TryPay(Costs))
	{
		return false;
	}
	if (M_Base->CommitTrack(M_TrackPlan, M_TrackRevision))
	{
		return true;
	}
	Refund(Costs);
	bM_IsPlanOld = true;
	return false;
}

TMap<ERTSResourceType, int32> UShieldRailPlacementComponent::GetTotalCosts() const
{
	const bool bIsTrack = GetIsPlacingTrack();
	// The price of track in the menu is that of a hundred metres; its length sets what is paid.
	TMap<ERTSResourceType, int32> Costs = bIsTrack ? TMap<ERTSResourceType, int32>() : M_ItemCosts;
	const double Length = bIsTrack ? M_TrackPlan.Curve.GetLength() : M_PlatePlan.Purchase.NewTrackLength;
	if (not bM_HasPlan)
	{
		return Costs;
	}
	for (const TPair<ERTSResourceType, int32>& Cost : AShieldRailBase::GetTrackCosts(Length, bIsTrack))
	{
		Costs.FindOrAdd(Cost.Key) += Cost.Value;
	}
	return Costs;
}

bool UShieldRailPlacementComponent::GetCanPay() const
{
	const ACPPController* Controller = GetPlayerController();
	const UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	return IsValid(Resources) && Resources->GetCanPayForCost(GetTotalCosts()) == EPlayerError::Error_None;
}

bool UShieldRailPlacementComponent::TryPay(const TMap<ERTSResourceType, int32>& Costs) const
{
	ACPPController* Controller = GetPlayerController();
	UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (not IsValid(Resources))
	{
		return false;
	}
	const EPlayerError Error = Resources->GetCanPayForCost(Costs);
	if (Error != EPlayerError::Error_None)
	{
		Controller->DisplayErrorMessage(Error);
		return false;
	}
	return Resources->PayForCosts(Costs);
}

void UShieldRailPlacementComponent::Refund(const TMap<ERTSResourceType, int32>& Costs) const
{
	const ACPPController* Controller = GetPlayerController();
	UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (IsValid(Resources))
	{
		Resources->RefundCosts(Costs);
	}
}

void UShieldRailPlacementComponent::ShowRefusal(const EShieldRailRefusal Refusal) const
{
	if (ACPPController* Controller = GetPlayerController())
	{
		Controller->DisplayErrorText(ShieldRailPlacementTexts::GetRefusalText(Refusal));
	}
}

void UShieldRailPlacementComponent::UpdateGhost() const
{
	if (not IsValid(M_Ghost))
	{
		return;
	}
	M_Ghost->SetActorHiddenInGame(not bM_HasPlan);
	M_Ghost->SetActorTransform(M_PlateSite);
	M_Ghost->SetMaterial(M_PlatePlan.GetIsAllowed() ? M_AllowedMaterial.Get() : GetRefusedMaterial());
}

UMaterialInterface* UShieldRailPlacementComponent::GetRefusedMaterial() const
{
	const UShieldRailPieceSet* Pieces = GetDefault<UShieldRailSettings>()->PieceSet.LoadSynchronous();
	return IsValid(Pieces)
		       ? Pieces->GetPreviewMaterial(EShieldRailPieceType::RailPair_400, EShieldRailLook::Refused)
		       : nullptr;
}

void UShieldRailPlacementComponent::UpdateOutline() const
{
	if (not IsValid(M_Outline) || not GetIsValidBase())
	{
		return;
	}
	const bool bIsTrack = GetIsPlacingTrack();
	const bool bIsAllowed = bIsTrack ? M_TrackPlan.GetIsAllowed() : M_PlatePlan.GetIsAllowed();
	if (not bM_HasPlan || bIsAllowed)
	{
		M_Outline->Clear();
		return;
	}
	if (bIsTrack)
	{
		M_Outline->ShowTrack(*M_Base, M_TrackPlan, GetTrackPoints());
		return;
	}
	M_Outline->ShowPlate(*M_Base, M_PlateRegion);
}

void UShieldRailPlacementComponent::UpdateReach() const
{
	if (not IsValid(M_Reach) || not GetIsValidBase())
	{
		return;
	}
	const UShieldRailTrafficComponent* Traffic = M_Base->GetTraffic();
	const UShieldRailCartComponent* Carts = M_Base->GetCarts();
	if (not IsValid(Traffic) || not IsValid(Carts))
	{
		return;
	}
	// New track splits the track that it joins, so that the places there move too.
	const bool bHasNewTrack = bM_HasPlan && M_TrackPlan.GetIsAllowed();
	const FShieldRailNetwork Network = ShieldRailWheelReach::MakeFinished(
		bHasNewTrack ? M_TrackPlan.Network : M_Base->GetState().GetNetwork());
	const FVector2D Mouse(M_Mouse);
	FShieldRailWheelReachView View;
	View.Places = ShieldRailWheelReach::PickPlaces(
		Network, Traffic->GetCartSpots(Network), bHasNewTrack ? M_TrackPlan.TrackId : INDEX_NONE, Mouse);
	View.Ore = ShieldRailWheelReach::FindOre(View.Places, Carts->FindOre(), Mouse);
	M_Reach->Show(View);
}

#if RTS_WITH_MAP_TESTS
bool UShieldRailPlacementComponent::MapTest_GetFitsAt(const FVector& Cursor)
{
	M_MapTestCursor = Cursor;
	UpdateMouse();
	MakePlan();
	UpdateGhost();
	UpdateOutline();
	UpdateReach();
	return bM_HasPlan &&
		(GetIsPlacingTrack() ? M_TrackPlan.GetIsAllowed() : M_PlatePlan.GetIsAllowed());
}
#endif

FShieldRailPlacementInfo UShieldRailPlacementComponent::MakeInfo() const
{
	const FShieldRailPurchase& Purchase = M_PlatePlan.Purchase;
	FShieldRailPlacementInfo Info;
	Info.Type = M_Type;
	Info.bIsTrack = GetIsPlacingTrack();
	Info.bIsPassing = M_Mode == EShieldRailPlacementMode::Passing;
	Info.bHasPlan = bM_HasPlan;
	Info.bShowsWheelReach = IsValid(M_Reach) && not M_Reach->GetView().Places.IsEmpty();
	Info.bHasNoWheelStop = IsValid(M_Reach) && bM_HasPlan && M_TrackPlan.GetIsAllowed() && not Info.bShowsWheelReach;
	Info.bIsRebuild = M_PlatePlan.bIsRebuild;
	Info.bIsIsland = bM_IsIsland;
	Info.bIsLoose = Info.bIsTrack && GetIsTrackLoose();
	const EShieldRailRefusal PlateRefusal = Info.bIsRebuild ? EShieldRailRefusal::None : Purchase.Refusal;
	Info.Refusal = not bM_HasPlan ? EShieldRailRefusal::None : Info.bIsTrack ? M_TrackPlan.Refusal : PlateRefusal;
	Info.ItemCosts = M_ItemCosts;
	const double Length = Info.bIsTrack ? M_TrackPlan.Curve.GetLength() : Purchase.NewTrackLength;
	Info.TrackCosts = AShieldRailBase::GetTrackCosts(Length, Info.bIsTrack);
	Info.TrackMetres = Length / 100.0;
	Info.RouteIndex = M_RouteIndex;
	Info.RouteCount = Purchase.RouteCount;
	constexpr int32 LargestCount = 2;
	Info.RoutesToHQ = Purchase.GetIsAllowed()
		                  ? Purchase.Network.GetRouteCountToHQ(Purchase.Platform.Region.Id, LargestCount)
		                  : 0;
	Info.bCanPay = GetCanPay();
	return Info;
}

void UShieldRailPlacementComponent::UpdatePanel(const float DeltaTime) const
{
	UW_PlacementPanel* Panel = GetPlacementPanel();
	if (not IsValid(Panel))
	{
		return;
	}
	Panel->ShowPanel();
	Panel->SetContent(ShieldRailPlacementTexts::MakeContent(MakeInfo()));
	Panel->UpdateDocking(GetPreviewBounds(), DeltaTime);
}

FBox UShieldRailPlacementComponent::GetPreviewBounds() const
{
	constexpr double PanelHeight = 400.0;
	const bool bIsPlate = M_Mode == EShieldRailPlacementMode::Plate && bM_HasPlan;
	const FVector Centre = bIsPlate ? FVector(M_PlateRegion.Centre, M_Mouse.Z) : M_Mouse;
	const double HalfSize = bIsPlate ? M_PlateRegion.HalfExtent.GetMax() : ShieldRailPlacementPrivate::TrackSnapReach;
	FBox Bounds = FBox::BuildAABB(Centre, FVector(HalfSize, HalfSize, PanelHeight));
	if (M_Mode == EShieldRailPlacementMode::Track && not M_Points.IsEmpty())
	{
		Bounds += FVector(M_Points.Last(), M_Mouse.Z);
	}
	return Bounds;
}
