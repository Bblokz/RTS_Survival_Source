#include "SkirmishBaseShowcaseSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"

#if RTS_WITH_MAP_TESTS
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PostProcessComponent.h"
#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/StandaloneTurret.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/SovietFlameTurret.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "HAL/FileManager.h"
#include "HighResScreenshot.h"
#include "Kismet/GameplayStatics.h"
#include "LandscapeProxy.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishPersonality.h"
#include "RTS_Survival/Enemy/Skirmish/Tests/SkirmishLobbyTestLaunch.h"
#include "RTS_Survival/Enemy/Skirmish/Tests/SkirmishWallShowcase.h"
#include "RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Skirmish/SkirmishMapDefinition.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace SkirmishBaseShowcase
{
	// Real seconds.
	constexpr double StartDelay = 5.0;
	constexpr double StatusInterval = 20.0;
	// After the camera jumps: streaming textures and the exposure settle before the picture.
	constexpr double ShotSettleSeconds = 2.5;
	// The picture is rendered and written on later frames: the camera stays put until then.
	constexpr double ShotWriteSeconds = 1.5;
	// Pictures are rendered at this size whatever the window is (an offscreen window keeps its own small size).
	constexpr uint32 ShotWidth = 1920;
	constexpr uint32 ShotHeight = 1080;

	constexpr float DefaultSpeed = 5.f;
	constexpr float MinSpeed = 0.25f;
	constexpr float MaxSpeed = 20.f;
	// While the pictures are taken the match all but stands still.
	constexpr float CaptureTimeDilation = 0.05f;
	// Game seconds after the match start, unless -SkirmishShowcaseTimes= says otherwise.
	const TArray<float> DefaultCheckpoints = {180.f, 360.f, 600.f, 900.f, 1200.f};

	// Teams of a match on placed controllers (the lobby sets its own): the AI players against the human.
	constexpr int32 AITeam = 1;
	constexpr int32 HumanTeam = 2;

	// Base framing.
	constexpr double BaseMargin = 2500.0;
	constexpr double MinBaseRadius = 6000.0;
	constexpr double MaxBaseRadius = 30000.0;
	constexpr double FocusHeight = 400.0;
	constexpr float FieldOfView = 60.f;
	constexpr double SidePitch = -30.0;
	constexpr double SideDistancePerRadius = 1.9;
	// The front view looks at the base from the side it faces the human, low, to read its defences.
	constexpr double FrontPitch = -16.0;
	constexpr double FrontDistancePerRadius = 1.5;
	constexpr double MapMargin = 1000.0;
	// Structures this close to the AI controller (its start) are its core base, framed by the close pictures; defences
	// further out only widen the wide top-down picture.
	constexpr double CoreRadius = 10000.0;
	// The wide picture is taken only when the outer structures reach this much further than the core.
	constexpr double WideOverCoreRatio = 1.3;
	// Map ambience that crosses every picture (beams sweeping the sky), hidden while the showcase runs unless
	// -SkirmishShowcaseHide= names others; matched on the class name.
	const TCHAR* const DefaultHiddenClasses = TEXT("DOM_Searchlight");

	/** Where a set of locations lies: its mean and the distance from it to the furthest one. */
	struct FFraming
	{
		FVector Centre = FVector::ZeroVector;
		double Radius = 0.0;
	};

	FFraming FrameLocations(const TArray<FVector>& Locations)
	{
		FFraming Framing;
		if (Locations.IsEmpty())
		{
			return Framing;
		}
		for (const FVector& Location : Locations)
		{
			Framing.Centre += Location;
		}
		Framing.Centre /= Locations.Num();
		for (const FVector& Location : Locations)
		{
			Framing.Radius = FMath::Max(Framing.Radius, FVector::Dist2D(Framing.Centre, Location));
		}
		Framing.Radius = FMath::Clamp(Framing.Radius + BaseMargin, MinBaseRadius, MaxBaseRadius);
		return Framing;
	}

	struct FSideView
	{
		const TCHAR* Name;
		// Compass direction the camera stands in, seen from the base: 0 = north (+X), 90 = east (+Y).
		double StandYaw;
	};

	const FSideView SideViews[] = {
		{TEXT("side_NE"), 45.0}, {TEXT("side_SE"), 135.0}, {TEXT("side_SW"), 225.0}, {TEXT("side_NW"), 315.0}
	};

	FString GetMapShortName(const UWorld& World)
	{
		FString MapName;
		if (FParse::Value(FCommandLine::Get(), TEXT("SkirmishShowcaseMap="), MapName))
		{
			return MapName;
		}
		return FPackageName::GetShortName(World.GetOutermost()->GetName());
	}

	ESkirmishPersonality GetPersonality()
	{
		FString Name;
		FParse::Value(FCommandLine::Get(), TEXT("SkirmishShowcasePersonality="), Name);
		const UEnum* const Enum = StaticEnum<ESkirmishPersonality>();
		const int64 Value = Enum ? Enum->GetValueByNameString(Name) : INDEX_NONE;
		return Value == INDEX_NONE ? ESkirmishPersonality::Balanced : static_cast<ESkirmishPersonality>(Value);
	}

	double GetShotAspect()
	{
		return static_cast<double>(ShotWidth) / ShotHeight;
	}

	/**
	 * @brief How high a straight-down camera stands to fit a rectangle on screen; screen up is world +X.
	 * @param HalfExtentX Half the rectangle along world X (screen height).
	 * @param HalfExtentY Half the rectangle along world Y (screen width).
	 * @return Height above the rectangle.
	 */
	double GetTopDownHeight(const double HalfExtentX, const double HalfExtentY)
	{
		const double TanHalfHorizontal = FMath::Tan(FMath::DegreesToRadians(FieldOfView * 0.5));
		const double TanHalfVertical = TanHalfHorizontal / GetShotAspect();
		return FMath::Max(HalfExtentY / TanHalfHorizontal, HalfExtentX / TanHalfVertical);
	}

	FSkirmishShowcaseShot MakeTopDownShot(const FVector& Centre, const double Radius, const int32 Player,
		const FString& FilePrefix, const TCHAR* View)
	{
		FSkirmishShowcaseShot Shot;
		Shot.View = View;
		Shot.Player = Player;
		Shot.FieldOfView = FieldOfView;
		Shot.CameraLocation = Centre + FVector(0.0, 0.0, GetTopDownHeight(Radius, Radius));
		Shot.CameraRotation = FRotator(-90.0, 0.0, 0.0);
		Shot.FileName = FString::Printf(TEXT("%s_%s.png"), *FilePrefix, View);
		return Shot;
	}

	/**
	 * @brief A picture of the base from one side.
	 * @param StandYaw Compass direction the camera stands in, seen from the base centre.
	 * @param Pitch Camera pitch (negative looks down).
	 * @param DistancePerRadius Camera distance from the focus, in base radii.
	 */
	FSkirmishShowcaseShot MakeAroundShot(const FVector& Centre, const double Radius, const int32 Player,
		const FString& FilePrefix, const TCHAR* View, const double StandYaw, const double Pitch,
		const double DistancePerRadius)
	{
		const FVector Focus = Centre + FVector(0.0, 0.0, FocusHeight);
		FSkirmishShowcaseShot Shot;
		Shot.View = View;
		Shot.Player = Player;
		Shot.FieldOfView = FieldOfView;
		Shot.CameraRotation = FRotator(Pitch, StandYaw + 180.0, 0.0);
		Shot.CameraLocation = Focus - Shot.CameraRotation.Vector() * Radius * DistancePerRadius;
		Shot.FileName = FString::Printf(TEXT("%s_%s.png"), *FilePrefix, View);
		return Shot;
	}

	/** The HQ of a rail base from its door side and one of its platforms, from as far as a player can zoom out. */
	void AddRailShots(const int32 Player, const FString& FilePrefix, const UWorld* World,
		TArray<FSkirmishShowcaseShot>& OutShots)
	{
		constexpr double GameDistance = 4800.0;
		constexpr double DoorDistance = 3600.0;
		constexpr double DoorPitch = -24.0;
		const AShieldRailBase* const Base = AShieldRailBase::FindForPlayer(World, Player);
		const FShieldRailPlatform* const HQ = IsValid(Base) ? Base->GetState().FindHQ() : nullptr;
		if (HQ == nullptr)
		{
			return;
		}
		const FVector Centre(HQ->Region.Centre, HQ->TopHeight);
		const double Yaw = HQ->Region.YawDegrees;
		OutShots.Add(MakeAroundShot(Centre, GameDistance, Player, FilePrefix, TEXT("rail_hq"), Yaw + 35.0, SidePitch, 1.0));
		OutShots.Add(MakeAroundShot(Centre, DoorDistance, Player, FilePrefix, TEXT("rail_door"), Yaw - 25.0, DoorPitch, 1.0));
		const TArray<FShieldRailPlatform>& Platforms = Base->GetState().GetPlatforms();
		if (Platforms.Num() > 1)
		{
			const FVector Plate(Platforms[1].Region.Centre, Platforms[1].TopHeight);
			OutShots.Add(MakeAroundShot(Plate, GameDistance, Player, FilePrefix, TEXT("rail_plate"),
			                            Platforms[1].Region.YawDegrees + 45.0, SidePitch, 1.0));
		}
	}

	bool GetIsStanding(const EBuildingExpansionStatus Status)
	{
		return Status == EBuildingExpansionStatus::BXS_BeingBuild || Status == EBuildingExpansionStatus::BXS_Built
			|| Status == EBuildingExpansionStatus::BXS_BeingPackedUp;
	}

	TSharedPtr<FJsonValue> MakeVectorJson(const FVector& Vector)
	{
		return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{
			MakeShared<FJsonValueNumber>(FMath::RoundToDouble(Vector.X)),
			MakeShared<FJsonValueNumber>(FMath::RoundToDouble(Vector.Y)),
			MakeShared<FJsonValueNumber>(FMath::RoundToDouble(Vector.Z))
		});
	}

	TSharedPtr<FJsonValue> MakeStructureJson(const AActor& Actor, const FString& Kind, const FString& Status)
	{
		const TSharedPtr<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("name"), Actor.GetName());
		Entry->SetStringField(TEXT("class"), Actor.GetClass()->GetName());
		Entry->SetStringField(TEXT("kind"), Kind);
		Entry->SetStringField(TEXT("status"), Status);
		Entry->SetField(TEXT("at"), MakeVectorJson(Actor.GetActorLocation()));
		Entry->SetNumberField(TEXT("yaw"), FMath::RoundToDouble(Actor.GetActorRotation().Yaw));
		return MakeShared<FJsonValueObject>(Entry);
	}
}
#endif

bool USkirmishBaseShowcaseSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishBaseShowcase"));
#else
	return false;
#endif
}

TStatId USkirmishBaseShowcaseSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishBaseShowcaseSubsystem, STATGROUP_Tickables);
}

void USkirmishBaseShowcaseSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace SkirmishBaseShowcase;
	if (bM_Finished)
	{
		return;
	}
	const double RealNow = FPlatformTime::Seconds();
	if (M_FirstTick == 0.0)
	{
		M_FirstTick = RealNow;
	}
	if (RealNow - M_FirstTick < StartDelay)
	{
		return;
	}
	if (not bM_Started)
	{
		if (PrepareMatch())
		{
			StartShowcase();
		}
		return;
	}
	ProtectHumanHq();
	if (bM_InCheckpoint)
	{
		UpdateShots(RealNow);
		return;
	}
	const float GameElapsed = GetWorld()->GetTimeSeconds() - M_StartGameTime;
	UpdateWallPush(GameElapsed);
	if (bM_TestPlatformDeaths)
	{
		ExerciseWallPlatformDeaths(GameElapsed);
		return;
	}
	if (bM_TestWallTurrets)
	{
		ExerciseWallTurrets(GameElapsed);
		return;
	}
	if (RealNow - M_LastStatusAt >= StatusInterval)
	{
		M_LastStatusAt = RealNow;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE status game=%.0fs next_checkpoint=%d/%d shots=%d"),
		       GameElapsed, M_NextCheckpoint, M_CheckpointSeconds.Num(), M_ShotsTaken);
	}
	if (M_CheckpointSeconds.IsValidIndex(M_NextCheckpoint) && GameElapsed >= M_CheckpointSeconds[M_NextCheckpoint])
	{
		BeginCheckpoint(M_NextCheckpoint);
	}
#endif
}

