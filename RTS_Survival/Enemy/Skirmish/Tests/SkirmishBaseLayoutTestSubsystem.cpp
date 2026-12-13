#include "SkirmishBaseLayoutTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishDefenseLineComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSiteChecks.h"
#include "RTS_Survival/Enemy/Skirmish/Walls/SkirmishWallComponent.h"
#include "RTS_Survival/Enemy/SovietRefinery/SovietRefineryComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/Missions/MissionProps/FuelDelivery/FuelDeliveryNodeComponent.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Enemy/EnemyWaves/AttackRoute/EnemyAttackRoute.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#endif

bool USkirmishBaseLayoutTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("SkirmishBaseLayout"));
#else
	return false;
#endif
}

TStatId USkirmishBaseLayoutTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(USkirmishBaseLayoutTestSubsystem, STATGROUP_Tickables);
}

#if RTS_WITH_MAP_TESTS
namespace SkirmishBaseLayout
{
	using EBxp = EBuildingExpansionType;
	constexpr int32 FixturePlayer = 3;
	constexpr int32 AITeam = 1;
	constexpr int32 HumanTeam = 2;
	constexpr double ReadinessDelay = 5.0;
	constexpr double StartTimeout = 40.0;
	constexpr double CheckInterval = 1.0;
	constexpr double StatusInterval = 20.0;
	constexpr float TimeDilation = 4.f;
	// Enough for the whole build order and a full defense perimeter: the layout, not the budget, is under test.
	constexpr int32 BuildingPoints = 3000;
	// Game seconds; a whole Soviet build order takes about 400 at full budget.
	constexpr float DefaultMaxGameSeconds = 1500.f;
	// Settled: the build order stands and nothing new went up for this long.
	constexpr float SettleGameSeconds = 150.f;

	const FVector FixtureBase(12796, -15808, 0);
	const FVector HomeFieldOffset(0, -3200, 0);
	const FVector ExpansionFieldOffsets[] = {FVector(-15800, -3200, 0), FVector(-12500, 7300, 0), FVector(0, 13300, 0)};
	const FVector PatchOffsets[] = {FVector(-800, 0, 0), FVector(800, 0, 0)};
	const TCHAR* ResourcePaths[] =
	{
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C")
	};
	const TCHAR* const HostileHQPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C");
	const FVector HostileHQOffsets[] = {FVector(-16000, 0, 0), FVector(0, 16000, 0), FVector(-12000, 12000, 0)};

	// -SkirmishBaseLayoutRival: a second hostile skirmish AI on its own team, at a hostile HQ offset the HQ left free.
	constexpr int32 RivalPlayer = 4;
	constexpr int32 RivalTeam = 3;
	constexpr double RivalHQSeparation = 9000.;

	// Routes. Attackers path on their own agent's navmesh; most attackers are medium tanks.
	const FName RouteAgent(TEXT("MediumTank"));
	// A unit engages what it passes this close: the first own structure this close to a route is what an attack meets.
	constexpr double RouteContactDistance = 2500.;
	// The approach is the route from this far outside the core's outermost building to the first core building it meets.
	constexpr double RouteEntryMargin = 3000.;
	constexpr double RouteMinEntryRadius = 5000.;
	constexpr double RouteSampleStep = 200.;
	constexpr int32 MinRouteCoveringDefenses = 2;
	constexpr int32 MinOutpostRouteCoveringDefenses = 1;
	// At least this share of the defenses must have an attack route to their own base or outpost in weapon range.
	constexpr double MinDefensesOnRoutesShare = 0.6;
	// Used when a defense reports no turret range (a garrisoned bunker).
	constexpr double DefaultDefenseRange = 3000.;

	// Probe tanks: one per origin and AI, driven at the start; their crossing of this ring is compared with the route's.
	const TCHAR* const ProbeTankPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	constexpr double ProbeSpawnOffset = 2500.;
	constexpr double ProbeRingRadius = 12000.;
	constexpr double ProbeStopRadius = 9000.;
	constexpr float ProbeTimeoutSeconds = 300.f;
	constexpr float ProbeStuckSeconds = 60.f;
	constexpr double ProbeProgressCm = 300.;

	// Layout rules.
	// The lane units take out of a training exit: long and wide enough for a heavy tank to clear the door.
	constexpr double VehicleExitLaneLength = 1500.;
	constexpr double VehicleExitLaneHalfWidth = 380.;
	constexpr double InfantryExitLaneLength = 900.;
	constexpr double InfantryExitLaneHalfWidth = 250.;
	// A path out of the base this much longer than the straight line means the exit faces into the base.
	constexpr double MaxExitDetourRatio = 1.8;
	constexpr double ExitOutsideMargin = 4000.;
	constexpr double TrenchClearance = 150.;
	constexpr double ResourceServiceRadius = 6500.;
	// A defense facing more than this away from "out of the base" faces into it.
	constexpr double MaxDefenseInwardDegrees = 110.;
	// Mesh components smaller than this (both axes, half extents) are props, not footprint.
	constexpr double MinFootprintHalfExtent = 60.;
	// Structures farther than this from home belong to an expansion, not the base core.
	constexpr double CoreRadius = 8500.;
	// Approach roads start at the base centre, among the core buildings by design; only the road beyond counts.
	constexpr double RoadIgnoredFromStart = 3000.;
	constexpr double RoadClearance = 650.;
	// The planner's exit pose (read from the Blueprint) must land on the built exit within these.
	constexpr double ExitPoseToleranceCm = 50.;
	constexpr double ExitPoseToleranceDegrees = 5.;
	// A lost structure logs what stood this close: the clue to what killed it.
	constexpr double LossWitnessRadius = 5000.;

	struct FLayoutBox
	{
		FVector2D Centre = FVector2D::ZeroVector;
		FVector2D AxisX = FVector2D(1, 0);
		FVector2D AxisY = FVector2D(0, 1);
		FVector2D Half = FVector2D::ZeroVector;
		// Component name and collision object type: which part of the building the box is.
		FString Part;

		bool Contains(const FVector2D& Point, const double Margin) const
		{
			const FVector2D Offset = Point - Centre;
			return FMath::Abs(FVector2D::DotProduct(Offset, AxisX)) <= Half.X + Margin
				&& FMath::Abs(FVector2D::DotProduct(Offset, AxisY)) <= Half.Y + Margin;
		}

		double ProjectRadius(const FVector2D& Axis) const
		{
			return Half.X * FMath::Abs(FVector2D::DotProduct(AxisX, Axis)) + Half.Y * FMath::Abs(FVector2D::DotProduct(AxisY, Axis));
		}

		TArray<FVector2D> Corners() const
		{
			return {Centre + AxisX * Half.X + AxisY * Half.Y, Centre - AxisX * Half.X + AxisY * Half.Y,
			        Centre - AxisX * Half.X - AxisY * Half.Y, Centre + AxisX * Half.X - AxisY * Half.Y};
		}
	};

	/** Separating axis test for two oriented boxes in the ground plane, each shrunk by Inset first. */
	bool BoxesOverlap(const FLayoutBox& First, const FLayoutBox& Second, const double Inset)
	{
		const FVector2D Delta = Second.Centre - First.Centre;
		for (const FVector2D& Axis : {First.AxisX, First.AxisY, Second.AxisX, Second.AxisY})
		{
			const double Distance = FMath::Abs(FVector2D::DotProduct(Delta, Axis));
			if (Distance >= First.ProjectRadius(Axis) + Second.ProjectRadius(Axis) - 2. * Inset)
			{
				return false;
			}
		}
		return true;
	}

