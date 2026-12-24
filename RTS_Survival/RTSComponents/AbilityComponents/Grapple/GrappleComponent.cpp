// Copyright Bas Blokzijl - All rights reserved.
#include "GrappleComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Player/PlayerAimAbilitiy/GrenadeThrowPreview/GrenadeThrowPreview.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

namespace Grapple
{
	constexpr float ApproachMargin = 180.f;
	constexpr float ApproachTimeout = 45.f;
	constexpr float FlightSeconds = 0.46f;
	constexpr float HookTravel = 0.18f;
	constexpr float ArcHeight = 170.f;
	constexpr float SurfaceSlack = 85.f;
	constexpr float GroundTolerance = 65.f;
	constexpr float MinimumUp = 0.65f;
	constexpr float LandingGap = 4.f;
	constexpr float Spacing = 96.f;
	constexpr float LineLength = 100.f;
	constexpr float LineRadius = 1.5f;

	bool FindFloor(UWorld& World, const FVector& Point, FHitResult& OutHit)
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(GrappleLanding), true);
		const FVector Offset = FVector::UpVector * SurfaceSlack;
		const FCollisionObjectQueryParams Objects(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
		return World.LineTraceSingleByObjectType(OutHit, Point + Offset, Point - Offset, Objects, Query)
			&& OutHit.ImpactNormal.Z >= MinimumUp;
	}

	bool IsWall(const FHitResult& Hit)
	{
		const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Hit.GetComponent());
		return (IsValid(Hit.GetActor()) && Hit.GetActor()->GetName().Contains(TEXT("Wall"))) ||
			(IsValid(Mesh) && IsValid(Mesh->GetStaticMesh()) && Mesh->GetStaticMesh()->GetName().Contains(TEXT("Wall")));
	}

	UStaticMeshComponent* Visual(ASquadUnit& Unit, UStaticMesh* Mesh, USceneComponent& Parent)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Unit);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetupAttachment(&Parent);
		Part->RegisterComponent();
		return Part;
	}
}

UGrappleComponent::UGrappleComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

bool UGrappleComponent::GetIsValidPresentation() const
{
	if (IsValid(M_GermanLauncher) && IsValid(M_SovietLauncher) && IsValid(M_Line) && IsValid(M_Hook)
		&& IsValid(M_ReelSound) && IsValid(M_LandingSound))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError(TEXT("Grapple & Rappel presentation assets missing"));
	return false;
}

bool UGrappleComponent::PlanApproach(ASquadController& Squad, const FVector& Target, FVector& OutWalk) const
{
	const FVector Start = Squad.GetSquadLocation();
	const double Height = Target.Z - Start.Z;
	if (bM_Perched || FMath::Abs(Height) >= Range || FVector::DistSquared(Start, Target) <= FMath::Square(Range))
	{
		return false;
	}
	const double Horizontal = FMath::Sqrt(FMath::Square(Range) - Height * Height);
	const FVector Walk = Target + (Start - Target).GetSafeNormal2D() * FMath::Max(0., Horizontal - Grapple::ApproachMargin);
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	FNavLocation Projected;
	if (not Nav || not Nav->ProjectPointToNavigation(FVector(Walk.X, Walk.Y, Start.Z), Projected,
	                                              FVector(150., 150., Range)))
	{
		return false;
	}
	OutWalk = Projected.Location;
	return true;
}

bool UGrappleComponent::Preview(ASquadController& Squad, const FVector& Target, FGrenadeThrowPreviewSquad& OutPlan) const
{
	FVector Walk;
	if (not PlanApproach(Squad, Target, Walk))
	{
		return false;
	}
	if (not Squad.TryGetAbilityMovePathPoints(Walk, OutPlan.PathPoints))
	{
		OutPlan.PathPoints = {Squad.GetSquadLocation(), Walk};
	}
	// The movement goal includes stopping room. Show only the path up to the first in-range position.
	const double FloorToCenter = Squad.GetSquadLocation().Z - OutPlan.PathPoints[0].Z;
	const FVector Aim = Target - FVector::UpVector * FloorToCenter;
	for (int32 Index = 1; Index < OutPlan.PathPoints.Num(); ++Index)
	{
		const FVector Start = OutPlan.PathPoints[Index - 1];
		const FVector Segment = OutPlan.PathPoints[Index] - Start;
		const FVector Direction = Segment.GetSafeNormal();
		const double Along = FVector::DotProduct(Aim - Start, Direction);
		const double Discriminant = FMath::Square(Range) - (Aim - Start - Direction * Along).SizeSquared();
		if (Discriminant < 0.)
		{
			continue;
		}
		const double Distance = Along - FMath::Sqrt(Discriminant);
		if (Distance >= 0. && Distance <= Segment.Size())
		{
			OutPlan.PathPoints[Index] = Start + Direction * Distance;
			OutPlan.PathPoints.SetNum(Index + 1);
			break;
		}
	}
	const int32 Count = Squad.GetSquadUnitsChecked().Num();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		OutPlan.ThrowerLocations.Add(Squad.GetPredictedAbilityMoveDestination(OutPlan.PathPoints.Last(), Index));
	}
	return true;
}

