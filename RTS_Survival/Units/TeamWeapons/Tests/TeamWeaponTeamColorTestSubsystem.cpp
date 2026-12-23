// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TeamWeaponTeamColorTestSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Interfaces/RTSInterface/RTSUnit.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeaponController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/AnimSquadUnit/AnimNotifies/TeamWeaponCrewPropNotify.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSTeamWeaponTeamColor, Log, All);

namespace TeamWeaponTeamColorTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("TeamWeaponTeamColorTest");
	const TCHAR* const LocationSwitch = TEXT("TWTCAt=");
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	const TCHAR* const TeamWeaponFolder = TEXT("/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/");
	// The Pak 40 has the grey glaze, the Flak 88 the Brummbar camo swap: one gun per shader path.
	const TCHAR* const SquadBlueprints[] = {
		TEXT("Pak40_75MM/Ger_SquadTW_Pak40_75MM"),
		TEXT("Flak88Wheels/Ger_SquadTW_Flak88"),
		// The Soviet guns with the Berlin band (MF_TeamColor_GunBand), one squad per gun.
		TEXT("Soviet/Zis_76MM/Rus_TWSquad_Zis3_76_Soviet"),
		TEXT("Soviet/53K_45MM/Rus_TWSquad_53K_45mm_Soviet"),
		TEXT("Soviet/BS3_100MM/Rus_TWSquad_BS3_100mm"),
		TEXT("Soviet/ML20_152MM/Rus_SquadTW_ML20"),
		TEXT("Soviet/B4_203MM/Rus_SquadTW_B4_Soviet"),
		TEXT("Soviet/SovietHowitzer/Rus_SquadTW_M1938_Soviet"),
		TEXT("Soviet/Bofors40MM/Rus_TWSquad_Bofors"),
		TEXT("Soviet/120Mortar/Rus_SquadTW_120mmMortar_Soviet"),
		TEXT("Soviet/80MMMortar/Rus_SquadTW_80mmMortar_Soviet"),
		TEXT("Soviet/MaximMG/Rus_TWSquad_Maxim_Soviet"),
	};
	// The squads stand in rows of this many, each next row further away from the expansions.
	constexpr int32 SquadsPerRow = 4;
	// Expansions whose gun is a turret child actor: the Pak 38 emplacement (M_Pak38, grey glaze) and the Soviet pits and
	// bunkers with a Berlin band gun. Each is spawned for the player and for player 2.
	const TCHAR* const BxpClasses[] = {
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/Childs/Pak38/RTS_BP_BXP_Pak38.RTS_BP_BXP_Pak38_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/Rus53KPit/Rus_BXP_53KPit.Rus_BXP_53KPit_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBS3Pit/Rus_BXP_BS3Pit.Rus_BXP_BS3Pit_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusMortarPit/Rus_BXP_120MortarPit.Rus_BXP_120MortarPit_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Rus_BXP_Bofors.Rus_BXP_Bofors_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/Pit/Rus_BXP_B4HowitzerPit.Rus_BXP_B4HowitzerPit_C"),
		TEXT("/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/ML20_152MM/Pit/Rus_BXP_ML20Pit.Rus_BXP_ML20Pit_C"),
	};
	// Game seconds the expansion gets before its turret is checked: its weapons resolve their player in BeginPlay.
	constexpr float BxpSettleGameSeconds = 3.f;
	constexpr float BxpRowOffset = 3000.f;
	// A Soviet aircraft (Yak-3, M_RusStrike_Airframe with MF_TeamColor_MaskGlaze): AAircraftMaster writes the colour in
	// BeginPlay, so it is checked right after the spawn, for the player and for an AI player.
	const TCHAR* const AircraftClass =
		TEXT("/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Yastreb/Rus_Yak3_Aircraft.Rus_Yak3_Aircraft_C");
	constexpr float AircraftRowOffset = 6000.f;
	constexpr float AircraftSpawnHeight = 1500.f;
	// A Soviet wall (bShowPlayerTeamColor, MF_TeamColor_WallStripe): ABuildingExpansion writes the colour in BeginPlay
	// and follows owner changes, so it is checked right after the spawn and through an owner switch.
	const TCHAR* const SovietWallClass = TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/"
		"Wall/Rus_Building_Wall_Soviet.Rus_Building_Wall_Soviet_C");
	constexpr float WallRowOffset = 9000.f;
	// One squad per way the armbands and helmet stripes get into a soldier material: a shared master, an instance with
	// its own numbers, the hazmat copy of M_General, and a cyborg whose fuel pack uses tank camo.
	const TCHAR* const SquadFolder = TEXT("/Game/RTS_Survival/Blueprints/Squads/");
	const TCHAR* const InfantrySquads[] = {
		TEXT("Ger/Squad_Ger_Mauser"),
		TEXT("Ger/Burrowers/Squad_Ger_Burrowers"),
		TEXT("Ger/T2/SturmPioneer/Squad_Ger_SturmPioneers"),
		TEXT("Rus/Rus_Squad_Mosin_Soviet"),
		TEXT("Rus/Rus_Squad_HazmatEngineers"),
	};
	constexpr float SoldierRowOffset = 12000.f;
	// The faction menu's Red swatch.
	const FLinearColor TestTeamColor(0.80f, 0.02f, 0.02f, 1.f);
	constexpr uint8 PlayerIndex = 1;
	constexpr uint8 OtherPlayerIndex = 2;
	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartRealSeconds = 90.0;
	constexpr float MaxSpawnGameSeconds = 60.f;
	constexpr float SubjectSpacing = 1500.f;
	constexpr float ColorTolerance = 0.001f;
	constexpr int32 ColorFloatCount = 4;

	FString GetBlueprintName(const FString& ClassPath)
	{
		FString Name;
		ClassPath.Split(TEXT("/"), nullptr, &Name, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		return Name;
	}
}

bool UTeamWeaponTeamColorTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TeamWeaponTeamColorTestPrivate::TestSwitch);
}

void UTeamWeaponTeamColorTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bM_IsActive = true;
	M_StartRealSeconds = FPlatformTime::Seconds();
	M_TeamColor = TeamWeaponTeamColorTestPrivate::TestTeamColor;
	// Set straight on the game instance, as the faction menu does after a swatch click; no profile is saved.
	URTSGameInstance* GameInstance = Cast<URTSGameInstance>(InWorld.GetGameInstance());
	if (IsValid(GameInstance))
	{
		GameInstance->SetPlayerTeamColor(M_TeamColor);
	}
	UE_LOG(LogRTSTeamWeaponTeamColor, Display, TEXT("RTS_TWTC started game_instance=%s"),
	       IsValid(GameInstance) ? TEXT("set") : TEXT("missing"));
}

TStatId UTeamWeaponTeamColorTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTeamWeaponTeamColorTestSubsystem, STATGROUP_Tickables);
}

void UTeamWeaponTeamColorTestSubsystem::Tick(float DeltaTime)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	if (not bM_IsActive || bM_IsFinished || not IsValid(GetWorld()))
	{
		return;
	}
	const double RealSeconds = FPlatformTime::Seconds() - M_StartRealSeconds;
	if (not bM_HasStartedGame)
	{
		if (RealSeconds > MaxStartRealSeconds)
		{
			Check(false, TEXT("run"), TEXT("game_started"), TEXT(""));
			Finish(TEXT("no_start"));
			return;
		}
		FVector Centre;
		if (RealSeconds < HudBuildSeconds || not TryStartGame() || not TryGetTestCentre(Centre))
		{
			return;
		}
		bM_HasStartedGame = true;
		SpawnSubjects(Centre);
		return;
	}
	KeepGameRunning();
	bool bAllDone = true;
	for (FTWTeamColorTestSubject& Subject : M_Subjects)
	{
		TickSubject(Subject);
		bAllDone &= Subject.Step == ETWTeamColorTestStep::Done;
	}
	for (FTWTeamColorBxpTestSubject& BxpSubject : M_BxpSubjects)
	{
		TickBxpSubject(BxpSubject);
		bAllDone &= BxpSubject.Step == ETWTeamColorTestStep::Done;
	}
	for (FTWTeamColorSoldierTestSubject& SoldierSubject : M_SoldierSubjects)
	{
		TickSoldierSubject(SoldierSubject);
		bAllDone &= SoldierSubject.Step == ETWTeamColorTestStep::Done;
	}
	if (bAllDone)
	{
		Finish(TEXT("all_subjects_done"));
	}
}