	bool SegmentHitsBox(const FVector2D& Start, const FVector2D& End, const FLayoutBox& Box)
	{
		// Sampled: boxes are metres wide and samples are 50 cm apart.
		const double Length = FVector2D::Distance(Start, End);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Length / 50.));
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			if (Box.Contains(FMath::Lerp(Start, End, static_cast<double>(Step) / Steps), 0.))
			{
				return true;
			}
		}
		return false;
	}

	FLayoutBox MakeBox(const FVector& Centre, const FRotator& Rotation, const FVector2D& Half)
	{
		FLayoutBox Box;
		Box.Centre = FVector2D(Centre);
		Box.AxisX = FVector2D(Rotation.RotateVector(FVector::ForwardVector)).GetSafeNormal();
		Box.AxisY = FVector2D(Rotation.RotateVector(FVector::RightVector)).GetSafeNormal();
		Box.Half = Half;
		return Box;
	}

	/**
	 * @return Whether the mesh is a concrete plateau or one of its props (the _Concrete building children): they have no
	 * collision but take up the ground, so nothing may be built on them.
	 */
	bool IsPlateauPart(const UStaticMeshComponent& Mesh)
	{
		return Mesh.GetName() == TEXT("FootprintMesh") || Mesh.GetName().StartsWith(TEXT("Plateau_"));
	}

	/** The structure's footprint: the boxes of its visible, colliding static meshes and of its plateau and props. */
	/**
	 * @return The half extents, along Facing's forward and right, of a mesh box seen from above. All three of the box's
	 * axes are projected, so a mesh tipped up (a banner, a flag pitched 90 degrees) still gets the ground it covers;
	 * the forward axis alone would project to nothing and the box would become an endless strip.
	 */
	FVector2D GetGroundHalfExtent(const FTransform& Frame, const FVector& LocalExtent, const FRotator& Facing)
	{
		const FVector Scale = Frame.GetScale3D().GetAbs();
		const FQuat Rotation = Frame.GetRotation();
		const FVector Forward = Facing.RotateVector(FVector::ForwardVector);
		const FVector Right = Facing.RotateVector(FVector::RightVector);
		FVector2D Half = FVector2D::ZeroVector;
		for (const FVector& Axis : {Rotation.GetAxisX() * LocalExtent.X * Scale.X, Rotation.GetAxisY() * LocalExtent.Y * Scale.Y,
		                            Rotation.GetAxisZ() * LocalExtent.Z * Scale.Z})
		{
			Half.X += FMath::Abs(FVector::DotProduct(Axis, Forward));
			Half.Y += FMath::Abs(FVector::DotProduct(Axis, Right));
		}
		return Half;
	}

	TArray<FLayoutBox> CollectFootprint(const AActor& Actor)
	{
		TArray<FLayoutBox> Boxes;
		TInlineComponentArray<UStaticMeshComponent*> Meshes(&Actor);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			if (not IsValid(Mesh) || not IsValid(Mesh->GetStaticMesh()) || not Mesh->IsVisible())
			{
				continue;
			}
			if (Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision && not IsPlateauPart(*Mesh))
			{
				continue;
			}
			const FBox Local = Mesh->GetStaticMesh()->GetBoundingBox();
			const FTransform& Frame = Mesh->GetComponentTransform();
			const FRotator Facing(0., Frame.Rotator().Yaw, 0.);
			const FVector2D Half = GetGroundHalfExtent(Frame, Local.GetExtent(), Facing);
			if (Half.X < MinFootprintHalfExtent && Half.Y < MinFootprintHalfExtent)
			{
				continue;
			}
			FLayoutBox& Box = Boxes.Add_GetRef(MakeBox(Frame.TransformPosition(Local.GetCenter()), Facing, Half));
			Box.Part = FString::Printf(TEXT("%s:%s:%s"), *Mesh->GetName(),
			                           *UEnum::GetValueAsString(Mesh->GetCollisionObjectType()).Replace(TEXT("ECollisionChannel::"), TEXT("")),
			                           Mesh->GetCollisionEnabled() == ECollisionEnabled::QueryOnly ? TEXT("query") : TEXT("solid"));
		}
		return Boxes;
	}

	FString GetStructureName(const AActor& Actor)
	{
		if (const ABuildingExpansion* Building = Cast<ABuildingExpansion>(&Actor))
		{
			return UEnum::GetValueAsString(Building->GetBuildingExpansionType()).Replace(TEXT("EBuildingExpansionType::"), TEXT(""));
		}
		return Actor.GetClass()->GetName().Replace(TEXT("_C"), TEXT(""));
	}

	bool IsDefense(const EBxp Type)
	{
		switch (Type)
		{
		case EBxp::BTX_RusDShKPit:
		case EBxp::BTX_Rus53KPit:
		case EBxp::BTX_Rus120MortarPit:
		case EBxp::BTX_RusBS3Pit:
		case EBxp::BTX_RusBunkerMG:
		case EBxp::BTX_RusDomeBunker:
			return true;
		default:
			return false;
		}
	}

	struct FStructure
	{
		TWeakObjectPtr<AActor> Actor;
		FString Name;
		FVector Location = FVector::ZeroVector;
		float Yaw = 0.f;
		bool bDefense = false;
		bool bStanding = false;
		// A piece of the AI's wall ring: the ring has its own checks (check_wall_ring.py); here it only must not block
		// buildings, trenches or harvest lanes. Gates let the lanes through.
		bool bWall = false;
		bool bGate = false;
		// An unload station belongs to its refinery: their boxes may touch.
		int32 PartOf = INDEX_NONE;
		TArray<FLayoutBox> Boxes;
	};

	struct FExit
	{
		int32 Structure = INDEX_NONE;
		FTransform Transform;
		bool bVehicle = true;
		bool bOnNav = false;
		bool bPathFound = false;
		double PathLength = 0.;
		double Straight = 0.;
		TArray<FVector> Path;
		TArray<FString> LaneBlockers;
	};

	struct FLayoutRoute
	{
		FString Label;
		bool bHome = true;
		TArray<FVector> Points;
		bool bPartial = false;
		FVector Entry = FVector::ZeroVector;
		FString FirstContact;
		bool bFirstContactDefense = false;
		TArray<FString> Covering;
	};

	struct FPlayerLayout
	{
		int32 Player = INDEX_NONE;
		FString Faction;
		FString Profile;
		FVector Home = FVector::ZeroVector;
		TArray<FStructure> Structures;
		TArray<FExit> Exits;
		TArray<TArray<FVector2D>> Trenches;
		TSet<const AActor*> TrenchActors;
		TArray<TArray<FVector>> ApproachRoads;
		TArray<TPair<FVector, FString>> FuelNodes;
		TArray<FString> Issues;
		TArray<FString> Missing;
		TArray<FLayoutRoute> Routes;
		// Defenses with a home route's approach in range (the first measure, kept for comparison).
		int32 DefensesOnRoutes = 0;
		// Defenses with an approach of a route to their own base or outpost (the nearest one) in range.
		int32 DefensesOnOwnRoutes = 0;
		int32 DefenseCount = 0;
		TMap<int32, double> DefenseRanges;
		double CoreMaxRadius = 0.;
		double CoreMeanRadius = 0.;
		double CoreFootprintArea = 0.;
		double CoreHullArea = 0.;
	};

	bool TryLocateGround(const UWorld& World, const FVector& Position, FVector& Ground)
	{
		const FVector VerticalTrace(0, 0, 50000);
		FHitResult Hit;
		if (not World.LineTraceSingleByChannel(Hit, Position + VerticalTrace, Position - VerticalTrace, COLLISION_TRACE_LANDSCAPE))
		{
			return false;
		}
		Ground = Hit.ImpactPoint;
		return true;
	}

	void StartGame(UWorld& World)
	{
		if (URTSGameInstance* Instance = World.GetGameInstance<URTSGameInstance>(); Instance && not Instance->GetHasPlayerFaction())
		{
			Instance->SetPlayerFaction(ERTSFaction::GerStrikeDivision);
		}
		ACPPController* Player = Cast<ACPPController>(World.GetFirstPlayerController());
		if (not IsValid(Player))
		{
			return;
		}
		if (UPlayerStartGameControl* Start = Player->FindComponentByClass<UPlayerStartGameControl>();
			IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
		{
			Start->PlayerStartedGame();
		}
		if (Player->GetIsGameOnPause())
		{
			Player->PauseAndLockGame(false);
			Player->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		}
	}

	bool SpawnResourcePair(UWorld& World, const FVector& Site)
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(ResourcePaths); ++Index)
		{
			FVector Ground;
			UClass* ResourceClass = LoadClass<ACPPResourceMaster>(nullptr, ResourcePaths[Index]);
			if (not IsValid(ResourceClass) || not TryLocateGround(World, Site + PatchOffsets[Index], Ground))
			{
				return false;
			}
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (not IsValid(World.SpawnActor<ACPPResourceMaster>(ResourceClass, Ground, FRotator::ZeroRotator, Parameters)))
			{
				return false;
			}
		}
		return true;
	}

	/** A deployed, invulnerable human HQ far from the base: the defense lines need a hostile structure to face. */
	TOptional<FVector> SpawnHostileHQ(UWorld& World, const FVector& BaseAnchor)
	{
		UClass* HQClass = LoadClass<ANomadicVehicle>(nullptr, HostileHQPath);
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (not IsValid(HQClass) || not IsValid(Navigation))
		{
			return {};
		}
		for (const FVector& Offset : HostileHQOffsets)
		{
			FVector Ground;
			FNavLocation Projected;
			if (not TryLocateGround(World, BaseAnchor + Offset, Ground)
				|| not Navigation->ProjectPointToNavigation(Ground, Projected, FVector(500, 500, 1000)))
			{
				continue;
			}
			const FTransform SpawnTransform(FRotator::ZeroRotator, Ground);
			ANomadicVehicle* HQ = World.SpawnActorDeferred<ANomadicVehicle>(
				HQClass, SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (not IsValid(HQ))
			{
				return {};
			}
			if (const FBoolProperty* StartAsBuilding = FindFProperty<FBoolProperty>(
				ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding")))
			{
				StartAsBuilding->SetPropertyValue_InContainer(HQ, true);
			}
			HQ->FinishSpawning(SpawnTransform);
			// The map's own ML-20 pits would shell it; it only gives the AI a direction to face.
			const FBoolProperty* Invulnerable = FindFProperty<FBoolProperty>(UHealthComponent::StaticClass(), TEXT("bIsInvulnerable"));
			if (UHealthComponent* Health = HQ->GetHealthComponent(); Invulnerable != nullptr && IsValid(Health))
			{
				Invulnerable->SetPropertyValue_InContainer(Health, true);
			}
			return Ground;
		}
		return {};
	}

	struct FProfile
	{
		ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;
		ESkirmishBuildFocus Focus = ESkirmishBuildFocus::Normal;
	};

	FProfile ParseProfile(FString& OutName)
	{
		OutName = TEXT("Balanced");
		FParse::Value(FCommandLine::Get(), TEXT("SkirmishBaseLayoutProfile="), OutName);
		FProfile Profile;
		if (OutName == TEXT("Defensive")) { Profile.Personality = ESkirmishPersonality::Defensive; }
		else if (OutName == TEXT("Aggressive")) { Profile.Personality = ESkirmishPersonality::Aggressive; }
		else if (OutName == TEXT("Turtle")) { Profile.Focus = ESkirmishBuildFocus::Turtle; }
		else if (OutName == TEXT("Heavy")) { Profile.Focus = ESkirmishBuildFocus::HeavyTankRoller; }
		else if (OutName == TEXT("Tank")) { Profile.Focus = ESkirmishBuildFocus::TankLover; }
		else if (OutName == TEXT("Steamroller")) { Profile.Personality = ESkirmishPersonality::Steamroller; }
		else { OutName = TEXT("Balanced"); }
		return Profile;
	}

	ARecastNavMesh* FindNavMesh(UWorld& World, const FName AgentName)
	{
		ARecastNavMesh* Fallback = nullptr;
		for (TActorIterator<ARecastNavMesh> It(&World); It; ++It)
		{
			if (It->GetConfig().Name == AgentName)
			{
				return *It;
			}
			Fallback = Fallback ? Fallback : *It;
		}
		return Fallback;
	}

	bool IsAliveStructure(AActor& Actor, const int32 Player)
	{
		return Actor.IsUnitAlive() && FRTSPlayers::GetOwningPlayerOfActor(&Actor) == Player;
	}

	void CollectStructures(UWorld& World, FPlayerLayout& Layout)
	{
		for (TActorIterator<ABuildingExpansion> It(&World); It; ++It)
		{
			if (not IsAliveStructure(**It, Layout.Player))
			{
				continue;
			}
			FStructure Structure;
			Structure.Actor = *It;
			Structure.Name = GetStructureName(**It);
			Structure.Location = It->GetActorLocation();
			Structure.Yaw = It->GetActorRotation().Yaw;
			Structure.bDefense = IsDefense(It->GetBuildingExpansionType());
			Structure.bStanding = It->GetIsStanding();
			Structure.bWall = It->ActorHasTag(SkirmishWalls::WallPieceTag);
			Structure.bGate = Structure.bWall && Structure.Name.Contains(TEXT("Gate"));
			Structure.Boxes = CollectFootprint(**It);
			const int32 Index = Layout.Structures.Add(Structure);
			if (const USovietRefineryComponent* Refinery = It->FindComponentByClass<USovietRefineryComponent>())
			{
				if (AResourceUnloadStation* Station = Refinery->GetUnloadStation())
				{
					FStructure StationStructure;
					StationStructure.Actor = Station;
					StationStructure.Name = TEXT("UnloadStation");
					StationStructure.Location = Station->GetActorLocation();
					StationStructure.Yaw = Station->GetActorRotation().Yaw;
					StationStructure.bStanding = true;
					StationStructure.PartOf = Index;
					StationStructure.Boxes = CollectFootprint(*Station);
					Layout.Structures.Add(StationStructure);
				}
			}
			TInlineComponentArray<UFuelDeliveryNodeComponent*> Nodes(*It);
			for (const UFuelDeliveryNodeComponent* Node : Nodes)
			{
				Layout.FuelNodes.Add({Node->GetComponentLocation(), UEnum::GetValueAsString(Node->GetNodeRole())});
			}
		}
		for (TActorIterator<ANomadicVehicle> It(&World); It; ++It)
		{
			if (not IsAliveStructure(**It, Layout.Player) || It->GetNomadicStatus() != ENomadStatus::Building)
			{
				continue;
			}
			FStructure Structure;
			Structure.Actor = *It;
			Structure.Name = GetStructureName(**It);
			Structure.Location = It->GetActorLocation();
			Structure.Yaw = It->GetActorRotation().Yaw;
			Structure.bStanding = true;
			Structure.Boxes = CollectFootprint(**It);
			Layout.Structures.Add(Structure);
		}
		for (TActorIterator<ARTSFieldTrench> It(&World); It; ++It)
		{
			if (FRTSPlayers::GetOwningPlayerOfActor(*It) != Layout.Player)
			{
				continue;
			}
			TArray<FVector2D> Pieces;
			for (const FFieldTrenchPieceRuntime& Piece : It->GetPieces())
			{
				Pieces.Add(FVector2D(Piece.GroundTransform.GetLocation()));
			}
			Layout.Trenches.Add(Pieces);
			Layout.TrenchActors.Add(*It);
		}
	}

	/** The defense lines' own trenches: a trench may not report the AI as its owner. */
	void CollectLineTrenches(const ASkirmishEnemyController& Controller, FPlayerLayout& Layout)
	{
		const USkirmishDefenseLineComponent* Lines = Controller.FindComponentByClass<USkirmishDefenseLineComponent>();
		if (not IsValid(Lines))
		{
			return;
		}
		for (const FSkirmishDefenseSite& Site : Lines->GetSites())
		{
			for (const FSkirmishDefenseLine& Line : Site.Lines)
			{
				const ARTSFieldTrench* Trench = Line.Trench.Get();
				if (not IsValid(Trench) || Layout.TrenchActors.Contains(Trench))
				{
					continue;
				}
				TArray<FVector2D> Pieces;
				for (const FFieldTrenchPieceRuntime& Piece : Trench->GetPieces())
				{
					Pieces.Add(FVector2D(Piece.GroundTransform.GetLocation()));
				}
				Layout.Trenches.Add(Pieces);
				Layout.TrenchActors.Add(Trench);
			}
		}
	}

	/** @return The part of the road farther along it than Skip from its start. */
	TArray<FVector> ClipRoadStart(const TArray<FVector>& Road, const double Skip)
	{
		TArray<FVector> Clipped;
		double Walked = 0.;
		for (int32 Index = 1; Index < Road.Num(); ++Index)
		{
			const double Length = FVector::Dist2D(Road[Index - 1], Road[Index]);
			if (Clipped.IsEmpty() && Walked + Length > Skip && Length > KINDA_SMALL_NUMBER)
			{
				Clipped.Add(FMath::Lerp(Road[Index - 1], Road[Index], (Skip - Walked) / Length));
			}
			if (not Clipped.IsEmpty())
			{
				Clipped.Add(Road[Index]);
			}
			Walked += Length;
		}
		return Clipped;
	}

	double DistanceToPolyline(const FVector2D& Point, const TArray<FVector>& Line)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 1; Index < Line.Num(); ++Index)
		{
			const FVector2D Closest = FMath::ClosestPointOnSegment2D(Point, FVector2D(Line[Index - 1]), FVector2D(Line[Index]));
			Best = FMath::Min(Best, FVector2D::Distance(Point, Closest));
		}
		return Best;
	}

	/** @return The structure (other than the own one and its parts) one of whose boxes overlaps the lane box. */
	TArray<FString> FindLaneBlockers(const FPlayerLayout& Layout, const FLayoutBox& Lane, const int32 Own)
	{
		TArray<FString> Blockers;
		for (int32 Index = 0; Index < Layout.Structures.Num(); ++Index)
		{
			const FStructure& Other = Layout.Structures[Index];
			if (Index == Own || Other.PartOf == Own)
			{
				continue;
			}
			for (const FLayoutBox& Box : Other.Boxes)
			{
				if (BoxesOverlap(Lane, Box, 0.))
				{
					Blockers.AddUnique(Other.Name);
					break;
				}
			}
		}
		for (const TArray<FVector2D>& Trench : Layout.Trenches)
		{
			if (Trench.ContainsByPredicate([&Lane](const FVector2D& Piece) { return Lane.Contains(Piece, TrenchClearance); }))
			{
				Blockers.AddUnique(TEXT("Trench"));
			}
		}
		return Blockers;
	}

	double GetPathLength(const TArray<FVector>& Points)
	{
		double Length = 0.;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Length += FVector::Dist2D(Points[Index - 1], Points[Index]);
		}
		return Length;
	}

	/** Where units leaving the base head: beyond the farthest structure, towards the threat when one is known. */
	FVector GetOutsidePoint(const FPlayerLayout& Layout, const TOptional<FVector>& Threat, const double Radius, const int32 Index)
	{
		const double BaseYaw = Threat.IsSet() ? (Threat.GetValue() - Layout.Home).Rotation().Yaw : 0.;
		const FRotator Bearing(0., BaseYaw + Index * 45., 0.);
		return Layout.Home + Bearing.Vector() * Radius;
	}

	void CheckExits(UWorld& World, FPlayerLayout& Layout, const TOptional<FVector>& Threat)
	{
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		ARecastNavMesh* VehicleNav = FindNavMesh(World, TEXT("HeavyTank"));
		ARecastNavMesh* InfantryNav = FindNavMesh(World, TEXT("Character"));
		double FarthestStructure = 0.;
		for (const FStructure& Structure : Layout.Structures)
		{
			const double Distance = FVector::Dist2D(Structure.Location, Layout.Home);
			if (Distance < CoreRadius)
			{
				FarthestStructure = FMath::Max(FarthestStructure, Distance);
			}
		}
		const double OutsideRadius = FarthestStructure + ExitOutsideMargin;
		for (int32 Index = 0; Index < Layout.Structures.Num(); ++Index)
		{
			const AActor* Actor = Layout.Structures[Index].Actor.Get();
			const UEnemyBuildingTrainerComponent* Trainer = IsValid(Actor) ? Actor->FindComponentByClass<UEnemyBuildingTrainerComponent>() : nullptr;
			if (not IsValid(Trainer))
			{
				continue;
			}
			FExit Exit;
			Exit.Structure = Index;
			Exit.Transform = Trainer->GetExitTransform();
			Exit.bVehicle = Trainer->TrainerKind != EEnemyBuildingTrainerKind::Infantry;
			// The planner turns the door by the exit it reads from the Blueprint: it must be where the trainer puts units.
			if (const TOptional<SkirmishSiteChecks::FTrainingExitPose> Planned =
				SkirmishSiteChecks::FindTrainingExitPose(Actor->GetClass(), 0.))
			{
				const FTransform Predicted = Planned->Transform * Actor->GetActorTransform();
				const double Offset = FVector::Dist2D(Predicted.GetLocation(), Exit.Transform.GetLocation());
				const double YawError = FMath::Abs(FRotator::NormalizeAxis(Predicted.Rotator().Yaw - Exit.Transform.Rotator().Yaw));
				if (Offset > ExitPoseToleranceCm || YawError > ExitPoseToleranceDegrees)
				{
					Layout.Issues.Add(FString::Printf(TEXT("exit_pose_mismatch building=%s offset_cm=%.0f yaw_error=%.0f"),
					                                  *Layout.Structures[Index].Name, Offset, YawError));
				}
			}
			const double LaneLength = Exit.bVehicle ? VehicleExitLaneLength : InfantryExitLaneLength;
			const double LaneHalfWidth = Exit.bVehicle ? VehicleExitLaneHalfWidth : InfantryExitLaneHalfWidth;
			const FRotator Facing(0., Exit.Transform.Rotator().Yaw, 0.);
			// The lane starts a metre out, past the door frame of the own building.
			const FVector LaneCentre = Exit.Transform.GetLocation() + Facing.Vector() * (100. + LaneLength * 0.5);
			Exit.LaneBlockers = FindLaneBlockers(Layout, MakeBox(LaneCentre, Facing, FVector2D(LaneLength * 0.5, LaneHalfWidth)), Index);
			ARecastNavMesh* NavMesh = Exit.bVehicle ? VehicleNav : InfantryNav;
			FNavLocation From;
			if (IsValid(Navigation) && IsValid(NavMesh)
				&& Navigation->ProjectPointToNavigation(Exit.Transform.GetLocation(), From, FVector(300, 300, 500), NavMesh))
			{
				Exit.bOnNav = true;
				// Towards the threat first, then round the compass: an exit facing into the base must go round, and that shows.
				for (int32 Bearing = 0; Bearing < 8 && not Exit.bPathFound; ++Bearing)
				{
					FNavLocation To;
					if (not Navigation->ProjectPointToNavigation(GetOutsidePoint(Layout, Threat, OutsideRadius, Bearing), To,
					                                             FVector(1500, 1500, 2000), NavMesh))
					{
						continue;
					}
					const FPathFindingResult Result = Navigation->FindPathSync(
						FPathFindingQuery(nullptr, *NavMesh, From.Location, To.Location, NavMesh->GetDefaultQueryFilter()));
					if (Result.IsSuccessful() && Result.Path.IsValid() && not Result.IsPartial())
					{
						Exit.bPathFound = true;
						for (const FNavPathPoint& Point : Result.Path->GetPathPoints())
						{
							Exit.Path.Add(Point.Location);
						}
						Exit.PathLength = GetPathLength(Exit.Path);
						Exit.Straight = FVector::Dist2D(From.Location, To.Location);
					}
				}
			}
			const FString& Name = Layout.Structures[Index].Name;
			if (not Exit.LaneBlockers.IsEmpty())
			{
				Layout.Issues.Add(FString::Printf(TEXT("exit_lane_blocked building=%s by=%s"), *Name, *FString::Join(Exit.LaneBlockers, TEXT(","))));
			}
			if (not Exit.bOnNav)
			{
				Layout.Issues.Add(FString::Printf(TEXT("exit_off_navmesh building=%s"), *Name));
			}
			else if (not Exit.bPathFound)
			{
				Layout.Issues.Add(FString::Printf(TEXT("exit_no_path_out building=%s"), *Name));
			}
			else if (Exit.Straight > 0. && Exit.PathLength / Exit.Straight > MaxExitDetourRatio)
			{
				Layout.Issues.Add(FString::Printf(TEXT("exit_detour building=%s ratio=%.2f"), *Name, Exit.PathLength / Exit.Straight));
			}
			Layout.Exits.Add(Exit);
		}
	}

	void CheckOverlaps(FPlayerLayout& Layout)
	{
		for (int32 First = 0; First < Layout.Structures.Num(); ++First)
		{
			for (int32 Second = First + 1; Second < Layout.Structures.Num(); ++Second)
			{
				const FStructure& A = Layout.Structures[First];
				const FStructure& B = Layout.Structures[Second];
				// Neighbouring wall pieces overlap at their joints by design.
				if (A.PartOf == Second || B.PartOf == First || (A.bWall && B.bWall))
				{
					continue;
				}
				const bool bOverlap = A.Boxes.ContainsByPredicate([&B](const FLayoutBox& BoxA)
				{
					return B.Boxes.ContainsByPredicate([&BoxA](const FLayoutBox& BoxB) { return BoxesOverlap(BoxA, BoxB, 10.); });
				});
				if (bOverlap)
				{
					Layout.Issues.Add(FString::Printf(TEXT("overlap a=%s b=%s"), *A.Name, *B.Name));
				}
			}
		}
		for (const FStructure& Structure : Layout.Structures)
		{
			if (Structure.bDefense)
			{
				// Pits join their trench on purpose.
				continue;
			}
			for (const TArray<FVector2D>& Trench : Layout.Trenches)
			{
				const bool bInside = Trench.ContainsByPredicate([&Structure](const FVector2D& Piece)
				{
					return Structure.Boxes.ContainsByPredicate([&Piece](const FLayoutBox& Box) { return Box.Contains(Piece, TrenchClearance); });
				});
				if (bInside)
				{
					Layout.Issues.Add(FString::Printf(TEXT("trench_in_structure building=%s at=%s"), *Structure.Name,
					                                  *Structure.Location.ToCompactString()));
					break;
				}
			}
		}
	}

	void CheckHarvestLanes(UWorld& World, FPlayerLayout& Layout)
	{
		TArray<FVector> Fields;
		for (TActorIterator<ACPPResourceMaster> It(&World); It; ++It)
		{
			const UResourceComponent* Resources = It->GetResourceComponent();
			if (IsValid(Resources) && Resources->GetTotalAmount() > 0)
			{
				Fields.Add(It->GetActorLocation());
			}
		}
		for (int32 Index = 0; Index < Layout.Structures.Num(); ++Index)
		{
			const FStructure& Station = Layout.Structures[Index];
			if (Station.PartOf == INDEX_NONE)
			{
				continue;
			}
			for (const FVector& Field : Fields)
			{
				if (FVector::Dist2D(Field, Station.Location) > ResourceServiceRadius)
				{
					continue;
				}
				for (int32 Other = 0; Other < Layout.Structures.Num(); ++Other)
				{
					const FStructure& Blocker = Layout.Structures[Other];
					if (Other == Index || Other == Station.PartOf || Blocker.PartOf == Station.PartOf || Blocker.bGate)
					{
						continue;
					}
					const bool bHit = Blocker.Boxes.ContainsByPredicate([&](const FLayoutBox& Box)
					{
						return SegmentHitsBox(FVector2D(Station.Location), FVector2D(Field), Box);
					});
					if (bHit)
					{
						Layout.Issues.Add(FString::Printf(TEXT("harvest_lane_blocked field=%s station=%s by=%s at=%s"),
						                                  *Field.ToCompactString(), *Station.Location.ToCompactString(),
						                                  *Blocker.Name, *Blocker.Location.ToCompactString()));
					}
				}
			}
		}
	}

	void CheckRoadsAndFacing(const ASkirmishEnemyController& Controller, FPlayerLayout& Layout, const TOptional<FVector>& Threat)
	{
		const USkirmishDefenseLineComponent* Lines = Controller.FindComponentByClass<USkirmishDefenseLineComponent>();
		TArray<TArray<FVector>> CheckedRoads;
		if (IsValid(Lines))
		{
			for (const FSkirmishDefenseSite& Site : Lines->GetSites())
			{
				for (const TArray<FVector>& Road : Site.ApproachPaths)
				{
					Layout.ApproachRoads.Add(Road);
					TArray<FVector> Clipped = ClipRoadStart(Road, RoadIgnoredFromStart);
					if (Clipped.Num() >= 2)
					{
						CheckedRoads.Add(MoveTemp(Clipped));
					}
				}
			}
		}
		// A defense faces out of the perimeter it guards: home's, or an outpost's.
		TArray<FVector> Anchors = {Layout.Home};
		for (const FStructure& Structure : Layout.Structures)
		{
			if (Structure.Name == TEXT("BTX_RusLongCamoBunker"))
			{
				Anchors.Add(Structure.Location);
			}
		}
		for (const FStructure& Structure : Layout.Structures)
		{
			if (Structure.bDefense)
			{
				const FVector* Anchor = &Anchors[0];
				for (const FVector& Candidate : Anchors)
				{
					if (FVector::DistSquared2D(Candidate, Structure.Location) < FVector::DistSquared2D(*Anchor, Structure.Location))
					{
						Anchor = &Candidate;
					}
				}
				// Out of the perimeter, along one of its approaches, or at the known threat: a pit aimed at the enemy
				// across its own outpost is fine; one aimed at none of these faces into the base.
				TArray<FVector2D> GoodWays = {FVector2D(Structure.Location - *Anchor).GetSafeNormal()};
				if (Threat.IsSet())
				{
					GoodWays.Add(FVector2D(Threat.GetValue() - Structure.Location).GetSafeNormal());
				}
				if (IsValid(Lines))
				{
					for (const FVector& Approach : Lines->GetApproachTargets(*Anchor))
					{
						GoodWays.Add(FVector2D(Approach - Structure.Location).GetSafeNormal());
					}
				}
				const FVector2D Forward = FVector2D(FRotator(0., Structure.Yaw, 0.).Vector());
				double Degrees = 180.;
				for (const FVector2D& Way : GoodWays)
				{
					if (not Way.IsNearlyZero())
					{
						Degrees = FMath::Min(Degrees, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(Way, Forward), -1., 1.))));
					}
				}
				if (Degrees > MaxDefenseInwardDegrees)
				{
					Layout.Issues.Add(FString::Printf(TEXT("defense_faces_inward building=%s degrees=%.0f"), *Structure.Name, Degrees));
				}
				continue;
			}
			// The roads of a site are planned once its core stands (home: barracks, factory, refinery; expansion: outpost
			// and refinery), as navigation paths around those buildings: they run close past them by design.
			static const TSet<FString> RoadPlannedAround = {TEXT("UnloadStation"), TEXT("BTX_RusBarracks"),
				TEXT("BTX_RusFactory"), TEXT("BTX_RusIndustrialRefinery"), TEXT("BTX_RusLongCamoBunker")};
			// The wall ring crosses the approach roads by design; its gates are put where the lanes are clear.
			if (RoadPlannedAround.Contains(Structure.Name) || Structure.bWall)
			{
				continue;
			}
			const bool bOnRoad = Structure.Boxes.ContainsByPredicate([&CheckedRoads](const FLayoutBox& Box)
			{
				TArray<FVector2D> Samples = Box.Corners();
				Samples.Add(Box.Centre);
				return CheckedRoads.ContainsByPredicate([&Samples](const TArray<FVector>& Road)
				{
					return Samples.ContainsByPredicate([&Road](const FVector2D& Sample)
					{
						return DistanceToPolyline(Sample, Road) < RoadClearance;
					});
				});
			});
			if (bOnRoad)
			{
				Layout.Issues.Add(FString::Printf(TEXT("on_approach_road building=%s"), *Structure.Name));
			}
		}
	}

	/**
	 * A navmesh route that keeps going when one search runs out of nodes (the project's search budget), as units do.
	 * @return The points from From towards To; bOutPartial when it still ends short of To.
	 */
	TArray<FVector> FindStagedPath(UWorld& World, ARecastNavMesh* NavMesh, const FVector& From, const FVector& To, bool& bOutPartial)
	{
		constexpr int32 MaxStages = 8;
		constexpr double MinStageProgress = 500.;
		TArray<FVector> Points;
		bOutPartial = true;
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (not IsValid(Navigation) || not IsValid(NavMesh))
		{
			return Points;
		}
		// Both ends usually stand in a building's navmesh hole (an HQ, an outpost bunker): search from the nearest navmesh.
		const FVector EndSearchExtent(3000., 3000., 1500.);
		FNavLocation ProjectedFrom;
		FNavLocation ProjectedTo;
		if (not Navigation->ProjectPointToNavigation(From, ProjectedFrom, EndSearchExtent, NavMesh)
			|| not Navigation->ProjectPointToNavigation(To, ProjectedTo, EndSearchExtent, NavMesh))
		{
			return Points;
		}
		FVector Start = ProjectedFrom.Location;
		const FVector Goal = ProjectedTo.Location;
		for (int32 Stage = 0; Stage < MaxStages; ++Stage)
		{
			const FPathFindingResult Result = Navigation->FindPathSync(
				FPathFindingQuery(nullptr, *NavMesh, Start, Goal, NavMesh->GetDefaultQueryFilter()));
			if (not Result.IsSuccessful() || not Result.Path.IsValid() || Result.Path->GetPathPoints().Num() < 2)
			{
				break;
			}
			for (const FNavPathPoint& Point : Result.Path->GetPathPoints())
			{
				if (Points.IsEmpty() || FVector::DistSquared(Points.Last(), Point.Location) > 1.)
				{
					Points.Add(Point.Location);
				}
			}
			if (not Result.IsPartial())
			{
				bOutPartial = false;
				break;
			}
			if (FVector::Dist2D(Start, Goal) - FVector::Dist2D(Points.Last(), Goal) < MinStageProgress)
			{
				break;
			}
			Start = Points.Last();
		}
		return Points;
	}

	double PointBoxDistance(const FVector2D& Point, const FLayoutBox& Box)
	{
		const FVector2D Offset = Point - Box.Centre;
		const double OutX = FMath::Max(FMath::Abs(FVector2D::DotProduct(Offset, Box.AxisX)) - Box.Half.X, 0.);
		const double OutY = FMath::Max(FMath::Abs(FVector2D::DotProduct(Offset, Box.AxisY)) - Box.Half.Y, 0.);
		return FMath::Sqrt(OutX * OutX + OutY * OutY);
	}

	/** Points every RouteSampleStep along the route, with the distance walked from its start. */
	TArray<TPair<FVector2D, double>> SampleRoute(const TArray<FVector>& Route)
	{
		TArray<TPair<FVector2D, double>> Samples;
		double Walked = 0.;
		for (int32 Index = 1; Index < Route.Num(); ++Index)
		{
			const FVector2D Start(Route[Index - 1]);
			const FVector2D End(Route[Index]);
			const double Length = FVector2D::Distance(Start, End);
			for (double Along = 0.; Along < Length; Along += RouteSampleStep)
			{
				Samples.Add({FMath::Lerp(Start, End, Along / Length), Walked + Along});
			}
			Walked += Length;
		}
		if (not Route.IsEmpty())
		{
			Samples.Add({FVector2D(Route.Last()), Walked});
		}
		return Samples;
	}

	double GetDefenseRange(const AActor* Actor)
	{
		double Range = 0.;
		if (Actor != nullptr)
		{
			TArray<AActor*> Attached;
			Actor->GetAttachedActors(Attached, true, true);
			for (const AActor* Child : Attached)
			{
				if (const ACPPTurretsMaster* Turret = Cast<ACPPTurretsMaster>(Child))
				{
					Range = FMath::Max(Range, static_cast<double>(Turret->GetMaxWeaponRange()));
				}
			}
		}
		return Range > 0. ? Range : DefaultDefenseRange;
	}

	bool IsRouteDefense(const FStructure& Structure)
	{
		return Structure.bDefense || Structure.Name == TEXT("BTX_RusLongCamoBunker");
	}

	/**
	 * Traces a medium tank's navmesh route from every hostile origin to the home, then finds what an attack along it
	 * meets first and which defenses reach its approach. Independent of the planner's own idea of the approaches.
	 */
	void CheckRoutes(UWorld& World, FPlayerLayout& Layout, const TArray<FLayoutRouteOrigin>& Origins)
	{
		ARecastNavMesh* NavMesh = FindNavMesh(World, RouteAgent);
		const double EntryRadius = FMath::Max(RouteMinEntryRadius, Layout.CoreMaxRadius + RouteEntryMargin);
		// The home and every outpost away from it are attacked along their own routes.
		TArray<FVector> Anchors = {Layout.Home};
		for (const FStructure& Structure : Layout.Structures)
		{
			if (Structure.Name == TEXT("BTX_RusLongCamoBunker") && FVector::Dist2D(Structure.Location, Layout.Home) > CoreRadius)
			{
				Anchors.Add(Structure.Location);
			}
		}
		const auto NearestAnchor = [&Anchors](const FVector& Location)
		{
			int32 Best = 0;
			for (int32 Index = 1; Index < Anchors.Num(); ++Index)
			{
				if (FVector::DistSquared2D(Location, Anchors[Index]) < FVector::DistSquared2D(Location, Anchors[Best]))
				{
					Best = Index;
				}
			}
			return Best;
		};
		for (int32 Index = 0; Index < Layout.Structures.Num(); ++Index)
		{
			if (Layout.Structures[Index].bDefense)
			{
				++Layout.DefenseCount;
				Layout.DefenseRanges.Add(Index, GetDefenseRange(Layout.Structures[Index].Actor.Get()));
			}
		}
		TSet<int32> OnHomeRoutes;
		TSet<int32> OnOwnRoutes;
		for (int32 AnchorIndex = 0; AnchorIndex < Anchors.Num(); ++AnchorIndex)
		{
			const FVector& Anchor = Anchors[AnchorIndex];
			const bool bHome = AnchorIndex == 0;
			const double AnchorEntryRadius = bHome ? EntryRadius : RouteMinEntryRadius;
			for (const FLayoutRouteOrigin& Origin : Origins)
			{
				if (not FRTSPlayers::AreHostile(Origin.Player, Layout.Player))
				{
					continue;
				}
				FLayoutRoute Route;
				Route.bHome = bHome;
				Route.Label = bHome ? Origin.Label : FString::Printf(TEXT("%s>outpost%d"), *Origin.Label, AnchorIndex);
				Route.Points = {Origin.Location, Anchor};
				const TArray<FVector> NavPoints = FindStagedPath(World, NavMesh, Origin.Location, Anchor, Route.bPartial);
				if (NavPoints.Num() >= 2)
				{
					Route.Points = NavPoints;
					// A base keeps tanks out of its core: the route then stops at its edge; the attack carries on inside.
					if (FVector::Dist2D(Route.Points.Last(), Anchor) > 100.)
					{
						Route.Points.Add(Anchor);
					}
				}
				const TArray<TPair<FVector2D, double>> Samples = SampleRoute(Route.Points);
				double EntryAlong = 0.;
				for (const TPair<FVector2D, double>& Sample : Samples)
				{
					if (FVector2D::Distance(Sample.Key, FVector2D(Anchor)) <= AnchorEntryRadius)
					{
						EntryAlong = Sample.Value;
						Route.Entry = FVector(Sample.Key, 0.);
						break;
					}
				}
				// What the attack meets first, and where it reaches the core's buildings.
				double FirstAlong = TNumericLimits<double>::Max();
				double CoreAlong = Samples.IsEmpty() ? 0. : Samples.Last().Value;
				for (const FStructure& Structure : Layout.Structures)
				{
					// An attack meets the wall ring first by design; the routes judge the buildings behind it.
					if (Structure.PartOf != INDEX_NONE || Structure.Boxes.IsEmpty() || Structure.bWall)
					{
						continue;
					}
					for (const TPair<FVector2D, double>& Sample : Samples)
					{
						double Distance = TNumericLimits<double>::Max();
						for (const FLayoutBox& Box : Structure.Boxes)
						{
							Distance = FMath::Min(Distance, PointBoxDistance(Sample.Key, Box));
						}
						if (Distance > RouteContactDistance)
						{
							continue;
						}
						if (Sample.Value < FirstAlong)
						{
							FirstAlong = Sample.Value;
							Route.FirstContact = Structure.Name;
							Route.bFirstContactDefense = IsRouteDefense(Structure);
						}
						if (bHome && not IsRouteDefense(Structure) && FVector::Dist2D(Structure.Location, Layout.Home) <= CoreRadius)
						{
							CoreAlong = FMath::Min(CoreAlong, Sample.Value);
						}
						break;
					}
				}
				const double StretchStart = FMath::Max(0., EntryAlong - RouteEntryMargin);
				for (int32 Index = 0; Index < Layout.Structures.Num(); ++Index)
				{
					const FStructure& Structure = Layout.Structures[Index];
					if (not Structure.bDefense || not Structure.bStanding)
					{
						continue;
					}
					const double Range = Layout.DefenseRanges.FindRef(Index);
					const bool bReaches = Samples.ContainsByPredicate([&](const TPair<FVector2D, double>& Sample)
					{
						return Sample.Value >= StretchStart && Sample.Value <= CoreAlong
							&& FVector2D::Distance(Sample.Key, FVector2D(Structure.Location)) <= Range;
					});
					if (not bReaches)
					{
						continue;
					}
					Route.Covering.Add(Structure.Name);
					if (bHome)
					{
						OnHomeRoutes.Add(Index);
					}
					if (NearestAnchor(Structure.Location) == AnchorIndex)
					{
						OnOwnRoutes.Add(Index);
					}
				}
				if (bHome && not Route.FirstContact.IsEmpty() && not Route.bFirstContactDefense)
				{
					Layout.Issues.Add(FString::Printf(TEXT("route_meets_core_first route=%s building=%s"), *Route.Label, *Route.FirstContact));
				}
				const int32 MinCovering = bHome ? MinRouteCoveringDefenses : MinOutpostRouteCoveringDefenses;
				if (Route.Covering.Num() < MinCovering)
				{
					Layout.Issues.Add(FString::Printf(TEXT("route_uncovered route=%s covering=%d"), *Route.Label, Route.Covering.Num()));
				}
				const FVector2D EntryDirection = FVector2D(Route.Entry - Anchor);
				UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT P%d route=%s partial=%d length_m=%.0f entry_yaw=%.0f first_contact=%s defense=%d covering=%d [%s]"),
				       Layout.Player, *Route.Label, Route.bPartial ? 1 : 0, (Samples.IsEmpty() ? 0. : Samples.Last().Value) / 100.,
				       FMath::RadiansToDegrees(FMath::Atan2(EntryDirection.Y, EntryDirection.X)),
				       Route.FirstContact.IsEmpty() ? TEXT("none") : *Route.FirstContact, Route.bFirstContactDefense ? 1 : 0,
				       Route.Covering.Num(), *FString::Join(Route.Covering, TEXT(",")));
				Layout.Routes.Add(MoveTemp(Route));
			}
		}
		Layout.DefensesOnRoutes = OnHomeRoutes.Num();
		Layout.DefensesOnOwnRoutes = OnOwnRoutes.Num();
		if (not Layout.Routes.IsEmpty() && Layout.DefenseCount > 0
			&& Layout.DefensesOnOwnRoutes < MinDefensesOnRoutesShare * Layout.DefenseCount)
		{
			Layout.Issues.Add(FString::Printf(TEXT("defenses_off_routes on=%d of=%d"), Layout.DefensesOnOwnRoutes, Layout.DefenseCount));
		}
	}

	double PolygonArea(const TArray<FVector2D>& Points)
	{
		double Area = 0.;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FVector2D& A = Points[Index];
			const FVector2D& B = Points[(Index + 1) % Points.Num()];
			Area += A.X * B.Y - B.X * A.Y;
		}
		return FMath::Abs(Area) * 0.5;
	}

	TArray<FVector2D> ConvexHull(TArray<FVector2D> Points)
	{
		Points.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		if (Points.Num() < 3)
		{
			return Points;
		}
		const auto Cross = [](const FVector2D& O, const FVector2D& A, const FVector2D& B)
		{
			return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X);
		};
		TArray<FVector2D> Hull;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const int32 Start = Hull.Num();
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				const FVector2D& Point = Points[Pass == 0 ? Index : Points.Num() - 1 - Index];
				while (Hull.Num() >= Start + 2 && Cross(Hull[Hull.Num() - 2], Hull.Last(), Point) <= 0.)
				{
					Hull.Pop();
				}
				Hull.Add(Point);
			}
			Hull.Pop();
		}
		return Hull;
	}

	/** Spread of the base proper (no defenses, no outposts far away): how far it reaches and how much of it is empty. */
	void MeasureSpread(FPlayerLayout& Layout)
	{
		TArray<FVector2D> Corners;
		int32 Count = 0;
		for (const FStructure& Structure : Layout.Structures)
		{
			const double Distance = FVector::Dist2D(Structure.Location, Layout.Home);
			if (Structure.bDefense || Structure.PartOf != INDEX_NONE || Distance > CoreRadius)
			{
				continue;
			}
			++Count;
			Layout.CoreMaxRadius = FMath::Max(Layout.CoreMaxRadius, Distance);
			Layout.CoreMeanRadius += Distance;
			for (const FLayoutBox& Box : Structure.Boxes)
			{
				Layout.CoreFootprintArea += 4. * Box.Half.X * Box.Half.Y;
				Corners.Append(Box.Corners());
			}
		}
		Layout.CoreMeanRadius = Count > 0 ? Layout.CoreMeanRadius / Count : 0.;
		Layout.CoreHullArea = PolygonArea(ConvexHull(Corners));
	}

	void CheckBuildOrder(const ASkirmishEnemyController& Controller, FPlayerLayout& Layout)
	{
		if (Controller.GetIsStrikeDivision())
		{
			return;
		}
		for (const EBxp Type : SkirmishConstruction::MakeBuildOrder(Controller.GetBuildFocus(), Controller.GetPersonality()))
		{
			const FString Name = UEnum::GetValueAsString(Type).Replace(TEXT("EBuildingExpansionType::"), TEXT(""));
			const bool bStands = Layout.Structures.ContainsByPredicate([&Name](const FStructure& Structure)
			{
				return Structure.bStanding && Structure.Name == Name;
			});
			if (not bStands)
			{
				Layout.Missing.AddUnique(Name);
			}
		}
		for (const FString& Name : Layout.Missing)
		{
			Layout.Issues.Add(FString::Printf(TEXT("unbuilt type=%s"), *Name));
		}
	}

	TSharedPtr<FJsonValue> ToJson(const FVector2D& Point)
	{
		return MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{
			MakeShared<FJsonValueNumber>(FMath::RoundToDouble(Point.X)), MakeShared<FJsonValueNumber>(FMath::RoundToDouble(Point.Y))});
	}

	TSharedPtr<FJsonObject> ToJson(const FPlayerLayout& Layout)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetNumberField(TEXT("player"), Layout.Player);
		Object->SetStringField(TEXT("faction"), Layout.Faction);
		Object->SetStringField(TEXT("profile"), Layout.Profile);
		Object->SetField(TEXT("home"), ToJson(FVector2D(Layout.Home)));
		TArray<TSharedPtr<FJsonValue>> Structures;
		for (const FStructure& Structure : Layout.Structures)
		{
			TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
			Item->SetStringField(TEXT("name"), Structure.Name);
			Item->SetField(TEXT("at"), ToJson(FVector2D(Structure.Location)));
			Item->SetNumberField(TEXT("yaw"), FMath::RoundToDouble(Structure.Yaw));
			Item->SetBoolField(TEXT("defense"), Structure.bDefense);
			if (const double* Range = Layout.DefenseRanges.Find(&Structure - Layout.Structures.GetData()))
			{
				Item->SetNumberField(TEXT("range"), FMath::RoundToDouble(*Range));
			}
			Item->SetBoolField(TEXT("standing"), Structure.bStanding);
			Item->SetNumberField(TEXT("part_of"), Structure.PartOf);
			TArray<TSharedPtr<FJsonValue>> Boxes;
			for (const FLayoutBox& Box : Structure.Boxes)
			{
				TArray<TSharedPtr<FJsonValue>> Corners;
				for (const FVector2D& Corner : Box.Corners())
				{
					Corners.Add(ToJson(Corner));
				}
				Boxes.Add(MakeShared<FJsonValueArray>(Corners));
			}
			Item->SetArrayField(TEXT("boxes"), Boxes);
			TArray<TSharedPtr<FJsonValue>> Parts;
			for (const FLayoutBox& Box : Structure.Boxes)
			{
				Parts.Add(MakeShared<FJsonValueString>(Box.Part));
			}
			Item->SetArrayField(TEXT("box_parts"), Parts);
			Structures.Add(MakeShared<FJsonValueObject>(Item));
		}
		Object->SetArrayField(TEXT("structures"), Structures);
		TArray<TSharedPtr<FJsonValue>> Exits;
		for (const FExit& Exit : Layout.Exits)
		{
			TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
			const AActor* Owner = Layout.Structures[Exit.Structure].Actor.Get();
			Item->SetStringField(TEXT("building"), Layout.Structures[Exit.Structure].Name);
			Item->SetField(TEXT("at"), ToJson(FVector2D(Exit.Transform.GetLocation())));
			Item->SetNumberField(TEXT("yaw"), FMath::RoundToDouble(Exit.Transform.Rotator().Yaw));
			if (IsValid(Owner))
			{
				// The exit in the building's own frame: which wall units leave by.
				const FVector Local = Owner->GetActorTransform().InverseTransformPosition(Exit.Transform.GetLocation());
				Item->SetField(TEXT("local"), ToJson(FVector2D(Local)));
				Item->SetNumberField(TEXT("local_yaw"), FMath::RoundToDouble(FRotator::NormalizeAxis(Exit.Transform.Rotator().Yaw - Owner->GetActorRotation().Yaw)));
			}
			Item->SetBoolField(TEXT("vehicle"), Exit.bVehicle);
			Item->SetBoolField(TEXT("on_nav"), Exit.bOnNav);
			Item->SetBoolField(TEXT("path_found"), Exit.bPathFound);
			Item->SetNumberField(TEXT("path_length"), FMath::RoundToDouble(Exit.PathLength));
			Item->SetNumberField(TEXT("straight"), FMath::RoundToDouble(Exit.Straight));
			TArray<TSharedPtr<FJsonValue>> Path;
			for (const FVector& Point : Exit.Path)
			{
				Path.Add(ToJson(FVector2D(Point)));
			}
			Item->SetArrayField(TEXT("path"), Path);
			TArray<TSharedPtr<FJsonValue>> Blockers;
			for (const FString& Blocker : Exit.LaneBlockers)
			{
				Blockers.Add(MakeShared<FJsonValueString>(Blocker));
			}
			Item->SetArrayField(TEXT("lane_blockers"), Blockers);
			Exits.Add(MakeShared<FJsonValueObject>(Item));
		}
		Object->SetArrayField(TEXT("exits"), Exits);
		TArray<TSharedPtr<FJsonValue>> Trenches;
		for (const TArray<FVector2D>& Trench : Layout.Trenches)
		{
			TArray<TSharedPtr<FJsonValue>> Pieces;
			for (const FVector2D& Piece : Trench)
			{
				Pieces.Add(ToJson(Piece));
			}
			Trenches.Add(MakeShared<FJsonValueArray>(Pieces));
		}
		Object->SetArrayField(TEXT("trenches"), Trenches);
		TArray<TSharedPtr<FJsonValue>> Roads;
		for (const TArray<FVector>& Road : Layout.ApproachRoads)
		{
			TArray<TSharedPtr<FJsonValue>> Points;
			for (const FVector& Point : Road)
			{
				Points.Add(ToJson(FVector2D(Point)));
			}
			Roads.Add(MakeShared<FJsonValueArray>(Points));
		}
		Object->SetArrayField(TEXT("approach_roads"), Roads);
		TArray<TSharedPtr<FJsonValue>> Nodes;
		for (const TPair<FVector, FString>& Node : Layout.FuelNodes)
		{
			TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
			Item->SetField(TEXT("at"), ToJson(FVector2D(Node.Key)));
			Item->SetStringField(TEXT("role"), Node.Value);
			Nodes.Add(MakeShared<FJsonValueObject>(Item));
		}
		Object->SetArrayField(TEXT("fuel_nodes"), Nodes);
		TArray<TSharedPtr<FJsonValue>> Routes;
		for (const FLayoutRoute& Route : Layout.Routes)
		{
			TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
			Item->SetStringField(TEXT("label"), Route.Label);
			TArray<TSharedPtr<FJsonValue>> Points;
			for (const FVector& Point : Route.Points)
			{
				Points.Add(ToJson(FVector2D(Point)));
			}
			Item->SetArrayField(TEXT("points"), Points);
			Item->SetBoolField(TEXT("partial"), Route.bPartial);
			Item->SetField(TEXT("entry"), ToJson(FVector2D(Route.Entry)));
			Item->SetStringField(TEXT("first_contact"), Route.FirstContact);
			Item->SetBoolField(TEXT("first_contact_defense"), Route.bFirstContactDefense);
			TArray<TSharedPtr<FJsonValue>> Covering;
			for (const FString& Name : Route.Covering)
			{
				Covering.Add(MakeShared<FJsonValueString>(Name));
			}
			Item->SetArrayField(TEXT("covering"), Covering);
			Routes.Add(MakeShared<FJsonValueObject>(Item));
		}
		Object->SetArrayField(TEXT("routes"), Routes);
		Object->SetNumberField(TEXT("defenses_on_routes"), Layout.DefensesOnRoutes);
		Object->SetNumberField(TEXT("defenses_on_own_routes"), Layout.DefensesOnOwnRoutes);
		Object->SetNumberField(TEXT("defense_count"), Layout.DefenseCount);
		TArray<TSharedPtr<FJsonValue>> Issues;
		for (const FString& Issue : Layout.Issues)
		{
			Issues.Add(MakeShared<FJsonValueString>(Issue));
		}
		Object->SetArrayField(TEXT("issues"), Issues);
		Object->SetNumberField(TEXT("core_max_radius"), FMath::RoundToDouble(Layout.CoreMaxRadius));
		Object->SetNumberField(TEXT("core_mean_radius"), FMath::RoundToDouble(Layout.CoreMeanRadius));
		Object->SetNumberField(TEXT("core_footprint_m2"), FMath::RoundToDouble(Layout.CoreFootprintArea / 10000.));
		Object->SetNumberField(TEXT("core_hull_m2"), FMath::RoundToDouble(Layout.CoreHullArea / 10000.));
		return Object;
	}
}