#if RTS_WITH_MAP_TESTS
bool USkirmishBaseShowcaseSubsystem::PrepareMatch()
{
	const USkirmishMatchSubsystem* const Match = GetWorld()->GetSubsystem<USkirmishMatchSubsystem>();
	if (IsValid(Match) && Match->GetIsSkirmishMatchRunning())
	{
		bM_LobbyMatch = true;
		return true;
	}
	const FString MapShortName = SkirmishBaseShowcase::GetMapShortName(*GetWorld());
	const USkirmishMapDefinition* const Definition = SkirmishLobbyTestLaunch::FindMapDefinition(MapShortName);
	FString MapPackageName;
	if (FParse::Param(FCommandLine::Get(), TEXT("SkirmishShowcasePlaced")) || not IsValid(Definition)
		|| not SkirmishLobbyTestLaunch::TryStoreLobbySetup(*this, *Definition, SkirmishBaseShowcase::GetPersonality(),
		                                                   MapPackageName,
		                                                   FParse::Param(FCommandLine::Get(), TEXT("SkirmishShowcaseRails"))))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE %s has no lobby setup: the AI controllers placed in it play"),
		       *MapShortName);
		return true;
	}
	// This world is replaced by the lobby match; that world gets its own subsystem.
	bM_Finished = true;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE launching %s through the lobby setup"), *MapPackageName);
	UGameplayStatics::OpenLevel(this, FName(*MapPackageName));
	return false;
}

void USkirmishBaseShowcaseSubsystem::StartShowcase()
{
	using namespace SkirmishBaseShowcase;
	bM_Started = true;
	ReadSettings();
	UWorld* const World = GetWorld();
	if (ACPPController* const Player = Cast<ACPPController>(World->GetFirstPlayerController());
		Player && Player->GetIsGameOnPause())
	{
		Player->PauseAndLockGame(false);
		Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	if (not bM_LobbyMatch)
	{
		for (int32 Slot = RTSPlayers::HumanPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
		{
			FRTSPlayers::SetPlayerTeam(Slot, Slot == RTSPlayers::HumanPlayer ? HumanTeam : AITeam);
		}
	}
	UGameplayStatics::SetGlobalTimeDilation(World, M_Speed);
	M_StartGameTime = World->GetTimeSeconds();
	LiftFogForPictures();
	HideAmbientClutter();
	IFileManager::Get().MakeDirectory(*M_OutDirectory, true);
	int32 ControllerCount = 0;
	for (TActorIterator<ASkirmishEnemyController> It(World); It; ++It)
	{
		++ControllerCount;
		M_Controllers.Add(*It);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE AI P%d personality=%s focus=%s at=%s"),
		       It->GetControlledPlayer(), *UEnum::GetValueAsString(It->GetPersonality()),
		       *UEnum::GetValueAsString(It->GetBuildFocus()), *It->GetActorLocation().ToCompactString());
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE start mode=%s speed=%.1f checkpoints=%d controllers=%d out=%s"),
	       bM_LobbyMatch ? TEXT("lobby") : TEXT("placed"), M_Speed, M_CheckpointSeconds.Num(), ControllerCount,
	       *M_OutDirectory);
}

void USkirmishBaseShowcaseSubsystem::ReadWallSettings()
{
	bM_ShowcaseWalls = FParse::Param(FCommandLine::Get(), TEXT("SkirmishShowcaseWalls"));
	FString Push;
	if (not FParse::Value(FCommandLine::Get(), TEXT("SkirmishShowcaseWallPush="), Push, false))
	{
		return;
	}
	TArray<FString> Parts;
	Push.ParseIntoArray(Parts, TEXT(":"));
	if (Parts.Num() != 3)
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS_SKIRMISH_SHOWCASE wall push '%s' is not <seconds>:<side>:<straights>"), *Push);
		return;
	}
	M_WallPush.GameSeconds = FCString::Atof(*Parts[0]);
	M_WallPush.Side = Parts[1];
	M_WallPush.Steps = FCString::Atoi(*Parts[2]);
	M_WallPush.bPending = M_WallPush.Steps > 0;
}

void USkirmishBaseShowcaseSubsystem::UpdateWallPush(const float GameElapsed)
{
	if (not M_WallPush.bPending || GameElapsed < M_WallPush.GameSeconds)
	{
		return;
	}
	M_WallPush.bPending = false;
	for (TActorIterator<ASkirmishEnemyController> It(GetWorld()); It; ++It)
	{
		USkirmishWallComponent* const Walls = It->FindComponentByClass<USkirmishWallComponent>();
		if (not IsValid(Walls) || not Walls->GetBaseRing().bHasRing)
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS_SKIRMISH_SHOWCASE wall push: P%d has no ring yet"), It->GetControlledPlayer());
			continue;
		}
		const int32 Side = SkirmishWallShowcase::ResolveSide(Walls->GetBaseRing(), M_WallPush.Side);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE wall push P%d side=%d (%s) straights=%d game=%.0fs"),
		       It->GetControlledPlayer(), Side, *M_WallPush.Side, M_WallPush.Steps, GameElapsed);
		Walls->DebugPushSide(Side, M_WallPush.Steps);
	}
}

void USkirmishBaseShowcaseSubsystem::ExerciseWallTurrets(const float GameElapsed)
{
	constexpr float Deadline = 1000.f;
	if (GameElapsed > Deadline || M_Controllers.IsEmpty() || not M_Controllers[0].IsValid())
	{
		Finish(false, TEXT("wall turret test timed out or lost its controller"));
		return;
	}
	auto* Walls = M_Controllers[0]->FindComponentByClass<USkirmishWallComponent>();
	if (not IsValid(Walls))
	{
		Finish(false, TEXT("missing wall component"));
		return;
	}
	const auto& Keep = Walls->GetKeepRing();
	if (M_TurretKilled > 0.f)
	{
		ProbeTurretReplacement(Keep, GameElapsed);
		return;
	}
	for (const auto& Piece : Keep.Pieces)
	{
		auto* Turret = Piece.Mount.Turret.Get();
		if (not IsValid(Turret) || not Turret->IsUnitAlive())
		{
			continue;
		}
		if (FRTSPlayers::GetOwningPlayerOfActor(Turret) != M_Controllers[0]->GetControlledPlayer()
			|| not Piece.Actor.IsValid() || Turret->GetAttachParentActor() != Piece.Actor.Get()
			|| Piece.Status != ESkirmishWallPieceStatus::Standing || Piece.Mount.LastTurretHealth <= 0.f)
		{
			Finish(false, TEXT("invalid mounted turret"));
			return;
		}
		if (M_ProbeStarted == 0.f || Piece.Actor == M_ProbeWall)
		{
			Walls->HoldLayoutForTurretTest();
			ProbeTurretCombat(Piece, GameElapsed);
			return;
		}
	}
}

