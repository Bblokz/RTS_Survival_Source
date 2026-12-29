// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMedBayComponent.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Algo/Transform.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "NavModifierComponent.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSupplyComponent.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailMedBaySettings.h"
#include "ShieldRailMedBayWreck.h"
#include "ShieldRailMedPlaces.h"
#include "Sound/SoundBase.h"

#define LOCTEXT_NAMESPACE "ShieldRailMedBay"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailMedBay, Log, All);

namespace ShieldRailMedBayPrivate
{
	constexpr double LookSeconds = 0.25;
	constexpr double SearchSeconds = 1.0;
	constexpr double HealStepSeconds = 0.25;
	// On his place, and near enough to be healed with the hood open.
	constexpr double PlaceTolerance = 100.0;
	// A soldier with his kit, for the canvas.
	constexpr double ManRadius = 32.0;
	constexpr double ManHeight = 185.0;
	// Somebody else who stays inside so long does not keep a hurt squad out; it is healed with the hood open then.
	constexpr double PatienceSeconds = 8.0;
	constexpr double NearTolerance = 300.0;
	// So long after it stopped a squad that is not quite in place counts as arrived, or as lost.
	constexpr double StoppedSeconds = 2.0;
	// A squad walks back to where it stood when that is no further away.
	constexpr double WayBackCentimetres = 2500.0;
	// It has to be so much further away than the bay looks before it is called again.
	constexpr double AwayFactor = 1.25;
	constexpr float SoundRange = 4000.f;
	// Under the hood when it is down, from the hinges to the bow and across.
	const FBox2D Ward(FVector2D(-20.0, -400.0), FVector2D(400.0, 400.0));
	// Before the open side: who walks towards the hood here will be under it in a moment.
	const FBox2D Porch(FVector2D(400.0, -400.0), FVector2D(850.0, 400.0));
	constexpr double WalksIn = 150.0;
	// A squad that waited beside the bay goes away in front of it first, not round the hinges.
	constexpr double WayOutX = 750.0;
	const FVector WardMiddle(65.0, 0.0, 0.0);
}

UShieldRailMedBayComponent::UShieldRailMedBayComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UShieldRailMedBayComponent::BeginPlay()
{
	Super::BeginPlay();
	// Soldiers who look for cover by themselves would stand in the way of the hood and of the next squad.
	GetOwner()->Tags.AddUnique(RTSCoverFinderConstants::NoCoverActorTag);
	if (ABuildingExpansion* Building = GetBuilding())
	{
		Building->OnUnitDies.AddUObject(this, &UShieldRailMedBayComponent::OnBuildingDies);
	}
}

void UShieldRailMedBayComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	LetEverybodyGo();
	if (ABuildingExpansion* Building = GetBuilding())
	{
		Building->OnUnitDies.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

ABuildingExpansion* UShieldRailMedBayComponent::GetBuilding() const
{
	return Cast<ABuildingExpansion>(GetOwner());
}

double UShieldRailMedBayComponent::GetNow() const
{
	return GetWorld()->GetTimeSeconds();
}

bool UShieldRailMedBayComponent::GetIsReady() const
{
	ABuildingExpansion* Building = GetBuilding();
	return M_Rig.GetIsMade() && RTSFunctionLibrary::RTSIsValid(Building) && Building->GetIsStanding() &&
		not UShieldRailSupplyComponent::GetIsCutOff(Building) && not FRTSNetRole::GetIsConnectedClient(*this);
}

bool UShieldRailMedBayComponent::GetIsOwn(const ASquadController& Squad) const
{
	const ABuildingExpansion* Building = GetBuilding();
	const URTSComponent* Ours = IsValid(Building) ? Building->GetRTSComponent() : nullptr;
	const URTSComponent* Theirs = Squad.GetRTSComponent();
	return IsValid(Ours) && IsValid(Theirs) && Ours->GetOwningPlayer() == Theirs->GetOwningPlayer();
}

FVector UShieldRailMedBayComponent::ToBay(const FVector& World) const
{
	const ABuildingExpansion* Building = GetBuilding();
	const USceneComponent* Mesh = IsValid(Building) ? Building->GetBuildingMeshComponent() : nullptr;
	return IsValid(Mesh) ? Mesh->GetComponentTransform().InverseTransformPositionNoScale(World) : World;
}

FVector UShieldRailMedBayComponent::ToGround(const FVector& InBay) const
{
	const FVector Place = GetBuilding()->GetBuildingMeshComponent()->GetComponentTransform().TransformPositionNoScale(InBay);
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation OnGround;
	// Straight down, not to the side: a place is a place.
	const FVector Search(40.0, 40.0, 300.0);
	const bool bIsFound = IsValid(Navigation) && Navigation->ProjectPointToNavigation(Place, OnGround, Search);
	return bIsFound ? OnGround.Location : Place;
}

TArray<FVector> UShieldRailMedBayComponent::ToGround(const TArray<FVector>& InBay) const
{
	TArray<FVector> Places;
	Algo::Transform(InBay, Places, [this](const FVector& Place) { return ToGround(Place); });
	return Places;
}

void UShieldRailMedBayComponent::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ABuildingExpansion* Building = GetBuilding();
	if (not RTSFunctionLibrary::RTSIsValid(Building) || not Building->GetIsStanding())
	{
		// Packed up, or not there yet.
		LetEverybodyGo();
		return;
	}
	if (not M_Rig.GetIsMade())
	{
		Raise();
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		SetComponentTickEnabled(false);
		return;
	}
	if (GetNow() >= M_NextLook)
	{
		M_NextLook = GetNow() + ShieldRailMedBayPrivate::LookSeconds;
		bM_IsHoodFree = GetIsHoodFree();
		M_LastFree = bM_IsHoodFree ? GetNow() : M_LastFree;
		bM_ArePatientsClear = GetArePatientsClear();
		LookAfterWaiting();
	}
	const EShieldRailMedStep Step = M_Cycle.Advance(DeltaTime, ReadSigns());
	switch (Step)
	{
	case EShieldRailMedStep::Settle:
		M_Patient.Hold();
		break;
	case EShieldRailMedStep::SendOut:
		SendOut();
		break;
	case EShieldRailMedStep::LetGo:
		LetGo();
		break;
	default:
		break;
	}
	HealPatient(DeltaTime);
	Show();
}

FShieldRailMedSigns UShieldRailMedBayComponent::ReadSigns() const
{
	using namespace ShieldRailMedBayPrivate;
	FShieldRailMedSigns Signs;
	if (M_Cycle.GetStage() == EShieldRailMedStage::Empty)
	{
		return Signs;
	}
	const double Since = GetNow() - M_Patient.GetSentAt();
	const bool bHasStopped = M_Patient.GetHasStopped();
	const bool bIsExact = M_Patient.GetIsInPlace(PlaceTolerance);
	const bool bIsNear = bIsExact || M_Patient.GetIsInPlace(NearTolerance);
	const bool bHadTime = Since > StoppedSeconds;
	Signs.bIsAlive = M_Patient.GetIsAlive();
	Signs.bIsOrderOurs = M_Patient.GetIsOrderOurs();
	Signs.bIsEverybodyInPlace = bHasStopped && (bIsExact || (bIsNear && bHadTime));
	Signs.bIsLost = (bHasStopped && bHadTime && not bIsNear)
		|| Since > GetDefault<UShieldRailMedBaySettings>()->LongestWalkSeconds;
	Signs.bIsUnderHood = not bM_IsPatientBeside && bIsExact && bM_ArePatientsClear && not M_Patient.GetHasNewcomer();
	Signs.bIsHoodFree = bM_IsHoodFree;
	Signs.bIsWhole = Signs.bIsAlive && ShieldRailMedSquad::GetIsWhole(*M_Patient.GetSquad());
	return Signs;
}