void USkirmishBaseLayoutTestSubsystem::Tick(float DeltaSeconds)
{
	using namespace SkirmishBaseLayout;
	if (bM_Finished)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_FirstTickTime == 0.0)
	{
		M_FirstTickTime = Now;
	}
	if (Now - M_FirstTickTime < ReadinessDelay)
	{
		return;
	}
	UWorld& World = *GetWorld();
	if (not bM_Started)
	{
		if (not IsValid(World.GetFirstPlayerController()))
		{
			if (Now - M_FirstTickTime > StartTimeout)
			{
				Finish(TEXT("player_controller_unavailable"));
			}
			return;
		}
		StartGame(World);
		const bool bFixture = World.GetMapName().EndsWith(TEXT("RTS_ToCopySmall"));
		if (not (bFixture ? StartFixture() : StartPlacedControllers()))
		{
			Finish(TEXT("setup_failed"));
			return;
		}
		// -SkirmishBaseLayoutSpeed=1 to watch the base go up in real time; the measured run uses 4x.
		float Speed = TimeDilation;
		FParse::Value(FCommandLine::Get(), TEXT("SkirmishBaseLayoutSpeed="), Speed);
		UGameplayStatics::SetGlobalTimeDilation(&World, FMath::Clamp(Speed, 0.25f, 20.f));
		bM_Started = true;
		M_StartRealTime = Now;
		M_StartWorldTime = World.GetTimeSeconds();
		M_LastNewStructureTime = M_StartWorldTime;
		CollectRouteOrigins();
		SpawnProbes();
		return;
	}
	if (Now < M_NextCheck)
	{
		return;
	}
	M_NextCheck = Now + CheckInterval;
	const float GameNow = World.GetTimeSeconds();
	RecordCompletions(GameNow);
	constexpr float LateOriginSeconds = 90.f;
	if (GameNow - M_StartWorldTime < LateOriginSeconds)
	{
		CollectRouteOrigins();
		SpawnProbes();
	}
	UpdateProbes(GameNow);
	float MaxGameSeconds = DefaultMaxGameSeconds;
	FParse::Value(FCommandLine::Get(), TEXT("SkirmishBaseLayoutSeconds="), MaxGameSeconds);
	if (Now - M_LastStatus > StatusInterval)
	{
		M_LastStatus = Now;
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT status game_seconds=%.0f structures=%d"),
		       GameNow - M_StartWorldTime, M_FirstSeenStanding.Num());
	}
	if (GetIsSettled(GameNow))
	{
		Finish(TEXT("settled"));
	}
	else if (GameNow - M_StartWorldTime > MaxGameSeconds)
	{
		Finish(TEXT("time_limit"));
	}
}