void USkirmishBaseShowcaseSubsystem::FrameFlameProbe(const FSkirmishWallPieceState& Piece)
{
	if (not M_Intruder.IsValid() || not Piece.Mount.Turret.IsValid())
	{
		return;
	}
	const auto* Health = M_Intruder->FindComponentByClass<UHealthComponent>();
	M_IntruderHealth = IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
	const FVector Origin = Piece.Mount.Turret->GetActorLocation();
	constexpr double ProbeHeight = 250.;
	FHitResult Hit;
	GetWorld()->LineTraceSingleByChannel(Hit, Origin + FVector::UpVector * ProbeHeight, Origin, ECC_Visibility);
	if (Hit.GetActor() != Piece.Mount.Turret.Get())
	{
		Finish(false, TEXT("deployed flame turret is not independently targetable"));
		return;
	}
	const FVector Outward(Piece.Plan.Outward, 0.);
	const FVector Side = FVector::CrossProduct(Outward, FVector::UpVector);
	FSkirmishShowcaseShot Shot;
	Shot.CameraLocation = Origin + Outward * 530. + Side * 750. + FVector::UpVector * 390.;
	Shot.CameraRotation = (Origin + Outward * 205. + FVector::UpVector * 85. - Shot.CameraLocation).Rotation();
	AimCamera(Shot);
	LiftFogForPictures();
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
}

bool USkirmishBaseShowcaseSubsystem::HasFlameDamage(const float GameElapsed)
{
	if (M_FirstFlameShot == 0.f)
	{
		M_FirstFlameShot = GameElapsed;
	}
	constexpr float CaptureDelay = .65f;
	if (GameElapsed - M_FirstFlameShot < CaptureDelay)
	{
		return false;
	}
	if (not bM_CapturedFlame)
	{
		FScreenshotRequest::RequestScreenshot(M_OutDirectory / TEXT("Flame.png"), false, false);
		bM_CapturedFlame = true;
		return false;
	}
	const auto* Health = M_Intruder.IsValid() ? M_Intruder->FindComponentByClass<UHealthComponent>() : nullptr;
	if (not IsValid(Health) || Health->GetCurrentHealth() >= M_IntruderHealth)
	{
		return false;
	}
	UE_LOG(LogTemp, Display, TEXT("WALL_PROBE flame target health %.1f -> %.1f"), M_IntruderHealth, Health->GetCurrentHealth());
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), M_Speed);
	return true;
}

void USkirmishBaseShowcaseSubsystem::ProbeTurretCombat(const FSkirmishWallPieceState& Piece, const float GameElapsed)
{
	auto* Turret = Piece.Mount.Turret.Get();
	if (M_ProbeStarted == 0.f)
	{
		constexpr double RangeMargin = .9;
		const double PreferredDistance = Turret->IsA<ASovietFlameTurret>() ? 1900. : 2700.;
		const double ApproachDistance = FMath::Min(PreferredDistance, Turret->GetMaxWeaponRange() * RangeMargin);
		constexpr double SpawnHeight = 120.;
		const FVector Location = Turret->GetActorLocation() + FVector(Piece.Plan.Outward * ApproachDistance, 0.);
		const FVector Ground(Location.X, Location.Y, Piece.Actor->GetActorLocation().Z + SpawnHeight);
		UClass* Intruder = LoadClass<AActor>(nullptr,
			TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C"));
		M_Intruder = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), Intruder, FTransform(Ground), RTSPlayers::HumanPlayer);
		M_ProbeStarted = GameElapsed;
		M_ProbeWall = Piece.Actor;
		if (Turret->IsA<ASovietFlameTurret>())
		{
			FrameFlameProbe(Piece);
		}
		UE_LOG(LogTemp, Display, TEXT("WALL_PROBE turret=%s intruder=%s"), *Turret->GetName(), *GetNameSafe(M_Intruder.Get()));
		return;
	}
	if (Turret->IsA<ASovietFlameTurret>())
	{
		RevealFogHiddenActors();
	}
	constexpr float ContactTimeout = 35.f;
	if (GameElapsed - M_ProbeStarted > ContactTimeout)
	{
		UE_LOG(LogTemp, Warning, TEXT("WALL_PROBE timeout target=%s last_fire=%s intruder=%s at=%s"),
			*GetNameSafe(Turret->GetCurrentTargetActor()), *GetNameSafe(Turret->GetLastTestFireTarget()),
			*GetNameSafe(M_Intruder.Get()), M_Intruder.IsValid() ? *M_Intruder->GetActorLocation().ToString() : TEXT("gone"));
		Finish(false, TEXT("no autonomous fire against intruder"));
		return;
	}
	if (not M_Intruder.IsValid() || Turret->GetLastTestFireTarget() != M_Intruder.Get()
		|| (Turret->IsA<ASovietFlameTurret>() && not HasFlameDamage(GameElapsed)))
	{
		return;
	}
	constexpr float Lethal = 1000000.f;
	Turret->TakeDamage(Lethal, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, M_Intruder.Get());
	if ((IsValid(Turret) && Turret->IsUnitAlive()) || not Piece.Actor.IsValid() || not Piece.Actor->IsUnitAlive())
	{
		Finish(false, TEXT("independent destruction failed"));
		return;
	}
	M_Intruder->TakeDamage(Lethal, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
	M_TurretKilled = GameElapsed;
	UE_LOG(LogTemp, Display, TEXT("WALL_PROBE autonomous fire and independent death at %.1f"), GameElapsed);
}

