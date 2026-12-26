// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BridgeLayerComponent.h"

#include "BridgeLayZone.h"
#include "BridgeSiteCheck.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "LaidAssaultBridge.h"
#include "RTS_Survival/Audio/RTSNoticeRouting.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/RTSNetRuntimeActorNotes.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSBridgeLayer, Log, All);

namespace BridgeLayerConstants
{
	constexpr float StandAcceptance = 60.f;
	constexpr float ToleranceAlong = 90.f;
	constexpr float ToleranceAcross = 45.f;
	constexpr float CloseInAcceptance = 25.f;
	// It stops 45 to 60 cm short of its mark and another try brings it no closer; the bridge glides the rest onto the arm.
	constexpr float CloseInToleranceAlong = 80.f;
	constexpr float CloseInToleranceAcross = 45.f;
	constexpr float TurnToleranceDegrees = 4.f;
	constexpr float BackOffDistance = 220.f;
	constexpr int32 MaxDriveAttempts = 3;
	constexpr int32 SettleSteps = 4;
	const FName ArmTag = TEXT("BridgeArm");
	const FName HeadTag = TEXT("BridgeHead");
	const FName RamCylinderTag = TEXT("BridgeRamCylinder");
	const FName RamRodTag = TEXT("BridgeRamRod");
	const FName BridgeTag = TEXT("BridgeCarried");
	const FName BarFrontTag = TEXT("BridgeBarFront");
	const FName BarRearTag = TEXT("BridgeBarRear");
	const FName CabGunTag = TEXT("BridgeCabGun");

	bool GetIsTimed(const EBridgeLayerPhase Phase)
	{
		return Phase == EBridgeLayerPhase::Launching || Phase == EBridgeLayerPhase::RaisingArm
			|| Phase == EBridgeLayerPhase::LoweringArm || Phase == EBridgeLayerPhase::Recovering;
	}

	bool GetHasBridgeInHand(const EBridgeLayerPhase Phase)
	{
		return Phase <= EBridgeLayerPhase::Launching || Phase == EBridgeLayerPhase::Recovering;
	}
}

namespace BridgeLayerWire
{
	constexpr int32 PhaseBytes = 1;
	constexpr int32 TimedBytes = 2;
	constexpr int32 PoseBytes = 14;
	constexpr float TenthsPerUnit = 10.f;
	// The time comes again and again while a phase runs; smaller differences are only rounding and transit.
	constexpr double RetimeSeconds = 0.3;
}

UBridgeLayerComponent::UBridgeLayerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UBridgeLayerComponent::BeginPlay()
{
	// The base adds the lay button; its owner must be known first.
	M_Tank = Cast<ATrackedTankMaster>(GetOwner());
	Super::BeginPlay();
	if (not GetIsValidTank())
	{
		return;
	}
	M_Tank->SetBridgeLayerComponent(this);
	BeginPlay_FindParts();
	BeginPlay_SetStartState();
}

void UBridgeLayerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetComponentTickEnabled(false);
	DestroyPreview();
	const bool bLeavesClosedBridge = EndPlayReason == EEndPlayReason::Destroyed && M_LaidBridge.IsValid()
		&& GetIsArmAtBridge();
	if (bLeavesClosedBridge)
	{
		// The vehicle can be taken away by a mission while its arm still lies under the bridge.
		M_LaidBridge->OpenForTraffic();
	}
	// A vehicle that goes away must not start the order that waited; its hold ends with this component.
	if (EndPlayReason == EEndPlayReason::Destroyed && IsValid(M_Tank) && not M_Tank->IsActorBeingDestroyed())
	{
		ReleaseOrders();
	}
	Super::EndPlay(EndPlayReason);
}

void UBridgeLayerComponent::BeginPlay_FindParts()
{
	using namespace BridgeLayerConstants;
	const auto Find = [this](const FName Tag) -> USceneComponent*
	{
		return Cast<USceneComponent>(M_Tank->FindComponentByTag(USceneComponent::StaticClass(), Tag));
	};
	M_Parts.Arm = Find(ArmTag);
	M_Parts.Head = Find(HeadTag);
	M_Parts.RamCylinder = Find(RamCylinderTag);
	M_Parts.RamRod = Find(RamRodTag);
	M_Parts.Bridge = Find(BridgeTag);
	M_Parts.BarFront = Find(BarFrontTag);
	M_Parts.BarRear = Find(BarRearTag);
	M_CabGun = Cast<UHullWeaponComponent>(M_Tank->FindComponentByTag(UHullWeaponComponent::StaticClass(), CabGunTag));
}

void UBridgeLayerComponent::BeginPlay_SetStartState()
{
	M_BridgeHealth = MissionOptions.BridgeHealth;
	RefreshGunLimits();
	ShowPhase(0.f);
}

bool UBridgeLayerComponent::GetIsValidTank() const
{
	if (IsValid(M_Tank))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Tank", "GetIsValidTank", GetOwner());
	return false;
}

bool UBridgeLayerComponent::GetHasAllParts() const
{
	if (IsValid(M_Parts.Arm) && IsValid(M_Parts.Head) && IsValid(M_Parts.RamCylinder) && IsValid(M_Parts.RamRod)
		&& IsValid(M_Parts.Bridge) && IsValid(M_Parts.BarFront) && IsValid(M_Parts.BarRear))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_Parts", "GetHasAllParts", GetOwner());
	return false;
}

