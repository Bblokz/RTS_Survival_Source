#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Airburst/AirburstFragComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "Engine/World.h"
#include "RTS_Survival/Weapons/Net/VolleyWire.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace AirburstFrag
{
	constexpr float FlightSeconds = 1.15f;
	constexpr float LaunchInterval = .12f;
	constexpr double ArcHeight = 660.;
	constexpr float ShowerSeconds = .36f;
	constexpr int32 StreakCount = 32;
	constexpr int32 ImpactPuffs = 6;
	constexpr double TraceHeight = 4500.;

	FVector Ground(const UWorld& World, const FVector& Point)
	{
		const FVector Step(0., 0., TraceHeight);
		FHitResult Hit;
		return World.LineTraceSingleByChannel(Hit, Point + Step, Point - Step, COLLISION_TRACE_LANDSCAPE)
			? Hit.ImpactPoint : Point;
	}
}

void UAirburstFragComponent::BeginPlay()
{
	Super::BeginPlay();
	GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UAirburstFragComponent::AddCard);
}

FUnitAbilityEntry UAirburstFragComponent::MakeAbilityEntry() const
{
	FUnitAbilityEntry Entry;
	Entry.AbilityId = EAbilityID::IdThrowGrenade;
	Entry.CustomType = static_cast<int32>(EGrenadeAbilityType::AirburstFrag);
	Entry.CooldownDuration = Settings.CooldownSeconds;
	return Entry;
}

void UAirburstFragComponent::AddCard()
{
	ICommands* Commands = Cast<ICommands>(GetOwner());
	if (not Commands)
	{
		return;
	}
	const auto Entries = Commands->GetUnitAbilityEntries();
	const FUnitAbilityEntry Entry = MakeAbilityEntry();
	if (Entries.ContainsByPredicate([&Entry](const FUnitAbilityEntry& Other)
	{
		return Other.AbilityId == Entry.AbilityId && Other.CustomType == Entry.CustomType;
	}))
	{
		return;
	}
	const bool bFree = Entries.IsValidIndex(PreferredAbilityIndex) &&
		Entries[PreferredAbilityIndex].AbilityId == EAbilityID::IdNoAbility;
	if (not Commands->AddAbility(Entry, bFree ? PreferredAbilityIndex : INDEX_NONE))
	{
		UE_LOG(LogTemp, Warning, TEXT("Airburst card could not be added to %s"), *GetNameSafe(GetOwner()));
	}
}

namespace AirburstFragComponentFilePrivate
{
	bool FindRoofLaunchSocket(const AActor* Actor, const FName Socket, FVector& OutOrigin)
	{
		if (not IsValid(Actor))
		{
			return false;
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes;
		Actor->GetComponents(Meshes);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			if (IsValid(Mesh) && Mesh->DoesSocketExist(Socket))
			{
				OutOrigin = Mesh->GetSocketLocation(Socket);
				return true;
			}
		}
		return false;
	}
}

bool UAirburstFragComponent::ResolveOrigin(FVector& OutOrigin) const
{
	if (GetOwner()->IsA<ATankMaster>())
	{
		const FName Socket = Settings.TurretSocket == TEXT("BulletLaunch0")
			? FName(TEXT("AirburstRoofLaunch")) : Settings.TurretSocket;
		if (not Socket.ToString().StartsWith(TEXT("AirburstRoof"), ESearchCase::CaseSensitive))
		{
			return false;
		}

		TArray<AActor*> Attached;
		GetOwner()->GetAttachedActors(Attached, true, true);
		Attached.Add(GetOwner());
		for (const AActor* Actor : Attached)
		{
			if (AirburstFragComponentFilePrivate::FindRoofLaunchSocket(Actor, Socket, OutOrigin))
			{
				return true;
			}
		}
		return false;
	}
	if (auto* Squad = Cast<ASquadController>(GetOwner()))
	{
		for (auto* Soldier : Squad->GetSquadUnitsChecked())
		{
			if (IsValid(Soldier) && Soldier->IsUnitAlive())
			{
				constexpr double HandHeight = 55.;
				OutOrigin = Soldier->GetActorLocation() + FVector::UpVector * HandHeight;
				return true;
			}
		}
	}
	return false;
}

