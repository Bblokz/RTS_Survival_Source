// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/SkeletalMeshComponent.h"
#include "Components/SlateWrapperTypes.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/DamageType.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent_FireResState.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Weapons/FlameThrowerWeapon/UWeaponStateFlameThrower.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogWarsawDeathFlame, Log, All);

/**
 * Measuring only: repeats the rays of every flamethrower of player 1 beside the real ones and logs what each ray meets.
 * The weapon itself is read, never changed; its own damage is logged by WAR.Death.Hurt.
 */
namespace WarsawDeathFlameLog
{
	constexpr float RaySink = 0.2f;
	constexpr int32 MaxIgnoredOnRay = 8;
	constexpr float GroundProbeCm = 1000.f;

	struct FFlamer
	{
		TWeakObjectPtr<UWeaponStateFlameThrower> Weapon;
		int32 LastMagazine = 0;
		int32 Bursts = 0;
		// World times at which the weapon sends the rays of the running burst.
		TArray<double> DueTimes;
	};

	TArray<FFlamer> Flamers;
	TMap<TWeakObjectPtr<const APurpleDeathTarget>, float> LastHeat;
	FDelegateHandle TickHandle;

	const APurpleDeathTarget* FindNearestGrowth(const UWorld& World, const FVector& From)
	{
		const APurpleDeathTarget* Nearest = nullptr;
		for (TActorIterator<APurpleDeathTarget> Target(&World); Target; ++Target)
		{
			if (Nearest == nullptr ||
				FVector::DistSquared2D(From, Target->GetActorLocation()) < FVector::DistSquared2D(From, Nearest->GetActorLocation()))
			{
				Nearest = *Target;
			}
		}
		return Nearest;
	}

	/** @return What the ray meets, in the order the weapon sees it, without what the weapon ignores. */
	TArray<FHitResult> TraceLikeWeapon(const UWorld& World, const UWeaponStateFlameThrower& Weapon, const FVector& Start,
	                                   const FVector& End)
	{
		FCollisionQueryParams Params(FName(TEXT("WarsawFlameLog")), false, Weapon.GetWeaponMeshComponent()->GetOwner());
		const ECollisionChannel Channel = FRTSPlayerCollision::GetWeaponTraceChannel(Weapon.GetOwningPlayer());
		TArray<FHitResult> Hits;
		for (int32 Try = 0; Try < MaxIgnoredOnRay; ++Try)
		{
			Hits.Reset();
			World.LineTraceMultiByChannel(Hits, Start, End, Channel, Params);
			const FHitResult* const Ignored = Hits.FindByPredicate([&Weapon](const FHitResult& Hit)
			{
				return Weapon.GetIsActorIgnored(Hit.GetActor());
			});
			if (Ignored == nullptr)
			{
				break;
			}
			Params.AddIgnoredActor(Ignored->GetActor());
		}
		return Hits;
	}

	/** @return "<ray>=<first thing>@<metres>", with a star when the ray reaches the growth. */
	FString DescribeRay(const TCHAR* const Row, const float Yaw, const TArray<FHitResult>& Hits)
	{
		if (Hits.IsEmpty())
		{
			return FString::Printf(TEXT(" %s%+.0f=nothing"), Row, Yaw);
		}
		const bool bReachesGrowth = Hits.ContainsByPredicate([](const FHitResult& Hit)
		{
			return IsValid(Hit.GetActor()) && Hit.GetActor()->IsA<APurpleDeathTarget>();
		});
		return FString::Printf(TEXT(" %s%+.0f=%s@%.1f%s"), Row, Yaw, *GetNameSafe(Hits[0].GetActor()), Hits[0].Distance / 100.f,
		                       bReachesGrowth ? TEXT("*") : TEXT(""));
	}

	FString DescribeRays(const UWorld& World, const UWeaponStateFlameThrower& Weapon, const FVector& Muzzle, const FVector& Forward)
	{
		using DeveloperSettings::GameBalance::Weapons::FlameWeapons::FlameConeAngleUnit;
		TArray<float> Yaws = {0.f};
		const int32 Cone = Weapon.GetFlameSettings().ConeAngleMlt;
		if (Cone > 1)
		{
			Yaws.Append({-FlameConeAngleUnit, FlameConeAngleUnit});
		}
		if (Cone > 2)
		{
			Yaws.Append({-1.5f * FlameConeAngleUnit, 1.5f * FlameConeAngleUnit});
		}
		const float Range = Weapon.GetRawWeaponData().Range;
		FString Text;
		for (const float Yaw : Yaws)
		{
			const FVector Along = FRotator(0.f, Forward.Rotation().Yaw + Yaw, 0.f).Vector();
			const float Reach = Range / FMath::Max(FVector::DotProduct(Along, Forward), KINDA_SMALL_NUMBER);
			const FVector End = Muzzle + Along * Reach;
			Text += DescribeRay(TEXT("level"), Yaw, TraceLikeWeapon(World, Weapon, Muzzle, End));
			Text += DescribeRay(TEXT("low"), Yaw, TraceLikeWeapon(World, Weapon, Muzzle, End - FVector(0.f, 0.f, Range * RaySink)));
		}
		return Text;
	}