bool UBridgeLayerComponent::GetIsHost() const
{
	return not FRTSNetRole::GetIsConnectedClient(*this);
}

double UBridgeLayerComponent::GetNowSeconds() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

void UBridgeLayerComponent::SetMissionOptions(const FAssaultBridgeMissionOptions& NewOptions)
{
	const bool bIsUndamaged = FMath::IsNearlyEqual(M_BridgeHealth, MissionOptions.BridgeHealth);
	MissionOptions = NewOptions;
	M_BridgeHealth = bIsUndamaged ? NewOptions.BridgeHealth : FMath::Min(M_BridgeHealth, NewOptions.BridgeHealth);
}

bool UBridgeLayerComponent::GiveNewBridge()
{
	if (not GetIsHost() || M_Phase != EBridgeLayerPhase::Empty)
	{
		return false;
	}
	M_LaidBridge.Reset();
	M_BridgeHealth = MissionOptions.BridgeHealth;
	SetPhase(EBridgeLayerPhase::Carrying);
	RefreshButtons();
	return true;
}

void UBridgeLayerComponent::SetPhase(const EBridgeLayerPhase NewPhase)
{
	UE_LOG(LogRTSBridgeLayer, Verbose, TEXT("%s: %s -> %s at %s, yaw %.1f"), *GetNameSafe(GetOwner()),
	       *UEnum::GetValueAsString(M_Phase), *UEnum::GetValueAsString(NewPhase),
	       IsValid(M_Tank) ? *M_Tank->GetActorLocation().ToCompactString() : TEXT("-"),
	       IsValid(M_Tank) ? M_Tank->GetActorRotation().Yaw : 0.f);
	M_Phase = NewPhase;
	M_PhaseStartSeconds = GetNowSeconds();
	SetComponentTickEnabled(BridgeLayerConstants::GetIsTimed(NewPhase));
	ShowPhase(0.f);
	RefreshGunLimits();
	BP_OnPhaseChanged(NewPhase);
}

bool UBridgeLayerComponent::GetIsArmAtBridge() const
{
	return M_Phase == EBridgeLayerPhase::BackingOff || M_Phase == EBridgeLayerPhase::RaisingArm
		|| M_Phase == EBridgeLayerPhase::LoweringArm || M_Phase == EBridgeLayerPhase::ClosingIn;
}

bool UBridgeLayerComponent::GetMustFinish() const
{
	switch (M_Phase)
	{
	case EBridgeLayerPhase::Launching:
	case EBridgeLayerPhase::BackingOff:
	case EBridgeLayerPhase::RaisingArm:
	case EBridgeLayerPhase::LoweringArm:
	case EBridgeLayerPhase::ClosingIn:
	case EBridgeLayerPhase::Recovering:
		return true;
	default:
		return false;
	}
}

void UBridgeLayerComponent::SetAnchored(const bool bAnchor)
{
	if (bAnchor == bM_IsAnchored || not GetIsValidTank())
	{
		return;
	}
	bM_IsAnchored = bAnchor;
	M_Tank->BridgeLayer_SetAnchored(bAnchor);
}

void UBridgeLayerComponent::RefreshButtons()
{
	if (not GetIsValidTank())
	{
		return;
	}
	if (M_Phase == EBridgeLayerPhase::Carrying)
	{
		if (M_Tank->HasAbility(EAbilityID::IdPickUpBridge))
		{
			M_Tank->SwapAbility(EAbilityID::IdPickUpBridge, MakeAbilityEntry());
		}
		return;
	}
	if (M_Tank->HasAbility(EAbilityID::IdPickUpBridge))
	{
		return;
	}
	FUnitAbilityEntry PickUp;
	PickUp.AbilityId = EAbilityID::IdPickUpBridge;
	M_Tank->SwapAbility(EAbilityID::IdFieldConstruction, static_cast<int32>(GetConstructionType()), PickUp);
}

void UBridgeLayerComponent::RefreshGunLimits()
{
	if (not IsValid(M_CabGun))
	{
		// The gun is optional.
		return;
	}
	const bool bIsUnderBridge = BridgeLayerConstants::GetHasBridgeInHand(M_Phase);
	M_CabGun->SetHullWeaponLimits(bIsUnderBridge ? GunLimitsCarrying : GunLimitsEmpty);
}

void UBridgeLayerComponent::TellOwner(const EBridgeSiteIssue Reason) const
{
	if (GetIsValidTank())
	{
		RTSNoticeRouting::ShowBridgeRefusal(*M_Tank, Reason);
	}
}

void UBridgeLayerComponent::RefuseOrder(const EBridgeSiteIssue Reason)
{
	UE_LOG(LogRTSBridgeLayer, Log, TEXT("%s: order refused, %s"), *GetNameSafe(GetOwner()),
	       *UEnum::GetValueAsString(Reason));
	TellOwner(Reason);
	AbortOrder();
}

void UBridgeLayerComponent::FinishOrder()
{
	DestroyPreview();
	const EAbilityID Finished = M_OrderAbility;
	M_OrderAbility = EAbilityID::IdNoAbility;
	if (Finished != EAbilityID::IdNoAbility && GetIsValidTank())
	{
		// The vehicle classes declare it protected; the interface does not.
		ICommands* const Commands = M_Tank.Get();
		Commands->DoneExecutingCommand(Finished);
	}
	ReleaseOrders();
}