bool UAirburstFragComponent::CanCast(const FVector& Target) const
{
	FVector Origin;
	if (not IsValid(GetOwner()) || not GetOwner()->IsUnitAlive() || Target.ContainsNaN() || not ResolveOrigin(Origin))
	{
		return false;
	}
	const auto* Commands = Cast<ICommands>(GetOwner());
	return Commands && FVector::DistSquared2D(Commands->GetOwnerLocation(), Target) <= FMath::Square(Settings.CastRange);
}

TArray<FVector> UAirburstFragComponent::MakeOffsets(const FAirburstFragSettings& Config, FRandomStream& Random)
{
	const int32 Count = FMath::Clamp(Config.GrenadeCount, 1, 32);
	if (Count == 1)
	{
		return {FVector::ZeroVector};
	}
	const float Min = FMath::Max(0.f, Config.MinDispersion);
	const float Max = FMath::Max(Min, Config.MaxDispersion);
	// Independently sample the three edges of the default volley, then centre it on the click.
	if (Count == 3 && Max > 0.f)
	{
		const double A = Random.FRandRange(FMath::Max(Min, Max * .501f), Max);
		const double B = Random.FRandRange(FMath::Max(Min, Max * .501f), Max);
		const double C = Random.FRandRange(FMath::Max(Min, Max * .501f), Max);
		const double X = (A*A + B*B - C*C) / (2. * A);
		const FVector Second(A, 0., 0.);
		const FVector Third(X, FMath::Sqrt(FMath::Max(0., B*B - X*X)), 0.);
		const FVector Centre = (Second + Third) / 3.;
		const FRotator Rotation(0., Random.FRandRange(0.f, 360.f), 0.);
		return {Rotation.RotateVector(-Centre), Rotation.RotateVector(Second - Centre), Rotation.RotateVector(Third - Centre)};
	}
	// A regular polygon keeps the centre on the cursor. Bound its longest chord when all pairs can fit.
	const double Step = UE_DOUBLE_PI / Count;
	const double Ratio = FMath::Sin((Count / 2) * Step) / FMath::Sin(Step);
	const double Limit = Max / Ratio;
	const double Spacing = Random.FRandRange(Min, Limit >= Min ? static_cast<float>(Limit) : Max);
	const double Radius = Spacing / (2. * FMath::Sin(Step));
	const double Phase = Random.FRand() * 2. * UE_DOUBLE_PI;
	TArray<FVector> Offsets;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const double Angle = Phase + Index * 2. * Step;
		Offsets.Emplace(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), 0.);
	}
	return Offsets;
}

void UAirburstFragComponent::Launch(const FVector& Target) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	FVector Origin;
	UWorld* World = GetWorld();
	if (not IsValid(World) || not ResolveOrigin(Origin))
	{
		return;
	}
	FRandomStream Random(FMath::Rand());
	const auto Offsets = MakeOffsets(Settings, Random);
	const int32 Player = FRTSPlayers::GetOwningPlayerOfActor(GetOwner());
	const URTSComponent* Unit = GetOwner()->FindComponentByClass<URTSComponent>();
	const bool bRedTrail = GetOwner()->IsA<ATankMaster>() && IsValid(Unit) &&
		Global_GetIsSovietTank(Unit->GetSubtypeAsTankSubtype());
	const double GroundZ = AirburstFrag::Ground(*World, Target).Z;
	for (int32 Index = 0; Index < Offsets.Num(); ++Index)
	{
		FVector Aim = Target + Offsets[Index];
		Aim.Z += AirburstFrag::Ground(*World, Aim).Z - GroundZ;
		auto* Flight = World->SpawnActor<AAirburstFragFlight>(Origin, FRotator::ZeroRotator);
		if (not IsValid(Flight))
		{
			continue;
		}
		Flight->Start(Settings, Aim, Player, Index * AirburstFrag::LaunchInterval, bRedTrail);
		FRTSNetCue Cue;
		Cue.Kind = ERTSNetCue::AirburstLaunch;
		Cue.Point = Origin;
		Cue.End = Aim;
		Cue.Amount = int32(Flight->GetUniqueID());
		Cue.Param = uint8(Index) | (bRedTrail ? RTSVolleyWire::RedTrail : 0);
		FRTSNetCues::Note(*GetOwner(), Cue, ERTSNetCueAudience::Seers);
	}
}

