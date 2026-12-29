// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailRepairBayComponent.h"

// The weapon headers are not self-contained: these engine types must come first.
#include "GameFramework/DamageType.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailGround.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowedActor/TowedActor.h"
#include "RTS_Survival/RTSComponents/TowMechanic/VehicleTow/VehicleTow.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailRepairLayout.h"
#include "ShieldRailRepairSettings.h"
#include "ShieldRailRepairWreck.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailRepair, Log, All);

namespace ShieldRailRepairPrivate
{
	constexpr double LookSeconds = 0.25;
	constexpr double SearchSeconds = 1.0;
	constexpr double HealSeconds = 0.5;
	constexpr double BlinkSeconds = 0.4;

	// A vehicle whose order ended this near to its goal is there; the bay lines it up from here.
	constexpr double ArriveDistance = 450.0;
	constexpr double StillSpeed = 40.0;
	constexpr double LongestTripSeconds = 600.0;
	constexpr double LongestStandstillSeconds = 45.0;
	constexpr double SmallestProgress = 100.0;
	constexpr double SmallestTurn = 5.0;
	// A vehicle that makes way for another one is back within this.
	constexpr double LongestDetourSeconds = 12.0;
	constexpr double LongestDetour = 700.0;
	constexpr double DetourTolerance = 200.0;
	// Then the bay goes on, whoever stands in the way: it may not wait for ever.
	constexpr double LongestBlockSeconds = 8.0;

	constexpr double AlignSpeed = 260.0;
	constexpr double AlignDegreesPerSecond = 60.0;
	constexpr double ShortestAlignSeconds = 0.5;

	// Beside the way in, where vehicles wait, and on the other side where repaired ones go.
	constexpr double WaitBeside = 900.0;
	constexpr double WaitSpacing = 650.0;
	constexpr double HomeAhead = 700.0;
	constexpr double HomeBeside = -1100.0;
	constexpr double LaneHalfWidth = 330.0;
	// The middle of the area in which damaged vehicles are seen, beyond the track.
	constexpr double SearchAhead = 500.0;

	double GetSpeed(const AActor& Vehicle)
	{
		return Vehicle.GetVelocity().Size2D();
	}

	bool GetIsInTow(const AActor& Vehicle)
	{
		const UVehicleTowComponent* Tow = Vehicle.FindComponentByClass<UVehicleTowComponent>();
		const UTowedActorComponent* Towed = Vehicle.FindComponentByClass<UTowedActorComponent>();
		return (IsValid(Tow) && not Tow->IsTowFree()) || (IsValid(Towed) && not Towed->IsTowFree());
	}

	UHealthComponent* GetHealth(const AActor& Unit)
	{
		return Unit.FindComponentByClass<UHealthComponent>();
	}

	int32 GetPlayer(const AActor* Unit)
	{
		const URTSComponent* Component = IsValid(Unit) ? Unit->FindComponentByClass<URTSComponent>() : nullptr;
		return IsValid(Component) ? Component->GetOwningPlayer() : INDEX_NONE;
	}
}

UShieldRailRepairBayComponent::UShieldRailRepairBayComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UShieldRailRepairBayComponent::BeginPlay()
{
	Super::BeginPlay();
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	// Soldiers who take cover between the rings would stand in the way of the tanks.
	GetOwner()->Tags.AddUnique(RTSCoverFinderConstants::NoCoverActorTag);
	if (ABuildingExpansion* Building = GetBuilding())
	{
		Building->OnUnitDies.AddUObject(this, &UShieldRailRepairBayComponent::OnBuildingDies);
	}
}

void UShieldRailRepairBayComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Sold, taken down with the HQ, or destroyed. When the whole world goes, so do the vehicles.
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		FreeAtOnce();
	}
	if (ABuildingExpansion* Building = GetBuilding())
	{
		Building->OnUnitDies.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

ABuildingExpansion* UShieldRailRepairBayComponent::GetBuilding() const
{
	return Cast<ABuildingExpansion>(GetOwner());
}

bool UShieldRailRepairBayComponent::GetIsReady() const
{
	ABuildingExpansion* Building = GetBuilding();
	return RTSFunctionLibrary::RTSIsValid(Building) && Building->GetIsStanding() && M_Rig.GetIsMade();
}

double UShieldRailRepairBayComponent::GetNow() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.0;
}

FVector UShieldRailRepairBayComponent::ToWorld(const FVector& InBay) const
{
	return GetOwner()->GetActorTransform().TransformPositionNoScale(InBay);
}

FVector UShieldRailRepairBayComponent::ToBay(const FVector& World) const
{
	return GetOwner()->GetActorTransform().InverseTransformPositionNoScale(World);
}

// ---------------------------------------------------------------------------------------------------------------
// Who may come