void USkirmishBaseShowcaseSubsystem::ProbeTurretReplacement(const FSkirmishWallRingState& Ring, const float GameElapsed)
{
	for (const auto& Piece : Ring.Pieces)
	{
		auto* Wall = Piece.Actor.Get();
		if (not IsValid(Wall) || Piece.Status != ESkirmishWallPieceStatus::Standing)
		{
			continue;
		}
		if (bM_WallKilled)
		{
			if (Wall->GetActorLocation().Equals(M_DestroyedWallLocation, 1.) && Wall != M_ProbeWall.Get() && Wall->IsUnitAlive())
			{
				Finish(true, TEXT("wall turret combat, independent death, replacement, support death and wall rebuild"));
				return;
			}
			continue;
		}
		if (Wall != M_ProbeWall.Get() || not Piece.Mount.Turret.IsValid() || not Piece.Mount.Turret->IsUnitAlive())
		{
			continue;
		}
		constexpr float MinimumDelay = 30.f;
		if (GameElapsed - M_TurretKilled < MinimumDelay)
		{
			Finish(false, TEXT("turret replaced during cooldown"));
			return;
		}
		M_DestroyedWallLocation = Wall->GetActorLocation();
		const auto Replacement = Piece.Mount.Turret;
		constexpr float Lethal = 1000000.f;
		Wall->TakeDamage(Lethal, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
		if ((IsValid(Wall) && Wall->IsUnitAlive()) || (Replacement.IsValid() && Replacement->IsUnitAlive()))
		{
			Finish(false, TEXT("support destruction failed"));
			return;
		}
		bM_WallKilled = true;
		UE_LOG(LogTemp, Display, TEXT("WALL_PROBE replacement and support death at %.1f"), GameElapsed);
		return;
	}
}

void USkirmishBaseShowcaseSubsystem::ExerciseWallPlatformDeaths(const float GameElapsed)
{
	constexpr float Deadline = 1200.f;
	constexpr float StepTimeout = 10.f;
	constexpr float MinimumBuildSeconds = 3.f;
	constexpr float Lethal = 1000000.f;
	if (GameElapsed > Deadline || M_Controllers.IsEmpty() || not M_Controllers[0].IsValid())
	{
		Finish(false, TEXT("wall platform death test timed out or lost its controller"));
		return;
	}
	auto* Walls = M_Controllers[0]->FindComponentByClass<USkirmishWallComponent>();
	if (not IsValid(Walls))
	{
		Finish(false, TEXT("missing wall component"));
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const auto& Keep = Walls->GetKeepRing();
	if (M_PlatformDeathStep == 0)
	{
		// A platform part-way up: shoot it down.
		for (const auto& Piece : Keep.Pieces)
		{
			ABuildingExpansion* Platform = Piece.Mount.Platform.Get();
			if (not IsValid(Platform) || not Platform->IsUnitAlive() || Piece.Mount.bInstalled
				|| Platform->GetBuildingExpansionStatus() != EBuildingExpansionStatus::BXS_BeingBuild
				|| Now - Piece.Mount.StartTime < MinimumBuildSeconds)
			{
				continue;
			}
			Walls->HoldLayoutForTurretTest();
			M_PlatformProbeWall = Piece.Actor;
			Platform->TakeDamage(Lethal, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
			if (IsValid(Platform) && Platform->IsUnitAlive())
			{
				Finish(false, TEXT("platform survived lethal damage while it was built"));
				return;
			}
			M_PlatformDeathStep = 1;
			M_PlatformDeathStepTime = GameElapsed;
			UE_LOG(LogTemp, Display, TEXT("WALL_PLATFORM_PROBE killed %s in build on %s at %.1f"), *Platform->GetName(),
				*GetNameSafe(Piece.Actor.Get()), GameElapsed);
			return;
		}
		return;
	}
	if (M_PlatformDeathStep == 1)
	{
		// The mount counts it lost and waits before it tries again.
		for (const auto& Piece : Keep.Pieces)
		{
			if (Piece.Actor != M_PlatformProbeWall)
			{
				continue;
			}
			if (not Piece.Mount.Platform.IsValid() && Piece.Mount.bReplacing && Piece.Mount.RetryTime > Now)
			{
				M_PlatformDeathStep = 2;
				M_PlatformDeathStepTime = GameElapsed;
				UE_LOG(LogTemp, Display, TEXT("WALL_PLATFORM_PROBE lost in build, retry in %.1f s"), Piece.Mount.RetryTime - Now);
				return;
			}
			break;
		}
		if (GameElapsed - M_PlatformDeathStepTime > StepTimeout)
		{
			Finish(false, TEXT("platform lost in build was not released for a retry"));
		}
		return;
	}
	if (M_PlatformDeathStep == 2)
	{
		// A built platform: shoot the wall from under it.
		for (const auto& Piece : Keep.Pieces)
		{
			ABuildingExpansion* Platform = Piece.Mount.Platform.Get();
			auto* Wall = Piece.Actor.Get();
			if (not Piece.Mount.bInstalled || not IsValid(Platform) || not Platform->IsUnitAlive() || not IsValid(Wall)
				|| not Wall->IsUnitAlive())
			{
				continue;
			}
			M_DoomedPlatform = Platform;
			Wall->TakeDamage(Lethal, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic), nullptr, nullptr);
			if (IsValid(Wall) && Wall->IsUnitAlive())
			{
				Finish(false, TEXT("platform wall survived lethal damage"));
				return;
			}
			M_PlatformDeathStep = 3;
			M_PlatformDeathStepTime = GameElapsed;
			UE_LOG(LogTemp, Display, TEXT("WALL_PLATFORM_PROBE killed wall under %s at %.1f"), *Platform->GetName(), GameElapsed);
			return;
		}
		return;
	}
	if (not M_DoomedPlatform.IsValid() || not M_DoomedPlatform->IsUnitAlive())
	{
		UE_LOG(LogTemp, Display, TEXT("WALL_PLATFORM_PROBE platform died with its wall after %.1f s"),
			GameElapsed - M_PlatformDeathStepTime);
		Finish(true, TEXT("platform lost in build retried; wall death took its platform down"));
		return;
	}
	if (GameElapsed - M_PlatformDeathStepTime > StepTimeout)
	{
		Finish(false, TEXT("platform outlived its wall"));
	}
}

void USkirmishBaseShowcaseSubsystem::ReadSettings()
{
	ReadWallSettings();
	bM_TestWallTurrets = FParse::Param(FCommandLine::Get(), TEXT("SkirmishTestWallTurrets"));
	bM_TestPlatformDeaths = FParse::Param(FCommandLine::Get(), TEXT("SkirmishTestWallPlatformDeaths"));
	using namespace SkirmishBaseShowcase;
	M_Speed = DefaultSpeed;
	FParse::Value(FCommandLine::Get(), TEXT("SkirmishShowcaseSpeed="), M_Speed);
	M_Speed = FMath::Clamp(M_Speed, MinSpeed, MaxSpeed);
	M_CheckpointSeconds = DefaultCheckpoints;
	FString Times;
	if (FParse::Value(FCommandLine::Get(), TEXT("SkirmishShowcaseTimes="), Times, false))
	{
		TArray<FString> Parts;
		Times.ParseIntoArray(Parts, TEXT(","));
		M_CheckpointSeconds.Reset();
		for (const FString& Part : Parts)
		{
			M_CheckpointSeconds.Add(FCString::Atof(*Part));
		}
		M_CheckpointSeconds.Sort();
	}
	const FString MapName = GetMapShortName(*GetWorld());
	M_OutDirectory = FPaths::ProjectSavedDir() / TEXT("SkirmishAI") / TEXT("Showcase")
		/ FString::Printf(TEXT("%s_%s"), *MapName, *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
	FParse::Value(FCommandLine::Get(), TEXT("SkirmishShowcaseOut="), M_OutDirectory);
	M_OutDirectory = FPaths::ConvertRelativePathToFull(M_OutDirectory);
}

void USkirmishBaseShowcaseSubsystem::ProtectHumanHq()
{
	// Nobody plays the human: without this the AI's waves kill the HQ and the match ends before the base is grown.
	// The HQ can spawn a moment after the showcase starts, so this is tried until it is there.
	ANomadicVehicle* const HumanHq = FRTS_Statics::GetPlayerHq(this);
	if (bM_HumanHqProtected || not IsValid(HumanHq))
	{
		return;
	}
	bM_HumanHqProtected = true;
	const FBoolProperty* const Invulnerable = FindFProperty<FBoolProperty>(UHealthComponent::StaticClass(),
	                                                                       TEXT("bIsInvulnerable"));
	if (UHealthComponent* const Health = HumanHq->GetHealthComponent(); Invulnerable && IsValid(Health))
	{
		Invulnerable->SetPropertyValue_InContainer(Health, true);
	}
	constexpr bool bSetUnitToIdle = true;
	HumanHq->CreateBuildingAtLocation(HumanHq->GetActorLocation(), HumanHq->GetActorRotation(), bSetUnitToIdle);
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE human HQ %s made invulnerable and told to deploy"),
	       *HumanHq->GetName());
}

void USkirmishBaseShowcaseSubsystem::LiftFogForPictures() const
{
	// The AI base lies out of the human's sight: the fog post process would black out its pictures.
	for (TActorIterator<AFowManager> FowManager(GetWorld()); FowManager; ++FowManager)
	{
		TArray<UPostProcessComponent*> PostProcesses;
		FowManager->GetComponents<UPostProcessComponent>(PostProcesses);
		for (UPostProcessComponent* const PostProcess : PostProcesses)
		{
			if (IsValid(PostProcess))
			{
				PostProcess->bEnabled = false;
			}
		}
	}
}

void USkirmishBaseShowcaseSubsystem::HideAmbientClutter() const
{
	FString HiddenList = SkirmishBaseShowcase::DefaultHiddenClasses;
	FParse::Value(FCommandLine::Get(), TEXT("SkirmishShowcaseHide="), HiddenList, false);
	TArray<FString> HiddenClasses;
	HiddenList.ParseIntoArray(HiddenClasses, TEXT(","));
	int32 HiddenCount = 0;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		const FString ClassName = It->GetClass()->GetName();
		if (HiddenClasses.ContainsByPredicate([&ClassName](const FString& Part) { return ClassName.Contains(Part); }))
		{
			It->SetActorHiddenInGame(true);
			++HiddenCount;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE hid %d ambient actors (%s)"), HiddenCount, *HiddenList);
}

void USkirmishBaseShowcaseSubsystem::RevealFogHiddenActors() const
{
	using DeveloperSettings::GamePlay::FoW::TagUnitHiddenByFog;
	// Fog keeps hiding what the human cannot see; for the pictures it is shown every frame again.
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->IsHidden() && It->Tags.Contains(TagUnitHiddenByFog))
		{
			It->SetActorHiddenInGame(false);
		}
	}
	// Include enemy turrets even if the fog update did not tag them during construction.
	for (TActorIterator<AStandaloneTurret> It(GetWorld()); It; ++It)
	{
		if (It->IsHidden() && It->IsUnitAlive() && It->GetAttachParentActor())
		{
			It->SetActorHiddenInGame(false);
		}
	}
	// An expansion still under construction has its collision off, so the fog hides it without the tag.
	for (TActorIterator<ABuildingExpansion> It(GetWorld()); It; ++It)
	{
		const bool bIsAIStructure = FRTSPlayers::GetOwningPlayerOfActor(*It) != RTSPlayers::HumanPlayer;
		if (It->IsHidden() && bIsAIStructure && SkirmishBaseShowcase::GetIsStanding(It->GetStatus()))
		{
			It->SetActorHiddenInGame(false);
		}
	}
}

void USkirmishBaseShowcaseSubsystem::BeginCheckpoint(const int32 CheckpointIndex)
{
	using namespace SkirmishBaseShowcase;
	M_CheckpointLabel = FString::Printf(TEXT("%02d_t%04.0f"), CheckpointIndex, M_CheckpointSeconds[CheckpointIndex]);
	M_PendingShots.Reset();
	M_CheckpointShotsJson.Reset();
	M_CheckpointPlayersJson.Reset();
	M_Controllers.Reset();
	for (TActorIterator<ASkirmishEnemyController> It(GetWorld()); It; ++It)
	{
		M_Controllers.Add(*It);
		TArray<TSharedPtr<FJsonValue>> Structures;
		QueueBaseShots(**It, M_CheckpointLabel, Structures);
	}
	if (CheckpointIndex == M_CheckpointSeconds.Num() - 1)
	{
		QueueMapOverviewShot(M_CheckpointLabel);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("SkirmishTurretPicturesOnly")))
	{
		M_PendingShots.RemoveAll([](const FSkirmishShowcaseShot& Shot) { return not Shot.View.Contains(TEXT("_turret")); });
	}
	if (M_PendingShots.IsEmpty())
	{
		Finish(false, TEXT("no AI controller to picture"));
		return;
	}
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), CaptureTimeDilation);
	bM_InCheckpoint = true;
	bM_ShotAimed = false;
	bM_ShotRequested = false;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE checkpoint %s game=%.0fs shots=%d"), *M_CheckpointLabel,
	       GetWorld()->GetTimeSeconds() - M_StartGameTime, M_PendingShots.Num());
}

