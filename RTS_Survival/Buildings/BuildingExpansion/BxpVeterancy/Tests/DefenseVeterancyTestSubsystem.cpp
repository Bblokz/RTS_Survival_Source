// Copyright (C) Bas Blokzijl - All rights reserved.

#include "DefenseVeterancyTestSubsystem.h"

#include "Components/ChildActorComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/ExperienceLevelBehaviour/DefenseExperienceBehaviour.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Game/GameSettings/VeterancyFXSettings.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/VeterancyCamo/VeterancyCamoData.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSDefenseVeterancyTest, Log, All);

namespace DefenseVeterancyTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("DefenseVeterancyTest");
	const TCHAR* const LocationSwitch = TEXT("DVTAt=");
	const TCHAR* const BxpsSwitch = TEXT("DVTBxps=");
	const TCHAR* const Folder = TEXT("/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/");
	// German pits whose guns are team weapons, and two Soviet pits (no Soviet defense camo yet).
	const TCHAR* const DefaultSubjects[] = {
		TEXT("GerPits/Ger_BXP_GerPit_Pak40.Ger_BXP_GerPit_Pak40_C"),
		TEXT("GerPits/Ger_BXP_GerPit_Flak88.Ger_BXP_GerPit_Flak88_C"),
		TEXT("GerPits/Ger_BXP_GerPit_Flak37.Ger_BXP_GerPit_Flak37_C"),
		TEXT("GerPits/Ger_BXP_GerPit_LeFH18.Ger_BXP_GerPit_LeFH18_C"),
		TEXT("GerPits/Ger_BXP_GerPit_SFH18.Ger_BXP_GerPit_SFH18_C"),
		TEXT("GerPits/Ger_BXP_GerPit_Mortar.Ger_BXP_GerPit_Mortar_C"),
		TEXT("Rus53KPit/Rus_BXP_53KPit.Rus_BXP_53KPit_C"),
		TEXT("RusDShKPit/Rus_BXP_DShKPit.Rus_BXP_DShKPit_C"),
	};
	constexpr int32 ExpectedLevelCount = 3;
	constexpr int32 LevelThreeIndex = 2;
	constexpr int32 MaxKillsToPromote = 20;
	constexpr double HudBuildSeconds = 5.0;
	constexpr double MaxStartRealSeconds = 90.0;
	constexpr float SettleGameSeconds = 4.f;
	constexpr float BehaviourApplySeconds = 1.5f;
	// The veterancy materials load asynchronously.
	constexpr float MaxSwapGameSeconds = 15.f;
	constexpr float MaxTestGameSeconds = 150.f;
	constexpr float SubjectSpacing = 2200.f;
	constexpr float RatioTolerance = 0.02f;
	constexpr float ExpectedReloadRatio = 0.9f;
	constexpr float ExpectedHealthRatio = 1.15f;
	constexpr float ExpectedTraverseRatio = 1.2f;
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

	float GetRatio(const float After, const float Before)
	{
		return FMath::IsNearlyZero(Before) ? 0.f : After / Before;
	}
}

bool UDefenseVeterancyTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), DefenseVeterancyTestPrivate::TestSwitch);
}

void UDefenseVeterancyTestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	bM_IsActive = true;
	M_StartRealSeconds = FPlatformTime::Seconds();
	BuildMaterialSets();
	UE_LOG(LogRTSDefenseVeterancyTest, Display, TEXT("RTS_DVT started camo_materials=%d veterancy_materials=%d"),
	       M_CamoMaterials.Num(), M_VeterancyMaterials.Num());
}

TStatId UDefenseVeterancyTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDefenseVeterancyTestSubsystem, STATGROUP_Tickables);
}

void UDefenseVeterancyTestSubsystem::BuildMaterialSets()
{
	const UVeterancyFXSettings* const Settings = UVeterancyFXSettings::Get();
	const UVeterancyCamoData* const CamoData = IsValid(Settings) ? Settings->M_VeterancyCamoData.LoadSynchronous() : nullptr;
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
	// A swap without a plain material adds an empty path; no slot wears that.
	M_VeterancyMaterials.Remove(FSoftObjectPath());
}