bool UShieldRailRepairBayComponent::GetIsOwnVehicle(const AActor& Unit) const
{
	return Unit.IsA<ATrackedTankMaster>() && RTSFunctionLibrary::RTSIsValid(const_cast<AActor*>(&Unit))
		&& ShieldRailRepairPrivate::GetPlayer(&Unit) == ShieldRailRepairPrivate::GetPlayer(GetOwner());
}

bool UShieldRailRepairBayComponent::GetCanServe(const AActor& Unit) const
{
	const ATrackedTankMaster* Vehicle = Cast<ATrackedTankMaster>(&Unit);
	const UHealthComponent* Health = ShieldRailRepairPrivate::GetHealth(Unit);
	return GetIsOwnVehicle(Unit) && GetIsReady() && IsValid(Health) && Health->GetHasDamageToRepair()
		&& Vehicle->GetCanBePushedAside() && not ShieldRailRepairPrivate::GetIsInTow(*Vehicle);
}

FText UShieldRailRepairBayComponent::GetRefusal(const AActor& Unit) const
{
	const ATrackedTankMaster* Vehicle = Cast<ATrackedTankMaster>(&Unit);
	const UHealthComponent* Health = ShieldRailRepairPrivate::GetHealth(Unit);
	if (not GetIsOwnVehicle(Unit) || GetCanServe(Unit) || not IsValid(Health))
	{
		return FText::GetEmpty();
	}
	if (not GetIsReady())
	{
		return NSLOCTEXT("ShieldRail", "RepairBayNotReady", "The repair bay is not finished");
	}
	if (not Health->GetHasDamageToRepair())
	{
		return NSLOCTEXT("ShieldRail", "RepairBayNoDamage", "Not damaged");
	}
	if (ShieldRailRepairPrivate::GetIsInTow(*Vehicle))
	{
		return NSLOCTEXT("ShieldRail", "RepairBayInTow", "Unhitch it first");
	}
	return NSLOCTEXT("ShieldRail", "RepairBayDugIn", "It is dug in");
}

bool UShieldRailRepairBayComponent::GetIsWorking() const
{
	return M_Hold.GetIsHolding() || M_Guests.ContainsByPredicate([](const FShieldRailRepairGuest& Guest)
	{
		return Guest.Role == EShieldRailRepairGuest::Outside && Guest.bIsThere;
	});
}

bool UShieldRailRepairBayComponent::OrderInto(AActor& Unit)
{
	ATrackedTankMaster* Vehicle = Cast<ATrackedTankMaster>(&Unit);
	if (not IsValid(Vehicle) || not GetCanServe(Unit))
	{
		return false;
	}
	if (M_Hold.GetVehicle() == Vehicle && not M_Cycle.GetIsLeaving())
	{
		return true;
	}
	// Sent again, maybe after another order: it needs a new one.
	M_Guests.RemoveAll([Vehicle](const FShieldRailRepairGuest& Other) { return Other.Vehicle.Get() == Vehicle; });
	FShieldRailRepairGuest Guest;
	Guest.Vehicle = Vehicle;
	Guest.Hull = FShieldRailRepairHull::Measure(*Vehicle);
	if (not Guest.Hull.GetIsValid())
	{
		return false;
	}
	Guest.Role = Guest.Hull.GetFitsRings() ? EShieldRailRepairGuest::Waiting : EShieldRailRepairGuest::Outside;
	M_LeftAlone.Remove(Vehicle);
	M_Guests.Add(Guest);
	UE_LOG(LogShieldRailRepair, Log, TEXT("SHIELD_RAIL_REPAIR guest=%s fits=%d size=%s"), *Vehicle->GetName(),
	       Guest.Hull.GetFitsRings() ? 1 : 0, *Guest.Hull.Box.GetSize().ToCompactString());
	CallNextGuest();
	FShieldRailRepairGuest& Added = M_Guests.Last();
	if (not Added.bWasSent)
	{
		const double Beside = ShieldRailRepairPrivate::WaitBeside
			+ (M_Guests.Num() - 1) * ShieldRailRepairPrivate::WaitSpacing;
		SendGuest(Added, FVector(Added.Hull.GetOutsideX(), Beside, 0.0));
	}
	return true;
}

void UShieldRailRepairBayComponent::Release(AActor& Unit)
{
	ATrackedTankMaster* Vehicle = Cast<ATrackedTankMaster>(&Unit);
	if (not IsValid(Vehicle))
	{
		return;
	}
	LeaveAlone(*Vehicle);
	if (M_Hold.GetVehicle() == Vehicle)
	{
		M_Cycle.Finish();
		return;
	}
	M_Guests.RemoveAll([Vehicle](const FShieldRailRepairGuest& Guest) { return Guest.Vehicle.Get() == Vehicle; });
}

