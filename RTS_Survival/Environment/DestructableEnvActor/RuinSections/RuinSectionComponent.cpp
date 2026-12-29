// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinSectionComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProfilingDebugging/ScopedTimers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallDamageShared.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RuinFallSubsystem.h"
#include "RuinSectionSet.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogRuinSections, Log, All);

namespace RuinSectionConstants
{
	// Custom primitive data of the purple coat.
	constexpr int32 CoatData = 5;
	// Long enough for the carrier to have moved out of the way.
	constexpr float SupportCheckSeconds = 0.7f;
	// Below this standing share the rest comes down: a lone pier is no house.
	constexpr float LastShare = 0.1f;
	constexpr float FootShare = 0.35f;
	constexpr float HeapHitShare = 0.35f;

	/** -RTSRuinShellFactor=<n> tries another strength of direct hits; not in shipping builds. */
	float GetShellFactor(const URuinFallSettings& Settings)
	{
#if !UE_BUILD_SHIPPING
		static const float Wanted = []()
		{
			float Value = 0.f;
			FParse::Value(FCommandLine::Get(), TEXT("RTSRuinShellFactor="), Value);
			return Value;
		}();
		if (Wanted > 0.f)
		{
			return Wanted;
		}
#endif
		return Settings.ShellFactor;
	}
}

URuinSectionComponent::URuinSectionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URuinSectionComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Owner = Cast<ADestructableEnvActor>(GetOwner());
	if (not GetIsValidOwner() || not IsValid(SectionSet) || not IsValid(Settings))
	{
		return;
	}
	if (SectionSet->Sections.IsEmpty() || SectionSet->Sections.Num() > URuinSectionSet::MaxSections)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(TEXT("%s: section set with %d sections, 1 to %d allowed"),
			*GetNameSafe(GetOwner()), SectionSet->Sections.Num(), URuinSectionSet::MaxSections));
		return;
	}
	M_HoleComponent = GetOwner()->FindComponentByClass<UWallHoleDamageComponent>();
	for (UActorComponent* const Component : GetOwner()->GetComponents())
	{
		if (Component != nullptr && Component->GetFName() == TEXT("StaticMesh"))
		{
			M_HouseMesh = Cast<UStaticMeshComponent>(Component);
		}
	}
	if (not GetIsValidHouseMesh())
	{
		return;
	}
	M_Model.Init(SectionSet->Sections, FRuinSectionRules::From(*Settings));
	SyncOwnerHealth();
	StopOldDeath();
}

void URuinSectionComponent::StopOldDeath() const
{
	// The Blueprint's own death sinks the whole house; here every wall has fallen by then. Only this actor changes.
	const FName SinkVariable = TEXT("SinkOnDeath");
	if (const FBoolProperty* const Sink = FindFProperty<FBoolProperty>(GetOwner()->GetClass(), SinkVariable))
	{
		Sink->SetPropertyValue_InContainer(GetOwner(), false);
		return;
	}
	RTSFunctionLibrary::ReportError(FString::Printf(TEXT("%s has sections but no SinkOnDeath"), *GetNameSafe(GetOwner())));
}

void URuinSectionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SupportTimer);
		World->GetTimerManager().ClearTimer(M_ShowTimer);
	}
	Super::EndPlay(EndPlayReason);
}

bool URuinSectionComponent::GetIsValidOwner() const
{
	if (IsValid(M_Owner))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Owner"), TEXT("GetIsValidOwner"), this);
	return false;
}