bool UTeamWeaponTeamColorTestSubsystem::TryStartGame()
{
	M_PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not M_PlayerController.IsValid())
	{
		return false;
	}
	UPlayerStartGameControl* StartGameControl = M_PlayerController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	KeepGameRunning();
	return true;
}

void UTeamWeaponTeamColorTestSubsystem::KeepGameRunning() const
{
	TArray<UUserWidget*> Pickers;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GetWorld(), Pickers, UW_GameDifficultyPicker::StaticClass(), false);
	for (UUserWidget* const Picker : Pickers)
	{
		if (not IsValid(Picker) || not IsValid(Picker->WidgetTree) || not Picker->IsInViewport())
		{
			continue;
		}
		UButton* const NormalButton = Cast<UButton>(
			Picker->WidgetTree->FindWidget(TeamWeaponTeamColorTestPrivate::DifficultyButtonName));
		if (IsValid(NormalButton))
		{
			NormalButton->OnClicked.Broadcast();
		}
	}
	ACPPController* PlayerController = M_PlayerController.Get();
	if (IsValid(PlayerController) && PlayerController->GetIsGameOnPause())
	{
		PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

bool UTeamWeaponTeamColorTestSubsystem::TryGetTestCentre(FVector& OutCentre) const
{
	FString LocationText;
	if (not FParse::Value(FCommandLine::Get(), TeamWeaponTeamColorTestPrivate::LocationSwitch, LocationText, false))
	{
		return false;
	}
	FString XText;
	FString YText;
	LocationText.Split(TEXT(","), &XText, &YText);
	OutCentre = FVector(FCString::Atof(*XText), FCString::Atof(*YText), 0.f);
	constexpr float TraceHalfHeight = 50000.f;
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, OutCentre + FVector(0, 0, TraceHalfHeight),
	                                         OutCentre - FVector(0, 0, TraceHalfHeight), ECC_Visibility))
	{
		OutCentre.Z = Hit.ImpactPoint.Z;
	}
	return true;
}

void UTeamWeaponTeamColorTestSubsystem::SpawnSubjects(const FVector& Centre)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	int32 SlotIndex = 0;
	for (const TCHAR* const BlueprintPath : SquadBlueprints)
	{
		FTWTeamColorTestSubject Subject;
		Subject.ClassPath = FString(TeamWeaponFolder) + BlueprintPath;
		Subject.Name = GetBlueprintName(Subject.ClassPath);
		Subject.SpawnLocation = Centre + FVector(-(SlotIndex / SquadsPerRow) * SubjectSpacing,
		                                         (SlotIndex % SquadsPerRow) * SubjectSpacing, 0.f);
		++SlotIndex;
		if (not SpawnSubject(Subject))
		{
			Check(false, Subject.Name, TEXT("spawned"), Subject.ClassPath);
			Subject.Step = ETWTeamColorTestStep::Done;
		}
		M_Subjects.Add(Subject);
	}
	SpawnBxpSubjects(Centre + FVector(BxpRowOffset, 0.f, 0.f));
	CheckAircraftSubjects(Centre + FVector(AircraftRowOffset, 0.f, AircraftSpawnHeight));
	CheckSovietWallSubjects(Centre + FVector(WallRowOffset, 0.f, 0.f));
	SpawnSoldierSubjects(Centre + FVector(SoldierRowOffset, 0.f, 0.f));
	M_SpawnGameSeconds = GetGameSeconds();
}

void UTeamWeaponTeamColorTestSubsystem::CheckSovietWallSubjects(const FVector& Centre)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	UClass* const WallClass = LoadClass<AActor>(nullptr, SovietWallClass);
	const uint8 Owners[] = {PlayerIndex, OtherPlayerIndex};
	int32 SlotIndex = 0;
	for (const uint8 Owner : Owners)
	{
		const FString Name = FString::Printf(TEXT("SovietWall_player%d"), Owner);
		const FTransform SpawnTransform(Centre + FVector(0.f, SlotIndex * SubjectSpacing, 0.f));
		++SlotIndex;
		AActor* const Wall = IsValid(WallClass)
			                     ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
				                     *GetWorld(), WallClass, SpawnTransform, Owner,
				                     ESpawnActorCollisionHandlingMethod::AlwaysSpawn)
			                     : nullptr;
		if (not IsValid(Wall))
		{
			Check(false, Name, TEXT("spawned"), SovietWallClass);
			continue;
		}
		CheckSovietWallFollowsOwner(Name, *Wall, Owner == PlayerIndex);
	}
}