void USkirmishBaseShowcaseSubsystem::QueueBaseShots(const ASkirmishEnemyController& Controller, const FString& Label,
	TArray<TSharedPtr<FJsonValue>>& OutStructures)
{
	using namespace SkirmishBaseShowcase;
	const int32 Player = Controller.GetControlledPlayer();
	const FVector Anchor = Controller.GetActorLocation();
	TArray<FVector> Locations = CollectStructures(Player, OutStructures);
	Locations.Add(Anchor);
	TArray<FVector> CoreLocations = Locations.FilterByPredicate([&Anchor](const FVector& Location)
	{
		return FVector::Dist2D(Anchor, Location) <= CoreRadius;
	});
	const FFraming Wide = FrameLocations(Locations);
	const FFraming Core = FrameLocations(CoreLocations);
	const FVector Centre = Core.Centre;
	const double Radius = Core.Radius;
	const FString Prefix = M_OutDirectory / FString::Printf(TEXT("%s_P%d"), *Label, Player);
	M_PendingShots.Add(MakeTopDownShot(Centre, Radius, Player, Prefix, TEXT("top")));
	if (Wide.Radius > Core.Radius * WideOverCoreRatio)
	{
		M_PendingShots.Add(MakeTopDownShot(Wide.Centre, Wide.Radius, Player, Prefix, TEXT("top_wide")));
	}
	for (const FSideView& Side : SideViews)
	{
		M_PendingShots.Add(MakeAroundShot(Centre, Radius, Player, Prefix, Side.Name, Side.StandYaw, SidePitch,
		                                  SideDistancePerRadius));
	}
	// Seen from where the human comes from: the defences should face the camera.
	const ANomadicVehicle* const HumanHq = FRTS_Statics::GetPlayerHq(this);
	const FVector Toward = IsValid(HumanHq) ? HumanHq->GetActorLocation() : FVector::ZeroVector;
	const double FrontYaw = (Toward - Centre).GetSafeNormal2D().Rotation().Yaw;
	M_PendingShots.Add(MakeAroundShot(Centre, Radius, Player, Prefix, TEXT("front"), FrontYaw, FrontPitch,
	                                  FrontDistancePerRadius));
	AddRailShots(Player, Prefix, GetWorld(), M_PendingShots);
	const USkirmishWallComponent* const Walls = Controller.FindComponentByClass<USkirmishWallComponent>();
	if (bM_ShowcaseWalls && IsValid(Walls))
	{
		TArray<const FSkirmishWallRingState*> Rings{&Walls->GetBaseRing(), &Walls->GetKeepRing()};
		SkirmishWallShowcase::AddWallShots(Walls->GetBaseRing(), Player, Prefix, TEXT("wall"), M_PendingShots);
		SkirmishWallShowcase::AddWallShots(Walls->GetKeepRing(), Player, Prefix, TEXT("wall_keep"), M_PendingShots);
		for (const FSkirmishWallRingState& Annex : Walls->GetAnnexRings())
		{
			Rings.Add(&Annex);
			SkirmishWallShowcase::AddWallShots(Annex, Player, Prefix, TEXT("wall_") + Annex.Name, M_PendingShots, false);
		}
		SkirmishWallShowcase::AddOverviewShot(Rings, Player, Prefix, M_PendingShots);
	}

	const TSharedPtr<FJsonObject> PlayerJson = MakeShared<FJsonObject>();
	PlayerJson->SetNumberField(TEXT("player"), Player);
	PlayerJson->SetStringField(TEXT("personality"), UEnum::GetValueAsString(Controller.GetPersonality()));
	PlayerJson->SetStringField(TEXT("focus"), UEnum::GetValueAsString(Controller.GetBuildFocus()));
	PlayerJson->SetField(TEXT("controller_at"), MakeVectorJson(Controller.GetActorLocation()));
	PlayerJson->SetField(TEXT("centre"), MakeVectorJson(Centre));
	PlayerJson->SetNumberField(TEXT("radius"), FMath::RoundToDouble(Radius));
	PlayerJson->SetNumberField(TEXT("wide_radius"), FMath::RoundToDouble(Wide.Radius));
	PlayerJson->SetArrayField(TEXT("structures"), OutStructures);
	if (bM_ShowcaseWalls && IsValid(Walls))
	{
		const TSharedPtr<FJsonObject> BaseJson = SkirmishWallShowcase::MakeWallJson(Walls->GetBaseRing());
		SkirmishWallShowcase::AddStatsJson(Walls->GetStats(), *BaseJson);
		PlayerJson->SetObjectField(TEXT("walls"), BaseJson);
		PlayerJson->SetObjectField(TEXT("keep"), SkirmishWallShowcase::MakeWallJson(Walls->GetKeepRing()));
		TArray<TSharedPtr<FJsonValue>> Annexes;
		for (const FSkirmishWallRingState& Annex : Walls->GetAnnexRings())
		{
			Annexes.Add(MakeShared<FJsonValueObject>(SkirmishWallShowcase::MakeWallJson(Annex)));
		}
		PlayerJson->SetArrayField(TEXT("annexes"), Annexes);
	}
	M_CheckpointPlayersJson.Add(MakeShared<FJsonValueObject>(PlayerJson));
	UE_LOG(LogTemp, Display,
	       TEXT("RTS_SKIRMISH_SHOWCASE P%d %s structures=%d core=%d centre=(%.0f,%.0f) radius=%.0f wide_radius=%.0f"),
	       Player, *Label, OutStructures.Num(), CoreLocations.Num() - 1, Centre.X, Centre.Y, Radius, Wide.Radius);
}