bool URuinSectionComponent::GetIsValidHouseMesh() const
{
	if (IsValid(M_HouseMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_HouseMesh"), TEXT("GetIsValidHouseMesh"), this);
	return false;
}

URuinFallSubsystem* URuinSectionComponent::GetFalls() const
{
	const UWorld* const World = GetWorld();
	return World != nullptr ? World->GetSubsystem<URuinFallSubsystem>() : nullptr;
}

const FRuinSectionRow& URuinSectionComponent::GetRow(const int32 Section) const
{
	return SectionSet->Sections[Section];
}

UStaticMeshComponent* URuinSectionComponent::GetSectionMesh(const int32 Section) const
{
	return M_SectionMeshes.IsValidIndex(Section) ? M_SectionMeshes[Section] : nullptr;
}

FTransform URuinSectionComponent::GetHouseTransform() const
{
	return IsValid(M_HouseMesh) ? M_HouseMesh->GetComponentTransform() : FTransform::Identity;
}

FBox URuinSectionComponent::GetWorldBounds(const int32 Section) const
{
	return GetRow(Section).GetBounds().TransformBy(GetHouseTransform());
}

void URuinSectionComponent::GetVisibleMeshes(TArray<UStaticMeshComponent*>& OutMeshes) const
{
	if (not bM_IsSplit && IsValid(M_HouseMesh))
	{
		OutMeshes.Add(M_HouseMesh);
		return;
	}
	for (UStaticMeshComponent* const Mesh : M_SectionMeshes)
	{
		if (IsValid(Mesh))
		{
			OutMeshes.Add(Mesh);
		}
	}
}

void URuinSectionComponent::SyncOwnerHealth() const
{
	if (GetIsValidOwner() && not FRTSNetRole::GetIsConnectedClient(*M_Owner))
	{
		M_Owner->Health = M_Model.GetHealthLeft();
	}
}

// ---------------------------------------------------------------- hits

int32 URuinSectionComponent::FindSectionAt(const FVector& WorldPoint) const
{
	const FTransform House = GetHouseTransform();
	int32 Best = INDEX_NONE;
	double BestDistance = TNumericLimits<double>::Max();
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		if (not M_Model.GetIsStanding(Section))
		{
			continue;
		}
		const double BoxDistance = FMath::Sqrt(GetWorldBounds(Section).ComputeSquaredDistanceToPoint(WorldPoint));
		if (BoxDistance >= BestDistance)
		{
			continue;
		}
		// Boxes of neighbours overlap, their hulls hardly do.
		const UStaticMesh* const Mesh = GetRow(Section).Mesh;
		const UBodySetup* const Body = IsValid(Mesh) ? Mesh->GetBodySetup() : nullptr;
		constexpr bool bUseHulls = true;
		const double Distance = Body != nullptr
			                        ? FMath::Max(BoxDistance, double(Body->GetShortestDistanceToPoint(WorldPoint, House, bUseHulls)))
			                        : BoxDistance;
		if (Distance < BestDistance)
		{
			Best = Section;
			BestDistance = Distance;
		}
	}
	return Best;
}

FVector URuinSectionComponent::GetWantedDirection(const int32 Section, const FVector& WorldPoint, const FVector& Shot,
                                                  const bool bDirect) const
{
	const FBox Bounds = GetWorldBounds(Section);
	if (not bDirect || Shot.GetSafeNormal2D().IsNearlyZero())
	{
		// A blast pushes away from itself.
		return (Bounds.GetCenter() - WorldPoint).GetSafeNormal2D();
	}
	// A foot shot away lets the wall fall towards the gun; a hit higher up pushes it over.
	const double FootTop = FMath::Lerp(Bounds.Min.Z, Bounds.Max.Z, double(RuinSectionConstants::FootShare));
	const bool bIsUndercut = GetRow(Section).bOnGround && WorldPoint.Z < FootTop;
	return bIsUndercut ? -Shot.GetSafeNormal2D() : Shot.GetSafeNormal2D();
}

void URuinSectionComponent::HostTakeDamage(const float RawDamage, const float Damage, const FDamageEvent& DamageEvent,
                                           const AActor* DamageCauser)
{
	if (not GetIsUsable() || RawDamage < Settings->MinDamage || Damage <= 0.f)
	{
		UE_LOG(LogRuinSections, VeryVerbose, TEXT("RTS_RUINFALL WEAK house=%s raw=%.0f damage=%.0f"), *GetNameSafe(M_Owner), RawDamage, Damage);
		return;
	}
	FVector WorldPoint;
	FVector Shot;
	bool bIsDirect = false;
	if (not WallDamageShared::ResolveHitLocation(DamageEvent, DamageCauser, WorldPoint, Shot, bIsDirect))
	{
		UE_LOG(LogRuinSections, Verbose, TEXT("RTS_RUINFALL HIT house=%s without a place damage=%.0f"), *GetNameSafe(M_Owner), Damage);
		HostTakeDamageWithoutPlace(Damage);
		return;
	}
	int32 Section = FindSectionAt(WorldPoint);
	if (Section == INDEX_NONE)
	{
		return;
	}
	float Share = 1.f;
	if (GetRow(Section).GetIsHeap())
	{
		// Rubble swallows most of a shell; the wall behind it feels the rest.
		Section = FindNearestStanding(WorldPoint);
		Share = RuinSectionConstants::HeapHitShare;
	}
	if (Section == INDEX_NONE)
	{
		return;
	}
	M_LastWanted = GetWantedDirection(Section, WorldPoint, Shot, bIsDirect);
	UE_LOG(LogRuinSections, Verbose, TEXT("RTS_RUINFALL HIT house=%s section=%d damage=%.0f share=%.2f direct=%d left=%.0f at=%s"),
	       *GetNameSafe(M_Owner), Section, Damage, Share, bIsDirect, M_Model.GetHealth(Section), *WorldPoint.ToCompactString());
	const double LocalZ = GetHouseTransform().InverseTransformPosition(WorldPoint).Z;
	const float Strength = Damage * Share * (bIsDirect ? RuinSectionConstants::GetShellFactor(*Settings) : 1.f);
	M_Model.ApplyHit(Section, LocalZ, Strength, bIsDirect ? Settings->SpillDirect : Settings->SpillSplash);
	HostCutHole(WorldPoint, Section, Damage, DamageEvent, DamageCauser);
	SyncOwnerHealth();
	HostBreakLoose(M_LastWanted, false);
}

float URuinSectionComponent::HostTakeDamageWithoutPlace(const float Damage)
{
	return HostWearDown(GetHouseTransform().GetLocation(), 0.f, Damage);
}

void URuinSectionComponent::HostCutHole(const FVector& WorldPoint, const int32 Section, const float Damage,
                                        const FDamageEvent& DamageEvent, const AActor* DamageCauser)
{
	if (not IsValid(M_HoleComponent))
	{
		return;
	}
	const float SectionShare = M_Model.GetHealth(Section) / FMath::Max(1.f, M_Model.GetMaxHealth(Section));
	if (not bM_IsSplit)
	{
		// The component lets holes grow with lost health: give it the struck wall's share, not the whole house's.
		const float Before = M_HoleHealthShare;
		M_HoleHealthShare = FMath::Clamp(SectionShare, 0.05f, Before);
		M_HoleComponent->OnOwnerDamaged(Damage, DamageEvent, DamageCauser, Before, M_HoleHealthShare);
		return;
	}
	const FBox Bounds = GetWorldBounds(Section);
	const float Outside = FMath::Sqrt(static_cast<float>(Bounds.ComputeSquaredDistanceToPoint(WorldPoint)));
	const float Radius = WallDamageShared::ResolveHoleRadius(M_HoleComponent->GetHoleSettings(), Damage, DamageCauser, Outside);
	constexpr float MinRadius = 12.f;
	if (Radius < MinRadius || M_Model.GetHealth(Section) <= 0.f)
	{
		return;
	}
	const FTransform House = GetHouseTransform();
	const FRuinHole Hole = FRuinHole{House.InverseTransformPosition(Bounds.GetClosestPointTo(WorldPoint)), Radius}.GetRounded();
	AddHole(Hole);
	NetPublishHole(Hole);
	ThrowHoleDebris(WorldPoint, Radius, M_LastWanted);
}

// ---------------------------------------------------------------- growth

float URuinSectionComponent::HostWearDown(const FVector& WorldPoint, const float RadiusCm, const float Damage)
{
	if (not GetIsUsable() || not GetIsValidOwner() || not M_Owner->IsUnitAlive() || FRTSNetRole::GetIsConnectedClient(*M_Owner))
	{
		return 0.f;
	}
	const int32 Section = M_Model.PickForWear(GetHouseTransform().InverseTransformPosition(WorldPoint), RadiusCm);
	const float Taken = M_Model.TakeHealth(Section, Damage);
	SyncOwnerHealth();
	if (Section != INDEX_NONE)
	{
		HostBreakLoose((GetWorldBounds(Section).GetCenter() - GetHouseTransform().GetLocation()).GetSafeNormal2D(), true);
	}
	return Taken;
}

bool URuinSectionComponent::GetNextToWearDown(const FVector& WorldPoint, const float RadiusCm, float& OutHealth,
                                              FVector& OutMiddle) const
{
	const int32 Section = GetIsUsable()
		                      ? M_Model.PeekForWear(GetHouseTransform().InverseTransformPosition(WorldPoint), RadiusCm)
		                      : INDEX_NONE;
	if (Section == INDEX_NONE)
	{
		return false;
	}
	OutHealth = M_Model.GetHealth(Section);
	OutMiddle = GetWorldBounds(Section).GetCenter();
	return true;
}

// ---------------------------------------------------------------- falling, host

FRuinFall URuinSectionComponent::MakeFall(const int32 Section, const ERuinFallMode Mode, const FVector& Wanted,
                                          const bool bWornDown) const
{
	const FRuinSectionRow& Row = GetRow(Section);
	const FVector Direction = FRuinFallMotion::GetFallAxisDirection(Row.GetBounds(), GetHouseTransform(), Row.Outward, Wanted);
	FRuinFall Fall;
	Fall.Section = Section;
	Fall.Mode = Mode;
	Fall.Yaw = FRotator::CompressAxisToByte(Direction.Rotation().Yaw);
	Fall.bWornDown = bWornDown;
	return Fall;
}

void URuinSectionComponent::HostBreakLoose(const FVector& Wanted, const bool bWornDown)
{
	TArray<FRuinFall> Falls;
	for (const int32 Section : M_Model.GetBroken())
	{
		const bool bSlumps = bWornDown && GetRow(Section).bOnGround;
		Falls.Add(MakeFall(Section, bSlumps ? ERuinFallMode::Slump : ERuinFallMode::Topple, Wanted, bWornDown));
	}
	HostStartFalls(Falls);
}

void URuinSectionComponent::HostStartFalls(const TArray<FRuinFall>& Falls)
{
	if (Falls.IsEmpty())
	{
		return;
	}
	double Unused = 0.;
	URuinFallSubsystem* const Subsystem = GetFalls();
	const FScopedDurationTimer Cost(Subsystem != nullptr ? Subsystem->GetCostSeconds() : Unused);
	constexpr bool bSilent = false;
	Split(bSilent);
	for (const FRuinFall& Fall : Falls)
	{
		M_Model.SetFallen(Fall.Section);
		M_Falls.Add(Fall);
	}
	ForgetHolesOfFallenWalls();
	NetPublishFalls(Falls);
	for (const FRuinFall& Fall : Falls)
	{
		constexpr bool bEffects = true;
		StartFall(Fall, bEffects);
	}
	SyncOwnerHealth();
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().SetTimer(M_SupportTimer, this, &URuinSectionComponent::HostCheckSupport,
		                                  RuinSectionConstants::SupportCheckSeconds, false);
	}
	HostDieWhenEmpty();
}