void UShieldRailRepairBayComponent::LeaveAlone(ATrackedTankMaster& Vehicle)
{
	M_LeftAlone.Add(&Vehicle, GetNow() + GetDefault<UShieldRailRepairSettings>()->LeaveAloneSeconds);
}

// ---------------------------------------------------------------------------------------------------------------
// Vehicles on their way

void UShieldRailRepairBayComponent::SendGuest(FShieldRailRepairGuest& Guest, const FVector& PlaceInBay)
{
	ATrackedTankMaster* Vehicle = Guest.Vehicle.Get();
	if (not IsValid(Vehicle))
	{
		return;
	}
	bool bIsOnNavigation = false;
	const FVector Place = ToWorld(PlaceInBay);
	const FVector Projected = RTSFunctionLibrary::GetLocationProjected(this, Place, true, bIsOnNavigation);
	Guest.Goal = bIsOnNavigation ? Projected : Place;
	Guest.PlaceInBay = PlaceInBay;
	Guest.DetourSince = -1.0;
	Guest.bWasSent = true;
	Guest.bIsThere = false;
	Guest.SentAt = GetNow();
	Guest.ProgressAt = GetNow();
	Guest.ProgressPose = Vehicle->GetActorTransform();
	Vehicle->MoveToLocation(Guest.Goal, true, FRotator(0.0, GetOwner()->GetActorRotation().Yaw, 0.0), true);
	const UCommandData* Commands = Vehicle->GetIsValidCommandData();
	if (IsValid(Commands))
	{
		// An order that something holds back gets its number when it starts.
		Guest.MoveSerial = Commands->GetCurrentCommandExecutionSerial()
			+ (Commands->GetIsActiveCommandWaitingForHoldRelease() ? 1 : 0);
	}
}

void UShieldRailRepairBayComponent::LookAfterGuests()
{
	for (int32 Index = M_Guests.Num() - 1; Index >= 0; --Index)
	{
		if (not LookAfterGuest(M_Guests[Index]))
		{
			M_Guests.RemoveAt(Index);
		}
	}
	CallNextGuest();
	FShieldRailRepairGuest* Coming = M_Guests.FindByPredicate([](const FShieldRailRepairGuest& Guest)
	{
		return Guest.Role == EShieldRailRepairGuest::Coming && Guest.bIsThere;
	});
	if (Coming != nullptr && TryTakeIn(*Coming))
	{
		const ATrackedTankMaster* Inside = M_Hold.GetVehicle();
		M_Guests.RemoveAll([Inside](const FShieldRailRepairGuest& Guest) { return Guest.Vehicle.Get() == Inside; });
	}
}

bool UShieldRailRepairBayComponent::LookAfterGuest(FShieldRailRepairGuest& Guest)
{
	using namespace ShieldRailRepairPrivate;
	ATrackedTankMaster* Vehicle = Guest.Vehicle.Get();
	if (not IsValid(Vehicle) || not GetIsOwnVehicle(*Vehicle))
	{
		return false;
	}
	// Repaired by somebody else, dug in or hitched meanwhile.
	if (not GetCanServe(*Vehicle))
	{
		return false;
	}
	if (not GetFollowsOrder(Guest))
	{
		LeaveAlone(*Vehicle);
		const UCommandData* Commands = Vehicle->GetIsValidCommandData();
		UE_LOG(LogShieldRailRepair, Log, TEXT("SHIELD_RAIL_REPAIR guest=%s goes its own way role=%d order=%d serial=%llu own=%llu "
			"at=%s goal=%s seconds=%.1f"), *Vehicle->GetName(), static_cast<int32>(Guest.Role),
		       IsValid(Commands) ? static_cast<int32>(Commands->GetCurrentActiveCommand()) : INDEX_NONE,
		       IsValid(Commands) ? Commands->GetCurrentCommandExecutionSerial() : 0, Guest.MoveSerial,
		       *ToBay(Vehicle->GetActorLocation()).ToCompactString(), *ToBay(Guest.Goal).ToCompactString(),
		       GetNow() - Guest.SentAt);
		return false;
	}
	return true;
}

bool UShieldRailRepairBayComponent::GetFollowsOrder(FShieldRailRepairGuest& Guest)
{
	using namespace ShieldRailRepairPrivate;
	ATrackedTankMaster& Vehicle = *Guest.Vehicle;
	const UCommandData* Commands = Vehicle.GetIsValidCommandData();
	const EAbilityID Order = IsValid(Commands) ? Commands->GetCurrentActiveCommand() : EAbilityID::IdIdle;
	if (Order == EAbilityID::IdIdle)
	{
		return GetStandsReady(Guest);
	}
	// The end of its own move is a turn: the nose outwards.
	const bool bIsOwnTurn = Order == EAbilityID::IdRotateTowards;
	// Each order that starts gets a new number, so any move after its own is somebody else's.
	const bool bIsOwnMove = Order == EAbilityID::IdMove && Commands->GetCurrentCommandExecutionSerial() <= Guest.MoveSerial;
	if (bIsOwnMove || bIsOwnTurn)
	{
		return GetIsGettingOn(Guest);
	}
	return Order == EAbilityID::IdMove && GetIsShortDetour(Guest);
}