void UBridgeLayerComponent::DestroyPreview(AActor* OtherPreview)
{
	AActor* OwnPreview = M_PreviewActor.Get();
	M_PreviewActor.Reset();
	if (IsValid(OwnPreview))
	{
		OwnPreview->Destroy();
	}
	if (IsValid(OtherPreview))
	{
		OtherPreview->Destroy();
	}
}

void UBridgeLayerComponent::HoldOrdersUntilFinished()
{
	UCommandData* CommandData = GetIsValidTank() ? M_Tank->GetIsValidCommandData() : nullptr;
	if (bM_IsHoldingOrders || not IsValid(CommandData))
	{
		return;
	}
	// Set first: beginning the hold terminates the running order again.
	bM_IsHoldingOrders = true;
	CommandData->BeginCommandExecutionHold(this);
}

void UBridgeLayerComponent::ReleaseOrders()
{
	UCommandData* CommandData = bM_IsHoldingOrders && GetIsValidTank() ? M_Tank->GetIsValidCommandData() : nullptr;
	if (not IsValid(CommandData))
	{
		return;
	}
	// Set first: ending the hold starts the order that waited.
	bM_IsHoldingOrders = false;
	CommandData->EndCommandExecutionHold(this);
}

void UBridgeLayerComponent::AbortOrder()
{
	// Only while nothing hangs on the arm yet.
	if (M_Phase == EBridgeLayerPhase::DrivingToSite || M_Phase == EBridgeLayerPhase::TurningToSite)
	{
		SetPhase(EBridgeLayerPhase::Carrying);
	}
	if (M_Phase == EBridgeLayerPhase::DrivingToBridge || M_Phase == EBridgeLayerPhase::TurningToBridge)
	{
		SetPhase(EBridgeLayerPhase::Empty);
	}
	FinishOrder();
}

FText UBridgeLayerComponent::GetPlacementRefusal(const FVector& Location, const float Yaw) const
{
	return FBridgeSiteCheck::GetIssueText(GetSiteIssue(Location, Yaw));
}

EBridgeSiteIssue UBridgeLayerComponent::GetSiteIssue(const FVector& Centre, const float Yaw) const
{
	const UWorld* World = GetWorld();
	if (not World)
	{
		return EBridgeSiteIssue::NoGround;
	}
	const ABridgeLayZone* Zone = FBridgeSiteCheck::FindZone(*World, Centre);
	if (MissionOptions.bOnlyInBridgeZones && not IsValid(Zone))
	{
		return EBridgeSiteIssue::OutsideBridgeZone;
	}
	const bool bSnaps = IsValid(Zone) && Zone->GetSnapsBridge();
	const FVector UsedCentre = bSnaps ? Zone->GetActorLocation() : Centre;
	const float UsedYaw = bSnaps ? Zone->GetActorRotation().Yaw : Yaw;
	return FBridgeSiteCheck::Evaluate(*World, UsedCentre, UsedYaw, MissionOptions, {GetOwner()}).Issue;
}

void UBridgeLayerComponent::ExecuteFieldConstruction(const FVector& ConstructionLocation,
                                                     const FRotator& ConstructionRotation,
                                                     AStaticPreviewMesh* StaticPreviewActor)
{
	M_OrderAbility = EAbilityID::IdFieldConstruction;
	M_PreviewActor = StaticPreviewActor;
	M_OrderCentre = ConstructionLocation;
	M_OrderYaw = ConstructionRotation.Yaw;
	M_DriveAttempts = 0;
	if (not GetIsValidTank() || not GetHasAllParts() || M_Phase != EBridgeLayerPhase::Carrying)
	{
		FinishOrder();
		return;
	}
	SnapOrderToZone();
	const EBridgeSiteIssue Issue = GetSiteIssue(M_OrderCentre, M_OrderYaw);
	if (Issue != EBridgeSiteIssue::None)
	{
		RefuseOrder(Issue);
		return;
	}
	ChooseNearSide();
	SetPhase(EBridgeLayerPhase::DrivingToSite);
	DriveToStand();
}

void UBridgeLayerComponent::SnapOrderToZone()
{
	const UWorld* World = GetWorld();
	const ABridgeLayZone* Zone = World ? FBridgeSiteCheck::FindZone(*World, M_OrderCentre) : nullptr;
	if (not IsValid(Zone) || not Zone->GetSnapsBridge())
	{
		return;
	}
	M_OrderCentre = Zone->GetActorLocation();
	M_OrderYaw = Zone->GetActorRotation().Yaw;
}

void UBridgeLayerComponent::ChooseNearSide()
{
	// The bridge is the same both ways round, so the vehicle always works from its own side of the ditch.
	const FVector ToSite = M_OrderCentre - M_Tank->GetActorLocation();
	const FVector Forward = FRotator(0.f, M_OrderYaw, 0.f).Vector();
	if (FVector::DotProduct(ToSite, Forward) < 0.f)
	{
		M_OrderYaw = FRotator::NormalizeAxis(M_OrderYaw + 180.f);
	}
}