bool UShieldRailMedBayComponent::GetIsHoodFree() const
{
	const ASquadController* Squad = M_Patient.GetSquad();
	const TArray<ASquadUnit*> Patients = IsValid(Squad) ? ShieldRailMedSquad::GetLiving(*Squad) : TArray<ASquadUnit*>();
	const FVector Forward = GetBuilding()->GetBuildingMeshComponent()->GetForwardVector();
	for (TActorIterator<APawn> Pawn(GetWorld()); Pawn; ++Pawn)
	{
		const FVector Place = ToBay(Pawn->GetActorLocation());
		constexpr double Highest = 500.0;
		const FVector2D Flat(Place);
		const bool bWalksIn = ShieldRailMedBayPrivate::Porch.IsInside(Flat)
			&& Pawn->GetVelocity().Dot(-Forward) > ShieldRailMedBayPrivate::WalksIn;
		if (not (bWalksIn || ShieldRailMedBayPrivate::Ward.IsInside(Flat)) || FMath::Abs(Place.Z) > Highest)
		{
			continue;
		}
		// The camera of the player is a pawn too, and often looks at the bay.
		const bool bIsUnit = IsValid(Pawn->FindComponentByClass<URTSComponent>());
		if (bIsUnit && RTSFunctionLibrary::RTSIsValid(*Pawn) && not Patients.Contains(Cast<ASquadUnit>(*Pawn)))
		{
			return false;
		}
	}
	return true;
}

bool UShieldRailMedBayComponent::GetArePatientsClear() const
{
	using namespace ShieldRailMedBayPrivate;
	const ASquadController* Squad = M_Patient.GetSquad();
	if (not IsValid(Squad))
	{
		return false;
	}
	return not ShieldRailMedSquad::GetLiving(*Squad).ContainsByPredicate([this](const ASquadUnit* Soldier)
	{
		const FVector Foot = ToBay(Soldier->GetActorLocation() - FVector(0.0, 0.0, Soldier->GetSimpleCollisionHalfHeight()));
		return not ShieldRailMedHood::GetIsClear(Foot, ManRadius, ManHeight);
	});
}

void UShieldRailMedBayComponent::HealPatient(const double Seconds)
{
	const ASquadController* Squad = M_Patient.GetSquad();
	if (not M_Cycle.GetIsHealing() || not IsValid(Squad))
	{
		M_HealSeconds = 0.0;
		return;
	}
	M_HealSeconds += Seconds;
	if (M_HealSeconds < ShieldRailMedBayPrivate::HealStepSeconds)
	{
		return;
	}
	ShieldRailMedSquad::Heal(
		*Squad, GetDefault<UShieldRailMedBaySettings>()->HealPerSecondPerSoldier * static_cast<float>(M_HealSeconds));
	M_HealSeconds = 0.0;
}

bool UShieldRailMedBayComponent::GetCanServe(const AActor& Unit) const
{
	const ASquadController* Squad = Cast<ASquadController>(&Unit);
	return IsValid(Squad) && GetIsReady() && GetIsOwn(*Squad) && not ShieldRailMedSquad::GetIsInCargo(*Squad) &&
		not ShieldRailMedSquad::GetLiving(*Squad).IsEmpty() && not ShieldRailMedSquad::GetIsWhole(*Squad);
}

FText UShieldRailMedBayComponent::GetRefusal(const AActor& Unit) const
{
	const ASquadController* Squad = Cast<ASquadController>(&Unit);
	if (not IsValid(Squad) || not GetIsOwn(*Squad) || GetCanServe(Unit))
	{
		return FText::GetEmpty();
	}
	return GetIsReady() && ShieldRailMedSquad::GetIsWhole(*Squad)
		       ? LOCTEXT("Whole", "This squad is not hurt")
		       : LOCTEXT("NotNow", "The med bay cannot help now");
}

bool UShieldRailMedBayComponent::GetIsWorking() const
{
	return M_Cycle.GetIsWorking();
}

bool UShieldRailMedBayComponent::OrderInto(AActor& Unit)
{
	ASquadController* Squad = Cast<ASquadController>(&Unit);
	if (not IsValid(Squad) || not GetCanServe(Unit))
	{
		return false;
	}
	M_LeftAlone.Remove(Squad);
	if (M_Patient.GetSquad() == Squad && M_Patient.GetIsOrderOurs())
	{
		return true;
	}
	M_Waiting.RemoveAll([Squad](const FShieldRailMedPatient& Waiting) { return Waiting.GetSquad() == Squad; });
	// Its own place in the bay was given up by an order a moment ago.
	if (M_Patient.GetSquad() == Squad)
	{
		LetGo();
		M_Cycle.Abort();
		M_LeftAlone.Remove(Squad);
	}
	return M_Cycle.GetStage() == EShieldRailMedStage::Empty && M_Waiting.IsEmpty() ? SendIn(*Squad) : SendToWait(*Squad);
}