void UTeamWeaponTeamColorTestSubsystem::CheckSovietWallFollowsOwner(const FString& Name, AActor& Wall,
                                                                   const bool bIsPlayerWall)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	int32 MeshCount = 0;
	int32 Matching = CountMeshesWithColor(Wall, bIsPlayerWall ? M_TeamColor : FLinearColor::Transparent, MeshCount);
	Check(MeshCount > 0 && Matching == MeshCount, Name,
	      bIsPlayerWall ? TEXT("player_wall_has_color") : TEXT("ai_wall_has_no_color"),
	      FString::Printf(TEXT("meshes=%d matching=%d"), MeshCount, Matching));
	if (not bIsPlayerWall)
	{
		return;
	}
	URTSComponent* const RTSComponent = Wall.FindComponentByClass<URTSComponent>();
	if (not IsValid(RTSComponent))
	{
		Check(false, Name, TEXT("has_rts_component"), TEXT(""));
		return;
	}
	RTSComponent->SetOwningPlayerRuntime(OtherPlayerIndex);
	Matching = CountMeshesWithColor(Wall, FLinearColor::Transparent, MeshCount);
	Check(Matching == MeshCount, Name, TEXT("other_player_wall_cleared"),
	      FString::Printf(TEXT("meshes=%d cleared=%d"), MeshCount, Matching));
	RTSComponent->SetOwningPlayerRuntime(PlayerIndex);
	Matching = CountMeshesWithColor(Wall, M_TeamColor, MeshCount);
	Check(Matching == MeshCount, Name, TEXT("recaptured_wall_has_color"),
	      FString::Printf(TEXT("meshes=%d colored=%d"), MeshCount, Matching));
}

void UTeamWeaponTeamColorTestSubsystem::CheckAircraftSubjects(const FVector& Centre)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	UClass* const AircraftUnitClass = LoadClass<AActor>(nullptr, AircraftClass);
	const uint8 Owners[] = {PlayerIndex, OtherPlayerIndex};
	int32 SlotIndex = 0;
	for (const uint8 Owner : Owners)
	{
		const FString Name = FString::Printf(TEXT("Yak3_player%d"), Owner);
		const FTransform SpawnTransform(Centre + FVector(0.f, SlotIndex * SubjectSpacing, 0.f));
		++SlotIndex;
		AActor* const Aircraft = IsValid(AircraftUnitClass)
			                         ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
				                         *GetWorld(), AircraftUnitClass, SpawnTransform, Owner,
				                         ESpawnActorCollisionHandlingMethod::AlwaysSpawn)
			                         : nullptr;
		if (not IsValid(Aircraft))
		{
			Check(false, Name, TEXT("spawned"), AircraftClass);
			continue;
		}
		const bool bIsPlayerAircraft = Owner == PlayerIndex;
		int32 MeshCount = 0;
		const int32 Matching = CountMeshesWithColor(
			*Aircraft, bIsPlayerAircraft ? M_TeamColor : FLinearColor::Transparent, MeshCount);
		Check(MeshCount > 0 && Matching == MeshCount, Name,
		      bIsPlayerAircraft ? TEXT("player_aircraft_has_color") : TEXT("ai_aircraft_has_no_color"),
		      FString::Printf(TEXT("meshes=%d matching=%d"), MeshCount, Matching));
	}
}

void UTeamWeaponTeamColorTestSubsystem::SpawnBxpSubjects(const FVector& Centre)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	const uint8 Owners[] = {PlayerIndex, OtherPlayerIndex};
	int32 SlotIndex = 0;
	for (const TCHAR* const ClassPath : BxpClasses)
	{
		UClass* const BxpClass = LoadClass<AActor>(nullptr, ClassPath);
		FString ClassName;
		FString(ClassPath).Split(TEXT("."), nullptr, &ClassName, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		ClassName.RemoveFromEnd(TEXT("_C"));
		for (const uint8 Owner : Owners)
		{
			FTWTeamColorBxpTestSubject Subject;
			Subject.OwningPlayer = Owner;
			Subject.Name = FString::Printf(TEXT("%s_player%d"), *ClassName, Owner);
			const FTransform SpawnTransform(Centre + FVector(0.f, SlotIndex * SubjectSpacing, 0.f));
			++SlotIndex;
			// Owner set before BeginPlay (also on the Blueprint-added RTS component), as for an AI player's expansion.
			AActor* const Expansion = IsValid(BxpClass)
				                          ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
					                          *GetWorld(), BxpClass, SpawnTransform, Owner,
					                          ESpawnActorCollisionHandlingMethod::AlwaysSpawn)
				                          : nullptr;
			if (not IsValid(Expansion))
			{
				Check(false, Subject.Name, TEXT("spawned"), ClassPath);
				Subject.Step = ETWTeamColorTestStep::Done;
				M_BxpSubjects.Add(Subject);
				continue;
			}
			Subject.Expansion = Expansion;
			UE_LOG(LogRTSTeamWeaponTeamColor, Display, TEXT("RTS_TWTC spawned subject=%s"), *Subject.Name);
			M_BxpSubjects.Add(Subject);
		}
	}
}