bool UShieldRailRepairBayComponent::GetIsGettingOn(FShieldRailRepairGuest& Guest) const
{
	using namespace ShieldRailRepairPrivate;
	const FTransform Pose = Guest.Vehicle->GetActorTransform();
	const double Turned = FMath::Abs(FRotator::NormalizeAxis(Pose.Rotator().Yaw - Guest.ProgressPose.Rotator().Yaw));
	if (Turned > SmallestTurn || FVector::Dist2D(Pose.GetLocation(), Guest.ProgressPose.GetLocation()) > SmallestProgress)
	{
		Guest.ProgressAt = GetNow();
		Guest.ProgressPose = Pose;
	}
	return GetNow() - Guest.ProgressAt < LongestStandstillSeconds && GetNow() - Guest.SentAt < LongestTripSeconds;
}

bool UShieldRailRepairBayComponent::GetIsShortDetour(FShieldRailRepairGuest& Guest) const
{
	using namespace ShieldRailRepairPrivate;
	// Vehicles that stand still are sent aside, and back again, when another one has to pass. The player's orders lead away.
	if (Guest.DetourSince < 0.0)
	{
		Guest.DetourSince = GetNow();
		Guest.DetourFrom = Guest.Vehicle->GetActorLocation();
	}
	Guest.bIsThere = false;
	return GetNow() - Guest.DetourSince < LongestDetourSeconds
		&& FVector::Dist2D(Guest.Vehicle->GetActorLocation(), Guest.DetourFrom) < LongestDetour;
}

bool UShieldRailRepairBayComponent::GetStandsReady(FShieldRailRepairGuest& Guest)
{
	using namespace ShieldRailRepairPrivate;
	// One that waits its turn may stand anywhere near; only the place before the bay has to be exact.
	const double Reach = Guest.Role == EShieldRailRepairGuest::Waiting
		? GetDefault<UShieldRailRepairSettings>()->ReachMetres * 100.0 : ArriveDistance;
	Guest.bIsThere = FVector::Dist2D(Guest.Vehicle->GetActorLocation(), Guest.Goal) < Reach;
	if (Guest.DetourSince < 0.0)
	{
		return Guest.bIsThere;
	}
	// One that made way drives back to where it stood. Any other end may be what the player wanted: let it go then.
	const double FromBefore = FVector::Dist2D(Guest.Vehicle->GetActorLocation(), Guest.DetourFrom);
	UE_LOG(LogShieldRailRepair, Log, TEXT("SHIELD_RAIL_REPAIR guest=%s was moved, ends %.0f cm from where it stood"),
	       *Guest.Vehicle->GetName(), FromBefore);
	Guest.DetourSince = -1.0;
	if (FromBefore > DetourTolerance)
	{
		return false;
	}
	if (not Guest.bIsThere)
	{
		SendGuest(Guest, Guest.PlaceInBay);
	}
	return true;
}

void UShieldRailRepairBayComponent::CallNextGuest()
{
	const bool bIsBusy = M_Hold.GetIsHolding() || M_Guests.ContainsByPredicate([](const FShieldRailRepairGuest& Guest)
	{
		return Guest.Role == EShieldRailRepairGuest::Coming;
	});
	FShieldRailRepairGuest* Next = bIsBusy ? nullptr : M_Guests.FindByPredicate([](const FShieldRailRepairGuest& Guest)
	{
		// Never while it may be following an order of the player.
		return Guest.Role == EShieldRailRepairGuest::Waiting && Guest.DetourSince < 0.0;
	});
	if (Next != nullptr)
	{
		Next->Role = EShieldRailRepairGuest::Coming;
		SendGuest(*Next, FVector(Next->Hull.GetOutsideX(), 0.0, 0.0));
	}
}

bool UShieldRailRepairBayComponent::GetMayComeByItself(ATrackedTankMaster& Vehicle) const
{
	using namespace ShieldRailRepairPrivate;
	const double* LeftAloneUntil = M_LeftAlone.Find(&Vehicle);
	const URTSComponent* Component = Vehicle.FindComponentByClass<URTSComponent>();
	const bool bIsFighting = IsValid(Component) && Component->GetIsUnitInCombat();
	return Vehicle.GetIsUnitIdle() && not bIsFighting && GetSpeed(Vehicle) < StillSpeed && GetCanServe(Vehicle)
		&& (LeftAloneUntil == nullptr || GetNow() > *LeftAloneUntil)
		&& GetHealth(Vehicle)->GetHealthPercentage() <= 1.f - GetDefault<UShieldRailRepairSettings>()->SmallestDamage;
}