void UShieldRailMedBayComponent::Release(AActor& Unit)
{
	const ASquadController* Squad = Cast<ASquadController>(&Unit);
	if (not IsValid(Squad))
	{
		return;
	}
	for (int32 Index = M_Waiting.Num() - 1; Index >= 0; --Index)
	{
		if (M_Waiting[Index].GetSquad() == Squad)
		{
			M_LeftAlone.Add(M_Waiting[Index].GetSquad());
			M_Waiting.RemoveAt(Index);
		}
	}
	if (M_Patient.GetSquad() == Squad)
	{
		M_Cycle.Abort();
		LetGo();
	}
}

bool UShieldRailMedBayComponent::SendIn(ASquadController& Squad)
{
	const int32 Men = ShieldRailMedSquad::GetLiving(Squad).Num();
	const FVector Inwards = -GetBuilding()->GetBuildingMeshComponent()->GetForwardVector();
	const bool bIsBeside = Squad.GetSquadAlreadyHasTeamWeapon() || Men > ShieldRailMedPlaces::PlaceCount;
	constexpr int32 Side = 1;
	const bool bIsSent = bIsBeside
		? M_Patient.Send(Squad, ToGround(ShieldRailMedPlaces::GetBeside(Men, Side)),
		                 ToGround(ShieldRailMedPlaces::GetMiddleBeside(Side)), Inwards)
		: M_Patient.Send(Squad, ToGround(ShieldRailMedPlaces::GetInside(Men)),
		                 ToGround(ShieldRailMedBayPrivate::WardMiddle), Inwards);
	if (not bIsSent)
	{
		return false;
	}
	bM_IsPatientBeside = bIsBeside;
	bM_ArePatientsClear = false;
	M_Cycle.Expect();
	UE_LOG(LogShieldRailMedBay, Log, TEXT("SHIELD_RAIL_MEDBAY %s comes, men=%d beside=%d"), *Squad.GetName(), Men, bIsBeside);
	return true;
}

bool UShieldRailMedBayComponent::SendToWait(ASquadController& Squad)
{
	// The first one on the side that a gun crew does not use.
	const int32 Side = M_Waiting.Num() % 2 == 0 ? -1 : 1;
	const int32 Men = ShieldRailMedSquad::GetLiving(Squad).Num();
	const FVector Inwards = -GetBuilding()->GetBuildingMeshComponent()->GetForwardVector();
	FShieldRailMedPatient Waiting;
	if (not Waiting.Send(Squad, ToGround(ShieldRailMedPlaces::GetBeside(Men, Side)),
	                     ToGround(ShieldRailMedPlaces::GetMiddleBeside(Side)), Inwards))
	{
		return false;
	}
	M_Waiting.Add(MoveTemp(Waiting));
	return true;
}

void UShieldRailMedBayComponent::SendOut()
{
	ASquadController* Squad = M_Patient.GetSquad();
	const FVector CameFrom = M_Patient.GetCameFrom();
	const bool bMustWalk = not bM_IsPatientBeside;
	M_Patient.Reset();
	if (not IsValid(Squad))
	{
		return;
	}
	UE_LOG(LogShieldRailMedBay, Log, TEXT("SHIELD_RAIL_MEDBAY %s is healed"), *Squad->GetName());
	if (not bMustWalk)
	{
		return;
	}
	const FVector InBay = ToBay(CameFrom);
	const bool bIsBackNear = InBay.Size2D() < ShieldRailMedBayPrivate::WayBackCentimetres
		&& not ShieldRailMedBayPrivate::Ward.IsInside(FVector2D(InBay));
	const FVector WayBack = InBay.X < ShieldRailMedBayPrivate::WayOutX
		? ToGround(FVector(ShieldRailMedBayPrivate::WayOutX, InBay.Y, 0.0)) : CameFrom;
	const FVector Goal = bIsBackNear ? WayBack : ToGround(ShieldRailMedPlaces::GetMiddleBeside(-1));
	Squad->MoveToLocation(Goal, true, GetBuilding()->GetBuildingMeshComponent()->GetComponentRotation());
}

