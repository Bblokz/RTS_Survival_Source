#include "RTS_Survival/Units/PurpleDeath/Merge/Orders/PDMergeApproach.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDVehicle.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Units/PurpleDeath/Merge/Tests/PDMergeScenario.h"
#endif

bool PDMergeApproach::FProgress::IsExpired(
	const double Now, const float Gap, const bool bHasRange, const float Timeout)
{
	// Start measuring a new return path at the displaced position, not at the old minimum.
	const bool bLost = bInReach && not bHasRange;
	bInReach = bHasRange;
	if (bHasRange || bLost)
	{
		ForgetAttempt();
	}
	if (not bHasFront || bHasRange || bLost || Gap < BestGap)
	{
		Deadline = Now + Timeout;
		BestGap = Gap;
		bHasFront = true;
	}
	return Now >= Deadline;
}

bool PDMergeApproach::FProgress::IsStalledAtRepath(const FVector& Location, const double Radius)
{
	const bool bStalled = PreviousAttempt.IsSet()
		&& FVector::DistSquared2D(Location, PreviousAttempt.GetValue()) < FMath::Square(Radius);
	PreviousAttempt = Location;
	return bStalled;
}

void PDMergeApproach::FProgress::Reset()
{
	*this = FProgress();
}

int32 PDMergeApproach::WaitingSlot(const int32 OriginalIndex, const int32 FirstWaitingIndex)
{
	// Advance whole rows. Renumbering each survivor by one sends both files across the incoming donor.
	constexpr int32 MembersPerRow = 2;
	return OriginalIndex - (FirstWaitingIndex / MembersPerRow) * MembersPerRow;
}

double PDMergeApproach::WaitingPackDepth(const int32 Members, const double Spacing)
{
	constexpr int32 MembersPerRow = 2;
	return FMath::DivideAndRoundUp(Members, MembersPerRow) * Spacing;
}

FVector PDMergeApproach::WaitingPoint(const FVector& Centre, const FVector& Lane, const double StartDistance,
	const double Spacing, const int32 MemberIndex)
{
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Lane);
	const double RowDistance = WaitingPackDepth(MemberIndex + 1, Spacing);
	const double Offset = (MemberIndex % 2 == 0 ? 1.0 : -1.0) * Spacing;
	return Centre + Lane * (StartDistance + RowDistance) + Side * Offset;
}

namespace
{
	USkeletalMeshComponent* FindPDHull(const AActor& Host)
	{
		// PDVehicle creates this query-only copy of its chassis for hits. The turret and nav box are separate.
		static const FName HitBodyName(TEXT("HitBody"));
		for (USkeletalMeshComponent* Mesh : TInlineComponentArray<USkeletalMeshComponent*>(&Host))
		{
			if (IsValid(Mesh) && Mesh->GetFName() == HitBodyName && Mesh->IsQueryCollisionEnabled())
			{
				return Mesh;
			}
		}
		return nullptr;
	}
}

bool PDMergeApproach::GetFootprint(const AActor& Host, FFootprint& Out)
{
	Out = FFootprint();
	const APDVehicle* Vehicle = Cast<APDVehicle>(&Host);
	const USkeletalMeshComponent* Hull = FindPDHull(Host);
	if (IsValid(Vehicle) && (not Vehicle->GetIsOnGround() || not IsValid(Hull)))
	{
		return false;
	}
	if (IsValid(Hull))
	{
		Out.Size = RTSVehicleFootprint::BuildFromChassisMesh(Hull);
		Out.Forward = Hull->GetForwardVector().GetSafeNormal2D();
		const FVector2D XY = Out.Size.GetWorldCenter(FVector2D(Hull->GetComponentLocation()), FVector2D(Out.Forward));
		// The movement origin follows the terrain. The hit body's centre can be several metres above nav.
		Out.Centre = FVector(XY, Host.GetActorLocation().Z);
		return Out.Size.GetIsValid() && not Out.Forward.IsNearlyZero();
	}
	const FBox Bounds = Host.GetComponentsBoundingBox(false);
	if (not Bounds.IsValid)
	{
		return false;
	}
	Out.Centre = Bounds.GetCenter();
	Out.Centre.Z = Bounds.Min.Z;
	Out.Size.HalfLength = Bounds.GetExtent().X;
	Out.Size.HalfWidth = Bounds.GetExtent().Y;
	return Out.Size.GetIsValid();
}

FVector PDMergeApproach::FFootprint::Surface(const FVector& From) const
{
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const FVector Delta = From - Centre;
	const double X = FMath::Clamp<double>(Delta.Dot(Forward), -Size.HalfLength, Size.HalfLength);
	const double Y = FMath::Clamp<double>(Delta.Dot(Right), -Size.HalfWidth, Size.HalfWidth);
	return Centre + Forward * X + Right * Y;
}

FVector PDMergeApproach::FFootprint::Goal(const FVector& Lane, const double Standoff) const
{
	// Intersect the flat approach ray with the padded rectangle. Even a diagonal lane clears the chassis.
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const double Along = FMath::Abs(Lane.Dot(Forward)) / (Size.HalfLength + Standoff);
	const double Across = FMath::Abs(Lane.Dot(Right)) / (Size.HalfWidth + Standoff);
	const FVector Corner = Centre + Lane / FMath::Max(Along, Across);
	const FVector Nearest = Surface(Corner);
	// Round the padded corners. Diagonal goals otherwise spend up to sqrt(2) times the gap.
	return Nearest + (Corner - Nearest).GetClampedToMaxSize(Standoff);
}