float UBridgeLayerComponent::GetStandClearance() const
{
	// Before a pick-up the arm comes down in front of the bridge and goes under it afterwards.
	return M_OrderAbility == EAbilityID::IdPickUpBridge ? AssaultBridgeShape::HeadClearance : 0.f;
}

FVector UBridgeLayerComponent::GetStandLocation(const float Clearance) const
{
	return M_OrderCentre - FRotator(0.f, M_OrderYaw, 0.f).Vector() * (AssaultBridgeShape::LayDistance + Clearance);
}

bool UBridgeLayerComponent::GetIsAt(const FVector& Stand, const float ToleranceAlong,
                                    const float ToleranceAcross) const
{
	const FVector Offset = FRotator(0.f, M_OrderYaw, 0.f).UnrotateVector(M_Tank->GetActorLocation() - Stand);
	return FMath::Abs(Offset.X) <= ToleranceAlong && FMath::Abs(Offset.Y) <= ToleranceAcross;
}

void UBridgeLayerComponent::DriveToStand()
{
	++M_DriveAttempts;
	M_Tank->BridgeLayer_Drive(GetStandLocation(GetStandClearance()), false, M_OrderAbility,
	                          BridgeLayerConstants::StandAcceptance);
}

void UBridgeLayerComponent::OnDriveFinished(const uint64 CommandExecutionSerial)
{
	if (M_OrderAbility == EAbilityID::IdNoAbility || not GetIsValidTank()
		|| not M_Tank->GetDoesCurrentCommandExecutionMatch(M_OrderAbility, CommandExecutionSerial))
	{
		return;
	}
	switch (M_Phase)
	{
	case EBridgeLayerPhase::DrivingToSite:
	case EBridgeLayerPhase::DrivingToBridge:
		OnStandReached();
		return;
	case EBridgeLayerPhase::BackingOff:
		FinishBackingOff();
		return;
	case EBridgeLayerPhase::ClosingIn:
		OnUnderBridge();
		return;
	default:
		return;
	}
}

void UBridgeLayerComponent::OnStandReached()
{
	using namespace BridgeLayerConstants;
	UE_LOG(LogRTSBridgeLayer, Verbose, TEXT("%s: drive %d ended at %s, stand %s"), *GetNameSafe(GetOwner()),
	       M_DriveAttempts, *M_Tank->GetActorLocation().ToCompactString(),
	       *GetStandLocation(GetStandClearance()).ToCompactString());
	if (GetIsAt(GetStandLocation(GetStandClearance()), ToleranceAlong, ToleranceAcross))
	{
		TurnToOrderYaw();
		return;
	}
	if (M_DriveAttempts < MaxDriveAttempts)
	{
		DriveToStand();
		return;
	}
	RefuseOrder(EBridgeSiteIssue::NoStand);
}

void UBridgeLayerComponent::TurnToOrderYaw()
{
	const bool bIsPickUp = M_OrderAbility == EAbilityID::IdPickUpBridge;
	SetPhase(bIsPickUp ? EBridgeLayerPhase::TurningToBridge : EBridgeLayerPhase::TurningToSite);
	M_Tank->BridgeLayer_Turn(FRotator(0.f, M_OrderYaw, 0.f));
}

void UBridgeLayerComponent::OnTurnFinished()
{
	const bool bIsLaying = M_Phase == EBridgeLayerPhase::TurningToSite;
	if ((not bIsLaying && M_Phase != EBridgeLayerPhase::TurningToBridge) || not GetIsValidTank())
	{
		return;
	}
	const float YawError = FMath::FindDeltaAngleDegrees(M_Tank->GetActorRotation().Yaw, M_OrderYaw);
	if (FMath::Abs(YawError) > BridgeLayerConstants::TurnToleranceDegrees)
	{
		// Another part of the vehicle, such as its gun, had asked for a turn of its own.
		M_Tank->BridgeLayer_Turn(FRotator(0.f, M_OrderYaw, 0.f));
		return;
	}
	if (bIsLaying)
	{
		StartLaunch();
		return;
	}
	StartLoweringArm();
}

void UBridgeLayerComponent::StartLoweringArm()
{
	if (not GetMayTakeBridge(M_LaidBridge.Get()))
	{
		RefuseOrder(EBridgeSiteIssue::NoBridge);
		return;
	}
	// Nobody may step on it any more; it opens again when the pick-up is broken off.
	M_LaidBridge->CloseForTraffic();
	SetAnchored(true);
	SetPhase(EBridgeLayerPhase::LoweringArm);
}

FTransform UBridgeLayerComponent::GetBridgeCentreAhead() const
{
	const FRotator Heading(0.f, M_Tank->GetActorRotation().Yaw, 0.f);
	return FTransform(Heading, M_Tank->GetActorLocation() + Heading.Vector() * AssaultBridgeShape::LayDistance);
}