void UTeamWeaponTeamColorTestSubsystem::TickBxpSubject(FTWTeamColorBxpTestSubject& Subject)
{
	if (Subject.Step == ETWTeamColorTestStep::Done
		|| GetGameSeconds() - M_SpawnGameSeconds < TeamWeaponTeamColorTestPrivate::BxpSettleGameSeconds)
	{
		return;
	}
	Subject.Step = ETWTeamColorTestStep::Done;
	const AActor* const Expansion = Subject.Expansion.Get();
	if (not IsValid(Expansion))
	{
		Check(false, Subject.Name, TEXT("expansion_alive"), TEXT(""));
		return;
	}
	TArray<AActor*> ChildActors;
	Expansion->GetAllChildActors(ChildActors, true);
	TArray<ACPPTurretsMaster*> Turrets;
	for (AActor* const ChildActor : ChildActors)
	{
		if (ACPPTurretsMaster* const Turret = Cast<ACPPTurretsMaster>(ChildActor))
		{
			Turrets.Add(Turret);
		}
	}
	CheckBxpTeamColorFollowsOwner(Subject, Turrets);
}

void UTeamWeaponTeamColorTestSubsystem::CheckBxpTeamColorFollowsOwner(const FTWTeamColorBxpTestSubject& Subject,
                                                                      const TArray<ACPPTurretsMaster*>& Turrets)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	int32 MeshCount = 0;
	const bool bIsPlayerExpansion = Subject.OwningPlayer == PlayerIndex;
	const FLinearColor ExpectedAtSpawn = bIsPlayerExpansion ? M_TeamColor : FLinearColor::Transparent;
	int32 Matching = CountTurretMeshesWithColor(Turrets, ExpectedAtSpawn, MeshCount);
	FString TurretOwners;
	for (ACPPTurretsMaster* const Turret : Turrets)
	{
		TurretOwners += FString::Printf(TEXT("%d "), IsValid(Turret) ? Turret->GetOwningPlayer() : -1);
	}
	Check(MeshCount > 0 && Matching == MeshCount, Subject.Name,
	      bIsPlayerExpansion ? TEXT("player_gun_has_color") : TEXT("ai_gun_has_no_color"),
	      FString::Printf(TEXT("turrets=%d meshes=%d matching=%d turret_owners=%s"), Turrets.Num(), MeshCount,
	                      Matching, *TurretOwners));
	if (not bIsPlayerExpansion)
	{
		return;
	}
	URTSComponent* const RTSComponent = Subject.Expansion->FindComponentByClass<URTSComponent>();
	if (not IsValid(RTSComponent))
	{
		Check(false, Subject.Name, TEXT("has_rts_component"), TEXT(""));
		return;
	}
	RTSComponent->SetOwningPlayerRuntime(OtherPlayerIndex);
	Matching = CountTurretMeshesWithColor(Turrets, FLinearColor::Transparent, MeshCount);
	Check(Matching == MeshCount, Subject.Name, TEXT("other_player_gun_cleared"),
	      FString::Printf(TEXT("meshes=%d cleared=%d"), MeshCount, Matching));
	RTSComponent->SetOwningPlayerRuntime(PlayerIndex);
	Matching = CountTurretMeshesWithColor(Turrets, M_TeamColor, MeshCount);
	Check(Matching == MeshCount, Subject.Name, TEXT("recaptured_gun_has_color"),
	      FString::Printf(TEXT("meshes=%d colored=%d"), MeshCount, Matching));
}

