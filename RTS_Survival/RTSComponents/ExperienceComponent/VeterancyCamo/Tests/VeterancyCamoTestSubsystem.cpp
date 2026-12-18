// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VeterancyCamoTestSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ChildActorComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Game/GameSettings/VeterancyFXSettings.h"
#include "RTS_Survival/GameUI/GameDifficultyPicker/W_GameDifficultyPicker.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/VeterancyCamo/VeterancyCamoData.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSVeterancyCamoTest, Log, All);

namespace VeterancyCamoTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("VeterancyCamoTest");
	const TCHAR* const LocationSwitch = TEXT("VCTAt=");
	const TCHAR* const UnitsSwitch = TEXT("VCTUnits=");
	const FName DifficultyButtonName(TEXT("M_NormalDifficultyButton"));
	const TCHAR* const PanzerIIIFolder =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/");
	// Panzer III M (skirt armour mesh), J (add-on panel material) and the J Commander (granted the rank at spawn).
	const TCHAR* const DefaultSubjects[] = {
		TEXT("Ger_Vehicle_PanzerIII_M.Ger_Vehicle_PanzerIII_M_C"),
		TEXT("Ger_Vehicle_PanzerIII_J.Ger_Vehicle_PanzerIII_J_C"),
		TEXT("Ger_Vehicle_PanzerIII_J_Commander.Ger_Vehicle_PanzerIII_J_Commander_C"),
	};
	constexpr uint8 PlayerIndex = 1;
	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartRealSeconds = 90.0;
	constexpr float SettleGameSeconds = 3.f;
	// The veterancy materials load asynchronously; their textures are not needed for the swap itself.
	constexpr float MaxSwapGameSeconds = 20.f;
	constexpr float MaxTestGameSeconds = 120.f;
	constexpr float SubjectSpacing = 1500.f;
	// Hull, turrets and the guns embedded in them; more means a child actor loop.
	constexpr int32 MaxVisitedActors = 32;

	FString GetClassName(const FString& ClassPath)
	{
		FString Name;
		ClassPath.Split(TEXT("."), nullptr, &Name, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		return Name;
	}

	const UMaterialInterface* GetSourceMaterial(const UMaterialInterface* Material)
	{
		const UMaterialInstanceDynamic* const Dynamic = Cast<UMaterialInstanceDynamic>(Material);
		return IsValid(Dynamic) ? Dynamic->Parent.Get() : Material;
	}
}

bool UVeterancyCamoTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), VeterancyCamoTestPrivate::TestSwitch);
}

void UVeterancyCamoTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bM_IsActive = true;
	M_StartRealSeconds = FPlatformTime::Seconds();
	BuildMaterialSets();
	UE_LOG(LogRTSVeterancyCamoTest, Display, TEXT("RTS_VCT started camo_materials=%d veterancy_materials=%d marked=%d"),
	       M_CamoMaterials.Num(), M_VeterancyMaterials.Num(), M_MarkedMaterials.Num());
}

TStatId UVeterancyCamoTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVeterancyCamoTestSubsystem, STATGROUP_Tickables);
}

void UVeterancyCamoTestSubsystem::BuildMaterialSets()
{
	const UVeterancyFXSettings* const Settings = UVeterancyFXSettings::Get();
	const UVeterancyCamoData* const CamoData = IsValid(Settings) ? Settings->M_VeterancyCamoData.LoadSynchronous() : nullptr;
	Check(IsValid(CamoData), TEXT("settings"), TEXT("camo_data_loads"),
	      IsValid(Settings) ? Settings->M_VeterancyCamoData.ToString() : TEXT("no settings"));
	if (not IsValid(CamoData))
	{
		return;
	}
	for (const FVeterancyCamoSwap& Swap : CamoData->GetSwaps())
	{
		M_CamoMaterials.Add(Swap.CamoMaterial.ToSoftObjectPath());
		M_VeterancyMaterials.Add(Swap.PlainVeterancyMaterial.ToSoftObjectPath());
		for (const TPair<TSoftObjectPtr<UObject>, TSoftObjectPtr<UMaterialInterface>>& Marked : Swap.MarkedMaterialPerMesh)
		{
			M_VeterancyMaterials.Add(Marked.Value.ToSoftObjectPath());
			M_MarkedMaterials.Add(Marked.Value.ToSoftObjectPath());
		}
	}
}