void AAirburstFragFlight::NetCopy_Launch(const FRTSNetCuePlayArgs& Args)
{
	const auto& Cue = Args.Cue;
	if (Args.bEndStateOnly || not Cue.Point.IsSet() || not Cue.End.IsSet())
	{
		return;
	}
	const int32 Index = Cue.Param & ~RTSVolleyWire::RedTrail;
	const float Delay = Index * AirburstFrag::LaunchInterval - Args.LateSeconds;
	if (-Delay >= AirburstFrag::FlightSeconds + AirburstFrag::ShowerSeconds)
	{
		return;
	}
	const auto* const Ability = IsValid(Args.Target) ? Args.Target->FindComponentByClass<UAirburstFragComponent>() : nullptr;
	auto* const Flight = Args.World.SpawnActor<AAirburstFragFlight>(Cue.Point.GetValue(), FRotator::ZeroRotator);
	if (not IsValid(Flight))
	{
		return;
	}
	Flight->M_ReplaySeed = Cue.Amount;
	Flight->Start(IsValid(Ability) ? Ability->Settings : FAirburstFragSettings(), Cue.End.GetValue(), INDEX_NONE,
		Delay, (Cue.Param & RTSVolleyWire::RedTrail) != 0);
}

namespace AirburstReplay
{
	const bool Registered = []()
	{
		FRTSNetCues::Register(ERTSNetCue::AirburstLaunch, AAirburstFragFlight::NetCopy_Launch);
		return true;
	}();
}