void UGrappleComponent::Start(const FVector& Target)
{
	ASquadController* Squad = Cast<ASquadController>(GetOwner());
	if (not IsValid(Squad))
	{
		return;
	}
	Cancel();
	M_Target = Target;
	M_Elapsed = 0.f;
	ShowTargetingGear();
	FVector Walk;
	if (PlanApproach(*Squad, Target, Walk))
	{
		M_Phase = EPhase::Approach;
		SetComponentTickEnabled(true);
		Squad->RequestSquadMoveForAbility(Walk, EAbilityID::IdGrapple);
		return;
	}
	BeginReel(*Squad);
}

bool UGrappleComponent::PrepareLanding(ASquadController& Squad)
{
	FHitResult Hit;
	if (not Grapple::FindFloor(*GetWorld(), M_Target, Hit))
	{
		return false;
	}
	bM_LandingOnWall = Grapple::IsWall(Hit);
	const FVector Center = Hit.ImpactPoint;
	FVector Tangent = FVector::RightVector;
	if (bM_LandingOnWall && Hit.GetComponent())
	{
		Tangent = Hit.GetComponent()->GetRightVector().GetSafeNormal2D();
	}
	const TArray<ASquadUnit*> Units = Squad.GetSquadUnitsChecked();
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	for (int32 Index = 0; Index < Units.Num(); ++Index)
	{
		ASquadUnit* Unit = Units[Index];
		if (not IsValid(Unit) || not IsValid(Unit->GetCharacterMovement()))
		{
			return false;
		}
		const double Rank = Index - (Units.Num() - 1) * 0.5;
		const double Angle = Index * UE_TWO_PI / Units.Num();
		const FVector Offset = bM_LandingOnWall ? Tangent * Rank * Grapple::Spacing :
			FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.) * (Units.Num() == 1 ? 0. : MarkerRadius);
		FHitResult Floor;
		if (not Grapple::FindFloor(*GetWorld(), Center + Offset, Floor) ||
			Grapple::IsWall(Floor) != bM_LandingOnWall)
		{
			return false;
		}
		FNavLocation NavPoint;
		if (not bM_LandingOnWall && (not Nav || not Nav->ProjectPointToNavigation(Floor.ImpactPoint, NavPoint,
			FVector(Grapple::GroundTolerance))))
		{
			return false;
		}
		const UCapsuleComponent* Capsule = Unit->GetCapsuleComponent();
		const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		const FVector End = Floor.ImpactPoint + FVector::UpVector * (HalfHeight + Grapple::LandingGap);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(GrappleClearance), false, Unit);
		if (GetWorld()->OverlapBlockingTestByChannel(End, FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), HalfHeight), Query))
		{
			return false;
		}
		FGrappleRider& Rider = M_Riders.AddDefaulted_GetRef();
		Rider.Soldier = Unit;
		Rider.Start = Unit->GetActorLocation();
		Rider.End = End;
		Rider.Collision = Capsule->GetCollisionEnabled();
	}
	return not M_Riders.IsEmpty();
}

void UGrappleComponent::BeginReel(ASquadController& Squad)
{
	HideTargetingGear();
	if (FVector::DistSquared(Squad.GetSquadLocation(), M_Target) > FMath::Square(Range)
		|| not PrepareLanding(Squad))
	{
		M_Riders.Reset();
		Finish(Squad, false);
		return;
	}
	LoadPresentation();
	if (not GetIsValidPresentation() || not IsValid(Squad.GetRTSComponent()))
	{
		M_Riders.Reset();
		Finish(Squad, false);
		return;
	}
	M_Phase = EPhase::Reeling;
	M_Elapsed = 0.f;
	for (FGrappleRider& Rider : M_Riders)
	{
		Equip(Rider, GetLauncher(Squad));
		if (const ASquadUnit* const Soldier = Rider.Soldier.Get())
		{
			FRTSNetCue Cue;
			Cue.Kind = ERTSNetCue::GrappleReel;
			Cue.Point = Rider.End;
			FRTSNetCues::Note(*Soldier, Cue, ERTSNetCueAudience::Seers);
		}
		UpdateRider(Rider, 0.f);
	}
	UGameplayStatics::PlaySoundAtLocation(this, M_ReelSound, Squad.GetSquadLocation());
	SetComponentTickEnabled(true);
}