void UVeterancyCamoTestSubsystem::Tick(float DeltaTime)
{
	using namespace VeterancyCamoTestPrivate;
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
	for (FVeterancyCamoTestSubject& Subject : M_Subjects)
	{
		TickSubject(Subject);
		bAllDone &= Subject.Step == EVeterancyCamoTestStep::Done;
	}
	if (bAllDone || GetGameSeconds() > MaxTestGameSeconds)
	{
		Finish(bAllDone ? TEXT("all_subjects_done") : TEXT("timeout"));
	}
}

bool UVeterancyCamoTestSubsystem::TryStartGame()
{
	M_PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not M_PlayerController.IsValid())
	{
		return false;
	}
	UPlayerStartGameControl* const StartGameControl = M_PlayerController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	KeepGameRunning();
	return true;
}

void UVeterancyCamoTestSubsystem::KeepGameRunning() const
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
			Picker->WidgetTree->FindWidget(VeterancyCamoTestPrivate::DifficultyButtonName));
		if (IsValid(NormalButton))
		{
			NormalButton->OnClicked.Broadcast();
		}
	}
	ACPPController* const PlayerController = M_PlayerController.Get();
	if (IsValid(PlayerController) && PlayerController->GetIsGameOnPause())
	{
		PlayerController->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

bool UVeterancyCamoTestSubsystem::TryGetTestCentre(FVector& OutCentre) const
{
	FString LocationText;
	if (not FParse::Value(FCommandLine::Get(), VeterancyCamoTestPrivate::LocationSwitch, LocationText, false))
	{
		return false;
	}
	FString XText;
	FString YText;
	LocationText.Split(TEXT(","), &XText, &YText);
	OutCentre = FVector(FCString::Atof(*XText), FCString::Atof(*YText), 0.f);
	constexpr float TraceHalfHeight = 50000.f;
	constexpr float SpawnLift = 150.f;
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, OutCentre + FVector(0, 0, TraceHalfHeight),
	                                         OutCentre - FVector(0, 0, TraceHalfHeight), ECC_Visibility))
	{
		OutCentre.Z = Hit.ImpactPoint.Z + SpawnLift;
	}
	return true;
}

TArray<FString> UVeterancyCamoTestSubsystem::GetSubjectClassPaths() const
{
	using namespace VeterancyCamoTestPrivate;
	TArray<FString> ClassPaths;
	FString UnitsText;
	if (FParse::Value(FCommandLine::Get(), UnitsSwitch, UnitsText, false))
	{
		UnitsText.ParseIntoArray(ClassPaths, TEXT(";"));
		return ClassPaths;
	}
	for (const TCHAR* const Subject : DefaultSubjects)
	{
		ClassPaths.Add(FString(PanzerIIIFolder) + Subject);
	}
	return ClassPaths;
}

void UVeterancyCamoTestSubsystem::SpawnSubjects(const FVector& Centre)
{
	using namespace VeterancyCamoTestPrivate;
	const TArray<FString> ClassPaths = GetSubjectClassPaths();
	for (int32 SlotIndex = 0; SlotIndex < ClassPaths.Num(); ++SlotIndex)
	{
		FVeterancyCamoTestSubject Subject;
		Subject.ClassPath = ClassPaths[SlotIndex];
		Subject.Name = GetClassName(Subject.ClassPath);
		// The last subject is promoted on the frame its levels exist, like a skirmish AI unit with a starting rank.
		Subject.bGrantRankAtSpawn = SlotIndex == ClassPaths.Num() - 1 && ClassPaths.Num() > 1;
		UClass* const VehicleClass = LoadClass<AActor>(nullptr, *Subject.ClassPath);
		const FTransform SpawnTransform(Centre + FVector(0.f, SlotIndex * SubjectSpacing, 0.f));
		AActor* const Vehicle = IsValid(VehicleClass)
			                        ? FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*GetWorld(), VehicleClass,
				                        SpawnTransform, PlayerIndex)
			                        : nullptr;
		Check(IsValid(Vehicle), Subject.Name, TEXT("spawned"), Subject.ClassPath);
		Subject.Vehicle = Vehicle;
		Subject.StepStartGameSeconds = GetGameSeconds();
		Subject.Step = IsValid(Vehicle) ? EVeterancyCamoTestStep::WaitingToSettle : EVeterancyCamoTestStep::Done;
		M_Subjects.Add(Subject);
	}
}