bool USkirmishBaseLayoutTestSubsystem::StartFixture()
{
	using namespace SkirmishBaseLayout;
	UWorld& World = *GetWorld();
	FVector BaseAnchor;
	FVector HomeField;
	if (not TryLocateGround(World, FixtureBase, BaseAnchor) || not TryLocateGround(World, BaseAnchor + HomeFieldOffset, HomeField)
		|| not SpawnResourcePair(World, HomeField))
	{
		return false;
	}
	for (const FVector& Offset : ExpansionFieldOffsets)
	{
		FVector Field;
		if (TryLocateGround(World, BaseAnchor + Offset, Field) && SpawnResourcePair(World, Field))
		{
			break;
		}
	}
	const TOptional<FVector> HQ = SpawnHostileHQ(World, BaseAnchor);
	if (not HQ.IsSet())
	{
		return false;
	}
	M_HostileHQ = HQ.GetValue();
	for (int32 Slot = RTSPlayers::HumanPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
	{
		FRTSPlayers::SetPlayerTeam(Slot, Slot == RTSPlayers::HumanPlayer ? HumanTeam : AITeam);
	}
	FString ProfileName;
	const FProfile Profile = ParseProfile(ProfileName);
	const FTransform Transform(FRotator::ZeroRotator, BaseAnchor);
	ASkirmishEnemyController* Controller = World.SpawnActorDeferred<ASkirmishEnemyController>(
		ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Controller))
	{
		return false;
	}
	Controller->ConfigureSkirmishPlayer(FixturePlayer, false, Profile.Personality, Profile.Focus);
	Controller->FinishSpawning(Transform);
	bM_Rival = FParse::Param(FCommandLine::Get(), TEXT("SkirmishBaseLayoutRival"));
	if (bM_Rival && not SpawnRival(BaseAnchor))
	{
		return false;
	}
	UEnemyStrategicAIComponent* Economy = Controller->GetEnemyStrategicAIComponent();
	if (not IsValid(Economy))
	{
		return false;
	}
	Economy->AddBuildingPoints(BuildingPoints);
	M_Controllers.Add(Controller);
	M_Label = bM_Rival ? ProfileName + TEXT("_rival") : ProfileName;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT fixture P%d profile=%s base=%s hostile_hq=%s"), FixturePlayer,
	       *ProfileName, *BaseAnchor.ToCompactString(), *M_HostileHQ.ToCompactString());
	return true;
}