AAirburstFragFlight::AAirburstFragFlight()
{
	PrimaryActorTick.bCanEverTick = true;
	M_Grenade = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frag"));
	SetRootComponent(M_Grenade);
	M_Grenade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Grenade->SetCanEverAffectNavigation(false);
	M_Grenade->SetGenerateOverlapEvents(false);
	M_Grenade->SetVisibility(false);
	M_Streaks = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ScatteringFragments"));
	M_Streaks->SetupAttachment(M_Grenade);
	M_Streaks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Streaks->SetCanEverAffectNavigation(false);
	M_Streaks->SetGenerateOverlapEvents(false);
	M_Streaks->SetCastShadow(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Frag(TEXT("/Game/RTS_Survival/Meshes/Weapons/Grenades/Soviet/SM_Rus_F1.SM_Rus_F1"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Spark(TEXT("/Game/RTS_Survival/SpecialEffects/Airburst/M_AirburstSpark.M_AirburstSpark"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Trail(TEXT("/Game/RTS_Survival/SpecialEffects/sA_ShootingVfxPack/FX/NiagaraSystems/NS_GRENADE_RibbonTrail.NS_GRENADE_RibbonTrail"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Flash(TEXT("/Game/RTS_Survival/SpecialEffects/AllExplosions/Niagara/Medium/NS_Explosion_Medium_1.NS_Explosion_Medium_1"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> GroundHit(TEXT("/Game/RTS_Survival/SpecialEffects/WeaponImpacts/NS_GroundHit_3.NS_GroundHit_3"));
	M_Grenade->SetStaticMesh(Frag.Object);
	M_Streaks->SetStaticMesh(Cube.Object);
	M_Streaks->SetMaterial(0, Spark.Object);
	M_TrailSystem = Trail.Object;
	M_Flash = Flash.Object;
	M_GroundHit = GroundHit.Object;
}

void AAirburstFragFlight::Start(const FAirburstFragSettings& Settings, const FVector& Target, const int32 Player,
                                 const float Delay, const bool bRedTrail)
{
	M_Start = GetActorLocation();
	M_Config = Settings;
	M_Player = Player;
	M_Footprint = Target;
	M_Burst = Target + FVector::UpVector * Settings.BurstHeight;
	M_Time = -Delay;
	constexpr float CleanupSeconds = 2.f;
	SetLifeSpan(Delay + AirburstFrag::FlightSeconds + CleanupSeconds);

	if (bRedTrail && GetNetMode() != NM_DedicatedServer)
	{
		ApplySovietTrailColor();
	}
}

void AAirburstFragFlight::ApplySovietTrailColor()
{
	UMaterialInstanceDynamic* TrailMaterial = M_Streaks->CreateDynamicMaterialInstance(0);
	if (not IsValid(TrailMaterial))
	{
		return;
	}

	const FName TintParameter(TEXT("AirburstStreakColor"));
	const FLinearColor RedTrail(2.6f, .006f, .16f);
	TrailMaterial->SetVectorParameterValue(TintParameter, RedTrail);
	// The shared ribbon has a baked gold tint. Use the colored tapered core for Soviet flights.
	M_TrailSystem = nullptr;
}

void AAirburstFragFlight::StartVisuals()
{
	bM_Launched = true;
	if (GetNetMode() == NM_DedicatedServer || not IsValid(M_Grenade))
	{
		return;
	}
	M_Grenade->SetVisibility(true);
	constexpr double DisplayScale = 1.65;
	SetActorScale3D(FVector(DisplayScale));
	if (IsValid(M_TrailSystem))
	{
		M_Trail = UNiagaraFunctionLibrary::SpawnSystemAttached(M_TrailSystem, M_Grenade, NAME_None,
			FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, true);
	}
}

void AAirburstFragFlight::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	M_Time += DeltaSeconds;
	if (M_Time < 0.f)
	{
		return;
	}
	if (not bM_Launched)
	{
		StartVisuals();
	}
	if (not bM_Burst)
	{
		const float Alpha = FMath::Min(1.f, M_Time / AirburstFrag::FlightSeconds);
		const FVector Point = FlightPoint(Alpha);
		SetActorLocationAndRotation(Point, (Point - GetActorLocation()).Rotation());
		if (Alpha < 1.f)
		{
			DrawTrail(Alpha);
			return;
		}
		M_Streaks->ClearInstances();
		Detonate();
	}
	UpdateStreaks(M_Time - AirburstFrag::FlightSeconds);
}

FVector AAirburstFragFlight::FlightPoint(const double Alpha) const
{
	const double Lift = 4. * AirburstFrag::ArcHeight * Alpha * (1. - Alpha);
	return FMath::Lerp(M_Start, M_Burst, Alpha) + FVector::UpVector * Lift;
}

void AAirburstFragFlight::DrawTrail(const float Alpha)
{
	if (GetNetMode() == NM_DedicatedServer || not IsValid(M_Streaks))
	{
		return;
	}
	// Keep a tapered core visible even when Niagara ribbons are culled at RTS zoom.
	constexpr int32 Sections = 12;
	constexpr double TailFraction = .28;
	constexpr double CubeSize = 100.;
	FVector Head = FlightPoint(Alpha);
	for (int32 Index = 0; Index < Sections; ++Index)
	{
		const double Fraction = (Index + 1.) / Sections;
		const FVector Tail = FlightPoint(FMath::Max(0., Alpha - TailFraction * Fraction));
		const double Width = 8. * (1.05 - Fraction);
		const FVector Size((Head - Tail).Size(), Width, Width);
		const FTransform Transform((Head - Tail).Rotation(), (Head + Tail) * .5, Size / CubeSize);
		if (M_Streaks->GetInstanceCount() <= Index)
		{
			M_Streaks->AddInstance(Transform, true);
		}
		else
		{
			M_Streaks->UpdateInstanceTransform(Index, Transform, true, Index == Sections - 1, true);
		}
		Head = Tail;
	}
}

void AAirburstFragFlight::Detonate()
{
	bM_Burst = true;
	if (IsValid(M_Grenade))
	{
		M_Grenade->SetVisibility(false);
	}
	if (IsValid(M_Trail))
	{
		M_Trail->Deactivate();
	}
	if (not M_ReplaySeed.IsSet() && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		// Project the burst onto the targeted surface. Low cover does not intercept the flight or the area query.
		FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(this, M_Footprint, M_Config.AoeRadius,
			M_Config.DamagePerGrenade, 0.f, M_Config.ArmorPenMm, 1.f, M_Config.ArmorPenMm, ERTSDamageType::Kinetic,
			FAoeInstigator::HostilesOf(M_Player), EShieldDamageSource::Shrapnel, {},
			EVehicleModuleSplashPolicy::DamageExternalModules, static_cast<EWeaponShellType>(0),
			EAoeFalloffDistance::ClosestCollision);
	}
	if (GetNetMode() == NM_DedicatedServer || not IsValid(M_Streaks))
	{
		return;
	}
	if (IsValid(M_Flash))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, M_Flash, M_Burst, FRotator::ZeroRotator, FVector(.55));
	}
	if (UMaterialInstanceDynamic* TrailMaterial = Cast<UMaterialInstanceDynamic>(M_Streaks->GetMaterial(0)))
	{
		TrailMaterial->ClearParameterValues();
	}
	FRandomStream Random(M_ReplaySeed.Get(int32(GetUniqueID())));
	constexpr double GoldenAngle = 2.39996323;
	for (int32 Index = 0; Index < AirburstFrag::StreakCount; ++Index)
	{
		const double Angle = Index * GoldenAngle + Random.FRandRange(-.16f, .16f);
		const double Radius = M_Config.AoeRadius * FMath::Sqrt(Random.FRandRange(.04f, 1.f));
		const FVector Ground = AirburstFrag::Ground(*GetWorld(), M_Footprint + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.) * Radius);
		M_Impacts.Add(Ground);
		M_Streaks->AddInstance(FTransform(FQuat::Identity, M_Burst, FVector::ZeroVector), true);
	}
}

void AAirburstFragFlight::UpdateStreaks(const float Time)
{
	if (not IsValid(M_Streaks) || M_Impacts.IsEmpty())
	{
		SetActorTickEnabled(false);
		return;
	}
	constexpr double CubeSize = 100.;
	constexpr double Thickness = 5.;
	for (int32 Index = 0; Index < M_Impacts.Num(); ++Index)
	{
		const FVector End = M_Impacts[Index];
		const float Duration = AirburstFrag::ShowerSeconds * (.55f + .45f * (Index % 7) / 6.f);
		const float Alpha = FMath::Clamp(Time / Duration, 0.f, 1.f);
		const FVector Head = FMath::Lerp(M_Burst, End, Alpha);
		const FVector Tail = FMath::Lerp(M_Burst, End, FMath::Max(0.f, Alpha - .22f));
		const FVector Scale = Alpha >= 1.f ? FVector::ZeroVector : FVector((Head - Tail).Size(), Thickness, Thickness) / CubeSize;
		const FTransform Transform((End - M_Burst).Rotation(), (Head + Tail) * .5, Scale);
		M_Streaks->UpdateInstanceTransform(Index, Transform, true, Index == M_Impacts.Num() - 1, true);
		if (Index < AirburstFrag::ImpactPuffs && Time >= Duration && Time - GetWorld()->GetDeltaSeconds() < Duration && IsValid(M_GroundHit))
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, M_GroundHit, End, FRotator::ZeroRotator, FVector(.55));
		}
	}
	if (Time >= AirburstFrag::ShowerSeconds)
	{
		M_Streaks->ClearInstances();
		SetActorTickEnabled(false);
	}
}