void USkirmishBaseShowcaseSubsystem::QueueMapOverviewShot(const FString& Label)
{
	using namespace SkirmishBaseShowcase;
	FBox MapBounds(ForceInit);
	for (TActorIterator<ALandscapeProxy> It(GetWorld()); It; ++It)
	{
		MapBounds += It->GetComponentsBoundingBox();
	}
	for (const TWeakObjectPtr<ASkirmishEnemyController>& Controller : M_Controllers)
	{
		if (Controller.IsValid())
		{
			MapBounds += Controller->GetActorLocation();
		}
	}
	if (not MapBounds.IsValid)
	{
		return;
	}
	const FVector Extent = MapBounds.GetExtent() + FVector(MapMargin);
	FSkirmishShowcaseShot Overview;
	Overview.View = TEXT("map");
	Overview.FieldOfView = FieldOfView;
	Overview.CameraLocation = MapBounds.GetCenter() + FVector(0.0, 0.0, GetTopDownHeight(Extent.X, Extent.Y));
	Overview.CameraRotation = FRotator(-90.0, 0.0, 0.0);
	Overview.FileName = M_OutDirectory / FString::Printf(TEXT("%s_map_top.png"), *Label);
	M_PendingShots.Add(Overview);
}

TArray<FVector> USkirmishBaseShowcaseSubsystem::CollectStructures(const int32 Player,
	TArray<TSharedPtr<FJsonValue>>& OutStructures) const
{
	using namespace SkirmishBaseShowcase;
	TArray<FVector> Locations;
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(GetWorld());
	if (not IsValid(UnitManager))
	{
		return Locations;
	}
	for (const ABuildingExpansion* const Expansion : UnitManager->GetPlayerBxps(static_cast<uint8>(Player)))
	{
		if (not IsValid(Expansion) || not GetIsStanding(Expansion->GetStatus()))
		{
			continue;
		}
		Locations.Add(Expansion->GetActorLocation());
		OutStructures.Add(MakeStructureJson(*Expansion, UEnum::GetValueAsString(Expansion->GetBuildingExpansionType()),
		                                    UEnum::GetValueAsString(Expansion->GetStatus())));
	}
	for (ATankMaster* const Tank : UnitManager->GetTanksOfPlayerView(static_cast<uint8>(Player)))
	{
		const ANomadicVehicle* const Truck = Cast<ANomadicVehicle>(Tank);
		if (not IsValid(Truck))
		{
			continue;
		}
		const bool bDeployed = Truck->IsBuildingAbleToExpand();
		// Trucks on the road do not frame the base; deployed ones are its buildings.
		if (bDeployed)
		{
			Locations.Add(Truck->GetActorLocation());
		}
		OutStructures.Add(MakeStructureJson(*Truck, TEXT("nomadic"), bDeployed ? TEXT("deployed") : TEXT("truck")));
	}
	return Locations;
}