void UShieldRailMedBayComponent::LetGo()
{
	if (ASquadController* Squad = M_Patient.GetSquad())
	{
		UE_LOG(LogShieldRailMedBay, Log, TEXT("SHIELD_RAIL_MEDBAY %s leaves early, order ours=%d stopped=%d after %.1f s"),
		       *Squad->GetName(), M_Patient.GetIsOrderOurs(), M_Patient.GetHasStopped(), GetNow() - M_Patient.GetSentAt());
		M_LeftAlone.Add(Squad);
	}
	M_Patient.Reset();
}

void UShieldRailMedBayComponent::LetEverybodyGo()
{
	M_Patient.Reset();
	M_Waiting.Reset();
	M_Cycle.Abort();
}

void UShieldRailMedBayComponent::LookAfterWaiting()
{
	for (int32 Index = M_Waiting.Num() - 1; Index >= 0; --Index)
	{
		const FShieldRailMedPatient& Waiting = M_Waiting[Index];
		const bool bIsOurs = Waiting.GetIsAlive() && Waiting.GetIsOrderOurs();
		if (bIsOurs && not ShieldRailMedSquad::GetIsWhole(*Waiting.GetSquad()))
		{
			continue;
		}
		if (Waiting.GetIsAlive() && not bIsOurs)
		{
			M_LeftAlone.Add(Waiting.GetSquad());
		}
		M_Waiting.RemoveAt(Index);
	}
	// The last squad has to be out first; the next one would stand among it.
	const bool bMayCall = bM_IsHoodFree || GetNow() - M_LastFree > ShieldRailMedBayPrivate::PatienceSeconds;
	if (M_Cycle.GetStage() != EShieldRailMedStage::Empty || not bMayCall || not GetIsReady())
	{
		return;
	}
	if (not M_Waiting.IsEmpty())
	{
		ASquadController* Next = M_Waiting[0].GetSquad();
		M_Waiting.RemoveAt(0);
		SendIn(*Next);
		return;
	}
	if (GetNow() >= M_NextSearch)
	{
		M_NextSearch = GetNow() + ShieldRailMedBayPrivate::SearchSeconds;
		SearchHurtSquads();
	}
}

void UShieldRailMedBayComponent::SearchHurtSquads()
{
	const double Reach = GetDefault<UShieldRailMedBaySettings>()->SearchMetres * 100.0;
	ASquadController* Nearest = nullptr;
	double NearestDistance = Reach;
	for (auto Squad = M_LeftAlone.CreateIterator(); Squad; ++Squad)
	{
		const bool bIsAway = not Squad->IsValid() ||
			ToBay(ShieldRailMedSquad::GetMiddle(**Squad)).Size2D() > Reach * ShieldRailMedBayPrivate::AwayFactor;
		if (bIsAway)
		{
			Squad.RemoveCurrent();
		}
	}
	for (TActorIterator<ASquadController> Squad(GetWorld()); Squad; ++Squad)
	{
		const double Distance = ToBay(ShieldRailMedSquad::GetMiddle(**Squad)).Size2D();
		if (Distance < NearestDistance && GetMayComeByItself(**Squad))
		{
			Nearest = *Squad;
			NearestDistance = Distance;
		}
	}
	if (IsValid(Nearest))
	{
		SendIn(*Nearest);
	}
}

bool UShieldRailMedBayComponent::GetMayComeByItself(ASquadController& Squad) const
{
	// Guns stay where they were put, and so do squads that hold a post of the enemy's defence.
	return GetIsOwn(Squad) && Squad.GetIsUnitIdle() && not Squad.GetIsUnitInCombat() &&
		not Squad.GetSquadAlreadyHasTeamWeapon() && not Squad.GetIsAutomaticCoverBlocked() && not M_LeftAlone.Contains(&Squad) &&
		GetCanServe(Squad) && ShieldRailMedSquad::GetIsHurt(Squad, GetDefault<UShieldRailMedBaySettings>()->SearchHealthShare);
}

