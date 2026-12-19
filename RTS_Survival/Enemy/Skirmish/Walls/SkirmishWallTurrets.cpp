#include "SkirmishWallComponent.h"
#include "RTS_Survival/Game/Coop/Enemy/Policy/CoopEnemyPolicy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Enemy/Skirmish/Difficulty/SkirmishDifficultyBonusComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishBaseDefenseComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/SellMode/RTSSellRules.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"

DEFINE_LOG_CATEGORY_STATIC(LogWallTurrets, Log, All);

FSkirmishWallTurretSettings::FSkirmishWallTurretSettings()
{
	FootingMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube")));
	FootingMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/RTS_Survival/Blueprints/Environment/OderWarthe/Kit/Materials/MI_OW_ConcreteDark.MI_OW_ConcreteDark")));
	const auto Add = [this](const TCHAR* Asset, int32 Units, float Seconds, float Weight, int32 Buildings, float Scale)
	{
		auto& Option = Options.AddDefaulted_GetRef();
		const FString Path = FString(TEXT("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/")) + Asset;
		Option.TurretClass = TSoftClassPtr<AStandaloneTurret>(FSoftObjectPath(Path));
		Option.CostUnits = Units;
		Option.BuildSeconds = Seconds;
		Option.Weight = Weight;
		Option.MinimumBuildings = Buildings;
		Option.Scale = Scale;
	};
	Add(TEXT("RusAutoTurret/BP_StandaloneTurret_RusAuto.BP_StandaloneTurret_RusAuto_C"), 8, 10.f, 4.f, 2, .42f);
	Add(TEXT("RusBallTurret/BP_StandaloneTurret_RusBall.BP_StandaloneTurret_RusBall_C"), 12, 14.f, 3.f, 4, .36f);
	Add(TEXT("RusBallTurret/BP_StandaloneTurret_RusBall_50MM.BP_StandaloneTurret_RusBall_50MM_C"), 16, 18.f, 2.f, 6, .36f);
	auto& Flame = Options.AddDefaulted_GetRef();
	Flame.TurretClass = TSoftClassPtr<AStandaloneTurret>(FSoftObjectPath(TEXT("/Script/RTS_Survival.SovietFlameTurret")));
	Flame.CostUnits = 10;
	Flame.BuildSeconds = 12.f;
	Flame.Weight = 3.f;
	Flame.MinimumBuildings = 3;
	Flame.Scale = 1.f;

	auto& Shrapnel = Options.AddDefaulted_GetRef();
	Shrapnel.TurretClass = TSoftClassPtr<AStandaloneTurret>(FSoftObjectPath(TEXT("/Script/RTS_Survival.SovietShrapnelTurret")));
	Shrapnel.CostUnits = 14;
	Shrapnel.BuildSeconds = 16.f;
	Shrapnel.Weight = 2.f;
	Shrapnel.MinimumBuildings = 5;
	Shrapnel.Scale = 1.f;

	// Wall gun platforms, five designs (Docs/EnemyAI/SkirmishAI.md "Wall gun platforms"). Placeholder costs.
	for (const TCHAR* Design : {TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D"), TEXT("E")})
	{
		auto& Platform = Platforms.AddDefaulted_GetRef();
		const FString Name = FString(TEXT("Rus_BXP_WallPlatform_")) + Design;
		Platform.PlatformClass = TSoftClassPtr<ABuildingExpansion>(FSoftObjectPath(
			TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusWallPlatform/") + Name + TEXT(".") + Name + TEXT("_C")));
	}
}

namespace
{
	int32 PiecesPerTurret(const ASkirmishEnemyController& Controller, const FSkirmishWallTurretSettings& Settings)
	{
		const auto* Bonus = Controller.FindComponentByClass<USkirmishDifficultyBonusComponent>();
		const auto Difficulty = IsValid(Bonus) && Bonus->GetIsBonusApplied()
			? Bonus->GetAppliedDifficulty() : ERTSGameDifficulty::Normal;
		switch (Difficulty)
		{
		case ERTSGameDifficulty::NewToRTS:
			return Settings.NewToRTSPiecesPerTurret;
		case ERTSGameDifficulty::Hard:
			return Settings.HardPiecesPerTurret;
		case ERTSGameDifficulty::Brutal:
			return Settings.BrutalPiecesPerTurret;
		case ERTSGameDifficulty::Ironman:
			return Settings.IronmanPiecesPerTurret;
		default:
			return Settings.NormalPiecesPerTurret;
		}
	}

	bool IsMountable(const ESkirmishWallPiece Kind, const FSkirmishWallTurretSettings& Settings)
	{
		return Kind == ESkirmishWallPiece::Straight || Kind == ESkirmishWallPiece::Corner
			|| (Kind == ESkirmishWallPiece::FlagStraight && Settings.bAllowFlagStraights);
	}

	// The rail and wire are above the deck. A solid footing carries the base down to the deck.
	void AddTurretFooting(FSkirmishWallMount& Mount, const FSkirmishWallTurretSettings& Settings)
	{
		if (Mount.Footing.IsValid() || not Mount.Anchor.IsValid())
		{
			return;
		}
		auto* Mesh = Settings.FootingMesh.LoadSynchronous();
		auto* Material = Settings.FootingMaterial.LoadSynchronous();
		if (not IsValid(Mesh) || not IsValid(Material))
		{
			return;
		}
		auto* Footing = NewObject<UStaticMeshComponent>(Mount.Anchor->GetOwner());
		Footing->SetupAttachment(Mount.Anchor.Get());
		Footing->SetStaticMesh(Mesh);
		Footing->SetMaterial(0, Material);
		Footing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Footing->SetCanEverAffectNavigation(false);
		constexpr double Height = 85.;
		constexpr double Width = 140.;
		constexpr double CubeSize = 100.;
		Footing->SetRelativeScale3D(FVector(Width, Width, Height) / CubeSize);
		Footing->SetRelativeLocation(FVector(0., 0., -Height * .5));
		Footing->RegisterComponent();
		Mount.Footing = Footing;
	}

	bool LostHealth(AActor& Actor, float& Previous)
	{
		const auto* Health = Actor.FindComponentByClass<UHealthComponent>();
		if (not IsValid(Health))
		{
			return false;
		}
		const float Current = Health->GetCurrentHealth();
		const bool bDamaged = Previous > Current;
		Previous = Current;
		return bDamaged;
	}

	bool IsLiveTurret(const FSkirmishWallMount& Mount)
	{
		return (Mount.Turret.IsValid() && Mount.Turret->IsUnitAlive())
			|| (Mount.Platform.IsValid() && Mount.Platform->IsUnitAlive());
	}

	// The turret or the wall gun platform standing on the mount.
	AActor* GetMountedActor(const FSkirmishWallMount& Mount)
	{
		return Mount.Turret.IsValid() ? static_cast<AActor*>(Mount.Turret.Get()) : Mount.Platform.Get();
	}

	int32 ScoreMount(const FSkirmishWallRingState& Ring, const FSkirmishWallPieceState& Piece,
	                 const FSkirmishWallTurretSettings& Settings, const float Now)
	{
		const auto& Plan = Piece.Plan;
		int32 Score = Plan.Side == Ring.Ring.FrontSide ? Settings.FrontScore : 0;
		Score += Plan.Kind == ESkirmishWallPiece::Corner ? Settings.CornerScore : 0;
		const float* Attack = Ring.LastAttack.Find(Plan.Side);
		Score += Attack && Now - *Attack < Settings.ThreatMemorySeconds ? Settings.RecentAttackScore : 0;
		for (const auto& Other : Ring.Pieces)
		{
			if (Other.Status != ESkirmishWallPieceStatus::Standing)
			{
				continue;
			}
			if (IsLiveTurret(Other.Mount) && FVector::Dist2D(Piece.Mount.Anchor->GetComponentLocation(),
				GetMountedActor(Other.Mount)->GetActorLocation()) < Settings.NearbyDistance)
			{
				Score -= Settings.NearbyPenalty;
			}
			constexpr double JointTolerance = 2.;
			if (Plan.InnerStart.Equals(Other.Plan.InnerEnd, JointTolerance) || Plan.InnerEnd.Equals(Other.Plan.InnerStart, JointTolerance))
			{
				Score += Other.Plan.Kind == ESkirmishWallPiece::GiantGate ? Settings.GiantGateScore : 0;
				Score += Other.Plan.Kind == ESkirmishWallPiece::Gate ? Settings.GateScore : 0;
			}
		}
		return Score;
	}
}

void USkirmishWallComponent::UpdateMount(FSkirmishWallRingState& Ring, FSkirmishWallPieceState& Piece, const float Now)
{
	AActor* Wall = Piece.Actor.Get();
	if (Piece.Status != ESkirmishWallPieceStatus::Standing || not IsValid(Wall))
	{
		return;
	}
	auto& Mount = Piece.Mount;
	if (LostHealth(*Wall, Mount.LastWallHealth))
	{
		Ring.LastAttack.Add(Piece.Plan.Side, Now);
	}
	if (not IsMountable(Piece.Plan.Kind, M_Turrets))
	{
		return;
	}
	if (not Mount.Anchor.IsValid())
	{
		auto* Anchor = NewObject<USceneComponent>(Wall, MakeUniqueObjectName(Wall, USceneComponent::StaticClass(), TEXT("TurretMount")));
		Anchor->SetupAttachment(Wall->GetRootComponent());
		Anchor->SetRelativeLocation(Piece.Plan.Kind == ESkirmishWallPiece::Corner ? M_Turrets.CornerMount : M_Turrets.StraightMount);
		Anchor->RegisterComponent();
		Mount.Anchor = Anchor;
	}
	if (not Mount.bInstalled)
	{
		return;
	}
	if (IsLiveTurret(Mount))
	{
		if (LostHealth(*GetMountedActor(Mount), Mount.LastTurretHealth))
		{
			Ring.LastAttack.Add(Piece.Plan.Side, Now);
		}
		return;
	}
	++M_Stats.TurretsLost;
	Ring.LastAttack.Add(Piece.Plan.Side, Now);
	const auto Anchor = Mount.Anchor;
	const auto Footing = Mount.Footing;
	Mount = {};
	Mount.Anchor = Anchor;
	Mount.Footing = Footing;
	Mount.bReplacing = true;
	Mount.RetryTime = Now + M_Turrets.RetrySeconds;
	UE_LOG(LogWallTurrets, Log, TEXT("WALL_TURRET_LOST wall=%s retry=%.1f"), *Wall->GetName(), Mount.RetryTime);
}

void USkirmishWallComponent::RemoveMount(FSkirmishWallPieceState& Piece, UEnemyStrategicAIComponent* RefundTo)
{
	auto& Mount = Piece.Mount;
	if (Mount.Footing.IsValid())
	{
		Mount.Footing->DestroyComponent();
		Mount.Footing.Reset();
	}
	if (Mount.Option == INDEX_NONE)
	{
		// A wall lost between purchases can still have a live anchor on its wreck.
		Mount = {};
		return;
	}
	const bool bLive = IsLiveTurret(Mount);
	if (IsValid(RefundTo) && (not Mount.bInstalled || bLive))
	{
		const int32 Refund = bLive ? FMath::FloorToInt32(Mount.PaidUnits * RTSSellRules::RefundFraction) : Mount.PaidUnits;
		RefundWallUnits(RefundTo, Refund);
		++M_Stats.TurretsSold;
		UE_LOG(LogWallTurrets, Log, TEXT("WALL_TURRET_SOLD wall=%s refund=%d"), *GetNameSafe(Piece.Actor.Get()), Refund);
	}
	else if (Mount.bInstalled)
	{
		++M_Stats.TurretsLost;
	}
	if (Mount.Turret.IsValid() && Mount.Turret->IsUnitAlive())
	{
		Mount.Turret->RemoveWallTurret();
	}
	RemovePlatform(Mount, IsValid(RefundTo));
	Mount = {};
}

bool USkirmishWallComponent::InstallTurret(FSkirmishWallPieceState& Piece, const int32 Player)
{
	auto& Mount = Piece.Mount;
	auto* Wall = Cast<ABuildingExpansion>(Piece.Actor.Get());
	if (not IsValid(Wall) || not Mount.Anchor.IsValid() || not M_Turrets.Options.IsValidIndex(Mount.Option))
	{
		return false;
	}
	const auto& Option = M_Turrets.Options[Mount.Option];
	UClass* Class = Option.TurretClass.LoadSynchronous();
	if (not IsValid(Class))
	{
		return false;
	}
	FTransform Site = Mount.Anchor->GetComponentTransform();
	if (FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->AllowSite(Site.GetLocation(),INDEX_NONE))
	{
		return false;
	}
	Site.SetScale3D(FVector(Option.Scale));
	auto* Turret = Cast<AStandaloneTurret>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), Class,
		Site, static_cast<uint8>(Player), ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [Wall](AActor& Actor)
		{
			CastChecked<AStandaloneTurret>(&Actor)->SetWallSupport(*Wall);
		}));
	if (not IsValid(Turret))
	{
		return false;
	}
	if (FRTSPlayers::GetOwningPlayerOfActor(Turret) != Player ||
		not Turret->AttachToComponent(Mount.Anchor.Get(), FAttachmentTransformRules::KeepWorldTransform))
	{
		Turret->Destroy();
		return false;
	}
	AddTurretFooting(Mount, M_Turrets);
	if (not FRTSNetRole::GetIsConnectedClient(*Turret))
	{
		Turret->SetAutoEngageTargets(false);
	}
	if (FCoopEnemyPolicy::AppliesTo(this))
	{
		FCoopEnemyPolicy::Active->RecordMount(*Turret);
	}
	Mount.Turret = Turret;
	Mount.bInstalled = true;
	Mount.bReplacing = false;
	LostHealth(*Turret, Mount.LastTurretHealth);
	++M_Stats.TurretsInstalled;
	UE_LOG(LogWallTurrets, Log, TEXT("WALL_TURRET_DONE player=%d wall=%s actor=%s health=%.1f at=%s scale=%s"),
		Player, *Wall->GetName(), *Turret->GetName(), Mount.LastTurretHealth, *Turret->GetActorLocation().ToString(),
		*Turret->GetActorScale3D().ToString());
	return true;
}

FSkirmishWallPieceState* USkirmishWallComponent::FindMount(FSkirmishWallRingState& Ring, const int32 Density, const float Now) const
{
	int32 Eligible = 0;
	int32 Occupied = 0;
	int32 CoolingDown = 0;
	TArray<FSkirmishWallPieceState*> Candidates;
#if RTS_WITH_MAP_TESTS
	// -SkirmishTestWallPlatforms buys platforms only, so only a mount that can carry one may be picked.
	const bool bPlatformTest = FCString::Strifind(FCommandLine::Get(), TEXT("SkirmishTestWallPlatforms")) != nullptr;
#else
	constexpr bool bPlatformTest = false;
#endif
	for (auto& Piece : Ring.Pieces)
	{
		if (Piece.Status == ESkirmishWallPieceStatus::Planned || Piece.Status == ESkirmishWallPieceStatus::Building)
		{
			return nullptr;
		}
		if (Piece.Status != ESkirmishWallPieceStatus::Standing || not Piece.Mount.Anchor.IsValid())
		{
			continue;
		}
		++Eligible;
		if (Piece.Mount.Option != INDEX_NONE)
		{
			++Occupied;
			continue;
		}
		const float* Attack = Ring.LastAttack.Find(Piece.Plan.Side);
		if (Now >= Piece.Mount.RetryTime && (not Attack || Now - *Attack >= M_Turrets.RetrySeconds)
			&& (not bPlatformTest || GetCanCarryPlatform(Piece)))
		{
			Candidates.Add(&Piece);
		}
		else if (Piece.Mount.bReplacing)
		{
			++CoolingDown;
		}
	}
	if (Density <= 0 || Occupied >= Eligible / Density)
	{
		return nullptr;
	}
	FSkirmishWallPieceState* Best = nullptr;
	int32 BestScore = MIN_int32;
	for (auto* Candidate : Candidates)
	{
		if (not Candidate->Mount.bReplacing && Occupied + CoolingDown >= Eligible / Density)
		{
			continue;
		}
		const int32 Score = ScoreMount(Ring, *Candidate, M_Turrets, Now);
		const bool bSamePriority = Best && Candidate->Mount.bReplacing == Best->Mount.bReplacing;
		if (Best == nullptr || (bSamePriority ? Score > BestScore : Candidate->Mount.bReplacing))
		{
			BestScore = Score;
			Best = Candidate;
		}
	}
	return Best;
}

void USkirmishWallComponent::TryBuyTurret(FSkirmishWallPieceState& Piece, const ASkirmishEnemyController& Controller,
                                          UEnemyStrategicAIComponent& Economy, const float Now)
{
	const auto* Defense = Controller.FindComponentByClass<USkirmishBaseDefenseComponent>();
	if (Piece.Mount.bReplacing && IsValid(Defense) && Defense->GetIsBaseUnderAttack())
	{
		return;
	}
	const auto* Construction = Controller.FindComponentByClass<USkirmishConstructionComponent>();
	const int32 FreePoints = Economy.GetBuildingPoints() - (IsValid(Construction) ? Construction->GetReservedBuildingPoints() : 0);
	const int32 Buildings = GetConstructedBuildingCount(Controller);
	float TotalWeight = 0.f;
	int32 Choice = INDEX_NONE;
#if RTS_WITH_MAP_TESTS
	FString PlatformTest;
	const bool bPlatformTest = FParse::Value(FCommandLine::Get(), TEXT("SkirmishTestWallPlatforms="), PlatformTest)
		|| FParse::Param(FCommandLine::Get(), TEXT("SkirmishTestWallPlatforms"));
#else
	const bool bPlatformTest = false;
#endif
	if (GetCanCarryPlatform(Piece))
	{
		for (int32 Index = 0; Index < M_Turrets.Platforms.Num(); ++Index)
		{
			const auto& Platform = M_Turrets.Platforms[Index];
#if RTS_WITH_MAP_TESTS
			// -SkirmishTestWallPlatforms=C: only design C (a letter list, e.g. =ACE).
			if (not PlatformTest.IsEmpty() && not PlatformTest.Contains(
				Platform.PlatformClass.ToSoftObjectPath().GetAssetName().Right(1)))
			{
				continue;
			}
#endif
			if (Platform.Weight <= 0.f || Platform.PlatformClass.IsNull() || Platform.CostUnits <= 0 ||
				(not bPlatformTest && Buildings < Platform.MinimumBuildings) ||
				FreePoints < GetPointsNeededFor(Platform.CostUnits))
			{
				continue;
			}
			TotalWeight += Platform.Weight;
			if (Choice == INDEX_NONE || FMath::FRand() * TotalWeight < Platform.Weight)
			{
				Choice = M_Turrets.Options.Num() + Index;
			}
		}
	}
	for (int32 Index = 0; Index < M_Turrets.Options.Num() && not bPlatformTest; ++Index)
	{
		const auto& Option = M_Turrets.Options[Index];
#if RTS_WITH_MAP_TESTS
		if (FParse::Param(FCommandLine::Get(), TEXT("SkirmishTestFlameTurrets")) &&
			Option.TurretClass.ToSoftObjectPath().GetAssetName() != TEXT("SovietFlameTurret"))
		{
			continue;
		}
#endif
		if (Option.Weight <= 0.f || Option.TurretClass.IsNull() || Option.CostUnits <= 0 || Option.Scale <= 0.f ||
			Buildings < Option.MinimumBuildings || FreePoints < GetPointsNeededFor(Option.CostUnits))
		{
			continue;
		}
		TotalWeight += Option.Weight;
		if (Choice == INDEX_NONE || FMath::FRand() * TotalWeight < Option.Weight)
		{
			Choice = Index;
		}
	}
	if (Choice == INDEX_NONE)
	{
		return;
	}
	if (const FSkirmishWallPlatformOption* Platform = GetPlatformOption(Choice))
	{
		if (BuyPlatform(Piece, Choice, Controller.GetControlledPlayer(), Economy, Now))
		{
			UE_LOG(LogWallTurrets, Log, TEXT("WALL_TURRET_START wall=%s option=%d platform=%s buildings=%d units=%d free=%d ready=%.1f"),
				*GetNameSafe(Piece.Actor.Get()), Choice, *GetNameSafe(Piece.Mount.Platform.Get()), Buildings,
				Platform->CostUnits, FreePoints, Piece.Mount.ReadyTime);
		}
		return;
	}
	const auto& Option = M_Turrets.Options[Choice];
	if ((FCoopEnemyPolicy::AppliesTo(this) && not FCoopEnemyPolicy::Active->AllowSite(FVector(Piece.Plan.Pivot,GetOwner()->GetActorLocation().Z),INDEX_NONE))
		|| not TrySpendWallUnits(Economy, Option.CostUnits))
	{
		return;
	}
	Piece.Mount.Option = Choice;
	Piece.Mount.PaidUnits = Option.CostUnits;
	Piece.Mount.ReadyTime = Now + Option.BuildSeconds;
	++M_Stats.TurretsStarted;
	UE_LOG(LogWallTurrets, Log, TEXT("WALL_TURRET_START wall=%s option=%d buildings=%d units=%d free=%d ready=%.1f"),
		*GetNameSafe(Piece.Actor.Get()), Choice, Buildings, Option.CostUnits, FreePoints, Piece.Mount.ReadyTime);
}

void USkirmishWallComponent::UpdateTurrets(const ASkirmishEnemyController& Controller, UEnemyStrategicAIComponent& Economy,
                                           const float Now)
{
	const auto Rings = GetAllRings();
	bool bBusy = false;
	for (auto* Ring : Rings)
	{
		for (auto& Piece : Ring->Pieces)
		{
			UpdateMount(*Ring, Piece, Now);
			auto& Mount = Piece.Mount;
			if (Mount.Option == INDEX_NONE || Mount.bInstalled)
			{
				continue;
			}
			bBusy = true;
			if (GetIsPlatformOption(Mount.Option))
			{
				UpdatePlatformConstruction(Piece, Now);
				continue;
			}
			if (Now >= Mount.ReadyTime && not InstallTurret(Piece, Controller.GetControlledPlayer()))
			{
				UE_LOG(LogWallTurrets, Warning, TEXT("WALL_TURRET_FAILED wall=%s"), *GetNameSafe(Piece.Actor.Get()));
				RefundWallUnits(&Economy, Mount.PaidUnits);
				Mount.Option = INDEX_NONE;
				Mount.PaidUnits = 0;
				Mount.RetryTime = Now + M_Turrets.RetrySeconds;
			}
		}
	}
	if (bBusy)
	{
		return;
	}
	const int32 Density = PiecesPerTurret(Controller, M_Turrets);
	for (auto* Ring : Rings)
	{
		if (auto* Piece = FindMount(*Ring, Density, Now))
		{
			TryBuyTurret(*Piece, Controller, Economy, Now);
			return;
		}
	}
	TryUpgradeToPlatform(Rings, Controller, Economy, Now);
}

bool USkirmishWallComponent::BuyPlatform(FSkirmishWallPieceState& Piece, const int32 Choice, const int32 Player,
                                         UEnemyStrategicAIComponent& Economy, const float Now)
{
	const FSkirmishWallPlatformOption* Platform = GetPlatformOption(Choice);
	if (Platform == nullptr || not TrySpendWallUnits(Economy, Platform->CostUnits))
	{
		return false;
	}
	Piece.Mount.Option = Choice;
	Piece.Mount.PaidUnits = Platform->CostUnits;
	Piece.Mount.ReadyTime = Now + Platform->BuildSeconds;
	if (not StartPlatform(Piece, Player, Now))
	{
		UE_LOG(LogWallTurrets, Warning, TEXT("WALL_PLATFORM_FAILED wall=%s option=%d"), *GetNameSafe(Piece.Actor.Get()), Choice);
		RefundWallUnits(&Economy, Platform->CostUnits);
		Piece.Mount.Option = INDEX_NONE;
		Piece.Mount.PaidUnits = 0;
		Piece.Mount.RetryTime = Now + M_Turrets.RetrySeconds;
		return false;
	}
	++M_Stats.TurretsStarted;
	return true;
}

bool USkirmishWallComponent::TryUpgradeToPlatform(const TArray<FSkirmishWallRingState*>& Rings,
                                                  const ASkirmishEnemyController& Controller,
                                                  UEnemyStrategicAIComponent& Economy, const float Now)
{
	if (M_Turrets.Platforms.IsEmpty() || Now < FMath::Max(M_Turrets.UpgradeStartSeconds, M_NextPlatformUpgradeTime))
	{
		return false;
	}
#if RTS_WITH_MAP_TESTS
	// The turret and platform suites count their own purchases; an upgrade would sell what they measure.
	if (FCString::Strifind(FCommandLine::Get(), TEXT("SkirmishTestWallTurrets")) != nullptr
		|| FCString::Strifind(FCommandLine::Get(), TEXT("SkirmishTestWallPlatforms")) != nullptr)
	{
		return false;
	}
#endif
	// Looked at every few seconds, not every tick.
	constexpr float CheckSeconds = 5.f;
	M_NextPlatformUpgradeTime = Now + CheckSeconds;
	const auto* Defense = Controller.FindComponentByClass<USkirmishBaseDefenseComponent>();
	if (IsValid(Defense) && Defense->GetIsBaseUnderAttack())
	{
		return false;
	}
	int32 Platforms = 0;
	for (const auto* Ring : Rings)
	{
		for (const auto& Piece : Ring->Pieces)
		{
			Platforms += GetIsPlatformOption(Piece.Mount.Option) ? 1 : 0;
		}
	}
	if (Platforms >= M_Turrets.MaxUpgradedPlatforms)
	{
		return false;
	}
	const auto* Construction = Controller.FindComponentByClass<USkirmishConstructionComponent>();
	const int32 FreePoints = Economy.GetBuildingPoints() - (IsValid(Construction) ? Construction->GetReservedBuildingPoints() : 0);
	const int32 Buildings = GetConstructedBuildingCount(Controller);
	float TotalWeight = 0.f;
	int32 Choice = INDEX_NONE;
	for (int32 Index = 0; Index < M_Turrets.Platforms.Num(); ++Index)
	{
		const auto& Platform = M_Turrets.Platforms[Index];
		// The sold turret's refund is left out: the platform is bought from points already spare.
		if (Platform.Weight <= 0.f || Platform.PlatformClass.IsNull() || Platform.CostUnits <= 0 ||
			Buildings < Platform.MinimumBuildings ||
			FreePoints < GetPointsNeededFor(Platform.CostUnits) + M_Turrets.UpgradeSparePoints)
		{
			continue;
		}
		TotalWeight += Platform.Weight;
		if (Choice == INDEX_NONE || FMath::FRand() * TotalWeight < Platform.Weight)
		{
			Choice = M_Turrets.Options.Num() + Index;
		}
	}
	if (Choice == INDEX_NONE)
	{
		return false;
	}
	FSkirmishWallPieceState* Best = nullptr;
	int32 BestScore = MIN_int32;
	for (auto* Ring : Rings)
	{
		for (auto& Piece : Ring->Pieces)
		{
			const auto& Mount = Piece.Mount;
			if (Piece.Status != ESkirmishWallPieceStatus::Standing || not GetCanCarryPlatform(Piece) ||
				not Mount.Anchor.IsValid() || not Mount.bInstalled || not Mount.Turret.IsValid() ||
				not Mount.Turret->IsUnitAlive())
			{
				continue;
			}
			const float* Attack = Ring->LastAttack.Find(Piece.Plan.Side);
			if (Attack && Now - *Attack < M_Turrets.ThreatMemorySeconds)
			{
				continue;
			}
			const int32 Score = ScoreMount(*Ring, Piece, M_Turrets, Now);
			if (Best == nullptr || Score > BestScore)
			{
				Best = &Piece;
				BestScore = Score;
			}
		}
	}
	if (Best == nullptr)
	{
		return false;
	}
	const FString OldTurret = GetNameSafe(Best->Mount.Turret.Get());
	const auto Anchor = Best->Mount.Anchor;
	RemoveMount(*Best, &Economy);
	Best->Mount.Anchor = Anchor;
	M_NextPlatformUpgradeTime = Now + M_Turrets.UpgradeIntervalSeconds;
	const bool bStarted = BuyPlatform(*Best, Choice, Controller.GetControlledPlayer(), Economy, Now);
	UE_LOG(LogWallTurrets, Log, TEXT("WALL_PLATFORM_UPGRADE wall=%s sold=%s platform=%s started=%d free=%d buildings=%d standing=%d"),
		*GetNameSafe(Best->Actor.Get()), *OldTurret, *GetNameSafe(Best->Mount.Platform.Get()), bStarted ? 1 : 0, FreePoints,
		Buildings, Platforms);
	return bStarted;
}