void UGrappleComponent::LoadPresentation()
{
	const FString Folder = TEXT("/Game/RTS_Survival/Blueprints/Squads/Grapple/");
	M_GermanLauncher = LoadObject<UStaticMesh>(nullptr, *(Folder + TEXT("SM_Grapple_Ger")));
	M_SovietLauncher = LoadObject<UStaticMesh>(nullptr, *(Folder + TEXT("SM_Grapple_Rus")));
	M_Line = LoadObject<UStaticMesh>(nullptr, *(Folder + TEXT("SM_Grapple_Line")));
	M_Hook = LoadObject<UStaticMesh>(nullptr, *(Folder + TEXT("SM_Grapple_Hook")));
	M_ReelSound = LoadObject<USoundBase>(nullptr, *(Folder + TEXT("S_Grapple_Reel")));
	M_LandingSound = LoadObject<USoundBase>(nullptr, *(Folder + TEXT("S_Grapple_Land")));
}

UStaticMesh* UGrappleComponent::GetLauncher(const ASquadController& Squad) const
{
	const bool bSoviet = Squad.GetRTSComponent()->GetSubtypeAsSquadSubtype() == ESquadSubtype::Squad_Rus_HazmatBazooka;
	return bSoviet ? M_SovietLauncher.Get() : M_GermanLauncher.Get();
}

void UGrappleComponent::ShowTargetingGear()
{
	ASquadController* Squad = Cast<ASquadController>(GetOwner());
	if (M_Phase != EPhase::Idle || not M_TargetingGear.IsEmpty() || not IsValid(Squad) || not IsValid(Squad->GetRTSComponent()))
	{
		return;
	}
	LoadPresentation();
	if (not GetIsValidPresentation())
	{
		return;
	}
	const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsChecked();
	for (ASquadUnit* Soldier : Soldiers)
	{
		FGrappleRider& Gear = M_TargetingGear.AddDefaulted_GetRef();
		Gear.Soldier = Soldier;
		SwapHeldItem(Gear, GetLauncher(*Squad));
	}
}

void UGrappleComponent::HideTargetingGear()
{
	for (FGrappleRider& Gear : M_TargetingGear)
	{
		RestoreHeldItem(Gear);
	}
	M_TargetingGear.Reset();
}

void UGrappleComponent::Equip(FGrappleRider& Rider, UStaticMesh* Launcher)
{
	ASquadUnit* Unit = Rider.Soldier.Get();
	if (not IsValid(Unit))
	{
		return;
	}
	Unit->Force_TerminateMovement();
	Unit->GetCharacterMovement()->StopMovementImmediately();
	Unit->GetCharacterMovement()->DisableMovement();
	Unit->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Unit->SetActorRotation((Rider.End - Rider.Start).GetSafeNormal2D().Rotation());
	SwapHeldItem(Rider, Launcher);
	Rider.Cable = Grapple::Visual(*Unit, M_Line, *Unit->GetRootComponent());
	Rider.Hook = Grapple::Visual(*Unit, M_Hook, *Unit->GetRootComponent());
}

void UGrappleComponent::SwapHeldItem(FGrappleRider& Rider, UStaticMesh* Launcher)
{
	ASquadUnit* Unit = Rider.Soldier.Get();
	if (not IsValid(Unit))
	{
		return;
	}
	AActor* Held = Unit->GetInfantryWeapon();
	USceneComponent* Parent = Unit->GetRootComponent();
	if (IsValid(Held))
	{
		Rider.HeldItem = Held;
		Rider.bWasHidden = Held->IsHidden();
		Held->SetActorHiddenInGame(true);
		Parent = Held->GetRootComponent();
	}
	Rider.Launcher = Grapple::Visual(*Unit, Launcher, *Parent);
	if (not IsValid(Held))
	{
		Rider.Launcher->SetRelativeLocation(FVector(30., 12., 35.));
	}
}