void USkirmishBaseShowcaseSubsystem::UpdateShots(const double RealNow)
{
	using namespace SkirmishBaseShowcase;
	RevealFogHiddenActors();
	if (M_PendingShots.IsEmpty())
	{
		FinishCheckpoint();
		return;
	}
	const FSkirmishShowcaseShot& Shot = M_PendingShots[0];
	// The game's own camera takes the view back: the shot camera is handed the view every frame.
	AimCamera(Shot);
	if (not bM_ShotAimed)
	{
		bM_ShotAimed = true;
		M_ShotAimedAt = RealNow;
		return;
	}
	if (not bM_ShotRequested)
	{
		if (RealNow - M_ShotAimedAt < ShotSettleSeconds)
		{
			return;
		}
		FHighResScreenshotConfig& HighRes = GetHighResScreenshotConfig();
		HighRes.SetFilename(Shot.FileName);
		if (not HighRes.SetResolution(ShotWidth, ShotHeight))
		{
			FScreenshotRequest::RequestScreenshot(Shot.FileName, false, false);
		}
		bM_ShotRequested = true;
		M_ShotRequestedAt = RealNow;
		return;
	}
	if (RealNow - M_ShotRequestedAt < ShotWriteSeconds)
	{
		return;
	}
	const TSharedPtr<FJsonObject> ShotJson = MakeShared<FJsonObject>();
	ShotJson->SetStringField(TEXT("file"), FPaths::GetCleanFilename(Shot.FileName));
	ShotJson->SetStringField(TEXT("view"), Shot.View);
	ShotJson->SetNumberField(TEXT("player"), Shot.Player);
	ShotJson->SetField(TEXT("camera_at"), MakeVectorJson(Shot.CameraLocation));
	ShotJson->SetNumberField(TEXT("pitch"), Shot.CameraRotation.Pitch);
	ShotJson->SetNumberField(TEXT("yaw"), Shot.CameraRotation.Yaw);
	ShotJson->SetNumberField(TEXT("fov"), Shot.FieldOfView);
	M_CheckpointShotsJson.Add(MakeShared<FJsonValueObject>(ShotJson));
	++M_ShotsTaken;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE picture %s"), *Shot.FileName);
	M_PendingShots.RemoveAt(0);
	bM_ShotAimed = false;
	bM_ShotRequested = false;
}

void USkirmishBaseShowcaseSubsystem::AimCamera(const FSkirmishShowcaseShot& Shot)
{
	APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (not IsValid(Player))
	{
		return;
	}
	if (not M_Camera.IsValid())
	{
		M_Camera = GetWorld()->SpawnActor<ACameraActor>();
	}
	ACameraActor* const Camera = M_Camera.Get();
	if (not IsValid(Camera))
	{
		return;
	}
	Camera->GetCameraComponent()->SetFieldOfView(Shot.FieldOfView);
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	Camera->SetActorLocationAndRotation(Shot.CameraLocation, Shot.CameraRotation);
	Player->SetViewTarget(Camera);
}

void USkirmishBaseShowcaseSubsystem::FinishCheckpoint()
{
	WriteCheckpointJson();
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), M_Speed);
	bM_InCheckpoint = false;
	++M_NextCheckpoint;
	if (M_NextCheckpoint >= M_CheckpointSeconds.Num())
	{
		Finish(M_ShotsTaken > 0, TEXT("all checkpoints pictured"));
	}
}

void USkirmishBaseShowcaseSubsystem::WriteCheckpointJson() const
{
	using namespace SkirmishBaseShowcase;
	const TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("map"), GetMapShortName(*GetWorld()));
	Root->SetStringField(TEXT("mode"), bM_LobbyMatch ? TEXT("lobby") : TEXT("placed"));
	Root->SetStringField(TEXT("checkpoint"), M_CheckpointLabel);
	Root->SetNumberField(TEXT("game_seconds"), FMath::RoundToDouble(GetWorld()->GetTimeSeconds() - M_StartGameTime));
	Root->SetNumberField(TEXT("shot_width"), ShotWidth);
	Root->SetNumberField(TEXT("shot_height"), ShotHeight);
	Root->SetArrayField(TEXT("players"), M_CheckpointPlayersJson);
	Root->SetArrayField(TEXT("shots"), M_CheckpointShotsJson);
	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Root.ToSharedRef(), Writer);
	FFileHelper::SaveStringToFile(Text, *(M_OutDirectory / M_CheckpointLabel + TEXT(".json")));
}

void USkirmishBaseShowcaseSubsystem::Finish(const bool bPassed, const FString& Reason)
{
	bM_Finished = true;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_SHOWCASE RESULT %s reason=%s pictures=%d out=%s"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), *Reason, M_ShotsTaken, *M_OutDirectory);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}
#endif