FBridgeSite UBridgeLayerComponent::FindReachableSite(const UWorld& World) const
{
	// The vehicle stops up to ToleranceAlong short of its mark, which can put one end of the bridge over a wide gap.
	// The bridge settles as near to the arm as the ground allows, and at the latest on the spot that was ordered.
	const FTransform Ahead = GetBridgeCentreAhead();
	const float AheadYaw = Ahead.Rotator().Yaw;
	const float YawToOrder = FMath::FindDeltaAngleDegrees(AheadYaw, M_OrderYaw);
	FBridgeSite Site;
	for (int32 Step = 0; Step <= BridgeLayerConstants::SettleSteps; ++Step)
	{
		const float Alpha = static_cast<float>(Step) / BridgeLayerConstants::SettleSteps;
		Site = FBridgeSiteCheck::Evaluate(World, FMath::Lerp(Ahead.GetLocation(), M_OrderCentre, Alpha),
		                                  AheadYaw + YawToOrder * Alpha, MissionOptions, {GetOwner()});
		if (Site.Issue == EBridgeSiteIssue::None)
		{
			UE_LOG(LogRTSBridgeLayer, Verbose, TEXT("%s: bridge moved %.0f%% of the way to the ordered spot, gap %.0f cm"),
			       *GetNameSafe(GetOwner()), Alpha * 100.f, Site.GapWidth);
			break;
		}
	}
	return Site;
}

void UBridgeLayerComponent::StartLaunch()
{
	const UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	const FBridgeSite Site = FindReachableSite(*World);
	if (Site.Issue != EBridgeSiteIssue::None)
	{
		RefuseOrder(Site.Issue);
		return;
	}
	DestroyPreview();
	M_GroundPose = Site.BridgeTransform;
	SetAnchored(true);
	SetPhase(EBridgeLayerPhase::Launching);
}

void UBridgeLayerComponent::FinishLaunch()
{
	if (not SpawnLaidBridge())
	{
		SetAnchored(false);
		SetPhase(EBridgeLayerPhase::Carrying);
		FinishOrder();
		return;
	}
	SetAnchored(false);
	BackOff();
}

bool UBridgeLayerComponent::SpawnLaidBridge()
{
	UWorld* World = GetWorld();
	UClass* BridgeClass = FieldConstructionAbilitySettings.FieldConstructionClass;
	if (not World || not BridgeClass || not BridgeClass->IsChildOf(ALaidAssaultBridge::StaticClass()))
	{
		RTSFunctionLibrary::ReportError(
			"FieldConstructionClass of the bridge layer is no ALaidAssaultBridge: " + GetNameSafe(GetOwner()));
		return false;
	}
	ALaidAssaultBridge* Bridge = World->SpawnActorDeferred<ALaidAssaultBridge>(
		BridgeClass, M_GroundPose, GetOwner(), nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Bridge))
	{
		return false;
	}
	Bridge->InitialiseBridge(MissionOptions, M_BridgeHealth);
	Bridge->FinishSpawning(M_GroundPose);
	if (URTSComponent* BridgeOwner = Bridge->FindComponentByClass<URTSComponent>())
	{
		BridgeOwner->SetOwningPlayerRuntime(static_cast<uint8>(FRTSPlayers::GetOwningPlayerOfActor(M_Tank)));
	}
	M_LaidBridge = Bridge;
	bM_IsNewlyLaid = true;
	return true;
}

void UBridgeLayerComponent::BackOff()
{
	SetPhase(EBridgeLayerPhase::BackingOff);
	if (M_OrderAbility == EAbilityID::IdNoAbility)
	{
		// The order was taken away (stop order from script): nothing may drive any more, so just let go.
		FinishBackingOff();
		return;
	}
	const FVector Behind = M_Tank->GetActorLocation()
		- M_Tank->GetActorForwardVector() * BridgeLayerConstants::BackOffDistance;
	M_Tank->BridgeLayer_Drive(Behind, true, M_OrderAbility, BridgeLayerConstants::CloseInAcceptance);
}

void UBridgeLayerComponent::FinishBackingOff()
{
	SetAnchored(true);
	SetPhase(EBridgeLayerPhase::RaisingArm);
}

bool UBridgeLayerComponent::GetMayTakeBridge(ALaidAssaultBridge* Bridge) const
{
	if (not IsValid(Bridge) || not Bridge->IsUnitAlive() || not Bridge->GetOptions().bCanBePickedUp)
	{
		return false;
	}
	// A bridge placed in the map without an owner is anyone's; nobody takes another player's.
	const int32 BridgeOwner = FRTSPlayers::GetOwningPlayerOfActor(Bridge);
	return Bridge == M_LaidBridge.Get() || not FRTSPlayers::IsValidPlayer(BridgeOwner)
		|| BridgeOwner == FRTSPlayers::GetOwningPlayerOfActor(M_Tank);
}

ALaidAssaultBridge* UBridgeLayerComponent::FindBridgeToPickUp() const
{
	UWorld* World = GetWorld();
	if (GetMayTakeBridge(M_LaidBridge.Get()) || not World)
	{
		return M_LaidBridge.Get();
	}
	ALaidAssaultBridge* Nearest = nullptr;
	double NearestSquared = FMath::Square(PickUpSearchRadius);
	for (TActorIterator<ALaidAssaultBridge> It(World); It; ++It)
	{
		const double Squared = FVector::DistSquared2D(It->GetActorLocation(), M_Tank->GetActorLocation());
		if (Squared < NearestSquared && GetMayTakeBridge(*It))
		{
			Nearest = *It;
			NearestSquared = Squared;
		}
	}
	return Nearest;
}