void UGrappleComponent::RestoreHeldItem(FGrappleRider& Rider)
{
	if (Rider.Launcher.IsValid())
	{
		Rider.Launcher->DestroyComponent();
	}
	if (Rider.HeldItem.IsValid())
	{
		Rider.HeldItem->SetActorHiddenInGame(Rider.bWasHidden);
	}
}

void UGrappleComponent::UpdateRider(FGrappleRider& Rider, const float Progress) const
{
	ASquadUnit* Unit = Rider.Soldier.Get();
	if (not IsValid(Unit))
	{
		return;
	}
	const float Alpha = FMath::Clamp((Progress - Grapple::HookTravel) / (1.f - Grapple::HookTravel), 0.f, 1.f);
	const float Horizontal = FMath::SmoothStep(0.f, 1.f, Alpha);
	const bool bAscending = Rider.End.Z > Rider.Start.Z;
	const float Vertical = bAscending ? FMath::InterpEaseOut(0.f, 1.f, Alpha, 3.f) : FMath::InterpEaseIn(0.f, 1.f, Alpha, 3.f);
	FVector Position = FMath::Lerp(Rider.Start, Rider.End, Horizontal);
	Position.Z = FMath::Lerp(Rider.Start.Z, Rider.End.Z, Vertical) + Grapple::ArcHeight * FMath::Sin(UE_PI * Alpha);
	Unit->SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
	DrawLine(Rider, Progress);
}

void UGrappleComponent::DrawLine(const FGrappleRider& Rider, const float Progress)
{
	const ASquadUnit* const Unit = Rider.Soldier.Get();
	if (not IsValid(Unit) || not Rider.Launcher.IsValid() || not Rider.Cable.IsValid() || not Rider.Hook.IsValid())
	{
		return;
	}
	const FVector Origin = Rider.Launcher->GetComponentLocation();
	const FVector Anchor = Rider.End - FVector::UpVector * Unit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Line = (Anchor - Origin) * FMath::Min(1.f, Progress / Grapple::HookTravel);
	const FRotator Facing = Line.Rotation();
	Rider.Cable->SetWorldLocationAndRotation(Origin, Facing);
	Rider.Cable->SetWorldScale3D(FVector(Line.Size() / Grapple::LineLength, Grapple::LineRadius, Grapple::LineRadius));
	Rider.Hook->SetWorldLocationAndRotation(Origin + Line, Facing);
}

void UGrappleComponent::RemoveLine(const FGrappleRider& Rider)
{
	for (const TWeakObjectPtr<UStaticMeshComponent>& Part : {Rider.Cable, Rider.Hook})
	{
		if (Part.IsValid())
		{
			Part->DestroyComponent();
		}
	}
}

void UGrappleComponent::NetCopy_Reel(const FRTSNetCuePlayArgs& Args)
{
	auto* const Soldier = Cast<ASquadUnit>(Args.Target);
	ASquadController* const Squad = IsValid(Soldier) && Soldier->GetHasSquadController()
		? Soldier->GetSquadControllerChecked().Get() : nullptr;
	if (Args.bEndStateOnly || not IsValid(Squad) || not IsValid(Squad->GetRTSComponent()) || not Args.Cue.Point.IsSet())
	{
		return;
	}
	auto* Grapple = Squad->FindComponentByClass<UGrappleComponent>();
	if (not IsValid(Grapple))
	{
		Grapple = NewObject<UGrappleComponent>(Squad);
		Grapple->RegisterComponent();
	}
	Grapple->NetCopy_AddRider(*Squad, *Soldier, Args.Cue.Point.GetValue());
}

void UGrappleComponent::NetCopy_AddRider(const ASquadController& Squad, ASquadUnit& Soldier, const FVector& End)
{
	HideTargetingGear();
	LoadPresentation();
	if (not GetIsValidPresentation())
	{
		return;
	}
	if (M_Riders.IsEmpty())
	{
		// The riders of one squad are told together, so one clock and one sound serve them all.
		M_Elapsed = 0.f;
		M_Target = End;
		UGameplayStatics::PlaySoundAtLocation(this, M_ReelSound, Soldier.GetActorLocation());
	}
	FGrappleRider& Rider = M_Riders.AddDefaulted_GetRef();
	Rider.Soldier = &Soldier;
	Rider.Start = Soldier.GetActorLocation();
	Rider.End = End;
	SwapHeldItem(Rider, GetLauncher(Squad));
	Rider.Cable = Grapple::Visual(Soldier, M_Line, *Soldier.GetRootComponent());
	Rider.Hook = Grapple::Visual(Soldier, M_Hook, *Soldier.GetRootComponent());
	DrawLine(Rider, 0.f);
	SetComponentTickEnabled(true);
}