void UVeterancyCamoTestSubsystem::TickSubject(FVeterancyCamoTestSubject& Subject)
{
	using namespace VeterancyCamoTestPrivate;
	AActor* const Vehicle = Subject.Vehicle.Get();
	if (Subject.Step == EVeterancyCamoTestStep::Done)
	{
		return;
	}
	if (not IsValid(Vehicle))
	{
		Check(false, Subject.Name, TEXT("vehicle_alive"), TEXT(""));
		Subject.Step = EVeterancyCamoTestStep::Done;
		return;
	}
	const float StepSeconds = GetGameSeconds() - Subject.StepStartGameSeconds;
	const URTSExperienceComp* const Experience = Vehicle->FindComponentByClass<URTSExperienceComp>();
	const bool bLevelsReady = IsValid(Experience) && Experience->GetLevelCount() > 0;
	if (Subject.Step == EVeterancyCamoTestStep::WaitingToSettle)
	{
		const bool bReady = bLevelsReady && (Subject.bGrantRankAtSpawn || StepSeconds >= SettleGameSeconds);
		if (not bReady)
		{
			return;
		}
		PromoteSubject(Subject, *Vehicle);
		return;
	}
	if (Subject.Step == EVeterancyCamoTestStep::WaitingForSwap)
	{
		int32 CamoSlots = 0;
		int32 VeterancySlots = 0;
		int32 MarkedSlots = 0;
		CountSlots(*Vehicle, CamoSlots, VeterancySlots, MarkedSlots);
		// A squad granted its rank at spawn has no soldiers yet: they load afterwards and must arrive in the camo.
		if (Subject.CamoSlotCountAtSpawn == 0)
		{
			Subject.CamoSlotCountAtSpawn = CamoSlots + VeterancySlots;
		}
		const bool bNothingLoadedYet = CamoSlots + VeterancySlots == 0;
		if ((CamoSlots > 0 || bNothingLoadedYet) && StepSeconds < MaxSwapGameSeconds)
		{
			return;
		}
		CheckSwapped(Subject, *Vehicle);
		Subject.Step = EVeterancyCamoTestStep::Done;
	}
}

void UVeterancyCamoTestSubsystem::PromoteSubject(FVeterancyCamoTestSubject& Subject, AActor& Vehicle)
{
	URTSExperienceComp* const Experience = Vehicle.FindComponentByClass<URTSExperienceComp>();
	const UVeterancyFXSettings* const Settings = UVeterancyFXSettings::Get();
	const UVeterancyCamoData* const CamoData = Settings->M_VeterancyCamoData.LoadSynchronous();
	const int32 CamoLevel = IsValid(CamoData) ? CamoData->GetVeterancyLevelIndex() : 0;
	int32 CamoSlots = 0;
	int32 VeterancySlots = 0;
	int32 MarkedSlots = 0;
	// One level short of the camo level the vehicle must keep its camo.
	if (CamoLevel > 0 && not Subject.bGrantRankAtSpawn)
	{
		Experience->GrantLevelsUpTo(CamoLevel - 1);
		CountSlots(Vehicle, CamoSlots, VeterancySlots, MarkedSlots);
		Check(
			CamoSlots > 0 && VeterancySlots == 0, Subject.Name, TEXT("keeps_camo_below_camo_level"),
			FString::Printf(TEXT("level=%d camo_slots=%d veterancy_slots=%d"), Experience->GetCurrentLevel(),
			                CamoSlots, VeterancySlots));
	}
	CountSlots(Vehicle, CamoSlots, VeterancySlots, MarkedSlots);
	Subject.CamoSlotCountAtSpawn = CamoSlots;
	Experience->GrantLevelsUpTo(CamoLevel);
	UE_LOG(LogRTSVeterancyCamoTest, Display, TEXT("RTS_VCT promoted subject=%s level=%d level_count=%d camo_slots=%d"),
	       *Subject.Name, Experience->GetCurrentLevel(), Experience->GetLevelCount(), CamoSlots);
	Subject.StepStartGameSeconds = GetGameSeconds();
	Subject.Step = EVeterancyCamoTestStep::WaitingForSwap;
}