void UBridgeLayerComponent::ExecutePickUp()
{
	M_OrderAbility = EAbilityID::IdPickUpBridge;
	M_DriveAttempts = 0;
	if (not GetIsValidTank() || not GetHasAllParts() || M_Phase != EBridgeLayerPhase::Empty)
	{
		FinishOrder();
		return;
	}
	ALaidAssaultBridge* Bridge = FindBridgeToPickUp();
	if (not GetMayTakeBridge(Bridge))
	{
		RefuseOrder(EBridgeSiteIssue::NoBridge);
		return;
	}
	M_LaidBridge = Bridge;
	M_OrderCentre = Bridge->GetActorLocation();
	M_OrderYaw = Bridge->GetActorRotation().Yaw;
	ChooseNearSide();
	SetPhase(EBridgeLayerPhase::DrivingToBridge);
	DriveToStand();
}

void UBridgeLayerComponent::StartClosingIn()
{
	SetAnchored(false);
	if (M_OrderAbility == EAbilityID::IdNoAbility || not M_LaidBridge.IsValid())
	{
		FinishBackingOff();
		return;
	}
	M_DriveAttempts = 0;
	SetPhase(EBridgeLayerPhase::ClosingIn);
	DriveUnderBridge();
}

void UBridgeLayerComponent::DriveUnderBridge()
{
	++M_DriveAttempts;
	M_Tank->BridgeLayer_Drive(GetStandLocation(0.f), false, M_OrderAbility, BridgeLayerConstants::CloseInAcceptance);
}

void UBridgeLayerComponent::OnUnderBridge()
{
	using namespace BridgeLayerConstants;
	UE_LOG(LogRTSBridgeLayer, Verbose, TEXT("%s: closing in %d ended at %s, stand %s"), *GetNameSafe(GetOwner()),
	       M_DriveAttempts, *M_Tank->GetActorLocation().ToCompactString(),
	       *GetStandLocation(0.f).ToCompactString());
	if (GetIsAt(GetStandLocation(0.f), CloseInToleranceAlong, CloseInToleranceAcross))
	{
		StartRecovery();
		return;
	}
	if (M_DriveAttempts < MaxDriveAttempts)
	{
		DriveUnderBridge();
		return;
	}
	TellOwner(EBridgeSiteIssue::NoStand);
	BackOff();
}

void UBridgeLayerComponent::StartRecovery()
{
	ALaidAssaultBridge* Bridge = M_LaidBridge.Get();
	if (not IsValid(Bridge) || not Bridge->GetCanBePickedUp())
	{
		TellOwner(IsValid(Bridge) ? EBridgeSiteIssue::InUse : EBridgeSiteIssue::NoBridge);
		BackOff();
		return;
	}
	M_GroundPose = Bridge->GetActorTransform();
	if (FMath::Abs(FRotator::NormalizeAxis(M_GroundPose.Rotator().Yaw - M_OrderYaw)) > 90.f)
	{
		// Picked up from the far end: the same bridge seen from the other side.
		M_GroundPose.SetRotation(M_GroundPose.GetRotation() * FQuat(FVector::UpVector, UE_PI));
	}
	M_BridgeHealth = Bridge->GetCurrentHealth();
	OnBridgePickedUp.Broadcast(GetOwner(), Bridge);
	SetAnchored(true);
	SetPhase(EBridgeLayerPhase::Recovering);
	M_LaidBridge.Reset();
	Bridge->RemoveForPickUp();
}

void UBridgeLayerComponent::FinishRecovery()
{
	SetAnchored(false);
	SetPhase(EBridgeLayerPhase::Carrying);
	RefreshButtons();
	FinishOrder();
}

void UBridgeLayerComponent::TerminateFieldConstructionCommand(AActor* StaticPreviewActor)
{
	DestroyPreview(StaticPreviewActor);
	TerminateOrder();
}

void UBridgeLayerComponent::TerminatePickUp()
{
	TerminateOrder();
}

void UBridgeLayerComponent::TerminateOrder()
{
	// From here on a running movement of the bridge only finishes; it reports to no order any more.
	const bool bWasRunning = M_OrderAbility != EAbilityID::IdNoAbility;
	M_OrderAbility = EAbilityID::IdNoAbility;
	if (not bWasRunning || bM_IsOwnerDead || not GetIsValidTank())
	{
		return;
	}
	switch (M_Phase)
	{
	case EBridgeLayerPhase::DrivingToSite:
	case EBridgeLayerPhase::TurningToSite:
		SetPhase(EBridgeLayerPhase::Carrying);
		M_Tank->BridgeLayer_StopDriving();
		return;
	case EBridgeLayerPhase::DrivingToBridge:
	case EBridgeLayerPhase::TurningToBridge:
		SetPhase(EBridgeLayerPhase::Empty);
		M_Tank->BridgeLayer_StopDriving();
		return;
	case EBridgeLayerPhase::BackingOff:
	case EBridgeLayerPhase::ClosingIn:
		M_Tank->BridgeLayer_StopDriving();
		FinishBackingOff();
		break;
	default:
		break;
	}
	if (GetMustFinish())
	{
		HoldOrdersUntilFinished();
	}
}