void UGrappleComponent::NetCopy_TickReel(const float DeltaTime)
{
	M_Elapsed += DeltaTime;
	const float Progress = FMath::Min(1.f, M_Elapsed / Grapple::FlightSeconds);
	for (const FGrappleRider& Rider : M_Riders)
	{
		DrawLine(Rider, Progress);
	}
	if (Progress < 1.f)
	{
		return;
	}
	for (FGrappleRider& Rider : M_Riders)
	{
		RemoveLine(Rider);
		RestoreHeldItem(Rider);
	}
	if (not M_Riders.IsEmpty())
	{
		UGameplayStatics::PlaySoundAtLocation(this, M_LandingSound, M_Target);
	}
	M_Riders.Reset();
	SetComponentTickEnabled(false);
}

namespace GrappleReplay
{
	const bool Registered = []
	{
		FRTSNetCues::Register(ERTSNetCue::GrappleReel, UGrappleComponent::NetCopy_Reel);
		return true;
	}();
}

void UGrappleComponent::Restore(const bool bCompleted)
{
	if (bCompleted)
	{
		bM_Perched = bM_LandingOnWall;
	}
	for (FGrappleRider& Rider : M_Riders)
	{
		RemoveLine(Rider);
		RestoreHeldItem(Rider);
		ASquadUnit* Unit = Rider.Soldier.Get();
		if (not IsValid(Unit) || not RTSFunctionLibrary::RTSIsValid(Unit))
		{
			continue;
		}
		Unit->SetActorLocation(bCompleted ? Rider.End : Rider.Start, false, nullptr, ETeleportType::TeleportPhysics);
		Unit->GetCapsuleComponent()->SetCollisionEnabled(Rider.Collision);
		Unit->GetCharacterMovement()->SetMovementMode(bM_Perched ? MOVE_None : MOVE_Walking);
	}
	M_Riders.Reset();
}

void UGrappleComponent::Cancel()
{
	HideTargetingGear();
	SetComponentTickEnabled(false);
	const EPhase Previous = M_Phase;
	M_Phase = EPhase::Idle;
	if (Previous == EPhase::Reeling)
	{
		Restore(false);
	}
	ASquadController* Squad = Cast<ASquadController>(GetOwner());
	if (Previous == EPhase::Approach && IsValid(Squad))
	{
		const TArray<ASquadUnit*> Units = Squad->GetSquadUnitsChecked();
		for (ASquadUnit* Unit : Units)
		{
			if (IsValid(Unit))
			{
				Unit->Force_TerminateMovement();
			}
		}
	}
}

void UGrappleComponent::Finish(ASquadController& Squad, const bool bCompleted)
{
	if (bCompleted)
	{
		Restore(true);
		UGameplayStatics::PlaySoundAtLocation(this, M_LandingSound, M_Target);
		M_Phase = EPhase::Idle;
	}
	Cancel();
	Squad.DoneExecutingCommand(EAbilityID::IdGrapple);
}

void UGrappleComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                     FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		NetCopy_TickReel(DeltaTime);
		return;
	}
	ASquadController* Squad = Cast<ASquadController>(GetOwner());
	if (not IsValid(Squad) || Squad->GetActiveCommandID() != EAbilityID::IdGrapple)
	{
		Cancel();
		return;
	}
	M_Elapsed += DeltaTime;
	if (M_Phase == EPhase::Approach)
	{
		if (FVector::DistSquared(Squad->GetSquadLocation(), M_Target) <= FMath::Square(Range))
		{
			BeginReel(*Squad);
			return;
		}
		if (M_Elapsed >= Grapple::ApproachTimeout)
		{
			Finish(*Squad, false);
		}
		return;
	}
	const float Progress = FMath::Min(1.f, M_Elapsed / Grapple::FlightSeconds);
	for (FGrappleRider& Rider : M_Riders)
	{
		UpdateRider(Rider, Progress);
	}
	if (Progress >= 1.f)
	{
		Finish(*Squad, true);
	}
}

void UGrappleComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		// The client has no phase of its own, so Cancel would leave the line and the launcher on the soldiers.
		for (FGrappleRider& Rider : M_Riders)
		{
			RemoveLine(Rider);
			RestoreHeldItem(Rider);
		}
		M_Riders.Reset();
	}
	Cancel();
	Super::EndPlay(Reason);
}