	float GetHeightAboveGround(const UWorld& World, const FVector& Location)
	{
		FHitResult Ground;
		const FCollisionObjectQueryParams StaticOnly(ECC_WorldStatic);
		return World.LineTraceSingleByObjectType(Ground, Location, Location - FVector(0.f, 0.f, GroundProbeCm), StaticOnly)
			? Ground.Distance : -1.f;
	}

	/** @return How the soldier who carries the weapon stands: his turn away from the growth, and whether his bones move. */
	FString DescribeSoldier(const UMeshComponent& WeaponMesh, const FVector& Growth)
	{
		const AActor* const Carrier = WeaponMesh.GetOwner();
		const ASquadUnit* const Soldier = Carrier ? Cast<ASquadUnit>(Carrier->GetAttachParentActor()) : nullptr;
		if (not IsValid(Soldier) || not IsValid(Soldier->GetMesh()))
		{
			return TEXT("body=none");
		}
		const FVector ToGrowth = Growth - Soldier->GetActorLocation();
		return FString::Printf(TEXT("body=%s bodyoff=%.1f drawn=%d bones=%d"), *Soldier->GetName(),
		                       FMath::FindDeltaAngleDegrees(ToGrowth.Rotation().Yaw, Soldier->GetActorRotation().Yaw),
		                       Soldier->GetMesh()->bRecentlyRendered ? 1 : 0,
		                       static_cast<int32>(Soldier->GetMesh()->VisibilityBasedAnimTickOption));
	}

	void LogRays(const UWorld& World, const FFlamer& Flamer)
	{
		const UWeaponStateFlameThrower* const Weapon = Flamer.Weapon.Get();
		const UMeshComponent* const Mesh = Weapon->GetWeaponMeshComponent();
		if (not IsValid(Mesh))
		{
			return;
		}
		const FVector Muzzle = Mesh->GetSocketLocation(Weapon->GetWeaponSocket());
		const FVector Forward = Mesh->GetSocketQuaternion(Weapon->GetWeaponSocket()).GetForwardVector();
		const APurpleDeathTarget* const Growth = FindNearestGrowth(World, Muzzle);
		if (not IsValid(Growth))
		{
			return;
		}
		const FVector ToGrowth = Growth->GetActorLocation() - Muzzle;
		const float YawOff = FMath::FindDeltaAngleDegrees(ToGrowth.Rotation().Yaw, Forward.Rotation().Yaw);
		const FBox Box = Growth->GetComponentsBoundingBox();
		const float EdgeCm = FMath::Sqrt(FBox2D(FVector2D(Box.Min), FVector2D(Box.Max)).ComputeSquaredDistanceToPoint(FVector2D(Muzzle)));
		UE_LOG(LogWarsawDeathFlame, Display,
		       TEXT("WAR_FLAME %.2f %s burst=%d cooldown=%.2f centre=%.1f edge=%.1f muzzle=%.0f box=%.0f..%.0f yawoff=%.1f pitch=%.1f range=%.0f target=%s %s rays:%s"),
		       World.GetTimeSeconds(), *GetNameSafe(Mesh->GetOwner()), Flamer.Bursts, Weapon->GetRawWeaponData().BaseCooldown, ToGrowth.Size2D() / 100.f, EdgeCm / 100.f,
		       GetHeightAboveGround(World, Muzzle), Box.Min.Z - Muzzle.Z, Box.Max.Z - Muzzle.Z, YawOff, Forward.Rotation().Pitch,
		       Weapon->GetRawWeaponData().Range, *GetNameSafe(Weapon->GetCurrentTargetActor()),
		       *DescribeSoldier(*Mesh, Growth->GetActorLocation()), *DescribeRays(World, *Weapon, Muzzle, Forward));
	}

	void FindFlamers(const UWorld& World)
	{
		for (TObjectIterator<UWeaponStateFlameThrower> Weapon; Weapon; ++Weapon)
		{
			const UMeshComponent* const Mesh = Weapon->GetWeaponMeshComponent();
			const bool bKnown = Flamers.ContainsByPredicate([&](const FFlamer& Flamer) { return Flamer.Weapon.Get() == *Weapon; });
			if (bKnown || not IsValid(Mesh) || Mesh->GetWorld() != &World || Weapon->GetOwningPlayer() != RTSPlayers::HumanPlayer)
			{
				continue;
			}
			FFlamer& Flamer = Flamers.AddDefaulted_GetRef();
			Flamer.Weapon = *Weapon;
			Flamer.LastMagazine = Weapon->GetCurrentMagCapacity();
		}
	}