bool USkirmishBaseLayoutTestSubsystem::StartPlacedControllers()
{
	using namespace SkirmishBaseLayout;
	UWorld& World = *GetWorld();
	for (int32 Slot = RTSPlayers::HumanPlayer; Slot <= RTSPlayers::MaxPlayers; ++Slot)
	{
		FRTSPlayers::SetPlayerTeam(Slot, Slot == RTSPlayers::HumanPlayer ? HumanTeam : AITeam);
	}
	for (TActorIterator<ASkirmishEnemyController> It(&World); It; ++It)
	{
		UEnemyStrategicAIComponent* Economy = It->GetEnemyStrategicAIComponent();
		if (IsValid(Economy))
		{
			Economy->AddBuildingPoints(BuildingPoints);
		}
		M_Controllers.Add(*It);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT placed P%d strike=%d at=%s"), It->GetControlledPlayer(),
		       It->GetIsStrikeDivision() ? 1 : 0, *It->GetActorLocation().ToCompactString());
	}
	M_Label = TEXT("placed");
	bM_Rival = FParse::Param(FCommandLine::Get(), TEXT("SkirmishBaseLayoutRival"));
	if (bM_Rival)
	{
		// Every placed AI on its own team: each one's rivals are hostile starts too.
		int32 Team = AITeam;
		for (const TWeakObjectPtr<ASkirmishEnemyController>& Controller : M_Controllers)
		{
			FRTSPlayers::SetPlayerTeam(Controller->GetControlledPlayer(), Team);
			Team += Team + 1 == HumanTeam ? 2 : 1;
		}
		M_Label = TEXT("placed_rival");
	}
	return not M_Controllers.IsEmpty();
}