namespace
{
	bool GetIsOnComparableGround(const ASquadUnit& Member, const AActor& Host, const UWorld& World, const double PlaneZ)
	{
		const UCharacterMovementComponent* Movement = Member.GetCharacterMovement();
		if (not IsValid(Movement) || not Movement->IsMovingOnGround() || Member.GetAttachParentActor()
			|| Member.GetIsInParachuteDrop() || Host.GetAttachParentActor())
		{
			return false;
		}
		const FVector Feet = Movement->GetActorFeetLocation();
		// Probe the movement plane, independent of animated legs, attached effects and the quill.
		const FVector Centre = Host.GetActorLocation();
		const FVector GroundStart(Centre.X, Centre.Y, PlaneZ + Movement->MaxStepHeight);
		const FVector GroundEnd(Centre.X, Centre.Y, PlaneZ - Movement->MaxStepHeight);
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeGround), false, &Host);
		const FCollisionObjectQueryParams GroundObjects(ECC_WorldStatic);
		FHitResult GroundHit;
		return GroundStart.Z > GroundEnd.Z
			&& World.LineTraceSingleByObjectType(GroundHit, GroundStart, GroundEnd, GroundObjects, Params)
			&& not GroundHit.bStartPenetrating
			&& GroundHit.ImpactNormal.Z >= Movement->GetWalkableFloorZ()
			&& FMath::Abs(GroundHit.ImpactPoint.Z - Feet.Z) <= Movement->MaxStepHeight;
	}
}

bool PDMergeApproach::GetContact(
	const ASquadUnit& Member, const AActor& Host, const FVector& Surface, const float GapLimit,
	const TConstArrayView<ASquadUnit*> Pack, const TCHAR** Failure)
{
	const auto Reject = [Failure](const TCHAR* Why)
	{
		if (Failure)
		{
			*Failure = Why;
		}
		return false;
	};
	const UCapsuleComponent* Capsule = Member.GetCapsuleComponent();
	const UWorld* World = Member.GetWorld();
	if (not IsValid(Capsule) || not IsValid(World) || Host.GetWorld() != World)
	{
		return Reject(TEXT("invalid capsule or world"));
	}
	const FVector From = Capsule->GetComponentLocation();
	const float Gap = FMath::Max(0.f, static_cast<float>(FVector::Dist2D(From, Surface))
		- Capsule->GetScaledCapsuleRadius());
	if (Gap > GapLimit)
	{
		return Reject(TEXT("gap"));
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PDMergeObstruction), false, &Member);
	Params.AddIgnoredActor(&Host);
	Params.AddIgnoredActor(Member.GetInfantryWeapon());
	TArray<AActor*> HostParts;
	Host.GetAttachedActors(HostParts, true, true);
	Params.AddIgnoredActors(HostParts);
	const FVector End(Surface.X, Surface.Y, From.Z);
#if RTS_WITH_MAP_TESTS
	// Record the actual transient occluder in a rehearsal without changing contact.
	FHitResult OriginalHit;
	const bool bOriginalBlocked = not Pack.IsEmpty() && World->GetSubsystem<UPDMergeScenario>()
		&& World->LineTraceSingleByChannel(OriginalHit, From, End, ECC_Visibility, Params);
#endif
	// Packmates overlap for movement but block cursor visibility. A waiting body crossing
	// the seam is not a wall. Keep both tests against everything outside the source.
	for (const ASquadUnit* Other : Pack)
	{
		if (IsValid(Other) && Other != &Member)
		{
			Params.AddIgnoredActor(Other);
			Params.AddIgnoredActor(Other->GetInfantryWeapon());
		}
	}
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	if (World->LineTraceTestByChannel(From, End, Capsule->GetCollisionObjectType(), Params, Responses))
	{
		return Reject(TEXT("movement obstruction"));
	}
	if (World->LineTraceTestByChannel(From, End, ECC_Visibility, Params))
	{
		return Reject(TEXT("visibility obstruction"));
	}
	if (not GetIsOnComparableGround(Member, Host, *World, Surface.Z))
	{
		return Reject(TEXT("ground"));
	}
#if RTS_WITH_MAP_TESTS
	if (bOriginalBlocked)
	{
		UE_LOG(LogTemp, Display, TEXT("RTS.PDMerge.Scenario contact retained donor=%s formerVisibilityBlocker=%s gapCm=%.1f"),
			*Member.GetName(), *GetNameSafe(OriginalHit.GetActor()), Gap);
	}
#endif
	return true;
}

bool PDMergeApproach::ProjectGoal(const ASquadUnit& Member, const FVector& Goal, FVector& OutGoal)
{
	const UCharacterMovementComponent* Movement = Member.GetCharacterMovement();
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Member.GetWorld());
	const UCapsuleComponent* Capsule = Member.GetCapsuleComponent();
	if (not IsValid(Navigation) || not IsValid(Movement) || not IsValid(Capsule))
	{
		return false;
	}
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const FVector Extent(Radius, Radius, Capsule->GetScaledCapsuleHalfHeight() + Movement->MaxStepHeight);
	FNavLocation Location;
	if (not Navigation->ProjectPointToNavigation(Goal, Location, Extent, &Movement->GetNavAgentPropertiesRef()))
	{
		return false;
	}
	OutGoal = Location.Location;
	return true;
}