int32 UTeamWeaponTeamColorTestSubsystem::CountTurretMeshesWithColor(const TArray<ACPPTurretsMaster*>& Turrets,
                                                                    const FLinearColor& Expected,
                                                                    int32& OutMeshCount) const
{
	OutMeshCount = 0;
	int32 MatchCount = 0;
	for (const ACPPTurretsMaster* const Turret : Turrets)
	{
		if (not IsValid(Turret))
		{
			continue;
		}
		int32 TurretMeshCount = 0;
		MatchCount += CountMeshesWithColor(*Turret, Expected, TurretMeshCount);
		OutMeshCount += TurretMeshCount;
	}
	return MatchCount;
}

bool UTeamWeaponTeamColorTestSubsystem::SpawnSubject(FTWTeamColorTestSubject& Subject) const
{
	const FString GeneratedClassPath = Subject.ClassPath + TEXT(".") +
		TeamWeaponTeamColorTestPrivate::GetBlueprintName(Subject.ClassPath) + TEXT("_C");
	UClass* SquadClass = LoadClass<ATeamWeaponController>(nullptr, *GeneratedClassPath);
	if (not IsValid(SquadClass))
	{
		return false;
	}
	// For the player explicitly: the Soviet squad Blueprints belong to player 2 by default.
	ATeamWeaponController* Controller = Cast<ATeamWeaponController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
		*GetWorld(), SquadClass, FTransform(Subject.SpawnLocation), TeamWeaponTeamColorTestPrivate::PlayerIndex,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn));
	if (not IsValid(Controller))
	{
		return false;
	}
	// Same as the async spawner does for trained units.
	if (IRTSUnit* RTSUnit = Cast<IRTSUnit>(Controller))
	{
		RTSUnit->OnRTSUnitSpawned(true);
		RTSUnit->OnRTSUnitSpawned(false, 1.f, Subject.SpawnLocation);
	}
	Subject.Controller = Controller;
	UE_LOG(LogRTSTeamWeaponTeamColor, Display, TEXT("RTS_TWTC spawned subject=%s"), *Subject.Name);
	return true;
}

void UTeamWeaponTeamColorTestSubsystem::TickSubject(FTWTeamColorTestSubject& Subject)
{
	if (Subject.Step == ETWTeamColorTestStep::Done)
	{
		return;
	}
	ATeamWeaponController* Controller = Subject.Controller.Get();
	ATeamWeapon* Weapon = IsValid(Controller) ? Controller->GetControlledTeamWeaponNoReport() : nullptr;
	if (not IsValid(Weapon))
	{
		if (GetGameSeconds() - M_SpawnGameSeconds > TeamWeaponTeamColorTestPrivate::MaxSpawnGameSeconds)
		{
			Check(false, Subject.Name, TEXT("weapon_spawned"), TEXT(""));
			Subject.Step = ETWTeamColorTestStep::Done;
		}
		return;
	}
	CheckTeamColorFollowsOwner(Subject, *Weapon);
	CheckSoldiersHaveColor(Controller->GetSquadUnitsForNetRoster(), M_TeamColor, Subject.Name,
	                       TEXT("player_crew_has_color"));
	Subject.Step = ETWTeamColorTestStep::Done;
}

void UTeamWeaponTeamColorTestSubsystem::CheckTeamColorFollowsOwner(const FTWTeamColorTestSubject& Subject,
                                                                   ATeamWeapon& Weapon)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	const URTSComponent* RTSComponent = Weapon.FindComponentByClass<URTSComponent>();
	const int32 Owner = IsValid(RTSComponent) ? RTSComponent->GetOwningPlayer() : -1;
	int32 MeshCount = 0;
	int32 Colored = CountMeshesWithColor(Weapon, M_TeamColor, MeshCount);
	Check(Owner == PlayerIndex && MeshCount > 0 && Colored == MeshCount, Subject.Name, TEXT("player_gun_has_color"),
	      FString::Printf(TEXT("owner=%d meshes=%d colored=%d"), Owner, MeshCount, Colored));

	(void)Weapon.SetOwningPlayerRuntime(OtherPlayerIndex);
	Colored = CountMeshesWithColor(Weapon, FLinearColor::Transparent, MeshCount);
	Check(Colored == MeshCount, Subject.Name, TEXT("other_player_gun_cleared"),
	      FString::Printf(TEXT("meshes=%d cleared=%d"), MeshCount, Colored));

	(void)Weapon.SetOwningPlayerRuntime(PlayerIndex);
	Colored = CountMeshesWithColor(Weapon, M_TeamColor, MeshCount);
	Check(Colored == MeshCount, Subject.Name, TEXT("recaptured_gun_has_color"),
	      FString::Printf(TEXT("meshes=%d colored=%d"), MeshCount, Colored));
}