bool USkirmishBaseLayoutTestSubsystem::SpawnRival(const FVector& BaseAnchor)
{
	using namespace SkirmishBaseLayout;
	UWorld& World = *GetWorld();
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	for (const FVector& Offset : HostileHQOffsets)
	{
		FVector Ground;
		FNavLocation Projected;
		if (not TryLocateGround(World, BaseAnchor + Offset, Ground) || FVector::Dist2D(Ground, M_HostileHQ) < RivalHQSeparation
			|| not IsValid(Navigation) || not Navigation->ProjectPointToNavigation(Ground, Projected, FVector(500, 500, 1000)))
		{
			continue;
		}
		FRTSPlayers::SetPlayerTeam(RivalPlayer, RivalTeam);
		const FTransform Transform(FRotator::ZeroRotator, Ground);
		ASkirmishEnemyController* Rival = World.SpawnActorDeferred<ASkirmishEnemyController>(
			ASkirmishEnemyController::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (not IsValid(Rival))
		{
			return false;
		}
		Rival->ConfigureSkirmishPlayer(RivalPlayer, false, ESkirmishPersonality::Balanced, ESkirmishBuildFocus::Normal);
		Rival->FinishSpawning(Transform);
		M_Rivals.Add(Rival);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT rival P%d team=%d at=%s"), RivalPlayer, RivalTeam, *Ground.ToCompactString());
		return true;
	}
	UE_LOG(LogTemp, Error, TEXT("RTS_SKIRMISH_LAYOUT rival_spawn_failed"));
	return false;
}

void USkirmishBaseLayoutTestSubsystem::CollectRouteOrigins()
{
	using namespace SkirmishBaseLayout;
	UWorld& World = *GetWorld();
	FVector HumanHQ = M_HostileHQ;
	if (HumanHQ.IsZero() && not FEnemyAttackRoute::FindPlayerHQLocation(&World, HumanHQ))
	{
		HumanHQ = FVector::ZeroVector;
	}
	// The human HQ of a placed map can spawn after the start: origins are collected again until the end.
	const auto AddOrigin = [this](const FVector& Location, const int32 Player, const FString& Label)
	{
		if (M_RouteOrigins.ContainsByPredicate([&Label](const FLayoutRouteOrigin& Known) { return Known.Label == Label; }))
		{
			return;
		}
		M_RouteOrigins.Add({Location, Player, Label});
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT origin=%s player=%d at=%s"), *Label, Player, *Location.ToCompactString());
	};
	if (not HumanHQ.IsZero())
	{
		AddOrigin(HumanHQ, RTSPlayers::HumanPlayer, TEXT("human_hq"));
	}
	for (TActorIterator<ASkirmishEnemyController> It(&World); It; ++It)
	{
		AddOrigin(It->GetActorLocation(), It->GetControlledPlayer(), FString::Printf(TEXT("ai_P%d"), It->GetControlledPlayer()));
	}
}

void USkirmishBaseLayoutTestSubsystem::SpawnProbes()
{
	using namespace SkirmishBaseLayout;
	UWorld& World = *GetWorld();
	UClass* TankClass = LoadClass<AActor>(nullptr, ProbeTankPath);
	ARecastNavMesh* NavMesh = FindNavMesh(World, RouteAgent);
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	const FBoolProperty* Invulnerable = FindFProperty<FBoolProperty>(UHealthComponent::StaticClass(), TEXT("bIsInvulnerable"));
	if (not IsValid(TankClass) || not IsValid(Navigation))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS_SKIRMISH_LAYOUT probe_unavailable"));
		return;
	}
	for (const TWeakObjectPtr<ASkirmishEnemyController>& Controller : M_Controllers)
	{
		if (not Controller.IsValid())
		{
			continue;
		}
		const FVector Home = Controller->GetActorLocation();
		for (const FLayoutRouteOrigin& Origin : M_RouteOrigins)
		{
			const bool bProbed = M_Probes.ContainsByPredicate([&](const FLayoutProbe& Probe)
			{
				return Probe.Label == Origin.Label && Probe.TargetPlayer == Controller->GetControlledPlayer();
			});
			if (bProbed || not FRTSPlayers::AreHostile(Origin.Player, Controller->GetControlledPlayer()))
			{
				continue;
			}
			const FVector Toward = (Home - Origin.Location).GetSafeNormal2D();
			FNavLocation Start;
			FNavLocation Goal;
			if (not Navigation->ProjectPointToNavigation(Origin.Location + Toward * ProbeSpawnOffset, Start, FVector(2500, 2500, 1500), NavMesh)
				|| not Navigation->ProjectPointToNavigation(Home, Goal, FVector(3000, 3000, 1500), NavMesh))
			{
				continue;
			}
			AActor* Tank = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(World, TankClass,
				FTransform(Toward.Rotation(), Start.Location + FVector(0, 0, 100)), static_cast<uint8>(Origin.Player));
			ICommands* Commands = Cast<ICommands>(Tank);
			if (not IsValid(Tank) || Commands == nullptr)
			{
				continue;
			}
			if (UHealthComponent* Health = Tank->FindComponentByClass<UHealthComponent>(); Invulnerable && IsValid(Health))
			{
				Invulnerable->SetPropertyValue_InContainer(Health, true);
			}
			FLayoutProbe Probe;
			Probe.Tank = Tank;
			Probe.Label = Origin.Label;
			Probe.TargetPlayer = Controller->GetControlledPlayer();
			Probe.Target = Home;
			bool bPartial = false;
			Probe.Predicted = FindStagedPath(World, NavMesh, Start.Location, Goal.Location, bPartial);
			Probe.SpawnedAt = World.GetTimeSeconds();
			Probe.LastProgressAt = Probe.SpawnedAt;
			Probe.BestDistance = FVector::Dist2D(Start.Location, Home);
			Commands->MoveToLocation(Goal.Location, true, Toward.Rotation());
			M_Probes.Add(MoveTemp(Probe));
		}
	}
}