void UVeterancyCamoTestSubsystem::CheckSwapped(const FVeterancyCamoTestSubject& Subject, const AActor& Vehicle)
{
	int32 CamoSlots = 0;
	int32 VeterancySlots = 0;
	int32 MarkedSlots = 0;
	CountSlots(Vehicle, CamoSlots, VeterancySlots, MarkedSlots);
	const FString Details = FString::Printf(TEXT("camo_at_spawn=%d camo_left=%d veterancy=%d marked=%d"),
	                                        Subject.CamoSlotCountAtSpawn, CamoSlots, VeterancySlots, MarkedSlots);
	Check(Subject.CamoSlotCountAtSpawn > 0, Subject.Name, TEXT("had_camo_slots"), Details);
	Check(CamoSlots == 0 && VeterancySlots == Subject.CamoSlotCountAtSpawn, Subject.Name,
	      Subject.bGrantRankAtSpawn ? TEXT("granted_at_spawn_wears_veterancy_camo") : TEXT("promoted_wears_veterancy_camo"),
	      Details);
	Check(MarkedSlots > 0, Subject.Name, TEXT("has_marked_slots"), Details);
}

void UVeterancyCamoTestSubsystem::CountSlots(const AActor& Vehicle, int32& OutCamoSlots, int32& OutVeterancySlots,
                                             int32& OutMarkedSlots) const
{
	OutCamoSlots = 0;
	OutVeterancySlots = 0;
	OutMarkedSlots = 0;
	TArray<const AActor*> ActorsToVisit = {&Vehicle};
	// A squad's soldiers are actors of their own, not child actors.
	if (const ASquadController* const Squad = Cast<ASquadController>(&Vehicle))
	{
		for (const ASquadUnit* const SquadUnit : const_cast<ASquadController*>(Squad)->GetSquadUnitsChecked())
		{
			ActorsToVisit.AddUnique(SquadUnit);
		}
	}
	for (int32 VisitIndex = 0; VisitIndex < ActorsToVisit.Num(); ++VisitIndex)
	{
		TInlineComponentArray<UActorComponent*> Components(ActorsToVisit[VisitIndex]);
		for (const UActorComponent* const Component : Components)
		{
			if (const UMeshComponent* const Mesh = Cast<UMeshComponent>(Component))
			{
				CountSlotsOnMesh(*Mesh, OutCamoSlots, OutVeterancySlots, OutMarkedSlots);
				continue;
			}
			const UChildActorComponent* const ChildActor = Cast<UChildActorComponent>(Component);
			const bool bCanVisitChild = IsValid(ChildActor) && IsValid(ChildActor->GetChildActor())
				&& ActorsToVisit.Num() < VeterancyCamoTestPrivate::MaxVisitedActors;
			if (bCanVisitChild)
			{
				ActorsToVisit.AddUnique(ChildActor->GetChildActor());
			}
		}
	}
}

void UVeterancyCamoTestSubsystem::CountSlotsOnMesh(const UMeshComponent& Mesh, int32& OutCamoSlots,
                                                   int32& OutVeterancySlots, int32& OutMarkedSlots) const
{
	for (int32 SlotIndex = 0; SlotIndex < Mesh.GetNumMaterials(); ++SlotIndex)
	{
		const UMaterialInterface* const Material = VeterancyCamoTestPrivate::GetSourceMaterial(Mesh.GetMaterial(SlotIndex));
		if (not IsValid(Material))
		{
			continue;
		}
		const FSoftObjectPath MaterialPath(Material);
		OutCamoSlots += M_CamoMaterials.Contains(MaterialPath) ? 1 : 0;
		OutVeterancySlots += M_VeterancyMaterials.Contains(MaterialPath) ? 1 : 0;
		OutMarkedSlots += M_MarkedMaterials.Contains(MaterialPath) ? 1 : 0;
	}
}

void UVeterancyCamoTestSubsystem::Check(const bool bCondition, const FString& Subject, const TCHAR* Description,
                                        const FString& Details)
{
	(bCondition ? M_PassedCheckCount : M_FailedCheckCount)++;
	UE_LOG(LogRTSVeterancyCamoTest, Display, TEXT("RTS_VCT check=%s subject=%s %s %s (t=%.1f)"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Subject, Description, *Details, GetGameSeconds());
}

void UVeterancyCamoTestSubsystem::Finish(const TCHAR* Reason)
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	UE_LOG(LogRTSVeterancyCamoTest, Display, TEXT("RTS_VCT RESULT %s passed=%d failed=%d reason=%s"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount, Reason);
	FPlatformMisc::RequestExit(false, TEXT("VeterancyCamoTest"));
}

float UVeterancyCamoTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}