void UShieldRailMedBayComponent::Raise()
{
	const ABuildingExpansion* Building = GetBuilding();
	UStaticMeshComponent* Mesh = Building->GetBuildingMeshComponent();
	if (not IsValid(Mesh))
	{
		RTSFunctionLibrary::ReportError(TEXT("Med bay: the building has no mesh."));
		SetComponentTickEnabled(false);
		return;
	}
	Mesh->SetStaticMesh(GetDefault<UShieldRailMedBaySettings>()->Base.LoadSynchronous());
	// The slots of the mesh that stood here while it was built are in another order.
	Mesh->EmptyOverrideMaterials();
	// The box that the player selects it by is as large as the bay. Its profile "OverlapAll" says nothing about the project's own
	// channels, and those block: it would stop every soldier at its front. The selection only reads its size.
	GetOwner()->ForEachComponent<UBoxComponent>(false, [](UBoxComponent* Box)
	{
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	});
	M_Rig.Create(*GetOwner(), *Mesh);
	// Every building expansion inherits one that keeps soldiers out of its middle; here they walk in.
	GetOwner()->ForEachComponent<UNavModifierComponent>(false, [](UNavModifierComponent* Obstacle)
	{
		// The footprint against vehicles is a class of its own, and stays.
		if (Obstacle->GetClass() == UNavModifierComponent::StaticClass())
		{
			Obstacle->SetCanEverAffectNavigation(false);
		}
	});
	if (const URTSComponent* Owner = Building->GetRTSComponent())
	{
		FRTS_TeamColor::RefreshTeamColorForOwningPlayer(GetOwner(), Owner->GetOwningPlayer());
	}
}

void UShieldRailMedBayComponent::Show()
{
	const double Angle = M_Cycle.GetHood().GetAngle();
	const bool bIsClosing = Angle > M_ShownAngle;
	const bool bStarts = Angle != M_ShownAngle && M_ShownAngle >= 0.0 &&
		(bIsClosing != bM_WasClosing || M_ShownAngle == ShieldRailMedHood::OpenAngle
			|| M_ShownAngle == ShieldRailMedHood::ClosedAngle);
	if (bStarts)
	{
		bM_WasClosing = bIsClosing;
		UGameplayStatics::PlaySoundAtLocation(
			this, GetDefault<UShieldRailMedBaySettings>()->HoodSound.LoadSynchronous(), GetOwner()->GetActorLocation(),
			FRotator::ZeroRotator, 1.f, 1.f, 0.f,
			RTSFunctionLibrary::CreateSoundAttenuation(ShieldRailMedBayPrivate::SoundRange));
	}
	if (Angle != M_ShownAngle)
	{
		M_ShownAngle = Angle;
		M_Rig.ShowHood(Angle);
	}
	if (M_Cycle.GetIsWorking() != bM_ShowsWork)
	{
		bM_ShowsWork = M_Cycle.GetIsWorking();
		M_Rig.ShowWork(bM_ShowsWork);
	}
	if (bM_ShowsWork)
	{
		M_Rig.MoveMedics(GetNow());
		M_Rig.Smoke(GetNow());
	}
}

void UShieldRailMedBayComponent::OnBuildingDies()
{
	SetComponentTickEnabled(false);
	LetEverybodyGo();
	const ABuildingExpansion* Building = GetBuilding();
	UStaticMeshComponent* Mesh = IsValid(Building) ? Building->GetBuildingMeshComponent() : nullptr;
	// One that is still being built has nothing to burn.
	if (not M_Rig.GetIsMade() || not IsValid(Mesh))
	{
		return;
	}
	M_Rig.Destroy();
	Mesh->SetVisibility(false);
	AShieldRailMedBayWreck::Leave(*GetWorld(), FTransform(Mesh->GetComponentRotation(), Mesh->GetComponentLocation()));
}

#undef LOCTEXT_NAMESPACE