void USkirmishBaseLayoutTestSubsystem::UpdateProbes(const float GameNow)
{
	using namespace SkirmishBaseLayout;
	const auto RingYaw = [](const TArray<FVector>& Points, const FVector& Home, double& OutYaw)
	{
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const double Before = FVector::Dist2D(Points[Index - 1], Home);
			const double After = FVector::Dist2D(Points[Index], Home);
			if (Before > ProbeRingRadius && After <= ProbeRingRadius)
			{
				const FVector Crossing = FMath::Lerp(Points[Index - 1], Points[Index], (Before - ProbeRingRadius) / FMath::Max(Before - After, 1.));
				OutYaw = (Crossing - Home).Rotation().Yaw;
				return true;
			}
		}
		return false;
	};
	for (FLayoutProbe& Probe : M_Probes)
	{
		if (Probe.bDone)
		{
			continue;
		}
		AActor* Tank = Probe.Tank.Get();
		FString Ending;
		if (not IsValid(Tank))
		{
			Ending = TEXT("lost");
		}
		else
		{
			const FVector Location = Tank->GetActorLocation();
			Probe.Track.Add(Location);
			const double Distance = FVector::Dist2D(Location, Probe.Target);
			if (Distance < Probe.BestDistance - ProbeProgressCm)
			{
				Probe.BestDistance = Distance;
				Probe.LastProgressAt = GameNow;
			}
			if (Distance <= ProbeStopRadius)
			{
				Ending = TEXT("arrived");
			}
			else if (GameNow - Probe.LastProgressAt > ProbeStuckSeconds)
			{
				Ending = TEXT("stuck");
			}
			else if (GameNow - Probe.SpawnedAt > ProbeTimeoutSeconds)
			{
				Ending = TEXT("timeout");
			}
		}
		if (Ending.IsEmpty())
		{
			continue;
		}
		Probe.bDone = true;
		double RealYaw = 0.;
		double PredictedYaw = 0.;
		const bool bReal = RingYaw(Probe.Track, Probe.Target, RealYaw);
		const bool bPredicted = RingYaw(Probe.Predicted, Probe.Target, PredictedYaw);
		const double Delta = (bReal && bPredicted) ? FMath::Abs(FRotator::NormalizeAxis(RealYaw - PredictedYaw)) : -1.;
		Probe.Result = FString::Printf(TEXT("%s real_yaw=%.0f predicted_yaw=%.0f delta=%.0f"), *Ending, bReal ? RealYaw : 0.,
		                               bPredicted ? PredictedYaw : 0., Delta);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT probe origin=%s target=P%d %s track=%d"), *Probe.Label,
		       Probe.TargetPlayer, *Probe.Result, Probe.Track.Num());
		if (IsValid(Tank))
		{
			Tank->Destroy();
		}
	}
}