void URuinSectionComponent::HostCheckSupport()
{
	if (M_Model.GetHasStandingWall() && M_Model.GetStandingShare() < RuinSectionConstants::LastShare)
	{
		HostDropRest();
		return;
	}
	TArray<FRuinFall> Falls;
	const bool bWornDown = not M_Falls.IsEmpty() && M_Falls.Last().bWornDown;
	for (const int32 Section : M_Model.GetUnsupported())
	{
		Falls.Add(MakeUnsupportedFall(Section, bWornDown));
	}
	HostStartFalls(Falls);
}

FRuinFall URuinSectionComponent::MakeUnsupportedFall(const int32 Section, const bool bWornDown) const
{
	const FVector OpenSide = M_Model.GetOpenSide(Section);
	if (GetRow(Section).bOnGround || OpenSide.IsNearlyZero())
	{
		return MakeFall(Section, ERuinFallMode::Follow, M_LastWanted, bWornDown);
	}
	// One end still stands: the wall tips along its length, over that end, towards the side that is open.
	FRuinFall Fall = MakeFall(Section, ERuinFallMode::Topple, M_LastWanted, bWornDown);
	Fall.Yaw = FRotator::CompressAxisToByte(GetHouseTransform().TransformVectorNoScale(OpenSide).Rotation().Yaw);
	return Fall;
}