	void Follow(const UWorld& World, FFlamer& Flamer)
	{
		using DeveloperSettings::GameBalance::Weapons::FlameWeapons::FlameIterationTime;
		const double Now = World.GetTimeSeconds();
		const int32 Magazine = Flamer.Weapon->GetCurrentMagCapacity();
		if (not IsValid(Flamer.Weapon->GetWeaponMeshComponent()))
		{
			return;
		}
		if (Magazine < Flamer.LastMagazine)
		{
			// The weapon starts its schedule anew with every burst, so rays still due from the last one are never sent.
			if (not Flamer.DueTimes.IsEmpty())
			{
				UE_LOG(LogWarsawDeathFlame, Display, TEXT("WAR_FLAME_LOST %.2f %s burst=%d fans=%d late=%.2f"), Now,
				       *GetNameSafe(Flamer.Weapon->GetWeaponMeshComponent()->GetOwner()), Flamer.Bursts, Flamer.DueTimes.Num(),
				       Flamer.DueTimes[0] - Now);
			}
			Flamer.DueTimes.Reset();
			++Flamer.Bursts;
			for (int32 Part = 1; Part <= FMath::Clamp(Flamer.Weapon->GetFlameSettings().FlameIterations, 1, 10); ++Part)
			{
				Flamer.DueTimes.Add(Now + Part * FlameIterationTime);
			}
		}
		Flamer.LastMagazine = Magazine;
		if (not Flamer.DueTimes.IsEmpty() && Now >= Flamer.DueTimes[0])
		{
			Flamer.DueTimes.RemoveAt(0);
			LogRays(World, Flamer);
		}
	}

	/** @return Heat of the growth, read through reflection: the health component keeps it to itself. */
	const FHealthComp_FireThresholdState* FindHeat(const APurpleDeathTarget& Growth)
	{
		const UHealthComponent* const Health = Growth.FindComponentByClass<UHealthComponent>();
		const FStructProperty* const Property = FindFProperty<FStructProperty>(UHealthComponent::StaticClass(), TEXT("M_FireThresholdState"));
		return IsValid(Health) && Property ? Property->ContainerPtrToValuePtr<FHealthComp_FireThresholdState>(Health) : nullptr;
	}

	void LogHeat(const UWorld& World)
	{
		for (TActorIterator<APurpleDeathTarget> Growth(&World); Growth; ++Growth)
		{
			const FHealthComp_FireThresholdState* const Heat = FindHeat(**Growth);
			if (Heat == nullptr)
			{
				continue;
			}
			float& Before = LastHeat.FindOrAdd(*Growth);
			if (Heat->CurrentFireThreshold > Before + KINDA_SMALL_NUMBER)
			{
				UE_LOG(LogWarsawDeathFlame, Display, TEXT("WAR_HEAT %.2f %s heat %.0f -> %.0f of %.0f health %.2f"), World.GetTimeSeconds(),
				       *Growth->GetName(), Before, Heat->CurrentFireThreshold, Heat->MaxFireThreshold, Growth->GetHealthShare());
			}
			Before = Heat->CurrentFireThreshold;
		}
	}

	void AfterTick(UWorld* World, ELevelTick, float)
	{
		if (not IsValid(World) || not World->IsGameWorld())
		{
			return;
		}
		LogHeat(*World);
		FindFlamers(*World);
		Flamers.RemoveAll([](const FFlamer& Flamer) { return not Flamer.Weapon.IsValid(); });
		for (FFlamer& Flamer : Flamers)
		{
			Follow(*World, Flamer);
		}
	}

	FAutoConsoleCommand Rays(
		TEXT("WAR.Death.FlameRays"), TEXT("Logs from now on what every ray of player 1's flamethrowers meets."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			FWorldDelegates::OnWorldPostActorTick.Remove(TickHandle);
			TickHandle = FWorldDelegates::OnWorldPostActorTick.AddStatic(&AfterTick);
		}));

	FAutoConsoleCommandWithWorldAndArgs Bones(
		TEXT("WAR.Death.MoveBones"), TEXT("Test only: soldiers of player 1 who stand now move their bones even when nobody draws them."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			for (TActorIterator<ASquadUnit> Soldier(World); Soldier; ++Soldier)
			{
				if (IsValid(Soldier->GetMesh()) && FRTSPlayers::GetOwningPlayerOfActor(*Soldier) == RTSPlayers::HumanPlayer)
				{
					Soldier->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
				}
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs Factor(
		TEXT("WAR.Death.FlameFactor"), TEXT("<n>: flame damage counts n times against the growth that stands now (until the next bloom)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.IsEmpty() || not IsValid(World))
			{
				return;
			}
			for (TActorIterator<APurpleDeathTarget> Target(World); Target; ++Target)
			{
				Target->SetFlameDamageMultiplier(FCString::Atof(*Args[0]));
			}
		}));
}

#endif