void USkirmishBaseLayoutTestSubsystem::RecordCompletions(const float Now)
{
	using namespace SkirmishBaseLayout;
	// Nothing attacks the base in this test: a structure that is lost points at a planner or placement fault.
	for (auto It = M_Standing.CreateIterator(); It; ++It)
	{
		AActor* Actor = It->Key.Get();
		if (IsValid(Actor) && Actor->IsUnitAlive())
		{
			continue;
		}
		const FString& Name = It->Value.Key;
		const FVector& Spot = It->Value.Value;
		TArray<FString> Witnesses;
		for (TActorIterator<AActor> Other(GetWorld()); Other; ++Other)
		{
			if (*Other == Actor || not (Cast<APawn>(*Other) || Cast<ABuildingExpansion>(*Other))
				|| FVector::Dist2D(Other->GetActorLocation(), Spot) > LossWitnessRadius)
			{
				continue;
			}
			Witnesses.Add(FString::Printf(TEXT("%s(p%d,%.0fm)"), *Other->GetClass()->GetName().Replace(TEXT("_C"), TEXT("")),
			                              FRTSPlayers::GetOwningPlayerOfActor(*Other),
			                              FVector::Dist2D(Other->GetActorLocation(), Spot) / 100.));
		}
		const FString Entry = FString::Printf(TEXT("t=%.0f %s at=%s stood=%.0fs near=%s"), Now - M_StartWorldTime, *Name,
		                                      *Spot.ToCompactString(), Now - M_FirstSeenStanding.FindRef(It->Key),
		                                      *FString::Join(Witnesses, TEXT(" ")));
		M_Losses.Add(Entry);
		M_Timeline.Add({Now - M_StartWorldTime, TEXT("lost ") + Entry});
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT lost %s"), *Entry);
		It.RemoveCurrent();
	}
	for (const TWeakObjectPtr<ASkirmishEnemyController>& Controller : M_Controllers)
	{
		if (not Controller.IsValid())
		{
			continue;
		}
		FPlayerLayout Layout;
		Layout.Player = Controller->GetControlledPlayer();
		Layout.Home = Controller->GetActorLocation();
		for (TActorIterator<ABuildingExpansion> It(GetWorld()); It; ++It)
		{
			if (not IsAliveStructure(**It, Layout.Player) || not It->GetIsStanding() || M_FirstSeenStanding.Contains(*It))
			{
				continue;
			}
			M_FirstSeenStanding.Add(*It, Now);
			// The wall component sells and rebuilds its pieces as the ring grows (SKIRMISH_WALL_SELL): a wall piece gone
			// is no loss.
			if (not It->ActorHasTag(SkirmishWalls::WallPieceTag))
			{
				M_Standing.Add(*It, {GetStructureName(**It), It->GetActorLocation()});
			}
			M_LastNewStructureTime = Now;
			const FString Entry = FString::Printf(TEXT("P%d t=%.0f %s at=%s dist=%.0f yaw=%.0f"), Layout.Player,
			                                      Now - M_StartWorldTime, *GetStructureName(**It),
			                                      *It->GetActorLocation().ToCompactString(),
			                                      FVector::Dist2D(It->GetActorLocation(), Layout.Home), It->GetActorRotation().Yaw);
			M_Timeline.Add({Now - M_StartWorldTime, Entry});
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT built %s"), *Entry);
		}
	}
}

bool USkirmishBaseLayoutTestSubsystem::GetIsSettled(const float Now)
{
	using namespace SkirmishBaseLayout;
	if (Now - M_LastNewStructureTime < SettleGameSeconds)
	{
		return false;
	}
	for (const TWeakObjectPtr<ASkirmishEnemyController>& Controller : M_Controllers)
	{
		if (not Controller.IsValid())
		{
			continue;
		}
		FPlayerLayout Layout;
		Layout.Player = Controller->GetControlledPlayer();
		CollectStructures(*GetWorld(), Layout);
		CheckBuildOrder(*Controller, Layout);
		if (not Layout.Missing.IsEmpty())
		{
			return false;
		}
	}
	return true;
}

void USkirmishBaseLayoutTestSubsystem::Finish(const TCHAR* Reason)
{
	using namespace SkirmishBaseLayout;
	bM_Finished = true;
	UWorld& World = *GetWorld();
	if (FParse::Param(FCommandLine::Get(), TEXT("SkirmishRoutePlanningOff")))
	{
		M_Label += TEXT("_routesoff");
	}
	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("map"), World.GetMapName());
	Root->SetStringField(TEXT("label"), M_Label);
	Root->SetStringField(TEXT("reason"), Reason);
	Root->SetNumberField(TEXT("game_seconds"), FMath::RoundToDouble(World.GetTimeSeconds() - M_StartWorldTime));
	if (not M_HostileHQ.IsZero())
	{
		Root->SetField(TEXT("hostile_hq"), ToJson(FVector2D(M_HostileHQ)));
	}
	TArray<TSharedPtr<FJsonValue>> Fields;
	for (TActorIterator<ACPPResourceMaster> It(&World); It; ++It)
	{
		const UResourceComponent* Resources = It->GetResourceComponent();
		if (not IsValid(Resources))
		{
			continue;
		}
		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetField(TEXT("at"), ToJson(FVector2D(It->GetActorLocation())));
		Item->SetStringField(TEXT("type"), UEnum::GetValueAsString(Resources->GetResourceType()));
		Item->SetNumberField(TEXT("amount"), Resources->GetTotalAmount());
		Fields.Add(MakeShared<FJsonValueObject>(Item));
	}
	Root->SetArrayField(TEXT("fields"), Fields);
	TArray<TSharedPtr<FJsonValue>> Timeline;
	for (const TPair<float, FString>& Entry : M_Timeline)
	{
		Timeline.Add(MakeShared<FJsonValueString>(Entry.Value));
	}
	Root->SetArrayField(TEXT("timeline"), Timeline);
	CollectRouteOrigins();
	int32 IssueCount = 0;
	TArray<TSharedPtr<FJsonValue>> Players;
	for (const TWeakObjectPtr<ASkirmishEnemyController>& Controller : M_Controllers)
	{
		if (not Controller.IsValid())
		{
			continue;
		}
		FPlayerLayout Layout;
		Layout.Player = Controller->GetControlledPlayer();
		Layout.Home = Controller->GetActorLocation();
		Layout.Faction = Controller->GetIsStrikeDivision() ? TEXT("StrikeDivision") : TEXT("Soviet");
		Layout.Profile = FString::Printf(TEXT("%s/%s"), *UEnum::GetValueAsString(Controller->GetPersonality()),
		                                 *UEnum::GetValueAsString(Controller->GetBuildFocus()));
		CollectStructures(World, Layout);
		CollectLineTrenches(*Controller, Layout);
		const TOptional<FVector> Threat = M_HostileHQ.IsZero() ? TOptional<FVector>() : TOptional<FVector>(M_HostileHQ);
		CheckExits(World, Layout, Threat);
		CheckOverlaps(Layout);
		CheckHarvestLanes(World, Layout);
		CheckRoadsAndFacing(*Controller, Layout, Threat);
		CheckBuildOrder(*Controller, Layout);
		MeasureSpread(Layout);
		CheckRoutes(World, Layout, M_RouteOrigins);
		// With a rival in play the base can be attacked for real: losses are reported, not counted as layout faults.
		if (not M_Losses.IsEmpty() && not bM_Rival)
		{
			Layout.Issues.Add(FString::Printf(TEXT("structures_lost count=%d"), M_Losses.Num()));
		}
		else if (not M_Losses.IsEmpty())
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT P%d info=structures_lost count=%d"), Layout.Player, M_Losses.Num());
		}
		for (const FExit& Exit : Layout.Exits)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT P%d exit building=%s local_dir=%s on_nav=%d path=%d detour=%.2f lane_blockers=%d"),
			       Layout.Player, *Layout.Structures[Exit.Structure].Name,
			       *FVector2D(Layout.Structures[Exit.Structure].Actor.IsValid()
				       ? Layout.Structures[Exit.Structure].Actor->GetActorTransform().InverseTransformVectorNoScale(Exit.Transform.GetRotation().GetForwardVector())
				       : FVector::ZeroVector).ToString(),
			       Exit.bOnNav ? 1 : 0, Exit.bPathFound ? 1 : 0, Exit.Straight > 0. ? Exit.PathLength / Exit.Straight : 0.,
			       Exit.LaneBlockers.Num());
		}
		for (const FString& Issue : Layout.Issues)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT P%d issue=%s"), Layout.Player, *Issue);
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT P%d routes=%d defenses_on_routes=%d/%d defenses_on_own_routes=%d/%d"),
		       Layout.Player, Layout.Routes.Num(), Layout.DefensesOnRoutes, Layout.DefenseCount, Layout.DefensesOnOwnRoutes,
		       Layout.DefenseCount);
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT P%d faction=%s structures=%d exits=%d trenches=%d core_max_m=%.0f core_mean_m=%.0f footprint_m2=%.0f hull_m2=%.0f fill=%.2f issues=%d"),
		       Layout.Player, *Layout.Faction, Layout.Structures.Num(), Layout.Exits.Num(), Layout.Trenches.Num(),
		       Layout.CoreMaxRadius / 100., Layout.CoreMeanRadius / 100., Layout.CoreFootprintArea / 10000.,
		       Layout.CoreHullArea / 10000., Layout.CoreHullArea > 0. ? Layout.CoreFootprintArea / Layout.CoreHullArea : 0.,
		       Layout.Issues.Num());
		IssueCount += Layout.Issues.Num();
		Players.Add(MakeShared<FJsonValueObject>(ToJson(Layout)));
	}
	Root->SetArrayField(TEXT("players"), Players);
	TArray<TSharedPtr<FJsonValue>> Probes;
	for (const FLayoutProbe& Probe : M_Probes)
	{
		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("label"), Probe.Label);
		Item->SetNumberField(TEXT("target_player"), Probe.TargetPlayer);
		Item->SetStringField(TEXT("result"), Probe.bDone ? Probe.Result : TEXT("unfinished"));
		for (const TPair<const TCHAR*, const TArray<FVector>*>& Line : {TPair<const TCHAR*, const TArray<FVector>*>(TEXT("track"), &Probe.Track),
		                                                                 TPair<const TCHAR*, const TArray<FVector>*>(TEXT("predicted"), &Probe.Predicted)})
		{
			TArray<TSharedPtr<FJsonValue>> Points;
			for (const FVector& Point : *Line.Value)
			{
				Points.Add(ToJson(FVector2D(Point)));
			}
			Item->SetArrayField(Line.Key, Points);
		}
		Probes.Add(MakeShared<FJsonValueObject>(Item));
	}
	Root->SetArrayField(TEXT("probes"), Probes);
	TArray<TSharedPtr<FJsonValue>> Origins;
	for (const FLayoutRouteOrigin& Origin : M_RouteOrigins)
	{
		TSharedPtr<FJsonObject> Item = MakeShared<FJsonObject>();
		Item->SetStringField(TEXT("label"), Origin.Label);
		Item->SetNumberField(TEXT("player"), Origin.Player);
		Item->SetField(TEXT("at"), ToJson(FVector2D(Origin.Location)));
		Origins.Add(MakeShared<FJsonValueObject>(Item));
	}
	Root->SetArrayField(TEXT("route_origins"), Origins);
	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Root.ToSharedRef(), Writer);
	FString OutDirectory = FPaths::ProjectSavedDir() / TEXT("SkirmishAI") / TEXT("BaseLayout");
	FParse::Value(FCommandLine::Get(), TEXT("SkirmishBaseLayoutOut="), OutDirectory);
	const FString FileName = OutDirectory / FString::Printf(TEXT("%s_%s_%s.json"), *World.GetMapName(), *M_Label,
	                                                        *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
	FFileHelper::SaveStringToFile(Text, *FileName);
	const bool bMeasureOnly = FParse::Param(FCommandLine::Get(), TEXT("SkirmishBaseLayoutMeasure"));
	const bool bPassed = IssueCount == 0 && FCString::Strcmp(Reason, TEXT("setup_failed")) != 0
		&& FCString::Strcmp(Reason, TEXT("player_controller_unavailable")) != 0;
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT json=%s"), *FPaths::ConvertRelativePathToFull(FileName));
	UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT RESULT %s reason=%s issues=%d"), bPassed ? TEXT("PASS") : TEXT("FAIL"),
	       Reason, IssueCount);
	// -SkirmishBaseLayoutWatch keeps the game running after the measurement, so the base can still be looked at.
	if (FParse::Param(FCommandLine::Get(), TEXT("SkirmishBaseLayoutWatch")))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_SKIRMISH_LAYOUT watch: measured, the game keeps running"));
		return;
	}
	FPlatformMisc::RequestExitWithStatus(false, (bPassed || (bMeasureOnly && Players.Num() > 0)) ? 0 : 1);
}
#else
void USkirmishBaseLayoutTestSubsystem::Tick(float DeltaSeconds)
{
}
#endif