void URuinSectionComponent::HostDropRest()
{
	TArray<FRuinFall> Falls;
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		if (M_Model.GetIsWallStanding(Section))
		{
			const ERuinFallMode Mode = GetRow(Section).bOnGround ? ERuinFallMode::Topple : ERuinFallMode::Follow;
			Falls.Add(MakeFall(Section, Mode, M_LastWanted, false));
		}
	}
	HostStartFalls(Falls);
}

void URuinSectionComponent::HostOnOwnerDying()
{
	// The death is under way already: the last wall must not start it again.
	bM_IsDying = true;
	if (GetIsUsable() && M_Model.GetHasStandingWall())
	{
		HostDropRest();
	}
}

bool URuinSectionComponent::GetFitsDeath() const
{
	return GetIsValidOwner() && not M_Model.GetHasStandingWall() && M_Owner->GetActorEnableCollision() && not M_Owner->IsHidden();
}

void URuinSectionComponent::HostDieWhenEmpty()
{
	if (not GetIsValidOwner() || M_Model.GetHasStandingWall() || not M_Owner->IsUnitAlive() || bM_IsDying)
	{
		return;
	}
	bM_IsDying = true;
	M_Owner->OnUnitDies(ERTSDeathType::Kinetic);
}

bool URuinSectionComponent::GetHasCoat(const int32 Section) const
{
	const UStaticMeshComponent* const Mesh = GetSectionMesh(Section);
	if (Mesh == nullptr)
	{
		return false;
	}
	const TArray<float>& Data = Mesh->GetCustomPrimitiveData().Data;
	return Data.IsValidIndex(RuinSectionConstants::CoatData) && not FMath::IsNearlyZero(Data[RuinSectionConstants::CoatData]);
}