int32 UTeamWeaponTeamColorTestSubsystem::CountMeshesWithColor(const AActor& Weapon, const FLinearColor& Expected,
                                                              int32& OutMeshCount) const
{
	using namespace TeamWeaponTeamColorTestPrivate;
	TInlineComponentArray<UMeshComponent*> Meshes(&Weapon);
	// Binoculars and shells in the crew's hands are no part of the gun: they appear later and wear no team colour.
	Meshes.RemoveAll([](const UMeshComponent* Mesh) { return Mesh->IsA<UTeamWeaponCrewPropComponent>(); });
	OutMeshCount = Meshes.Num();
	int32 MatchCount = 0;
	for (const UMeshComponent* Mesh : Meshes)
	{
		const bool bMatches = GetHasColor(*Mesh, Expected);
		if (not bMatches)
		{
			UE_LOG(LogRTSTeamWeaponTeamColor, Display, TEXT("RTS_TWTC other_color owner_actor=%s mesh_component=%s material=%s"),
			       *Weapon.GetName(), *Mesh->GetName(), *GetNameSafe(Mesh->GetMaterial(0)));
		}
		MatchCount += bMatches ? 1 : 0;
	}
	return MatchCount;
}

bool UTeamWeaponTeamColorTestSubsystem::GetHasColor(const UMeshComponent& Mesh, const FLinearColor& Expected)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	const float ExpectedValues[ColorFloatCount] = {Expected.R, Expected.G, Expected.B, Expected.A};
	const TArray<float>& Data = Mesh.GetCustomPrimitiveData().Data;
	bool bMatches = true;
	for (int32 Offset = 0; Offset < ColorFloatCount; ++Offset)
	{
		const int32 DataIndex = FRTS_TeamColor::TeamColorPrimitiveDataIndex + Offset;
		// Never written reads as 0, which is what a cleared colour must look like.
		const float Value = Data.IsValidIndex(DataIndex) ? Data[DataIndex] : 0.f;
		bMatches &= FMath::IsNearlyEqual(Value, ExpectedValues[Offset], ColorTolerance);
	}
	return bMatches;
}

void UTeamWeaponTeamColorTestSubsystem::SpawnSoldierSubjects(const FVector& Centre)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	const uint8 Owners[] = {PlayerIndex, OtherPlayerIndex};
	int32 SlotIndex = 0;
	for (const TCHAR* const BlueprintPath : InfantrySquads)
	{
		const FString ClassPath = FString(SquadFolder) + BlueprintPath;
		const FString ClassName = GetBlueprintName(ClassPath);
		UClass* const SquadClass = LoadClass<ASquadController>(nullptr, *(ClassPath + TEXT(".") + ClassName + TEXT("_C")));
		for (const uint8 Owner : Owners)
		{
			FTWTeamColorSoldierTestSubject Subject;
			Subject.OwningPlayer = Owner;
			Subject.Name = FString::Printf(TEXT("%s_player%d"), *ClassName, Owner);
			const FVector Location = Centre + FVector(-(SlotIndex / SquadsPerRow) * SubjectSpacing,
			                                          (SlotIndex % SquadsPerRow) * SubjectSpacing, 0.f);
			++SlotIndex;
			ASquadController* const Squad = IsValid(SquadClass)
				                                ? Cast<ASquadController>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
					                                *GetWorld(), SquadClass, FTransform(Location), Owner,
					                                ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
				                                : nullptr;
			if (IRTSUnit* const RTSUnit = Cast<IRTSUnit>(Squad))
			{
				// Same as the async spawner does for trained units.
				RTSUnit->OnRTSUnitSpawned(true);
				RTSUnit->OnRTSUnitSpawned(false, 1.f, Location);
			}
			else
			{
				Check(false, Subject.Name, TEXT("spawned"), ClassPath);
				Subject.Step = ETWTeamColorTestStep::Done;
			}
			Subject.Squad = Squad;
			M_SoldierSubjects.Add(Subject);
		}
	}
}