void UBridgeLayerComponent::OnOwnerDied()
{
	if (bM_IsOwnerDead)
	{
		return;
	}
	const bool bHadBridge = BridgeLayerConstants::GetHasBridgeInHand(M_Phase);
	bM_IsOwnerDead = true;
	bM_IsAnchored = false;
	M_OrderAbility = EAbilityID::IdNoAbility;
	SetComponentTickEnabled(false);
	DestroyPreview();
	// The hold stays: a dying vehicle must not start the order that waited for the bridge.
	if (M_LaidBridge.IsValid() && GetIsArmAtBridge())
	{
		// A bridge that was still closed because the arm lay under it stays usable without its vehicle.
		M_LaidBridge->OpenForTraffic();
	}
	if (GetIsHost() && bHadBridge)
	{
		SpawnBrokenBridge();
	}
}

void UBridgeLayerComponent::SpawnBrokenBridge() const
{
	UWorld* World = GetWorld();
	if (not BrokenBridgeClass || not World || not IsValid(M_Parts.Bridge))
	{
		return;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform Place = M_Phase == EBridgeLayerPhase::Launching
		                         ? M_GroundPose
		                         : M_Parts.Bridge->GetComponentTransform();
	FRTSNetRuntimeActorNotes::NoteRemnantSpawned(
		World->SpawnActor<AActor>(BrokenBridgeClass, Place, SpawnParams));
}

float UBridgeLayerComponent::GetPhaseSeconds() const
{
	return static_cast<float>(GetNowSeconds() - M_PhaseStartSeconds);
}

float UBridgeLayerComponent::GetTimedPhaseLength() const
{
	const bool bIsArmOnly = M_Phase == EBridgeLayerPhase::RaisingArm || M_Phase == EBridgeLayerPhase::LoweringArm;
	return bIsArmOnly ? AssaultBridgeShape::ArmMoveSeconds : AssaultBridgeShape::LaunchSeconds;
}

void UBridgeLayerComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                          FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float Length = GetTimedPhaseLength();
	const float Seconds = FMath::Min(GetPhaseSeconds(), Length);
	ShowPhase(Seconds);
	if (Seconds < Length)
	{
		return;
	}
	SetComponentTickEnabled(false);
	if (GetIsHost())
	{
		// A client's copy waits for the host's next phase.
		OnTimedPhaseEnded();
	}
}

void UBridgeLayerComponent::OnTimedPhaseEnded()
{
	switch (M_Phase)
	{
	case EBridgeLayerPhase::Launching:
		FinishLaunch();
		return;
	case EBridgeLayerPhase::LoweringArm:
		StartClosingIn();
		return;
	case EBridgeLayerPhase::Recovering:
		FinishRecovery();
		return;
	case EBridgeLayerPhase::RaisingArm:
		FinishRaisingArm();
		return;
	default:
		return;
	}
}

void UBridgeLayerComponent::FinishRaisingArm()
{
	SetAnchored(false);
	SetPhase(EBridgeLayerPhase::Empty);
	RefreshButtons();
	if (M_LaidBridge.IsValid())
	{
		M_LaidBridge->OpenForTraffic();
	}
	if (bM_IsNewlyLaid)
	{
		bM_IsNewlyLaid = false;
		OnBridgeLaid.Broadcast(GetOwner(), M_LaidBridge.Get());
	}
	FinishOrder();
}

void UBridgeLayerComponent::ShowPhase(const float Seconds)
{
	using namespace AssaultBridgeShape;
	if (not GetHasAllParts() || not GetIsValidTank())
	{
		return;
	}
	const float ArmAlpha = FBridgeLaunchChoreography::SmoothRange(Seconds, 0.f, ArmMoveSeconds);
	const FTransform GroundInVehicle = M_GroundPose.GetRelativeTransform(M_Tank->GetActorTransform());
	switch (M_Phase)
	{
	case EBridgeLayerPhase::Launching:
	case EBridgeLayerPhase::Recovering:
		{
			const bool bIsLaunch = M_Phase == EBridgeLayerPhase::Launching;
			const float LaunchTime = bIsLaunch ? Seconds : LaunchSeconds - Seconds;
			FBridgeLaunchPose Pose = FBridgeLaunchChoreography::Evaluate(LaunchTime);
			FBridgeLaunchChoreography::BlendToGround(Pose, LaunchTime, GroundInVehicle);
			ApplyPose(Pose, true);
			return;
		}
	case EBridgeLayerPhase::BackingOff:
	case EBridgeLayerPhase::ClosingIn:
		ApplyPose(FBridgeLaunchChoreography::EvaluateArmOnly(ArmDownDegrees), false);
		return;
	case EBridgeLayerPhase::RaisingArm:
		ApplyPose(FBridgeLaunchChoreography::EvaluateArmOnly(
			FMath::Lerp(ArmDownDegrees, ArmTravelDegrees, ArmAlpha)), false);
		return;
	case EBridgeLayerPhase::LoweringArm:
		ApplyPose(FBridgeLaunchChoreography::EvaluateArmOnly(
			FMath::Lerp(ArmTravelDegrees, ArmDownDegrees, ArmAlpha)), false);
		return;
	case EBridgeLayerPhase::Empty:
	case EBridgeLayerPhase::DrivingToBridge:
	case EBridgeLayerPhase::TurningToBridge:
		ApplyPose(FBridgeLaunchChoreography::EvaluateArmOnly(ArmTravelDegrees), false);
		return;
	default:
		ApplyPose(FBridgeLaunchChoreography::Evaluate(0.f), true);
	}
}