void URuinSectionComponent::StartFall(const FRuinFall& Fall, const bool bEffects)
{
	TakeHangersAlong(Fall.Section);
	if (UStaticMeshComponent* const Mesh = GetSectionMesh(Fall.Section))
	{
		// Shots, sight and cover follow what still stands.
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// The purple coat stays as it is: the material knows no "torn off", any other height paints the whole wall.
	}
	if (URuinFallSubsystem* const Falls = GetFalls())
	{
		Falls->StartFall(*this, Fall, bEffects);
	}
}

void URuinSectionComponent::MoveSection(const int32 Section, const FTransform& World) const
{
	if (UStaticMeshComponent* const Mesh = GetSectionMesh(Section))
	{
		Mesh->SetWorldTransform(World);
	}
}

void URuinSectionComponent::FinishSection(const int32 Section, const bool bSilent)
{
	EndHangers(Section, bSilent);
	if (UStaticMeshComponent* const Mesh = GetSectionMesh(Section))
	{
		Mesh->DestroyComponent();
		M_SectionMeshes[Section] = nullptr;
	}
	M_Landed.Add(Section);
	RemoveNavigation(Section);
}

bool URuinSectionComponent::TryTakeHeap(int32& OutSection)
{
	if (bM_IsHeapTaken || M_Model.GetHasStandingWall())
	{
		return false;
	}
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		if (GetRow(Section).GetIsHeap())
		{
			bM_IsHeapTaken = true;
			M_Model.SetFallen(Section);
			OutSection = Section;
			return true;
		}
	}
	return false;
}