void UTeamWeaponTeamColorTestSubsystem::TickSoldierSubject(FTWTeamColorSoldierTestSubject& Subject)
{
	using namespace TeamWeaponTeamColorTestPrivate;
	if (Subject.Step == ETWTeamColorTestStep::Done)
	{
		return;
	}
	ASquadController* const Squad = Subject.Squad.Get();
	if (not IsValid(Squad) || not Squad->GetIsSquadFullyLoaded())
	{
		if (not IsValid(Squad) || GetGameSeconds() - M_SpawnGameSeconds > MaxSpawnGameSeconds)
		{
			Check(false, Subject.Name, TEXT("squad_loaded"), TEXT(""));
			Subject.Step = ETWTeamColorTestStep::Done;
		}
		return;
	}
	// The weapons of the soldiers are still being attached right after the load.
	if (GetGameSeconds() - M_SpawnGameSeconds < BxpSettleGameSeconds)
	{
		return;
	}
	Subject.Step = ETWTeamColorTestStep::Done;
	const TArray<ASquadUnit*> Soldiers = Squad->GetSquadUnitsForNetRoster();
	if (Subject.OwningPlayer != PlayerIndex)
	{
		CheckSoldiersHaveColor(Soldiers, FLinearColor::Transparent, Subject.Name, TEXT("ai_soldiers_have_no_color"));
		return;
	}
	CheckSoldiersHaveColor(Soldiers, M_TeamColor, Subject.Name, TEXT("player_soldiers_have_color"));
	for (ASquadUnit* const Soldier : Soldiers)
	{
		FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, OtherPlayerIndex);
	}
	CheckSoldiersHaveColor(Soldiers, FLinearColor::Transparent, Subject.Name, TEXT("other_player_soldiers_cleared"));
	for (ASquadUnit* const Soldier : Soldiers)
	{
		FRTSUnitOwnerSpawning::MatchSoldierToSquadOwner(Soldier, PlayerIndex);
	}
	CheckSoldiersHaveColor(Soldiers, M_TeamColor, Subject.Name, TEXT("returned_soldiers_have_color"));
}

void UTeamWeaponTeamColorTestSubsystem::CheckSoldiersHaveColor(const TArray<ASquadUnit*>& Soldiers,
                                                               const FLinearColor& Expected, const FString& Subject,
                                                               const TCHAR* Description)
{
	int32 BodyCount = 0;
	int32 Matching = 0;
	int32 PaintedEquipment = 0;
	for (const ASquadUnit* const Soldier : Soldiers)
	{
		const USkeletalMeshComponent* const Body = IsValid(Soldier) ? Soldier->GetMesh() : nullptr;
		if (not IsValid(Body))
		{
			continue;
		}
		++BodyCount;
		Matching += GetHasColor(*Body, Expected) ? 1 : 0;
		TInlineComponentArray<UMeshComponent*> Meshes(Soldier, true);
		for (const UMeshComponent* const Mesh : Meshes)
		{
			PaintedEquipment += Mesh != Body && not GetHasColor(*Mesh, FLinearColor::Transparent) ? 1 : 0;
		}
	}
	Check(BodyCount > 0 && Matching == BodyCount && PaintedEquipment == 0, Subject, Description,
	      FString::Printf(TEXT("soldiers=%d matching=%d painted_equipment=%d"), BodyCount, Matching, PaintedEquipment));
}

void UTeamWeaponTeamColorTestSubsystem::Check(const bool bCondition, const FString& Subject, const TCHAR* Description,
                                              const FString& Details)
{
	(bCondition ? M_PassedCheckCount : M_FailedCheckCount)++;
	UE_LOG(LogRTSTeamWeaponTeamColor, Display, TEXT("RTS_TWTC check=%s subject=%s %s %s (t=%.1f)"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Subject, Description, *Details, GetGameSeconds());
}

void UTeamWeaponTeamColorTestSubsystem::Finish(const TCHAR* Reason)
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	UE_LOG(LogRTSTeamWeaponTeamColor, Display, TEXT("RTS_TWTC RESULT %s passed=%d failed=%d reason=%s"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount, Reason);
	FPlatformMisc::RequestExit(false, TEXT("TeamWeaponTeamColorTest"));
}

float UTeamWeaponTeamColorTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}