void UBridgeLayerComponent::ApplyPose(const FBridgeLaunchPose& Pose, const bool bShowBridge)
{
	using namespace AssaultBridgeShape;
	const FVector Head = FBridgeLaunchChoreography::GetHeadLocation(Pose.ArmPitch);
	const FVector RamEye = FBridgeLaunchChoreography::GetRamEyeLocation(Pose.ArmPitch);
	const FVector RamBase(RamBaseX, 0.f, RamBaseZ);
	const FRotator RamRotation((RamEye - RamBase).Rotation().Pitch, 0.f, 0.f);

	M_Parts.Arm->SetRelativeLocationAndRotation(FVector(HingeX, 0.f, HingeZ), FRotator(Pose.ArmPitch, 0.f, 0.f));
	M_Parts.Head->SetRelativeLocationAndRotation(Head, bShowBridge ? Pose.BridgeRotation : FRotator::ZeroRotator);
	M_Parts.RamCylinder->SetRelativeLocationAndRotation(RamBase, RamRotation);
	M_Parts.RamRod->SetRelativeLocationAndRotation(RamEye, RamRotation);

	// The bars hang on the bridge component, so they follow it and hide with it.
	M_Parts.Bridge->SetVisibility(bShowBridge, true);
	M_Parts.Bridge->SetRelativeLocationAndRotation(Pose.BridgeLocation, Pose.BridgeRotation);
	M_Parts.BarFront->SetRelativeRotation(FRotator(0.f, Pose.BarYaw, 0.f));
	M_Parts.BarRear->SetRelativeRotation(FRotator(0.f, Pose.BarYaw, 0.f));
}

int32 UBridgeLayerComponent::NetCopy_Read(const TArrayView<uint8> Out) const
{
	using namespace BridgeLayerWire;
	if (Out.Num() < PoseBytes || not IsValid(M_Tank))
	{
		return 0;
	}
	Out[0] = static_cast<uint8>(M_Phase);
	if (not BridgeLayerConstants::GetIsTimed(M_Phase))
	{
		return PhaseBytes;
	}
	Out[1] = static_cast<uint8>(FMath::Clamp(FMath::FloorToInt(GetPhaseSeconds() * TenthsPerUnit), 0,
	                                         static_cast<int32>(MAX_uint8)));
	const bool bMovesBridge = M_Phase == EBridgeLayerPhase::Launching || M_Phase == EBridgeLayerPhase::Recovering;
	if (not bMovesBridge)
	{
		return TimedBytes;
	}
	// Where the bridge touches ground, in whole centimetres and tenths of a degree from the vehicle.
	const FTransform Ground = M_GroundPose.GetRelativeTransform(M_Tank->GetActorTransform());
	const FRotator Rotation = Ground.Rotator();
	const double Values[] = {
		Ground.GetLocation().X, Ground.GetLocation().Y, Ground.GetLocation().Z,
		Rotation.Pitch * TenthsPerUnit, Rotation.Yaw * TenthsPerUnit, Rotation.Roll * TenthsPerUnit
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Values); ++Index)
	{
		const int16 Value = static_cast<int16>(FMath::Clamp(FMath::RoundToInt32(Values[Index]),
		                                                    static_cast<int32>(MIN_int16),
		                                                    static_cast<int32>(MAX_int16)));
		FMemory::Memcpy(Out.GetData() + TimedBytes + Index * sizeof(int16), &Value, sizeof(int16));
	}
	return PoseBytes;
}

void UBridgeLayerComponent::NetCopy_Apply(const TConstArrayView<uint8> Bytes, const float LateSeconds)
{
	using namespace BridgeLayerWire;
	if (Bytes.IsEmpty() || Bytes[0] > static_cast<uint8>(EBridgeLayerPhase::Recovering) || not GetIsValidTank())
	{
		return;
	}
	if (Bytes.Num() >= PoseBytes)
	{
		NetCopy_ApplyGroundPose(Bytes);
	}
	const EBridgeLayerPhase NewPhase = static_cast<EBridgeLayerPhase>(Bytes[0]);
	const bool bIsNewPhase = NewPhase != M_Phase;
	if (bIsNewPhase)
	{
		SetPhase(NewPhase);
	}
	if (Bytes.Num() < TimedBytes)
	{
		return;
	}
	const double Start = GetNowSeconds() - Bytes[1] / TenthsPerUnit - LateSeconds;
	if (bIsNewPhase || FMath::Abs(Start - M_PhaseStartSeconds) > RetimeSeconds)
	{
		M_PhaseStartSeconds = Start;
	}
}

void UBridgeLayerComponent::NetCopy_ApplyGroundPose(const TConstArrayView<uint8> Bytes)
{
	using namespace BridgeLayerWire;
	int16 Values[(PoseBytes - TimedBytes) / sizeof(int16)];
	FMemory::Memcpy(Values, Bytes.GetData() + TimedBytes, sizeof(Values));
	const FTransform Ground(
		FRotator(Values[3] / TenthsPerUnit, Values[4] / TenthsPerUnit, Values[5] / TenthsPerUnit),
		FVector(Values[0], Values[1], Values[2]));
	M_GroundPose = Ground * M_Tank->GetActorTransform();
}