void UShieldRailRepairBayComponent::SearchDamagedVehicles()
{
	// Only when it is free: vehicles that stand near anyway need no place to wait.
	if (M_Hold.GetIsHolding() || not M_Guests.IsEmpty())
	{
		return;
	}
	const double Reach = GetDefault<UShieldRailRepairSettings>()->ReachMetres * 100.0;
	const FVector Middle = ToWorld(FVector(ShieldRailRepairLayout::TrackEnd + ShieldRailRepairPrivate::SearchAhead, 0.0, 0.0));
	for (TActorIterator<ATrackedTankMaster> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), Middle) < Reach && GetMayComeByItself(**It))
		{
			OrderInto(**It);
			return;
		}
	}
	for (auto It = M_LeftAlone.CreateIterator(); It; ++It)
	{
		if (not It.Key().IsValid() || GetNow() > It.Value())
		{
			It.RemoveCurrent();
		}
	}
}

void UShieldRailRepairBayComponent::RepairOutside(const float Seconds)
{
	// The men have only two hands: the first of them only.
	const FShieldRailRepairGuest* Guest = M_Guests.FindByPredicate([](const FShieldRailRepairGuest& Other)
	{
		return Other.Role == EShieldRailRepairGuest::Outside && Other.bIsThere;
	});
	if (Guest != nullptr && Guest->Vehicle.IsValid())
	{
		ShieldRailRepairPrivate::GetHealth(*Guest->Vehicle)->Heal(
			GetDefault<UShieldRailRepairSettings>()->RepairPerSecondOutside * Seconds);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// The vehicle in the bay

bool UShieldRailRepairBayComponent::GetIsWayFree(const double ToX, const ATrackedTankMaster& For)
{
	using namespace ShieldRailRepairPrivate;
	bool bIsFree = true;
	for (TActorIterator<ATrackedTankMaster> It(GetWorld()); It; ++It)
	{
		ATrackedTankMaster* Other = *It;
		const FVector Place = ToBay(Other->GetActorLocation());
		const bool bIsOnWay = Place.X > 0.0 && Place.X < ToX && FMath::Abs(Place.Y) < LaneHalfWidth + WaitSpacing * 0.5;
		if (Other == &For || not bIsOnWay || not RTSFunctionLibrary::RTSIsValid(Other))
		{
			continue;
		}
		bIsFree = false;
		if (GetIsOwnVehicle(*Other) && Other->GetIsUnitIdle())
		{
			const double Side = Place.Y < 0.0 ? -1.0 : 1.0;
			const FVector Aside(ToX, Side * WaitBeside, 0.0);
			FShieldRailRepairGuest* Guest = M_Guests.FindByPredicate([Other](const FShieldRailRepairGuest& Entry)
			{
				return Entry.Vehicle.Get() == Other;
			});
			if (Guest != nullptr)
			{
				SendGuest(*Guest, Aside);
				continue;
			}
			Other->MoveToLocation(ToWorld(Aside), true, Other->GetActorRotation());
		}
	}
	if (bIsFree)
	{
		M_LaneBlockedSince = -1.0;
		return true;
	}
	if (M_LaneBlockedSince < 0.0)
	{
		M_LaneBlockedSince = GetNow();
	}
	return GetNow() - M_LaneBlockedSince > LongestBlockSeconds;
}

bool UShieldRailRepairBayComponent::TryTakeIn(FShieldRailRepairGuest& Guest)
{
	using namespace ShieldRailRepairPrivate;
	ATrackedTankMaster& Vehicle = *Guest.Vehicle;
	const double OutsideX = Guest.Hull.GetOutsideX();
	if (M_Hold.GetIsHolding() || not M_Cycle.GetIsAtRest() || GetSpeed(Vehicle) > StillSpeed
		|| not GetIsWayFree(OutsideX + Guest.Hull.GetHalfLength(), Vehicle) || not M_Hold.Take(Vehicle, *this, Guest.Hull))
	{
		return false;
	}
	FShieldRailGround Ground(*GetWorld());
	const double PlateTop = GetOwner()->GetActorLocation().Z;
	M_Path.Build([&](const double X) { return Ground.GetHeight(FVector2D(ToWorld(FVector(X, 0.0, 0.0)))) - PlateTop; });
	WatchVehicle(Vehicle, true);
	OrderHome(Vehicle);
	M_Rig.Fit(Guest.Hull.GetHalfWidth(), Guest.Hull.GetStandY());
	M_Cycle.Start(OutsideX, Guest.Hull.GetParkX());
	const FTransform Bay(GetOwner()->GetActorRotation(), GetOwner()->GetActorLocation());
	M_AlignFrom = FTransform(Vehicle.GetActorRotation(), Vehicle.GetActorLocation()).GetRelativeTransform(Bay);
	const FTransform Goal = M_Path.GetVehiclePlace(Guest.Hull, OutsideX, 0.0);
	const double Turn = FMath::RadiansToDegrees(M_AlignFrom.GetRotation().AngularDistance(Goal.GetRotation()));
	M_AlignSeconds = FMath::Max3(ShortestAlignSeconds, Turn / AlignDegreesPerSecond,
	                             FVector::Dist2D(M_AlignFrom.GetLocation(), Goal.GetLocation()) / AlignSpeed);
	M_AlignShare = 0.0;
	M_LaneBlockedSince = -1.0;
	M_LastHealth = 0.f;
	M_HealedSeconds = 0.0;
	UE_LOG(LogShieldRailRepair, Log, TEXT("SHIELD_RAIL_REPAIR vehicle=%s taken home_order=%d"), *Vehicle.GetName(),
	       bM_HasOwnOrder ? 1 : 0);
	return true;
}

void UShieldRailRepairBayComponent::OrderHome(ATrackedTankMaster& Vehicle)
{
	using namespace ShieldRailRepairPrivate;
	bool bIsOnNavigation = false;
	const FVector Place = ToWorld(FVector(M_Hold.GetHull().GetOutsideX() + HomeAhead, HomeBeside, 0.0));
	const FVector Projected = RTSFunctionLibrary::GetLocationProjected(this, Place, true, bIsOnNavigation);
	// Held orders only show their kind. A turn to where it looks anyway marks the queue as the bay's own: when something else
	// is in front, or nothing, somebody gave it another order or stopped it.
	const FRotator Outwards(0.0, GetOwner()->GetActorRotation().Yaw, 0.0);
	bM_HasOwnOrder = Vehicle.RotateTowards(Outwards, false) == ECommandQueueError::NoError;
	if (bM_HasOwnOrder)
	{
		Vehicle.MoveToLocation(bIsOnNavigation ? Projected : Place, false, FRotator::ZeroRotator);
	}
}

bool UShieldRailRepairBayComponent::GetHasOtherOrder() const
{
	ATrackedTankMaster* Vehicle = M_Hold.GetVehicle();
	const UCommandData* Commands = IsValid(Vehicle) ? Vehicle->GetIsValidCommandData() : nullptr;
	const EAbilityID Order = IsValid(Commands) ? Commands->GetCurrentActiveCommand() : EAbilityID::IdIdle;
	return Order != (bM_HasOwnOrder ? EAbilityID::IdRotateTowards : EAbilityID::IdIdle);
}

void UShieldRailRepairBayComponent::Serve(const float Seconds)
{
	const ATrackedTankMaster* Vehicle = M_Hold.GetVehicle();
	if (not IsValid(Vehicle))
	{
		// Destroyed without dying, for instance by a mission. Nothing is left to give back.
		M_Hold.Release(FTransform::Identity);
		M_Cycle.LoseVehicle();
		return;
	}
	M_Hold.Tick(Seconds);
	if (not M_Cycle.GetIsLeaving() && GetHasOtherOrder())
	{
		Release(*M_Hold.GetVehicle());
	}
	if (M_AlignShare < 1.0)
	{
		AlignVehicle(Seconds);
		return;
	}
	if (M_Cycle.GetIsWelding() && Weld(Seconds))
	{
		M_Cycle.Finish();
	}
	const FShieldRailRepairPose& Pose = M_Cycle.GetPose();
	if (M_Cycle.GetIsLeaving() && M_Cycle.GetDriveSpeed() == 0.0)
	{
		const double OutsideX = M_Hold.GetHull().GetOutsideX() + M_Hold.GetHull().GetHalfLength();
		M_Cycle.SetIsWayOutFree(Pose.Roll > 0.0 || GetIsWayFree(OutsideX, *Vehicle));
	}
	M_Cycle.Advance(Seconds);
	const FTransform Bay(GetOwner()->GetActorRotation(), GetOwner()->GetActorLocation());
	const FTransform Place = M_Path.GetVehiclePlace(M_Hold.GetHull(), Pose.VehicleX, Pose.GetRollDegrees()) * Bay;
	M_Hold.Place(Place);
	M_Hold.ShowDriving(M_Cycle.GetDriveSpeed());
	if (M_Cycle.GetIsOut())
	{
		GiveBack(Place);
	}
}

void UShieldRailRepairBayComponent::AlignVehicle(const float Seconds)
{
	const FTransform Bay(GetOwner()->GetActorRotation(), GetOwner()->GetActorLocation());
	M_AlignShare = FMath::Min(1.0, M_AlignShare + Seconds / M_AlignSeconds);
	const FTransform Goal = M_Path.GetVehiclePlace(M_Hold.GetHull(), M_Cycle.GetPose().VehicleX, 0.0);
	FTransform Place;
	Place.Blend(M_AlignFrom, Goal, FMath::SmoothStep(0.0, 1.0, M_AlignShare));
	Place = Place * Bay;
	M_Hold.Place(Place);
	// It still stands on open ground: no need to line it up first.
	if (M_Cycle.GetIsLeaving())
	{
		GiveBack(Place);
	}
}

bool UShieldRailRepairBayComponent::Weld(const float Seconds)
{
	using namespace ShieldRailRepairPrivate;
	const UShieldRailRepairSettings& Settings = *GetDefault<UShieldRailRepairSettings>();
	UHealthComponent* Health = GetHealth(*M_Hold.GetVehicle());
	M_HealedSeconds += Seconds;
	if (M_HealedSeconds >= HealSeconds)
	{
		Health->Heal(Settings.RepairPerSecond * M_HealedSeconds);
		M_HealedSeconds = 0.0;
	}
	if (Health->GetCurrentHealth() > M_LastHealth)
	{
		M_LastHealth = Health->GetCurrentHealth();
		M_LastGain = GetNow();
	}
	return not Health->GetHasDamageToRepair() || GetNow() - M_LastGain > Settings.PatienceSeconds;
}

void UShieldRailRepairBayComponent::GiveBack(const FTransform& Place)
{
	ATrackedTankMaster* Vehicle = M_Hold.GetVehicle();
	if (IsValid(Vehicle))
	{
		WatchVehicle(*Vehicle, false);
		UE_LOG(LogShieldRailRepair, Log, TEXT("SHIELD_RAIL_REPAIR vehicle=%s back at=%s health=%.2f"), *Vehicle->GetName(),
		       *Place.GetLocation().ToCompactString(),
		       IsValid(ShieldRailRepairPrivate::GetHealth(*Vehicle)) ? ShieldRailRepairPrivate::GetHealth(*Vehicle)->GetHealthPercentage() : 0.f);
	}
	M_Hold.Release(Place);
	M_Cycle.LoseVehicle();
	M_LaneBlockedSince = -1.0;
	bM_HasOwnOrder = false;
}

FTransform UShieldRailRepairBayComponent::GetPlaceOutside(const double Ahead, const double Beside) const
{
	const FShieldRailRepairHull& Hull = M_Hold.GetHull();
	const FVector Wheels(Hull.Box.GetCenter().X, Hull.Box.GetCenter().Y, Hull.Box.Min.Z);
	const FVector Point = ToWorld(FVector(Hull.GetOutsideX() + Ahead, Beside, 0.0));
	FShieldRailGround Ground(*GetWorld());
	const FRotator Rotation(0.0, GetOwner()->GetActorRotation().Yaw, 0.0);
	return FTransform(Rotation, FVector(FVector2D(Point), Ground.GetHeight(FVector2D(Point))) - Rotation.RotateVector(Wheels));
}

bool UShieldRailRepairBayComponent::GetIsPlaceFree(const FTransform& Place) const
{
	for (TActorIterator<ATankMaster> It(GetWorld()); It; ++It)
	{
		if (*It != M_Hold.GetVehicle()
			&& FVector::Dist2D(It->GetActorLocation(), Place.GetLocation()) < ShieldRailRepairPrivate::WaitSpacing)
		{
			return false;
		}
	}
	return true;
}

FTransform UShieldRailRepairBayComponent::FindFreePlace(const bool bIsBesideWay) const
{
	using namespace ShieldRailRepairPrivate;
	const double Middle = bIsBesideWay ? HomeBeside : 0.0;
	for (const double Ahead : {0.0, 750.0, 1500.0})
	{
		for (const double Beside : {Middle, Middle - WaitSpacing, Middle + 2.0 * HomeBeside, WaitBeside, 2.0 * WaitBeside})
		{
			const FTransform Place = GetPlaceOutside(Ahead, Beside);
			if (GetIsPlaceFree(Place))
			{
				return Place;
			}
		}
	}
	return GetPlaceOutside(0.0, Middle);
}

void UShieldRailRepairBayComponent::FreeAtOnce()
{
	M_Guests.Reset();
	if (M_Hold.GetIsHolding())
	{
		GiveBack(FindFreePlace(false));
	}
	M_Cycle.Reset();
}

void UShieldRailRepairBayComponent::WatchVehicle(ATrackedTankMaster& Vehicle, const bool bIsWatched)
{
	Vehicle.OnUnitDies.RemoveAll(this);
	if (bIsWatched)
	{
		Vehicle.OnUnitDies.AddUObject(this, &UShieldRailRepairBayComponent::OnHeldVehicleDies);
	}
}

void UShieldRailRepairBayComponent::OnHeldVehicleDies()
{
	ATrackedTankMaster* Vehicle = M_Hold.GetVehicle();
	if (not IsValid(Vehicle) || Vehicle->IsUnitAlive())
	{
		return;
	}
	UE_LOG(LogShieldRailRepair, Log, TEXT("SHIELD_RAIL_REPAIR vehicle=%s died inside"), *Vehicle->GetName());
	// Its wreck appears where it stands. In the rings or on the way in it would block the bay.
	const double X = M_Cycle.GetPose().VehicleX;
	const bool bIsInside = X - M_Hold.GetHull().GetHalfLength() < ShieldRailRepairLayout::TrackEnd;
	const FTransform Bay(GetOwner()->GetActorRotation(), GetOwner()->GetActorLocation());
	M_Hold.LetDie(bIsInside ? FindFreePlace(true) : M_Path.GetVehiclePlace(M_Hold.GetHull(), X, 0.0) * Bay);
	M_Cycle.LoseVehicle();
	bM_HasOwnOrder = false;
}

void UShieldRailRepairBayComponent::OnBuildingDies()
{
	const bool bWasStanding = M_Rig.GetIsMade();
	const UStaticMeshComponent* Mesh = GetBuilding()->GetBuildingMeshComponent();
	FreeAtOnce();
	SetComponentTickEnabled(false);
	if (not bWasStanding || not IsValid(Mesh))
	{
		return;
	}
	M_Rig.Destroy();
	AShieldRailRepairWreck::BlowUp(*GetWorld(), FTransform(Mesh->GetComponentRotation(), Mesh->GetComponentLocation()));
}

// ---------------------------------------------------------------------------------------------------------------
// Every tick

void UShieldRailRepairBayComponent::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ABuildingExpansion* Building = GetBuilding();
	if (not RTSFunctionLibrary::RTSIsValid(Building) || not Building->GetIsStanding())
	{
		FreeAtOnce();
		return;
	}
	if (not M_Rig.GetIsMade())
	{
		Raise();
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		// A guest gets the parts and the floor to click on; the work is done on the host.
		SetComponentTickEnabled(false);
		return;
	}
	if (GetNow() >= M_NextLook)
	{
		M_NextLook = GetNow() + ShieldRailRepairPrivate::LookSeconds;
		LookAfterGuests();
		RepairOutside(ShieldRailRepairPrivate::LookSeconds);
	}
	if (GetNow() >= M_NextSearch)
	{
		M_NextSearch = GetNow() + ShieldRailRepairPrivate::SearchSeconds;
		SearchDamagedVehicles();
	}
	const bool bWasAtRest = M_Cycle.GetIsAtRest();
	if (M_Hold.GetIsHolding())
	{
		Serve(DeltaTime);
	}
	else if (not bWasAtRest)
	{
		M_Cycle.Advance(DeltaTime);
	}
	if (not bWasAtRest || not M_Cycle.GetIsAtRest())
	{
		ShowPose();
	}
}

void UShieldRailRepairBayComponent::Raise()
{
	UStaticMeshComponent* Mesh = GetBuilding()->GetBuildingMeshComponent();
	if (not IsValid(Mesh))
	{
		RTSFunctionLibrary::ReportError(TEXT("Repair bay: the building has no mesh."));
		SetComponentTickEnabled(false);
		return;
	}
	Mesh->SetStaticMesh(GetDefault<UShieldRailRepairSettings>()->Base.LoadSynchronous());
	// The slots of the mesh that stood here while it was built are in another order.
	Mesh->EmptyOverrideMaterials();
	// The box that the player selects it by is as large as the bay. Its profile "OverlapAll" says nothing about the project's own
	// channels, and those block: every soldier would stop at it. The selection only reads its size.
	GetOwner()->ForEachComponent<UBoxComponent>(false, [](UBoxComponent* Box)
	{
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	});
	M_Rig.Create(*GetOwner(), *Mesh);
	FRTS_TeamColor::RefreshTeamColorForOwningPlayer(GetOwner(), FRTS_TeamColor::ResolveOwner(GetOwner()));
	ShowPose();
}

void UShieldRailRepairBayComponent::ShowPose()
{
	M_Rig.Place(M_Cycle.GetPose());
	M_Rig.ShowWelding(M_Cycle.GetIsWelding());
	const double Blink = FMath::Fmod(GetNow(), 2.0 * ShieldRailRepairPrivate::BlinkSeconds);
	M_Rig.ShowWarning(not M_Cycle.GetIsAtRest() && Blink < ShieldRailRepairPrivate::BlinkSeconds);
}
