// Wall gun platforms: a building expansion with a 53-K, a 120 mm mortar and DShKs the skirmish AI raises on a standing
// wall straight in place of a wall turret (Rus_BXP_WallPlatform_A..E). Bought, spawned, built and lost through the
// same mount as the turrets (SkirmishWallTurrets.cpp); see Docs/EnemyAI/SkirmishAI.md "Wall gun platforms".
#include "SkirmishWallComponent.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/Player/SellMode/RTSSellTeardownFx.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogWallPlatforms, Log, All);

bool USkirmishWallComponent::GetIsPlatformOption(const int32 Option) const
{
	return GetPlatformOption(Option) != nullptr;
}

const FSkirmishWallPlatformOption* USkirmishWallComponent::GetPlatformOption(const int32 Option) const
{
	const int32 Index = Option - M_Turrets.Options.Num();
	return Option != INDEX_NONE && M_Turrets.Platforms.IsValidIndex(Index) ? &M_Turrets.Platforms[Index] : nullptr;
}

bool USkirmishWallComponent::GetCanCarryPlatform(const FSkirmishWallPieceState& Piece) const
{
	// Plain full straights only: the flag straight's banner pole stands where the deck goes; halves are too short.
	return Piece.Plan.Kind == ESkirmishWallPiece::Straight && FMath::IsNearlyEqual(Piece.Plan.Scale, 1.f, 0.01f);
}

bool USkirmishWallComponent::StartPlatform(FSkirmishWallPieceState& Piece, const int32 Player, const float Now)
{
	auto& Mount = Piece.Mount;
	auto* Wall = Cast<ABuildingExpansion>(Piece.Actor.Get());
	const FSkirmishWallPlatformOption* Option = GetPlatformOption(Mount.Option);
	if (not IsValid(Wall) || Option == nullptr)
	{
		return false;
	}
	UClass* Class = Option->PlatformClass.LoadSynchronous();
	if (not IsValid(Class))
	{
		UE_LOG(LogWallPlatforms, Warning, TEXT("WALL_PLATFORM_NO_CLASS %s"), *Option->PlatformClass.ToString());
		return false;
	}
	const FTransform WallTransform = Wall->GetActorTransform();
	const FVector Location = WallTransform.TransformPosition(M_Turrets.PlatformMount);
	const FRotator Rotation = WallTransform.Rotator();
	const FTransform Site(Rotation, Location);
	auto* Platform = Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), Class, Site,
		static_cast<uint8>(Player), ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Spawned)
		{
			if (auto* Expansion = Cast<ABuildingExpansion>(&Spawned))
			{
				Expansion->PrepareForStandaloneConstruction();
			}
		}));
	if (not IsValid(Platform))
	{
		return false;
	}
	Platform->StartFieldDefenseConstruction(Location, Rotation);
	if (Platform->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_BeingBuild ||
		FRTSPlayers::GetOwningPlayerOfActor(Platform) != Player ||
		not Platform->AttachToActor(Wall, FAttachmentTransformRules::KeepWorldTransform))
	{
		Platform->Destroy();
		return false;
	}
	Mount.Platform = Platform;
	Mount.StartTime = Now;
	++M_Stats.PlatformsStarted;
	UE_LOG(LogWallPlatforms, Log, TEXT("WALL_PLATFORM_START player=%d wall=%s platform=%s at=%s yaw=%.1f seconds=%.1f"),
		Player, *Wall->GetName(), *Platform->GetName(), *Location.ToCompactString(), Rotation.Yaw,
		Mount.ReadyTime - Now);
	return true;
}

void USkirmishWallComponent::UpdatePlatformConstruction(FSkirmishWallPieceState& Piece, const float Now)
{
	auto& Mount = Piece.Mount;
	ABuildingExpansion* Platform = Mount.Platform.Get();
	if (not IsValid(Platform) || not Platform->IsUnitAlive())
	{
		// Shot down while it went up: lost, tried again later like a lost turret.
		++M_Stats.TurretsLost;
		UE_LOG(LogWallPlatforms, Log, TEXT("WALL_PLATFORM_LOST_IN_BUILD wall=%s"), *GetNameSafe(Piece.Actor.Get()));
		const auto Anchor = Mount.Anchor;
		Mount = {};
		Mount.Anchor = Anchor;
		Mount.bReplacing = true;
		Mount.RetryTime = Now + M_Turrets.RetrySeconds;
		return;
	}
	const float Duration = FMath::Max(Mount.ReadyTime - Mount.StartTime, KINDA_SMALL_NUMBER);
	const float Elapsed = Now - Mount.StartTime;
	Platform->SyncFieldDefenseConstructionProgress(Duration, FMath::Min(Elapsed, Duration), false);
	if (Elapsed < Duration)
	{
		return;
	}
	Platform->FinishFieldDefenseConstruction();
	Mount.bInstalled = true;
	Mount.bReplacing = false;
	Mount.LastTurretHealth = 0.f;
	++M_Stats.TurretsInstalled;
	++M_Stats.PlatformsBuilt;
	UE_LOG(LogWallPlatforms, Log, TEXT("WALL_PLATFORM_DONE wall=%s platform=%s status=%d"),
		*GetNameSafe(Piece.Actor.Get()), *Platform->GetName(), static_cast<int32>(Platform->GetBuildingExpansionStatus()));
}

void USkirmishWallComponent::RemovePlatform(FSkirmishWallMount& Mount, const bool bSold)
{
	ABuildingExpansion* Platform = Mount.Platform.Get();
	Mount.Platform.Reset();
	if (not IsValid(Platform) || not Platform->IsUnitAlive())
	{
		return;
	}
	if (bSold)
	{
		TArray<AActor*> Sold;
		RTSSellRules::GatherActorsSoldWithTarget(*Platform, Sold);
		RTSSellTeardownFx::PlayForAll(*Platform, Sold);
		Platform->Destroy();
		return;
	}
	// The wall under it is gone: it comes down too.
	Platform->TriggerDestroyActor(ERTSDeathType::Kinetic);
}