void UDefenseVeterancyTestSubsystem::Tick(float DeltaTime)
{
	using namespace DefenseVeterancyTestPrivate;
	if (not bM_IsActive || bM_IsFinished || not IsValid(GetWorld()))
	{
		return;
	}
	if (not bM_HasStartedGame)
	{
		const double RealSeconds = FPlatformTime::Seconds() - M_StartRealSeconds;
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
	bool bAllDone = true;
	for (int32 SubjectIndex = 0; SubjectIndex < M_Subjects.Num(); ++SubjectIndex)
	{
		TickSubject(M_Subjects[SubjectIndex], SubjectIndex);
		bAllDone &= M_Subjects[SubjectIndex].Step == EDefenseVeterancyTestStep::Done;
	}
	if (bAllDone || GetGameSeconds() > MaxTestGameSeconds)
	{
		Finish(bAllDone ? TEXT("all_subjects_done") : TEXT("timeout"));
	}
}

bool UDefenseVeterancyTestSubsystem::TryStartGame() const
{
	ACPPController* const PlayerController = Cast<ACPPController>(GetWorld()->GetFirstPlayerController());
	if (not IsValid(PlayerController))
	{
		return false;
	}
	UPlayerStartGameControl* const StartGameControl = PlayerController->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	return true;
}

bool UDefenseVeterancyTestSubsystem::TryGetTestCentre(FVector& OutCentre) const
{
	FString LocationText;
	if (not FParse::Value(FCommandLine::Get(), DefenseVeterancyTestPrivate::LocationSwitch, LocationText, false))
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

TArray<FString> UDefenseVeterancyTestSubsystem::GetSubjectClassPaths() const
{
	using namespace DefenseVeterancyTestPrivate;
	TArray<FString> ClassPaths;
	FString BxpsText;
	if (FParse::Value(FCommandLine::Get(), BxpsSwitch, BxpsText, false))
	{
		BxpsText.ParseIntoArray(ClassPaths, TEXT(";"));
		return ClassPaths;
	}
	for (const TCHAR* const Subject : DefaultSubjects)
	{
		ClassPaths.Add(FString(Folder) + Subject);
	}
	return ClassPaths;
}

void UDefenseVeterancyTestSubsystem::SpawnSubjects(const FVector& Centre)
{
	using namespace DefenseVeterancyTestPrivate;
	const TArray<FString> ClassPaths = GetSubjectClassPaths();
	for (int32 SlotIndex = 0; SlotIndex < ClassPaths.Num(); ++SlotIndex)
	{
		FDefenseVeterancyTestSubject Subject;
		Subject.ClassPath = ClassPaths[SlotIndex];
		Subject.Name = GetClassName(Subject.ClassPath);
		UClass* const BxpClass = LoadClass<ABuildingExpansion>(nullptr, *Subject.ClassPath);
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Location = Centre + FVector((SlotIndex % 2) * SubjectSpacing, (SlotIndex / 2) * SubjectSpacing, 0.f);
		ABuildingExpansion* const Expansion = IsValid(BxpClass)
			                                      ? GetWorld()->SpawnActor<ABuildingExpansion>(
				                                      BxpClass, Location, FRotator::ZeroRotator, SpawnParameters)
			                                      : nullptr;
		Check(IsValid(Expansion), Subject.Name, TEXT("spawned"), Subject.ClassPath);
		Subject.Expansion = Expansion;
		Subject.StepStartGameSeconds = GetGameSeconds();
		Subject.Step = IsValid(Expansion) ? EDefenseVeterancyTestStep::WaitingToSettle : EDefenseVeterancyTestStep::Done;
		M_Subjects.Add(Subject);
	}
}

void UDefenseVeterancyTestSubsystem::TickSubject(FDefenseVeterancyTestSubject& Subject, const int32 SubjectIndex)
{
	using namespace DefenseVeterancyTestPrivate;
	if (Subject.Step == EDefenseVeterancyTestStep::Done)
	{
		return;
	}
	ABuildingExpansion* const Expansion = Subject.Expansion.Get();
	if (not IsValid(Expansion))
	{
		Check(false, Subject.Name, TEXT("alive"), TEXT(""));
		Subject.Step = EDefenseVeterancyTestStep::Done;
		return;
	}
	const float StepSeconds = GetGameSeconds() - Subject.StepStartGameSeconds;
	switch (Subject.Step)
	{
	case EDefenseVeterancyTestStep::WaitingToSettle:
		if (StepSeconds >= SettleGameSeconds)
		{
			FeedKillsUntilPromoted(Subject, *Expansion, SubjectIndex);
		}
		return;
	case EDefenseVeterancyTestStep::WaitingAfterKills:
		if (StepSeconds >= BehaviourApplySeconds)
		{
			PromoteToLevelThree(Subject, *Expansion);
		}
		return;
	case EDefenseVeterancyTestStep::WaitingForLevelThree:
		{
			const FDefenseVeterancyTestStats Stats = ReadStats(*Expansion);
			const bool bSwapPending = Stats.CamoSlots > 0 && StepSeconds < MaxSwapGameSeconds;
			if (StepSeconds < BehaviourApplySeconds || bSwapPending)
			{
				return;
			}
			CheckLevelThree(Subject, *Expansion);
			Subject.Step = EDefenseVeterancyTestStep::Done;
		}
		return;
	default:
		return;
	}
}

AActor* UDefenseVeterancyTestSubsystem::GetVictimFor(const int32 SubjectIndex) const
{
	// Every pit "kills" the next one in the list; pits are worth experience now.
	if (M_Subjects.Num() < 2)
	{
		return nullptr;
	}
	return M_Subjects[(SubjectIndex + 1) % M_Subjects.Num()].Expansion.Get();
}

void UDefenseVeterancyTestSubsystem::FeedKillsUntilPromoted(FDefenseVeterancyTestSubject& Subject,
                                                            ABuildingExpansion& Expansion, const int32 SubjectIndex)
{
	using namespace DefenseVeterancyTestPrivate;
	URTSExperienceComp* const Experience = Expansion.GetExperienceComponent();
	const int32 LevelCount = IsValid(Experience) ? Experience->GetLevelCount() : 0;
	Check(LevelCount == ExpectedLevelCount, Subject.Name, TEXT("has_three_levels"),
	      FString::Printf(TEXT("levels=%d worth=%d turrets=%d weapons=%d"), LevelCount, Expansion.GetExperienceWorth(),
	                      Expansion.GetTurrets().Num(), Expansion.GetAllWeapons().Num()));
	Subject.StatsAtSpawn = ReadStats(Expansion);
	AActor* const Victim = GetVictimFor(SubjectIndex);
	if (not IsValid(Experience) || LevelCount == 0 || not IsValid(Victim))
	{
		Subject.Step = EDefenseVeterancyTestStep::Done;
		return;
	}
	int32 Kills = 0;
	while (Experience->GetCurrentLevel() < 0 && Kills < MaxKillsToPromote)
	{
		// The kill callback a turret sends when its shell destroyed the target.
		Expansion.Test_OnOwnWeaponKilledActor(Victim);
		++Kills;
	}
	Check(Experience->GetCurrentLevel() == 0, Subject.Name, TEXT("kills_promote_to_level_one"),
	      FString::Printf(TEXT("kills=%d victim=%s victim_worth=%d needed=%d"), Kills, *GetNameSafe(Victim),
	                      Cast<ABuildingExpansion>(Victim) ? Cast<ABuildingExpansion>(Victim)->GetExperienceWorth() : -1,
	                      Experience->GetCumulativeExperienceNeededForLevel(0)));
	Subject.StepStartGameSeconds = GetGameSeconds();
	Subject.Step = EDefenseVeterancyTestStep::WaitingAfterKills;
}

void UDefenseVeterancyTestSubsystem::PromoteToLevelThree(FDefenseVeterancyTestSubject& Subject,
                                                         ABuildingExpansion& Expansion)
{
	using namespace DefenseVeterancyTestPrivate;
	const FDefenseVeterancyTestStats Stats = ReadStats(Expansion);
	const float ReloadRatio = GetRatio(Stats.ReloadTime, Subject.StatsAtSpawn.ReloadTime);
	Check(Subject.StatsAtSpawn.ReloadTime <= 0.f || FMath::IsNearlyEqual(ReloadRatio, ExpectedReloadRatio, RatioTolerance),
	      Subject.Name, TEXT("level_one_reloads_faster"),
	      FString::Printf(TEXT("reload %.3f -> %.3f ratio=%.3f"), Subject.StatsAtSpawn.ReloadTime, Stats.ReloadTime,
	                      ReloadRatio));
	Check(Stats.VeterancySlots == 0, Subject.Name, TEXT("level_one_keeps_camo"),
	      FString::Printf(TEXT("veterancy_slots=%d"), Stats.VeterancySlots));
	Expansion.GetExperienceComponent()->GrantLevelsUpTo(LevelThreeIndex);
	Subject.StepStartGameSeconds = GetGameSeconds();
	Subject.Step = EDefenseVeterancyTestStep::WaitingForLevelThree;
}

void UDefenseVeterancyTestSubsystem::CheckLevelThree(const FDefenseVeterancyTestSubject& Subject,
                                                     ABuildingExpansion& Expansion)
{
	using namespace DefenseVeterancyTestPrivate;
	const FDefenseVeterancyTestStats& Before = Subject.StatsAtSpawn;
	const FDefenseVeterancyTestStats After = ReadStats(Expansion);
	const URTSExperienceComp* const Experience = Expansion.GetExperienceComponent();
	Check(IsValid(Experience) && Experience->GetCurrentLevel() == LevelThreeIndex, Subject.Name, TEXT("at_level_three"),
	      FString::Printf(TEXT("level=%d"), IsValid(Experience) ? Experience->GetCurrentLevel() : -2));

	const UBehaviourComp* const Behaviours = Expansion.FindComponentByClass<UBehaviourComp>();
	int32 SteadyCrewCount = 0;
	if (IsValid(Behaviours))
	{
		for (const UBehaviour* const Behaviour : Behaviours->GetBehaviours())
		{
			SteadyCrewCount += Cast<UDefenseExperienceBehaviour>(Behaviour) ? 1 : 0;
		}
	}
	Check(SteadyCrewCount == ExpectedLevelCount, Subject.Name, TEXT("has_three_steady_crew_behaviours"),
	      FString::Printf(TEXT("steady_crew=%d"), SteadyCrewCount));
	Check(Before.Accuracy <= 0 || After.Accuracy > Before.Accuracy, Subject.Name, TEXT("level_two_more_accurate"),
	      FString::Printf(TEXT("accuracy %d -> %d"), Before.Accuracy, After.Accuracy));
	const float HealthRatio = GetRatio(After.MaxHealth, Before.MaxHealth);
	Check(FMath::IsNearlyEqual(HealthRatio, ExpectedHealthRatio, RatioTolerance), Subject.Name,
	      TEXT("level_three_more_health"),
	      FString::Printf(TEXT("max_health %.0f -> %.0f ratio=%.3f"), Before.MaxHealth, After.MaxHealth, HealthRatio));
	const float TraverseRatio = GetRatio(After.TurretRotationSpeed, Before.TurretRotationSpeed);
	Check(Before.TurretRotationSpeed <= 0.f || FMath::IsNearlyEqual(TraverseRatio, ExpectedTraverseRatio, RatioTolerance),
	      Subject.Name, TEXT("level_three_traverses_faster"),
	      FString::Printf(TEXT("traverse %.1f -> %.1f ratio=%.3f"), Before.TurretRotationSpeed, After.TurretRotationSpeed,
	                      TraverseRatio));
	// Pits whose guns have a veterancy camo must wear it everywhere; the others keep their paint.
	const FString CamoDetails = FString::Printf(TEXT("camo %d -> %d veterancy=%d marked=%d"), Before.CamoSlots,
	                                            After.CamoSlots, After.VeterancySlots, After.MarkedSlots);
	Check(After.CamoSlots == 0, Subject.Name, TEXT("no_camo_slot_left_unswapped"), CamoDetails);
	UE_LOG(LogRTSDefenseVeterancyTest, Display, TEXT("RTS_DVT camo subject=%s has_veterancy_camo=%d %s"), *Subject.Name,
	       After.VeterancySlots > 0 ? 1 : 0, *CamoDetails);
}

FDefenseVeterancyTestStats UDefenseVeterancyTestSubsystem::ReadStats(const ABuildingExpansion& Expansion) const
{
	FDefenseVeterancyTestStats Stats;
	const TArray<UWeaponState*> Weapons = Expansion.GetAllWeapons();
	if (not Weapons.IsEmpty() && IsValid(Weapons[0]))
	{
		Stats.ReloadTime = Weapons[0]->GetRawWeaponData().ReloadSpeed;
		Stats.Accuracy = Weapons[0]->GetRawWeaponData().Accuracy;
	}
	const TArray<ACPPTurretsMaster*> Turrets = Expansion.GetTurrets();
	if (not Turrets.IsEmpty() && IsValid(Turrets[0]))
	{
		Stats.TurretRotationSpeed = Turrets[0]->GetBaseTurretRotationSpeed();
	}
	if (const UHealthComponent* const Health = Expansion.GetHealthComponent())
	{
		Stats.MaxHealth = Health->GetMaxHealth();
	}
	TArray<const AActor*> ActorsToVisit = {&Expansion};
	for (int32 VisitIndex = 0; VisitIndex < ActorsToVisit.Num(); ++VisitIndex)
	{
		TInlineComponentArray<UActorComponent*> Components(ActorsToVisit[VisitIndex]);
		for (const UActorComponent* const Component : Components)
		{
			if (const UMeshComponent* const Mesh = Cast<UMeshComponent>(Component))
			{
				CountSlotsOnMesh(*Mesh, Stats);
				continue;
			}
			const UChildActorComponent* const ChildActor = Cast<UChildActorComponent>(Component);
			const bool bCanVisitChild = IsValid(ChildActor) && IsValid(ChildActor->GetChildActor())
				&& ActorsToVisit.Num() < DefenseVeterancyTestPrivate::MaxVisitedActors;
			if (bCanVisitChild)
			{
				ActorsToVisit.AddUnique(ChildActor->GetChildActor());
			}
		}
	}
	return Stats;
}

void UDefenseVeterancyTestSubsystem::CountSlotsOnMesh(const UMeshComponent& Mesh,
                                                      FDefenseVeterancyTestStats& InOutStats) const
{
	for (int32 SlotIndex = 0; SlotIndex < Mesh.GetNumMaterials(); ++SlotIndex)
	{
		const UMaterialInterface* const Material =
			DefenseVeterancyTestPrivate::GetSourceMaterial(Mesh.GetMaterial(SlotIndex));
		if (not IsValid(Material))
		{
			continue;
		}
		const FSoftObjectPath MaterialPath(Material);
		InOutStats.CamoSlots += M_CamoMaterials.Contains(MaterialPath) ? 1 : 0;
		InOutStats.VeterancySlots += M_VeterancyMaterials.Contains(MaterialPath) ? 1 : 0;
		InOutStats.MarkedSlots += M_MarkedMaterials.Contains(MaterialPath) ? 1 : 0;
	}
}

void UDefenseVeterancyTestSubsystem::Check(const bool bCondition, const FString& Subject, const TCHAR* Description,
                                           const FString& Details)
{
	(bCondition ? M_PassedCheckCount : M_FailedCheckCount)++;
	UE_LOG(LogRTSDefenseVeterancyTest, Display, TEXT("RTS_DVT check=%s subject=%s %s %s (t=%.1f)"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Subject, Description, *Details, GetGameSeconds());
}

void UDefenseVeterancyTestSubsystem::Finish(const TCHAR* Reason)
{
	if (bM_IsFinished)
	{
		return;
	}
	bM_IsFinished = true;
	UE_LOG(LogRTSDefenseVeterancyTest, Display, TEXT("RTS_DVT RESULT %s passed=%d failed=%d reason=%s"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount, Reason);
	FPlatformMisc::RequestExit(false, TEXT("DefenseVeterancyTest"));
}

float UDefenseVeterancyTestSubsystem::GetGameSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}
